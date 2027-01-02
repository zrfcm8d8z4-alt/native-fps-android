"""Shape coherent vehicle variants in the root coordinate system.

All body panels, hinges, glazing and lamp children use the same deformation.
The lower running gear and the ground contact positions remain unchanged.
"""
import copy
import numpy as np
from split_scene import local

def deform(points, lift, stretch, width):
    p=np.asarray(points,dtype=float)
    y=p[:,1];z=p[:,2];x=p[:,0]
    t=np.clip((y-.72)/.66,0,1)
    s=t*t*(3-2*t)
    ds=6*t*(1-t)/.66
    out=p.copy()
    out[:,0]=x*(1+width*s)
    out[:,1]=y+lift*s
    out[:,2]=z+stretch*z*s
    # Jacobian in root space, used for normals and tangents.
    jac=np.zeros((len(p),3,3))
    jac[:,0,0]=1+width*s;jac[:,0,1]=x*width*ds
    jac[:,1,1]=1+lift*ds
    jac[:,2,1]=stretch*z*ds;jac[:,2,2]=1+stretch*s
    return out,jac

def van_deform(points):
    """Raise the cabin and extend its rear roof without moving the running gear."""
    p=np.asarray(points,dtype=float);x,y,z=p.T
    def smooth(lo,hi,v):
        t=np.clip((v-lo)/(hi-lo),0,1)
        return t*t*(3-2*t),6*t*(1-t)/(hi-lo)
    t,dt=smooth(.95,1.40,y)
    r,dr=smooth(-.30,.70,z)
    out=p.copy()
    out[:,0]=x*(1+.025*t)
    out[:,1]=y+t*(.55+.08*r)
    out[:,2]=z+.95*t*r
    jac=np.zeros((len(p),3,3))
    jac[:,0,0]=1+.025*t;jac[:,0,1]=x*.025*dt
    jac[:,1,1]=1+dt*(.55+.08*r);jac[:,1,2]=t*.08*dr
    jac[:,2,1]=.95*dt*r;jac[:,2,2]=1+.95*t*dr
    return out,jac

def normalize(v):
    return v/np.maximum(1e-10,np.linalg.norm(v,axis=1,keepdims=True))

def reshape(doc, label, params, read_values, accessor):
    nodes=doc['nodes']
    root=next(i for i,n in enumerate(nodes) if n.get('name')==label)
    work=[]
    def visit(i,parent):
        n=nodes[i]
        m=parent@np.asarray(local(n),float).reshape(4,4).T
        if 'mesh' in n:work.append((i,m))
        for child in n.get('children',[]):visit(child,m)
    # The root itself is controlled by the game. Work in its local space.
    for child in nodes[root].get('children',[]):visit(child,np.eye(4))
    cache={};roof=[]
    for i,m in work:
        n=nodes[i];model=copy.deepcopy(doc['meshes'][n['mesh']])
        a=m[:3,:3];inv=np.linalg.inv(a);offset=m[:3,3]
        for prim in model['primitives']:
            attrs=prim['attributes'];pos=attrs['POSITION']
            key=(pos,attrs.get('NORMAL'),attrs.get('TANGENT'),m.tobytes())
            if key not in cache:
                localp=np.asarray(read_values(pos,'<fff'),float)
                world=localp@a.T+offset
                shaped,jac=van_deform(world) if params=='van' else deform(world,*params)
                roof.append(shaped[shaped[:,1]>1.15])
                result=(shaped-offset)@inv.T
                def write(values,typ):
                    v=values.astype('<f4')
                    limits=(v.min(axis=0).tolist(),v.max(axis=0).tolist()) if typ=='VEC3' else None
                    return accessor(v.tobytes(),typ,len(v),5126,34962,limits)
                out={ 'POSITION':write(result,'VEC3') }
                normal=attrs.get('NORMAL')
                if normal is not None:
                    ns=np.asarray(read_values(normal,'<fff'),float)@inv
                    ns=normalize(np.linalg.solve(jac.transpose(0,2,1),ns[:,:,None])[:,:,0])
                    out['NORMAL']=write(normalize(ns@a),'VEC3')
                tangent=attrs.get('TANGENT')
                if tangent is not None:
                    ts=np.asarray(read_values(tangent,'<ffff'),float)
                    tv=ts[:,:3]@a.T
                    tv=np.einsum('nij,nj->ni',jac,tv)@inv.T
                    tv=normalize(tv)
                    out['TANGENT']=write(np.column_stack((tv,ts[:,3])),'VEC4')
                cache[key]=out
            attrs.update(cache[key])
        doc['meshes'].append(model);n['mesh']=len(doc['meshes'])-1
    if not roof:return None
    samples=np.concatenate(roof,axis=0)
    if not len(samples):return None
    top=float(samples[:,1].max())
    crown=samples[samples[:,1]>top-.06]
    return top,float((crown[:,2].min()+crown[:,2].max())*.5),float(np.ptp(crown[:,2]))
