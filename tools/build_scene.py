#!/usr/bin/env python3
import copy
"""Offline GLB generator for an original Russian residential block. No game assets copied."""
import argparse, array, hashlib, io, json, math, os, random, struct, urllib.request
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter
P=argparse.ArgumentParser(); P.add_argument('--download',action='store_true'); args=P.parse_args()
random.seed(1729)
base=Path(__file__).resolve().parents[1]
out=base/'app/src/main/assets';out.mkdir(parents=True,exist_ok=True)
cache=base/'tools/cache';cache.mkdir(parents=True,exist_ok=True)
g={'asset':{'version':'2.0','generator':'District original procedural scene'},'scene':0,'scenes':[{'nodes':[]}],'nodes':[],'meshes':[],'materials':[],'accessors':[],'bufferViews':[],'buffers':[{}],'images':[],'textures':[],'samplers':[{'magFilter':9729,'minFilter':9987,'wrapS':10497,'wrapT':10497}]}
blob=bytearray(); groups={}; colliders=[]; credits=['DISTRICT — Original procedural environment and models.']
def append(data,target=None,stride=None):
    while len(blob)%4:blob.append(0)
    v={'buffer':0,'byteOffset':len(blob),'byteLength':len(data)}
    if target:v['target']=target
    if stride:v['byteStride']=stride
    blob.extend(data);g['bufferViews'].append(v);return len(g['bufferViews'])-1
def accessor(data,typ,n,component,target=None,limits=None):
    v=append(data,target);a={'bufferView':v,'componentType':component,'count':n,'type':typ}
    if limits:a['min'],a['max']=limits
    g['accessors'].append(a);return len(g['accessors'])-1
def tex(data,mime='image/jpeg'):
    bv=append(data);g['images'].append({'bufferView':bv,'mimeType':mime})
    g['textures'].append({'source':len(g['images'])-1,'sampler':0});return len(g['textures'])-1
def jpg(img):
    f=io.BytesIO();img.convert('RGB').save(f,'JPEG',quality=90);return f.getvalue()
def get_url(url):
    name=hashlib.sha256(url.encode()).hexdigest()
    f=cache/name
    if not f.exists():
        req=urllib.request.Request(url,headers={'User-Agent':'DistrictPrototype/0.1 (CC0 asset import for Android game)'})
        with urllib.request.urlopen(req,timeout=18) as r:
            data=r.read(30*1024*1024+1)
        if len(data)>30*1024*1024:raise ValueError('Asset exceeds cap')
        f.write_bytes(data)
    return f.read_bytes()
def poly_info(asset):
    return json.loads(get_url('https://api.polyhaven.com/files/'+asset))
def remote_tex(asset,key):
    if not args.download:return None
    try:
        if asset not in metadata:metadata[asset]=poly_info(asset)
        maps=metadata[asset]
        aliases={'diff':['diffuse','Diffuse','diff','Color','col'],'nor_gl':['nor_gl','Normal','normal'],'arm':['arm','ARM','AO_Rough_Metal']}[key]
        item=next((maps[k].get('1k') for k in aliases if k in maps and maps[k].get('1k')),None)
        if not item:
            print('Map unavailable',asset,key,'available:',list(maps));return None
        f=item.get('jpg') or item.get('png')
        if not f:return None
        img=Image.open(io.BytesIO(get_url(f['url']))).convert('RGB')
        return tex(jpg(img))
    except Exception as e:
        print('Optional material',asset,key, str(e)[:120]);return None
metadata={}
def grains(color,kind):
    size=512;rng=random.Random(100+sum(color));img=Image.new('RGB',(size,size))
    p=img.load();coarse=Image.new('L',(32,32));coarse.putdata([rng.randrange(90,165) for _ in range(1024)])
    coarse=coarse.resize((size,size),Image.Resampling.BICUBIC)
    c=coarse.load()
    for y in range(size):
        for x in range(size):
            delta=(c[x,y]-128)*.45+rng.gauss(0,9 if kind=='asphalt' else 5)
            p[x,y]=tuple(max(0,min(255,int(v+delta))) for v in color)
    d=ImageDraw.Draw(img)
    if kind=='asphalt':
        for i in range(40):
            x,y=rng.randint(0,511),rng.randint(0,511)
            pts=[(x,y)]
            for j in range(5):x+=rng.randint(-18,20);y+=rng.randint(3,28);pts.append((x,y))
            d.line(pts, fill=(57,57,54),width=rng.choice([1,1,2]))
    if kind=='paving':
        for y in range(0,512,64):
            d.line((0,y,512,y),fill=(83,83,79),width=2)
            for x in range(-64,512,128):
                xx=x+(64 if (y//64)%2 else 0);d.line((xx,y,xx,y+64),fill=(81,81,76),width=2)
    if kind=='brick':
        for y in range(0,512,43):
            d.line((0,y,512,y),fill=(131,118,104),width=3)
            for x in range(-80,512,128):
                xx=x+(64 if y//43%2 else 0);d.line((xx,y,xx,y+43), fill=(127,113,102),width=3)
    return tex(jpg(img))
def mat(name,color,rough=.8,metal=0,texture=None,normal=None,arm=None,emissive=None):
    p={'baseColorFactor':list(color)+[1],'metallicFactor':metal,'roughnessFactor':rough}
    if texture is not None:p['baseColorTexture']={'index':texture}
    if arm is not None:p['metallicRoughnessTexture']={'index':arm}
    m={'name':name,'pbrMetallicRoughness':p}
    if normal is not None:m['normalTexture']={'index':normal,'scale':.65}
    if arm is not None:m['occlusionTexture']={'index':arm,'strength':.55}
    if emissive:
        peak=max(1.,max(emissive))
        m['emissiveFactor']=[v/peak for v in emissive]
        if peak>1:
            m['extensions']={'KHR_materials_emissive_strength':{'emissiveStrength':peak}}
            if 'KHR_materials_emissive_strength' not in g.setdefault('extensionsUsed',[]):g['extensionsUsed'].append('KHR_materials_emissive_strength')
    g['materials'].append(m);return len(g['materials'])-1
def surface(name,asset,color,kind):
    t=remote_tex(asset,'diff');n=remote_tex(asset,'nor_gl') if t is not None else None;a=remote_tex(asset,'arm') if t is not None else None
    if t is None:t=grains(color,kind)
    else:credits.append('CC0 Poly Haven: https://polyhaven.com/a/'+asset)
    return mat(name,(.85,.85,.85),1,0,t,n,a)
# Bundled CC0 photographic PBR maps. Builds fail if the bundle is incomplete.
import zipfile
surface_maps=zipfile.ZipFile(base/'tools/assets/surfaces.zip')
def bundled_surface(name,asset,rough=1):
    def image(key):return tex(surface_maps.read(asset+'/'+key+'.jpg'))
    return mat(name,(.85,.85,.85),rough,0,image('diff'),image('nor_gl'),image('arm'))
    # Maps are embedded directly in the output GLB.
asphalt=bundled_surface('Weathered asphalt','asphalt_02')
wall=bundled_surface('Weathered concrete','concrete_wall_001')
basewall=mat('Weathered foundation',(.39,.38,.35),.95,texture=grains((168,162,150),'concrete'))
brick=bundled_surface('Warm brick','brick_wall_001')
pavement=bundled_surface('Sidewalk concrete','concrete_wall_001',.9)
soil=bundled_surface('Grass and soil','grass_path_2')
credits.extend('CC0 Poly Haven: https://polyhaven.com/a/'+a for a in ('asphalt_02','concrete_wall_001','brick_wall_001','grass_path_2'))
white=mat('Road paint / frames',(.81,.8,.71),.84)
yellow=mat('Crosswalk ochre',(.87,.64,.10),.85)
curb=mat('Concrete edging',(.50,.49,.45),.9)
black=mat('Dark steel',(.035,.043,.046),.5,.4)
rubber=mat('Rubber',(.026,.029,.03),.97)
steel=mat('Galvanized metal',(.34,.38,.39),.42,.65)
window_mats=[mat('Glass '+str(i),c,.22,.15) for i,c in enumerate([(.095,.135,.17),(.13,.19,.225),(.19,.235,.25),(.095,.12,.14),(.24,.22,.19)])]
window_glint=mat('Glass light reflection',(.31,.38,.42),.34,.1)
night_warm=mat('Warm occupied room',(.32,.20,.095),.35,emissive=(.74,.39,.14))
night_cool=mat('Cool occupied room',(.19,.25,.29),.35,emissive=(.34,.49,.59))
roof=mat('Bitumen roof',(.105,.11,.105),.93)
bark=mat('Bark',(.18,.12,.075),.95,texture=grains((147,119,89),'concrete'))
foliage=[mat('Leaves '+str(i),col,.91) for i,col in enumerate([(.115,.23,.065),(.19,.29,.085),(.22,.35,.095),(.13,.28,.10),(.29,.38,.13)])]
for material in foliage:g['materials'][material]['doubleSided']=True
red=mat('Tail lamp',(.6,.026,.012),.25,0,emissive=(.04,0,0))
headlamp=mat('Head light',(.74,.79,.80),.18,.1,emissive=(.10,.10,.08))
chrome=mat('Trim',(.60,.62,.62),.2,.92)
cloth=mat('Dark blue jacket',(.065,.105,.15),.9,texture=grains((170,175,184),'concrete'))
jeans=mat('Dark denim',(.09,.12,.17),.95)
skin=mat('Skin',(.55,.35,.235),.7)
hair=mat('Hair',(.06,.046,.032),.88)
shoe=mat('Shoes',(.05,.051,.056),.85)
light=mat('Lamp glass',(.88,.9,.82),.25,emissive=(.1,.1,.07))
def sign(text,bg,fg=(240,240,230)):
    img=Image.new('RGB',(1024,256),bg); d=ImageDraw.Draw(img); 
    try: font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',94)
    except: font=ImageFont.load_default()
    box=d.textbbox((0,0),text,font=font);d.text(((1024-box[2])/2,(256-box[3])/2),text,fill=fg,font=font)
    return mat('Sign '+text,(1,1,1),.7,texture=tex(jpg(img)))
market_sign=sign('ПРОДУКТЫ',(33,77,47))
address_sign=sign('УЛ. СЕВЕРНАЯ • 8',(31,59,103))
plate=sign('А 642 МР 77',(220,220,212),(28,33,35))
cross_sign=sign('▲',(20,73,170))
def bucket(group,material):
    return groups.setdefault(group,{}).setdefault(material,([],[],[],[]))
def tri(group,material,points,uvs=None,normal=None):
    p,n,u,idx=bucket(group,material);k=len(p)//3
    if normal is None:
        a=[points[1][i]-points[0][i] for i in range(3)];b=[points[2][i]-points[0][i] for i in range(3)]
        v=(a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]);l=math.sqrt(sum(i*i for i in v)) or 1;normal=tuple(i/l for i in v)
    p.extend(points[0]+points[1]+points[2]); n.extend(sum(normal,()) if isinstance(normal[0],tuple) else normal*3); u.extend(sum(uvs or [(0,0),(1,0),(1,1)],()));idx.extend([k,k+1,k+2])
def quad(group,m,a,b,c,d,uv=(1,1),norm=None):
    sx,sy=uv
    tri(group,m,[a,b,c],[(0,sy),(sx,sy),(sx,0)],norm)
    tri(group,m,[a,c,d],[(0,sy),(sx,0),(0,0)],norm)
def box(group,m,x,y,z,w,h,d,repeat=1,solid=False):
    x0,x1=x-w/2,x+w/2;y0,y1=y-h/2,y+h/2;z0,z1=z-d/2,z+d/2
    a=(x0,y0,z0);b=(x1,y0,z0);c=(x1,y1,z0);e=(x0,y1,z0)
    A=(x0,y0,z1);B=(x1,y0,z1);C=(x1,y1,z1);E=(x0,y1,z1)
    quad(group,m,b,a,e,c,(w/repeat,h/repeat))
    quad(group,m,A,B,C,E,(w/repeat,h/repeat))
    quad(group,m,a,A,E,e,(d/repeat,h/repeat))
    quad(group,m,B,b,c,C,(d/repeat,h/repeat))
    quad(group,m,e,E,C,c,(d/repeat,w/repeat))
    quad(group,m,a,b,B,A,(w/repeat,d/repeat))
    if solid:colliders.append((x,y,z,w,h,d))
def cyl(group,m,x,y,z,r,h,segments=16,axis='y'):
    def pt(i,end):
        t=i*2*math.pi/segments; a=r*math.cos(t);b=r*math.sin(t)
        if axis=='x':return (x+end*h/2,y+a,z+b)
        return (x+a,y+end*h/2,z+b)
    for i in range(segments):
        a,b,c,d=pt(i,-1),pt(i+1,-1),pt(i+1,1),pt(i,1)
        if axis=='x':
            quad(group,m,a,b,c,d)
            tri(group,m,[(x-h/2,y,z),b,a]);tri(group,m,[(x+h/2,y,z),d,c])
        else:
            quad(group,m,b,a,d,c)
            tri(group,m,[(x,y-h/2,z),a,b]);tri(group,m,[(x,y+h/2,z),c,d])
def ellipsoid(group,m,x,y,z,rx,ry,rz,seg=12,rings=8):
    def p(i,j):
        a=i*math.pi/rings;t=j*2*math.pi/seg
        return (x+rx*math.sin(a)*math.cos(t),y+ry*math.cos(a),z+rz*math.sin(a)*math.sin(t))
    def normal(v):
        n=((v[0]-x)/rx**2,(v[1]-y)/ry**2,(v[2]-z)/rz**2)
        l=math.sqrt(sum(i*i for i in n)) or 1
        return tuple(i/l for i in n)
    def smooth(a,b,c):
        tri(group,m,[a,b,c],normal=(normal(a),normal(b),normal(c)))
    for i in range(rings):
        for j in range(seg):
            a,b,c,d=p(i,j),p(i+1,j),p(i+1,j+1),p(i,j+1)
            if i==0:smooth(a,c,b)
            elif i==rings-1:smooth(a,d,b)
            else:smooth(a,d,c);smooth(a,c,b)
def face_panel(group,m,x,y,z,w,h,side):
    if side==1:quad(group,m,(x-w/2,y-h/2,z),(x+w/2,y-h/2,z),(x+w/2,y+h/2,z),(x-w/2,y+h/2,z))
    else:quad(group,m,(x+w/2,y-h/2,z),(x-w/2,y-h/2,z),(x-w/2,y+h/2,z),(x+w/2,y+h/2,z))
# Road, courtyards, sidewalk and markings
box('Ground',soil,0,-.17,0,144,.32,144,3)
box('Road',asphalt,0,.005,0,10,.06,140,5)
box('Road',asphalt,0,.009,-14,140,.06,8,5)
for s in (-1,1):
    # Break the sidewalk and curb at the transverse carriageway.
    for lo,hi in ((-35.5,-18.),(-10.,50.)):
        box('Road',pavement,s*6.2,.053,(lo+hi)/2,2.4,.15,hi-lo,1.3,solid=True)
        box('Road',curb,s*5.10,.08,(lo+hi)/2,.18,.18,hi-lo,1,solid=True)
    # A zebra across the road connects the two sidewalk ends at each side.
    for j in range(12):
        box('Road',white if j%2==0 else yellow,s*6.2,.053,-17.65+j*.65,2.25,.008,.37)
    box('Road',asphalt,s*9.6,.02,17,4.2,.065,42,4)
    for z in range(-30,49,6):box('Road',white,s*7.7,.064,z,.10,.006,2.5)
for z in range(-47,48,7):
    if z>-35 and abs(z+14)>7 and abs(z-1)>4:box('Road',white,0,.042,z,.095,.006,3.8)
for x in range(-46,46,6):
    if abs(x)>7:box('Road',white,x,.045,-14,3.5,.006,.10)
for z in (-20.5,-8,2):
    for i in range(15):
        box('Road',white if i%2==0 else yellow,-4.55+i*.65,.044,z,.37,.008,2.7)
joint=mat('Paving joints',(.22,.215,.20),.97)
for side in (-1,1):
    for zz in range(-35,49):
        if not -18<=zz<=-10:box('Paving joints',joint,side*6.2,.131,zz,2.18,.006,.018)
    for xx in (5.65,6.22,6.78):
        for lo,hi in ((-35.5,-18.),(-10.,50.)):
            box('Paving joints',joint,side*xx,.131,(lo+hi)/2,.014,.006,hi-lo)
for z in (-32,-5,19,40):
    for s in (-1,1):
        box('Path',pavement,s*14,.03,z,14,.075,1.7,1.3,solid=True)
# Panel apartment buildings. Front and back detailed, entrances, balconies, beams and air conditioners.
def building(group,x,z,w,d,floors,style=0):
    h=floors*2.85+.80
    box(group,wall if style!=1 else brick,x,h/2,z,w,h,d,2,True)
    box(group,basewall,x,.46,z,w+.10,.9,d+.10,1.4)
    box(group,roof,x,h+.13,z,w+.38,.30,d+.38,2)
    for signZ in [-1,1]:
        zz=z+signZ*(d/2+.035)
        for floor in range(floors):
            yy=1.95+floor*2.85
            box(group,basewall,x, floor*2.85+.85,zz,w+.08,.075,.09,2)
            count=int(w/2.5)
            for j in range(count):
                xx=x-w/2+1.35+j*(w-2.7)/max(1,count-1)
                if floor==0 and j in [count//2]:continue
                box(group,basewall,xx,yy,zz,1.46,1.60,.07)
                box(group,white,xx,yy,zz+signZ*.055,1.34,1.48,.055)
                face_panel(group,random.choice(window_mats),xx,yy,zz+signZ*.09,1.21,1.35,signZ)
                if (j*17+floor*11+int(x)*3+signZ)%13<2:
                    lit=night_cool if (j+floor)%4==0 else night_warm
                    face_panel('NightWindows',lit,xx,yy,zz+signZ*.096,1.20,1.34,signZ)
                box(group,white,xx,yy,zz+signZ*.102,.055,1.35,.04)
                box(group,white,xx,yy+.29,zz+signZ*.103,1.2,.05,.04)
                box(group,curb,xx,yy-.79,zz+signZ*.12,1.50,.095,.31,1)
                if (j+floor)%5==0:
                    face_panel(group,window_glint,xx+.25,yy+.33,zz+signZ*.112,.18,.52,signZ)
                if floor>0 and j%4==1:
                    bz=zz+signZ*.68
                    box(group,curb,xx,yy-.92,bz,1.88,.17,1.15,1)
                    box(group,basewall,xx,yy-.45,bz+signZ*.58,1.86,.70,.09,1)
                    box(group,steel,xx,yy-.13,bz+signZ*.58,1.94,.075,.07)
                    for dx in [-.91,.91]:box(group,steel,xx+dx,yy-.44,bz,.055,.86,1.17)
                if floor>0 and (j*7+floor)%11==0:
                    box(group,white,xx+.82,yy-.52,zz+signZ*.16,.58,.42,.3)
                    for i in range(5):box(group,black,xx+.82,yy-.66+i*.06,zz+signZ*.34,.45,.025,.02)
        doorx=x;doorz=zz+signZ*.10
        box(group,black,doorx,1.13,doorz,1.72,2.26,.12)
        box(group,steel,doorx,1.15,doorz+signZ*.08,1.53,2.12,.08)
        box(group,black,doorx,1.23,doorz+signZ*.15,.66,.82,.04)
        box(group,chrome,doorx+.55,1.03,doorz+signZ*.17,.08,.23,.04)
        box(group,curb,doorx,.30,doorz+signZ*.55,2.5,.30,1.1,solid=True)
        box(group,curb,doorx,.12,doorz+signZ*1.1,2.6,.24,.8,solid=True)
        box(group,roof,doorx,2.6,doorz+signZ*.72,2.55,.14,1.5)
        if signZ==1:face_panel(group,address_sign,doorx+2.35,2.18,doorz+.05,1.80,.42,1)
    # End facades, narrow window strips and panel seams.
    for signX in [-1,1]:
        xx=x+signX*(w/2+.055)
        for f in range(floors):
            yy=1.95+f*2.85
            for zz in [z-d*.26,z+d*.26]:
                box(group,white,xx,yy,zz,.07,1.42,1.28)
                box(group,random.choice(window_mats),xx+signX*.05,yy,zz,.04,1.28,1.16)
                if (f*7+int(zz)*3+signX)%11<2:
                    lx=xx+signX*.073
                    lo_a=(lx,yy-.635,zz-.575);lo_b=(lx,yy-.635,zz+.575)
                    hi_b=(lx,yy+.635,zz+.575);hi_a=(lx,yy+.635,zz-.575)
                    if signX>0:quad('NightWindows',night_warm,lo_b,lo_a,hi_a,hi_b)
                    else:quad('NightWindows',night_cool,lo_a,lo_b,hi_b,hi_a)
                box(group,white,xx+signX*.08,yy,zz,.04,1.28,.05)
            box(group,basewall,xx,f*2.85+.85,z,.09,.075,d,2)
for i,(x,z,w,d,f,s) in enumerate([(-26,23,24,12,5,0),(27,22,25,11,5,1),(-27,-34,24,12,6,0),(26,-34,23,13,5,0),(-32,-1,16,10,3,1)]):
    building('Block'+str(i),x,z,w,d,f,s)
# Detailed facade additions: rain pipes, entrance lighting and balcony railings.
for bi,(bx,bz,bw,bd,bf,bs) in enumerate([(-26,23,24,12,5,0),(27,22,25,11,5,1),(-27,-34,24,12,6,0),(26,-34,23,13,5,0),(-32,-1,16,10,3,1)]):
    group='Block'+str(bi)
    for side in (-1,1):
        zz=bz+side*(bd/2+.18)
        for xx in (bx-bw/2+.35,bx+bw/2-.35):
            cyl(group,steel,xx,bf*2.85/2,zz,.065,bf*2.85,12)
        box(group,light,bx,2.38,zz+side*.23,.26,.12,.19)
        for f in range(1,bf):
            for j in range(int(bw/2.5)):
                if j%4!=1:continue
                xx=bx-bw/2+1.35+j*(bw-2.7)/max(1,int(bw/2.5)-1)
                for k in range(7):
                    box(group,steel,xx-.84+k*.28,1.95+f*2.85-.40,zz+side*1.10,.025,.66,.025)
# Solid stop bars, set back from the intersection on each approach.
for x,z,w,d in ((2.5,-6.1,4.75,.34),(-2.5,-22.5,4.75,.34),
                 (-8.4,-11.65,.34,4.45),(8.4,-16.35,.34,4.45)):
    box('StopMarkings',white,x,.052,z,w,.008,d)
# Traffic signal housings with separate named lamp meshes.
signal_colors=[mat('Signal red',(.65,.015,.008),.25,emissive=(.7,.01,.005)),mat('Signal amber',(.8,.35,.01),.25,emissive=(.8,.32,.01)),mat('Signal green',(.015,.65,.08),.25,emissive=(.01,.7,.08))]
for i,(xx,zz,side) in enumerate([(5.7,-6.1,1),(-5.7,-22.5,-1),(-8.4,-9.7,1),(8.4,-18.3,-1)]):
    cyl('SignalBody'+str(i),steel,xx,1.9,zz,.075,3.8,16)

    box('SignalBody'+str(i),black,xx,3.35,zz,.32,.95,.25)
    for j,m in enumerate(signal_colors):
        yy=3.65-j*.30
        if i<2:
            ellipsoid('SignalLamp%d_%d'%(i,j),m,xx,yy,zz+side*.14,.105,.105,.045,16,8)
            box('SignalBody'+str(i),black,xx,yy+.12,zz+side*.18,.26,.045,.18)
        else:
            face=-1 if i==2 else 1
            ellipsoid('SignalLamp%d_%d'%(i,j),m,xx+face*.19,yy,zz,.045,.105,.105,16,8)
            box('SignalBody'+str(i),black,xx+face*.21,yy+.12,zz,.18,.045,.26)

# One-storey local shop, recessed storefront and canopy.
box('Shop',brick,25,2.1,-1,16,4.2,8,2,True)
box('Shop',roof,25,4.25,-1,16.3,.25,8.4)
for xx in [19.3,22.0,28.0,30.7]:
    box('Shop',black,xx,1.7,3.06,2.30,2.5,.11)
    face_panel('Shop',window_mats[1],xx,1.7,3.14,2.13,2.36,1)
    box('Shop',steel,xx,1.7,3.19,.06,2.36,.06)
box('Shop',black,25,1.35,3.11,2.55,2.7,.12)
face_panel('Shop',window_mats[2],25,1.38,3.195,2.35,2.5,1)
box('Shop',chrome,25,1.38,3.24,.06,2.5,.08)
face_panel('Shop',market_sign,25,3.5,3.15,7.2,1.05,1)
box('Shop',pavement,25,.07,4.0,17,.14,2.3,1)
box('Shop',roof,25,2.94,3.65,7.6,.12,1.45)
# Organic trees: branched trunks and thousands of two-sided, shaped leaves.
def branch(group,a,b,r0,r1,steps=9):
    vec=tuple(b[i]-a[i] for i in range(3));l=math.sqrt(sum(v*v for v in vec));axis=tuple(v/l for v in vec)
    cross=lambda v,w:(v[1]*w[2]-v[2]*w[1],v[2]*w[0]-v[0]*w[2],v[0]*w[1]-v[1]*w[0])
    u=cross(axis,(0,0,1));ul=math.sqrt(sum(v*v for v in u));u=tuple(v/ul for v in u);v=cross(axis,u)
    def p(i,base,r):
        t=i*2*math.pi/steps;return tuple(base[k]+r*(u[k]*math.cos(t)+v[k]*math.sin(t)) for k in range(3))
    for i in range(steps):quad(group,bark,p(i,a,r0),p(i+1,a,r0),p(i+1,b,r1),p(i,b,r1))
def leaf(group,center,scale,m):
    x,y,z=center;a=random.uniform(0,math.tau);b=random.uniform(-1,1)
    ux,uy,uz=math.cos(a),b*.5,math.sin(a);vx,vy,vz=-math.sin(a),random.uniform(-.45,.45),math.cos(a)
    A=(x-ux*scale,y-uy*scale,z-uz*scale);B=(x+vx*scale*.56,y+vy*scale*.56,z+vz*scale*.56)
    C=(x+ux*scale,y+uy*scale,z+uz*scale);D=(x-vx*scale*.56,y-vy*scale*.56,z-vz*scale*.56);M=(x,y+scale*.23,z)
    tri(group,m,[A,B,M]);tri(group,m,[B,C,M]);tri(group,m,[C,D,M]);tri(group,m,[D,A,M])
for i,(x,z) in enumerate([(12,31),(-12,33),(12,23),(-12,22),(12,12),(-13,10),(15,-4),(-13,-3),(15,-24),(-15,-27),(20,13),(-13,44),(40,12),(-42,10),(-41,-22),(-13,-42),(13,-42)]):
    group='Trees'+str(i//3);ht=random.uniform(4.7,6.6)
    branch(group,(x,0,z),(x+.10,ht*.90,z-.08),.21,.035,12)
    colliders.append((x,1.25,z,.55,2.5,.55))
    for j in range(13):
        t=j*2.399;rad=random.uniform(.7,1.9);cx=x+math.cos(t)*rad;cz=z+math.sin(t)*rad;cy=ht*.72+random.uniform(-.65,.85)
        branch(group,(x,ht*random.uniform(.32,.54),z),(cx,cy,cz),.08,.015,8)
        for k in range(118):
            theta=random.uniform(0,math.tau);u=random.uniform(-1,1);rho=random.random()**.34;rr=math.sqrt(1-u*u)*rho
            center=(cx+math.cos(theta)*rr*1.10,cy+u*rho*.87,cz+math.sin(theta)*rr*1.10)
            leaf(group,center,random.uniform(.085,.18),random.choice(foliage))
# Metal street lighting, crossing signs, bollards.
pole_index=0
for s in [-1,1]:
    for z in [-39,-20,9,30,44]:
        x=s*5.75
        if z==-39:x=s*11.25;z=-45
        pole_group='StreetPole'+str(pole_index);pole_index+=1
        cyl(pole_group,steel,x,2.55,z,.075,5.1,12)
        box(pole_group,steel,x-s*.60,5.02,z,1.35,.11,.12)
        box(pole_group,black,x-s*1.25,4.99,z,.52,.16,.32)
        box(pole_group,light,x-s*1.25,4.89,z,.43,.045,.25)
for s,z in [(-1,2.8),(1,-9.6)]:
    x=s*5.6;cyl('Traffic signs',steel,x,1.4,z,.055,2.8,12)
    colliders.append((x,1.4,z,.18,2.8,.18))
    box('Traffic signs',black,x,2.40,z,.62,.62,.06)
    face_panel('Traffic signs',cross_sign,x,2.40,z+.039,.56,.56,1)
    face_panel('Traffic signs',cross_sign,x,2.40,z-.039,.56,.56,-1)
for x,z in [(16,33),(-15,33),(17,-22),(-17,-22)]:
    for s in [-1,1]:
        box('Benches',steel,x+s*.8,.30,z,.09,.52,.48)
    for j in range(4):box('Benches',bark,x,.60,z-.26+j*.17,1.9,.095,.14)
    for j in range(3):box('Benches',bark,x,.75+j*.15,z+.39,1.9,.11,.09)
# Collision shapes are independent of the detailed visual models.
car_positions=[(9.4,32),(-9.4,26),(9.4,18),(-9.4,12),(9.4,-1),(-9.4,39)]
for x,z in car_positions:colliders.append((x,.68,z,2.05,1.36,4.55))
# Separate glass fragments and road dust for each playable vehicle.
glassChip=mat('Broken safety glass',(.22,.32,.35),.36,.18)
dust=mat('Road dust',(.20,.17,.12),.95)
for k,(cx,cz) in enumerate([(9.4,32),(-9.4,26),(9.4,18),(-9.4,12),(9.4,-1),(-9.4,39)]):
    for side in (-1,1):
        for j in range(13):
            zz=cz-1.10+j*.17;xx=cx+side*.785
            tri('CarShards'+str(k),glassChip,[(xx,.875,zz),(xx,.875,zz+.12),(xx-side*.025,.90+random.random()*.09,zz+.06)])
        for j in range(22):
            zz=cz+random.uniform(-1.6,1.6);yy=random.uniform(.38,.57);xx=cx+side*.946
            quad('CarDust'+str(k),dust,(xx,yy,zz),(xx,yy+.018,zz+.04),(xx,yy+.023,zz+.15),(xx,yy,zz+.12))
# Lukoil station, set back from the cross street. The entrance connects to
# the forecourt without putting dispensers or canopy columns on a traffic lane.
concrete=mat('Station concrete',(.34,.35,.33),.83,texture=grains((145,143,134),'concrete'))
stationGreen=mat('Lukoil red fascia',(.72,.025,.045),.42,.15)
stationSign=sign('ЛУКОЙЛ',(177,18,35))
def panel_texture(kind):
    img=Image.new('RGB',(512,512));pix=img.load();rng=random.Random(925 if kind=='tile' else 162)
    for y in range(512):
        for x in range(512):
            d=rng.gauss(0,3.2)
            if kind=='tile':
                seam=x%128<3 or y%128<3
                base=(113,119,119) if seam else (192,194,185)
            else:
                seam=y%128<2
                base=(104,112,119) if seam else (153,161,165)
            pix[x,y]=tuple(max(0,min(255,int(c+d))) for c in base)
    return tex(jpg(img))
ceramic=mat('Glazed ceramic tile',(.80,.80,.77),.44,texture=panel_texture('tile'))
painted=mat('Powder coated panels',(.67,.70,.72),.62,.12,texture=panel_texture('metal'))
box('FillingStation',concrete,47,.025,-26,20,.10,16,2)
box('FillingStation',asphalt,40,.012,-21.5,5,.065,9,4)
for xx in (39,55):
    for zz in (-32,-20):
        box('FillingStation',painted,xx,1.65,zz,.24,3.3,.24,solid=True)
        box('FillingStation',steel,xx,.18,zz,.43,.24,.43)
        box('FillingStation',yellow,xx,.42,zz,.26,.10,.26)
box('FillingStation',painted,47,3.45,-26,17,.28,13)
box('FillingStation',stationGreen,47,3.65,-26,17.2,.30,13.2)
face_panel('FillingStation',stationSign,47,3.65,-19.38,3.2,.32,1)
for xx in (41,43,45,47,49,51,53):
    box('FillingStation',steel,xx,3.29,-26,.045,.04,12)
for i,xx in enumerate((43.5,50.5)):
    zz=-26
    box('FillingStation',curb,xx,.13,zz,1.0,.12,1.8)
    box('FillingStation',white,xx,.93,zz,.72,1.55,.62,solid=True)
    for facing in (-1,1):
        front=zz+facing*.325
        box('FillingStation',black,xx,1.28,front,.55,.34,.035)
        face_panel('FillingStation',sign('000.00',(28,43,42),(160,220,170)),xx,1.31,front+facing*.023,.47,.16,facing)
        box('FillingStation',stationGreen,xx,.70,front,.66,.29,.035)
        face_panel('FillingStation',sign(str(i+1),(177,18,35)),xx,1.61,front+facing*.024,.30,.20,facing)
        for k in range(3):
            box('FillingStation',white,xx-.16+k*.16,1.03,front+facing*.022,.095,.07,.018)
    # Hoses and nozzle holsters are attached to the sides of each dispenser.
    for side in (-1,1):
        sx=xx+side*.41
        box('FillingStation',rubber,sx,.87,zz,.055,.92,.065)
        box('FillingStation',rubber,sx+side*.10,.43,zz,.23,.055,.065)
        box('FillingStation',rubber,sx+side*.20,.72,zz,.055,.57,.065)
        box('FillingStation',steel,sx+side*.18,1.02,zz,.11,.21,.09)
        box('FillingStation',stationGreen,sx+side*.18,1.07,zz,.075,.12,.085)
for xx in (42,47,52):
    box('FillingStation',light,xx,3.25,-26,1.3,.045,.46)
box('FillingStation',painted,37,2.0,-19,.85,4,.32)
box('FillingStation',stationGreen,37,3.75,-19,.9,.5,.36)
face_panel('FillingStation',stationSign,37,3.75,-18.80,.8,.34,1)
for i,label in enumerate(('АИ-92','АИ-95','ДТ')):
    face_panel('FillingStation',sign(label,(30,33,36)),37,3.1-i*.48,-18.82,.76,.35,1)
box('FuelShopExterior',ceramic,47,1.65,-35.8,9,3.3,4,2,True)
box('FuelShopExterior',stationGreen,47,3.4,-35.8,9.2,.35,4.2)
face_panel('FuelShopExterior',stationSign,47,2.95,-33.76,3,.4,1)
box('FuelShopExterior',black,47,1.1,-33.74,1.6,2.2,.06)
for xx in (44.4,49.6):
    box('FuelShopExterior',black,xx,1.55,-33.74,2.8,1.7,.05)
    box('FuelShopExterior',window_mats[1],xx,1.55,-33.70,2.63,1.55,.025)
    for dx in (-.88,0,.88):
        box('FuelShopExterior',steel,xx+dx,1.55,-33.68,.045,1.65,.04)
box('FuelShopExterior',steel,47.55,1.05,-33.67,.045,.30,.05)
box('FuelShopExterior',concrete,47,.10,-33.35,2.1,.16,.75,solid=True)
for xx in (41.9,52.1):
    box('FillingStation',yellow,xx,.46,-30,.13,.86,.13,solid=True)
# Avoid flat rectangular wet overlays: they can look like loose glass at night.
# Reusable footprints are initially below ground.
for i in range(20):
    name='Footprint'+str(i)
    box(name,shoe,0,0,0,.105,.004,.26)
# Snow banks follow the outer pavement edge and taper into its surface.
from snow_banks import bank_triangles
snow=mat('Packed snow',(.76,.80,.81),.94,texture=grains((215,223,225),'concrete'))
for side in (-1,1):
    for zz in range(-43,44,5):
        if abs(zz+14)<7:continue
        xx=side*7.15
        pts=[]
        for k in range(10):
            ang=2*math.pi*k/10
            pts.append((xx+math.cos(ang)*random.uniform(.32,.68),.16,zz+math.sin(ang)*random.uniform(1.7,2.4)))
        if zz < -33 or any(abs(zz-crossing)<3.5 for crossing in (-20.5,-8,2)):continue
        center=side*6.92
        outline=[(center+(x-xx)*.52,zz+(z-zz)*.68) for x,y,z in pts]
        for vertices in bank_triangles(center,zz,outline,.127,.10+abs(math.sin(zz*1.7))*.045):
            positions=[v[0] for v in vertices]
            normals=tuple(v[1] for v in vertices)
            uv=[(p[0]*1.3,p[2]*1.3) for p in positions]
            tri('SnowBanks',snow,positions,uv,normals)
# Parked traffic police vehicle, original generic livery.
colliders.append((-9.4,.68,6,2.05,1.36,4.55))
police_blue=mat('Police blue stripe',(.025,.12,.55),.32)
box('PoliceLivery',black,-9.4,1.437,6,1.12,.07,.29)
for xx in (-9.8,-9.0):
    box('PoliceLivery',rubber,xx,1.391,6,.16,.045,.22)
bar_red=mat('Red lightbar lens',(.36,.012,.02),.22)
bar_blue=mat('Blue lightbar lens',(.012,.035,.40),.22)
led_red=mat('Red LED strobe',(1,.015,.025),.24,emissive=(.65,.008,.012))
led_blue=mat('Blue LED strobe',(.025,.16,1),.24,emissive=(.008,.055,.75))
for side,lens,led,name in [(-1,bar_red,led_red,'BeaconRedMesh'),(1,bar_blue,led_blue,'BeaconBlueMesh')]:
    bx=-9.4+side*.28
    box('PoliceLivery',lens,bx,1.528,6,.53,.13,.28)
    for k in range(5):
        for zz in (-.146,.146):
            box(name,led,bx+(k-2)*.095,1.528,6+zz,.073,.075,.014)
    box(name,led,bx+side*.269,1.528,6,.014,.075,.20)
box('PoliceLivery',black,-9.4,1.528,6,.045,.13,.28)
# Neighboring quarter, connected to the existing main road.
box('NewQuarter',asphalt,0,.01,51,140,.06,8,4)
for side in (-1,1):
    box('NewQuarter',pavement,side*6.2,.055,59,2.4,.15,22,1.3,solid=True)
    box('NewQuarter',curb,side*5.1,.08,59,.18,.18,22,solid=True)
for k,(xx,zz,ww,dd,ff) in enumerate([(-27,62,22,10,4),(27,62,22,10,5),(-60,23,12,22,4),(60,23,12,22,4)]):
    building('NewBlock'+str(k),xx,zz,ww,dd,ff,k%2)
for xx in range(-65,66,7):
    if abs(xx)>6:box('NewQuarter',white,xx,.049,51,3.5,.008,.10)
for xx in (-44,-12,12,44):
    pole_group='StreetPole'+str(pole_index);pole_index+=1
    cyl(pole_group,steel,xx,2.6,55,.07,5.2)
    box(pole_group,light,xx,5.1,55,.5,.1,.3)
corner_sign=sign('МАГАЗИН',(45,75,60))
face_panel('NewQuarter',corner_sign,-25,2.8,56.94,4,.65,-1)
# Roundabout at the former northern building site.
cyl('Roundabout',asphalt,0,.025,-45,10.2,.06,96)
cyl('Roundabout',curb,0,.12,-45,3.8,.24,64)
cyl('Roundabout',pavement,0,.25,-45,3.55,.10,64)
# Sidewalk follows the outside of the two-lane ring, leaving road entrances clear.
def ring_point(r,a,y):
    return (r*math.cos(a),y,-45+r*math.sin(a))
for k in range(120):
    a=math.tau*k/120;b=math.tau*(k+1)/120;m=(a+b)/2
    x=11.25*math.cos(m);z=-45+11.25*math.sin(m)
    if abs(x)<7.1 or z<-50.4:continue
    quad('RoundaboutWalk',pavement,ring_point(10.3,a,.15),ring_point(10.3,b,.15),
         ring_point(12.3,b,.15),ring_point(12.3,a,.15),(.8,2),(0,1,0))
    quad('RoundaboutWalk',curb,ring_point(10.2,a,.055),ring_point(10.2,b,.055),
         ring_point(10.3,b,.15),ring_point(10.3,a,.15))
    quad('RoundaboutWalk',curb,ring_point(12.3,a,.15),ring_point(12.3,b,.15),
         ring_point(12.3,b,.015),ring_point(12.3,a,.015))

colliders.append((0,.14,-45,7.2,.28,7.2))
for k in range(32):
    a=math.tau*k/32;b=a+math.tau/32*.52
    quad('Roundabout',white,ring_point(6.95,a,.066),ring_point(6.95,b,.066),
         ring_point(7.05,b,.066),ring_point(7.05,a,.066),(1,1),(0,1,0))
# Northern residential street within the existing playable boundary.
box('NorthStreet',asphalt,0,.012,-55,128,.065,7,4)
for xx in range(-60,61,6):
    box('NorthStreet',white,xx,.052,-55,3,.008,.10)
for xx in (-48,-24,24,48):
    box('NorthStreet',pavement,xx,.055,-59.2,18,.15,1.5,1.3,solid=True)
    building('NorthBlock'+str(xx),xx,-65,17,8,3 if xx<0 else 4,int(xx>0))
# Workshop fronts face the approach from the cross street at z=51.
garagePaint=mat('Garage enamel',(.14,.28,.24),.55,.28)
box('GarageYard',asphalt,30,.02,43,32,.08,12,3)
for idx,xx in enumerate((16,23,30,37,44)):
    group='GarageRow'
    for side in (-1,1):
        box(group,basewall,xx+side*3.35,1.65,38,.22,3.3,8,2,True)
    box(group,basewall,xx,1.65,34,6.8,3.3,.25,2,True)
    box(group,roof,xx,3.4,38,7,.2,8.4)
    door='WorkshopGate' if xx==30 else group
    box(door,garagePaint,xx,1.52,42,6.42,3.04,.16,2,True)
    for yy in (.43,.95,1.47,1.99,2.51):
        box(door,steel,xx,yy,42.09,6.36,.025,.02)
face_panel('GarageRow',sign('АВТОСЕРВИС',(42,79,61)),30,3.18,42.13,3.2,.38,1)
# Workshop equipment kept along walls, leaving the central vehicle bay clear.
workBlue=mat('Workshop blue steel',(.045,.15,.25),.55,.55)
workRed=mat('Tool cabinet red',(.48,.045,.035),.48,.5)
workRubber=mat('Workshop tire rubber',(.035,.035,.038),.95)
workWood=mat('Workbench wood',(.32,.23,.14),.88)
workOil=mat('Oil container',(.72,.48,.06),.72)
group='GarageRow'
box(group,workWood,32.55,.88,35.7,1.05,.14,2.4,1,True)
for zz in (34.75,36.65):
    for xx in (32.15,32.95):box(group,steel,xx,.42,zz,.09,.84,.09)
box(group,workBlue,32.98,1.48,35.7,.09,1.0,2.4)
for zz in (34.95,35.3,35.65,36,36.35):
    box(group,steel,32.91,1.48,zz,.07,.38,.045)
    box(group,steel,32.88,1.65,zz,.09,.08,.15)
box(group,workRed,27.15,.55,35.1,.72,1.1,1.05,1,True)
for yy in (.25,.46,.67,.88):
    box(group,steel,27.53,yy,35.1,.04,.045,.65)
for yy in (.35,.95,1.55,2.15):
    box(group,workBlue,27.05,yy,37.25,.65,.08,2.0)
    for zz in (36.65,37.25,37.85):
        box(group,workOil,27.05,yy+.19,zz,.32,.30,.34)
        box(group,steel,27.05,yy+.36,zz,.12,.06,.12)
for zz in (36.3,38.2):
    for yy in (.16,.46,.76):
        cyl(group,workRubber,32.8,yy,zz,.38,.28)
        cyl(group,steel,32.8,yy+.145,zz,.19,.015)
box(group,workRed,27.35,.24,39.7,.7,.25,1.1)
box(group,steel,27.35,.42,39.7,.48,.12,.55)
box(group,light,30,3.22,35.4,2.2,.07,.20)
box(group,light,30,3.22,40.0,2.2,.07,.20)
box('GarageRow',light,30,3.25,38,1.7,.08,.28)
building('DistrictStation',-46,61,13,9,2,0)
face_panel('DistrictStation',sign('ПОЛИЦИЯ',(28,61,110)),-46,3.0,56.42,4.4,.58,-1)
# Restricted police motor pool adjacent to the station.
box('PoliceYard',asphalt,-61,.025,61,15,.10,14)
for xx in (-68.5,-53.5):
    box('PoliceYard',steel,xx,1.25,61,.16,2.5,14,solid=True)
box('PoliceYard',steel,-61,1.25,68,15,2.5,.16,solid=True)
for xx,width in ((-67.45,2.1),(-63.8,.4),(-56,5)):
    box('PoliceYard',steel,xx,1.25,54,width,2.5,.16,solid=True)
# Street-side pedestrian turnstile at the booth entrance.
box('GuardTurnstile',concrete,-65.55,.10,54.8,.52,.20,.65)
box('GuardTurnstile',steel,-65.55,.58,54.8,.32,1.0,.38)
box('GuardTurnstile',stationGreen,-65.55,1.10,54.8,.34,.08,.40)
# Continuous fence return between the turnstile divider and barrier post.
# The pedestrian turnstile remains open on the left.
for zz in (54,54.8):
    box('GuardTurnstile',steel,-63.6625,1.25,zz,.675,2.5,.18,solid=True)
    box('GuardTurnstile',steel,-63.6625,2.48,zz,.675,.08,.16)
    for k in range(8):
        xx=-63.98+k*.09
        box('GuardTurnstile',steel,xx,1.63,zz,.045,1.7,.07)
box('GuardTurnstile',steel,-63.99,1.25,54.4,.15,2.5,.8,solid=True)
box('GuardTurnstile',steel,-63.35,1.25,54.4,.12,2.5,.8,solid=True)
for yy in (.75,.92,1.08):
    box('GuardTurnstile',steel,-65.12,yy,54.8,.70,.05,.05)
colliders.append((-65.55,.55,54.8,.32,1.1,.38))
# Welded steel fence with three barbed-wire strands and visible barbs.
for xx in (-68.5,-53.5):
    for zz in range(54,69):
        box('PoliceYard',steel,xx,2.25,zz,.07,.45,.07)
    for yy in (2.18,2.34,2.50):
        box('PoliceYard',steel,xx,yy,61,.025,.025,14)
        for k in range(56):
            zz=54+k*.25
            box('PoliceYard',steel,xx,yy,zz,.13,.025,.035)
            box('PoliceYard',steel,xx,yy,zz,.025,.12,.035)
for zz,center,length in ((68,-61,15),(54,-66,5),(54,-56,5)):
    for k in range(int(length)+1):
        xx=center-length/2+k
        box('PoliceYard',steel,xx,2.25,zz,.07,.45,.07)
    for yy in (2.18,2.34,2.50):
        if zz==54 and center==-66:
            box('PoliceYard',steel,-67.45,yy,zz,2.1,.025,.025)
            box('PoliceYard',steel,-63.8,yy,zz,.4,.025,.025)
        else:box('PoliceYard',steel,center,yy,zz,length,.025,.025)
        for k in range(int(length*4)):
            xx=center-length/2+k*.25
            box('PoliceYard',steel,xx,yy,zz,.035,.025,.13)
            box('PoliceYard',steel,xx,yy,zz,.035,.12,.025)
box('PoliceYard',concrete,-64.8,.12,55.8,2.1,.24,2.5,solid=True)
# Continuous entrance slab and a shallow ramp under the turnstile.
box('PoliceYard',concrete,-64.8,.12,54.25,2.1,.24,.60,solid=True)
quad('PoliceYard',concrete,(-65.85,.015,53.65),(-65.85,.24,53.95),
     (-63.75,.24,53.95),(-63.75,.015,53.65),norm=(0,.8,-.6))

# Rear pedestrian door for the guard; the street-side right wall is closed.
box('PoliceYard',concrete,-65.72,1.15,57,.16,2.3,.16,solid=True)
box('PoliceYard',concrete,-63.88,1.15,57,.16,2.3,.16,solid=True)
box('PoliceYard',concrete,-63.75,1.15,55.90,.15,2.3,2.2,solid=True)
box('PoliceYard',steel,-65.8,1.15,55.8,.15,2.3,2.5,solid=True)
# Extend both walls until they meet beside the pedestrian entrance.
box('PoliceYard',steel,-66.0625,1.25,54,.675,2.5,.16,solid=True)
box('PoliceYard',steel,-65.8,1.15,54.26,.15,2.3,.68,solid=True)
# Pitched sheet-metal roof, blue with narrow red transverse stripes.
box('PoliceYard',steel,-64.8,2.4,55.8,2.4,.18,2.8)
roofBlue=mat('Booth roof blue enamel',(.025,.12,.58),.38,.25)
roofRed=mat('Booth roof red enamel',(.66,.025,.035),.38,.25)
left,right,ridge=-66.15,-63.45,-64.8
eave,peak=2.49,3.55
front,back=54.36,57.24
# End panels close the space under the ridge.
tri('PoliceYard',roofBlue,[(left,eave,front),(ridge,peak,front),(right,eave,front)])
tri('PoliceYard',roofBlue,[(right,eave,back),(ridge,peak,back),(left,eave,back)])
z=front
while z<back-1e-6:
    for length,material in ((.52,roofBlue),(.16,roofRed)):
        end=min(back,z+length)
        if end<=z:break
        quad('PoliceYard',material,(left,eave,z),(left,eave,end),(ridge,peak,end),(ridge,peak,z))
        quad('PoliceYard',material,(ridge,peak,z),(ridge,peak,end),(right,eave,end),(right,eave,z))
        z=end
        if z>=back:break
box('PoliceYard',roofBlue,ridge,peak+.025,(front+back)/2,.12,.07,back-front)

box('PoliceYard',concrete,-63.5,.55,54,.35,1.1,.35,solid=True)
box('PoliceYardBarrier',white,-61,1.05,54,4.7,.13,.16,solid=True)
for xx in (-62.8,-61.6,-60.4,-59.2):
    box('PoliceYardBarrier',stationGreen,xx,1.05,54,.48,.14,.17)
for xx in (-64,-58):
    for dx in (-1.35,1.35):
        box('PoliceYard',white,xx+dx,.09,64,.08,.015,5.6)
    box('PoliceYard',white,xx,.09,66.8,2.7,.015,.08)
    colliders.append((xx,.68,64,2.05,1.36,4.55))
# Separate playable interiors, accessed through entrance interactions.
interiorwall=mat('Interior plaster',(.68,.66,.59),.95)
woodfloor=mat('Apartment floor',(.36,.23,.13),.85,texture=grains((169,137,96),'concrete'))
sofa=mat('Sofa fabric',(.16,.23,.24),.98)
for idx in range(1,7):
    xx=90+idx*20;group='Interior'+str(idx)
    box(group,woodfloor if idx==2 else pavement,xx,-.10,0,10,.20,10,1)
    wall_finish=painted if idx==5 else ceramic if idx==6 else interiorwall
    for sx in (-1,1):
        if idx==5 and sx==-1:
            box(group,wall_finish,185,1.7,-2.75,.2,3.4,4.5,2,True)
        else:box(group,wall_finish,xx+sx*5,1.7,0,.2,3.4,10,2,True)
    for zz in (-5,5):box(group,wall_finish,xx,1.7,zz,10,3.4,.2,2,True)
    box(group,white,xx,3.4,0,10,.15,10,2)
    if idx!=5:box(group,bark,xx,1.1,4.87,1.1,2.2,.08)
    box(group,light,xx,3.27,0,1.4,.05,.6)
    if idx==1:
        for zz in (-3,-1,1):box(group,curb,xx-3,.12+(1-zz)*.11,zz,2,.24,1)
        face_panel(group,sign('КВАРТИРА 8',(70,65,57)),xx,2,-4.88,2,.3,1)
        for zz in range(-3,4,2):
            box(group,steel,xx+4.8,1.3,zz,.08,.75,.85)
    elif idx==2:
        box(group,bark,xx-2,.3,-2,2.6,.6,3)
        box(group,white,xx-2,.67,-2,2.5,.16,2.9)
        box(group,sofa,xx+2,.5,1,2.5,1,1)
        box(group,bark,xx+2,.42,-1,1.8,.1,.9)
        box(group,black,xx+4.8,1.3,0,.12,1,1.6)
        for i in range(4):box(group,white,xx-3+i*.8,.5,-4.4,.75,1,1)
        face_panel(group,sign('СОХРАНЕНИЕ',(49,70,55)),xx,2,-4.87,2.7,.4,1)
    elif idx==6:
        face_panel(group,stationSign,xx,2.6,-4.87,3,.5,1)
        box(group,stationGreen,xx,.55,-2.8,5,1.1,.85,solid=True)
        for dx in (-1.5,1.5):
            box(group,black,xx+dx,1.25,-2.8,.4,.3,.3)
        for dx in (-3.5,3.5):
            for yy in (.35,.85,1.35,1.85):
                box(group,white,xx+dx,yy,0,.65,.08,4)
                for j in range(7):
                    box(group,stationGreen if j%2 else concrete,xx+dx,yy+.15,-1.7+j*.55,.23,.22,.28)
        face_panel(group,sign('КАССА',(177,18,35)),xx,2.1,-2.34,2,.3,1)
    elif idx==5:
        ceilingLED=mat('Police station LED diffuser',(1,.97,.91),.38,emissive=(2.4,2.25,2.0))
        for lx in (-2.5,2.5):
            for lz in (-3,1.5,3.8):
                box(group,white,xx+lx,3.18,lz,1.35,.10,.46)
                box(group,ceilingLED,xx+lx,3.11,lz,1.24,.055,.38)
        for i in range(-19,20):
            dx=i*.25
            moving=abs(dx)<1.15
            box('CellGate' if moving else group,steel,xx+dx,1.55,0,.045,3.1,.07)
        for yy in (.28,1.6,2.9):
            box('CellGate',steel,xx,yy,0,2.25,.06,.10)
        box(group,woodfloor,xx-2,.46,-3,2.4,.24,.68)
        for dx in (-2.9,-1.1):
            box(group,steel,xx+dx,.20,-3,.07,.40,.55)
        bulb=mat('Warm custody bulb',(1,.72,.24),.32,emissive=(2.8,1.5,.35))
        cyl(group,black,xx,2.85,-2,.018,.60)
        cyl(group,steel,xx,2.53,-2,.055,.10)
        cyl(group,bulb,xx,2.43,-2,.075,.13)
        # Open service window: the uniformed officer is visible behind the counter.
        box(group,interiorwall,xx,.55,3.75,3.3,1.1,.18,solid=True)
        box(group,woodfloor,xx,1.12,3.65,3.5,.12,.55,solid=True)
        for side in (-1,1):
            box(group,interiorwall,xx+side*1.6,2.2,3.75,.18,2.2,.18,solid=True)
            box(group,steel,xx+side*1.49,1.85,3.65,.06,1.4,.08)
        box(group,interiorwall,xx,2.9,3.75,3.3,.8,.18,solid=True)
        # Full-width secure partition, with a locked staff-only steel door.
        box(group,interiorwall,xx-3.3,1.7,3.75,3.4,3.4,.20,solid=True)
        box(group,interiorwall,xx+2.35,1.7,3.75,1.4,3.4,.20,solid=True)
        box(group,interiorwall,xx+4.65,1.7,3.75,.7,3.4,.20,solid=True)
        box(group,interiorwall,xx+3.75,2.85,3.75,1.4,1.1,.20,solid=True)
        box('StaffDoor',steel,xx+3.75,1.1,3.75,1.4,2.2,.16)
        box(group,black,xx+2.94,1.35,3.59,.18,.26,.08)
        box(group,light,xx+2.94,1.43,3.54,.08,.035,.02)
        face_panel(group,sign('СЛУЖЕБНЫЙ ВХОД',(47,57,65)),xx+3.75,2.5,3.61,1.35,.24,-1)
        # Public exit and collectible litter in the accessible lobby.
        box(group,bark,xx+4.86,1.1,1.6,.12,2.2,1.25)
        box(group,steel,xx+4.75,1.05,1.22,.10,.08,.18)
        face_panel(group,sign('ВЫХОД',(38,92,55)),xx+4.5,2.55,1.6,.7,.25,-1)
        for i in range(10):
            tx=186.6+(i%5)*1.5;tz=1.0 if i<5 else 2.15
            box('Trash'+str(i),white if i%2 else stationGreen,tx,.065,tz,.22,.13,.16)
        # Desk and chair behind the open reception window.
        box(group,woodfloor,xx,.82,4.02,2.7,.12,.43)
        box(group,steel,xx,.46,4.55,.48,.10,.45)
        box(group,sofa,xx,.79,4.79,.48,.65,.10)
        for dx in (-.19,.19):
            for dz in (4.39,4.70):box(group,steel,xx+dx,.22,dz,.045,.44,.045)
        box(group,black,xx-.83,1.37,4.02,.52,.36,.10)
        box(group,steel,xx-.83,1.14,4.02,.13,.15,.13)
        box(group,black,xx-.83,.91,4.18,.48,.035,.17)
        box(group,white,xx+.70,.91,4.02,.38,.045,.27)
        box(group,black,xx+1.05,.94,4.03,.22,.10,.20)
        # Dropped chief's key ring beside waiting chairs.
        for k in range(12):
            a=k*math.pi/6
            box('ChiefKeys',steel,185.65+.045*math.cos(a),.045,2.55+.045*math.sin(a),.025,.018,.025)
        for k in range(3):
            box('ChiefKeys',steel,185.69+k*.035,.035,2.49,.024,.018,.10)
        box('ChiefKeys',black,185.59,.04,2.48,.065,.025,.095)
        box('ChiefKeys',police_blue,185.59,.055,2.48,.035,.008,.055)
        # Staff locker room adjoining public waiting area.
        box('LockerRoom',painted,182.5,-.10,2.1,5,.20,5,solid=True)
        for zz in (-.4,4.6):
            box('LockerRoom',painted,182.5,1.7,zz,5,3.4,.2,solid=True)
        box('LockerRoom',painted,180,1.7,2.1,.2,3.4,5,solid=True)
        box('LockerRoom',painted,182.5,3.4,2.1,5,.2,5)
        box('LockerDoor',steel,185,1.1,2.1,.12,2.2,1.5)
        for zz,depth in ((.475,1.75),(3.725,1.75)):
            box('LockerRoom',painted,185,1.7,zz,.2,3.4,depth,solid=True)
        box('LockerRoom',painted,185,2.8,2.1,.2,1.2,1.5,solid=True)
        box('LockerRoom',black,185.08,1.35,1.43,.08,.20,.12)
        box('LockerRoom',light,185.13,1.4,1.43,.02,.04,.05)
        for zz in (.2,1.2,2.2,3.2):
            box('LockerRoom',steel,180.6,1.05,zz,.8,2.1,.85,solid=True)
            box('LockerRoom',black,181.02,1.1,zz,.04,.12,.08)
        box('LockerRoom',woodfloor,182.5,.48,3.6,2.4,.14,.6,solid=True)
        # Folded traffic police clothing on the existing locker-room bench.
        uniformCloth=mat('Folded DPS dark navy textile',(.035,.052,.085),.94)
        uniformFold=mat('DPS textile folds',(.023,.034,.057),.96)
        uniformSeam=mat('DPS textile stitching',(.075,.09,.13),.92)
        uniformReflect=mat('DPS reflective silver trim',(.52,.57,.60),.52)
        uniformRed=mat('DPS red piping',(.40,.025,.035),.83)
        # Service ID lies beside the folded uniform.
        box('DpsIdCard',uniformFold,183.17,.57,3.6,.24,.025,.15)
        box('DpsIdCard',uniformReflect,183.17,.585,3.6,.22,.008,.13)
        box('DpsIdCard',uniformRed,183.22,.591,3.6,.07,.005,.105)
        box('DpsIdCard',uniformFold,183.10,.591,3.6,.055,.005,.075)
        u='InspectorUniform'
        box(u,uniformCloth,182.5,.582,3.6,.46,.064,.35)
        box(u,uniformFold,182.5,.615,3.6,.43,.018,.32)
        box(u,uniformCloth,182.5,.65,3.59,.43,.066,.32)
        for side in (-1,1):
            box(u,uniformCloth,182.5+side*.155,.688,3.59,.105,.035,.28)
            box(u,uniformSeam,182.5+side*.20,.691,3.59,.008,.009,.27)
            box(u,uniformReflect,182.5+side*.155,.708,3.67,.105,.006,.035)
            box(u,uniformRed,182.5+side*.15,.709,3.47,.10,.006,.014)
            box(u,uniformFold,182.5+side*.07,.687,3.56,.095,.009,.075)
            box(u,uniformSeam,182.5+side*.07,.694,3.525,.095,.006,.009)
        box(u,uniformFold,182.5,.691,3.59,.012,.014,.28)
        for z in (3.49,3.55,3.61,3.67):
            box(u,steel,182.5,.701,z,.014,.007,.012)
        tri(u,uniformCloth,[(182.39,.708,3.45),(182.49,.708,3.45),(182.45,.708,3.54)],normal=(0,1,0))
        tri(u,uniformCloth,[(182.61,.708,3.45),(182.51,.708,3.45),(182.55,.708,3.54)],normal=(0,1,0))
        box(u,uniformReflect,182.57,.700,3.56,.052,.006,.021)
        box(u,uniformRed,182.43,.700,3.56,.047,.006,.024)
        # Folded trousers beneath jacket, with side piping and visible fabric layers.
        for side in (-1,1):
            box(u,uniformRed,182.5+side*.222,.588,3.6,.005,.012,.31)
            for z in (3.45,3.75):
                box(u,uniformSeam,182.5,.607,z,.42,.008,.006)
        box('LockerRoom',ceilingLED,182.5,3.25,2.1,1.3,.08,.5)
        # Public waiting area and Russian police information boards.
        for dx in (-3.8,-2.9):
            box(group,sofa,xx+dx,.48,2.9,.78,.13,.55,solid=True)
            box(group,sofa,xx+dx,.84,3.16,.78,.65,.10)
            for sx in (-.3,.3):box(group,steel,xx+dx+sx,.22,2.9,.05,.44,.45)
        face_panel(group,sign('ИНФОРМАЦИЯ ДЛЯ ГРАЖДАН',(35,60,95)),xx-3.25,2.05,3.60,2.8,.42,-1)
        for dx in (-4.1,-3.25,-2.4):
            box(group,white,xx+dx,1.53,3.60,.67,.55,.035)
            for yy in (1.38,1.48,1.58,1.68):box(group,black,xx+dx,yy,3.575,.48,.012,.008)
        for yy,col in ((2.65,(.88,.88,.88)),(2.51,(.06,.20,.63)),(2.37,(.70,.045,.05))):
            box(group,mat('Flag stripe '+str(yy),col),xx-3.25,yy,3.59,.75,.14,.025)
        face_panel(group,sign('ВЫХОД',(35,90,55)),xx+4.85,2.2,1.6,.8,.25,-1)
        box(group,light,xx,3.26,2.2,2.0,.06,.36)
        box(group,light,xx,3.26,4.4,2.0,.06,.28)
        # Fine station furnishings, kept against existing walls and furniture.
        trim=mat('Police interior grey blue trim',(.19,.25,.30),.78)
        paper=mat('Police paperwork ivory',(.82,.81,.74),.92)
        screen=mat('Duty computer display',(.045,.09,.13),.42,emissive=(.12,.22,.30))
        box(group,screen,xx-.83,1.37,4.077,.47,.30,.012)
        for k in range(5):
            box(group,white,xx-.83,1.47-k*.045,4.085,.32,.009,.006)
        for row in range(4):
            for col in range(11):
                box(group,trim,xx-1.04+col*.039,.932,4.12+row*.036,.031,.009,.025)
        for k in range(4):
            box(group,paper,xx+.70,.94+k*.008,4.02,.36,.006,.25)
        box(group,black,xx+1.05,1.015,4.03,.19,.05,.065)
        for row in range(3):
            for col in range(3):
                box(group,trim,xx+.99+col*.05,.995,3.98+row*.045,.026,.008,.024)
        box(group,steel,xx+.20,.55,4.02,.045,.50,.32)
        box(group,steel,xx-1.15,.42,4.02,.055,.78,.32)
        # Reception window frame, service notices and protective counter edging.
        box(group,trim,xx,1.19,3.39,3.45,.045,.045)
        face_panel(group,sign('ПРИЁМ ГРАЖДАН',(38,60,82)),xx,1.0,3.645,1.25,.22,-1)
        face_panel(group,sign('ДЕЖУРНЫЙ',(38,60,82)),xx+.92,1.35,3.64,.65,.16,-1)
        face_panel(group,sign('112  •  102',(38,60,82)),xx-3.25,1.10,3.57,1.5,.20,-1)
        for dx in (-3.8,-2.9):
            for side in (-1,1):
                box(group,steel,xx+dx+side*.36,.68,2.9,.035,.28,.035)
                box(group,black,xx+dx+side*.36,.82,2.9,.065,.045,.37)
        # Wall clock, signs and low-profile fixtures.
        box(group,black,xx+1.05,2.98,3.62,.34,.34,.055)
        box(group,white,xx+1.05,2.98,3.585,.29,.29,.015)
        box(group,black,xx+1.05,3.025,3.57,.013,.10,.009)
        box(group,black,xx+1.09,2.98,3.57,.09,.012,.009)
        face_panel(group,sign('КАМЕРА',(55,63,70)),xx,2.55,.085,1.0,.22,1)
        for dx in (-2.9,-1.1):
            box(group,trim,xx+dx,.61,-3,.10,.10,.62)
        # Ceramic skirting, painted wall panels and notice boards.
        for zz in (-4.86,4.86):
            box(group,trim,xx,.15,zz,9.6,.24,.055)
            if idx!=5: box(group,steel,xx,1.03,zz,9.6,.035,.045)
        for dx in (-4.86,4.86):
            box(group,trim,xx+dx,.15,0,.055,.24,9.6)
            if idx!=5: box(group,steel,xx+dx,1.03,0,.045,.035,9.6)
        for dx in (-3.8,-2.6):
            box(group,trim,xx+dx,1.9,-4.83,1.05,1.25,.06)
            box(group,paper,xx+dx,1.9,-4.79,.94,1.14,.035)
            for row in range(6):
                box(group,trim,xx+dx,2.29-row*.14,-4.765,.70,.018,.012)
        for zz in (.2,1.2,2.2,3.2):
            box('LockerRoom',trim,180.99,2.13,zz,.045,.07,.80)
            box('LockerRoom',black,181.09,1.08,zz+.24,.025,.085,.07)
            box('LockerRoom',chrome,181.11,1.08,zz+.24,.025,.035,.035)
        for zz in (3.4,3.8):
            box('LockerRoom',chrome,182.5,.565,zz,2.35,.012,.018)
        face_panel('LockerRoom',sign('РАЗДЕВАЛКА',(38,60,82)),182.5,2.45,4.88,1.8,.30,-1)
        # Locker doors: vents, hinges, handles and numbering.
        for n,zz in enumerate((.2,1.2,2.2,3.2)):
            box('LockerRoom',trim,181.012,1.05,zz,.025,1.98,.77)
            for yy in (1.72,1.78,1.84,.26,.32,.38):
                box('LockerRoom',black,181.03,yy,zz,.014,.017,.32)
            for yy in (.35,1.7):
                box('LockerRoom',steel,181.04,yy,zz-.35,.055,.12,.045)
            box('LockerRoom',steel,181.055,1.10,zz+.25,.055,.16,.045)
            box('LockerRoom',paper,181.04,1.50,zz,.012,.12,.16)
        for bx in (181.5,183.5):
            for bz in (3.38,3.82):
                box('LockerRoom',steel,bx,.24,bz,.055,.45,.055)
        for bx in (181.4,182.0,182.6,183.2):
            box('LockerRoom',steel,bx,1.75,4.46,.045,.12,.13)
        # Partition collision is provided by individual solid wall segments.
        box(group,steel,xx+3.7,.45,-3.8,.65,.9,.65)
        for yy in (.12,.24,.36):
            box(group,steel,xx-4.7,yy,-2,.08,.04,4.5)
        face_panel(group,sign('ДЕЖУРНАЯ ЧАСТЬ',(35,60,95)),xx,2.9,3.63,3,.42,-1)
    else:
        for dx in (-3,3):
            box(group,steel,xx+dx,1,-1,1,2,5,1,True)
            for yy in (.4,1,1.6):
                box(group,white,xx+dx,yy,-1,1.15,.06,5)
                for zz in range(-3,2):
                    box(group,white,xx+dx,yy+.15,zz,.48,.28,.45)
        box(group,bark,xx,1,-3,2.5,1.3,1,1,True)
        face_panel(group,sign('ПОКУПКИ',(45,73,54)),xx,2,-4.88,2.4,.4,1)
# Emissive light surfaces follow each driven car.
front_on=mat('Lit headlamp',(.9,.95,1),.18,emissive=(5,5,4))
brake_on=mat('Lit brake lamp',(.85,.002,.001),.2,emissive=(1.35,.002,.001))
tail_on=mat('Lit running tail lamp',(.48,.003,.002),.3,emissive=(.22,.001,.001))
gunmetal=mat('Weapon steel',(.045,.05,.055),.35,.8)
for label,length in [('Pistol',.27),('Rifle',.72)]:
    box(label,gunmetal,0,0,-length*.5,.045,.06,length)
    box(label,black,0,-.08,-length*.35,.04,.14,.065)
    box(label,steel,0,.038,-length*.45,.032,.016,.06)
    for zz in (.10,.19,.27,.35,.43,.51,.59):
        if zz<length:box(label,rubber,0,.002,-zz,.052,.054,.013)
    box(label,black,0,.052,-length+.034,.014,.026,.015)
    box(label,steel,0,-.055,-length*.5,.014,.013,.070)
    # Visual-only machined details, separate finishes and textured grip.
    cyl(label,gunmetal,0,.005,-length+.012,.018,.075,20,'z')
    cyl(label,black,0,.005,-length-.025,.013,.012,20,'z')
    for side in (-1,1):
        box(label,steel,side*.024,.014,-length*.48,.004,.012,length*.42)
        for k in range(6):
            box(label,black,side*.025,.016,-.035-k*.009,.005,.033,.004)
        for k in range(5):
            box(label,rubber,side*.023,-.045-k*.018,-length*.35,.006,.007,.048)
    box(label,black,0,.045,-.045,.038,.019,.027)
    box(label,steel,0,-.045,-length*.55,.039,.012,.075)
    if label=='Rifle':
        for k in range(10):
            box(label,gunmetal,0,.043,-.19-k*.038,.057,.012,.018)
        box(label,black,0,-.16,-.30,.058,.018,.10)
    if label=='Rifle':
        box(label,bark,0,-.01,.10,.06,.12,.25)
        box(label,black,0,-.075,-.30,.055,.16,.09)
# The player and inspector use textured static human meshes from the bundled CC0 library.
def node(name,mesh=None,translation=None,children=None,scene=False):
    v={'name':name}
    if mesh is not None:v['mesh']=mesh
    if translation:v['translation']=translation
    if children:v['children']=children
    g['nodes'].append(v);idx=len(g['nodes'])-1
    if scene:g['scenes'][0]['nodes'].append(idx)
    return idx
def mesh(name,gm):
    prim=[]
    for material,(p,n,u,idx) in gm.items():
        mins=[min(p[i::3]) for i in range(3)];maxs=[max(p[i::3]) for i in range(3)]
        ac=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
        no=accessor(array.array('f',n).tobytes(),'VEC3',len(n)//3,5126,34962)
        uv=accessor(array.array('f',u).tobytes(),'VEC2',len(u)//2,5126,34962)
        ix=accessor(array.array('I',idx).tobytes(),'SCALAR',len(idx),5125,34963)
        prim.append({'attributes':{'POSITION':ac,'NORMAL':no,'TEXCOORD_0':uv},'indices':ix,'material':material,'mode':4})
    g['meshes'].append({'name':name,'primitives':prim});return len(g['meshes'])-1
# Separate animated trunk lids, smoke and cargo for vehicle poses.
smokeGrey=mat('Engine smoke grey',(.48,.49,.50),1)
smokeDark=mat('Engine smoke dark',(.12,.13,.14),1)
for i in list(range(18))+list(range(24,28)):
    box('TrunkLid'+str(i),steel,0,0,.48,1.68,.065,.96)
    ellipsoid('SmokeGrey'+str(i),smokeGrey,0,0,0,.24,.22,.24,10,6)
    ellipsoid('SmokeDark'+str(i),smokeDark,0,0,0,.24,.22,.24,10,6)
    box('Cargo'+str(i),garagePaint,0,0,0,.48,.26,.34)
    box('CargoFood'+str(i),workRed,0,0,0,.32,.28,.30)
    box('CargoKeys'+str(i),chrome,0,0,0,.16,.025,.10)
    box('CargoUniform'+str(i),police_blue,0,0,0,.50,.10,.35)
# Soft contact occlusion remains visible under vehicles in low sunlight.
shadow_image=Image.new('RGBA',(128,128))
shadow_pixels=shadow_image.load()
for sy in range(128):
    for sx in range(128):
        u=(sx+ .5)/64-1;v=(sy+ .5)/64-1
        radius=(abs(u)**4+abs(v)**4)**.25
        alpha=max(0.,min(1.,(1-radius)/.38))
        alpha=alpha*alpha*(3-2*alpha)
        shadow_pixels[sx,sy]=(255,255,255,round(100*alpha))
shadow_data=io.BytesIO();shadow_image.save(shadow_data,format='PNG')
contact=mat('Vehicle contact occlusion',(.012,.014,.014),1.,texture=tex(shadow_data.getvalue(),'image/png'))
g['materials'][contact]['alphaMode']='BLEND'
g['materials'][contact]['doubleSided']=True
g['materials'][contact]['extensions']={'KHR_materials_unlit':{}}
if 'KHR_materials_unlit' not in g.setdefault('extensionsUsed',[]):g['extensionsUsed'].append('KHR_materials_unlit')
quad('ContactVehicle',contact,(-1.06,.058,2.38),(1.06,.058,2.38),
     (1.06,.058,-2.38),(-1.06,.058,-2.38),norm=(0,1,0))
quad('ContactPed',contact,(-.34,.012,.27),(.34,.012,.27),
     (.34,.012,-.27),(-.34,.012,-.27),norm=(0,1,0))
# Small irregular repairs follow the road surface; rain films are switched at runtime.
repair=copy.deepcopy(g['materials'][asphalt])
repair['name']='Asphalt repairs'
repair['pbrMetallicRoughness']['baseColorFactor']=[.64,.65,.65,1]
g['materials'].append(repair);repair_id=len(g['materials'])-1
wet=copy.deepcopy(g['materials'][asphalt])
wet['name']='Rain film on asphalt'
wet['pbrMetallicRoughness']['baseColorFactor']=[.70,.73,.75,1]
wet['pbrMetallicRoughness']['roughnessFactor']=.24
g['materials'].append(wet);wet_id=len(g['materials'])-1
crack=mat('Asphalt fissure',(.055,.058,.056),.96)
road_rng=random.Random(92173)
def road_patch(group,material,x,z,rx,rz,y):
    # Triangulated, opaque surface with world-space UVs.
    pts=[]
    for j in range(12):
        t=2*math.pi*j/12;r=road_rng.uniform(.76,1.08)
        pts.append((x+rx*r*math.cos(t),y,z+rz*r*math.sin(t)))
    c=(x,y,z)
    for j in range(12):
        a,b=pts[(j+1)%12],pts[j]
        tri(group,material,[c,a,b],[(c[0]/5,c[2]/5),(a[0]/5,a[2]/5),(b[0]/5,b[2]/5)],(0,1,0))
for z in (-31,-25,-3,9,16,24,33,43):
    x=road_rng.choice((-3.1,-1.7,1.6,3.0))
    road_patch('Road repairs',repair_id,x,z,.52,1.25,.0365)
    for branch in range(2):
        px=x+road_rng.uniform(-.3,.3);pz=z+road_rng.uniform(-.7,.7)
        for k in range(4):
            qx=px+road_rng.uniform(-.17,.17);qz=pz+road_rng.uniform(.13,.29)
            w=.009*(1-k/5)
            tri('Road repairs',crack,[(px-w,.037,pz),(qx-w,.037,qz),(qx+w,.037,qz)],normal=(0,1,0))
            tri('Road repairs',crack,[(px-w,.037,pz),(qx+w,.037,qz),(px+w,.037,pz)],normal=(0,1,0))
            px,pz=qx,qz
    road_patch('WetPatches',wet_id,-x,z+.6,.63,1.45,.0405)
for x in (-58,-43,-29,18,34,51):
    road_patch('WetPatches',wet_id,x,-14+road_rng.choice((-2.5,2.5)),1.6,.64,.0415)
for name,gm in groups.items():
    if name not in ('ContactVehicle','ContactPed','PoliceLivery','BeaconRedMesh','BeaconBlueMesh','IndicatorLeft','IndicatorRight','LocalHeadlamp','LocalTail') and not name.startswith(('HeadlampGlow','BrakeGlow','TailGlow')):node(name,mesh(name,gm),scene=True)
# First-person meshes use separate sleeves and skin for the civilian and DPS outfits.
fpSkin=mat('View hands skin',(.55,.35,.235),.72)
fpCivil=mat('View civilian sleeve',(.26,.28,.31),.94)
fpUniform=mat('View DPS sleeve',(.035,.065,.115),.9)
fpGlove=mat('View white uniform gloves',(.76,.78,.75),.88)
fpCuff=mat('View cuff seam',(.045,.052,.065),.93)
def finger_segment(group,material,a,b,r1,r2):
    axis=tuple(b[i]-a[i] for i in range(3)); length=math.sqrt(sum(v*v for v in axis))
    axis=tuple(v/length for v in axis)
    ref=(0,1,0) if abs(axis[1])<.9 else (1,0,0)
    u=(axis[1]*ref[2]-axis[2]*ref[1],axis[2]*ref[0]-axis[0]*ref[2],axis[0]*ref[1]-axis[1]*ref[0])
    l=math.sqrt(sum(v*v for v in u));u=tuple(v/l for v in u)
    v=(axis[1]*u[2]-axis[2]*u[1],axis[2]*u[0]-axis[0]*u[2],axis[0]*u[1]-axis[1]*u[0])
    def point(c,r,t):
        return tuple(c[k]+r*(u[k]*math.cos(t)+v[k]*math.sin(t)) for k in range(3))
    def normal(t):
        return tuple(u[k]*math.cos(t)+v[k]*math.sin(t) for k in range(3))
    for j in range(12):
        t=j*math.tau/12;tt=(j+1)*math.tau/12
        nt,nn=normal(t),normal(tt)
        aa,ab,bb,ba=point(a,r1,t),point(a,r1,tt),point(b,r2,tt),point(b,r2,t)
        tri(group,material,[aa,ab,bb],normal=(nt,nn,nn))
        tri(group,material,[aa,bb,ba],normal=(nt,nn,nt))
        tri(group,material,[a,ab,aa],normal=tuple(-x for x in axis))
        tri(group,material,[b,ba,bb],normal=axis)
for outfit,sleeve in enumerate((fpCivil,fpUniform)):
    handMat=fpGlove if outfit else fpSkin
    for side in (-1,1):
        for pose in range(3):
            name='ViewArm%d_%d_%d'%(outfit,side+1,pose)
            # The cuff ends behind the wrist, with no exposed seam crossing the hand.
            finger_segment(name,sleeve,(side*.055,-.25,.18),(0,-.008,.032),.071,.041)
            finger_segment(name,handMat,(0,-.008,.036),(0,0,-.035),.033,.041)
            ellipsoid(name,handMat,0,0,-.055,.046,.031,.067,20,12)
            for digit in range(4):
                xx=(digit-1.5)*.021
                length=(.0,.004,.001,-.006)[digit]
                if pose==0:
                    ellipsoid(name,handMat,xx,.014,-.092-length,.013,.017,.024,12,8)
                    finger_segment(name,handMat,(xx,.012,-.103-length),(xx,-.017,-.101-length),.012,.011)
                    ellipsoid(name,handMat,xx,-.018,-.095-length,.011,.012,.014,12,8)
                else:
                    tip=(xx,-.018,-.139+abs(digit-1)*.008)
                    finger_segment(name,handMat,(xx,.004,-.089),tip,.012,.010)
                    ellipsoid(name,handMat,*tip,.010,.011,.012,12,8)
            thumb=(-side*.039,-.005,-.059)
            end=(-side*.005,-.029,-.094) if pose==0 else (-side*.023,-.023,-.108)
            finger_segment(name,handMat,thumb,end,.016,.012)
            ellipsoid(name,handMat,*end,.012,.013,.016,12,8)
            node(name,mesh(name,groups[name]),scene=True)
        # Steering hands are authored in wheel space, gripping the rim.
        name='ViewSteerHand%d_%d'%(outfit,side+1)
        finger_segment(name,sleeve,(side*.29,-.23,.26),(side*.207,-.028,.050),.070,.040)
        finger_segment(name,handMat,(side*.207,-.028,.055),(side*.201,.004,.018),.032,.036)
        ellipsoid(name,handMat,side*.202,.004,.025,.033,.059,.030,20,12)
        for k in range(4):
            y=.040-k*.023
            finger_segment(name,handMat,(side*.218,y,.023),(side*.190,y,-.021),.012,.011)
            finger_segment(name,handMat,(side*.190,y,-.021),(side*.164,y,-.007),.011,.010)
            ellipsoid(name,handMat,side*.164,y,-.007,.010,.011,.012,12,8)
        finger_segment(name,handMat,(side*.180,.031,.040),(side*.154,.016,.015),.016,.012)
        ellipsoid(name,handMat,side*.154,.016,.015,.013,.013,.015,12,8)
        node(name,mesh(name,groups[name]),scene=True)
# Baton grips are built in item space so the hand encloses the handle.
for outfit,sleeve in enumerate((fpCivil,fpUniform)):
    name='ViewBatonGrip'+str(outfit)
    hand=fpGlove if outfit else fpSkin
    finger_segment(name,sleeve,(.085,-.23,.16),(.040,-.055,.085),.078,.053)
    finger_segment(name,fpCuff,(.040,-.055,.085),(.032,-.041,.075),.054,.049)
    ellipsoid(name,hand,.031,-.032,.043,.032,.042,.066,16,10)
    for k in range(4):
        z=.001+k*.025
        finger_segment(name,hand,(.043,-.032,z),(.009,-.038,z-.002),.013,.012)
        finger_segment(name,hand,(.009,-.038,z-.002),(-.025,-.014,z-.003),.012,.010)
        ellipsoid(name,hand,-.025,-.014,z-.003,.011,.012,.011,10,6)
    finger_segment(name,hand,(.035,-.004,.072),(-.010,.019,.036),.018,.014)
    ellipsoid(name,hand,-.010,.019,.036,.014,.014,.018,10,6)
    node(name,mesh(name,groups[name]),scene=True)
    third='ThirdFlashlightGrip'+str(outfit)
    # The upper arm joins the shoulder of the third-person pose.
    finger_segment(third,sleeve,(-.075,.28,.32),(.075,.02,.23),.092,.069)
    ellipsoid(third,sleeve,.075,.02,.23,.064,.064,.064,14,9)
    finger_segment(third,sleeve,(.075,.02,.23),(.040,-.055,.085),.064,.051)
    finger_segment(third,fpCuff,(.040,-.055,.085),(.032,-.041,.075),.054,.049)
    ellipsoid(third,hand,.031,-.032,.043,.032,.042,.066,16,10)
    for k in range(4):
        z=-.008+k*.027
        finger_segment(third,hand,(.043,-.032,z),(.009,-.038,z-.002),.013,.012)
        finger_segment(third,hand,(.009,-.038,z-.002),(-.025,-.014,z-.003),.012,.010)
        ellipsoid(third,hand,-.025,-.014,z-.003,.011,.012,.011,10,6)
    finger_segment(third,hand,(.035,-.004,.072),(-.010,.019,.036),.018,.014)
    ellipsoid(third,hand,-.010,.019,.036,.014,.014,.018,10,6)
    node(third,mesh(third,groups[third]),scene=True)
# A handheld torch, pointing down the local negative Z axis.
torchBody=mat('Flashlight anodized aluminium',(.075,.085,.09),.38,.68)
torchLens=mat('Flashlight lens',(.68,.77,.79),.14,.32)
finger_segment('Flashlight',torchBody,(0,0,.105),(0,0,-.115),.027,.029)
finger_segment('Flashlight',torchBody,(0,0,-.10),(0,0,-.17),.029,.045)
finger_segment('Flashlight',chrome,(0,0,-.17),(0,0,-.182),.045,.045)
finger_segment('Flashlight',torchLens,(0,0,-.182),(0,0,-.184),.036,.036)
finger_segment('Flashlight',rubber,(0,0,.105),(0,0,.116),.028,.028)
for z in (-.088,-.062,-.036,-.010,.016,.042,.068):
    finger_segment('Flashlight',rubber,(0,0,z),(0,0,z+.009),.030,.030)
node('Flashlight',mesh('Flashlight',groups['Flashlight']),scene=True)
for outfit,sleeve in enumerate((fpCivil,fpUniform)):
    name='ViewFlashlightGrip'+str(outfit)
    hand=fpGlove if outfit else fpSkin
    finger_segment(name,sleeve,(.085,-.23,.17),(.040,-.055,.085),.078,.053)
    finger_segment(name,fpCuff,(.040,-.055,.085),(.032,-.041,.075),.054,.049)
    ellipsoid(name,hand,.031,-.032,.043,.032,.042,.066,16,10)
    for k in range(4):
        z=-.008+k*.027
        finger_segment(name,hand,(.043,-.032,z),(.009,-.038,z-.002),.013,.012)
        finger_segment(name,hand,(.009,-.038,z-.002),(-.025,-.014,z-.003),.012,.010)
        ellipsoid(name,hand,-.025,-.014,z-.003,.011,.012,.011,10,6)
    finger_segment(name,hand,(.035,-.004,.072),(-.010,.019,.036),.018,.014)
    ellipsoid(name,hand,-.010,.019,.036,.014,.014,.018,10,6)
    node(name,mesh(name,groups[name]),scene=True)
# Interior geometry is shared by all cars in the driver's view.
dash='ViewDashboard';wheel='ViewSteering'
dashMat=mat('Dashboard charcoal',(.055,.062,.07),.88)
dial=mat('Instrument markings',(.60,.66,.65),.65)
# Curved padded dashboard, below the windscreen sightline.
sections=[(-1.04,1.12,.78),(-.91,1.19,.81),(-.73,1.16,.81),(-.63,1.08,.77)]
for (za,ya,wa),(zb,yb,wb) in zip(sections,sections[1:]):
    for j in range(16):
        u=-1+2*j/16;v=-1+2*(j+1)/16
        def top(z,y,w,t):return (w*t,y-.035*t*t,z+.025*t*t)
        quad(dash,dashMat,top(za,ya,wa,u),top(zb,yb,wb,u),
             top(zb,yb,wb,v),top(za,ya,wa,v))
box(dash,dashMat,0,1.025,-.80,1.55,.14,.40)
box(dash,rubber,-.38,1.18,-.87,.48,.12,.19)
for xx in (-.49,-.29):
    ellipsoid(dash,black,xx,1.20,-.77,.079,.065,.014,16,8)
    box(dash,dial,xx,1.20,-.752,.009,.071,.008)
# Windscreen pillars lean back towards the roof and join a cross member.
# Their wide faces are flat trim, rather than a round post in the sightline.
for side in (-1,1):
    x=side*.80
    quad(dash,dashMat,(x-.025,1.13,-1.03),(x+.025,1.13,-1.03),
         (side*.72+.025,1.75,-.64),(side*.72-.025,1.75,-.64))
    finger_segment(dash,dashMat,
                   (x,1.13,-1.03),(side*.72,1.75,-.64),.022,.022)
finger_segment(dash,dashMat,(-.72,1.75,-.64),(.72,1.75,-.64),.035,.035)
# Front panel and narrow door sills define the cabin without blocking view.
box(dash,dashMat,0,1.02,-.40,.22,.20,.55)
for side in (-1,1):
    x=side*.82
    quad(dash,dashMat,(x,.78,-1.00),(x,.78,.62),
         (x,.96,.62),(x,.98,-1.00))
    box(dash,dashMat,side*.79,.94,.13,.09,.07,1.28)
    box(dash,black,side*.79,.99,-.10,.10,.018,.25)
# Visible inner edge of the bonnet beyond the windscreen.
quad(dash,dashMat,(-.78,.91,-1.06),(.78,.91,-1.06),
     (.82,.85,-2.02),(-.82,.85,-2.02))
# Wheel lies in XY, with its pivot at the origin for steering rotation.
for j in range(32):
    a=j*math.tau/32;b=(j+1)*math.tau/32
    finger_segment(wheel,rubber,(.185*math.cos(a),.185*math.sin(a),0),
                   (.185*math.cos(b),.185*math.sin(b),0),.018,.018)
for a in (0,math.pi,1.5*math.pi):
    finger_segment(wheel,dashMat,(0,0,0),(.172*math.cos(a),.172*math.sin(a),0),.026,.018)
ellipsoid(wheel,dashMat,0,0,0,.075,.058,.032,16,8)
# Cabin trim, vents, glove box, console and mirror.
trim=mat('Cabin trim satin',(.13,.15,.16),.42,.25)
seatmat=mat('Cabin upholstery',(.075,.078,.084),.92)
for xx in (-.67,.67):
    box(dash,seatmat,xx,.90,.48,.12,.43,1.35)
    box(dash,trim,xx,1.10,-.62,.19,.035,.065)
    for j in range(4):box(dash,black,xx+(j-1.5)*.034,1.124,-.62,.018,.012,.06)
box(dash,trim,.37,1.12,-.66,.47,.018,.025)
box(dash,black,.37,1.07,-.647,.11,.025,.02)
box(dash,trim,0,1.13,-.45,.19,.035,.28)
for zz in (-.51,-.42):
    box(dash,black,0,1.155,zz,.13,.025,.06)
finger_segment(dash,black,(0,1.13,-.31),(0,1.26,-.28),.018,.018)
ellipsoid(dash,black,0,1.27,-.28,.035,.035,.035,12,8)
finger_segment(dash,black,(0,1.79,-.79),(0,1.72,-.75),.012,.012)
box(dash,black,0,1.71,-.74,.22,.07,.035)
box(dash,trim,0,1.71,-.718,.195,.052,.009)
for xx in (-.49,-.29):
    for j in range(9):
        a=math.pi*(.18+.64*j/8)
        box(dash,dial,xx+.055*math.cos(a),1.20+.048*math.sin(a),-.752,.008,.012,.008)
node(dash,mesh(dash,groups[dash]),scene=True)
node(wheel,mesh(wheel,groups[wheel]),scene=True)
from import_models import ModelLibrary
models=ModelLibrary(g,blob,base/'tools/assets')
colors=[(.30,.34,.38),(.055,.085,.14),(.09,.10,.11),(.34,.055,.035),(.63,.64,.60),(.14,.24,.18)]
for k,(x,z) in enumerate(car_positions):
    models.instance('sedan','CarFallback'+str(k),(x,0,z),rotation=(0,1,0,0),scale=(.975,1,.93),
                    paint=colors[k],glass_label='CarFallback'+str(k)+'Glass')
livery=node('PoliceLivery',mesh('PoliceLivery',groups['PoliceLivery']))
models.instance('sedan','PoliceCar',(-9.4,0,6),rotation=(0,1,0,0),scale=(.975,1,.93),
                paint=(.72,.74,.72),extra=[livery,
                    node('BeaconRedMesh',mesh('BeaconRedMesh',groups['BeaconRedMesh'])),
                    node('BeaconBlueMesh',mesh('BeaconBlueMesh',groups['BeaconBlueMesh']))])
# Moving civilian traffic uses independent vehicle transforms.
for i,paint in enumerate([(.24,.29,.34),(.48,.45,.37),(.20,.27,.25)]):
    models.instance('polo_taxi' if i<2 else 'sedan','TrafficCar'+str(i),rotation=(0,1,0,0),scale=(.975,1,.93),paint=(1,.63,.015) if i<2 else paint)
# City residents use the same vehicle assets as the rest of the world.
for i,paint in enumerate([(.30,.34,.38),(.34,.055,.035),(.14,.24,.18)]):
    models.instance('polo_taxi' if i==0 else 'sedan','CityCar'+str(i),rotation=(0,1,0,0),scale=(.975,1,.93),paint=(1,.63,.015) if i==0 else paint)
city_lights=[]
for source in ('PoliceLivery','BeaconRedMesh','BeaconBlueMesh'):
    child=node('City'+source,mesh(source,groups[source]))
    city_lights.append(child)
models.instance('sedan','CityPatrol',(-9.4,0,6),rotation=(0,1,0,0),scale=(.975,1,.93),
                paint=(.72,.74,.72),extra=city_lights)
# Compact flatbed recovery truck, facing local -Z.
tow='CityTow'
box(tow,black,0,.49,.5,1.9,.26,6.6)
box(tow,steel,0,.91,1.65,2.25,.18,4.9)
box(tow,garagePaint,0,1.34,-2.05,2.05,1.65,2.25)
box(tow,garagePaint,0,2.19,-2.05,2.10,.14,2.3)
box(tow,window_mats[1],0,1.78,-3.19,1.78,.65,.045)
for side in (-1,1):
    box(tow,window_mats[1],side*1.035,1.79,-2.18,.035,.61,1.60)
    box(tow,chrome,side*1.055,1.35,-1.55,.04,.055,.25)
    box(tow,steel,side*1.08,1.05,1.65,.10,.22,4.8)
    for zz in (-2.25,2.85):
        ellipsoid(tow,rubber,side*1.01,.46,zz,.19,.44,.44,16,10)
        ellipsoid(tow,steel,side*1.17,.46,zz,.045,.23,.23,16,10)
    box(tow,white,side*.73,.94,-3.2,.38,.20,.06)
    box(tow,stationGreen,side*.85,.83,4.10,.30,.15,.06)
for zz in [j*.35-.55 for j in range(14)]:
    box(tow,black,0,1.01,zz,1.85,.018,.025)
box(tow,stationGreen,0,2.31,-2.05,.60,.15,.25)
node(tow,mesh(tow,groups[tow]),scene=True)
models.instance('player','CitySeat0')
for i in range(6):
    models.instance('player-cycle','CityPerson'+str(i),
                    scale=[(1,1,1),(1.04,.96,1),(.97,1.04,1),(1.02,.98,1.03),(.96,1.02,.98),(1.04,1.01,1.02)][i])
    bag='CityBag'+str(i)
    box(bag,bark,0,.98,.20,.27,.25,.13)
    for xx in (-.08,.08):
        finger_segment(bag,black,(xx,1.08,.20),(xx,1.18,.20),.012,.012)
    finger_segment(bag,black,(-.08,1.18,.20),(.08,1.18,.20),.012,.012)
    node(bag,mesh(bag,groups[bag]),scene=True)
# Additional independently positioned vehicles for the developer menu.
for i in range(6):
    models.instance('polo_taxi' if i==5 else 'sedan','SpawnCar'+str(i),rotation=(0,1,0,0),
                    scale=(.975,1,.93),paint=(1,.63,.015) if i==5 else colors[0])
models.instance('player-cycle','PlayerRoot')
# Keep the baked gait, tailor the clothes per character using vertex height.
outfits=[((.57,.14,.08),(.12,.12,.15)),((.12,.34,.50),(.23,.18,.12)),
        ((.40,.33,.15),(.10,.17,.22)),((.37,.14,.31),(.28,.26,.23)),
        ((.08,.27,.21),(.13,.16,.17))]
def array_values(index,fmt):
    ac=g['accessors'][index];view=g['bufferViews'][ac['bufferView']]
    offset=view.get('byteOffset',0)+ac.get('byteOffset',0)
    stride=view.get('byteStride',struct.calcsize(fmt))
    return [struct.unpack_from(fmt,blob,offset+i*stride) for i in range(ac['count'])]
def primitive_indices(prim,coords):
    if 'indices' not in prim:return list(range(len(coords)))
    ac=g['accessors'][prim['indices']]
    return [v[0] for v in array_values(prim['indices'],{5121:'<B',5123:'<H',5125:'<I'}[ac['componentType']])]
# Bake a seated character in vehicle-local space. Feet are above the
# road surface and knees project forward into the footwell.
def seated_pose(label,grip=False):
    for n in g['nodes']:
        if not n.get('name','').startswith(label+'_') or 'mesh' not in n:continue
        model=copy.deepcopy(g['meshes'][n['mesh']])
        for prim in model['primitives']:
            coords=array_values(prim['attributes']['POSITION'],'<fff')
            p=[]
            for x,y,z in coords:
                # Preserve the upper body and hands. Fold the legs at the
                # hips and knees, keeping both feet inside the floorpan.
                if y>=.88:
                    ny=y-.44; nz=z
                else:
                    # Keep arm vertices with the torso. Blend the leg fold
                    # near the inner hip to avoid crushing the thigh mesh.
                    w=max(0.,min(1.,(.29-abs(x))/.09))
                    w=w*w*(3-2*w)
                    if y>=.44:
                        knee=min(1.,(.88-y)/.08)
                        leg_y=.52-z*knee
                        leg_z=z-(.88-y)*.90
                    else:
                        leg_y=.25+y*(.27/.44)-z*min(1.,y/.44)
                        leg_z=z-.396
                    ny=(y-.44)*(1-w)+leg_y*w
                    nz=z*(1-w)+leg_z*w
                    # Keep all vertices above the underside of the vehicle.
                    ny=max(.25,ny)
                if grip and .70<=y<=1.53:
                    # Blend only the outer arms. The wrists converge on the
                    # wheel while the shoulders retain their original pose.
                    side=1 if x>=0 else -1
                    edge=max(0.,min(1.,(abs(x)-.245)/.075))
                    low=max(0.,min(1.,(y-.70)/.10))
                    shoulder=max(0.,min(1.,(1.53-y)/.12))
                    w=edge*low*shoulder
                    t=max(0.,min(1.,(1.43-y)/.63))
                    targetX=x*(1-t)+side*.29*t
                    targetY=ny*(1-t)+(1.12+(y-.95)*.18)*t
                    targetZ=nz*(1-t)+(-.54+(z*.30))*t
                    x=x*(1-w)+targetX*w;ny=ny*(1-w)+targetY*w;nz=nz*(1-w)+targetZ*w
                p.extend((x,ny,nz))
            mins=[min(p[k::3]) for k in range(3)];maxs=[max(p[k::3]) for k in range(3)]
            prim['attributes']['POSITION']=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
        g['meshes'].append(model);n['mesh']=len(g['meshes'])-1
seated_pose('CitySeat0')
models.instance('inspector','SeatedOfficer')
seated_pose('SeatedOfficer',True)
# Baked crouch poses derived from the existing idle mesh, retaining its materials.
import copy
idle=next((n for n in g['nodes'] if n.get('name')=='PlayerRoot_Idle' and 'mesh' in n),None)
if idle is not None:
    parent=next((n for n in g['nodes'] if g['nodes'].index(idle) in n.get('children',[])),None)
    if parent is not None:
        for step in range(1,5):
            amount=step/4
            model=copy.deepcopy(g['meshes'][idle['mesh']])
            for prim in model['primitives']:
                coords=array_values(prim['attributes']['POSITION'],'<fff')
                p=[]
                for x,y,z in coords:
                    h=max(0,min(1,y/.88))
                    bend=math.sin(math.pi*h)
                    p.extend((x,y-.53*amount*h,z+amount*(.24*bend-.15*h)))
                mins=[min(p[k::3]) for k in range(3)];maxs=[max(p[k::3]) for k in range(3)]
                prim['attributes']['POSITION']=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
            g['meshes'].append(model)
            pose=copy.deepcopy(idle);pose['name']='PlayerRoot_Crouch'+str(step);pose['mesh']=len(g['meshes'])-1
            g['nodes'].append(pose);parent['children'].append(len(g['nodes'])-1)

outfit_materials={}
def dress(label,style):
    # Recolour the clothing in the original UV atlas. Splitting triangles by
    # height incorrectly paints hands and shoulders and destroys fabric detail.
    import numpy as np
    for n in g['nodes']:
        if not n.get('name','').startswith(label+'_') or 'mesh' not in n:continue
        model=g['meshes'][n['mesh']]
        for prim in model['primitives']:
            original=prim['material']
            key=(original,style)
            if key not in outfit_materials:
                material=copy.deepcopy(g['materials'][original])
                texture=material['pbrMetallicRoughness']['baseColorTexture']['index']
                image=g['images'][g['textures'][texture]['source']]
                view=g['bufferViews'][image['bufferView']]
                offset=view.get('byteOffset',0)
                raw=bytes(blob[offset:offset+view['byteLength']])
                atlas=Image.open(io.BytesIO(raw)).convert('RGBA')
                rgba=np.array(atlas,dtype=np.float32)
                rgb=rgba[:,:,:3]
                r,green,b=rgb[:,:,0],rgb[:,:,1],rgb[:,:,2]
                # The source atlas has grey fabric and dark blue trousers.
                chroma=rgb.max(axis=2)-rgb.min(axis=2)
                shirt=np.clip((22-chroma)/7,0,1)*np.clip((r-78)/12,0,1)*np.clip((155-r)/12,0,1)
                pants=np.clip((b-r-18)/15,0,1)*np.clip((90-r)/15,0,1)
                luminance=(rgb[:,:,0]*.25+rgb[:,:,1]*.55+rgb[:,:,2]*.20)/120
                for mask,colour in zip((shirt,pants),outfits[style]):
                    tint=np.power(np.array(colour,dtype=np.float32),1/2.2)*255
                    target=np.clip(luminance[:,:,None]*tint,0,255)
                    rgb[:]=rgb*(1-mask[:,:,None])+target*mask[:,:,None]
                image_out=Image.fromarray(np.uint8(np.clip(rgba,0,255)),'RGBA')
                encoded=io.BytesIO();image_out.save(encoded,'PNG')
                texture_new=tex(encoded.getvalue(),'image/png')
                material['name']=label+' clothing'
                material['pbrMetallicRoughness']['baseColorTexture']['index']=texture_new
                g['materials'].append(material)
                outfit_materials[key]=len(g['materials'])-1
            prim['material']=outfit_materials[key]
for i in range(4):
    name='NPC'+str(i)
    models.instance('player-cycle',name,scale=[(1.13,.96,1.1),(.94,1.06,.96),(1.05,1,1),(.92,.93,.95)][i])
    dress(name,i)
    # Distinct head proportions on every animation frame, preserving UVs.
    for n in g['nodes']:
        if not n.get('name','').startswith(name+'_') or 'mesh' not in n:continue
        for prim in g['meshes'][n['mesh']]['primitives']:
            coords=array_values(prim['attributes']['POSITION'],'<fff')
            if not coords:continue
            p=[]
            for x,y,z in coords:
                blend=max(0,min(1,(y-1.42)/.16))
                p.extend((x*(1+blend*[-.10,.09,.16,-.05][i]),y,z*(1+blend*[.10,-.08,.04,.16][i])))
            mins=[min(p[k::3]) for k in range(3)];maxs=[max(p[k::3]) for k in range(3)]
            prim['attributes']['POSITION']=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
# Reuse the clothing textures of the four civilian outfits for city residents.
for i in range(6):dress('CityPerson'+str(i),i%4)
models.instance('player-cycle','Mechanic',(32.1,0,37))
outfits.append(((.075,.19,.29),(.075,.19,.29)))
dress('Mechanic',len(outfits)-1)
for n in g['nodes']:
    if n.get('name','').startswith('Mechanic_Walk'):n['scale']=[0,0,0]
for i,xx in enumerate((-64,-58)):
    extras=[]
    for source in ('PoliceLivery','BeaconRedMesh','BeaconBlueMesh'):
        shifted={}
        for material,(p,n,u,idx) in groups[source].items():
            coords=[v+(xx+9.4 if j%3==0 else 58 if j%3==2 else 0) for j,v in enumerate(p)]
            shifted[material]=(coords,n,u,idx)
        name='Yard'+str(i)+source
        extras.append(node(name,mesh(name,shifted)))
    models.instance('sedan','YardPolice'+str(i),(xx,0,64),rotation=(0,1,0,0),scale=(.975,1,.93),paint=(.72,.74,.72),extra=extras)
# Project the livery onto each door skin in hinge space. The stripe follows
# the hinge and the curved panel when the door opens or is damaged.
def door_surface(car,suffix):
    n=next(n for n in g['nodes'] if n.get('name')==car+'_door_'+suffix+'_body')
    offset=n.get('translation',(0,0,0));scale=n.get('scale',(1,1,1))
    triangles=[]
    for prim in g['meshes'][n['mesh']]['primitives']:
        p=[tuple(offset[k]+v[k]*scale[k] for k in range(3))
           for v in array_values(prim['attributes']['POSITION'],'<fff')]
        ids=primitive_indices(prim,p)
        triangles.extend(tuple(p[t] for t in ids[i:i+3]) for i in range(0,len(ids),3))
    return triangles
for side,suffixes in ((1,('FL','RL')),(-1,('FR','RR'))):
    for suffix in suffixes:
        triangles=door_surface('PoliceCar',suffix)
        def surface_x(y,z):
            hits=[]
            for a,b,c in triangles:
                den=(b[2]-c[2])*(a[1]-c[1])+(c[1]-b[1])*(a[2]-c[2])
                if abs(den)<1e-10:continue
                u=((b[2]-c[2])*(y-c[1])+(c[1]-b[1])*(z-c[2]))/den
                v=((c[2]-a[2])*(y-c[1])+(a[1]-c[1])*(z-c[2]))/den
                if u>=0 and v>=0 and u+v<=1:
                    hits.append(u*a[0]+v*b[0]+(1-u-v)*c[0])
            return (max(hits) if side>0 else min(hits)) if hits else None
        z0,z1=(-1.19,-.045) if suffix[0]=='F' else (-.81,-.045)
        grid=[]
        for iz in range(33):
            z=z0+(z1-z0)*iz/32;row=[]
            for iy in range(4):
                y=.09+.10*iy/3;x=surface_x(y,z)
                row.append(None if x is None else (x+side*.003,y,z))
            grid.append(row)
        label='DoorStripe'+suffix
        for iz in range(32):
            for iy in range(3):
                pts=[grid[iz][iy],grid[iz+1][iy],grid[iz+1][iy+1],grid[iz][iy+1]]
                if any(p is None for p in pts):continue
                if side>0:pts.reverse()
                quad(label,police_blue,*pts,norm=(side,0,0))
        if label not in groups:raise ValueError('No projected door stripe: '+suffix)
        stripe_mesh=mesh(label,groups[label])
        for car in ('PoliceCar','CityPatrol','YardPolice0','YardPolice1'):
            door=next(n for n in g['nodes'] if n.get('name')==car+'_door_'+suffix)
            door.setdefault('children',[]).append(node(car+'_'+label,stripe_mesh))
# Light states share the exact lens geometry and inherit the panel transform.
# Amber is restricted to the outer portion of each lens.
turn_on=mat('Amber turn indicator',(.95,.36,.008),.25,emissive=(1.6,.48,.008))
vehicle_prefixes=([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
                  [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]+
                  [f'CityCar{i}' for i in range(3)]+['CityPatrol']+
                  [f'TrafficCar{i}' for i in range(3)])
polo_cars=['SpawnCar5','TrafficCar0','TrafficCar1','CityCar0']
for source_car,group_cars in [('PoliceCar',[c for c in vehicle_prefixes if c not in polo_cars]),
                              ('SpawnCar5',polo_cars)]:
    lamp_meshes={}
    for lamp,materials in [('Head', [front_on, None, front_on]),
                           ('Tail', [tail_on, brake_on, None, tail_on, brake_on])]:
        for side in ('L','R'):
            source=next(n for n in g['nodes'] if n.get('name')==source_car+'_' +
                        ('headlamp_lens_' if lamp=='Head' else 'taillamp_lens_')+side)
            original=g['meshes'][source['mesh']]
            states=(1,2,3) if lamp=='Head' else (1,2,3,4,5)
            for state,material in zip(states,materials):
                turn=state in ((2,3) if lamp=='Head' else (3,4,5))
                parts=[]
                for prim in original['primitives']:
                    p=copy.deepcopy(prim)
                    if not turn:
                        p['material']=material;parts.append(p);continue
                    coords=array_values(p['attributes']['POSITION'],'<fff')
                    ids=primitive_indices(p,coords)
                    lo=min(v[0] for v in coords);hi=max(v[0] for v in coords)
                    # L is the positive-X side in the source model.
                    cutoff=lo+(hi-lo)*(.72 if side=='L' else .28)
                    bins=[[],[]]
                    for j in range(0,len(ids),3):
                        ids3=ids[j:j+3];x=sum(coords[t][0] for t in ids3)/3
                        outer=x>=cutoff if side=='L' else x<=cutoff
                        bins[int(outer)].extend(ids3)
                    for which,indices in enumerate(bins):
                        if not indices:continue
                        q=copy.deepcopy(p)
                        q['indices']=accessor(array.array('I',indices).tobytes(),'SCALAR',len(indices),5125,34963)
                        if which:q['material']=turn_on
                        elif material is not None:q['material']=material
                        parts.append(q)
                g['meshes'].append({'name':f'{lamp}{side}State{state}','primitives':parts})
                lamp_meshes[lamp,side,state]=len(g['meshes'])-1
            for car in group_cars:
                target=next(n for n in g['nodes'] if n.get('name')==car+'_'+
                            ('headlamp_lens_' if lamp=='Head' else 'taillamp_lens_')+side)
                for state in states:
                    target.setdefault('children',[]).append(
                        node(f'{car}_{lamp}{side}State{state}',lamp_meshes[lamp,side,state]))
models.instance('inspector','YardGuard',(0,0,0))
models.instance('inspector','PlayerDisguise',(0,0,0))
models.instance('inspector','Inspector')
batonBlack=mat('Traffic baton black',(.025,.025,.025),.72)
batonWhite=mat('Traffic baton white',(.9,.9,.86),.48)
for i in range(6):
    cyl('InspectorBaton',batonBlack if i%2==0 else batonWhite,0,.045+i*.055,0,.023,.055,12)
cyl('InspectorBaton',batonBlack,0,-.045,0,.026,.12,12)
node('InspectorBaton',mesh('InspectorBaton',groups['InspectorBaton']),scene=True)
node('PlayerBaton',mesh('InspectorBaton',groups['InspectorBaton']),scene=True)
node('BatonPickup',mesh('InspectorBaton',groups['InspectorBaton']),scene=True)

models.instance('inspector','DutyOfficer')
for i in range(2):
    models.instance('player-cycle','FuelCashier'+str(i),(208.5+i*3,0,-3.65))
    dress('FuelCashier'+str(i),0)
for i in range(2):
    models.instance('inspector','StationStaff'+str(i),(186+i*8,0,4.35))
# Deform only the duty officer mesh into a seated pose; patrol inspector is unchanged.
for n in g['nodes']:
    if not n.get('name','').startswith('DutyOfficer') or 'mesh' not in n:continue
    model=copy.deepcopy(g['meshes'][n['mesh']])
    for prim in model['primitives']:
        coords=array_values(prim['attributes']['POSITION'],'<fff')
        p=[]
        for x,y,z in coords:
            if y>=.88: ny=y-.40;nz=z
            elif y>=.44: ny=.48;nz=z-(.88-y)*.90
            else: ny=.04+y;nz=z-.396
            p.extend((x,ny,nz))
        mins=[min(p[k::3]) for k in range(3)];maxs=[max(p[k::3]) for k in range(3)]
        prim['attributes']['POSITION']=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
    g['meshes'].append(model);n['mesh']=len(g['meshes'])-1
# Animate the original inspector mesh, retaining its materials and textures.
# Each pose bends the legs at the hips and swings the arms in opposition.
for frame in range(9):
    label='OfficerWalk_'+('Idle' if frame==8 else 'Walk'+str(frame))
    first=len(g['nodes'])
    models.instance('inspector',label)
    phase=0 if frame==8 else math.sin(frame*math.pi/4)
    for n in g['nodes'][first:]:
        if 'mesh' not in n:continue
        model=copy.deepcopy(g['meshes'][n['mesh']])
        for prim in model['primitives']:
            coords=array_values(prim['attributes']['POSITION'],'<fff')
            def smoothstep(a,b,v):
                t=max(0.,min(1.,(v-a)/(b-a)))
                return t*t*(3-2*t)
            def joint(x,y):
                side=1 if x>=0 else -1
                leg=1-smoothstep(.57,.98,y)
                # The hand stays rigidly attached to the forearm. Its weight
                # does not fade out below the elbow.
                arm=smoothstep(.16,.29,abs(x))*(1-smoothstep(1.37,1.52,y))*smoothstep(.93,1.14,y)
                leg*=1-arm
                pivot=(1.40*arm+.88*leg)/(arm+leg) if arm+leg>0 else .88
                return phase*side*(.42*leg-.31*arm),pivot
            p=[]
            for x,y,z in coords:
                angle,pivot=joint(x,y)
                dy=y-pivot
                yy=pivot+dy*math.cos(angle)-z*math.sin(angle)
                zz=dy*math.sin(angle)+z*math.cos(angle)
                # Keep the shoe flatter while preserving the ankle's hip motion.
                if y<.36:
                    foot=1-smoothstep(.18,.36,y)
                    ankle=.14;anchor=ankle-pivot
                    aa=angle*(1-.72*foot)
                    yy=pivot+anchor*math.cos(angle)+(y-ankle)*math.cos(aa)-z*math.sin(aa)
                    zz=anchor*math.sin(angle)+(y-ankle)*math.sin(aa)+z*math.cos(aa)
                p.extend((x,yy,zz))
            mins=[min(p[k::3]) for k in range(3)];maxs=[max(p[k::3]) for k in range(3)]
            prim['attributes']['POSITION']=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
            if 'NORMAL' in prim['attributes']:
                normals=array_values(prim['attributes']['NORMAL'],'<fff')
                nn=[]
                for (nx,ny,nz),(x,y,z) in zip(normals,coords):
                    angle,_=joint(x,y)
                    if y<.36:angle*=1-.72*(1-smoothstep(.18,.36,y))
                    nn.extend((nx,ny*math.cos(angle)-nz*math.sin(angle),ny*math.sin(angle)+nz*math.cos(angle)))
                prim['attributes']['NORMAL']=accessor(array.array('f',nn).tobytes(),'VEC3',len(nn)//3,5126,34962)
        g['meshes'].append(model);n['mesh']=len(g['meshes'])-1
# Independent player copies share the inspector's posed meshes.
def clone_officer_pose(index,old_prefix,new_prefix):
    original=g['nodes'][index]
    node_copy=copy.deepcopy(original)
    node_copy['name']=original.get('name','').replace(old_prefix,new_prefix,1)
    if 'children' in original:
        node_copy['children']=[clone_officer_pose(c,old_prefix,new_prefix) for c in original['children']]
    g['nodes'].append(node_copy)
    return len(g['nodes'])-1
seatroot=next(i for i,n in enumerate(g['nodes']) if n.get('name')=='CitySeat0')
for i in range(1,6):
    g['scenes'][0]['nodes'].append(clone_officer_pose(seatroot,'CitySeat0','CitySeat'+str(i)))
g['scenes'][0]['nodes'].append(clone_officer_pose(seatroot,'CitySeat0','SeatedPlayer'))
g['scenes'][0]['nodes'].append(clone_officer_pose(seatroot,'CitySeat0','PassengerPlayer'))
officer_seat=next(i for i,n in enumerate(g['nodes']) if n.get('name')=='SeatedOfficer')
g['scenes'][0]['nodes'].append(clone_officer_pose(officer_seat,'SeatedOfficer','PassengerOfficer'))
g['scenes'][0]['nodes'].append(clone_officer_pose(officer_seat,'SeatedOfficer','CityPatrolDriver'))
for frame in range(9):
    suffix='Idle' if frame==8 else 'Walk'+str(frame)
    source='OfficerWalk_'+suffix
    root=next(i for i,n in enumerate(g['nodes']) if n.get('name')==source)
    g['scenes'][0]['nodes'].append(clone_officer_pose(root,source,'PlayerOfficer_'+suffix))
    g['scenes'][0]['nodes'].append(clone_officer_pose(root,source,'CityOfficer_'+suffix))
for i in range(3):
    g['scenes'][0]['nodes'].append(clone_officer_pose(seatroot,'CitySeat0','TrafficDriver'+str(i)))
g['scenes'][0]['nodes'].append(clone_officer_pose(officer_seat,'SeatedOfficer','StreetPatrolDriver'))
# Independent walking actors used when occupants leave a captured vehicle.
for i in range(6):
    source='CityPerson'+str(i)
    root=next(j for j,n in enumerate(g['nodes']) if n.get('name')==source)
    g['scenes'][0]['nodes'].append(clone_officer_pose(root,source,'ExitPerson'+str(i)))
    g['scenes'][0]['nodes'].append(clone_officer_pose(seatroot,'CitySeat0','ExitSeat'+str(i)))
for i in range(6,8):
    children=[]
    for frame in range(9):
        suffix='Idle' if frame==8 else 'Walk'+str(frame)
        name='PlayerOfficer_'+suffix
        root=next(j for j,n in enumerate(g['nodes']) if n.get('name')==name)
        children.append(clone_officer_pose(root,name,'ExitPerson'+str(i)+'_'+suffix))
    node('ExitPerson'+str(i),children=children,scene=True)
    g['scenes'][0]['nodes'].append(clone_officer_pose(officer_seat,'SeatedOfficer','ExitSeat'+str(i)))
for i in range(8):
    label='ExitSeat'+str(i)
    root=next(j for j,n in enumerate(g['nodes']) if n.get('name')==label)
    g['scenes'][0]['nodes'].append(clone_officer_pose(root,label,'ExitPassengerSeat'+str(i)))
# Station inspector uses the existing uniform and a purely visual held prop.
# Three poses share the same source skin and retain its materials.
for pose,frame in enumerate(range(9)):
    suffix='Idle' if frame==8 else 'Walk'+str(frame)
    source='OfficerWalk_'+suffix
    root=next(i for i,n in enumerate(g['nodes']) if n.get('name')==source)
    first=len(g['nodes'])
    clone=clone_officer_pose(root,source,'StationOfficerPose'+str(pose))
    for n in g['nodes'][first:]:
        if 'mesh' not in n:continue
        model=copy.deepcopy(g['meshes'][n['mesh']])
        for prim in model['primitives']:
            coords=array_values(prim['attributes']['POSITION'],'<fff')
            outp=[]
            for x,y,z in coords:
                def smooth(a,b,v):
                    t=max(0.,min(1.,(v-a)/(b-a)));return t*t*(3-2*t)
                w=smooth(.15,.27,abs(x))*(1-smooth(1.35,1.49,y))*smooth(.93,1.14,y)
                a=.95*w;dy=y-1.40
                yy=1.40+dy*math.cos(a)-z*math.sin(a)
                zz=dy*math.sin(a)+z*math.cos(a)
                hand=1-smooth(1.05,1.30,y)
                xx=x-math.copysign((.08+.09*hand)*w,x)
                yy+=.12*hand*w
                zz+=.12*hand*w
                outp.extend((xx,yy,zz))
            mins=[min(outp[k::3]) for k in range(3)];maxs=[max(outp[k::3]) for k in range(3)]
            prim['attributes']['POSITION']=accessor(array.array('f',outp).tobytes(),'VEC3',len(outp)//3,5126,34962,(mins,maxs))
        g['meshes'].append(model);n['mesh']=len(g['meshes'])-1
    g['scenes'][0]['nodes'].append(clone)
node('StationOfficerProp',mesh('StationOfficerProp',groups['Rifle']),scene=True)

# Remove the right arm from the standing/walking meshes used with a torch.
# A separately articulated sleeve and gripping hand replace it at runtime.
def torch_body(index,label):
    original=g['nodes'][index]
    n=copy.deepcopy(original);n['name']=label
    if 'children' in n:
        n['children']=[torch_body(c,label+'Part'+str(j)) for j,c in enumerate(original['children'])]
    if 'mesh' in n:
        model=copy.deepcopy(g['meshes'][n['mesh']]);parts=[]
        for prim in model['primitives']:
            coords=array_values(prim['attributes']['POSITION'],'<fff')
            ids=primitive_indices(prim,coords)
            kept=[]
            for j in range(0,len(ids),3):
                triangle=ids[j:j+3]
                x,y,z=(sum(coords[t][k] for t in triangle)/3 for k in range(3))
                if x>(.19 if y>1.05 else .215) and .68<y<1.30:continue
                kept.extend(triangle)
            if kept:
                prim['indices']=accessor(array.array('I',kept).tobytes(),'SCALAR',len(kept),5125,34963)
                parts.append(prim)
        model['primitives']=parts
        if parts:
            g['meshes'].append(model);n['mesh']=len(g['meshes'])-1
        else:n.pop('mesh')
    g['nodes'].append(n)
    return len(g['nodes'])-1
for outfit,source in enumerate(('PlayerRoot','PlayerOfficer')):
    for frame in range(9):
        suffix='Idle' if frame==8 else 'Walk'+str(frame)
        root=next(i for i,n in enumerate(g['nodes']) if n.get('name')==source+'_'+suffix)
        g['scenes'][0]['nodes'].append(torch_body(root,f'FlashBody{outfit}_{frame}'))
def torch_crouch(index,label,amount):
    original=g['nodes'][index];n=copy.deepcopy(original);n['name']=label
    if 'children' in n:
        n['children']=[torch_crouch(c,label+'Part'+str(j),amount) for j,c in enumerate(original['children'])]
    if 'mesh' in n:
        model=copy.deepcopy(g['meshes'][n['mesh']])
        for prim in model['primitives']:
            coords=array_values(prim['attributes']['POSITION'],'<fff');p=[]
            for x,y,z in coords:
                h=max(0,min(1,y/.88));bend=math.sin(math.pi*h)
                p.extend((x,y-.53*amount*h,z+amount*(.24*bend-.15*h)))
            mins=[min(p[k::3]) for k in range(3)];maxs=[max(p[k::3]) for k in range(3)]
            prim['attributes']['POSITION']=accessor(array.array('f',p).tobytes(),'VEC3',len(p)//3,5126,34962,(mins,maxs))
        g['meshes'].append(model);n['mesh']=len(g['meshes'])-1
    g['nodes'].append(n);return len(g['nodes'])-1
for outfit in range(2):
    root=next(i for i,n in enumerate(g['nodes']) if n.get('name')==f'FlashBody{outfit}_8')
    for step in range(1,5):
        g['scenes'][0]['nodes'].append(torch_crouch(root,f'FlashCrouch{outfit}_{step}',step/4))
# Fit one plate to each end of the sedan, in the same space as its body.
# The imported blank plates are omitted by ModelLibrary.
plate_cars=([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
            [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]+
            [f'TrafficCar{i}' for i in range(3)]+[f'CityCar{i}' for i in range(3)]+['CityPatrol'])
from license_plates import plate_image, plate_number
def russian_plate(text,region,police=False):
    return mat('Registration '+text+' '+region,(1,1,1),.7,texture=tex(jpg(plate_image(text,region,police))))
import json
polo_plate=json.loads((base/'tools/assets/polo_plates.json').read_text())
for k,car in enumerate(plate_cars):
    police=car in ('PoliceCar','YardPolice0','YardPolice1','CityPatrol')
    code=plate_number(k,police)
    pm=russian_plate(code,('77','50','97','90')[k%4],police)
    pg='NumberPlate'+str(k)
    for side in (-1,1):
        if car in polo_cars:
            mount=polo_plate['rear' if side<0 else 'front']
            y=mount['height']
            z=mount['z']+side*.012
        else:
            y=.71 if side<0 else .54
            z=side*2.445
        box(pg,black,0,y,z,.565,.145,.018)
        face_panel(pg,pm,0,y,z+side*.012,.52,.112,side)
    root=next(n for n in g['nodes'] if n.get('name')==car)
    placed=g['nodes'][root['children'][0]]
    placed.setdefault('children',[]).append(node(pg,mesh(pg,groups[pg])))
# Match paint primitives offline, including paint on the articulated doors.
paintRows=[]
for n in g['nodes']:
    name=n.get('name','')
    if not name.startswith('CarFallback') or 'mesh' not in n:continue
    for i,pr in enumerate(g['meshes'][n['mesh']]['primitives']):
        if g['materials'][pr['material']]['name'] in ('paint','paint_body'):
            paintRows.append(f"{name} {i}")
spawnRows=[]
for n in g['nodes']:
    name=n.get('name','')
    if not name.startswith('SpawnCar') or 'mesh' not in n:continue
    for i,pr in enumerate(g['meshes'][n['mesh']]['primitives']):
        if g['materials'][pr['material']]['name'] in ('paint','paint_body'):
            spawnRows.append(f"{name} {i}")
cityPaint=[]
for n in g['nodes']:
    name=n.get('name','')
    if not name.startswith('CityCar') or 'mesh' not in n:continue
    for i,pr in enumerate(g['meshes'][n['mesh']]['primitives']):
        if g['materials'][pr['material']]['name'] in ('paint','paint_body'):
            cityPaint.append(f"{name} {i}")
(out/'city_paints.txt').write_text('\n'.join(cityPaint))
trafficPaint=[]
for n in g['nodes']:
    name=n.get('name','')
    if not name.startswith('TrafficCar') or 'mesh' not in n:continue
    for i,pr in enumerate(g['meshes'][n['mesh']]['primitives']):
        if g['materials'][pr['material']]['name'] in ('paint','paint_body'):
            trafficPaint.append(f"{name} {i}")
(out/'traffic_paints.txt').write_text('\n'.join(trafficPaint))
(out/'spawn_paints.txt').write_text('\n'.join(spawnRows))
(out/'paint_parts.txt').write_text('\n'.join(paintRows))
# Steering pivots and rotating wheel nodes are separate glTF nodes.
# Emit explicit parts so the steering-wheel inside the cabin is excluded.
wheelRows=[]
for prefix in ([f'CarFallback{i}' for i in range(6)]+['PoliceCar']+
               [f'YardPolice{i}' for i in range(2)]+[f'SpawnCar{i}' for i in range(6)]):
    for part in ('steer_FL','steer_FR','wheel_FL','wheel_FR','wheel_RL','wheel_RR'):
        name=prefix+'_'+part
        if not any(n.get('name')==name for n in g['nodes']):
            raise ValueError('Missing wheel node: '+name)
        wheelRows.append(name)
(out/'wheel_parts.txt').write_text('\n'.join(wheelRows))
credits.extend([
    'Volkswagen Polo taxi geometry: supplied 2017-volkswagen-polo-sedan.zip; verify source licensing before public distribution.',
    'Family Sedan v1, CC0 1.0: https://tevy.dev/models/family-sedan',
    'Casual Walker v1, CC0 1.0: https://tevy.dev/models/casual-walker',
    'Traffic Police Officer, CC0 1.0: https://mint.gg/free-3d-models/traffic-police-officer',
    'Models converted to uncompressed static glTF for mobile rendering.'
])
# Optional actual CC0 street lamp from Poly Haven, embedded with all dependencies.
def append_polyhaven_model(asset_id,position):
    info=poly_info(asset_id);level=info['gltf']['1k'];entry=level.get('gltf') or level.get('glTF')
    if not entry:raise ValueError('No glTF entry')
    from urllib.parse import urljoin,unquote
    src=json.loads(get_url(entry['url'])); inc=entry.get('include',{})
    def dep(uri):
        u=inc.get(uri) or inc.get(unquote(uri))
        return get_url(u['url'] if isinstance(u,dict) and 'url' in u else urljoin(entry['url'],uri))
    # Resolve all external bytes before mutating the destination.
    buffers=[dep(b['uri']) for b in src.get('buffers',[])]
    images=[dep(i['uri']) if 'uri' in i else None for i in src.get('images',[])]
    if src.get('skins') or src.get('animations'):raise ValueError('Expected static prop')
    if src.get('extensionsRequired'):raise ValueError('Unsupported requiring extensions')
    if any(p.get('extensions') for m in src.get('meshes',[]) for p in m['primitives']):
        raise ValueError('Unsupported optional lamp primitive extensions')
    if any(not all(k in src['accessors'][p['attributes']['POSITION']] for k in ('min','max'))
           for m in src.get('meshes',[]) for p in m['primitives']):
        raise ValueError('Optional lamp has no position bounds')

    keys=['bufferViews','accessors','images','samplers','textures','materials','meshes','nodes'];off={k:len(g[k]) for k in keys}
    bo=[]
    for b in buffers:
        while len(blob)%4:blob.append(0)
        bo.append(len(blob));blob.extend(b)
    for v in src.get('bufferViews',[]):
        v=dict(v);v['byteOffset']=v.get('byteOffset',0)+bo[v['buffer']];v['buffer']=0;g['bufferViews'].append(v)
    for a in src.get('accessors',[]):
        a=dict(a)
        if 'bufferView' in a:a['bufferView']+=off['bufferViews']
        if 'sparse' in a:
            for k in ['indices','values']:a['sparse'][k]['bufferView']+=off['bufferViews']
        g['accessors'].append(a)
    for i,data in zip(src.get('images',[]),images):
        i=dict(i)
        if data is not None:
            uri=i.pop('uri');i['bufferView']=append(data);i['mimeType']=i.get('mimeType','image/png' if uri.lower().endswith('.png') else 'image/jpeg')
        else:i['bufferView']+=off['bufferViews']
        g['images'].append(i)
    g['samplers'].extend(src.get('samplers',[]))
    for t in src.get('textures',[]):
        if 'sampler' in t:t['sampler']+=off['samplers']
        if 'source' in t:t['source']+=off['images']
        g['textures'].append(t)
    def remap_textures(obj):
        if isinstance(obj,dict):
            for k,v in obj.items():
                if k.lower().endswith('texture') and isinstance(v,dict) and 'index' in v:v['index']+=off['textures']
                else:remap_textures(v)
        elif isinstance(obj,list):
            for item in obj:remap_textures(item)
    for m in src.get('materials',[]):remap_textures(m);g['materials'].append(m)
    for m in src.get('meshes',[]):
        for p in m['primitives']:
            if 'indices' in p:p['indices']+=off['accessors']
            if 'material' in p:p['material']+=off['materials']
            p['attributes']={k:v+off['accessors'] for k,v in p['attributes'].items()}
        g['meshes'].append(m)
    for n in src.get('nodes',[]):
        if 'mesh' in n:n['mesh']+=off['meshes']
        if 'children' in n:n['children']=[k+off['nodes'] for k in n['children']]
        g['nodes'].append(n)
    roots=[i+off['nodes'] for i in src['scenes'][src.get('scene',0)]['nodes']]
    placed=node('PolyHaven street lamp',translation=position,children=roots)
    node('StreetPole14',children=[placed],scene=True)
    if src.get('extensionsUsed'):g['extensionsUsed']=list(set(g.get('extensionsUsed',[])+src['extensionsUsed']))
    credits.append('CC0 model: https://polyhaven.com/a/'+asset_id+' — Josh Dean')
lamp_imported=False
if args.download:
    try:
        append_polyhaven_model('street_lamp_01',[7.15,.12,6.5]);lamp_imported=True
    except Exception as e:print('Optional lamp unavailable:',str(e)[:160])
if not lamp_imported:
    cyl('StreetPole14',steel,7.15,2.55,6.5,.075,5.1,12)
    box('StreetPole14',light,7.15,5.02,6.5,.5,.12,.3)
    node('StreetPole14',mesh('StreetPole14',groups['StreetPole14']),scene=True)
# The procedural player is always available. Avoid downloading an unused avatar
# that cannot be loaded safely on the target device.
# Real photograph-based sky for Filament cmgen (optional).
if args.download:
    try:
        sky_asset='kloofendal_38d_partly_cloudy_puresky'
        files=poly_info(sky_asset)
        f=next((group[res]['hdr'] for res in ('2k','1k') for group in files.values() if isinstance(group,dict) and res in group and 'hdr' in group[res]),None)
        if f is None:raise ValueError('HDRI map not listed')
        (cache/'sky.hdr').write_bytes(get_url(f['url']))
        credits.append('CC0 HDRI: https://polyhaven.com/a/'+sky_asset+' — Greg Zaal, Jarod Guest')
        print('Downloaded photographic sky')
    except Exception as e:print('Optional sky unavailable:',str(e)[:160])
contact_ped=mesh('ContactPed',groups['ContactPed'])
for i in range(11):node('ContactActor'+str(i),contact_ped,translation=(0,-100,0),scene=True)
contact_mesh=mesh('ContactVehicle',groups['ContactVehicle'])
for label in vehicle_prefixes:
    root=next(n for n in g['nodes'] if n.get('name')==label)
    placed=g['nodes'][root['children'][0]]
    placed.setdefault('children',[]).append(node(label+'_Contact',contact_mesh))
from vehicle_variants import reshape
# Estate and crossover silhouettes share the existing articulated vehicle hierarchy.
for label,shape in (('CityCar1',(.10,.16,.015)),('SpawnCar0',(.10,.16,.015)),
                    ('CityCar2',(.23,.07,.045)),('SpawnCar1',(.23,.07,.045)),
                    ('TrafficCar2','van'),('SpawnCar3','van')):
    roof=reshape(g,label,shape,array_values,accessor)
    if roof:
        top,zc,span=roof;length=max(.55,min(1.35,span*.72))
        rail='VariantRail'+label
        for side in (-1,1):
            box(rail,black,side*.46,top+.035,zc,.045,.055,length)
            for end in (-1,1):
                box(rail,steel,side*.46,top-.045,zc+end*length*.38,.055,.18,.065)
        root=next(n for n in g['nodes'] if n.get('name')==label)
        root.setdefault('children',[]).append(node(rail,mesh(rail,groups[rail])))
from kinemiq_bake import bake as bake_kinemiq
bake_kinemiq(g, blob, accessor, array_values, base/'tools/assets/kinemiq.zip')
# Independent sidewalk actors reuse the baked meshes and materials.
from district_pedestrians import add_district_pedestrians
add_district_pedestrians(g, node, clone_officer_pose, contact_ped)
# Independent ambient vehicles and seated drivers share the original meshes.
for i in range(6):
    source='PoliceCar' if i%3==2 else 'TrafficCar2'
    root=next(j for j,n in enumerate(g['nodes']) if n.get('name')==source)
    g['scenes'][0]['nodes'].append(clone_officer_pose(root,source,'AmbientCar'+str(i)))
    driver_name='SeatedOfficer' if i%3==2 else 'CitySeat0'
    driver=next(j for j,n in enumerate(g['nodes']) if n.get('name')==driver_name)
    g['scenes'][0]['nodes'].append(clone_officer_pose(driver,driver_name,'AmbientDriver'+str(i)))


from material_detail import apply_details
apply_details(g,tex)
credits.append('KinemIQ / Quaternius Universal Animation Library — CC0 1.0: https://kinemiq.app/free-game-animations/')
# Write binary glTF and native collision data.
while len(blob)%4:blob.append(0)
g['buffers'][0]['byteLength']=len(blob)
j=json.dumps(g,separators=(',',':'),ensure_ascii=False).encode()
j+=b' '*(-len(j)%4)
data=struct.pack('<4sII',b'glTF',2,12+8+len(j)+8+len(blob))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(blob),b'BIN\0')+blob
(out/'street.glb').write_bytes(data)
(out/'colliders.txt').write_text('\n'.join(' '.join(str(round(v,4)) for v in row) for row in colliders))
(out/'credits.txt').write_text('\n'.join(credits))
print(f'Generated {len(data)/1048576:.1f} MiB scene, {len(g["meshes"])} meshes, {len(g["materials"])} materials, {len(colliders)} colliders')


# Low-volume, seamless original outdoor ambience for the Android audio loop.
import wave
rate=22050
duration=12
rng=random.Random(921)
samples=array.array('h')
low=0.0
for i in range(rate*duration):
    t=i/rate
    # Taper the ends so the loop joins cleanly.
    edge=min(1.,t/.10,(duration-t)/.10)
    noise=rng.uniform(-1,1)
    low=.985*low+.015*noise
    traffic=0.
    for center in (2.5,7.8,10.3):
        envelope=math.exp(-((t-center)/.72)**2)
        traffic+=envelope*(.022*math.sin(2*math.pi*(72*t+1.6*math.sin(t)))+.05*low)
    value=edge*(.10*low+.003*noise+traffic)
    samples.append(int(max(-1,min(1,value))*32767))
if __import__('sys').byteorder!='little':samples.byteswap()
with wave.open(str(out/'city_ambience.wav'),'wb') as f:
    f.setnchannels(1);f.setsampwidth(2);f.setframerate(rate);f.writeframes(samples.tobytes())

# Short original impulse effects for simultaneous mobile playback.
for name,baseHz,decay in [('pistol',145,.058),('rifle',94,.083)]:
    samples=array.array('h');low=0
    for i in range(int(.52*rate)):
        t=i/rate;noise=rng.uniform(-1,1);low=.58*low+.42*noise
        tail=.10*math.exp(-abs(t-.097)/.035)*noise
        value=(.64*low+.24*math.sin(2*math.pi*baseHz*t))*math.exp(-t/decay)+tail
        samples.append(int(32767*max(-1,min(1,value))*min(1,i/8)))
    if __import__('sys').byteorder!='little':samples.byteswap()
    with wave.open(str(out/(name+'.wav')),'wb') as f:
        f.setparams((1,2,rate,0,'NONE','not compressed'));f.writeframes(samples.tobytes())






# Starter motor, compression strokes and optional ignition, prepared for SoundPool.
for failed in (False,True):
    duration=1.65; samples=array.array('h'); rng=random.Random(144)
    phase=0.;filtered=0.
    for i in range(int(rate*duration)):
        t=i/rate; noise=rng.uniform(-1,1);filtered=.7*filtered+.3*noise
        hz=(76+5*math.sin(2*math.pi*3*t)) if failed else 72+34*min(1,t/.65)
        phase+=2*math.pi*hz/rate
        compression=.67+.33*math.sin(2*math.pi*6.2*t)
        env=min(1.,t/.018,(duration-t)/.035)
        ignition=0 if failed else .28*math.exp(-((t-1.49)/.065)**2)*math.sin(phase*.52)
        value=env*(compression*(.55*math.sin(phase)+.20*math.sin(phase*2)+.09*math.sin(phase*3))+.12*filtered+ignition)
        samples.append(int(31000*max(-1,min(1,value))))
    if __import__('sys').byteorder!='little':samples.byteswap()
    with wave.open(str(out/('starter_failed.wav' if failed else 'starter.wav')),'wb') as f:
        f.setparams((1,2,rate,0,'NONE','not compressed'));f.writeframes(samples.tobytes())

# Precompute collision data once at build time, then package independently loadable districts.
values=[round(v,4) for row in colliders for v in row]
(out/'colliders.bin').write_bytes(struct.pack('<%df'%len(values),*values))
from split_scene import split
split(out/'street.glb',out)
(out/'street.glb').replace(cache/'street_full.glb')
