import struct,sys
from capstone import *
d=open('kernel/mach_kernel.sys','rb').read(); segs=[];S={};n=struct.unpack_from('<I',d,16)[0];o=28
for _ in range(n):
    c,l=struct.unpack_from('<2I',d,o)
    if c==1: segs.append(struct.unpack_from('<4I',d,o+24))
    if c==2: y=struct.unpack_from('<4I',d,o+8)
    o+=l
for i in range(y[1]):
    x,t,s,ds,v=struct.unpack_from('<IBBhI',d,y[0]+12*i)
    if t&0xE0: continue
    e=d.index(b'\0',y[2]+x); S[d[y[2]+x:e].decode('latin1')]=(v,ds&8)
def rd(va,n):
    for a,s,f,fs in segs:
        if a<=va<a+fs: return d[f+va-a:f+va-a+n]
if __name__=='__main__':
    for a in sys.argv[1:]:
        nm,ln=a.split(':'); v,th=S[nm]; print('==',nm,hex(v),'thumb' if th else 'arm')
        for x in Cs(CS_ARCH_ARM,CS_MODE_THUMB if th else CS_MODE_ARM).disasm(rd(v,int(ln)),v): print('%x %s %s'%(x.address,x.mnemonic,x.op_str))
    for k in ('_ExceptionVectorsBase','_HighExceptionVectorsBase','_sectionOffset','_intstack_top','_cache_initialize','_lowGlo'): print(k,hex(S[k][0]) if k in S else None)
