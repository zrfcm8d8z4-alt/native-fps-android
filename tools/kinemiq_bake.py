"""Bake CC0 KinemIQ humanoid motion onto the game's existing character meshes."""
import copy
import heapq
import json
import struct
import zipfile

import numpy as np


def quaternion(matrix):
    """Unit quaternion in w,x,y,z order for a proper rotation."""
    m=np.asarray(matrix,float)
    tr=float(np.trace(m))
    if tr>0:
        t=2*np.sqrt(tr+1)
        q=np.array([t/4,(m[2,1]-m[1,2])/t,(m[0,2]-m[2,0])/t,(m[1,0]-m[0,1])/t])
    else:
        i=int(np.argmax(np.diag(m)));j=(i+1)%3;k=(i+2)%3
        t=2*np.sqrt(max(1e-12,1+m[i,i]-m[j,j]-m[k,k]))
        q=np.empty(4);q[0]=(m[k,j]-m[j,k])/t
        q[i+1]=t/4;q[j+1]=(m[j,i]+m[i,j])/t;q[k+1]=(m[k,i]+m[i,k])/t
    return q/max(1e-12,np.linalg.norm(q))

def quat_product(a,b):
    a,b=np.asarray(a),np.asarray(b)
    aw,av=a[...,0:1],a[...,1:4];bw,bv=b[...,0:1],b[...,1:4]
    return np.concatenate((aw*bw-np.sum(av*bv,axis=-1,keepdims=True),
                           aw*bv+bw*av+np.cross(av,bv)),axis=-1)

def dual_quaternions(rot,translation):
    q=np.array([quaternion(r) for r in rot])
    # A common hemisphere keeps the blend continuous across adjacent vertices.
    q[q[:,0]<0]*=-1
    t=np.concatenate((np.zeros((len(q),1)),np.asarray(translation)),axis=1)
    return q,.5*quat_product(t,q)

def blend_dual(weights,q,d):
    real=weights@q;dual=weights@d
    length=np.maximum(1e-12,np.linalg.norm(real,axis=1,keepdims=True))
    real/=length;dual/=length
    dual-=real*np.sum(real*dual,axis=1,keepdims=True)
    return real,dual

def stretch_constraints(points,triangles):
    unique,first,weld=np.unique(np.round(points,5),axis=0,return_index=True,return_inverse=True)
    tri=weld[np.asarray(triangles,dtype=np.int64).reshape(-1,3)]
    edges=np.concatenate((tri[:,[0,1]],tri[:,[1,2]],tri[:,[2,0]]))
    edges=np.unique(np.sort(edges,axis=1),axis=0)
    rest=np.asarray(points)[first]
    length=np.linalg.norm(rest[edges[:,0]]-rest[edges[:,1]],axis=1)
    valid=length>.005
    return first,weld,edges[valid],np.maximum(2.6*length[valid],length[valid]+.018)

def limit_stretch(posed,constraints):
    # Project only overstretched welded edges. UV seams stay coincident.
    first,weld,edges,limit=constraints
    if not len(edges):return posed
    p=np.asarray(posed)[first].copy();a,b=edges.T
    for _ in range(32):
        delta=p[a]-p[b];length=np.linalg.norm(delta,axis=1)
        active=length>limit
        if not np.any(active):break
        aa,bb=a[active],b[active]
        correction=delta[active]*((length[active]-limit[active])/
                     np.maximum(1e-10,length[active])*.5)[:,None]
        change=np.zeros_like(p);count=np.zeros(len(p))
        np.add.at(change,aa,-correction);np.add.at(change,bb,correction)
        np.add.at(count,aa,1);np.add.at(count,bb,1)
        p+=.9*change/np.maximum(1.,count[:,None])
    return p[weld]

def rotate_vectors(q,v):
    u=q[:,1:4];w=q[:,0:1]
    return v+2*np.cross(u,np.cross(u,v)+w*v)

def transform_dual(q,d,points):
    qcon=q.copy();qcon[:,1:]*=-1
    shift=2*quat_product(d,qcon)[:,1:4]
    return rotate_vectors(q,points)+shift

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


def hold_arms(rot, dy, goals):
    """Place the two wrists using the existing inspector/player proportions."""
    rot = np.array(rot, float).copy()
    piv = np.array([b[2] for b in BONES], float)
    names = {b[0]: i for i, b in enumerate(BONES)}
    for side, sign in [('l', -1), ('r', 1)]:
        upper, lower, hand = (names[k+'_'+side] for k in ('upperarm', 'lowerarm', 'hand'))
        shoulder = piv[0]+[0,dy,0]+rot[names['spine_03']]@(piv[upper]-piv[0])
        goal = np.asarray(goals[side], float)+[0,dy,0]
        elbow, wrist = solve_chain(shoulder, goal, np.array([sign*.7,-.1,.2]),
                                  np.linalg.norm(piv[lower]-piv[upper]),
                                  np.linalg.norm(piv[hand]-piv[lower]))
        rot[names['clavicle_'+side]] = rot[names['spine_03']]
        rot[upper] = align(piv[lower]-piv[upper], elbow-shoulder)
        rot[lower] = align(piv[hand]-piv[lower], wrist-elbow)
        rot[hand] = rot[lower]
        rot[names['fingers_'+side]] = rot[hand]
        rot[names['thumb_'+side]] = rot[hand]
    return rot


def passenger_sit_pose(board):
    rot, dy = board
    # Hands rest near the thighs, instead of reaching for the steering wheel.
    return hold_arms(rot, dy, {'l':(-.21,1.16,-.16), 'r':(.21,1.16,-.16)}), dy


def guard_rifle_pose(base):
    rot, dy = base
    rot = np.array(rot, float).copy()
    # Retain leg gait while the torso and both hands hold a stable prop.
    for i, (name, _, _) in enumerate(BONES):
        if not name.startswith(('thigh_', 'calf_', 'foot_', 'ball_')):
            rot[i] = np.eye(3)
    goals = {'l':(-.001,1.16,-.344), 'r':(.054,1.12,-.228)}
    return hold_arms(rot, dy, goals), dy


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
                height, pitch = 0., .16*np.cos(2*np.pi*t)
            else:
                u = (t-.5)*2
                z = stride*np.cos(np.pi*u)
                height = lift*np.sin(np.pi*u)**2
                pitch = -.16+ .32*smooth(u)-.12*np.sin(np.pi*u)
            start = piv[thigh]+[0,dy,0]
            target = np.array([piv[foot,0],.09+height,z])
            knee, ankle = solve_chain(start,target,np.array([0.,0.,-1.]),
                                      np.linalg.norm(piv[calf]-piv[thigh]),
                                      np.linalg.norm(piv[foot]-piv[calf]))
            rot[thigh] = align(piv[calf]-piv[thigh],knee-start)
            rot[calf] = align(piv[foot]-piv[calf],ankle-knee)
            rot[foot] = rot[names['ball_'+side]] = rotation_x(pitch)
        # Counter-rotate the chest and stabilize the head over the planted foot.
        yaw=.085*np.cos(2*np.pi*phase)
        for key in ('spine_01','spine_02','spine_03','clavicle_l','upperarm_l',
                    'lowerarm_l','hand_l','clavicle_r','upperarm_r','lowerarm_r','hand_r'):
            rot[names[key]]=rotation_y(yaw)@rot[names[key]]
        for key in ('neck_01','Head'):
            rot[names[key]]=rotation_y(-.28*yaw)@rot[names[key]]
    elif kind in ('Crouch', 'Jump'):
        amount = smooth(phase)
        if kind == 'Crouch':
            dy, foot_height, forward = -.40*amount, .09, 0.
        else:
            frame = min(2, round(phase*2))
            dy = (-.025, -.065, -.28)[frame]
            foot_height = (.09, .20, .09)[frame]
            forward = (0., .035, 0.)[frame]
        rot[0] = np.eye(3)
        for side, sign in [('l', -1), ('r', 1)]:
            thigh, calf, foot = (names[k+'_'+side] for k in ('thigh','calf','foot'))
            start = piv[thigh]+[0,dy,0]
            target = np.array([sign*.115, foot_height, -forward])
            knee, ankle = solve_chain(start, target, np.array([0.,0.,-1.]),
                                      np.linalg.norm(piv[calf]-piv[thigh]),
                                      np.linalg.norm(piv[foot]-piv[calf]))
            rot[thigh] = align(piv[calf]-piv[thigh], knee-start)
            rot[calf] = align(piv[foot]-piv[calf], ankle-knee)
            rot[foot] = rot[names['ball_'+side]] = np.eye(3)
        if kind == 'Crouch':
            for key in ('spine_01','spine_02','spine_03','neck_01','Head'):
                rot[names[key]] = rotation_x(-.22*amount)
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


def rotation_y(angle):
    c,s=np.cos(angle),np.sin(angle)
    return np.array([[c,0,s],[0,1,0],[-s,0,c]])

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


def connected_weights(points, triangles):
    """Bind each connected garment or limb to its own anatomical chain.

    Nearby hands and trousers can overlap in the rest pose. A distance-only
    binding lets adjacent vertices on a sleeve follow different legs.
    """
    points = np.asarray(points, dtype=float)
    triangles = np.asarray(triangles, dtype=np.int64).reshape(-1, 3)
    unique, welded = np.unique(np.round(points, 5), axis=0, return_inverse=True)
    parent = list(range(int(welded.max()) + 1))
    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    for a, b, c in welded[triangles]:
        ra, rb, rc = root(int(a)), root(int(b)), root(int(c))
        parent[rb] = ra
        parent[rc] = ra
    # Determine the leg of a vertex from surface connectivity. At the crotch
    # the two legs overlap in X, so a coordinate-only split tears the fabric.
    edges = np.concatenate((welded[triangles[:, [0, 1]]],
                            welded[triangles[:, [1, 2]]],
                            welded[triangles[:, [2, 0]]]))
    edges = np.unique(np.sort(edges, axis=1), axis=0)
    adjacency = [[] for _ in unique]
    low_parent = list(range(len(unique)))
    def low_root(i):
        while low_parent[i] != i:
            low_parent[i] = low_parent[low_parent[i]]
            i = low_parent[i]
        return i
    for a, b in edges:
        if a == b:
            continue
        distance = float(np.linalg.norm(unique[a]-unique[b]))
        adjacency[a].append((int(b), distance))
        adjacency[b].append((int(a), distance))
        if unique[a, 1] < .65 and unique[b, 1] < .65:
            low_parent[low_root(int(b))] = low_root(int(a))
    low_groups = {}
    for i in np.flatnonzero(unique[:, 1] < .65):
        low_groups.setdefault(low_root(int(i)), []).append(int(i))
    seeds = [[], []]
    for group in low_groups.values():
        side = int(unique[group, 0].mean() >= 0)
        seeds[side].extend(group)
    def surface_distance(starts):
        dist = np.full(len(unique), np.inf)
        queue = [(0., i) for i in starts]
        for i in starts:
            dist[i] = 0.
        heapq.heapify(queue)
        while queue:
            d, i = heapq.heappop(queue)
            if d > dist[i]:
                continue
            for j, length in adjacency[i]:
                nd = d+length
                if nd < dist[j]:
                    dist[j] = nd
                    heapq.heappush(queue, (nd, j))
        return dist
    left_dist, right_dist = surface_distance(seeds[0]), surface_distance(seeds[1])
    components = {}
    for i, w in enumerate(welded):
        components.setdefault(root(int(w)), []).append(i)
    upper_connected = any(points[ids, 1].min() < 1.10 and points[ids, 1].max() > 1.3
                          for ids in components.values())
    if upper_connected:
        arm_dist = []
        for sign in (-1, 1):
            starts = np.flatnonzero((unique[:, 0]*sign > .24) &
                                    (unique[:, 1] > .70) & (unique[:, 1] < 1.32))
            arm_dist.append(surface_distance(starts.tolist()))
        torso_seeds = np.flatnonzero((np.abs(unique[:, 0]) < .14) &
                                    (unique[:, 1] > .99) & (unique[:, 1] < 1.39))
        torso_dist = surface_distance(torso_seeds.tolist())
    names = {b[0]: i for i, b in enumerate(BONES)}
    weights = np.zeros((len(points), len(BONES)))
    def transition(y, center, width):
        t = np.clip((center + width - y) / (2 * width), 0, 1)
        return t*t*(3-2*t)
    def chain(y, joints, widths):
        # Successive smooth transitions from the upper to lower segment.
        out = np.zeros((len(y), len(joints)+1))
        remainder = np.ones(len(y))
        for i, (height, width) in enumerate(zip(joints, widths)):
            t = transition(y, height, width)
            out[:, i] = remainder * (1-t)
            remainder *= t
        out[:, -1] = remainder
        return out
    for ids in components.values():
        ids = np.asarray(ids)
        p = points[ids]
        lo, hi, center = p.min(axis=0), p.max(axis=0), p.mean(axis=0)
        y = p[:, 1]
        # Long trouser legs and shoes form their own components.
        leg = lo[1] < .65 and hi[1] < 1.08
        whole = lo[1] < .65 and hi[1] > 1.3
        upper = lo[1] < 1.10 and hi[1] > 1.3
        # Sleeves and hands are separate from the torso and trousers.
        arm = (not leg and abs(center[0]) > .185 and hi[1] < 1.51
               and lo[1] > .70 and hi[0]-lo[0] < .25)
        if whole or upper:
            wids = welded[ids]
            ad = np.stack([d[wids] for d in arm_dist], axis=1)
            td = torso_dist[wids]
            nearest = ad.min(axis=1)
            finite = np.isfinite(nearest) & np.isfinite(td)
            arm_amount = np.zeros(len(ids))
            arm_amount[~np.isfinite(td) & np.isfinite(nearest)] = 1
            t = np.clip(.5+(td[finite]-nearest[finite])/.55, 0, 1)
            arm_amount[finite] = t*t*(3-2*t)
            arm_amount *= (1-transition(y, .66, .05)) * transition(y, 1.57, .08)
            side = np.clip((p[:, 0]+.035)/.07, 0, 1)
            dl, dr = left_dist[wids], right_dist[wids]
            ok = np.isfinite(dl) & np.isfinite(dr)
            side[ok] = np.clip(.5+(dl[ok]-dr[ok])/.32, 0, 1)
            side = side*side*(3-2*side)
            leg_amount = transition(y, .92, .13)*(1-arm_amount) if whole else np.zeros(len(ids))
            legw = chain(y, [.91, .48, .09, .035], [.11, .13, .065, .035])
            weights[ids, names['pelvis']] = leg_amount*legw[:, 0]
            for s, factor in [('l', 1-side), ('r', side)]:
                for j, bone in enumerate(('thigh_', 'calf_', 'foot_', 'ball_')):
                    weights[ids, names[bone+s]] = leg_amount*factor*legw[:, j+1]
            for side_index, s in enumerate(('l', 'r')):
                other = ad[:, 1-side_index]
                own = ad[:, side_index]
                share = np.zeros(len(ids))
                finite_pair = np.isfinite(own) & np.isfinite(other)
                share[np.isfinite(own) & ~np.isfinite(other)] = 1
                t = np.clip(.5+(other[finite_pair]-own[finite_pair])/.26, 0, 1)
                share[finite_pair] = t*t*(3-2*t)
                aw = chain(y, [1.40, 1.17, .99, .88], [.09, .11, .075, .045])
                for j, bone in enumerate(('clavicle_', 'upperarm_', 'lowerarm_', 'hand_', 'fingers_')):
                    weights[ids, names[bone+s]] += arm_amount*share*aw[:, j]
            body_amount = 1-leg_amount-arm_amount
            hip = transition(y, .98, .10)
            weights[ids, names['pelvis']] += body_amount*hip
            body_amount *= 1-hip
            bodyw = chain(y, [1.47, 1.29, 1.16, 1.04], [.09, .10, .09, .10])
            for j, bone in enumerate(('Head', 'neck_01', 'spine_03', 'spine_02', 'spine_01')):
                weights[ids, names[bone]] += body_amount*bodyw[:, j]
        elif leg:
            side = np.clip((p[:, 0]+.035)/.07, 0, 1)
            side = side*side*(3-2*side)
            dl, dr = left_dist[welded[ids]], right_dist[welded[ids]]
            valid = np.isfinite(dl) & np.isfinite(dr)
            if np.any(valid):
                t = np.clip(.5+(dl[valid]-dr[valid])/.32, 0, 1)
                side[valid] = t*t*(3-2*t)
            # A component wholly on one side remains attached to that side.
            if lo[0] >= -.005: side[:] = 1
            elif hi[0] <= .005: side[:] = 0
            legw = chain(y, [.91, .48, .09, .035], [.11, .13, .065, .035])
            weights[ids, names['pelvis']] = legw[:, 0]
            for s, factor in [('l', 1-side), ('r', side)]:
                for j, bone in enumerate(('thigh_', 'calf_', 'foot_', 'ball_')):
                    weights[ids, names[bone+s]] = factor*legw[:, j+1]
        elif arm:
            s = 'r' if center[0] > 0 else 'l'
            armw = chain(y, [1.40, 1.17, .99, .88], [.09, .11, .075, .045])
            for j, bone in enumerate(('clavicle_', 'upperarm_', 'lowerarm_', 'hand_', 'fingers_')):
                weights[ids, names[bone+s]] = armw[:, j]
        else:
            bodyw = chain(y, [1.47, 1.29, 1.16, 1.04], [.09, .10, .09, .10])
            for j, bone in enumerate(('Head', 'neck_01', 'spine_03', 'spine_02', 'spine_01')):
                weights[ids, names[bone]] = bodyw[:, j]
            # The lower spine blends into the pelvis near the waist.
            hip = transition(y, .98, .10)
            weights[ids] *= 1-hip[:, None]
            weights[ids, names['pelvis']] += hip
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
                if gait in ('Walk','Run','Sprint','Board','Jump'):
                    rot, dy = articulate(rot, dy, gait, fraction)
                poses[kind+str(frame)] = (rot, dy)
            else:
                amount = (frame+1)/count
                # Blend rigid rotations through their polar decomposition.
                blended = []
                for r in rot:
                    u, _, vh = np.linalg.svd((1-amount)*np.eye(3)+amount*r)
                    blended.append(u @ vh)
                if kind == 'Crouch':
                    blended, height = articulate(blended, 0, 'Crouch', amount)
                    poses[kind+str(frame)] = (blended, height)
                else:
                    poses[kind+str(frame)] = (blended, dy*amount)
    return poses


def bake(g, blob, accessor, read_values, archive_path):
    with zipfile.ZipFile(archive_path) as archive:
        poses = motion_poses(archive)
    poses['PassengerSit'] = passenger_sit_pose(poses['Board11'])
    for frame in range(8):
        poses['Guard'+str(frame)] = guard_rifle_pose(poses['Walk'+str(frame)])
    poses['Guard8'] = guard_rifle_pose((np.repeat(np.eye(3)[None,:,:],len(BONES),axis=0),0.))
    pivots = np.array([b[2] for b in BONES])
    parents = [b[1] for b in BONES]
    transforms = {}
    for name, (rot, dy) in poses.items():
        moved = pivots.copy()
        moved[0, 1] += dy
        for i in range(1, len(BONES)):
            p = parents[i]
            moved[i] = moved[p]+rot[p] @ (pivots[i]-pivots[p])
        rot=np.array(rot)
        translation=moved-np.einsum('bij,bj->bi',rot,pivots)
        q,d=dual_quaternions(rot,translation)
        transforms[name]=(q,d)
    vertex_cache, normal_cache, mesh_cache = {}, {}, {}
    weight_cache, topology, constraint_cache = {}, {}, {}
    def geometry(index):
        if index not in weight_cache:
            pts = np.array(read_values(index, '<fff'), dtype=float)
            weight_cache[index] = (pts, connected_weights(pts, topology[index]))
        return weight_cache[index]
    def vertices(pos_index, pose):
        key = (pos_index, pose)
        if key in vertex_cache:
            return vertex_cache[key]
        pts, weights = geometry(pos_index)
        q,d=blend_dual(weights,*transforms[pose])
        out=transform_dual(q,d,pts)
        if pos_index not in constraint_cache:
            constraint_cache[pos_index]=stretch_constraints(pts,topology[pos_index])
        out=limit_stretch(out,constraint_cache[pos_index])
        # All poses share one coordinate system, including separate garments.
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
        q,_=blend_dual(weights,*transforms[pose])
        out=rotate_vectors(q,ns)
        out /= np.maximum(1e-8, np.linalg.norm(out, axis=1, keepdims=True))
        result = accessor(out.astype('<f4').tobytes(), 'VEC3', len(out), 5126, 34962)
        normal_cache[key] = result
        return result

    def posed_mesh(index, pose):
        key = (index, pose)
        if key in mesh_cache:
            return mesh_cache[key]
        m = copy.deepcopy(g['meshes'][index])
        parts = {}
        for p in m['primitives']:
            pos = p['attributes']['POSITION']
            if pos in topology:
                continue
            if 'indices' in p:
                ix = p['indices']
                fmt = {5121:'<B', 5123:'<H', 5125:'<I'}[g['accessors'][ix]['componentType']]
                tri = np.asarray(read_values(ix, fmt)).reshape(-1, 3)
            else:
                tri = np.arange(g['accessors'][pos]['count']).reshape(-1, 3)
            parts.setdefault(pos, []).append(tri)
        for pos, triangles in parts.items():
            if pos not in topology:
                topology[pos] = np.concatenate(triangles)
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
            pose = 'PassengerSit' if label.startswith('CitySeat') and int(label[len('CitySeat'):])%2 else 'Board11'
            nodes[d]['mesh'] = posed_mesh(nodes[s]['mesh'], pose)
    passengers = {'PassengerPlayer':'PlayerRoot', 'PassengerOfficer':'PlayerOfficer'}
    passengers.update({'ExitPassengerSeat'+str(i):('ExitPerson'+str(i) if i < 6 else 'PlayerOfficer') for i in range(8)})
    for label, actor in passengers.items():
        if label not in lookup or actor+'_Idle' not in lookup:
            continue
        dst, src = mesh_nodes(lookup[label]), mesh_nodes(lookup[actor+'_Idle'])
        if len(dst) == len(src):
            for d, s in zip(dst, src):
                nodes[d]['mesh'] = posed_mesh(nodes[s]['mesh'], 'PassengerSit')
    # Station clones were created before the final gait bake. Replace their
    # meshes from the same inspector skin using the matching two-hand grip.
    src = mesh_nodes(lookup['OfficerWalk_Idle'])
    for frame in range(9):
        label = 'StationOfficerPose'+str(frame)
        if label not in lookup:
            continue
        dst = mesh_nodes(lookup[label])
        if len(dst) == len(src):
            for d, s in zip(dst, src):
                nodes[d]['mesh'] = posed_mesh(nodes[s]['mesh'], 'Guard'+str(frame))
    print('KinemIQ:', len(actors), 'actors,', len(poses), 'baked poses')
