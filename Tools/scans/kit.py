import sys; sys.path.insert(0,sys.argv[1])
from common import *
for n in ('modular_electricity_poles','modular_wooden_pier','street_lamp_01','wooden_barrels_01'):
    reset()
    for o in load(f'raw/{n}/{n}.gltf'): print('@',o.name,tris(o),[round(x,1) for x in o.matrix_world.translation],[round(x,2) for x in o.dimensions],len(o.data.materials), o.parent.name if o.parent else '')
