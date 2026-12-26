"""texfetch.py outdir res name...  Poly Haven tiling textures: diff, nor_gl, arm (or rough)."""
import json,sys,os,urllib.request
out,res=sys.argv[1:3]
def get(u): return urllib.request.urlopen(urllib.request.Request(u,headers={'User-Agent':'asset-fetch-script/1.0'}),timeout=100).read()
for n in sys.argv[3:]:
    f=json.loads(get('https://api.polyhaven.com/files/'+n))
    for k,s in (('Diffuse','diff'),('nor_gl','nor'),('arm','arm')):
        if k in f: open(f'{out}/{n}_{s}.jpg','wb').write(get(f[k][res]['jpg']['url']))
        else: print(n,'no',k,list(f))
