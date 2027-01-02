"""Print bounds of an articulated vehicle for model development."""
import itertools,json,struct
from pathlib import Path
from split_scene import local,mul,point,IDENT
raw=(Path(__file__).resolve().parents[1]/'tools/cache/street_full.glb').read_bytes()
length=struct.unpack_from('<I',raw,12)[0]
g=json.loads(raw[20:20+length]);nodes=g['nodes']
root=next(i for i,n in enumerate(nodes) if n.get('name')=='SpawnCar2')
def visit(i,parent,depth):
    n=nodes[i];m=mul(parent,local(n))
    if 'mesh' in n:
        pts=[];mats=[]
        for p in g['meshes'][n['mesh']]['primitives']:
            a=g['accessors'][p['attributes']['POSITION']]
            if 'min' in a:
                pts.extend(point(m,q) for q in itertools.product(*zip(a['min'],a['max'])))
            if 'material' in p:mats.append(g['materials'][p['material']].get('name',''))
        if pts:
            lo=[round(min(q[k] for q in pts),2) for k in range(3)]
            hi=[round(max(q[k] for q in pts),2) for k in range(3)]
            print('VEHICLE',n.get('name'),lo,hi,','.join(mats[:3]))
    for c in n.get('children',[]):visit(c,m,depth+1)
for c in nodes[root].get('children',[]):visit(c,IDENT,1)
