"""Packed snow: groomed ridges (own work) on the grain of snow_02."""
import numpy as np
from PIL import Image, ImageFilter
S=1024; rng=np.random.default_rng(5)
def noise(r,rx=None):
    f=np.fft.fft2(rng.standard_normal((S,S))); k=np.fft.fftfreq(S)*S; ky,kx=np.meshgrid(k,k,indexing='ij'); a=np.fft.ifft2(f*np.exp(-((kx*(rx or r))**2+(ky*r)**2)*2*(np.pi/S)**2)).real; return a/a.std()
x=np.arange(S)/S; X=np.tile(x,(S,1)); wob=noise(60)*.0022+noise(14)*.0009
ph=(X+wob)*24*2*np.pi; ridge=np.maximum(np.sin(ph)*.5+.5,0)**.75
broke=np.clip(.72+.22*noise(26,14)+.1*noise(6),0,1); h=ridge*broke*11+noise(3)*.55+noise(9)*1.2+noise(1.2)*.25
gx=(np.roll(h,-1,1)-np.roll(h,1,1))/2; gy=(np.roll(h,-1,0)-np.roll(h,1,0))/2
b=np.asarray(Image.open('raw_tex/snow_02_nor.jpg').convert('RGB').resize((S,S),Image.LANCZOS))/255*2-1
n=np.dstack([-gx*.55+b[...,0]*.5,gy*.55+b[...,1]*.5,np.ones((S,S))]); n/=np.linalg.norm(n,axis=2,keepdims=True)
hh=(h-h.mean())/h.std(); c=np.clip(.845+hh*.028+noise(1.5)*.008+noise(80)*.008,0,1)
sv=lambda a,k,q:Image.fromarray((np.clip(a,0,1)*255+.5).astype(np.uint8)).save(f'tex/T_snow_packed_{k}.jpg',quality=q)
sv(c[...,None]*np.array([.965,.985,1.]),'color',86); sv(n*.5+.5,'normal',84); sv(np.dstack([np.clip(.9+hh*.06,0,1),np.clip(.68-hh*.05,.45,.9),np.zeros((S,S))]),'orm',75)
