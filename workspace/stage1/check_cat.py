import sys,struct
d=sys.argv[1]; cat=open(d+'/cat.bin','rb').read(); ns=struct.unpack('>H',cat[32:34])[0]
nodes=struct.unpack('>I',cat[36:40])[0]; free=struct.unpack('>I',cat[40:44])[0]; root,leafs,first,last=struct.unpack('>4I',cat[16:32]); depth=struct.unpack('>H',cat[14:16])[0]
print('tree depth',depth,'root',root,'records',leafs,'nodes',nodes,'free',free,'node',ns)
name={};thr={};order=[]; n=first; prev=None; seen=0; chain=[]; pn=0
while n:
    p=cat[n*ns:n*ns+ns]; fl,bl,kind,h,c=struct.unpack('>IIbBH',p[:12]); chain.append(n)
    if bl!=pn or kind!=-1 or h!=1: print('LINK',n,bl,pn,kind,h)
    for i in range(c):
        o=struct.unpack('>H',p[ns-2*i-2:ns-2*i])[0]; kl,par,nl=struct.unpack('>HIH',p[o:o+8]); nm=p[o+8:o+8+2*nl]; k=(par,nm); seen+=1
        if prev and not prev<k: print('ORDER',n,i,prev,k)
        prev=k; r=p[o+2+kl:]; t=struct.unpack('>H',r[:2])[0]
        if t in(1,2): name[k]=(t,struct.unpack('>I',r[8:12])[0],struct.unpack('>I',r[4:8])[0])
        else: tp,tl=struct.unpack('>IH',r[4:10]); thr[par]=(t,(tp,r[10:10+2*tl]))
    pn=n; n=fl
s=lambda k:'%d/%r'%(k[0],k[1].decode('utf-16-be'))
print('seen',seen,'last ok',chain[-1]==last)
byid={}
for k,(t,i,v) in name.items():
    if i in byid: print('SAME NUMBER',i,s(k),s(byid[i]))
    byid[i]=k
    if i not in thr: print('NO THREAD',i,s(k))
    elif thr[i][1]!=k: print('THREAD NAMES ANOTHER',i,s(k),'->',s(thr[i][1]))
    if k[0]!=1 and (k[0] not in byid and k[0] not in thr): print('NO PARENT',s(k))
for i,(t,k) in thr.items():
    if k not in name: print('THREAD WITHOUT FILE',i,t,s(k))
    elif name[k][1]!=i: print('THREAD OF ANOTHER',i,s(k),'has',name[k][1])
from collections import Counter
c=Counter(k[0] for k in name)
for k,(t,i,v) in name.items():
    if t==1 and v!=c[i]: print('COUNT',s(k),i,v,'really',c[i])
# every name found from the root of the tree the way the kernel does
bad=0; reach=set()
def walk(n,h,lo):
    global bad
    p=cat[n*ns:n*ns+ns]; fl,bl,kind,hh,c=struct.unpack('>IIbBH',p[:12])
    if hh!=h: print('HEIGHT',n,hh,h); return
    for i in range(c):
        o=struct.unpack('>H',p[ns-2*i-2:ns-2*i])[0]; kl,par,nl=struct.unpack('>HIH',p[o:o+8]); k=(par,p[o+8:o+8+2*nl])
        if i==0 and lo is not None and k!=lo: print('INDEX KEY',n,lo,k)
        if kind==0: walk(struct.unpack('>I',p[o+2+kl:o+6+kl])[0],h-1,k)
    if kind==-1: reach.add(n)
walk(root,depth,None); print('leaves by links',len(chain),'by index',len(reach),'missing',[x for x in chain if x not in reach][:9],[x for x in reach if x not in set(chain)][:9])
def path(i):
    r=''
    while i in byid and i!=2: k=byid[i]; r='/'+k[1].decode('utf-16-be')+r; i=k[0]
    return r
if len(sys.argv)>2:
    for a in sys.argv[2:]: print(a,path(int(a)), [ (kk[1].decode('utf-16-be'),v[1]) for kk,v in name.items() if kk[0]==int(a)][:40])
