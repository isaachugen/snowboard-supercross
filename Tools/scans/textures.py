"""Grades the tiling textures: cleaner snow, grey rock, ice, wood, metal, fabric."""
import numpy as np, os
from PIL import Image, ImageFilter
R='raw_tex/'; O='tex/'
def rd(p,s): return np.asarray(Image.open(R+p).convert('RGB').resize((s,s),Image.LANCZOS)).astype(np.float32)/255
def wblur(a,r):
    p=int(r*3); q=np.pad(a,((p,p),(p,p)),mode='wrap'); return np.asarray(Image.fromarray((np.clip(q,0,1)*255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(np.float32)[p:-p,p:-p]/255
def sv(a,p,q): Image.fromarray((np.clip(a,0,1)*255+.5).astype(np.uint8)).save(O+p,quality=q,subsampling=0 if 'normal' in p else 2)
def flat(l,r=60): return l-wblur(l,r)+l.mean()          # removes large stains, so that tiling is hard to see
def out(n,c,nn,o,qc=84,qn=80): sv(c,f'T_{n}_color.jpg',qc); sv(nn,f'T_{n}_normal.jpg',qn); sv(o,f'T_{n}_orm.jpg',72)
def nscale(n,k): v=n*2-1; v[...,:2]*=k; v/=np.linalg.norm(v,axis=2,keepdims=True); return v*.5+.5
L=lambda c:c@np.array([.3,.59,.11],np.float32)
def snow(n,src,size,mean,con,floor,tint,k):
    c=rd(src+'_diff.jpg',size); l=L(c); m=wblur(l,24); d=l-m; d=np.where(d<-floor,-floor-(-floor-d)*.08,d); l=mean+d*con+ (wblur(l,60)-l.mean())*.15
    arm=rd(src+'_arm.jpg',size); arm[...,1]=np.clip(arm[...,1],.55,.95); arm[...,2]=0; arm[...,0]=np.clip(arm[...,0],.7,1)
    out(n,l[...,None]*np.array(tint,np.float32),nscale(rd(src+'_nor.jpg',size),k),arm)
snow('snow_clean','snow_02',2048,.90,.9,.03,(.975,.99,1.0),1.0)
snow('snow_packed','snow_01',2048,.84,.9,.05,(.96,.985,1.0),1.0)
def rock(n,src,size,mean,sat,con,tint=(.97,1,1.05),fr=90):
    c=rd(src+'_diff.jpg',size); l=flat(L(c),fr); g=(l-l.mean())*con+mean; c=c/np.maximum(L(c)[...,None],.02)*g[...,None]; c=g[...,None]*(1-sat)+c*sat
    arm=rd(src+'_arm.jpg',size); arm[...,2]=0; out(n,c*np.array(tint,np.float32),rd(src+'_nor.jpg',size),arm,82,78)
rock('rock_grey','marble_cliff_05',2048,.42,.25,1.2)
rock('rock_cliff','marble_cliff_01',2048,.40,.18,.75)
# Ice: the cracks of a marble scan, blue and glossy.
c=rd('marble_cliff_05_diff.jpg',1024); l=flat(L(c),50); t=np.clip((l-l.mean())/l.std()*.17+.5,0,1)[...,None]; deep=np.array([.22,.45,.60]); pale=np.array([.78,.90,.96]); c=deep*(1-t)+pale*t
r=.10+.35*np.clip((t[...,0]-.62)/.3,0,1); out('ice',c,nscale(rd('marble_cliff_05_nor.jpg',1024),.35),np.dstack([np.ones_like(r),r,np.zeros_like(r)]))
for n,s in (('wood_planks','weathered_planks'),('wood_grey','wood_planks_grey'),('metal_plate','blue_metal_plate'),('metal_roof','box_profile_metal_sheet')):
    c=rd(s+'_diff.jpg',1024); arm=rd(s+'_arm.jpg',1024)
    if n=='wood_grey': c=np.clip(c*1.45*np.array([1.06,1,.95]),0,1)
    if n=='wood_planks': c=np.clip(c*1.2,0,1)
    if n.startswith('wood'): arm[...,2]=0
    if n=='metal_plate': g=L(c); c=np.clip((g-g.mean())[...,None]*1.3+.36,0,1)*np.array([.97,1,1.04])
    out(n,c,rd(s+'_nor.jpg',1024),arm)
for n,s in (('fabric_tech','scuba_suede'),('fabric_wool','caban')):   # near white, so that the game can tint it
    g=L(rd(s+'_diff.jpg',1024)); g=(g-g.mean())/max(g.std(),1e-3)*.045+.80; arm=rd(s+'_arm.jpg',1024); arm[...,2]=0; out(n,np.dstack([g]*3),rd(s+'_nor.jpg',1024),arm)
for k in ('color','normal','orm'): Image.open(O+f'T_snow_clean_{k}.jpg').resize((512,512),Image.LANCZOS).save(O+f'T_snowcap_{k}.jpg',quality=84)
for n in ('wood_planks','wood_grey'):
    for k in ('color','normal','orm'): Image.open(O+f'T_{n}_{k}.jpg').save(O+f'T_{n}_{k}.jpg',quality=84)
Image.open(R+'pine_bark_diff.jpg').convert('RGB').save(O+'T_bark_color.jpg',quality=82)
b=rd('pine_bark_diff.jpg',1024); g=L(b)[...,None]; sv((b*.55+g*.45)*1.0,'T_bark_color.jpg',84); sv(rd('pine_bark_nor.jpg',1024),'T_bark_normal.jpg',80); a=rd('pine_bark_arm.jpg',1024); a[...,2]=0; sv(a,'T_bark_orm.jpg',72)
