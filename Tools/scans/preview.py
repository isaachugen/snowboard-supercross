import sys; sys.path.insert(0,sys.argv[1])
from common import *
raw,out=sys.argv[2:4]
for n in sys.argv[4:]:
    s=reset(); obs=load(f'{raw}/{n}/{n}.gltf'); light(s); lo,hi=bounds(obs)
    print('##',n,[(o.name,tris(o),[round(x,2) for x in o.dimensions]) for o in obs][:24],len(obs),[round(x,2) for x in lo],[m.name for m in bpy.data.materials],flush=True)
    shoot(s,f'{out}/{n}.jpg',lo,hi)
