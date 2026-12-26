import json,sys
d=json.load(open(sys.argv[1]))
print(len(d))
for k,v in sorted(d.items()):
    print(k,'|',','.join(v['categories'])[:60],'|',v.get('polycount'),'|',[round(x/1000,2) for x in v.get('dimensions') or []],'|',','.join(v.get('authors',{})))
