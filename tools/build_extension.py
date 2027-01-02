#!/usr/bin/env python3
"""Generate the connected district meshes, collision boxes and road metadata."""
import json, math, random, struct, zlib
from pathlib import Path
from array import array
from functools import lru_cache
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
@lru_cache(maxsize=5)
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
@lru_cache(maxsize=5)
def surface_detail(kind):
    # Wrap the height field when deriving tangent normals so tile edges match.
    n=128;r=random.Random(921+kind);height=[]
    for y in range(n):
        row=[]
        for x in range(n):
            grain=r.uniform(-.12,.12)
            broad=.055*math.sin(2*math.pi*x/32)*math.cos(2*math.pi*y/32)
            if kind==2:
                joint=y%16<2 or (x+(16 if (y//16)%2 else 0))%32<2
                h=(-.55 if joint else .20)+grain*.5
            else:
                h=grain*(1.3 if kind==0 else .7)+broad
            row.append(h)
        height.append(row)
    normal=[];arm=[]
    for y in range(n):
        for x in range(n):
            dx=(height[y][(x+1)%n]-height[y][(x-1)%n])*.5
            dy=(height[(y+1)%n][x]-height[(y-1)%n][x])*.5
            scale=2.0 if kind==2 else 1.1
            v=(-dx*scale,dy*scale,1);length=math.sqrt(sum(q*q for q in v))
            normal.extend(round(127.5*(q/length+1)) for q in v)
            rough=max(.5,min(1.,(.82,.92,.89,.98,.89)[kind]+height[y][x]*.08))
            arm.extend((255,round(rough*255),255))
    return png(n,n,normal),png(n,n,arm)
class Mesh:
    def __init__(self):
        self.parts={};self.boxes=[];self.wet=None;self.night=None
    def quad(self,m,a,b,c,d,uv):
        p,n,t=self.parts.setdefault(m,(array('f'),array('f'),array('f')))
        v=[b[i]-a[i] for i in range(3)];w=[c[i]-a[i] for i in range(3)]
        normal=(v[1]*w[2]-v[2]*w[1],v[2]*w[0]-v[0]*w[2],v[0]*w[1]-v[1]*w[0])
        length=math.sqrt(sum(q*q for q in normal)) or 1
        normal=tuple(q/length for q in normal)
        for v,tc in ((a,(0,uv[1])),(b,(uv[0],uv[1])),(c,(uv[0],0)),(a,(0,uv[1])),(c,(uv[0],0)),(d,(0,0))):
            p.extend(v);n.extend(normal);t.extend(tc)
    def patch(self,m,x,z,rx,rz,y,rng):
        p,n,t=self.parts.setdefault(m,(array('f'),array('f'),array('f')))
        points=[]
        for k in range(12):
            a=2*math.pi*k/12;r=rng.uniform(.78,1.05)
            points.append((x+rx*r*math.cos(a),y,z+rz*r*math.sin(a)))
        for k in range(12):
            for v in ((x,y,z),points[(k+1)%12],points[k]):
                p.extend(v);n.extend((0,1,0));t.extend((v[0]/3,v[2]/3))
    def vertex(self,m,p,n,uv):
        pos,norm,tex=self.parts.setdefault(m,(array('f'),array('f'),array('f')))
        pos.extend(p);norm.extend(n);tex.extend(uv)
    def tube(self,m,a,b,r0,r1,sides=8):
        axis=[b[i]-a[i] for i in range(3)]
        length=math.sqrt(sum(v*v for v in axis));axis=[v/length for v in axis]
        ref=(0,1,0) if abs(axis[1])<.9 else (1,0,0)
        u=[axis[1]*ref[2]-axis[2]*ref[1],axis[2]*ref[0]-axis[0]*ref[2],axis[0]*ref[1]-axis[1]*ref[0]]
        norm=math.sqrt(sum(v*v for v in u));u=[v/norm for v in u]
        v=[axis[1]*u[2]-axis[2]*u[1],axis[2]*u[0]-axis[0]*u[2],axis[0]*u[1]-axis[1]*u[0]]
        def ring(k,end):
            t=2*math.pi*k/sides;d=[u[i]*math.cos(t)+v[i]*math.sin(t) for i in range(3)]
            c=a if end==0 else b;r=r0 if end==0 else r1
            return tuple(c[i]+r*d[i] for i in range(3)),tuple(d),(k/sides,end)
        for k in range(sides):
            for point in (ring(k,0),ring(k+1,0),ring(k+1,1),ring(k,0),ring(k+1,1),ring(k,1)):
                self.vertex(m,*point)
    def canopy(self,m,x,y,z,rx,ry,rz):
        # Shared smooth normals give the crown volume without alpha overdraw.
        def sample(i,j):
            a=2*math.pi*i/8;b=math.pi*j/5
            d=(math.sin(b)*math.cos(a),math.cos(b),math.sin(b)*math.sin(a))
            p=(x+rx*d[0],y+ry*d[1],z+rz*d[2])
            n=(d[0]/rx,d[1]/ry,d[2]/rz);l=math.sqrt(sum(v*v for v in n))
            return p,tuple(v/l for v in n),(i/8,j/5)
        for j in range(5):
            for i in range(8):
                for v in (sample(i,j),sample(i+1,j),sample(i+1,j+1),sample(i,j),sample(i+1,j+1),sample(i,j+1)):
                    self.vertex(m,*v)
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
        def primitives(parts):
            prim=[]
            for m,(p,n,t) in parts.items():
                prim.append({'attributes':{'POSITION':acc(p,'VEC3',3),'NORMAL':acc(n,'VEC3',3),'TEXCOORD_0':acc(t,'VEC2',2)},'material':m})
            return prim
        meshes=[{'primitives':primitives(self.parts)}];nodes=[{'mesh':0}]
        if self.wet is not None and self.wet.parts:
            meshes.append({'primitives':primitives(self.wet.parts)})
            nodes.append({'name':'WetDistrict','mesh':1})
        if self.night is not None and self.night.parts:
            meshes.append({'primitives':primitives(self.night.parts)})
            nodes.append({'name':'NightDistrict','mesh':len(meshes)-1})
        imgs=[{'bufferView':view(texture(i)),'mimeType':'image/png'} for i in range(5)]
        for i in range(5):
            normal,arm=surface_detail(i)
            imgs.extend(({'bufferView':view(normal),'mimeType':'image/png'},
                         {'bufferView':view(arm),'mimeType':'image/png'}))
        materials=[]
        for i in range(5):
            materials.append({'name':['Asphalt','Concrete','Brick','Ground','Roof'][i],
              'pbrMetallicRoughness':{'baseColorTexture':{'index':i},'metallicFactor':0,'roughnessFactor':[.72,.88,.86,1,.85][i]}})
        for i in range(5):
            materials[i]['normalTexture']={'index':5+2*i,'scale':.68}
            pbr=materials[i]['pbrMetallicRoughness']
            pbr['metallicRoughnessTexture']={'index':6+2*i};pbr['roughnessFactor']=1.
        for name,col,rough,metal in [('Paint',[.75,.71,.55,1],.8,0),('Glass',[.11,.18,.23,1],.22,.3),('Metal',[.19,.21,.21,1],.48,.65),('Leaf',[.16,.27,.075,1],.95,0),('Wood',[.25,.14,.065,1],.9,0),('Window light',[.5,.34,.15,1],.4,0)]:
            materials.append({'name':name,'pbrMetallicRoughness':{'baseColorFactor':col,'roughnessFactor':rough,'metallicFactor':metal}})
        materials[-1]['emissiveFactor']=[.11,.067,.025]
        materials.append({'name':'Wet asphalt','pbrMetallicRoughness':{
            'baseColorTexture':{'index':0},'baseColorFactor':[.72,.74,.76,1],
            'metallicFactor':0,'roughnessFactor':.22}})
        materials[11]['normalTexture']={'index':5,'scale':.42}
        for name,col,emit in [('Warm room',[.32,.20,.095,1],[.74,.39,.14]),
                              ('Cool room',[.19,.25,.29,1],[.34,.49,.59])]:
            materials.append({'name':name,'pbrMetallicRoughness':{'baseColorFactor':col,'roughnessFactor':.35},
                              'emissiveFactor':emit})
        materials.extend([
            {'name':'Stop sign red','pbrMetallicRoughness':{'baseColorFactor':[.55,.025,.018,1],'roughnessFactor':.55}},
            {'name':'Reflective white','pbrMetallicRoughness':{'baseColorFactor':[.85,.85,.77,1],'roughnessFactor':.6}}])
        doc={'asset':{'version':'2.0','generator':'District'},'scene':0,'scenes':[{'nodes':list(range(len(nodes)))}],
         'nodes':nodes,'meshes':meshes,'materials':materials,'images':imgs,
         'textures':[{'source':i,'sampler':0} for i in range(len(imgs))],
         'samplers':[{'magFilter':9729,'minFilter':9987,'wrapS':10497,'wrapT':10497}],
         'buffers':[{'byteLength':len(blob)}],'bufferViews':views,'accessors':access}
        js=json.dumps(doc,separators=(',',':')).encode();js+=b' '*((-len(js))%4);blob+=b'\0'*((-len(blob))%4)
        path.write_bytes(struct.pack('<III',0x46546c67,2,28+len(js)+len(blob))+struct.pack('<II',len(js),0x4e4f534a)+js+struct.pack('<II',len(blob),0x004e4942)+blob)
def stop_sign(m,cx,cz,dx,dz):
    # Face the approaching lane, outside the sidewalk.
    px=cx+dx*14+dz*7.3;pz=cz+dz*14-dx*7.3
    m.box(7,px,1.06,pz,.10,2.12,.10,1,True)
    normal=(dx,0,dz);right=(dz,0,-dx);height=2.32
    def point(u,v,depth):
        return (px+right[0]*u+dx*depth,height+v,pz+right[2]*u+dz*depth)
    def disk(material,r,depth,back=False):
        for k in range(8):
            a=2*math.pi*(k+.5)/8;b=2*math.pi*(k+1.5)/8
            tri=[point(0,0,depth),point(r*math.cos(a),r*math.sin(a),depth),
                 point(r*math.cos(b),r*math.sin(b),depth)]
            if back:tri.reverse()
            n=tuple(-v for v in normal) if back else normal
            for p in tri:m.vertex(material,p,n,(0,0))
    disk(7,.47,-.025,True);disk(15,.47,.03);disk(14,.415,.035)
    glyphs={'S':('111','100','111','001','111'),'T':('111','010','010','010','010'),
            'O':('111','101','101','101','111'),'P':('111','101','111','100','100')}
    cell=.037
    for letter,ch in enumerate('STOP'):
        for row,line in enumerate(glyphs[ch]):
            for col,bit in enumerate(line):
                if bit!='1':continue
                u=(letter*4+col-7)*cell;v=(2-row)*cell
                m.quad(15,point(u,v,.04),point(u+cell,v,.04),
                       point(u+cell,v+cell,.04),point(u,v+cell,.04),(1,1))

def build(i):
    gx,gz,_=TILES[i];x,z=gx*140,gz*140-14;m=Mesh();b=m.box;r=random.Random(i*891)
    if i==0:
        b(0,-61,-.04,-14,18,.06,9.4,3)
        return m
    b(3,x,-.18,gz*140,140,.20,140,4)
    links=[j if a==i else a for a,j in edges() if a==i or j==i]
    # Road strips stop at the edge shared with an adjacent district.
    m.wet=Mesh();m.night=Mesh();wet_rng=random.Random(6001+i)
    for j in links:
        xx,zz,_=TILES[j];dx=xx-gx;dz=zz-gz
        stop_sign(m,x,z,dx,dz)
        # Zebra crossings connect both sidewalks at each junction approach.
        for stripe in range(-4,5):
            if dx:b(5,x+dx*10,.016,z+stripe*.95,2.1,.012,.44,1)
            else:b(5,x+stripe*.95,.016,z+dz*10,.44,.012,2.1,1)
        for k in (19,42,59):
            if dx:m.wet.patch(11,x+dx*k,z+wet_rng.choice((-2.6,2.6)),1.45,.52,.008,wet_rng)
            else:m.wet.patch(11,x+wet_rng.choice((-2.6,2.6)),z+dz*k,.52,1.45,.008,wet_rng)
        if dx:
            b(0,x+dx*35,-.025,z,70,.06,9.4,3)
            for k in range(10,65,6):b(5,x+dx*k,.012,z,2.4,.012,.12,1)
            for side in (-1,1):b(1,x+dx*39,.035,z+side*5.7,62,.13,1.8,2,True)
        else:
            b(0,x,-.025,z+dz*35,9.4,.06,70,3)
            for k in range(10,65,6):b(5,x,.012,z+dz*k,.12,.012,2.4,1)
            for side in (-1,1):b(1,x+side*5.7,.035,z+dz*39,1.8,.13,62,2,True)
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
                    lit=r.random()<.14
                    b(5,bx+off,yy,bz-sz*(d/2+.03),1.5,1.65,.10,1)
                    b(6,bx+off,yy+.03,bz-sz*(d/2+.10),1.22,1.38,.05,1)
                    if lit:
                        xx=bx+off;zz=bz-sz*(d/2+.129);lo=yy+.03-.685;hi=yy+.03+.685
                        left=(xx-.605,lo,zz);right=(xx+.605,lo,zz)
                        top_r=(xx+.605,hi,zz);top_l=(xx-.605,hi,zz)
                        if sz<0:m.night.quad(12+(floor%4==0),left,right,top_r,top_l,(1,1))
                        else:m.night.quad(12+(floor%4==0),right,left,top_l,top_r,(1,1))
                    b(1,bx+off,yy-.85,bz-sz*(d/2+.19),1.7,.14,.4,1)
                for off in range(-int(d/2)+2,int(d/2)-1,4):
                    b(6,bx-sx*(w/2+.04),yy,bz+off,.10,1.45,1.5,1)
            b(6,bx,1.2,bz-sz*(d/2+.08),1.4,2.4,.15,1)
            b(1,bx,2.5,bz-sz*(d/2+.6),2.6,.18,1.3,1)
            # Drainpipes, balconies and wall-mounted AC units face the street.
            front=bz-sz*d/2
            m.tube(7,(bx+sx*(w/2-.22),.15,front-sz*.12),
                     (bx+sx*(w/2-.22),h,front-sz*.12),.065,.065,7)
            if h>10:
                for floor in range(1,int(h/3)):
                    yy=floor*2.9
                    if (i+floor+int(sx>0))%3==0:
                        b(1,bx,yy-.85,front-sz*.55,2.5,.18,1.15,1)
                        b(1,bx,yy-.43,front-sz*1.04,2.5,.68,.10,1)
                        b(7,bx,yy-.05,front-sz*1.04,2.55,.07,.07,1)
                    if floor%2==0:
                        b(5,bx+3,yy-.62,front-sz*.23,.68,.43,.42,1)
                        for rib in range(3):
                            b(7,bx+3,yy-.73+rib*.11,front-sz*.45,.54,.022,.03,1)
            for t in range(3):
                # Keep the outer canopy clear of the building footprint.
                tx=x+sx*(11+t*3);tz=z+sz*(12+r.random()*4)
                height=2.8+wet_rng.random()*1.25
                b(9,tx,1.3,tz,.22,2.6,.22,1,True)
                for branch in range(3):
                    a=branch*2*math.pi/3+t
                    ex=tx+math.cos(a)*.72;ez=tz+math.sin(a)*.72
                    m.tube(9,(tx,2.0,tz),(ex,height,ez),.10,.045,6)
                    m.canopy(8,ex,height+.34,ez,.93,1.03,.96)
                m.canopy(8,tx,height+.82,tz,1.10,1.05,1.1)
    return m
def main():
    OUT.mkdir(parents=True,exist_ok=True);coll=[]
    for i in range(len(TILES)):
        m=build(i);m.save(OUT/('extension%d.glb'%i));coll.extend(m.boxes)
    (OUT/'extension_colliders.bin').write_bytes(b''.join(struct.pack('<6f',*b) for b in coll))
    print('Generated',len(TILES),'district meshes and',len(coll),'colliders')
if __name__=='__main__':main()
