import sys,os,math
from PIL import Image,ImageDraw
out,cols,size=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); f=sys.argv[4:]
W=Image.new('RGB',(cols*size,math.ceil(len(f)/cols)*(size+14)),'white'); d=ImageDraw.Draw(W)
for i,p in enumerate(f):
    x,y=i%cols*size,i//cols*(size+14); W.paste(Image.open(p).convert('RGB').resize((size,size)),(x,y)); d.text((x+3,y+size+1),os.path.basename(p)[:-4],fill='black')
W.save(out,quality=88)
