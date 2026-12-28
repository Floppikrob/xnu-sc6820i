# fix_cat.py <dir>: corrects the number of entries in folder records of cat.bin -> cat_new.bin
import sys,struct
d=sys.argv[1]; cat=bytearray(open(d+'/cat.bin','rb').read()); ns=struct.unpack('>H',cat[32:34])[0]; n=struct.unpack('>I',cat[24:28])[0]
F=[]; cnt={}; sub={}
while n:
    p=cat[n*ns:n*ns+ns]; fl,bl,kind,h,c=struct.unpack('>IIbBH',p[:12])
    for i in range(c):
        o=struct.unpack('>H',p[ns-2*i-2:ns-2*i])[0]; kl,par=struct.unpack('>HI',p[o:o+6]); a=n*ns+o+2+kl; t,flags,v,i_=struct.unpack('>HHII',cat[a:a+12])
        if t in(1,2): cnt[par]=cnt.get(par,0)+1
        if t==1: F.append((i_,a,flags)); sub[par]=sub.get(par,0)+1
    n=fl
k=0
for i,a,flags in F:
    v=struct.pack('>I',cnt.get(i,0))
    if cat[a+4:a+8]!=v: cat[a+4:a+8]=v; k+=1
    if flags&0x10:
        v=struct.pack('>I',sub.get(i,0))
        if cat[a+84:a+88]!=v: cat[a+84:a+88]=v; k+=1
open(d+'/cat_new.bin','wb').write(cat); print('corrected numbers',k,'folders',len(F))
