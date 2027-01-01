"""Convert the supplied Polo FBX to the game's articulated, static glTF contract.
Run with Blender 4.3: blender -b --factory-startup --disable-autoexec --python-exit-code 1 --python tools/prepare_polo.py
"""
import bpy
import gzip
import json
import math
from pathlib import Path
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

BASE = Path(__file__).resolve().parents[1]
SOURCE = BASE / 'tools/assets/polo_source'
OUTPUT = BASE / 'tools/assets'
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
bpy.ops.import_scene.fbx(filepath=str(SOURCE / 'polo.fbx'), use_anim=False)
bpy.context.view_layer.update()
originals = {o.name: o for o in bpy.context.scene.objects if o.type == 'MESH'}
if 'polo17_body' not in originals or 'polo17_door_FL' not in originals:
    raise RuntimeError('Unexpected Polo source structure')

# Blender front is -Y. glTF export maps it to +Z, as expected by ModelLibrary.
scale = 4.90 / (2.27841 + 2.16328)
normalize = Matrix.Scale(scale, 4) @ Matrix.Translation((0, -.057565, -.00356))
def norm(x, y, z):
    return normalize @ Vector((x, y, z))

def material(name, rgb, rough=.5, metal=0, alpha=1):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, alpha)
    m.use_nodes = True
    p = m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Base Color'].default_value = (*rgb, alpha)
    p.inputs['Roughness'].default_value = rough
    p.inputs['Metallic'].default_value = metal
    p.inputs['Alpha'].default_value = alpha
    return m

mats = {
    'paint': material('paint_body', (1, .63, .015), .26, .35),
    'glass': material('glass', (.16, .23, .27), .13, .08, .36),
    'black': material('Polo black trim', (.025, .029, .034), .65),
    'plastic': material('Polo interior', (.064, .071, .078), .76),
    'seat': material('Polo fabric', (.095, .105, .11), .93),
    'chrome': material('Polo chrome', (.55, .58, .60), .22, .82),
    'rubber': material('Polo rubber', (.019, .021, .023), .91),
    'front': material('Polo headlamp lens', (.48, .54, .58), .19, .40),
    'rear': material('Polo tail lens', (.32, .012, .012), .23, .25),
    'mirror': material('Polo mirror', (.42, .48, .53), .13, .86),
    'checker': material('Taxi checker', (.018, .020, .022), .52),
    'sign': material('Taxi sign yellow', (1, .72, .035), .32),
}
def mapmat(name, role):
    n = (name or '').lower()
    if role == 'glass': return mats['glass']
    if role == 'front': return mats['front']
    if role == 'rear': return mats['rear']
    if 'glass' in n: return mats['glass']
    if n == 'polo17body': return mats['paint']
    if 'chrome' in n or 'wheel' in n and 'tire' not in n: return mats['chrome']
    if 'mirror' in n: return mats['mirror']
    if 'seat' in n or 'kover' in n: return mats['seat']
    if 'tire' in n: return mats['rubber']
    if 'salon' in n or 'sgray' in n or 'plastik' in n: return mats['plastic']
    if 'stop' in n or 'light r' in n or 'lightr' in n: return mats['rear']
    return mats['black']

def empty(name, position=(0,0,0), parent=None, rotation=0):
    o = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(o)
    o.parent = parent
    o.location = position
    o.rotation_euler.z = rotation
    return o

root = empty('polo-taxi')
created = [root]
def baked_group(name, objects, parent=root, pivot=None, role=None, angle=0):
    # All source transforms are baked into the new pivot's local coordinates.
    pivot = Vector((0,0,0)) if pivot is None else Vector(pivot)
    inv = Matrix.Rotation(-angle, 4, 'Z') @ Matrix.Translation(-pivot)
    copies = []
    for src in objects:
        mesh = src.data.copy()
        mesh.transform(inv @ normalize @ src.matrix_world)
        old = [s.material.name if s.material else '' for s in src.material_slots]
        indices = [p.material_index for p in mesh.polygons]
        mesh.materials.clear()
        for m in old or ['']:
            mesh.materials.append(mapmat(m, role))
        for p, idx in zip(mesh.polygons, indices):
            p.material_index = min(idx, len(mesh.materials)-1)
        obj = bpy.data.objects.new('PoloPart', mesh)
        bpy.context.collection.objects.link(obj)
        copies.append(obj)
    if not copies: raise RuntimeError('Empty group ' + name)
    bpy.ops.object.select_all(action='DESELECT')
    for o in copies: o.select_set(True)
    bpy.context.view_layer.objects.active = copies[0]
    if len(copies)>1: bpy.ops.object.join()
    obj = copies[0]
    obj.data.calc_loop_triangles()
    triangles = len(obj.data.loop_triangles)
    if triangles > 1200:
        mod = obj.modifiers.new('Mobile geometry', 'DECIMATE')
        mod.ratio = .32 if name == 'body' else .60
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=mod.name)
    obj.name = name
    # Retain geometry at its baked local position when attaching to the pivot.
    obj.parent = parent
    obj.location = (0,0,0)
    obj.rotation_euler = (0,0,0)
    obj.scale = (1,1,1)
    created.append(obj)
    return obj

def src(*names):
    return [originals['polo17_'+n] for n in names if 'polo17_'+n in originals]

static_names = [
    'body','body_F','bumper_F','bumper_R','bumperbar_F','fender_L','fender_R',
    'unebody','dash','dash11','dash2','dash3','dash4',
    'dash5','dash6','dash7','dash8','dash9','decals_gau','gauges21','gaugesss',
    'seats_FL','seats_FR','seats_R','akpp','brakepedal','clutchpedal','gaspedal',
    'parkingbrake','shifter_boot_M','shifter_knob_M','needle_speedo','needle_tacho',
    'signalstalk','wiperstalk','wiperL','wiperR','wipers','foglights','engbaycrap'
]
baked_group('body', src(*static_names))
baked_group('glass_windshield', src('windshield'), role='glass')
baked_group('glass_rear', src('backlight_int'), role='glass')
steering_pivot = norm(.3436,-.502,.855)
steering = empty('steering_wheel', steering_pivot, root)
created.append(steering)
baked_group('steering_wheel_mesh', src('steer'), steering, steering_pivot)
for name, names, pivot in [
    ('bonnet',['hood'],norm(0,-.86,.94)),
    ('boot',['trunk'],norm(0,1.10,1.04)),
    ('grille_bars',['grille'],norm(0,-2.14,.66)),
]:
    hinge=empty(name,pivot,root)
    created.append(hinge)
    baked_group(name+'_body',src(*names),hinge,pivot)
# Door pivots use the front edge of each panel, with attached glazing and mirrors.
for suffix, side, y in [('FL',1,-.86),('FR',-1,-.86),('RL',1,.17),('RR',-1,.17)]:
    pivot = norm(side*.84, y, .66)
    door = empty('door_'+suffix, pivot, root)
    created.append(door)
    baked_group('door_'+suffix+'_body', src('door_'+suffix), door, pivot)
    pieces = ['doorglass_'+suffix, 'doorpanel_'+suffix]
    if suffix[0]=='F':
        letter='L' if side>0 else 'R'
        pieces += ['mirror_'+letter, 'mirrorsignal_'+letter]
    baked_group('door_'+suffix+'_trim', src(*pieces), door, pivot)

for side in ('L','R'):
    for kind, prefix in [('front','headlamp_lens_'),('rear','taillamp_lens_')]:
        names = ['headlight_'+side] if kind=='front' else ['taillight_'+side,'taillightglass_'+side]
        objects=src(*names)
        pts=[normalize @ o.matrix_world @ Vector(v) for o in objects for v in o.bound_box]
        pivot=sum(pts,Vector())/len(pts)
        lens=baked_group(prefix+side,objects,pivot=pivot,role=kind)
        lens.location=pivot
# Wheel assignment is based on the imported world-space bounding box.
tires = [o for n,o in originals.items() if n.startswith('tire_01a_16x7_25')]
rims = [o for n,o in originals.items() if n.startswith('polo17wheel')]
def centre(o):
    pts=[o.matrix_world @ Vector(v) for v in o.bound_box]
    return sum(pts,Vector())/8
for suffix, side, front in [('FL',1,True),('FR',-1,True),('RL',1,False),('RR',-1,False)]:
    matching=[o for o in tires if (centre(o).x>0)==(side>0) and (centre(o).y<0)==front]
    rim=[o for o in rims if (centre(o).x>0)==(side>0) and (centre(o).y<0)==front]
    if len(matching)!=1 or len(rim)!=1: raise RuntimeError('Wheel mapping failed '+suffix)
    pivot=norm(*centre(matching[0]))
    parent=root
    if front:
        parent=empty('steer_'+suffix,pivot,root)
        created.append(parent)
    angle=math.pi if side<0 else 0
    wheel=empty('wheel_'+suffix, (0,0,0) if front else pivot, parent, angle)
    created.append(wheel)
    baked_group('wheel_'+suffix+'_mesh',matching+rim,wheel,pivot,angle=angle)

# Project the taxi checker pattern onto each door's actual curved surface.
for suffix, side, y0, y1 in [('FL',1,-.78,.10),('FR',-1,-.78,.10),
                              ('RL',1,.30,1.04),('RR',-1,.30,1.04)]:
    obj=originals['polo17_door_'+suffix]
    verts=[obj.matrix_world @ v.co for v in obj.data.vertices]
    obj.data.calc_loop_triangles()
    faces=[tuple(t.vertices) for t in obj.data.loop_triangles]
    tree=BVHTree.FromPolygons(verts,faces,all_triangles=True)
    vs=[]; fs=[]
    step=.078
    for col in range(int((y1-y0)/step)):
        for row in range(2):
            if (col+row)%2: continue
            ya=y0+col*step; za=.64+row*step
            corners=[]
            for yy,zz in [(ya,za),(ya+step*.96,za),(ya+step*.96,za+step*.96),(ya,za+step*.96)]:
                hit,normal,_,_=tree.ray_cast(Vector((side*2,yy,zz)),Vector((-side,0,0)),3)
                if hit is None: break
                corners.append(normalize @ (hit+Vector((side*.0025,0,0))))
            if len(corners)!=4: continue
            start=len(vs); vs.extend(corners)
            fs.append(tuple(start+i for i in ((0,1,2,3) if side>0 else (3,2,1,0))))
    if not fs: raise RuntimeError('No checker projection '+suffix)
    pivot=norm(side*.84, -.86 if suffix[0]=='F' else .17, .66)
    mesh=bpy.data.meshes.new('Taxi checks')
    mesh.from_pydata([v-pivot for v in vs],[],fs);mesh.materials.append(mats['checker'])
    ob=bpy.data.objects.new('taxi_checks_'+suffix,mesh);bpy.context.collection.objects.link(ob)
    ob.parent=bpy.data.objects['door_'+suffix];created.append(ob)

# Roof sign seated on the roof surface, with a low black mounting base.
body=originals['polo17_body']
body.data.calc_loop_triangles()
tree=BVHTree.FromPolygons([body.matrix_world@v.co for v in body.data.vertices],
    [tuple(t.vertices) for t in body.data.loop_triangles],all_triangles=True)
hit,_,_,_=tree.ray_cast(Vector((0,.10,3)),Vector((0,0,-1)),4)
if hit is None: raise RuntimeError('Roof surface not found')
roof=(normalize@hit).z
def cube(name, loc, dims, mat, bevel):
    bpy.ops.mesh.primitive_cube_add(size=1,location=loc)
    ob=bpy.context.object;ob.name=name
    ob.scale=dims
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    ob.data.materials.append(mat)
    if bevel:
        mod=ob.modifiers.new('Rounded edges','BEVEL');mod.width=bevel;mod.segments=3
        bpy.context.view_layer.objects.active=ob
        bpy.ops.object.modifier_apply(modifier=mod.name)
    ob.parent=root;created.append(ob)
    return ob
signpos=norm(0,.10,0)
cube('taxi_mount',(0,signpos.y,roof+.017),(.52,.20,.045),mats['checker'],.018)
cube('taxi_roof_sign',(0,signpos.y,roof+.105),(.47,.16,.15),mats['sign'],.025)
for direction in (-1,1):
    curve=bpy.data.curves.new('TAXI','FONT');curve.body='TAXI';curve.align_x='CENTER';curve.align_y='CENTER'
    curve.size=.115;curve.extrude=.0005;curve.materials.append(mats['checker'])
    ob=bpy.data.objects.new('taxi_lettering',curve);bpy.context.collection.objects.link(ob)
    ob.location=(0,signpos.y+direction*.081,roof+.108)
    ob.rotation_euler=(math.pi/2,0,0 if direction<0 else math.pi)
    bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);bpy.context.view_layer.objects.active=ob
    bpy.ops.object.convert(target='MESH');ob=bpy.context.object;ob.parent=root;created.append(ob)

# Find the body surface at the centre of each bumper for registration plates.
plate={}
for end,sgn,z in [('front',-1,.52),('rear',1,.70)]:
    rawz=z/scale+.00356
    candidates=[]
    for o in src('body','bumper_F','bumper_R','grille','trunk'):
        o.data.calc_loop_triangles()
        bvh=BVHTree.FromPolygons([o.matrix_world@v.co for v in o.data.vertices],
            [tuple(t.vertices) for t in o.data.loop_triangles],all_triangles=True)
        hit,_,_,_=bvh.ray_cast(Vector((0,sgn*5,rawz)),Vector((0,-sgn,0)),10)
        if hit is not None: candidates.append((normalize@hit).y)
    if not candidates: raise RuntimeError('Plate surface missing '+end)
    y=min(candidates) if sgn<0 else max(candidates)
    plate[end]={'height':z,'z':-y}
(OUTPUT/'polo_plates.json').write_text(json.dumps(plate))

bpy.ops.object.select_all(action='DESELECT')
for ob in created: ob.select_set(True)
bpy.context.view_layer.objects.active=root
target=OUTPUT/'polo_taxi.glb'
bpy.ops.export_scene.gltf(filepath=str(target),export_format='GLB',use_selection=True,
    export_animations=False,export_cameras=False,export_lights=False,export_yup=True)
with target.open('rb') as srcfile, gzip.open(str(target)+'.gz','wb',compresslevel=6) as out:
    out.write(srcfile.read())
target.unlink()
print('Prepared',str(target)+'.gz')
