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
        ('hand_'+side, start+2, (sign*.29,.97,0)),
        ('thigh_'+side, 0, (sign*.105,.90,0)),
        ('calf_'+side, start+4, (sign*.11,.48,0)),
        ('foot_'+side, start+5, (sign*.115,.09,0)),
        ('ball_'+side, start+6, (sign*.115,.035,-.13)),
    ])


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
                d += np.maximum(0, 1.0-points[:, 1])**2 * 5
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
             'Crouch': ('Idle_crouching', 4, False),
             'Jump': ('Jump_in_the_air', 3, False),
             'Board': ('Action_sit_down', 3, False)}
    poses = {}
    for kind, (filename, count, loop) in specs.items():
        raw = archive.read('GLB/'+filename+'.glb')
        for frame in range(count):
            fraction = frame/count if loop else (frame/(count-1) if count > 1 else 0)
            if kind == 'Jump':
                filename = ('Jump_take_off', 'Jump_in_the_air', 'Jump_landing')[frame]
                current = sample(archive.read('GLB/'+filename+'.glb'), .55)
            elif kind == 'Board':
                current = sample(raw, .25+.75*fraction)
            elif kind == 'Crouch':
                current = sample(raw, 0)
            else:
                current = sample(raw, fraction)
            rot = []
            for name, _, _ in BONES:
                r = current[name][:3, :3] @ np.linalg.inv(ref[name][:3, :3])
                r = basis @ r @ basis.T
                # Strip numerical scale from the source transforms.
                u, _, vh = np.linalg.svd(r)
                rot.append(u @ vh)
            dy = float(np.clip(current['pelvis'][1, 3]-ref['pelvis'][1, 3], -.55, .22))
            if kind in ('Walk', 'Run', 'Sprint', 'Jump', 'Board'):
                if kind in ('Jump', 'Board'):
                    dy = 0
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
        # Ground locomotion and crouches on the lowest sole. The game supplies
        # the jump height and the boarding root offset separately.
        if pose.startswith(('Walk', 'Run', 'Sprint', 'Crouch', 'Jump')):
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
        for kind in ('Jump', 'Board'):
            for frame in range(3):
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
    print('KinemIQ:', len(actors), 'actors,', len(poses), 'baked poses')
