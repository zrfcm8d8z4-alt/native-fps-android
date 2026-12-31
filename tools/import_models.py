"""Embed the bundled, uncompressed CC0 static glTF models in the generated scene."""
import copy
import gzip
import json
import struct
from pathlib import Path

class ModelLibrary:
    def __init__(self, scene, binary, directory):
        self.g=scene
        self.binary=binary
        self.directory=Path(directory)
        self.models={}
    def load(self,name):
        if name in self.models:return self.models[name]
        data=gzip.open(self.directory/(name+'.glb.gz'),'rb').read()
        magic,version,size=struct.unpack_from('<4sII',data)
        assert magic==b'glTF' and version==2 and size==len(data)
        n,kind=struct.unpack_from('<I4s',data,12)
        assert kind==b'JSON'
        src=json.loads(data[20:20+n])
        assert not src.get('skins') and not src.get('extensionsRequired')
        length,kind=struct.unpack_from('<I4s',data,20+n)
        assert kind==b'BIN\0'
        payload=data[28+n:28+n+length]
        while len(self.binary)%4:self.binary.append(0)
        start=len(self.binary);self.binary.extend(payload)
        keys=['bufferViews','accessors','images','samplers','textures','materials','meshes','nodes']
        off={k:len(self.g[k]) for k in keys}
        for v in src.get('bufferViews',[]):
            v=copy.deepcopy(v);v['buffer']=0;v['byteOffset']=v.get('byteOffset',0)+start
            self.g['bufferViews'].append(v)
        for a in src.get('accessors',[]):
            a=copy.deepcopy(a)
            if 'bufferView' in a:a['bufferView']+=off['bufferViews']
            if 'sparse' in a:
                for k in ('indices','values'):a['sparse'][k]['bufferView']+=off['bufferViews']
            self.g['accessors'].append(a)
        for image in src.get('images',[]):
            image=copy.deepcopy(image)
            assert 'bufferView' in image
            image['bufferView']+=off['bufferViews'];self.g['images'].append(image)
        self.g['samplers'].extend(copy.deepcopy(src.get('samplers',[])))
        for t in src.get('textures',[]):
            t=copy.deepcopy(t)
            if 'source' in t:t['source']+=off['images']
            if 'sampler' in t:t['sampler']+=off['samplers']
            self.g['textures'].append(t)
        def remap(obj):
            if isinstance(obj,dict):
                for k,v in obj.items():
                    if k.lower().endswith('texture') and isinstance(v,dict) and 'index' in v:v['index']+=off['textures']
                    else:remap(v)
            elif isinstance(obj,list):
                for v in obj:remap(v)
        for m in src.get('materials',[]):
            m=copy.deepcopy(m);remap(m)
            if name=='sedan' and m.get('name')=='glass':
                m['pbrMetallicRoughness']['baseColorFactor']=[.18,.24,.28,.55]
                m['pbrMetallicRoughness']['roughnessFactor']=.12
                m['alphaMode']='BLEND'
            # The physical lenses are unlit until the vehicle switches them on.
            if name=='sedan' and m.get('name') in ('light_front','light_rear'):
                m.pop('emissiveFactor',None)
                m.pop('emissiveTexture',None)
            self.g['materials'].append(m)
        meshes=[]
        for m in src['meshes']:
            m=copy.deepcopy(m)
            for p in m['primitives']:
                if 'indices' in p:p['indices']+=off['accessors']
                for k in p['attributes']:p['attributes'][k]+=off['accessors']
                if 'material' in p:p['material']+=off['materials']
            meshes.append(m)
        result={'src':src,'meshes':meshes,'offset':off}
        self.models[name]=result
        return result
    def add_node(self,node):
        self.g['nodes'].append(node)
        return len(self.g['nodes'])-1
    def instance(self,name,label,position=(0,0,0),rotation=None,scale=None,paint=None,glass_label=None,extra=None):
        model=self.load(name);src=model['src'];off=model['offset']
        material_map={}
        if paint is not None:
            for i,m in enumerate(src['materials']):
                if m.get('name') in ('paint','paint_body'):
                    m=copy.deepcopy(self.g['materials'][off['materials']+i])
                    p=m['pbrMetallicRoughness'];p.pop('baseColorTexture',None)
                    p['baseColorFactor']=list(paint)+[1]
                    self.g['materials'].append(m);material_map[off['materials']+i]=len(self.g['materials'])-1
        solid_nodes=[];glass_nodes=[]
        def clone(index):
            node=copy.deepcopy(src['nodes'][index])
            original_name=node.pop('name','')
            node['name']=label+'_'+original_name
            children=node.pop('children',[])
            if children:
                node['children']=[clone(c) for c in children]
            if name=='sedan' and original_name=='plates':
                node.pop('mesh',None)
            if 'mesh' in node:
                mesh=model['meshes'][node.pop('mesh')]
                solid=[];glass=[]
                for p in mesh['primitives']:
                    p=copy.deepcopy(p)
                    material=p.get('material',-1)
                    matname=self.g['materials'][material].get('name','') if material>=0 else ''
                    if material in material_map:p['material']=material_map[material]
                    (glass if glass_label and matname=='glass' else solid).append(p)
                if glass:
                    # Keep glazing attached to its door hierarchy.
                    solid.extend(glass)
                if solid:
                    sm=copy.deepcopy(mesh);sm['primitives']=solid
                    self.g['meshes'].append(sm);node['mesh']=len(self.g['meshes'])-1
            return self.add_node(node)
        roots=[clone(i) for i in src['scenes'][src.get('scene',0)]['nodes']]
        place={'children':roots,'translation':list(position)}
        if rotation:place['rotation']=list(rotation)
        if scale:place['scale']=list(scale)
        placed=self.add_node(place)
        root={'name':label,'children':[placed]+(extra or [])}
        self.g['scenes'][0]['nodes'].append(self.add_node(root))
        if glass_label:
            gp={'children':glass_nodes,'translation':list(position)}
            if rotation:gp['rotation']=list(rotation)
            if scale:gp['scale']=list(scale)
            gr=self.add_node(gp)
            self.g['scenes'][0]['nodes'].append(self.add_node({'name':glass_label,'children':[gr]}))
