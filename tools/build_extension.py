#!/usr/bin/env python3
"""Generate the connected district meshes, collision boxes and road metadata."""
import json, math, random, struct, zlib
from pathlib import Path
from array import array
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'app/src/main/assets'
TILES=[(0,0,-1),(-1,0,0),(-2,0,1),(-2,-1,2),(-2,-2,3),(-1,-2,4),(0,-2,5),(0,-3,6),(-1,-1,3),(0,-1,8)]
DIRECTIONS=((1,0),(-1,0),(0,1),(0,-1))
def edges():
    # Keep the original district's existing road geometry intact.
    return [(i,j) for i,(x,z,_) in enumerate(TILES) for j,(u,v,_) in enumerate(TILES)
            if j>i and abs(x-u)+abs(z-v)==1 and (i!=0 or j==1)]
def png(w,h,pixels):
    def chunk(t,b):return struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b)&0xffffffff)
    raw=b''.join(b'\0'+bytes(pixels[y*w*3:(y+1)*w*3]) for y in range(h))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(raw,7))+chunk(b'IEND',b'')
def texture(kind):
    r=random.Random(822+kind);n=128;pix=[]
    base=[(62,65,66),(154,149,137),(132,77,58),(90,104,67),(74,77,77)][kind]
    for y in range(n):
        for x in range(n):
            noise=r.randrange(-13,14)
            if kind==2:
                xx=(x+(16 if (y//16)%2 else 0))%32
                if y%16<2 or xx<2: noise+=29
                else: noise+=((x//32+y//16*7)%7)-3
            if kind==0 and (x*7+y*13)%173==0:noise-=24
            pix.extend(max(0,min(255,c+noise)) for c in base)
    return png(n,n,pix)
class Mesh:
    def __init__(self):
        self.parts={};self.boxes=[]
    def quad(self,m,a,b,c,d,uv):
        p,n,t=self.parts.setdefault(m,(array('f'),array('f'),array('f')))
        v=[b[i]-a[i] for i in range(3)];w=[c[i]-a[i] for i in range(3)]
        normal=(v[1]*w[2]-v[2]*w[1],v[2]*w[0]-v[0]*w[2],v[0]*w[1]-v[1]*w[0])
        length=math.sqrt(sum(q*q for q in normal)) or 1
        normal=tuple(q/length for q in normal)
        for v,tc in ((a,(0,uv[1])),(b,(uv[0],uv[1])),(c,(uv[0],0)),(a,(0,uv[1])),(c,(uv[0],0)),(d,(0,0))):
            p.extend(v);n.extend(normal);t.extend(tc)
    def box(self,m,x,y,z,w,h,d,repeat=2,solid=False):
        a,b=x-w/2,x+w/2;c,e=y-h/2,y+h/2;f,g=z-d/2,z+d/2;q=self.quad
        q(m,(a,c,g),(b,c,g),(b,e,g),(a,e,g),(w/repeat,h/repeat))
        q(m,(b,c,f),(a,c,f),(a,e,f),(b,e,f),(w/repeat,h/repeat))
        q(m,(b,c,g),(b,c,f),(b,e,f),(b,e,g),(d/repeat,h/repeat))
        q(m,(a,c,f),(a,c,g),(a,e,g),(a,e,f),(d/repeat,h/repeat))
        q(m,(a,e,g),(b,e,g),(b,e,f),(a,e,f),(w/repeat,d/repeat))
        if solid:self.boxes.append((x,y,z,w,h,d))
    def save(self,path):
        blob=bytearray();views=[];access=[]
        def view(data,target=None):
            while len(blob)%4:blob.append(0)
            item={'buffer':0,'byteOffset':len(blob),'byteLength':len(data)}
            if target:item['target']=target
            blob.extend(data);views.append(item);return len(views)-1
        def acc(a,typ,dim):
            i=view(a.tobytes(),34962)
            item={'bufferView':i,'componentType':5126,'count':len(a)//dim,'type':typ}
            if typ=='VEC3' and dim==3:
                item['min']=[min(a[i::3]) for i in range(3)]
                item['max']=[max(a[i::3]) for i in range(3)]
            access.append(item);return len(access)-1
        prim=[]
        for m,(p,n,t) in self.parts.items():
            prim.append({'attributes':{'POSITION':acc(p,'VEC3',3),'NORMAL':acc(n,'VEC3',3),'TEXCOORD_0':acc(t,'VEC2',2)},'material':m})
        imgs=[{'bufferView':view(texture(i)),'mimeType':'image/png'} for i in range(5)]
        materials=[]
        for i in range(5):
            materials.append({'name':['Asphalt','Concrete','Brick','Ground','Roof'][i],
              'pbrMetallicRoughness':{'baseColorTexture':{'index':i},'metallicFactor':0,'roughnessFactor':[.72,.88,.86,1,.85][i]}})
        for name,col,rough,metal in [('Paint',[.75,.71,.55,1],.8,0),('Glass',[.11,.18,.23,1],.22,.3),('Metal',[.19,.21,.21,1],.48,.65),('Leaf',[.16,.27,.075,1],.95,0),('Wood',[.25,.14,.065,1],.9,0),('Window light',[.5,.34,.15,1],.4,0)]:
            materials.append({'name':name,'pbrMetallicRoughness':{'baseColorFactor':col,'roughnessFactor':rough,'metallicFactor':metal}})
        materials[-1]['emissiveFactor']=[.11,.067,.025]
        doc={'asset':{'version':'2.0','generator':'District'},'scene':0,'scenes':[{'nodes':[0]}],
         'nodes':[{'mesh':0}],'meshes':[{'primitives':prim}],'materials':materials,'images':imgs,
         'textures':[{'source':i,'sampler':0} for i in range(5)],
         'samplers':[{'magFilter':9729,'minFilter':9987,'wrapS':10497,'wrapT':10497}],
         'buffers':[{'byteLength':len(blob)}],'bufferViews':views,'accessors':access}
        js=json.dumps(doc,separators=(',',':')).encode();js+=b' '*((-len(js))%4);blob+=b'\0'*((-len(blob))%4)
        path.write_bytes(struct.pack('<III',0x46546c67,2,28+len(js)+len(blob))+struct.pack('<II',len(js),0x4e4f534a)+js+struct.pack('<II',len(blob),0x004e4942)+blob)
def build(i):
    gx,gz,_=TILES[i];x,z=gx*140,gz*140-14;m=Mesh();b=m.box;r=random.Random(i*891)
    if i==0:
        b(0,-61,-.04,-14,18,.06,9.4,3)
        return m
    b(3,x,-.18,gz*140,140,.20,140,4)
    links=[j if a==i else a for a,j in edges() if a==i or j==i]
    # Road strips stop at the edge shared with an adjacent district.
    for j in links:
        xx,zz,_=TILES[j];dx=xx-gx;dz=zz-gz
        if dx:
            b(0,x+dx*35,-.025,z,70,.06,9.4,3)
            for k in range(10,65,6):b(5,x+dx*k,.012,z,2.4,.012,.12,1)
            for side in (-1,1):b(1,x+dx*39,.035,z+side*5.7,62,.13,1.8,2)
        else:
            b(0,x,-.025,z+dz*35,9.4,.06,70,3)
            for k in range(10,65,6):b(5,x,.012,z+dz*k,.12,.012,2.4,1)
            for side in (-1,1):b(1,x+side*5.7,.035,z+dz*39,1.8,.13,62,2)
    b(0,x,-.022,z,12,.06,12,3)
    for sx in (-1,1):
        for sz in (-1,1):
            bx=x+sx*29;bz=z+sz*25
            kind=(i+int(sx>0)+int(sz>0))%5
            w=15 if kind==2 else 20;d=14 if kind==2 else 18
            h=5 if kind==2 else (8 if kind==3 else r.choice([13,17,21]))
            mat=2 if kind in (0,2) else 1
            b(mat,bx,h/2,bz,w,h,d,2,True)
            b(4,bx,h+.18,bz,w+.5,.36,d+.5,2)
            # Facade windows and frames on the street-facing sides.
            for floor in range(1,max(2,int(h/3))):
                yy=floor*2.9
                for off in range(-int(w/2)+2,int(w/2)-1,3):
                    glass=10 if r.random()<.14 else 6
                    b(5,bx+off,yy,bz-sz*(d/2+.03),1.5,1.65,.10,1)
                    b(glass,bx+off,yy+.03,bz-sz*(d/2+.10),1.22,1.38,.05,1)
                    b(1,bx+off,yy-.85,bz-sz*(d/2+.19),1.7,.14,.4,1)
                for off in range(-int(d/2)+2,int(d/2)-1,4):
                    b(6,bx-sx*(w/2+.04),yy,bz+off,.10,1.45,1.5,1)
            b(6,bx,1.2,bz-sz*(d/2+.08),1.4,2.4,.15,1)
            b(1,bx,2.5,bz-sz*(d/2+.6),2.6,.18,1.3,1)
            for t in range(3):
                tx=x+sx*(11+t*4);tz=z+sz*(12+r.random()*4)
                b(9,tx,1.3,tz,.22,2.6,.22,1,True)
                b(8,tx,3.0,tz,2.3,1.6,2.3,1)
    return m
def main():
    OUT.mkdir(parents=True,exist_ok=True);coll=[]
    for i in range(len(TILES)):
        m=build(i);m.save(OUT/('extension%d.glb'%i));coll.extend(m.boxes)
    (OUT/'extension_colliders.bin').write_bytes(b''.join(struct.pack('<6f',*b) for b in coll))
    print('Generated',len(TILES),'district meshes and',len(coll),'colliders')
if __name__=='__main__':main()
