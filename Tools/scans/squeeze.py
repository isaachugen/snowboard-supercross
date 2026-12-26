"""Packed PNG images without alpha become JPG. Texture bytes that are JPG already stay the same."""
import sys,json,struct,io
from PIL import Image
for f in sys.argv[1:]:
    d=open(f,'rb').read(); jl=struct.unpack('<I',d[12:16])[0]; g=json.loads(d[20:20+jl]); b=d[28+jl:]; imgs={i['bufferView']:i for i in g.get('images',[])}; o=bytearray(); ch=0
    for k,v in enumerate(g['bufferViews']):
        s=b[v.get('byteOffset',0):v.get('byteOffset',0)+v['byteLength']]
        if k in imgs and imgs[k]['mimeType']=='image/png':
            im=Image.open(io.BytesIO(s))
            if im.mode!='RGBA' or im.getextrema()[3][0]>250:
                q=io.BytesIO(); im.convert('RGB').save(q,'JPEG',quality=78,subsampling=0); s=q.getvalue(); imgs[k]['mimeType']='image/jpeg'; ch+=1
        while len(o)%4: o.append(0)
        v['byteOffset']=len(o); v['byteLength']=len(s); o+=s
    while len(o)%4: o.append(0)
    g['buffers'][0]['byteLength']=len(o); j=json.dumps(g,separators=(',',':')).encode(); j+=b' '*(-len(j)%4)
    if ch: open(f,'wb').write(struct.pack('<4sII',b'glTF',2,28+len(j)+len(o))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(o),b'BIN\0')+o)
