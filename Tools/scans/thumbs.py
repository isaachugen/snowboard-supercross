import urllib.request,sys,os
for n in sys.argv[2:]:
    try:
        r=urllib.request.Request(f'https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/{n}/{n}_diff_1k.jpg',headers={'User-Agent':'asset-fetch-script/1.0'}); open(f'{sys.argv[1]}/{n}.jpg','wb').write(urllib.request.urlopen(r,timeout=60).read())
    except Exception as e: print(n,e)
