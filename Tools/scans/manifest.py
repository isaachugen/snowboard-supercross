"""manifest.py worktree: copies out/*.glb, writes manifest.json and the scan part of CREDITS.md"""
import json,struct,glob,os,sys,shutil,urllib.request,re
W=sys.argv[1]; J=json.load(open('scripts/jobs.json')); PH='https://polyhaven.com/a/'
SRC={k:[v['src']] for k,v in J.items()}
SRC.update({'fir_tall':['fir_sapling_medium','pine_bark'],'fir_mid':['fir_sapling_medium','pine_bark'],'fir_young':['fir_sapling_medium','pine_bark'],
'mat_snow_clean':['snow_02'],'mat_snow_packed':['snow_02'],'mat_rock_grey':['marble_cliff_05'],'mat_rock_cliff':['marble_cliff_01'],'mat_ice':['marble_cliff_05'],'mat_wood_planks':['weathered_planks'],'mat_metal_plate':['blue_metal_plate'],'mat_metal_roof':['box_profile_metal_sheet'],'mat_fabric_tech':['scuba_suede']})
if os.path.exists('scripts/props.json'): SRC.update({k:v['src'] for k,v in json.load(open('scripts/props.json')).items()})
SCALE={'cliff':[1,3],'rock':[.7,3],'log':[.8,1.4],'stump':[.7,1.3],'fir':[.8,1.35],'mat':[1,1],'shrub':[.7,1.4]}
NOTE={'cliff':'A scan of one face with an open back and base. Sink it in the slope or put the back to the hill.','rock':'Sink it 5 to 20 cm. The base can be open.','fir':'Alpha-cut cards.','fence':'fence_rail has one post: repeat it every 3 m along X, then add a post at the end.','mat':'2 m square that carries a tiling material.','stump':'Has a snow mound. Sink the edge.'}
def meta(n):
    p=f'info/{n}.json'
    if not os.path.exists(p): open(p,'wb').write(urllib.request.urlopen(urllib.request.Request('https://api.polyhaven.com/info/'+n,headers={'User-Agent':'asset-fetch-script/1.0'}),timeout=60).read())
    return ', '.join(json.load(open(p))['authors'])
out=[]; mine={'mat_snow_packed':'ridges are own work','mat_ice':'graded to ice'}
for f in sorted(glob.glob('out/*.glb')):
    n=os.path.basename(f)[:-4]; b=n.removesuffix('_far')
    if b not in SRC: print('no source',n); continue
    d=open(f,'rb').read(); g=json.loads(d[20:20+struct.unpack('<I',d[12:16])[0]]); t=0; lo=[1e9]*3; hi=[-1e9]*3
    for m in g['meshes']:
        for p in m['primitives']:
            t+=g['accessors'][p['indices']]['count']//3; a=g['accessors'][p['attributes']['POSITION']]; lo=[min(x,y) for x,y in zip(lo,a['min'])]; hi=[max(x,y) for x,y in zip(hi,a['max'])]
    s=[round(hi[i]-lo[i],2) for i in (0,2,1)]; c=b.split('_')[0]; far=n!=b
    e=dict(name=n,file=n+'.glb',triangles=t,size_m=s,below_ground_m=round(max(0,-lo[1]),2),category={'fir':'tree','mat':'material','log':'dead wood','stump':'dead wood'}.get(c,c if c in('rock','cliff','shrub') else 'prop'),suggested_scale=SCALE.get(c,[1,1]),rotate='yaw only (snow is on top)' if c!='mat' else 'any',source_urls=[PH+x for x in SRC[b]],licence='CC0 1.0',author='; '.join(dict.fromkeys(meta(x) for x in SRC[b])) if SRC[b] else 'Made for this project')
    if far: e['far_of']=b
    if os.path.exists(f'out/{n}_far.glb'): e['far']=n+'_far'
    if c in NOTE: e['note']=NOTE[c]
    out.append(e); shutil.copyfile(f,f'{W}/Art/scans/{n}.glb')
json.dump(dict(units='metres',up='Z after import (the glb files use Y up)',assets=out),open(f'{W}/Art/scans/manifest.json','w'),indent=1)
rows=''.join(f"| {e['name']} | {', '.join(e['source_urls']) or 'own work'} | {e['author']} | {e['licence']} |\n" for e in out if 'far_of' not in e)
txt="""## Scanned models and materials

Files: `Art/scans/<name>.glb` (and `<name>_far.glb`). All sources are from Poly Haven, licence CC0 1.0
(https://polyhaven.com/license). Downloaded: 2026-12-25. Credit is not required, but we give it.
Changes: fewer triangles, new baked textures, greyer rock and added snow. The firs are new trees made from scanned
branches. `mat_snow_packed` has our own groomed ridges, and `mat_ice` is a marble scan with new colours.

| Asset | Source | Author | Licence |
|---|---|---|---|
"""+rows
p=W+'/assets/CREDITS.md'; t=open(p).read(); t=re.sub(r'\n## Scanned models and materials\n.*?(?=\n## |\Z)','',t,flags=re.S).rstrip()+'\n\n'+txt; open(p,'w').write(t)
print(len(out),'files',round(sum(os.path.getsize(f'out/{e["file"]}') for e in out)/1e6,1),'MB', [(e['name'],e['triangles'],e['size_m']) for e in out if 'far_of' not in e])
