# Reads the finished volume back with separate code and compares every file with Apple's archive. Usage: check_volume.py <image>
import sys,struct,zipfile,hashlib,mmap,os
from pathlib import Path
H=Path(__file__).resolve().parent; sys.path.insert(0,str(H)); import bom
f=open(sys.argv[1],'rb'); d=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); vh=d[1024:1536]
assert vh[:2]==b'HX' and d[-1024:-512]==vh; BS,total,free=struct.unpack('>3I',vh[40:52]); assert total*BS==len(d)
sz,_,nb,st,cn=struct.unpack('>QIIII',vh[272:296]); cat=d[st*BS:st*BS+sz]; hdr=cat[14:120]
depth,root,leafs,first,last,ns=struct.unpack('>HIIIIH',hdr[:20]); print('depth',depth,'leaf records',leafs,'node',ns)
recs=[]; n=first; prev=None
while n:
    p=cat[n*ns:n*ns+ns]; fl,bl,kind,h,c=struct.unpack('>IIbBH',p[:12]); assert kind==-1
    for i in range(c):
        o=struct.unpack('>H',p[ns-2*i-2:ns-2*i])[0]; kl,par,nl=struct.unpack('>HIH',p[o:o+8]); nm=p[o+8:o+8+2*nl]; k=(par,nm); assert prev is None or prev<k; prev=k
        recs.append((par,nm.decode('utf-16-be'),p[o+2+kl:o+2+kl+248]))
    n=fl
assert len(recs)==leafs
def find(par,nm):                       # the way the kernel looks a name up: from the root of the tree
    n=root; key=(par,nm.encode('utf-16-be'))
    while True:
        p=cat[n*ns:n*ns+ns]; kind,h,c=struct.unpack('>bBH',p[8:12]); best=None
        for i in range(c):
            o=struct.unpack('>H',p[ns-2*i-2:ns-2*i])[0]; kl,a,nl=struct.unpack('>HIH',p[o:o+8]); k=(a,p[o+8:o+8+2*nl])
            if k<=key: best=(k,o+2+kl)
        if best is None: return False
        if kind==-1: return best[0]==key
        n=struct.unpack('>I',p[best[1]:best[1]+4])[0]
par={2:(1,'')}; items=[]
for p,nm,r in recs:
    t=struct.unpack('>H',r[:2])[0]
    if t in(1,2): i=struct.unpack('>I',r[8:12])[0]; par[i]=(p,nm); items.append((i,t,r)); assert find(p,nm)
def path(i): return '' if i==2 else (path(par[i][0])+'/'+par[i][1]).lstrip('/')
z=zipfile.ZipFile(H/'ota/ios616_3gs.zip'); P='AssetData/payload/replace/'; Z={i.filename[len(P):]:i for i in z.infolist() if i.filename.startswith(P)}; B=bom.read(z.read('AssetData/post.bom'))
seen=[]; same=links=dirs=0; odd=[]; paths=set()
for i,t,r in items:
    p=path(i); paths.add(p); u,g,_,_,mode=struct.unpack('>IIBBH',r[32:44])
    if t==1: dirs+=1; continue
    size,_,nb,st,cn=struct.unpack('>QIIII',r[88:112]); assert cn==nb and (st+cn<=total); data=d[st*BS:st*BS+size]; seen.append((st,cn)) if cn else 0
    q=p.replace('LaunchDaemons.apple','LaunchDaemons').replace('sbin/launchd.apple','sbin/launchd')
    if mode>>12==0o12:
        links+=1; assert B[p][5]==data.decode(),p; continue
    if q in Z and data==z.read(Z[q]) and (mode&0o7777,u,g)==B[q][1:4]: same+=1
    else: odd.append(p)
seen.sort(); assert all(a[0]+a[1]<=b[0] for a,b in zip(seen,seen[1:])),'overlap'
def ok(p,depth=0):                      # follow links
    c='';
    for s in p.split('/'):
        c=(c+'/'+s).lstrip('/')
        if c in B and B[c][0]==3 and c in paths:
            t=os.path.normpath(os.path.join(os.path.dirname(c),B[c][5])).replace('\\','/').lstrip('/'); return depth<8 and ok((t+p[len(c):]),depth+1)
    return p in paths
bad=[p for p in paths if p in B and B[p][0]==3 and not ok(p)]
print('same as Apple',same,'links',links,'folders',dirs,'free MB',free*BS>>20); print('ours',odd); print('links to nowhere',len(bad),bad[:25]); print('VOLUME OK')
