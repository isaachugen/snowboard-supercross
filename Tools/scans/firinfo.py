import sys; sys.path.insert(0,sys.argv[1])
from common import *
import numpy as np
for n in ('fir_sapling_medium','fir_sapling'):
    s=reset(); obs=load(f'raw/{n}/{n}.gltf')
    for o in obs[:1] if n!='fir_sapling' else obs[:1]:
        me=o.data; nv=len(me.vertices); co=np.empty(nv*3); me.vertices.foreach_get('co',co); co=co.reshape(-1,3)
        for i,m in enumerate(me.materials):
            print(n,o.name,m.name,sum(1 for p in me.polygons if p.material_index==i),[ (x.image.name,x.image.size[:]) for x in m.node_tree.nodes if x.type=='TEX_IMAGE'], [ (l.to_socket.name) for l in m.node_tree.links if l.to_node.type=='BSDF_PRINCIPLED'])
        # components
        e=np.empty(len(me.edges)*2,int); me.edges.foreach_get('vertices',e); e=e.reshape(-1,2)
        lab=np.arange(nv)
        while True:
            m=np.minimum(lab[e[:,0]],lab[e[:,1]]); old=lab.copy(); np.minimum.at(lab,e[:,0],m); np.minimum.at(lab,e[:,1],m); lab=lab[lab]
            if (lab==old).all(): break
        u,c=np.unique(lab,return_counts=True); k=np.argsort(-c)[:30]; print(len(u),'parts')
        for j in k[:14]:
            v=co[lab==u[j]]; print(c[j],v.min(0).round(2),v.max(0).round(2))
