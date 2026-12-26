"""bake.py scriptdir jobs.json name...  High to low with baked colour, ORM and normal. Snow lies on faces that point up."""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
import numpy as np
from PIL import Image
ROOT=os.path.dirname(sys.argv[1]); JOBS=json.load(open(sys.argv[2])) if sys.argv[2].endswith('.json') else {}
def verts(me,attr='co'):
    a=np.empty(len(me.vertices)*3,np.float32); (me.vertices if attr=='co' else me.vertex_normals).foreach_get('co' if attr=='co' else 'vector',a); return a.reshape(-1,3)
def edges(me):
    e=np.empty(len(me.edges)*2,np.int32); me.edges.foreach_get('vertices',e); return e.reshape(-1,2)
def smooth(v,e,n,k):
    d=np.bincount(e.ravel(),minlength=k).astype(np.float32)+1
    for _ in range(n): v=(v+np.bincount(e[:,0],v[e[:,1]],k)+np.bincount(e[:,1],v[e[:,0]],k))/d
    return v
def step(x,a,b): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
def tex_mean(img):
    w,h=img.size; a=np.empty(w*h*4,np.float32); img.pixels.foreach_get(a); a=a.reshape(-1,4)[::7,:3]
    l=a@np.array([.2126,.7152,.0722]); l=l[l>.02]; l=np.where(l<=.04045,l/12.92,((l+.055)/1.055)**2.4) ; return float(l.mean())
def high_material(m,j):
    """Same shader, plus a grade and snow. Emission holds what is baked."""
    t=m.node_tree; N=t.nodes; L=t.links; b=next(n for n in N if n.type=='BSDF_PRINCIPLED')
    def src(sock,default):
        s=b.inputs[sock]
        if s.is_linked: return s.links[0].from_socket
        r=N.new('ShaderNodeRGB'); v=s.default_value; r.outputs[0].default_value=v if hasattr(v,'__len__') else (v,v,v,1); return r.outputs[0]
    col=src('Base Color',0); rough=src('Roughness',0); metal=src('Metallic',0)
    if j.get('grey') is not None:
        im=next((n.image for n in N if n.type=='TEX_IMAGE' and 'diff' in n.image.name),None); gain=j.get('albedo',.15)/max(.03,tex_mean(im))
        hs=N.new('ShaderNodeHueSaturation'); hs.inputs['Saturation'].default_value=j['grey']; L.new(col,hs.inputs['Color'])
        mu=N.new('ShaderNodeMix'); mu.data_type='RGBA'; mu.blend_type='MULTIPLY'; mu.inputs[0].default_value=1
        L.new(hs.outputs[0],mu.inputs[6]); g=min(gain,3); mu.inputs[7].default_value=(g*.95,g,g*1.08,1); col=mu.outputs[2]
    at=N.new('ShaderNodeVertexColor'); at.layer_name='snow'
    no=N.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=j['noise']; no.inputs['Detail'].default_value=6
    tc=N.new('ShaderNodeTexCoord'); L.new(tc.outputs['Object'],no.inputs['Vector'])
    ad=N.new('ShaderNodeMath'); ad.operation='MULTIPLY_ADD'; ad.inputs[1].default_value=.7; L.new(no.outputs[0],ad.inputs[0]); L.new(at.outputs[0],ad.inputs[2])
    mr=N.new('ShaderNodeMapRange'); mr.interpolation_type='SMOOTHSTEP'; mr.inputs[1].default_value=.72; mr.inputs[2].default_value=.95; L.new(ad.outputs[0],mr.inputs[0]); mask=mr.outputs[0]
    if not j.get('snow'): mr.inputs[1].default_value=9; mr.inputs[2].default_value=10
    def mix(a,bv):
        x=N.new('ShaderNodeMix'); x.data_type='RGBA'; L.new(mask,x.inputs[0]); L.new(a,x.inputs[6])
        x.inputs[7].default_value=bv; return x.outputs[2]
    colour=mix(col,(.80,.85,.92,1))
    cx=N.new('ShaderNodeCombineColor'); cx.inputs[0].default_value=1
    L.new(rough,cx.inputs[1]); L.new(metal,cx.inputs[2])
    orm=mix(cx.outputs[0],(1,.75,0,1))
    nm=b.inputs['Normal'].links[0].from_node if b.inputs['Normal'].is_linked else None
    if nm and nm.type=='NORMAL_MAP':
        inv=N.new('ShaderNodeMath'); inv.operation='SUBTRACT'; inv.inputs[0].default_value=1; L.new(mask,inv.inputs[1]); L.new(inv.outputs[0],nm.inputs['Strength'])
    for s in ('Metallic',):
        for l in list(b.inputs[s].links): L.remove(l)
        b.inputs[s].default_value=0
    b.inputs['Emission Strength'].default_value=1
    return t,b,colour,orm
def bake(s,high,low,size,kind,ext):
    im=bpy.data.images.new(kind,size,size,alpha=False,float_buffer=False)
    if kind!='color': im.colorspace_settings.name='Non-Color'
    m=low.data.materials[0]; n=m.node_tree.nodes.new('ShaderNodeTexImage'); n.image=im; m.node_tree.nodes.active=n
    for o in bpy.context.selected_objects: o.select_set(False)
    high.select_set(True); low.select_set(True); bpy.context.view_layer.objects.active=low
    s.cycles.samples=4 if kind=='normal' else 2; s.cycles.use_denoising=False
    bpy.ops.object.bake(type='NORMAL' if kind=='normal' else 'EMIT',use_selected_to_active=True,cage_extrusion=ext,max_ray_distance=ext*3,margin=max(4,size//128),margin_type='EXTEND')
    a=np.empty(size*size*4,np.float32); im.pixels.foreach_get(a); a=a.reshape(size,size,4)[::-1,:,:3]
    return (np.clip(a,0,1)*255+.5).astype(np.uint8)
def final(low,name,maps,dir):
    m=bpy.data.materials.new('M_'+name); m.use_nodes=True; t=m.node_tree; N=t.nodes; L=t.links
    b=next(n for n in N if n.type=='BSDF_PRINCIPLED')
    def T(k,cs):
        p=f'{dir}/T_{name}_{k}.jpg'; Image.fromarray(maps[k]).save(p,quality=dict(color=84,normal=80,orm=72)[k],subsampling=0 if k=='normal' else 2)
        n=N.new('ShaderNodeTexImage'); n.image=bpy.data.images.load(p); n.image.name=f'T_{name}_{k}'; n.image.colorspace_settings.name=cs; return n
    L.new(T('color','sRGB').outputs[0],b.inputs['Base Color'])
    sp=N.new('ShaderNodeSeparateColor'); L.new(T('orm','Non-Color').outputs[0],sp.inputs[0]); L.new(sp.outputs[1],b.inputs['Roughness']); L.new(sp.outputs[2],b.inputs['Metallic'])
    nm=N.new('ShaderNodeNormalMap'); L.new(T('normal','Non-Color').outputs[0],nm.inputs['Color']); L.new(nm.outputs[0],b.inputs['Normal'])
    low.data.materials.clear(); low.data.materials.append(m)
def export(obs,p):
    for o in bpy.context.scene.objects: o.select_set(o in obs)
    bpy.ops.export_scene.gltf(filepath=p,export_format='GLB',use_selection=True,export_yup=True,export_apply=True,export_image_format='AUTO',export_tangents=False,export_animations=False,export_skins=False,export_morph=False,export_vertex_color='NONE')
def lowpoly(high,n,name,uvangle):
    me=high.data.copy(); low=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(low)
    have=sum(len(p.vertices)-2 for p in me.polygons)
    if have>n:
        d=low.modifiers.new('d','DECIMATE'); d.ratio=n/have; d.use_collapse_triangulate=True
        dg=bpy.context.evaluated_depsgraph_get(); me2=bpy.data.meshes.new_from_object(low.evaluated_get(dg)); low.modifiers.clear(); low.data=me2; me2.name=name
    me=low.data
    while me.color_attributes: me.color_attributes.remove(me.color_attributes[0])
    while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
    me.materials.clear(); m=bpy.data.materials.new('bake'); m.use_nodes=True; me.materials.append(m); me.polygons.foreach_set('material_index',[0]*len(me.polygons))
    if me.has_custom_normals:
        bpy.context.view_layer.objects.active=low; [o.select_set(o==low) for o in bpy.context.scene.objects]; bpy.ops.mesh.customdata_custom_splitnormals_clear()
    me.shade_smooth()
    for o in bpy.context.scene.objects: o.select_set(o==low)
    bpy.context.view_layer.objects.active=low; bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.delete_loose(); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.normals_make_consistent(inside=False) if False else None
    bpy.ops.uv.smart_project(angle_limit=math.radians(uvangle),island_margin=.004,area_weight=.6); bpy.ops.object.mode_set(mode='OBJECT')
    return low
def run(name):
    j=dict(noise=3,tris=9000,far=450,tex=2048,snow=.05,cover=(.55,.9),smooth=12,scale=1,ground=.04); j.update(JOBS[name])
    s=reset(); obs=load(f"{ROOT}/raw/{j['src']}/{j['src']}.gltf")
    if j.get('pick'): obs=[o for o in obs if any(p in o.name for p in j['pick'])]
    for o in list(bpy.data.objects):
        if o not in obs and o.type!='EMPTY': bpy.data.objects.remove(o)
    for o in obs: M=o.matrix_world.copy(); o.parent=None; o.matrix_world=M; o.select_set(True)
    bpy.context.view_layer.objects.active=obs[0]
    if len(obs)>1: bpy.ops.object.join()
    h=bpy.context.view_layer.objects.active; bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    if h.data.has_custom_normals: bpy.ops.mesh.customdata_custom_splitnormals_clear()
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.remove_doubles(threshold=1e-5*max(1,max(h.dimensions))); bpy.ops.object.mode_set(mode='OBJECT')
    me=h.data; co=verts(me); lo,hi=co.min(0),co.max(0); c=(lo+hi)/2; co-=[c[0],c[1],lo[2]+(hi[2]-lo[2])*j['ground']]; co*=j['scale']; k=len(co)
    snow=np.zeros(k,np.float32)
    if j['snow']:
        me.vertices.foreach_set('co',co.ravel()); me.update(); e=edges(me); nz=smooth(verts(me,'n')[:,2].copy(),e,j['smooth'],k)
        size=float((hi-lo).max())*j['scale']; f=2*math.pi/size
        wob=(np.sin(co[:,0]*f*2.3+1)*np.sin(co[:,1]*f*2.9+2)+.5*np.sin(co[:,0]*f*6.1+co[:,1]*f*5.3))*.06
        snow=step(nz+wob,*j['cover']); sm=smooth(snow.copy(),e,j['smooth'],k); co[:,2]+=sm*j['snow']
    me.vertices.foreach_set('co',co.ravel()); me.update()
    ca=me.color_attributes.new('snow','FLOAT_COLOR','POINT'); ca.data.foreach_set('color',np.repeat(snow[:,None],4,1).ravel())
    h.data.shade_smooth()
    mats=[high_material(m,j) for m in me.materials]
    dim=float((co.max(0)-co.min(0)).max()); out=f'{ROOT}/out'; os.makedirs(f'{ROOT}/tex',exist_ok=True); info={}
    for suf,n,tx,ext in (('',j['tris'],j['tex'],.012),('_far',j['far'],512,.04)):
        if not n: continue
        low=lowpoly(h,n,name+suf,60); maps={}
        for kind in ('color','orm','normal'):
            for t,b,colour,orm in mats:
                for l in list(b.inputs['Emission Color'].links): t.links.remove(l)
                t.links.new(colour if kind=='color' else orm,b.inputs['Emission Color'])
            maps[kind]=bake(s,h,low,tx,kind,dim*ext)
        final(low,name+suf,maps,f'{ROOT}/tex'); export([low],f'{out}/{name}{suf}.glb'); info[suf]=(tris(low),[round(x,2) for x in low.dimensions])
        bpy.data.objects.remove(low)
    print('##',name,info,round(os.path.getsize(f'{out}/{name}.glb')/1e6,2),'MB',flush=True)
if __name__=='__main__':
    for n in sys.argv[3:]: run(n)
