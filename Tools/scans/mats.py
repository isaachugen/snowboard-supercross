"""One 2 m square for each tiling material."""
import sys; sys.path.insert(0,sys.argv[1])
from common import *
from bake import export
from fir import G,mat
for n in sys.argv[3:]:
    reset(); g=G(); g.quad([Vector((x,y,0)) for x,y in ((-1,-1),(1,-1),(1,1),(-1,1))],[(0,0),(1,0),(1,1),(0,1)],[Vector((0,0,1))]*4,0)
    o=g.mesh('mat_'+n,[mat('M_'+n,*[os.path.abspath(f'tex/T_{n}_{k}.jpg') for k in ('color','normal','orm')],False)]); export([o],f'out/mat_{n}.glb'); print('##',n,os.path.getsize(f'out/mat_{n}.glb')/1e6)
