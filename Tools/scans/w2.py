import sys; sys.path.insert(0,sys.argv[1])
from common import *
for n in ('fir_tall','fir_mid'):
    reset(); o=load(f'out/{n}.glb')[0]; me=o.data; u=me.uv_layers[0].data; c={}
    for p in me.polygons:
        if me.materials[p.material_index].name=='M_fir' : k=(sum(u[l].uv.x for l in p.loop_indices)/p.loop_total>.5,p.normal.z>0); c[k]=c.get(k,0)+1
    print('@',n,'(snowy,up)',c)
