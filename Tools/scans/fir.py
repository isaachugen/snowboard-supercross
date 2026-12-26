"""Builds firs from the scanned boughs. Cards: snowy on top, green below."""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
from bake import export
import numpy as np, random
ROOT=os.path.dirname(sys.argv[1])
def mat(name,c,n,o,cut):
    m=bpy.data.materials.new(name); m.use_nodes=True; t=m.node_tree; N=t.nodes; L=t.links; b=next(x for x in N if x.type=='BSDF_PRINCIPLED')
    def T(p,cs): x=N.new('ShaderNodeTexImage'); x.image=bpy.data.images.load(p,check_existing=True); x.image.colorspace_settings.name=cs; return x
    a=T(c,'sRGB'); L.new(a.outputs[0],b.inputs['Base Color'])
    if cut:
        r=N.new('ShaderNodeMath'); r.operation='GREATER_THAN'; r.inputs[1].default_value=.4; L.new(a.outputs[1],r.inputs[0]); L.new(r.outputs[0],b.inputs['Alpha'])
    s=N.new('ShaderNodeSeparateColor'); L.new(T(o,'Non-Color').outputs[0],s.inputs[0]); L.new(s.outputs[1],b.inputs['Roughness'])
    q=N.new('ShaderNodeNormalMap'); L.new(T(n,'Non-Color').outputs[0],q.inputs['Color']); L.new(q.outputs[0],b.inputs['Normal']); m.use_backface_culling=cut; return m
class G:
    def __init__(s): s.v=[];s.f=[];s.uv=[];s.n=[];s.m=[]
    def quad(s,p,uv,n,m):
        k=len(s.v); s.v+=p; s.n+=n; s.f.append(tuple(range(k,k+len(p)))); s.uv+=uv; s.m.append(m)
    def mesh(s,name,mats):
        me=bpy.data.meshes.new(name); me.from_pydata([tuple(x) for x in s.v],[],s.f); u=me.uv_layers.new(name='UVMap')
        for l in me.loops: u.data[l.index].uv=s.uv[l.vertex_index]
        for m in mats: me.materials.append(m)
        me.polygons.foreach_set('material_index',s.m); me.shade_smooth(); me.normals_split_custom_set_from_vertices([tuple(x) for x in s.n]); o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o); return o
def fir(name,H,R,boughs,seed,base=.06,lean=0.0):
    rnd=random.Random(seed); g=G(); r0=H*.0125+.02
    def ax(z): t=z/H; return Vector((lean*H*t*t+math.sin(t*5+seed)*.012*H*t*(1-t),math.cos(t*4+seed)*.010*H*t*(1-t),z))
    sg,sd=9,7
    rings=[-.03]+[i/sg for i in range(sg+1)]
    for i in range(len(rings)-1):
        for j in range(sd):
            p=[];uv=[];n=[]
            for (a,b) in ((i,j),(i,j+1),(i+1,j+1),(i+1,j)):
                z=rings[a]*H; rr=r0*(1-min(1,rings[a]))**.85+.006+(r0*.35 if a==0 else 0); w=2*math.pi*b/sd; d=Vector((math.cos(w),math.sin(w),0)); p.append(ax(z)+d*rr); n.append(d); uv.append((b/sd*2*max(1,round(r0*3)),z/1.6))
            g.quad(p,uv,n,1)
    ga=2.39996
    for k in range(boughs):
        t=(k+.5)/boughs; t=1-(1-t)**.72 if False else t
        zf=base+(1-base-.012)*(1-(1-t)**1.12)      # more boughs low down, where the cone is wide
        prof=(1-zf)**.80*(1 if zf>base+.06 else .82); L=max(.024*H,R*prof)*rnd.uniform(.82,1.14)
        az=k*ga+rnd.uniform(-.3,.3); el=math.radians(-21+60*zf**2.2+rnd.uniform(-11,11)); droop=(.30*(1-zf)+.04)*L; roll=rnd.uniform(-.28,.28)
        z=zf*H; o=ax(z); H_=Vector((math.cos(az),math.sin(az),0)); S_=Vector((-math.sin(az),math.cos(az),0)); U=Vector((0,0,1)); W=L*.625*rnd.uniform(1,1.25)*(1+.75*zf)
        c=rnd.randrange(4); fl=rnd.random()<.5
        def P(a,b,off):
            """a: 0 root to 1 tip, b: -1 to 1 across"""
            fold=-abs(b)*.17*W; y=b*W*.5
            q=H_*(a*L*math.cos(el))+U*(a*L*math.sin(el)-droop*a*a+fold)+S_*y; q+=U*(y*roll); return o+q-U*off-H_*L*.03
        na=3
        for side in (0,1):
            for i in range(na):
                for b0,b1 in ((-1,0),(0,1)):
                    cs=[(i/na,b0),((i+1)/na,b0),((i+1)/na,b1),(i/na,b1)]
                    if side: cs=cs[::-1]
                    p=[P(a,b,.012*L*side) for a,b in cs]; uv=[];n=[]
                    for a,b in cs:
                        v=((-b if fl else b)*.5+.5); uv.append(((a*.985+.004)*.5+(0 if side else .5),1-(c+1-v*.99-.005)/4))
                        out=(H_*(.35+.5*a)+S_*b*.55+U*(.85 if not side else -.15)).normalized(); n.append(out)
                    g.quad(p,uv,n,0)
    # Tip: two small upright cards.
    for q in range(3):
        w=q*math.pi/3; d=Vector((math.cos(w),math.sin(w),0)); L=.085*H; W=L*.36; b=ax(H*.955)
        for sgn in (1,-1):
            cs=[(0,-1),(0,1),(1,1),(1,-1)]
            if sgn<0: cs=cs[::-1]
            m=d.cross(Vector((0,0,1)))*sgn
            g.quad([b+d*(v*W/2)+Vector((0,0,a*L)) for a,v in cs],[(a*.49+.5*(q%2),1-(3+.5-v*.49)/4) for a,v in cs],[(m*.4+Vector((0,0,.8))).normalized()]*4,0)
    T=f'{ROOT}/tex/T_fir{"s" if H<10 else ""}_'
    ob=g.mesh(name,[mat('M_fir',T+'color.png',T+'normal.jpg',T+'orm.jpg',True),mat('M_fir_bark',f'{ROOT}/tex/T_fir_bark_diff.jpg',f'{ROOT}/tex/T_fir_bark_nor.jpg',f'{ROOT}/tex/T_fir_bark_arm.jpg',False)])
    export([ob],f'{ROOT}/out/{name}.glb'); print('##',name,tris(ob),[round(x,2) for x in ob.dimensions],round(os.path.getsize(f'{ROOT}/out/{name}.glb')/1e6,2),flush=True)
JOB={'fir_tall':(13,3.3,200,1,.05),'fir_mid':(8.5,2.5,170,5,.05,.012),'fir_young':(3.2,1.15,100,9,.04)}
if __name__=='__main__':
    for n in sys.argv[2:]: reset(); fir(n,*JOB[n])
