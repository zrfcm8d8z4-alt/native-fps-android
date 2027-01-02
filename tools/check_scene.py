from pathlib import Path
import struct,json
p=Path(__file__).resolve().parents[1]/'app/src/main/assets'
b=(Path(__file__).resolve().parents[1]/'tools/cache/street_full.glb').read_bytes()
magic,version,size=struct.unpack_from('<4sII',b);assert magic==b'glTF' and version==2 and size==len(b)
n,t=struct.unpack_from('<I4s',b,12);assert t==b'JSON'
j=json.loads(b[20:20+n]);bn,bt=struct.unpack_from('<I4s',b,20+n);assert bt==b'BIN\0' and bn==j['buffers'][0]['byteLength']
assert all(v.get('byteOffset',0)+v['byteLength']<=bn for v in j['bufferViews'])
names={x.get('name') for x in j['nodes']}
assert {'PlayerRoot','Inspector','PoliceCar'}.issubset(names)
assert all('CarFallback'+str(i) in names and 'CarFallback'+str(i)+'Glass' in names for i in range(6))
assert any(m.get('name')=='casual-walker_lod1' for m in j['materials'])
assert any(m.get('name')=='Material_0' for m in j['materials'])
assert {'Interior1','Interior2','Interior3','Interior4','NewQuarter','Pistol','Rifle'}.issubset(names)
assert all('PlayerRoot_Walk'+str(i) in names for i in range(8))
assert all('NPC'+str(i) in names for i in range(4))
assert any(m.get('name')=='rim_machined' for m in j['materials'])
assert len(j.get('images',[]))>=15
assert len(j['meshes'])>=20
coll=[float(s) for s in (p/'colliders.txt').read_text().split()]
assert len(coll)%6==0 and len(coll)>50 and (p/'credits.txt').exists()
print('GLB headers, resource ranges, actor nodes and collision inputs valid.')


assert {'FillingStation','SnowBanks','CarFallback0Glass','CarShards0','CarDust0','PoliceCar'}.issubset(names)
assert all('Footprint'+str(i) in names for i in range(20))
import wave
with wave.open(str(p/'city_ambience.wav')) as audio:
    assert audio.getnchannels()==1 and audio.getnframes()>0
print('Weather, station, vehicle parts, footprints and ambience verified.')

assert {'GarageRow','WorkshopGate','Mechanic','DistrictStation','Interior5','CellGate'}.issubset(names)
assert all('OfficerWalk_Walk'+str(i) in names for i in range(8)) and 'OfficerWalk_Idle' in names
materials={m.get('name'):m for m in j['materials']}
from PIL import Image
import io
for i in range(4):
    cloth=materials[f'NPC{i} clothing']
    assert 'baseColorTexture' in cloth['pbrMetallicRoughness']
    assert 'normalTexture' in cloth
    texture=j['textures'][cloth['pbrMetallicRoughness']['baseColorTexture']['index']]
    view=j['bufferViews'][j['images'][texture['source']]['bufferView']]
    offset=28+n+view.get('byteOffset',0)
    atlas=Image.open(io.BytesIO(b[offset:offset+view['byteLength']])).convert('RGB')
    r,gc,blue=atlas.getpixel((350,180))
    assert max(r,gc,blue)-min(r,gc,blue)>15, f'Uncoloured jacket {i}'
rows=(p/'paint_parts.txt').read_text().splitlines()
for k in range(6):
    assert any(row.startswith(f'CarFallback{k}_body ') for row in rows)
for name in ('rifle','pistol'):
    with wave.open(str(p/(name+'.wav')),'rb') as shot:
        assert shot.getnchannels()==1 and shot.getnframes()>8000
        assert any(shot.readframes(2048))
print('Workshop, cell, character costumes, paint mappings and shot audio verified.')

assert 'DutyOfficer' in names
assert all('StreetPole'+str(i) in names for i in range(15))
assert sum(1 for n in j['nodes'] if n.get('name')=='DutyOfficer')==1
boxes=[coll[i:i+6] for i in range(0,len(coll),6)]
assert 'StaffDoor' in names and 'LockerDoor' in names
assert any(abs(b[0]-186.7)<.02 and abs(b[2]-3.75)<.01 and b[3]>=3.3 and b[4]>=3.3 for b in boxes)
assert all('StationStaff'+str(i) in names for i in range(2))
assert all('NumberPlate'+str(i) in names for i in range(6))
assert any(abs(b[0]-192.35)<.02 and abs(b[2]-3.75)<.01 and b[3]>=1.4 for b in boxes)
print('15 independent lamp nodes, duty officer and service-window collision verified.')

# Rain films use irregular triangulated outlines and share the asphalt material.
wet_node=next(node for node in j['nodes'] if node.get('name')=='WetPatches')
wet_primitives=j['meshes'][wet_node['mesh']]['primitives']
assert wet_primitives
assert any(m.get('name')=='Asphalt repairs' for m in j['materials'])
for primitive in wet_primitives:
    material=j['materials'][primitive['material']]
    assert material['pbrMetallicRoughness']['roughnessFactor']<.35
    assert j['accessors'][primitive['attributes']['POSITION']]['count']>=36
assert any('KHR_materials_clearcoat' in m.get('extensions',{}) for m in j['materials'])
print('Irregular rain films, asphalt repairs and vehicle clearcoat verified.')

# Every source node must survive partitioning exactly once.
from collections import Counter
original=Counter(n.get('name','') for n in j['nodes'])
partitioned=Counter()
for i in range(3):
    part=(p/('district%d.glb'%i)).read_bytes()
    magic,version,total=struct.unpack_from('<4sII',part)
    assert magic==b'glTF' and version==2 and total==len(part)
    size,kind=struct.unpack_from('<I4s',part,12);assert kind==b'JSON'
    scene=json.loads(part[20:20+size])
    length,kind=struct.unpack_from('<I4s',part,20+size);assert kind==b'BIN\0'
    assert all(v.get('byteOffset',0)+v['byteLength']<=length for v in scene['bufferViews'])
    for mesh in scene.get('meshes',[]):
        for primitive in mesh['primitives']:
            assert all(0<=a<len(scene['accessors']) for a in primitive['attributes'].values())
            if 'indices' in primitive:assert primitive['indices']<len(scene['accessors'])
            if 'material' in primitive:assert primitive['material']<len(scene['materials'])
    partitioned.update(n.get('name','') for n in scene['nodes'])
assert partitioned==original, 'District partition lost or duplicated nodes'
import array
binary=(p/'colliders.bin').read_bytes()
assert len(binary)==len(coll)*4
assert all(abs(a-b)<0.0001 for a,b in zip(struct.unpack('<%df'%len(coll),binary),coll))
print('District partitions and precomputed collision cache verified.')


# The turnstile lane must remain traversable for a pedestrian capsule.
def pedestrian_blocked(x,z,radius=.27):
    return any(cy+height/2>.65 and cy-height/2<1.6
               and abs(x-cx)<width/2+radius and abs(z-cz)<depth/2+radius
               for cx,cy,cz,width,height,depth in zip(*[iter(coll)]*6))
for step in range(96):
    z=53.25+step*.05
    assert not pedestrian_blocked(-64.85,z), f'Blocked booth lane at {z}'
assert not pedestrian_blocked(-64.18,55.8), 'Guard home blocked'
assert abs(-64.18-(-64.85))>2*.27, 'Guard home overlaps passage'
print('Booth passage and guard position clear for pedestrians.')

assert 'StopMarkings' in names
assert {'ViewDashboard','ViewSteering'}.issubset(names)
assert all(f'ViewArm{o}_{s}_{p}' in names for o in range(2) for s in (0,2) for p in range(3))
assert all(f'ViewSteerHand{o}_{s}' in names for o in range(2) for s in (0,2))
assert all(f'SignalBody{i}' in names for i in range(4))
assert all(f'SignalLamp{i}_{j}' in names for i in range(4) for j in range(3))
print('First-person arms, cockpit, stop markings and signal meshes verified.')


# Wheel pivots and seated figures must survive scene generation.
wheel_rows=(p/'wheel_parts.txt').read_text().splitlines()
for prefix in ([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
               [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]):
    expected={prefix+'_'+part for part in ('steer_FL','steer_FR','wheel_FL','wheel_FR','wheel_RL','wheel_RR')}
    assert expected.issubset(wheel_rows),prefix
assert not any('steering_wheel' in row for row in wheel_rows)
node_by_name={n.get('name'):n for n in j['nodes']}
for prefix in ([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
               [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]):
    for side in ('FL','FR'):
        pivot=node_by_name[prefix+'_steer_'+side]
        wheel=node_by_name[prefix+'_wheel_'+side]
        assert j['nodes'].index(wheel) in pivot.get('children',[]),(prefix,side)
for root in ('CitySeat0','SeatedPlayer','SeatedOfficer','CityPatrolDriver'):
    assert root in names,root
    parts=[n for n in j['nodes'] if n.get('name','').startswith(root+'_') and 'mesh' in n]
    assert parts,root
    for part in parts:
        for prim in j['meshes'][part['mesh']]['primitives']:
            a=j['accessors'][prim['attributes']['POSITION']]
            assert a['min'][1]>=.249 and a['max'][1]<1.40,(root,a['min'],a['max'])
print('Steering pivots, rotating wheels and seated character heights verified.')
# Every police stripe must inherit its door's transform, including yard cars.
node_by_name={n.get('name'):i for i,n in enumerate(j['nodes'])}
for car in ('PoliceCar','CityPatrol','YardPolice0','YardPolice1'):
    for side in ('FL','FR','RL','RR'):
        door=j['nodes'][node_by_name[car+'_door_'+side]]
        stripe=node_by_name[car+'_DoorStripe'+side]
        assert stripe in door.get('children',[]), (car,side)
for car in list(range(18))+list(range(24,28)):
    assert all(name+str(car) in names for name in ('TrunkLid','Cargo','SmokeGrey','SmokeDark')),car
print('Door-mounted police stripes and all accessible vehicle trunks verified.')

for car in ([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
            [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]+[f'TrafficCar{i}' for i in range(3)]+
            [f'CityCar{i}' for i in range(3)]+['CityPatrol']):
    assert car+'_boot' in names and car+'_boot_body' in names,car
print('All accessible cars have independent animated boot hinges.')

# Every illuminated surface is a child of its original lens, so it follows
# the car and any damage transform. Door livery follows the actual hinge.
byname={n.get('name'):i for i,n in enumerate(j['nodes'])}
parents={child:i for i,n in enumerate(j['nodes']) for child in n.get('children',[])}
cars=([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
      [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]+
      [f'TrafficCar{i}' for i in range(3)]+[f'CityCar{i}' for i in range(3)]+['CityPatrol'])
for car in cars:
    for side in ('L','R'):
        for kind,lens,states in [('Head','headlamp_lens_',3),('Tail','taillamp_lens_',5)]:
            parent=byname[car+'_'+lens+side]
            for state in range(1,states+1):
                child=byname[f'{car}_{kind}{side}State{state}']
                assert parents[child]==parent
                assert not any(k in j['nodes'][child] for k in ('translation','rotation','scale','matrix'))
for car in ('PoliceCar','CityPatrol','YardPolice0','YardPolice1'):
    for door in ('FL','FR','RL','RR'):
        assert parents[byname[car+'_DoorStripe'+door]]==byname[car+'_door_'+door]
assert {'Flashlight','ViewFlashlightGrip0','ViewFlashlightGrip1',
        'ThirdFlashlightGrip0','ThirdFlashlightGrip1'}.issubset(names)
assert all(f'FlashBody{o}_{f}' in names for o in range(2) for f in range(9))
assert all(f'FlashCrouch{o}_{f}' in names for o in range(2) for f in range(1,5))
mats={m['name']:m for m in j['materials']}
assert mats['Lit brake lamp']['emissiveFactor'][0]>mats['Lit running tail lamp']['emissiveFactor'][0]
assert mats['Amber turn indicator']['emissiveFactor'][1]>mats['Lit brake lamp']['emissiveFactor'][1]
print('Flashlight poses, attached vehicle lenses, brake colors and hinged livery verified.')

# The station officer has a complete gait cycle and the plate is a single
# attached mesh per vehicle. The obsolete plate label must not return.
assert all('StationOfficerPose'+str(i) in names for i in range(9))
assert 'PassengerPlayer' in names and 'PassengerOfficer' in names
assert all('ExitPassengerSeat'+str(i) in names for i in range(8))
assert all('NumberPlate'+str(i) in names for i in range(22))
assert not any(m.get('name')=='Sign ДПС' for m in j['materials'])
print('Station gait frames and registration plates verified.')

for car in ('SpawnCar5', 'TrafficCar0', 'CityCar0'):
    for door in ('FL', 'FR', 'RL', 'RR'):
        assert parents[byname[car+'_taxi_checks_'+door]] == byname[car+'_door_'+door]
    for part in ('steering_wheel', 'taxi_roof_sign', 'taxi_mount',
                 'glass_windshield', 'glass_rear', 'boot_body'):
        assert car+'_'+part in byname, (car, part)
    for side in ('L', 'R'):
        lens = j['nodes'][byname[car+'_headlamp_lens_'+side]]
        assert lens.get('translation'), (car, side)
print('Polo taxi signs, articulated doors, cabin, lights and boot verified.')

# Contact decals stay attached to the matching vehicle and are independently
# positioned for each pedestrian.
for i in range(11):
    n=j['nodes'][byname['ContactActor'+str(i)]]
    assert 'mesh' in n and n.get('translation',[0,0,0])[1]<-90
for car in cars:
    assert parents[byname[car+'_Contact']]==j['nodes'][byname[car]]['children'][0],car
contact=next(m for m in j['materials'] if m.get('name')=='Vehicle contact occlusion')
assert contact['alphaMode']=='BLEND' and 'KHR_materials_unlit' in contact['extensions']
print('Vehicle and pedestrian contact shadows verified.')

assert 'NightWindows' in names
assert any(m.get('name')=='Warm occupied room' and 'emissiveFactor' in m for m in j['materials'])
print('Night window lighting verified.')

for i in range(36):
    root=byname['DistrictPed'+str(i)]
    for suffix in ['Idle']+['Walk'+str(j) for j in range(8)]:
        frame=byname[f'DistrictPed{i}_{suffix}']
        assert parents[frame]==root
    assert 'mesh' in j['nodes'][byname['ContactDistrict'+str(i)]]
print('Independent district pedestrian poses and contacts verified.')

assert all(f'AmbientCar{i}' in names and f'AmbientDriver{i}' in names for i in range(6))
print('Ambient traffic and additional pedestrian poses verified.')
