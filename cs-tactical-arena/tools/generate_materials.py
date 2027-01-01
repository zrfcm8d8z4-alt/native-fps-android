"""Generate tileable original PBR textures. Requires numpy and Pillow."""
from pathlib import Path
import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[1] / "assets" / "materials"
OUT.mkdir(parents=True, exist_ok=True)
N = 256
rng = np.random.default_rng(8149)
y, x = np.mgrid[0:N, 0:N] / N

def noise(scale):
    raw = rng.normal(size=(N, N))
    f = np.fft.fftfreq(N)
    filt = np.exp(-(f[:,None]**2 + f[None,:]**2) * (scale**2))
    n = np.fft.ifft2(np.fft.fft2(raw)*filt).real
    return (n-n.mean()) / max(n.std(), 1e-8)

def save(name, color, height, rough):
    color = np.uint8(np.clip(color, 0, 255))
    dx = (np.roll(height,-1,1)-np.roll(height,1,1))*2.4
    dy = (np.roll(height,-1,0)-np.roll(height,1,0))*2.4
    norm = np.stack([-dx,-dy,np.ones_like(dx)],axis=-1)
    norm /= np.linalg.norm(norm,axis=-1,keepdims=True)
    Image.fromarray(color).save(OUT / (name+"_color.png"), optimize=True)
    Image.fromarray(np.uint8(np.clip((norm*.5+.5)*255,0,255))).save(OUT / (name+"_normal.png"), optimize=True)
    Image.fromarray(np.uint8(np.clip(rough*255,0,255))).save(OUT / (name+"_rough.png"), optimize=True)

fine = noise(2)*.018
medium = noise(12)*.032
broad = noise(38)*.028
row = np.floor(y*8)
u = (x*4 + (row%2)*.5)%1
v = (y*8)%1
edge = np.minimum(np.minimum(u,1-u)*2, np.minimum(v,1-v))
mortar = np.clip((.055-edge+fine*.22)*28,0,1)
stone = fine+medium+broad
base = np.array([202,166,113])[None,None,:]
col = base*(1+stone[:,:,None]*1.8) - mortar[:,:,None]*np.array([36,32,24])
save("stone",col,stone*2-mortar*.33,np.clip(.82+medium*.9+mortar*.1,.55,1))

sand = fine*1.7 + medium*.6 + broad*.5
ripple = np.sin(2*np.pi*(y*12+x*2+noise(24)*.15))*.045
save("sand",np.array([207,175,124])*(1+(sand+ripple)[:,:,None]),sand*1.7+ripple,np.clip(.9+fine,.72,1))

concrete = fine*1.4+medium*.9+broad*.8
crack = np.clip((.14-np.abs(noise(31)+noise(9)*.13))*8,0,1)
save("concrete",np.array([142,138,126])*(1+concrete[:,:,None]*1.7)-crack[:,:,None]*45,
     concrete-crack*.20,np.clip(.78+medium*1.3+crack*.16,.5,1))

wave = np.sin(2*np.pi*(x*25+noise(44)*.42+np.sin(y*2*np.pi)*.55))
wood = wave*.055 + fine*.7+medium*.4
save("wood",np.array([133,92,49])*(1+wood[:,:,None]*2.1),wood*1.8,np.clip(.74+wood*1.3,.5,1))

brush = np.sin(2*np.pi*(y*95+noise(19)*.14))*.018+fine*.35
save("metal",np.array([96,108,111])*(1+brush[:,:,None]*1.8),brush,np.clip(.37+brush*2+medium*.6,.2,.7))

weave = (np.sin(x*2*np.pi*96)*np.sin(y*2*np.pi*96))*.022 + fine*.5 + medium*.25
save("fabric",np.array([225,225,225])*(1+weave[:,:,None]*1.3),weave*2.2,np.clip(.9+weave,.7,1))
