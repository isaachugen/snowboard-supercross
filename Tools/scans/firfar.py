"""Crossed cards for far firs: ambient lit pictures of the near tree."""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
from bake import export
from fir import G,mat
import numpy as np
from PIL import Image
ROOT=os.path.dirname(sys.argv[1])
for n in sys.argv[2:]:
    s=reset(); o=load(f'out/{n}.glb')[0]; lo,hi=bounds([o]); H=hi.z; W=2*max(hi.x,hi.y,-lo.x,-lo.y)*.96
    w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True; bg=w.node_tree.nodes.get('Background') or w.node_tree.nodes.new('ShaderNodeBackground'); bg.inputs[0].default_value=(1,1,1,1); bg.inputs[1].default_value=1.9
    s.render.film_transparent=True; s.view_settings.view_transform='Standard'; s.cycles.samples=40; s.cycles.use_denoising=True; s.cycles.transparent_max_bounces=32
    s.render.resolution_x=512; s.render.resolution_y=1024; s.render.image_settings.file_format='PNG'; s.render.image_settings.color_mode='RGBA'
    A=np.zeros((1024,1024,4),np.uint8); SH=max(H,W*2)
    for k,az in enumerate((0,90)):
        cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=SH; c=bpy.data.objects.new('c',cam); s.collection.objects.link(c); a=math.radians(az)
        c.location=(math.sin(a)*50,-math.cos(a)*50,SH/2); c.rotation_euler=(math.pi/2,0,a); s.camera=c; s.render.filepath=f'work/far_{k}.png'; bpy.ops.render.render(write_still=True)
        A[:,k*512:(k+1)*512]=np.asarray(Image.open(s.render.filepath).convert('RGBA'))
    a=A.astype(np.float32); al=a[...,3:]/255; 
    from PIL import ImageFilter
    rgb=a[...,:3]; pre=rgb*(al>.3); acc=rgb.copy(); have=(al>.3)[...,0]
    for r in (2,5,12,30,70):
        b=np.dstack([np.asarray(Image.fromarray(pre[...,i].astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))) for i in range(3)]).astype(np.float32); d=np.asarray(Image.fromarray(((al[...,0]>.3)*255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(np.float32)[...,None]/255
        ok=(d[...,0]>.04)&~have; acc=np.where(ok[...,None],b/np.maximum(d,.02),acc); have|=ok
    acc[~have]=rgb[(al>.3)[...,0]].mean(0); acc=np.clip(acc,0,255)//8*8; al=np.clip((al-.1)*1.35,0,1)
    p=f'{ROOT}/tex/T_{n}_far_color.png'; Image.fromarray(np.dstack([acc,al*255]).astype(np.uint8)).save(p,optimize=True)
    Image.new('RGB',(8,8),(128,128,255)).save('tex/flat_n.png') ; Image.new('RGB',(16,16),(128,128,255)).save('tex/T_flat_normal.jpg',quality=95); Image.new('RGB',(16,16),(255,215,0)).save('tex/T_matte_orm.jpg',quality=95)
    bpy.data.objects.remove(o); g=G(); w2=SH/4
    for k,az in enumerate((0,90)):
        a=math.radians(az); X=Vector((math.cos(a),math.sin(a),0)); F=Vector((math.sin(a),-math.cos(a),0))
        for sg in (1,-1):
            cs=[(-1,0),(1,0),(1,1),(-1,1)]; cs=cs if sg>0 else cs[::-1]
            g.quad([F*sg*.02+X*x*w2+Vector((0,0,z*SH)) for x,z in cs],[(k*.5+(x*.495+.5)*.5,.004+z*.99) for x,z in cs],[(F*sg*.5+X*x*.6+Vector((0,0,.6))).normalized() for x,z in cs],0)
    ob=g.mesh(n+'_far',[mat('M_'+n+'_far',p,'tex/T_flat_normal.jpg','tex/T_matte_orm.jpg',True)]); export([ob],f'out/{n}_far.glb'); print('##',n,tris(ob),os.path.getsize(f'out/{n}_far.glb')/1e6)
