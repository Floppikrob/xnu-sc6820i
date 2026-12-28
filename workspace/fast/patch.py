# Puts the fast versions into a copy of the shared cache's pages: fast/pages.bin holds what changes, fast/both.bin old and new code for the test.
import subprocess,sys,os,struct,hashlib,json
sys.path.insert(0,'logs'); from slide import d,off
from keystone import *
ROOM,ROOM_END=0x32df2db0,0x32df3cc0; LO=0x32d8d000; SIZE=0x80000
AT=dict(bilinear_bgra=0x32d918ac,bilinear_bgrx=0x32d92124,nearest_bgra=0x32d91714,nearest_bgrx=0x32d91f84,over=0x32d95dc4,masked=0x32d95e70,tinted=0x32d8db18)
env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=os.path.abspath('zigcache'),ZIG_LOCAL_CACHE_DIR=os.path.abspath('zigcache'))
z=[sys.executable,'-m','ziglang','cc','-mcpu=cortex_a5','-O2','-mthumb','-fno-sanitize=undefined','-fno-stack-protector','-target','thumb-linux-musleabihf','-w']
def run(a):
    r=subprocess.run(z+a,env=env,capture_output=True,text=True); assert r.returncode==0,r.stderr[-3000:]
open('fast/room.ld','w').write('SECTIONS { . = 0x%x; .text : { KEEP(*(.text .text.*)) } .rodata : { *(.rodata*) *(.data*) } /DISCARD/ : { *(.ARM.*) *(.comment*) *(.note*) } }'%ROOM)
run(['-fno-pic','-ffreestanding','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-nostdlib','-static','-Wl,--no-gc-sections','-Wl,-T,fast/room.ld','-Wl,--build-id=none','fast/fast.c','-o','fast/fast.elf'])
e=open('fast/fast.elf','rb').read(); sh,n,ns=struct.unpack('<I',e[32:36])[0],*struct.unpack('<HH',e[48:52])
S=[struct.unpack('<10I',e[sh+40*i:sh+40*i+40]) for i in range(n)]; name=lambda t,o:e[t+o:e.index(b'\0',t+o)].decode()
code=b''; sym={}
for s in S:
    nm=name(S[ns][4],s[0])
    if s[1]==1 and s[2]&2 and s[5]: assert nm=='.text' and s[3]==ROOM,(nm,hex(s[3]),s[5]); code=e[s[4]:s[4]+s[5]]
    if s[1]==2:
        for k in range(s[5]//16):
            a,v,_,i,_,_=struct.unpack('<IIIBBH',e[s[4]+16*k:s[4]+16*k+16])
            if i&15==2: sym[name(S[s[6]][4],a)]=v
assert code[:2]!=b'\x00H'; print('new code',len(code),'bytes of',ROOM_END-ROOM); assert 0<len(code)<=ROOM_END-ROOM
c=bytearray(d); assert not any(c[off(ROOM):off(ROOM)+len(code)])
c[off(ROOM):off(ROOM)+len(code)]=code; ks=Ks(KS_ARCH_ARM,KS_MODE_THUMB)
for k,a in AT.items():
    assert d[off(a)+1]==0xb5; j=bytes(ks.asm('b.w #0x%x'%(sym[k]&~1),a)[0]); assert len(j)==4; c[off(a):off(a)+4]=j; print(k,hex(a),'->',hex(sym[k]))
# every shape first goes to the Mali (kernel call 8); the old way only if it is refused. Clearing waits for what is kept (call 11).
HOOK=0x32df3a00; assert ROOM+len(code)<=HOOK
CLEAR=0x32df3a40
def asm(t,at):
    b=bytes(ks.asm(t,at)[0]); return b
SHAPE_AT,CLEAR_AT=0x32d8fbe0,0x32d90e60
for a in (SHAPE_AT,CLEAR_AT): assert d[off(a):off(a)+4]==bytes.fromhex('f0b503af'),d[off(a):off(a)+4].hex()
h=asm('push {r0, r1, r2, r3, r7, lr}; movs r3, #0; mov.w ip, #8; svc #0x80; cmp r0, #1; pop.w {r0, r1, r2, r3, r7, lr}; it eq; bxeq lr; push {r4, r5, r6, r7, lr}; add r7, sp, #0xc; b.w #0x%x'%(SHAPE_AT+4),HOOK)
g=asm('push {r0, r1, r2, r3, r7, lr}; mov.w ip, #11; svc #0x80; pop.w {r0, r1, r2, r3, r7, lr}; push {r4, r5, r6, r7, lr}; add r7, sp, #0xc; b.w #0x%x'%(CLEAR_AT+4),CLEAR)
assert len(h)<=0x40 and len(g)<=0x40
for a,b in ((HOOK,h),(CLEAR,g),(SHAPE_AT,asm('b.w #0x%x'%HOOK,SHAPE_AT)),(CLEAR_AT,asm('b.w #0x%x'%CLEAR,CLEAR_AT))): c[off(a):off(a)+len(b)]=b
MORE=[(HOOK,len(h)),(CLEAR,len(g)),(SHAPE_AT,4),(CLEAR_AT,4)]
# the pages' check sums in the cache's own signature
so=struct.unpack('<Q',d[0x28:0x30])[0]; cd=so+36; assert struct.unpack('>I',d[cd:cd+4])[0]==0xfade0c02; ho=cd+struct.unpack('>I',d[cd+16:cd+20])[0]
pg=sorted({i for a,l in [(ROOM,len(code))]+[(a,4) for a in AT.values()]+MORE for i in range(off(a)>>12,(off(a)+l-1>>12)+1)})
for i in pg:
    assert d[ho+20*i:ho+20*i+20]==hashlib.sha1(d[i<<12:i+1<<12]).digest(); c[ho+20*i:ho+20*i+20]=hashlib.sha1(c[i<<12:i+1<<12]).digest()
al=sorted(set(pg)|{ho+20*i+j>>12 for i in pg for j in(0,19)}); assert all(d[i<<12:i+1<<12]==c[i<<12:i+1<<12] for i in range(len(d)>>12) if i not in al)
open('fast/pages.bin','wb').write(b''.join(c[i<<12:i+1<<12] for i in al)); open('fast/pages.old','wb').write(b''.join(d[i<<12:i+1<<12] for i in al)); json.dump(al,open('fast/pages.json','w'))
print('pages',al); o=off(LO)
open('fast/both.bin','wb').write(struct.pack('<7I',*[a-LO for a in AT.values()])+d[o:o+SIZE]+bytes(c[o:o+SIZE]))
rm=os.path.exists('fast/test') and os.remove('fast/test'); run(['-static','fast/test.c','-o','fast/test'])
