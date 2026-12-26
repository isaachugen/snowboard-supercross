"""Fir bough atlas: four boughs made from scanned branches, green on the left half, snowy on the right."""
import numpy as np
from PIL import Image, ImageFilter
rng=np.random.default_rng(3); S=1024
def rd(k,p): return Image.open(f'work/br_med_{k}_{p}.png').convert('RGBA')
def place(k,ang,sc,flip=False):
    """Root stays at the left middle."""
    out=[]
    for p in ('color','normal'):
        im=rd(k,p)
        a=np.asarray(im).astype(np.float32)/255
        if flip:
            a=a[::-1].copy()
            if p=='normal': a[...,1]=1-a[...,1]
        im=Image.fromarray((a*255).astype(np.uint8)); t=np.radians(ang); c,s=np.cos(t)/sc,np.sin(t)/sc; y0=S/2
        im=im.transform((S,S),Image.AFFINE,(c,-s,s*y0,s,c,y0-c*y0),Image.BICUBIC); a=np.asarray(im).astype(np.float32)/255
        if p=='normal':
            n=a[...,:3]*2-1; t=-t; x=n[...,0]*np.cos(t)-n[...,1]*np.sin(t); y=n[...,0]*np.sin(t)+n[...,1]*np.cos(t); a=np.dstack([x*.5+.5,y*.5+.5,n[...,2]*.5+.5,a[...,3]])
        out.append(a)
    return out
def bough(parts):
    C=np.zeros((S,S,4),np.float32); N=np.zeros((S,S,4),np.float32); N[...,:3]=(.5,.5,1)
    for i,(k,an,sc,f) in enumerate(parts):
        c,n=place(k,an,sc,f); a=c[...,3:]; sh=.62+.38*(i+1)/len(parts)
        C[...,:3]=C[...,:3]*(1-a)+c[...,:3]*sh*a; C[...,3:]=np.maximum(C[...,3:],a); N[...,:3]=N[...,:3]*(1-a)+n[...,:3]*a
    N[...,3]=C[...,3]; return C,N
B=[bough([(0,-27,.72,0),(3,25,.76,0),(1,-13,.88,0),(2,12,.9,0),(4,0,1,0)]),
   bough([(5,28,.7,0),(6,-29,.7,1),(7,14,.86,1),(4,-15,.88,1),(3,-1,1,1)]),
   bough([(2,-24,.75,1),(7,22,.78,0),(5,-9,.92,1),(0,3,1,0)]),
   bough([(6,31,.62,0),(1,-31,.62,1),(0,17,.8,1),(5,-16,.82,0),(2,0,1,1)])]
def blur(a,r): return np.asarray(Image.fromarray((np.clip(a,0,1)*255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(np.float32)/255
def noise(r): 
    a=rng.random((S,S)).astype(np.float32); a=np.asarray(Image.fromarray((a*255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(np.float32); return (a-a.mean())/a.std()
def bleed(c):
    """Colour under transparent texels, so that mips have no dark edge."""
    a=c[...,3:]; acc=c[...,:3]*(a>.35); w=(a>.35).astype(np.float32); out=acc.copy(); have=w.copy()
    for r in (2,4,8,16,32,64):
        n=np.dstack([blur(acc[...,i],r) for i in range(3)]); d=blur(w[...,0],r)[...,None]; ok=(d>.02)&(have<.5); out=np.where(ok,n/np.maximum(d,1e-3),out); have=np.maximum(have,ok)
    m=(c[...,:3]*(a>.35)).sum((0,1))/w.sum(); return np.where(have>.5,out,m)
col=np.zeros((4*S,2*S,4),np.float32); nor=np.zeros((4*S,2*S,3),np.float32); orm=np.zeros((4*S,2*S,3),np.float32)
for i,(c,n) in enumerate(B):
    g=c.copy(); lum=g[...,:3]@np.array([.3,.6,.1],np.float32)
    g[...,:3]=(lum[...,None]*np.array([.80,1.0,.74],np.float32)*.35+g[...,:3]*np.array([.62,.80,.62],np.float32)*.65)*.95
    dens=blur(c[...,3],9); f=np.clip((dens-.47+.075*noise(14)+.05*noise(4))/.13,0,1)
    f*=np.clip((np.linspace(0,1,S)[None]-.06)/.1,0,1); f=blur(f,1.6)
    sh=.80+.2*np.clip(blur(f,7)+.05*noise(5),0,1); snow=np.dstack([sh*.93,sh*.96,sh*1.0])
    s=g.copy(); frost=np.clip(.25+.12*noise(6),0,.5)[...,None]
    s[...,:3]=s[...,:3]*(1-frost)+frost*.75; s[...,:3]=s[...,:3]*(1-f[...,None])+snow*f[...,None]; s[...,3]=np.maximum(c[...,3],np.clip((f-.35)/.3,0,1))
    hgt=blur(f,5); gy,gx=np.gradient(hgt); sn=np.dstack([-gx*22,gy*22,np.ones_like(gx)]); sn/=np.linalg.norm(sn,axis=2,keepdims=True)
    for q,(cc,ff) in enumerate(((g,np.zeros_like(f)),(s,f))):
        y=slice(i*S,(i+1)*S); x=slice(q*S,(q+1)*S)
        col[y,x,:3]=bleed(cc); col[y,x,3]=cc[...,3]
        nn=n[...,:3]*2-1; nn[...,:2]*=.6; nn[...,2]=abs(nn[...,2])+.35; nn=nn*(1-ff[...,None])+sn*ff[...,None]; nn[cc[...,3]<.2]=(0,0,1); nn/=np.linalg.norm(nn,axis=2,keepdims=True)
        nor[y,x]=nn*.5+.5; orm[y,x]=np.dstack([np.ones_like(f),.78-.1*(1-ff),np.zeros_like(f)])
im=lambda a,size:Image.fromarray((np.clip(a,0,1)*255+.5).astype(np.uint8)).resize(size,Image.LANCZOS)
# Each cell uses only its middle rows; crop the cells to 1024 x 512.
def crop(a): return np.concatenate([a[i*S+192:i*S+832] for i in range(4)])
size=(2048,2048)
c=im(crop(col)[...,:3],size); al=np.asarray(im(crop(col)[...,3],size)).astype(np.float32)/255; al=np.clip((al-.08)*1.5,0,1)
o=np.dstack([np.asarray(c),(al*255).astype(np.uint8)]); o[...,:3]=np.round(o[...,:3]/8.0).clip(0,31)*8; o[...,3]=np.round(o[...,3]/17.0)*17; Image.fromarray(o).save('tex/T_fir_color.png',optimize=True)
im(crop(nor),size).save('tex/T_fir_normal.jpg',quality=84); im(crop(orm),(512,512)).save('tex/T_fir_orm.jpg',quality=80)
bg=Image.new('RGBA',size,(90,120,170,255)); bg.alpha_composite(Image.fromarray(o)); bg.convert('RGB').resize((1100,1100)).save('sheets/atlas.jpg')
