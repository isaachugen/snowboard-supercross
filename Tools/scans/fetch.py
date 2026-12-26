"""fetch.py raw_dir res name...  Poly Haven glTF + included files, textures only what glTF includes."""
import json,sys,os,subprocess,urllib.request
raw,res,names=sys.argv[1],sys.argv[2],sys.argv[3:]
def get(u,p=None):
    r=urllib.request.Request(u,headers={'User-Agent':'asset-fetch-script/1.0'})
    b=urllib.request.urlopen(r,timeout=100).read()
    if p:
        os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(b)
    return b
for n in names:
    d=os.path.join(raw,n)
    try:
        f=json.loads(get('https://api.polyhaven.com/files/'+n)); r=res if res in f['gltf'] else '1k'
        g=f['gltf'][r]['gltf']; tot=g['size']+sum(i['size'] for i in g['include'].values())
        if '--size' in os.environ.get('MODE',''): print(n,round(tot/1e6,1),'MB'); continue
        if tot>float(os.environ.get('MAXMB','150'))*1e6: print(n,'too big',tot/1e6); continue
        for rel,i in g['include'].items():
            p=os.path.normpath(os.path.join(d,rel)); assert p.startswith(d+os.sep)
            if not(os.path.exists(p) and os.path.getsize(p)==i['size']): get(i['url'],p)
        get(g['url'],os.path.join(d,n+'.gltf')); print(n,'ok',round(tot/1e6,1),'MB',flush=True)
    except Exception as e: print(n,'FAIL',repr(e),flush=True)
