"""Partition the generated static glTF scene into independently loadable districts."""
import copy
import itertools
import json
import math
import struct
from pathlib import Path

IDENT = (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)

def mul(a,b):
    return tuple(sum(a[k*4+r]*b[c*4+k] for k in range(4)) for c in range(4) for r in range(4))

def local(n):
    if 'matrix' in n:return n['matrix']
    x,y,z,w=n.get('rotation',(0,0,0,1))
    sx,sy,sz=n.get('scale',(1,1,1));tx,ty,tz=n.get('translation',(0,0,0))
    return ((1-2*y*y-2*z*z)*sx,(2*x*y+2*z*w)*sx,(2*x*z-2*y*w)*sx,0,
            (2*x*y-2*z*w)*sy,(1-2*x*x-2*z*z)*sy,(2*y*z+2*x*w)*sy,0,
            (2*x*z+2*y*w)*sz,(2*y*z-2*x*w)*sz,(1-2*x*x-2*y*y)*sz,0,tx,ty,tz,1)

def point(m,p):
    return tuple(sum(m[c*4+r]*p[c] for c in range(3))+m[12+r] for r in range(3))

def split(source, dest):
    raw=Path(source).read_bytes()
    magic,version,total=struct.unpack_from('<4sII',raw)
    assert magic==b'glTF' and version==2 and total==len(raw)
    size,kind=struct.unpack_from('<I4s',raw,12);assert kind==b'JSON'
    g=json.loads(raw[20:20+size])
    bsize,kind=struct.unpack_from('<I4s',raw,20+size);assert kind==b'BIN\0'
    binary=memoryview(raw)[28+size:28+size+bsize]
    for key in ('skins','animations','cameras'):
        if g.get(key):raise ValueError('Unsupported animated or camera scene: '+key)
    nodes=g['nodes'];roots=g['scenes'][g.get('scene',0)]['nodes']
    def bounds(index,parent,points,desc):
        if index in desc:raise ValueError('Node referenced more than once')
        desc.add(index);n=nodes[index];m=mul(parent,local(n))
        if 'skin' in n:raise ValueError('Skin partition is not supported')
        if 'mesh' in n:
            for p in g['meshes'][n['mesh']]['primitives']:
                a=g['accessors'][p['attributes']['POSITION']]
                if 'min' not in a or 'max' not in a:raise ValueError('Missing position bounds')
                for xyz in itertools.product(*zip(a['min'],a['max'])):points.append(point(m,xyz))
        for child in n.get('children',[]):bounds(child,m,points,desc)
    zones=[[],[],[]];seen=set()
    for root in roots:
        pts=[];bounds(root,IDENT,pts,seen)
        if not pts:zone=0
        else:
            lo=[min(p[i] for p in pts) for i in range(3)]
            hi=[max(p[i] for p in pts) for i in range(3)]
            distance=math.hypot((lo[0]+hi[0])/2,(lo[2]+hi[2])/2-28)
            span=math.hypot(hi[0]-lo[0],hi[2]-lo[2])
            zone=0 if span>90 or distance<65 else 1 if distance<145 else 2
        zones[zone].append(root)
    assert sum(map(len,zones))==len(roots)
    dest=Path(dest);dest.mkdir(parents=True,exist_ok=True)
    for zone,selected in enumerate(zones):
        out={k:copy.deepcopy(g[k]) for k in ('asset','extensionsUsed','extensionsRequired','extensions','extras') if k in g}
        out.update(scene=0,scenes=[{'nodes':[]}],buffers=[{}])
        maps={k:{} for k in ('nodes','meshes','accessors','bufferViews','materials','textures','images','samplers')}
        for k in maps:out[k]=[]
        data=bytearray()
        def mapped(kind,index,convert):
            table=maps[kind]
            if index not in table:
                table[index]=len(out[kind]);out[kind].append(None)
                out[kind][table[index]]=convert(copy.deepcopy(g[kind][index]))
            return table[index]
        def bv(i):
            def conv(v):
                if v.get('buffer',0)!=0 or 'extensions' in v:raise ValueError('Unsupported buffer view')
                start=v.get('byteOffset',0);length=v['byteLength']
                while len(data)%4:data.append(0)
                v['byteOffset']=len(data);v['buffer']=0
                data.extend(binary[start:start+length]);return v
            return mapped('bufferViews',i,conv)
        def acc(i):
            def conv(a):
                if 'bufferView' in a:a['bufferView']=bv(a['bufferView'])
                if 'sparse' in a:
                    for part in ('indices','values'):
                        v=a['sparse'][part];v['bufferView']=bv(v['bufferView'])
                return a
            return mapped('accessors',i,conv)
        def img(i):
            def conv(v):
                if 'bufferView' in v:v['bufferView']=bv(v['bufferView'])
                elif 'uri' in v and not v['uri'].startswith('data:'):raise ValueError('External image')
                return v
            return mapped('images',i,conv)
        def tex(i):
            def conv(t):
                if 'source' in t:t['source']=img(t['source'])
                if 'sampler' in t:t['sampler']=mapped('samplers',t['sampler'],lambda x:x)
                for ext in t.get('extensions',{}).values():
                    if 'source' in ext:ext['source']=img(ext['source'])
                return t
            return mapped('textures',i,conv)
        def mat(i):
            def remap(obj):
                if isinstance(obj,dict):
                    for key,v in obj.items():
                        if key.lower().endswith('texture') and isinstance(v,dict) and 'index' in v:v['index']=tex(v['index'])
                        else:remap(v)
                elif isinstance(obj,list):
                    for v in obj:remap(v)
                return obj
            return mapped('materials',i,remap)
        def mesh(i):
            def conv(m):
                for p in m['primitives']:
                    if p.get('extensions'):raise ValueError('Unsupported primitive extension')
                    p['attributes']={k:acc(v) for k,v in p['attributes'].items()}
                    if 'indices' in p:p['indices']=acc(p['indices'])
                    if 'material' in p:p['material']=mat(p['material'])
                    for target in p.get('targets',[]):
                        for k,v in target.items():target[k]=acc(v)
                return m
            return mapped('meshes',i,conv)
        def node(i):
            def conv(n):
                if 'mesh' in n:n['mesh']=mesh(n['mesh'])
                if 'children' in n:n['children']=[node(c) for c in n['children']]
                return n
            return mapped('nodes',i,conv)
        out['scenes'][0]['nodes']=[node(i) for i in selected]
        while len(data)%4:data.append(0)
        out['buffers'][0]['byteLength']=len(data)
        for k in maps:
            if not out[k]:del out[k]
        js=json.dumps(out,separators=(',',':'),ensure_ascii=False).encode()
        js+=b' '*(-len(js)%4)
        result=struct.pack('<4sII',b'glTF',2,28+len(js)+len(data))+struct.pack('<I4s',len(js),b'JSON')+js+struct.pack('<I4s',len(data),b'BIN\0')+data
        (dest/('district%d.glb'%zone)).write_bytes(result)
        print('District',zone,':',len(selected),'roots,',len(result)//1024,'KiB')
    assert len(seen)==len(nodes), 'Unreachable nodes in source scene'

if __name__=='__main__':
    root=Path(__file__).resolve().parents[1]
    split(root/'app/src/main/assets/street.glb',root/'app/src/main/assets')
