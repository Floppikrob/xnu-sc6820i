# Free space as it is: without the 200 MB that iOS keeps back. Makes space/pages.*, written with SET=space stage1/fast_cache.sh
import sys,struct,hashlib,json
sys.path.insert(0,'logs'); from slide import d,off
from keystone import *; from capstone import *
ks=Ks(KS_ARCH_ARM,KS_MODE_THUMB); cs=Cs(CS_ARCH_ARM,CS_MODE_THUMB); c=bytearray(d); at=[]
for a,old,new in((0x38632f3e,'mov.w r0, #0xc800000','mov.w r0, #0'),(0x38632f74,'cmp.w r1, #0xc800000','cmp.w r1, #0'),(0x38632f88,'subs.w r0, r1, #0xc800000','subs.w r0, r1, #0')):
    o=off(a); i=next(cs.disasm(d[o:o+4],a)); assert i.mnemonic+' '+i.op_str==old,(i.mnemonic,i.op_str); n=bytes(ks.asm(new,a)[0]); assert len(n)==4
    c[o:o+4]=n; i=next(cs.disasm(bytes(c[o:o+4]),a)); print(hex(a),i.mnemonic,i.op_str); at.append(o)
so=struct.unpack('<Q',d[0x28:0x30])[0]; cd=so+36; assert struct.unpack('>I',d[cd:cd+4])[0]==0xfade0c02; ho=cd+struct.unpack('>I',d[cd+16:cd+20])[0]
pg=sorted({o>>12 for o in at}|{o+3>>12 for o in at})
for i in pg:
    assert d[ho+20*i:ho+20*i+20]==hashlib.sha1(d[i<<12:i+1<<12]).digest(); c[ho+20*i:ho+20*i+20]=hashlib.sha1(c[i<<12:i+1<<12]).digest()
al=sorted(set(pg)|{ho+20*i+j>>12 for i in pg for j in(0,19)}); assert not set(al)&set(json.load(open('fast/pages.json')))
assert all(d[i<<12:i+1<<12]==c[i<<12:i+1<<12] for i in range(len(d)>>12) if i not in al)
open('space/pages.bin','wb').write(b''.join(c[i<<12:i+1<<12] for i in al)); open('space/pages.old','wb').write(b''.join(d[i<<12:i+1<<12] for i in al)); json.dump(al,open('space/pages.json','w')); print('pages',al)
