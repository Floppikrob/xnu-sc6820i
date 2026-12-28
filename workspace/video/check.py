"""No C function may use r9: iOS changes it at every call."""
import struct,sys
from capstone import *
e=open(sys.argv[1],'rb').read()
sho,=struct.unpack_from('<I',e,32); n,=struct.unpack_from('<H',e,48); shs,=struct.unpack_from('<H',e,50); S=[struct.unpack_from('<10I',e,sho+40*i) for i in range(n)]
sec={e[S[shs][4]+s[0]:e.index(b'\0',S[shs][4]+s[0])].decode():s for s in S}
st=sec['.symtab']; sr=S[st[6]][4]; t=sec['.text']; md=Cs(CS_ARCH_ARM,CS_MODE_THUMB); md.skipdata=True; bad=[];k=0
for i in range(st[5]//16):
    a,v,z,inf,o,x=struct.unpack_from('<3I2BH',e,st[4]+16*i)
    if inf&15==2 and v&1 and z:
        k+=1; p=t[4]+(v&~1)-t[3]
        L=list(md.disasm(e[p:p+z],v&~1)); end=max([j for j,q in enumerate(L) if q.mnemonic.startswith('pop') and 'pc' in q.op_str or q.mnemonic in('bx','b.w')] or [len(L)]); L=L[:end+1]
        if any('sb' in q.op_str.replace('{','').replace('}','').replace('[','').replace(']','').split(', ') for q in L if q.id): bad.append(e[sr+a:e.index(b'\0',sr+a)].decode())
print(len(bad),'of',k,'functions use r9',bad[:5]); sys.exit(len(bad)>0)
