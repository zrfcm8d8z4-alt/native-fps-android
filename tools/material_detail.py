"""Seamless, deterministic surface detail for original game materials."""
import io
import numpy as np
from PIL import Image

def periodic_noise(size, band, seed):
    rng=np.random.default_rng(seed)
    white=rng.standard_normal((size,size))
    freq=np.fft.fftfreq(size)
    radius=np.sqrt(freq[:,None]**2+freq[None,:]**2)
    spectrum=np.fft.rfft2(white)
    fy=np.fft.fftfreq(size)[:,None]
    fx=np.fft.rfftfreq(size)[None,:]
    radius=np.sqrt(fx*fx+fy*fy)
    field=np.fft.irfft2(spectrum*np.exp(-.5*(radius/band)**2),s=(size,size))
    return (field-field.mean())/max(1e-8,field.std())

def png(array):
    image=Image.fromarray(np.uint8(np.clip(array,0,255)))
    buf=io.BytesIO();image.save(buf,format='PNG',optimize=True)
    return buf.getvalue()

def detail_maps(kind, size=256):
    y,x=np.mgrid[0:size,0:size]
    fine=periodic_noise(size,.34,31)
    medium=periodic_noise(size,.075,47)
    broad=periodic_noise(size,.018,59)
    if kind=='fabric':
        # Interleaved warp and weft, with a much finer fibre grain.
        warp=np.sin(2*np.pi*x/4);weft=np.sin(2*np.pi*y/4)
        weave=warp*(.65+.35*np.cos(2*np.pi*y/8))+weft*(.65-.35*np.cos(2*np.pi*x/8))
        height=.24*weave+.035*fine+.08*medium
        rough=.86+.035*medium+.018*fine
        strength=.48
    elif kind=='rubber':
        height=.18*medium+.065*fine
        rough=.75+.04*medium+.02*fine
        strength=.32
    elif kind=='skin':
        # Small pores and broad variation, kept below the scale of facial features.
        height=.08*medium+.045*fine
        rough=.57+.045*medium+.025*broad
        strength=.25
    elif kind=='paint':
        # Extremely fine metallic flake, visible only in grazing highlights.
        height=.025*fine+.015*medium
        rough=.25+.018*fine+.012*broad
        strength=.13
    else:
        raise ValueError(kind)
    dx=(np.roll(height,-1,axis=1)-np.roll(height,1,axis=1))*.5
    dy=(np.roll(height,-1,axis=0)-np.roll(height,1,axis=0))*.5
    normal=np.stack((-dx*strength,dy*strength,np.ones_like(dx)),axis=-1)
    normal/=np.linalg.norm(normal,axis=-1,keepdims=True)
    normal=png((normal*.5+.5)*255)
    # glTF uses G for roughness and B for metallic. Keep B white to
    # preserve the material's existing metallic factor.
    arm=np.stack((np.full_like(rough,255),np.clip(rough,0,1)*255,
                  np.full_like(rough,255)),axis=-1)
    return normal,png(arm)

def apply_details(doc, texture):
    used={}
    for mesh in doc['meshes']:
        for p in mesh['primitives']:
            if 'material' in p:
                used.setdefault(p['material'],[]).append('TEXCOORD_0' in p['attributes'])
    maps={}
    for i,material in enumerate(doc['materials']):
        name=material.get('name','').lower()
        kind=None
        if name in ('paint','paint_body') or name.startswith('car paint'):kind='paint'
        elif name in ('dark blue jacket','dark denim','view civilian sleeve',
                       'view dps sleeve','view white uniform gloves'):kind='fabric'
        elif name in ('rubber','shoes','view cuff seam'):kind='rubber'
        elif name in ('skin','view hands skin'):kind='skin'
        if not kind or not used.get(i) or not all(used[i]):continue
        if kind not in maps:
            n,a=detail_maps(kind)
            maps[kind]=(texture(n,'image/png'),texture(a,'image/png'))
        n,a=maps[kind]
        pbr=material.setdefault('pbrMetallicRoughness',{})
        if 'normalTexture' not in material:
            material['normalTexture']={'index':n,'scale':1.0}
        if 'metallicRoughnessTexture' not in pbr:
            # The map supplies the complete roughness, not a multiplier.
            pbr['metallicRoughnessTexture']={'index':a}
            pbr['roughnessFactor']=1.
        if kind=='paint':
            ext=material.setdefault('extensions',{})
            ext['KHR_materials_clearcoat']={'clearcoatFactor':.75,'clearcoatRoughnessFactor':.19}
            if 'KHR_materials_clearcoat' not in doc.setdefault('extensionsUsed',[]):
                doc['extensionsUsed'].append('KHR_materials_clearcoat')
