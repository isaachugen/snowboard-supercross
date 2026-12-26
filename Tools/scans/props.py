"""props.py scriptdir x name...  Winter props: scans with fewer triangles and a snow cap, and our own wooden builds."""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
from bake import export
from fir import G,mat
import random
import numpy as np
from mathutils.bvhtree import BVHTree
T=lambda n:[os.path.abspath(f'tex/T_{n}_{k}.jpg') for k in ('color','normal','orm')]
def M(n): return bpy.data.materials.get('M_'+n) or mat('M_'+n,*T(n),False)
def small(name,size):
    """Textures of the active scene as JPG with this size, names per prop."""
    for im in list(bpy.data.images):
        if im.size[0]==0 or im.name.startswith('T_') or not im.users: continue
        from PIL import Image
        w,h=im.size; a=np.empty(w*h*4,np.float32); im.pixels.foreach_get(a); a=a.reshape(h,w,4)[::-1,:,:3]
        nn=im.name.split('.')[0]; p=f"tex/P_{name}_{nn}.jpg"; Image.fromarray((np.clip(a,0,1)*255+.5).astype(np.uint8)).resize((size,size),Image.LANCZOS).save(p,quality=84)
        cs=im.colorspace_settings.name; new=bpy.data.images.load(os.path.abspath(p)); new.colorspace_settings.name=cs; new.name=f'T_{name}_{nn}'; im.user_remap(new)
def glow(names,c=(1,.72,.38),e=3):
    for m in bpy.data.materials:
        if any(x in m.name for x in names):
            t=m.node_tree; b=next(n for n in t.nodes if n.type=='BSDF_PRINCIPLED')
            for s in b.inputs:
                for l in list(s.links): t.links.remove(l)
            b.inputs['Base Color'].default_value=(.9,.8,.6,1); b.inputs['Alpha'].default_value=1; b.inputs['Transmission Weight'].default_value=0; b.inputs['Roughness'].default_value=.4; b.inputs['Metallic'].default_value=0; b.inputs['Emission Color'].default_value=(*c,1); b.inputs['Emission Strength'].default_value=e
def cap(obs,cell,thick,zmin=0,nz=.55,jump=None,seed=1):
    """Snow as a height field on what the sky can see."""
    bvs=[]; dg=bpy.context.evaluated_depsgraph_get()
    for o in obs: me=o.data; bvs.append(BVHTree.FromPolygons([o.matrix_world@v.co for v in me.vertices],[tuple(p.vertices) for p in me.polygons]))
    lo,hi=bounds(obs); nx,ny=int((hi.x-lo.x)/cell)+3,int((hi.y-lo.y)/cell)+3; Z=np.full((nx,ny),np.nan)
    def ray(x,y):
        best=None
        for b in bvs:
            r=b.ray_cast(Vector((x,y,hi.z+1)),Vector((0,0,-1)))
            if r[0] is not None and (best is None or r[0].z>best[0].z): best=r
        return best
    X=lo.x-cell+np.arange(nx)*cell+cell*.5; Y=lo.y-cell+np.arange(ny)*cell+cell*.5
    for i in range(nx):
        for j in range(ny):
            r=ray(X[i],Y[j])
            if r and r[0].z>zmin and abs(r[1].z)>nz: Z[i,j]=r[0].z
    jump=jump or cell*1.6; ok=lambda i,j:not np.isnan(Z[i:i+2,j:j+2]).any() and np.ptp(Z[i:i+2,j:j+2])<jump
    Q={(i,j) for i in range(nx-1) for j in range(ny-1) if ok(i,j)}
    Q={q for q in Q if sum((q[0]+a,q[1]+b) in Q for a,b in((1,0),(-1,0),(0,1),(0,-1)))>=1}
    cnt={}; 
    for (i,j) in Q:
        for v in ((i,j),(i+1,j),(i+1,j+1),(i,j+1)): cnt[v]=cnt.get(v,0)+1
    if not cnt: return None
    D={v:(0 if c<4 else 9) for v,c in cnt.items()}
    for _ in range(6):
        for v in D: D[v]=min([D[v]]+[D[n]+1 for a in((1,0),(-1,0),(0,1),(0,-1)) if (n:=(v[0]+a[0],v[1]+a[1])) in D])
    rnd=random.Random(seed); P={}
    for v in cnt:
        d=D[v]*cell; t=thick*(1-math.exp(-d/(thick*.8)))*(1+.18*math.sin(X[v[0]]*9+seed)*math.cos(Y[v[1]]*8)); P[v]=Vector((X[v[0]],Y[v[1]],Z[v]+(t if D[v] else thick*.12)))
    B=[v for v in cnt if D[v]==0]; bs=set(B)
    for _ in range(2):    # smoother outline
        N={v:[P[n] for a in range(-1,2) for b in range(-1,2) if (a or b) and (n:=(v[0]+a,v[1]+b)) in bs] for v in B}
        for v in B:
            if len(N[v])>1: m=sum(N[v],Vector())/len(N[v]); P[v]=Vector((P[v].x*.5+m.x*.5,P[v].y*.5+m.y*.5,P[v].z))
    key=list(P); ix={v:k for k,v in enumerate(key)}; co=[P[v] for v in key]; F=[tuple(ix[v] for v in ((i,j),(i+1,j),(i+1,j+1),(i,j+1))) for i,j in Q]
    # A skirt closes the side.
    E={}
    for f in F:
        for a,b in zip(f,f[1:]+f[:1]): E[(a,b)]=1
    low={}
    for a,b in list(E):
        if (b,a) in E: continue
        for q in (a,b):
            if q not in low: low[q]=len(co); co.append(co[q]-Vector((0,0,thick*.5+cell*.25)))
        F.append((b,a,low[a],low[b]))
    me=bpy.data.meshes.new('snow'); me.from_pydata([tuple(c) for c in co],[],F); u=me.uv_layers.new(name='UVMap')
    for l in me.loops: c=co[l.vertex_index]; u.data[l.index].uv=(c.x*.8,c.y*.8+c.z*.5)
    me.materials.append(M('snowcap')); me.shade_smooth(); o=bpy.data.objects.new('snow',me); bpy.context.scene.collection.objects.link(o); return o
def join(obs,name):
    for o in obs:
        if o.data.uv_layers: o.data.uv_layers[0].name='UVMap'
    for o in bpy.context.scene.objects: o.select_set(o in obs)
    bpy.context.view_layer.objects.active=obs[0]
    if len(obs)>1: bpy.ops.object.join()
    o=bpy.context.view_layer.objects.active; o.name=name; o.data.name=name; return o
def scan(name,src,pick=None,n=None,size=1024,snow=None,rot=0,drop=(),gl=()):
    obs=load(f'raw/{src}/{src}.gltf'); obs=[o for o in obs if (not pick or any(p in o.name for p in pick)) and not any(d in o.name for d in drop)]
    for o in list(bpy.data.objects):
        if o not in obs and o.type=='MESH': bpy.data.objects.remove(o)
    for o in obs: m=o.matrix_world.copy(); o.parent=None; o.matrix_world=m
    o=join(obs,name); bpy.ops.object.transform_apply(location=True,rotation=True,scale=True); lo,hi=bounds([o]); c=(lo+hi)/2; o.data.transform(Matrix.Rotation(math.radians(rot),4,'Z')@Matrix.Translation((-c.x,-c.y,-lo.z))); bpy.context.view_layer.update()
    if n and tris(o)>n:
        d=o.modifiers.new('d','DECIMATE'); d.ratio=n/tris(o); bpy.ops.object.modifier_apply(modifier='d')
    if gl: glow(gl)
    small(name,size); parts=[o]
    if snow: s=cap([o],**snow); parts+= [s] if s else []
    return join(parts,name)
# ---- own builds
PL=[(.01,.19),(.21,.39),(.41,.59),(.61,.79),(.81,.99)]
class B(G):
    def __init__(s,seed=1): super().__init__(); s.r=random.Random(seed)
    def beam(s,a,b,w,h,up=Vector((0,0,1)),m=0,tex=2.0):
        """Plank from a to b. One board of the texture is used for its length."""
        a,b=Vector(a),Vector(b); d=(b-a); L=d.length; d.normalize(); sd=d.cross(up).normalized(); u=sd.cross(d); u0,u1=s.r.choice(PL); v0=s.r.random()
        c=lambda e,x,y:(b if e else a)+sd*x*w/2+u*y*h/2
        for (x0,y0,x1,y1,n,k) in ((-1,1,1,1,u,1),(1,-1,-1,-1,-u,1),(1,1,1,-1,sd,.35),(-1,-1,-1,1,-sd,.35)):
            U=u0+(u1-u0)*k; s.quad([c(0,x0,y0),c(0,x1,y1),c(1,x1,y1),c(1,x0,y0)],[(u0,v0),(U,v0),(U,v0+L/tex),(u0,v0+L/tex)],[n]*4,m)
        for e,n in ((0,-d),(1,d)):
            q=[c(e,-1,-1),c(e,1,-1),c(e,1,1),c(e,-1,1)]; q=q if e==0 else q[::-1]
            q=q[::-1] if False else q
            s.quad(q,[(u0,v0),(u1,v0),(u1,v0+h/tex),(u0,v0+h/tex)],[n]*4,m)
    def log(s,a,b,r,r2=None,sides=9,m=1,cm=0,bend=0,seg=1):
        a,b=Vector(a),Vector(b); r2=r2 or r; d=(b-a); L=d.length; d.normalize(); x=d.orthogonal().normalized(); y=d.cross(x); ph=s.r.random(); off=x*bend
        def ring(t): c=a+(b-a)*t+off*math.sin(t*math.pi); R=r+(r2-r)*t; return [(c+(x*math.cos(w)+y*math.sin(w))*R*(1+.05*math.sin(3*w+ph*6)),x*math.cos(w)+y*math.sin(w)) for w in [2*math.pi*k/sides for k in range(sides+1)]]
        R=[ring(i/seg) for i in range(seg+1)]
        for i in range(seg):
            for k in range(sides):
                p=[R[i][k],R[i][k+1],R[i+1][k+1],R[i+1][k]]; uv=[(ph+(k+(q in(1,2)))/sides*max(1,round(r*6)),ph+(i+(q>1))/seg*L/1.2) for q in range(4)]
                s.quad([q[0] for q in p],uv,[q[1] for q in p],m)
        for e,n in ((0,-d),(1,d)):
            q=[z[0] for z in R[-1 if e else 0][:-1]]; q=q if e else q[::-1]; c=(b if e else a); u0=s.r.choice(PL)[0]; s.quad(q,[(u0+.09+(z-c).dot(x)/r*.085,ph+(z-c).dot(y)/r*.085) for z in q],[n]*len(q),cm)
    def out(s,name,mats):
        c=0
        for i,f in enumerate(s.f):
            p=[s.v[k] for k in f]; g=sum(((p[k]-p[0]).cross(p[k+1]-p[0]) for k in range(1,len(p)-1)),Vector()); m=sum((s.n[k] for k in f),Vector())
            if g.dot(m)<0: s.f[i]=f[::-1]; c+=1
        print('flipped',c,'of',len(s.f)); return s.mesh(name,mats)
def fence_rail():
    b=B(3)
    for x in (-1.5,): b.log((x,0,-.35),(x+.02,0,1.18),.085,.075,seg=2)
    for z,sg in ((.32,1),(.66,-1),(.98,1)): b.log((-1.62,.09*sg*.9,z),(1.62,.09*sg*.9,z+b.r.uniform(-.03,.03)),.055,.045,sides=7,bend=.03*sg,seg=3)
    o=b.out('f',[M('wood_grey'),M('bark')]); return [o,cap([o],.05,.05,.3,.3,jump=.09)]
def fence_snow():
    b=B(5); W=1.25; ln=Vector((0,.42,1.7))
    for x in (-W+.12,0,W-.12): b.beam((x,-.08,-.3),(x,.42,1.75),.08,.08,Vector((0,-1,0))); b.beam((x,1.15,-.25),(x,.30,1.2),.07,.07,Vector((0,1,0)))
    for k in range(8):
        t=(.12+k*.205)/1.75; y=-.08+.5*(t*1.75+.3)/2.05; z=t*1.75; b.beam((-W+b.r.uniform(-.03,.03),y-.055,z),(W+b.r.uniform(-.03,.03),y-.055,z+b.r.uniform(-.012,.012)),.028,.135)
    o=b.out('f',[M('wood_grey')]); return [o,cap([o],.045,.04,1.4,.3,jump=.08)]
def trail_sign():
    b=B(8); b.log((0,0,-.4),(0,0,2.35),.075,.065,seg=2)
    def arrow(z,s,m,L=1.0,H=.24,yaw=0):
        R=Matrix.Rotation(yaw,3,'Z'); f=[(-.28,-1),(L-.28-.16,-1),(L-.28,0),(L-.28-.16,1),(-.28,1)]; f=[(x*s,y*H/2) for x,y in f]; f=f if s>0 else f[::-1]; y0,y1=-.115,-.08; P=lambda x,z_,y:R@Vector((x,y,0))+Vector((0,0,z+z_)); v0=b.r.random()
        uv=[(.42+(q[1]/H+.5)*.17,v0+q[0]/2) for q in f]; b.quad([P(*q,y0) for q in f],uv,[R@Vector((0,-1,0))]*5,m); b.quad([P(*q,y1) for q in f[::-1]],uv[::-1],[R@Vector((0,1,0))]*5,m)
        for i in range(5): p,q=f[i],f[(i+1)%5]; e=Vector((q[0]-p[0],0,q[1]-p[1])).normalized(); n=R@Vector((e.z,0,-e.x)); b.quad([P(*p,y0),P(*p,y1),P(*q,y1),P(*q,y0)],[(.42,0),(.44,0),(.44,.3),(.42,.3)],[n]*4,m)
    arrow(2.08,1,2); arrow(1.76,-1,3,.9,yaw=.25); arrow(1.44,1,2,.8,yaw=-.3)
    def tint(n,c):
        from PIL import Image
        a=np.asarray(Image.open('tex/T_wood_grey_color.jpg').resize((512,512))).astype(float)/255; g=a.mean(2,keepdims=True); w=np.clip((g-.16)/.25,0,1); a=a*(1-w*.8)+np.array(c)*(.45+g*1.3)*w*.8; Image.fromarray((np.clip(a,0,1)*255).astype('uint8')).save(f'tex/T_{n}_color.jpg',quality=86)
        for k in ('normal','orm'): Image.open(f'tex/T_wood_grey_{k}.jpg').resize((512,512)).save(f'tex/T_{n}_{k}.jpg',quality=82)
    tint('paint_orange',(.95,.36,.05)); tint('paint_teal',(.05,.48,.52))
    o=b.out('f',[M('wood_grey'),M('bark'),M('paint_orange'),M('paint_teal')]); return [o,cap([o],.022,.05,1.3,.3,jump=.05)]
def bench_log():
    b=B(4)
    for x in (-.62,.62): b.log((x,-.24,.17),(x,.26,.17),.17,.16,sides=10); b.beam((x,.20,.25),(x,.36,.98),.09,.06,Vector((0,-1,0)))
    for y in (-.17,.0,.17): b.beam((-.95,y,.37),(.95,y,.37+b.r.uniform(-.006,.006)),.16,.055)
    for z,y in ((.66,.265),(.87,.31)): b.beam((-.95,y,z),(.95,y,z),.045,.16,Vector((0,.2,1)).normalized())
    o=b.out('f',[M('wood_grey'),M('bark')]); return [o,cap([o],.05,.07,.3,.5,jump=.06)]
def log_pile():
    b=B(6); r=.15
    for row,n in enumerate((6,5,4,3)):
        for k in range(n):
            q=r*b.r.uniform(.86,1.02); j=b.r.uniform(-.09,.09); y=(k-(n-1)/2)*2*r*1.01; z=r*.95+row*r*1.74; b.log((-1.05+j,y,z),(1.05+j,y+b.r.uniform(-.02,.02),z),q,q*b.r.uniform(.88,1),sides=11)
    for x in (-.6,.6):
        for y in (-1.02,1.02): b.log((x,y,-.3),(x,y*1.02,1.15),.05,.045,sides=7)
    o=b.out('f',[M('wood_planks'),M('bark')]); return [o,cap([o],.06,.11,.2,.25,jump=.11)]
def cabin():
    b=B(7); X,Y=3.0,2.4; r=.135; n=10; H=n*2*r*.93
    door=(-.2,.85); 
    for k in range(n):
        z=r+k*2*r*.93
        for y in (-Y,Y):
            zz=z; seg=[(-X-.3,X+.3)]
            if y<0 and z<2.05: seg=[(-X-.3,door[0]-.06),(door[1]+.06,X+.3)]
            if y<0 and .95<z<1.85: seg=[(-X-.3,-2.2),(-1.05,door[0]-.06),(door[1]+.06,1.5),(2.5,X+.3)]
            for a,c in seg: b.log((a+b.r.uniform(-.04,.04)*(a<-X),y,zz),(c+b.r.uniform(-.04,.04)*(c>X),y,zz),r,sides=8)
        for x in (-X,X): b.log((x,-Y-.3+b.r.uniform(-.04,.04),z+r*.93),(x,Y+.3+b.r.uniform(-.04,.04),z+r*.93),r,sides=8)
    pk=H+1.75; ov=.75; Hy=Y+.62; sl=(pk-H)/(Y); eave=pk-sl*Hy
    # Gable boards
    for x in (-X,X):
        for k in range(14):
            y=-Y+(k+.5)*2*Y/14; top=pk-sl*abs(y)-.06
            if top>H+.12: b.beam((x,y,H+.05),(x,y,top),2*Y/14*.97,.05,Vector((1,0,0)),m=2)
    # Roof boards, beams, snow
    for s in (-1,1):
        N=Vector((0,s*sl,1)).normalized(); m_=14
        for k in range(m_):
            x=-X-ov+(k+.5)*2*(X+ov)/m_; b.beam((x,0,pk+.03),(x,s*Hy,eave+.03),2*(X+ov)/m_*.985,.05,N,m=2)
        b.beam((-X-ov-.03,s*Hy,eave-.02),(X+ov+.03,s*Hy,eave-.02),.05,.2,m=0)
        for x in (-X-ov-.02,X+ov+.02): b.beam((x,0,pk+.01),(x,s*Hy,eave+.01),.05,.2,N,m=0)
        b.log((-X-ov+.05,s*Y*.5,pk-sl*Y*.5-.14),(X+ov-.05,s*Y*.5,pk-sl*Y*.5-.14),.09,sides=7)
    b.log((-X-ov+.05,0,pk-.14),(X+ov-.05,0,pk-.14),.1,sides=7)
    # Door, frames, windows
    yf=-Y-.10
    for k in range(5): w=(door[1]-door[0])/5; b.beam((door[0]+(k+.5)*w,yf,.12),(door[0]+(k+.5)*w,yf,2.05),w*.97,.06,Vector((0,-1,0)),m=2)
    for z in (.55,1.6): b.beam((door[0]+.03,yf-.05,z),(door[1]-.03,yf-.05,z),.04,.14)
    def frame(x0,x1,z0,z1):
        for x in (x0,x1): b.beam((x,yf-.06,z0-.06),(x,yf-.06,z1+.06),.13,.09,Vector((0,-1,0)))
        for z in (z0,z1): b.beam((x0-.1,yf-.07,z),(x1+.1,yf-.07,z),.1,.13)
    frame(door[0]-.04,door[1]+.04,.08,2.12)
    for x0,x1 in ((-2.15,-1.1),(1.55,2.45)):
        frame(x0,x1,.95,1.85); b.quad([Vector(q) for q in ((x0,yf+.02,.95),(x1,yf+.02,.95),(x1,yf+.02,1.85),(x0,yf+.02,1.85))],[(0,0),(1,0),(1,1),(0,1)],[Vector((0,-1,0))]*4,3)
        xm=(x0+x1)/2; b.beam((xm,yf-.02,.95),(xm,yf-.02,1.85),.05,.04,Vector((0,-1,0))); b.beam((x0,yf-.02,1.4),(x1,yf-.02,1.4),.04,.05)
    b.beam((-.55,-Y-.62,.08),(1.2,-Y-.62,.08),.6,.14)
    # Chimney of stone
    def box(c,s,m,t):
        c=Vector(c)
        for ax_ in range(3):
            for sg in (-1,1):
                n=Vector((0,0,0)); n[ax_]=sg; u=Vector((0,0,0)); u[(ax_+1)%3]=1; v=n.cross(u); p=[c+n*s[ax_]/2+u*i*s[(ax_+1)%3]/2+v*j*abs(v.dot(Vector(s)))/2 for i,j in ((-1,-1),(1,-1),(1,1),(-1,1))]; f=(lambda q:(q.x*t+q.y*t,q.z*t)) if ax_<2 else (lambda q:(q.x*t,q.y*t)); b.quad(p,[f(q) for q in p],[n]*4,m)
    box((1.5,.75,pk+.1),(.72,.62,1.9),4,.8); box((1.5,.75,pk+1.1),(.88,.78,.14),4,.8)
    g=bpy.data.materials.new('M_window'); g.use_nodes=True; glow(['M_window'],e=2.2)
    o=b.out('f',[M('wood_grey'),M('bark'),M('wood_planks'),g,M('stone_s')]); s=cap([o],.17,.27,1.9,.3,jump=.32); return [o,s]
def far_boxless(): pass
OWN=dict(fence_rail=fence_rail,fence_snow=fence_snow,trail_sign=trail_sign,bench_log=bench_log,log_pile=log_pile,cabin=cabin)
SC=dict(
 barrel_wood=dict(src='wine_barrel_01',n=None,size=1024,snow=dict(cell=.045,thick=.06,zmin=.7)),
 crate_wood=dict(src='wooden_crate_01',n=5000,size=1024,snow=dict(cell=.05,thick=.05,zmin=.3)),
 picnic_table=dict(src='wooden_picnic_table',n=5000,size=1024,snow=dict(cell=.075,thick=.09,zmin=.3,jump=.05)),
 lamp_post=dict(src='street_lamp_01',n=8000,size=1024,gl=('bulb','glass')),
 lantern_wood=dict(src='wooden_lantern_01',n=4000,size=512,gl=('glass',)),
 barrier_concrete=dict(src='concrete_road_barrier_02',n=3000,size=1024,snow=dict(cell=.05,thick=.06,zmin=.7)),
 shrub_bare_a=dict(src='shrub_02',pick=['_a'],size=1024),shrub_bare_b=dict(src='shrub_02',pick=['_c'],size=1024))
if __name__=='__main__':
    from PIL import Image
    if not os.path.exists('tex/T_stone_s_color.jpg'):
        for k in ('color','normal','orm'): Image.open(f'tex/T_rock_cliff_{k}.jpg').resize((512,512),Image.LANCZOS).save(f'tex/T_stone_s_{k}.jpg',quality=84)
        for n in ('wood_grey','wood_planks','bark'):
            for k in ('color','normal','orm'): Image.open(f'tex/T_{n}_{k}.jpg').resize((768,768) if n!='bark' else (512,512),Image.LANCZOS).save(f'tex/T_{n}_{k}.jpg',quality=84)
        for k in ('color','normal','orm'): Image.open(f'tex/T_snowcap_{k}.jpg').resize((256,256),Image.LANCZOS).save(f'tex/T_snowcap_{k}.jpg',quality=84)
    for n in sys.argv[3:]:
        reset()
        if n in OWN: o=join([x for x in OWN[n]() if x],n)
        else: o=scan(n,**SC[n])
        o.data.materials.update() if hasattr(o.data.materials,'update') else None
        export([o],f'out/{n}.glb'); print('##',n,tris(o),[round(x,2) for x in o.dimensions],round(os.path.getsize(f'out/{n}.glb')/1e6,2),flush=True)
