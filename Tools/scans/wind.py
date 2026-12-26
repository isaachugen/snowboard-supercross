import sys; sys.path.insert(0,sys.argv[1])
from common import *
import glob
for f in sorted(glob.glob('out/*.glb')):
    reset(); bad={}; tot=0
    for o in load(f):
        me=o.data
        for p in me.polygons:
            n=sum((me.corner_normals[l].vector for l in p.loop_indices),Vector()); k=me.materials[p.material_index].name; a=bad.setdefault(k,[0,0]); a[1]+=1; a[0]+=p.normal.dot(n)<0
    b={k:v for k,v in bad.items() if v[0]>.01*v[1]}
    if b: print('@',f,b)
