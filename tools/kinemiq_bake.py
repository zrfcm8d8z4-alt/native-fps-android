"""Bake CC0 KinemIQ humanoid motion onto the game's existing character meshes."""
import copy
import json
import struct
import zipfile

import numpy as np


def rotation(q):
    x, y, z, w = q
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                     [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                     [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]], dtype=float)


def read_glb(raw):
    size = struct.unpack_from('<I', raw, 12)[0]
    doc = json.loads(raw[20:20+size])
    binary = memoryview(raw)[28+size:]
    def values(index):
        a = doc['accessors'][index]
        view = doc['bufferViews'][a['bufferView']]
        count = {'SCALAR': 1, 'VEC3': 3, 'VEC4': 4}[a['type']]
        assert a['componentType'] == 5126
        offset = view.get('byteOffset', 0) + a.get('byteOffset', 0)
        return np.ndarray((a['count'], count), dtype='<f4', buffer=binary,
                          offset=offset, strides=(view.get('byteStride', 4*count), 4)).copy()
    return doc, values


def sample(raw, fraction):
    doc, values = read_glb(raw)
    nodes = doc['nodes']
    parents = {child: i for i, n in enumerate(nodes) for child in n.get('children', [])}
    anim = doc['animations'][0]
    channels = {}
    duration = max(float(values(s['input'])[-1, 0]) for s in anim['samplers'])
    t = min(duration, max(0, fraction*duration))
    for channel in anim['channels']:
        target = channel['target']
        if target['path'] not in ('rotation', 'translation', 'scale'):
            continue
        sampler = anim['samplers'][channel['sampler']]
        times, data = values(sampler['input'])[:, 0], values(sampler['output'])
        if sampler.get('interpolation', 'LINEAR') == 'CUBICSPLINE':
            raise ValueError('Cubic animation requires a different sampler')
        hi = min(len(times)-1, int(np.searchsorted(times, t, side='right')))
        lo = max(0, hi-1)
        alpha = (t-times[lo]) / max(1e-8, times[hi]-times[lo]) if hi != lo else 0
        a, b = data[lo].astype(float), data[hi].astype(float)
        if target['path'] == 'rotation' and np.dot(a, b) < 0:
            b = -b
        v = a*(1-alpha)+b*alpha
        if target['path'] == 'rotation':
            v /= max(1e-9, np.linalg.norm(v))
        channels[(target['node'], target['path'])] = v
    worlds = {}
    def world(i):
        if i not in worlds:
            n = nodes[i]
            q = channels.get((i, 'rotation'), n.get('rotation', [0, 0, 0, 1]))
            s = channels.get((i, 'scale'), n.get('scale', [1, 1, 1]))
            pos = channels.get((i, 'translation'), n.get('translation', [0, 0, 0]))
            m = np.eye(4)
            m[:3, :3] = rotation(q) @ np.diag(s)
            m[:3, 3] = pos
            worlds[i] = world(parents[i]) @ m if i in parents else m
        return worlds[i]
    return {n.get('name'): world(i) for i, n in enumerate(nodes)}


# Joint names, parent indices and pivots in the existing model's coordinates.
BONES = [
    ('pelvis', -1, (0,.91,0)), ('spine_01', 0, (0,1.04,0)),
    ('spine_02', 1, (0,1.16,0)), ('spine_03', 2, (0,1.29,0)),
    ('neck_01', 3, (0,1.47,0)), ('Head', 4, (0,1.56,0)),
]
for side, sign in [('l', -1), ('r', 1)]:
    start = len(BONES)
    BONES.extend([
        ('clavicle_'+side, 3, (sign*.075,1.41,0)),
        ('upperarm_'+side, start, (sign*.19,1.40,0)),
        ('lowerarm_'+side, start+1, (sign*.25,1.17,0)),
        ('hand_'+side, start+2, (sign*.265,.99,-.105)),
        ('thigh_'+side, 0, (sign*.105,.90,0)),
        ('calf_'+side, start+4, (sign*.11,.48,0)),
        ('foot_'+side, start+5, (sign*.115,.09,0)),
        ('ball_'+side, start+6, (sign*.115,.035,-.13)),
    ])
# Two independently weighted groups per hand, used to curl the grip in transfers.
for side, sign in [('l', -1), ('r', 1)]:
    hand = next(i for i, b in enumerate(BONES) if b[0] == 'hand_'+side)
    BONES.extend([
        ('fingers_'+side, hand, (sign*.255,.86,-.25)),
        ('thumb_'+side, hand, (sign*.225,.94,-.20)),
    ])


def unit(v):
    return v / max(1e-9, np.linalg.norm(v))


def align(a, b):
    """Shortest rotation from a to b, including the antiparallel case."""
    a, b = unit(np.asarray(a, float)), unit(np.asarray(b, float))
    cross = np.cross(a, b)
    dot = float(np.clip(a @ b, -1, 1))
    if dot < -0.99999:
        axis = unit(np.cross(a, [1, 0, 0] if abs(a[0]) < .9 else [0, 1, 0]))
        return 2*np.outer(axis, axis)-np.eye(3)
    x, y, z = cross
    k = np.array([[0,-z,y],[z,0,-x],[-y,x,0]])
    return np.eye(3)+k+(k@k)/max(1e-8, 1+dot)


def solve_chain(start, target, pole, first, second):
    """Two-link IK with a stable bend plane and a reachable endpoint."""
    delta = np.asarray(target)-start
    axis = unit(delta)
    distance = float(np.clip(np.linalg.norm(delta), abs(first-second)+1e-5, first+second-1e-5))
    bend = unit(np.asarray(pole)-axis*(axis @ pole))
    along = (first*first-second*second+distance*distance)/(2*distance)
    joint = start+axis*along+bend*np.sqrt(max(0, first*first-along*along))
    end = start+axis*distance
    return joint, end


def smooth(t):
    t = float(np.clip(t, 0, 1))
    return t*t*(3-2*t)


def articulate(rot, dy, kind, phase):
    """Retarget legs to bounded foot paths; preserve the source upper-body motion."""
    piv = np.array([b[2] for b in BONES], float)
    rot = np.array(rot, float)
    names = {b[0]: i for i,b in enumerate(BONES)}
    if kind in ('Walk', 'Run', 'Sprint'):
        stride, lift = {'Walk':(.25,.095), 'Run':(.33,.19), 'Sprint':(.38,.23)}[kind]
        # A small pelvis drop makes the planted leg reachable.
        dy = np.sqrt(.809**2-stride**2)-.81-.012
        dy += .009*np.cos(phase*4*np.pi)
        rot[0] = np.eye(3)
        for side, offset in [('l',0),('r',.5)]:
            thigh, calf, foot = (names[k+'_'+side] for k in ('thigh','calf','foot'))
            t = (phase+offset) % 1
            if t < .5:
                z = -stride+4*stride*t
                height, pitch = 0., .20*np.sin(2*np.pi*t)
            else:
                u = (t-.5)*2
                z = stride*np.cos(np.pi*u)
                height = lift*np.sin(np.pi*u)**2
                pitch = -.26*np.sin(2*np.pi*u)
            start = piv[thigh]+[0,dy,0]
            target = np.array([piv[foot,0],.09+height,z])
            knee, ankle = solve_chain(start,target,np.array([0.,0.,-1.]),
                                      np.linalg.norm(piv[calf]-piv[thigh]),
                                      np.linalg.norm(piv[foot]-piv[calf]))
            rot[thigh] = align(piv[calf]-piv[thigh],knee-start)
            rot[calf] = align(piv[foot]-piv[calf],ankle-knee)
            rot[foot] = rot[names['ball_'+side]] = rotation_x(pitch)
    elif kind == 'Board':
        # The transfer is authored for a low sedan. The root is moved by the game.
        t = smooth(phase)
        sit = smooth((t-.18)/.82)
        lean = np.sin(np.pi*t)*.46 + .12*sit
        dy = -.43*sit
        rot[0] = np.eye(3)
        for key in ('spine_01','spine_02','spine_03','neck_01','Head'):
            rot[names[key]] = rotation_x(-lean*(.65 if key in ('neck_01','Head') else 1))
        for side, sign in [('l',-1),('r',1)]:
            thigh, calf, foot = (names[k+'_'+side] for k in ('thigh','calf','foot'))
            start = piv[thigh]+[0,dy,0]
            target = np.array([sign*.115,.09+.275*sit,-.43*sit])
            knee, ankle = solve_chain(start,target,np.array([0.,0.,-1.]),
                                      np.linalg.norm(piv[calf]-piv[thigh]),
                                      np.linalg.norm(piv[foot]-piv[calf]))
            rot[thigh] = align(piv[calf]-piv[thigh],knee-start)
            rot[calf] = align(piv[foot]-piv[calf],ankle-knee)
            rot[foot] = rot[names['ball_'+side]] = np.eye(3)
            upper, lower, hand = (names[k+'_'+side] for k in ('upperarm','lowerarm','hand'))
            shoulder = piv[0]+[0,dy,0]+rot[names['spine_03']]@(piv[upper]-piv[0])
            reach = np.sin(np.pi*t)*.65
            rest = shoulder+(piv[hand]-piv[upper])
            goal = (1-reach)*rest+reach*np.array([sign*.24,1.12,-.42])
            goal = (1-sit)*goal+sit*np.array([sign*.24,1.02,-.48])
            elbow, wrist = solve_chain(shoulder,goal,np.array([sign*.7,-.1,.2]),
                                      np.linalg.norm(piv[lower]-piv[upper]),
                                      np.linalg.norm(piv[hand]-piv[lower]))
            rot[names['clavicle_'+side]] = rot[names['spine_03']]
            rot[upper] = align(piv[lower]-piv[upper],elbow-shoulder)
            rot[lower] = align(piv[hand]-piv[lower],wrist-elbow)
            rot[hand] = rot[lower]
            rot[names['fingers_'+side]] = rot[hand] @ rotation_x(-.45*t)
            rot[names['thumb_'+side]] = rot[hand] @ rotation_x(-.22*t)
    return rot, dy


def rotation_x(angle):
    c, s = np.cos(angle), np.sin(angle)
    return np.array([[1,0,0],[0,c,-s],[0,s,c]])


def bone_weights(points):
    pivots = np.array([b[2] for b in BONES])
    # Each joint influences the segment leading to its next joint.
    ends = pivots.copy()
    for i, (name, parent, _) in enumerate(BONES):
        children = [j for j, b in enumerate(BONES) if b[1] == i]
        if children:
            if name == 'pelvis':
                ends[i] = (0, 1.04, 0)
            else:
                ends[i] = pivots[children[0]]
        elif name == 'Head':
            ends[i] = pivots[i]+[0,.21,0]
        elif name.startswith('hand_'):
            ends[i] = pivots[i]+[0,-.12,0]
        elif name.startswith('ball_'):
            ends[i] = pivots[i]+[0,0,-.08]
    distances = []
    for i, (name, _, _) in enumerate(BONES):
        v = ends[i]-pivots[i]
        t = np.clip(((points-pivots[i]) @ v) / max(1e-8, v @ v), 0, 1)
        delta = points-(pivots[i]+t[:, None]*v)
        d = np.sum(delta*delta, axis=1)
        # Prevent cross-leg and arm-to-torso influence where limbs are close.
        if name.endswith(('_l', '_r')):
            sign = -1 if name.endswith('_l') else 1
            if name.startswith(('thigh_', 'calf_', 'foot_', 'ball_')):
                d += np.maximum(0, -sign*points[:, 0])**2 * 8
                d += np.maximum(0, points[:, 1]-1.02)**2 * 5
            else:
                d += np.maximum(0, .13-sign*points[:, 0])**2 * 3
                d += np.maximum(0, .72-points[:, 1])**2 * 5
        if name.startswith(('thigh_', 'calf_', 'foot_', 'ball_', 'pelvis', 'spine_')):
            # Hands hang beside the hips in the source mesh. Do not bind them
            # to the thighs just because the two surfaces are close together.
            side = np.clip((np.abs(points[:, 0])-.20)/.055, 0, 1)
            height = np.clip((points[:, 1]-.71)/.12, 0, 1) * np.clip((1.36-points[:, 1])/.12, 0, 1)
            d += .065 * side * height
        distances.append(d)
    d = np.array(distances).T
    # Soft distance weighting gives smooth joints and retains a rigid head and feet.
    weights = np.exp(-(d-d.min(axis=1, keepdims=True))/(2*.052**2))
    weights[weights < .015] = 0
    return weights / weights.sum(axis=1, keepdims=True)


def motion_poses(archive):
    ref = sample(archive.read('GLB/Idle_relaxed.glb'), 0)
    basis = np.diag([-1., 1., -1.])
    specs = {'Walk': ('Walk_forwards', 8, True),
             'Run': ('Run_jog_forwards', 8, True),
             'Sprint': ('Run_sprint', 8, True),
             'WalkMid': ('Walk_forwards', 8, True),
             'RunMid': ('Run_jog_forwards', 8, True),
             'SprintMid': ('Run_sprint', 8, True),
             'Crouch': ('Idle_crouching', 4, False),
             'Jump': ('Jump_in_the_air', 3, False),
             'Board': ('Idle_relaxed', 12, False)}
    poses = {}
    for kind, (filename, count, loop) in specs.items():
        raw = archive.read('GLB/'+filename+'.glb')
        for frame in range(count):
            fraction = (frame+(.5 if kind.endswith('Mid') else 0))/count if loop else (frame/(count-1) if count > 1 else 0)
            if kind == 'Jump':
                filename = ('Jump_take_off', 'Jump_in_the_air', 'Jump_landing')[frame]
                current = sample(archive.read('GLB/'+filename+'.glb'), .55)
            elif kind == 'Board':
                current = ref
            elif kind == 'Crouch':
                current = sample(raw, 0)
            else:
                current = sample(raw, fraction)
            rot = []
            for name, parent, _ in BONES:
                source = BONES[parent][0] if name.startswith(('fingers_', 'thumb_')) else name
                r = current[source][:3, :3] @ np.linalg.inv(ref[source][:3, :3])
                r = basis @ r @ basis.T
                # Strip numerical scale from the source transforms.
                u, _, vh = np.linalg.svd(r)
                r = u @ vh
                if kind.startswith(('Walk','Run','Sprint')):
                    # Source and target have different proportions and rest poses.
                    # Limit upper-body exaggeration while retaining arm counter-swing.
                    amount = .65 if name.startswith(('upperarm','lowerarm','hand','clavicle')) else .50
                    u, _, vh = np.linalg.svd((1-amount)*np.eye(3)+amount*r)
                    r = u @ vh
                rot.append(r)
            dy = float(np.clip(current['pelvis'][1, 3]-ref['pelvis'][1, 3], -.55, .22))
            if kind in ('Walk', 'Run', 'Sprint', 'Jump', 'Board') or kind.endswith('Mid'):
                if kind in ('Jump', 'Board'):
                    dy = 0
                gait = kind.removesuffix('Mid')
                if gait in ('Walk','Run','Sprint','Board'):
                    rot, dy = articulate(rot, dy, gait, fraction)
                poses[kind+str(frame)] = (rot, dy)
            else:
                amount = (frame+1)/count
                # Blend rigid rotations through their polar decomposition.
                blended = []
                for r in rot:
                    u, _, vh = np.linalg.svd((1-amount)*np.eye(3)+amount*r)
                    blended.append(u @ vh)
                poses[kind+str(frame)] = (blended, dy*amount)
    return poses


def bake(g, blob, accessor, read_values, archive_path):
    with zipfile.ZipFile(archive_path) as archive:
        poses = motion_poses(archive)
    pivots = np.array([b[2] for b in BONES])
    parents = [b[1] for b in BONES]
    transforms = {}
    for name, (rot, dy) in poses.items():
        moved = pivots.copy()
        moved[0, 1] += dy
        for i in range(1, len(BONES)):
            p = parents[i]
            moved[i] = moved[p]+rot[p] @ (pivots[i]-pivots[p])
        transforms[name] = (np.array(rot), moved)
    vertex_cache, normal_cache, mesh_cache = {}, {}, {}
    weight_cache = {}
    def geometry(index):
        if index not in weight_cache:
            pts = np.array(read_values(index, '<fff'), dtype=float)
            weight_cache[index] = (pts, bone_weights(pts))
        return weight_cache[index]
    def vertices(pos_index, pose):
        key = (pos_index, pose)
        if key in vertex_cache:
            return vertex_cache[key]
        pts, weights = geometry(pos_index)
        rot, moved = transforms[pose]
        out = np.zeros_like(pts)
        for i in range(len(BONES)):
            w = weights[:, i:i+1]
            out += w * ((pts-pivots[i]) @ rot[i].T + moved[i])
        # A shared root keeps all mesh parts aligned. Only legacy jump/crouch
        # poses need their original ground correction.
        if pose.startswith(('Crouch', 'Jump')):
            clearance = .035 if pose.startswith(('Run', 'Sprint')) else 0
            out[:, 1] += clearance - out[:, 1].min()
        out = out.astype('<f4')
        result = accessor(out.tobytes(), 'VEC3', len(out), 5126, 34962,
                          (out.min(axis=0).tolist(), out.max(axis=0).tolist()))
        vertex_cache[key] = result
        return result

    def normals(pos_index, normal_index, pose):
        key = (pos_index, normal_index, pose)
        if key in normal_cache:
            return normal_cache[key]
        pts, weights = geometry(pos_index)
        ns = np.array(read_values(normal_index, '<fff'), dtype=float)
        rot, _ = transforms[pose]
        out = np.zeros_like(ns)
        for i in range(len(BONES)):
            out += weights[:, i:i+1] * (ns @ rot[i].T)
        out /= np.maximum(1e-8, np.linalg.norm(out, axis=1, keepdims=True))
        result = accessor(out.astype('<f4').tobytes(), 'VEC3', len(out), 5126, 34962)
        normal_cache[key] = result
        return result

    def posed_mesh(index, pose):
        key = (index, pose)
        if key in mesh_cache:
            return mesh_cache[key]
        m = copy.deepcopy(g['meshes'][index])
        for p in m['primitives']:
            a = p['attributes']
            pos = a['POSITION']
            a['POSITION'] = vertices(pos, pose)
            if 'NORMAL' in a:
                a['NORMAL'] = normals(pos, a['NORMAL'], pose)
        g['meshes'].append(m)
        mesh_cache[key] = len(g['meshes'])-1
        return mesh_cache[key]

    nodes = g['nodes']
    lookup = {n.get('name'): i for i, n in enumerate(nodes) if n.get('name')}
    parent = {c: i for i, n in enumerate(nodes) for c in n.get('children', [])}
    roots = g['scenes'][0]['nodes']
    def mesh_nodes(index):
        n = nodes[index]
        return ([index] if 'mesh' in n else []) + [
            j for c in n.get('children', []) for j in mesh_nodes(c)]
    def clone(index, old, new, pose):
        n = copy.deepcopy(nodes[index])
        if 'name' in n:
            n['name'] = n['name'].replace(old, new, 1)
        if 'mesh' in n:
            n['mesh'] = posed_mesh(n['mesh'], pose)
        if 'children' in n:
            n['children'] = [clone(c, old, new, pose) for c in n['children']]
        nodes.append(n)
        return len(nodes)-1

    actors = ['PlayerRoot', 'OfficerWalk', 'PlayerOfficer', 'CityOfficer']
    actors += ['NPC'+str(i) for i in range(4)]
    actors += ['CityPerson'+str(i) for i in range(6)]
    actors += ['ExitPerson'+str(i) for i in range(8)]
    for actor in actors:
        idle = lookup.get(actor+'_Idle')
        if idle is None:
            continue
        idle_meshes = mesh_nodes(idle)
        for frame in range(8):
            walk = lookup.get(actor+'_Walk'+str(frame))
            if walk is None:
                continue
            targets = mesh_nodes(walk)
            if len(targets) != len(idle_meshes):
                continue
            for dst, src in zip(targets, idle_meshes):
                nodes[dst]['mesh'] = posed_mesh(nodes[src]['mesh'], 'Walk'+str(frame))
        for frame in range(8):
            name = actor+'_Run'+str(frame)
            # Clone the idle hierarchy, retaining the original outfit and materials.
            index = clone(idle, actor+'_Idle', name, 'Run'+str(frame))
            if idle in parent:
                nodes[parent[idle]].setdefault('children', []).append(index)
            else:
                roots.append(index)
        for kind in ('WalkMid','RunMid'):
            for frame in range(8):
                index = clone(idle, actor+'_Idle', actor+'_'+kind+str(frame), kind+str(frame))
                if idle in parent:
                    nodes[parent[idle]].setdefault('children', []).append(index)
                else:
                    roots.append(index)
    for actor in ('PlayerRoot', 'PlayerOfficer'):
        idle = lookup[actor+'_Idle']
        for frame in range(8):
            index = clone(idle, actor+'_Idle', actor+'_Sprint'+str(frame), 'Sprint'+str(frame))
            if actor == 'PlayerRoot':
                nodes[parent[idle]]['children'].append(index)
            else:
                roots.append(index)
    # The existing crouch slots remain attached to PlayerRoot.
    for frame in range(4):
        index = lookup.get('PlayerRoot_Crouch'+str(frame+1))
        if index is not None:
            nodes[index]['mesh'] = posed_mesh(nodes[lookup['PlayerRoot_Idle']]['mesh'], 'Crouch'+str(frame))
    # Boarding and jumping use the same poses for civilian and uniform outfits.
    for actor in ('PlayerRoot', 'PlayerOfficer'):
        idle = lookup[actor+'_Idle']
        for kind, count in (('Jump',3), ('Board',12), ('SprintMid',8)):
            for frame in range(count):
                label = actor+'_'+kind+str(frame)
                index = clone(idle, actor+'_Idle', label, kind+str(frame))
                if actor == 'PlayerRoot':
                    nodes[parent[idle]]['children'].append(index)
                else:
                    roots.append(index)
    # The uniform has its own hierarchy, so give it matching crouch poses.
    idle = lookup['PlayerOfficer_Idle']
    for frame in range(4):
        roots.append(clone(idle, 'PlayerOfficer_Idle', 'PlayerOfficer_Crouch'+str(frame+1),
                           'Crouch'+str(frame)))
    # Use the same articulated end pose for the seated model and the transfer.
    # This avoids switching from bent knees to a separately warped standing mesh.
    seated = {'SeatedPlayer':'PlayerRoot', 'SeatedOfficer':'PlayerOfficer',
              'CityPatrolDriver':'PlayerOfficer', 'StreetPatrolDriver':'PlayerOfficer'}
    seated.update({'CitySeat'+str(i):'CityPerson'+str(i) for i in range(6)})
    seated.update({'ExitSeat'+str(i):('ExitPerson'+str(i) if i < 6 else 'PlayerOfficer') for i in range(8)})
    seated.update({'TrafficDriver'+str(i):'PlayerRoot' for i in range(3)})
    for label, actor in seated.items():
        if label not in lookup or actor+'_Idle' not in lookup:
            continue
        dst = mesh_nodes(lookup[label])
        src = mesh_nodes(lookup[actor+'_Idle'])
        if len(dst) != len(src):
            continue
        for d, s in zip(dst, src):
            nodes[d]['mesh'] = posed_mesh(nodes[s]['mesh'], 'Board11')
    print('KinemIQ:', len(actors), 'actors,', len(poses), 'baked poses')
