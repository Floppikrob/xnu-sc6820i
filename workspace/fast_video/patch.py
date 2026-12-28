# The Videos player also in portrait: iPodUI's IUVideoPlaybackViewController turns every portrait direction into landscape on an iPhone. Four small places.
import sys,struct,hashlib,json
sys.path.insert(0,'logs'); from slide import d,off
from keystone import *
from capstone import *
ks=Ks(KS_ARCH_ARM,KS_MODE_THUMB); md=Cs(CS_ARCH_ARM,CS_MODE_THUMB); c=bytearray(d); pg=set()
P=[(0x37d13afa,'e11e012923d9','cmp r4, #2; bne #0x37d13b48; b #0x37d13b6e'),     # setOrientation:animated: all but upside down
   (0x37d13b7e,'e11e012923d9','cmp r4, #2; bne #0x37d13bcc; b #0x37d13bf0'),     # setInterfaceOrientation: the same
   (0x37d15716,'0338022824bf','cmp r0, #2; nop; itt eq'),                        # _validateInterfaceOrientation: only upside down becomes landscape
   (0x37d136c8,'14bf03220422','mov r2, r8; nop; nop')]                           # new full-screen picture: starts in the direction asked for
def asm(t,a):
    b=b''
    for s in t.split('; '):
        b+=b'\x08\xbf' if s=='itt eq' and False else (struct.pack('<H',0xbf04) if s=='itt eq' else bytes(ks.asm(s,a+len(b))[0]))
    return b
for a,o,t in P:
    n=asm(t,a); o=bytes.fromhex(o); assert d[off(a):off(a)+6]==o,(hex(a),d[off(a):off(a)+6].hex()); assert len(n)==6,(t,n.hex()); c[off(a):off(a)+6]=n; pg|={off(a)>>12,off(a)+5>>12}
    print(hex(a),o.hex(),'->',n.hex()); [print('   %x %s %s'%(i.address,i.mnemonic,i.op_str)) for i in md.disasm(bytes(c[off(a):off(a)+10]),a)]
so=struct.unpack('<Q',d[0x28:0x30])[0]; cd=so+36; assert struct.unpack('>I',d[cd:cd+4])[0]==0xfade0c02; ho=cd+struct.unpack('>I',d[cd+16:cd+20])[0]
for i in pg:
    assert d[ho+20*i:ho+20*i+20]==hashlib.sha1(d[i<<12:i+1<<12]).digest(); c[ho+20*i:ho+20*i+20]=hashlib.sha1(c[i<<12:i+1<<12]).digest()
al=sorted(pg|{ho+20*i+j>>12 for i in pg for j in(0,19)})
for s in('fast',): assert not set(al)&set(json.load(open(s+'/pages.json'))),s
open('fast_video/pages.bin','wb').write(b''.join(c[i<<12:i+1<<12] for i in al)); open('fast_video/pages.old','wb').write(b''.join(d[i<<12:i+1<<12] for i in al)); json.dump(al,open('fast_video/pages.json','w')); print('pages',al)
