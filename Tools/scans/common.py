import bpy, sys, os, math, json
from mathutils import Vector, Matrix
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s=bpy.context.scene; s.render.engine='CYCLES'; s.cycles.device='CPU'
    s.render.threads_mode='FIXED'; s.render.threads=2
    return s
def load(p):
    old=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=p)
    new=[o for o in bpy.data.objects if o not in old]; bpy.context.view_layer.update()
    return [o for o in new if o.type=='MESH']
def bounds(obs):
    a=[o.matrix_world@Vector(c) for o in obs for c in o.bound_box]
    return Vector([min(v[i] for v in a) for i in range(3)]),Vector([max(v[i] for v in a) for i in range(3)])
def tris(o): return sum(len(p.vertices)-2 for p in o.data.polygons)
def light(s,strength=0.9):
    w=bpy.data.worlds.new('w'); s.world=w; w.use_nodes=True
    bg=w.node_tree.nodes.get('Background') or w.node_tree.nodes.new('ShaderNodeBackground')
    bg.inputs[0].default_value=(.55,.68,.9,1); bg.inputs[1].default_value=strength
    l=bpy.data.lights.new('sun','SUN'); l.energy=3.2; l.angle=.05; l.color=(1,.95,.86)
    o=bpy.data.objects.new('sun',l); o.rotation_euler=(math.radians(52),0,math.radians(35)); s.collection.objects.link(o)
def shoot(s,out,lo,hi,res=320,az=-35,el=16,samples=16,margin=1.1):
    c=(lo+hi)/2; r=(hi-lo).length/2*margin
    cam=bpy.data.cameras.new('c'); cam.lens=60; cam.clip_end=5000; o=bpy.data.objects.new('c',cam); s.collection.objects.link(o)
    a,e=math.radians(az),math.radians(el); d=Vector((math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e)))
    o.location=c+d*(r/math.sin(cam.angle/2)); o.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); s.camera=o
    s.render.resolution_x=s.render.resolution_y=res; s.cycles.samples=samples; s.cycles.use_denoising=True
    s.view_settings.view_transform='AgX' if out.endswith('x') else 'Standard'
    s.render.image_settings.file_format='JPEG'; s.render.filepath=out; bpy.ops.render.render(write_still=True)
