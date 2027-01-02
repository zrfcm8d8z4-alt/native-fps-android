"""Software preview of two articulated car meshes for CI inspection."""
import base64,io,json,struct
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
from split_scene import local,mul,IDENT
raw=(Path(__file__).resolve().parents[1]/'tools/cache/street_full.glb').read_bytes()
length=struct.unpack_from('<I',raw,12)[0]
g=json.loads(raw[20:20+length]);binary=memoryview(raw)[28+length:]
nodes=g['nodes']
def values(index):
    a=g['accessors'][index];v=g['bufferViews'][a['bufferView']]
    dtype={5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']]
    components={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
    start=v.get('byteOffset',0)+a.get('byteOffset',0)
    item=np.dtype(dtype).itemsize
    return np.ndarray((a['count'],components),dtype=dtype,buffer=binary,offset=start,
                      strides=(v.get('byteStride',components*item),item))
def triangles(name):
    root=next(i for i,n in enumerate(nodes) if n.get('name')==name)
    out=[]
    def visit(i,parent):
        n=nodes[i];m=mul(parent,local(n));label=n.get('name','')
        if any(s in label for s in ('State','Contact','VariantRail')):return
        if 'mesh' in n:
            matrix=np.asarray(m).reshape(4,4).T
            for p in g['meshes'][n['mesh']]['primitives']:
                if p.get('mode',4)!=4:continue
                xyz=values(p['attributes']['POSITION']).astype(float)
                xyz=xyz@matrix[:3,:3].T+matrix[:3,3]
                ids=values(p['indices']).reshape(-1) if 'indices' in p else np.arange(len(xyz))
                if len(ids)%3:continue
                mat=g['materials'][p['material']].get('name','').lower() if 'material' in p else ''
                if 'glass' in mat:color=(48,78,94)
                elif 'tire' in mat or 'rubber' in mat:color=(31,34,37)
                elif 'paint' in mat:color=(70,125,155)
                elif 'lamp' in mat or 'lens' in mat:color=(180,73,55)
                elif 'chrome' in mat or 'rim' in mat:color=(151,158,160)
                else:color=(85,89,94)
                out.append((xyz[ids.reshape(-1,3)],np.array(color)))
        for c in n.get('children',[]):visit(c,m)
    for c in nodes[root].get('children',[]):visit(c,IDENT)
    return out
view=np.array([5.,3.,7.]);view/=np.linalg.norm(view)
right=np.cross([0,1,0],view);right/=np.linalg.norm(right)
up=np.cross(view,right)
light=np.array([-2.,5.,4.]);light/=np.linalg.norm(light)
canvas=Image.new('RGB',(800,300),(225,230,232));draw=ImageDraw.Draw(canvas)
for panel,name in enumerate(('SpawnCar2','SpawnCar3')):
    faces=[]
    for tris,color in triangles(name):
        projected=np.stack((tris@right,tris@up,tris@view),axis=-1)
        normal=np.cross(tris[:,1]-tris[:,0],tris[:,2]-tris[:,0])
        normal/=np.maximum(1e-8,np.linalg.norm(normal,axis=1,keepdims=True))
        brightness=.5+.5*np.abs(normal@light)
        for t,b in zip(projected,brightness):faces.append((float(t[:,2].mean()),t,tuple(np.clip(color*b,0,255).astype(int))))
    for _,t,c in sorted(faces,key=lambda v:v[0]):
        pts=[(panel*400+200+(p[0]-.0)*67,245-p[1]*67) for p in t]
        draw.polygon(pts,fill=c)
    draw.text((panel*400+12,12),name,fill=(20,30,40))
buf=io.BytesIO();canvas.save(buf,format='PNG',optimize=True)
encoded=base64.b64encode(buf.getvalue()).decode()
for i in range(0,len(encoded),3000):print('PREVIEW',encoded[i:i+3000])
