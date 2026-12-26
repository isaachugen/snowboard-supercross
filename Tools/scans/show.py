"""show.py scripts outdir res az el name... renders out/<name>.glb on a snow plane"""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
out,res,az,el=sys.argv[2],int(sys.argv[3]),float(sys.argv[4]),float(sys.argv[5])
for n in sys.argv[6:]:
    s=reset(); obs=load(f'out/{n}.glb'); light(s,.8); lo,hi=bounds(obs)
    if not n.startswith('mat_'):
        bpy.ops.mesh.primitive_plane_add(size=max(hi-lo)*30); m=bpy.data.materials.new('g'); m.use_nodes=True
        b=next(x for x in m.node_tree.nodes if x.type=='BSDF_PRINCIPLED'); b.inputs['Base Color'].default_value=(.78,.83,.9,1); b.inputs['Roughness'].default_value=.8; bpy.context.object.data.materials.append(m)
    lo.z=max(lo.z,0); shoot(s,f'{out}/{n}.jpg',lo,hi,res,az,el,20,.92)
    print('##',n,sum(tris(o) for o in obs),[round(x,3) for x in lo],[round(x,2) for x in hi-lo],flush=True)
