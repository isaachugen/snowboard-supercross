"""Finds main branches of the fir scan and renders each from above: colour+alpha and normal."""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
import numpy as np
from mathutils.kdtree import KDTree
src,idx,want,zmin,zmax,span=sys.argv[2],int(sys.argv[3]),int(sys.argv[4]),float(sys.argv[5]),float(sys.argv[6]),float(sys.argv[7]); tag=sys.argv[8]
s=reset(); obs=sorted(load(f'raw/{src}/{src}.gltf'),key=lambda o:o.name); o=obs[idx]
for x in obs:
    if x is not o: bpy.data.objects.remove(x)
o.parent=None; o.matrix_world=Matrix(); me=o.data
nv=len(me.vertices); co=np.empty(nv*3,np.float32); me.vertices.foreach_get('co',co); co=co.reshape(-1,3)
e=np.empty(len(me.edges)*2,np.int32); me.edges.foreach_get('vertices',e); e=e.reshape(-1,2)
# weld by position so that seams do not split a part
_,wid=np.unique(np.round(co,4),axis=0,return_inverse=True); wid=wid.ravel(); k=wid.max()+1; we=wid[e]; lab=np.arange(k)
while True:
    old=lab.copy(); m=np.minimum(lab[we[:,0]],lab[we[:,1]]); np.minimum.at(lab,we[:,0],m); np.minimum.at(lab,we[:,1],m); lab=lab[lab]
    if (lab==old).all(): break
part=lab[wid]
mi=np.empty(len(me.polygons),np.int32); me.polygons.foreach_get('material_index',mi); ls=np.empty(len(me.polygons),np.int32); me.polygons.foreach_get('loop_start',ls); lv=np.empty(len(me.loops),np.int32); me.loops.foreach_get('vertex_index',lv)
wood_v=np.zeros(nv,bool); tw=[i for i,m in enumerate(me.materials) if 'twig' in m.name][0]; wood_v[lv[ls[mi!=tw]]]=True
ids,inv,cnt=np.unique(part,return_inverse=True,return_counts=True); wood=np.zeros(len(ids),bool); wood[inv[wood_v]]=True
h=np.array([np.inf]*len(ids)); order=np.argsort(inv,kind='stable'); splits=np.split(order,np.cumsum(cnt)[:-1])
ext=lambda i:co[splits[i]].max(0)-co[splits[i]].min(0)
wi=[i for i in range(len(ids)) if wood[i]]; trunk=max(wi,key=lambda i:ext(i)[2]); tc=co[splits[trunk]]
def axis(z):
    n=tc[np.argsort(abs(tc[:,2]-z))[:12]]; return n.mean(0)
info={}
for i in wi:
    if i==trunk: continue
    v=co[splits[i]]; r=[np.hypot(*(p[:2]-axis(p[2])[:2])) for p in v[::6]]; info[i]=(min(r),max(r),v[::6][int(np.argmin(r))],v[::6][int(np.argmax(r))])
main=[i for i in info if info[i][0]<.09*max(1,span/1.5)]; print('wood',len(wi),'main',len(main))
root={i:i for i in main}
kd=KDTree(sum(len(splits[i]) for i in main)); own=[]
for i in main:
    for v in splits[i]: kd.insert(co[v],len(own)); own.append(i)
kd.balance(); todo=[i for i in info if i not in root]
for i in todo: root[i]=own[kd.find(info[i][2])[1]]
kd=KDTree(sum(len(splits[i]) for i in root)+len(tc)); own=[]
for i in root:
    for v in splits[i]: kd.insert(co[v],len(own)); own.append(root[i])
for v in tc: kd.insert(v,len(own)); own.append(-1)
kd.balance(); grp=np.full(len(ids),-2)
for i in root: grp[i]=root[i]
for i in range(len(ids)):
    if not wood[i]:
        q=kd.find(co[splits[i]].mean(0)); grp[i]=own[q[1]] if q[2]<.38 else -3
cand=[i for i in main if zmin<info[i][2][2]<zmax]
def length(i): return np.linalg.norm(info[i][3]-info[i][2])
cand=sorted(cand,key=lambda i:-length(i)*np.sqrt((cnt[grp==i]).sum())); print([ (round(float(length(i)),2),int(cnt[grp==i].sum())) for i in cand[:12]])
pv=grp[inv]; pg=pv[lv[ls]]
for m in me.materials:
    t=m.node_tree; b=next(n for n in t.nodes if n.type=='BSDF_PRINCIPLED'); m['c']=1
s.render.film_transparent=True; s.view_settings.view_transform='Standard'
for kk,i in enumerate(cand[:want]):
    c=bpy.data.objects.new('b',me.copy()); s.collection.objects.link(c)
    import bmesh
    bm=bmesh.new(); bm.from_mesh(c.data); bm.faces.ensure_lookup_table(); bmesh.ops.delete(bm,geom=[f for f in bm.faces if pg[f.index]!=i],context='FACES'); bm.to_mesh(c.data); bm.free()
    a,b_=info[i][2],info[i][3]; d=Vector(b_-a); X=d.normalized(); Y=Vector((0,0,1)).cross(X).normalized(); Z=X.cross(Y)
    R=Matrix((X,Y,Z)).to_4x4()@Matrix.Translation(-Vector(a)); c.matrix_world=R; o.hide_render=True
    L=length(i); xs=(np.array(R)[:3,:3]@(co[pv==i]-a).T); w=float(max(np.percentile(xs[0],99.9),2*np.percentile(abs(xs[1]),99.8)))*1.04; print('width',w,'z',xs[2].min(),xs[2].max())
    cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=w; co_=bpy.data.objects.new('c',cam); s.collection.objects.link(co_); co_.location=(w/2-.02*L,0,5); s.camera=co_
    s.render.resolution_x=s.render.resolution_y=1024; s.cycles.samples=16; s.cycles.use_denoising=False; s.cycles.transparent_max_bounces=32
    for p in ('color','normal'):
        for m in me.materials:
            t=m.node_tree; N=t.nodes; b=next(n for n in N if n.type=='BSDF_PRINCIPLED'); outn=next(n for n in N if n.type=='OUTPUT_MATERIAL')
            for q in [n for n in N if n.name.startswith('zz')]: N.remove(q)
            em=N.new('ShaderNodeEmission'); em.name='zz1'
            if p=='color': t.links.new(b.inputs['Base Color'].links[0].from_socket,em.inputs[0])
            else:
                g=N.new('ShaderNodeNewGeometry'); g.name='zz2'; vt=N.new('ShaderNodeVectorMath'); vt.name='zz3'; vt.operation='MULTIPLY_ADD'; vt.inputs[1].default_value=(.5,.5,.5); vt.inputs[2].default_value=(.5,.5,.5); t.links.new(g.outputs['Normal'],vt.inputs[0]); t.links.new(vt.outputs[0],em.inputs[0])
            sh=em.outputs[0]; al=b.inputs['Alpha']
            if al.is_linked:
                tr=N.new('ShaderNodeBsdfTransparent'); tr.name='zz4'; mx=N.new('ShaderNodeMixShader'); mx.name='zz5'; t.links.new(al.links[0].from_socket,mx.inputs[0]); t.links.new(tr.outputs[0],mx.inputs[1]); t.links.new(sh,mx.inputs[2]); sh=mx.outputs[0]
            t.links.new(sh,outn.inputs['Surface'])
        s.view_settings.view_transform='Standard' if p=='color' else 'Raw'
        s.render.image_settings.file_format='PNG'; s.render.image_settings.color_mode='RGBA'; s.render.filepath=f'work/br_{tag}_{kk}_{p}.png'; bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(c); print('##',tag,kk,round(float(L),2),flush=True)
