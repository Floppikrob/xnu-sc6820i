# The renderer's 4:2:0 conversion at 32d3c168 (1024 bytes long) is replaced where it stands.
import subprocess,sys,os,struct,hashlib,json
sys.path.insert(0,'logs'); from slide import d,off
from capstone import *
AT,END,TABLE=0x32d3c168,0x32d3c568,0x32de90a0
env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=os.path.abspath('zigcache'),ZIG_LOCAL_CACHE_DIR=os.path.abspath('zigcache'))
z=[sys.executable,'-m','ziglang','cc','-mcpu=cortex_a5','-mthumb','-fno-sanitize=undefined','-fno-stack-protector','-target','thumb-linux-musleabihf','-w']
def run(a):
    r=subprocess.run(z+a,env=env,capture_output=True,text=True); assert r.returncode==0,r.stderr[-3000:]
tab=struct.unpack('<84f',d[off(TABLE):off(TABLE)+336]); open('fast_cam/table.c','w').write('const float table[7][12] = {'+','.join('%rf'%x for x in tab)+'};\n')
run(['-O2','-static','fast_cam/test.c','fast_cam/conv.c','fast_cam/table.c','-o','fast_cam/test'])
open('fast_cam/room.ld','w').write('table = 0x%x; SECTIONS { . = 0x%x; .text : { KEEP(*(.text.first)) KEEP(*(.text .text.*)) } .rodata : { *(.rodata*) *(.data*) } /DISCARD/ : { *(.ARM.*) *(.comment*) *(.note*) } }'%(TABLE,AT))
run(['-O2','-fPIC','-ffreestanding','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-nostdlib','-static','-Wl,--no-gc-sections','-Wl,-T,fast_cam/room.ld','-Wl,--build-id=none','fast_cam/conv.c','-o','fast_cam/conv.elf'])
e=open('fast_cam/conv.elf','rb').read(); sh,n,ns=struct.unpack('<I',e[32:36])[0],*struct.unpack('<HH',e[48:52])
S=[struct.unpack('<10I',e[sh+40*i:sh+40*i+40]) for i in range(n)]; name=lambda t,o:e[t+o:e.index(b'\0',t+o)].decode(); code=b''
for s in S:
    nm=name(S[ns][4],s[0])
    if s[1]==1 and s[2]&2 and s[5]: print(nm,hex(s[3]),s[5]); assert nm=='.text' and s[3]==AT; code=e[s[4]:s[4]+s[5]]
assert 0<len(code)<=END-AT,len(code); md=Cs(CS_ARCH_ARM,CS_MODE_THUMB); open('fast_cam/dis.txt','w').write('\n'.join('%x %s %s'%(i.address,i.mnemonic,i.op_str) for i in md.disasm(code,AT)))
assert d[off(AT):off(AT)+2].hex()=='f0b5'
c=bytearray(d); c[off(AT):off(AT)+len(code)]=code
so=struct.unpack('<Q',d[0x28:0x30])[0]; cd=so+36; assert struct.unpack('>I',d[cd:cd+4])[0]==0xfade0c02; ho=cd+struct.unpack('>I',d[cd+16:cd+20])[0]
pg=set(range(off(AT)>>12,(off(AT)+len(code)-1>>12)+1)); allp=json.load(open('fast/pages.json'))+json.load(open('fast_video/pages.json'))
for i in pg: c[ho+20*i:ho+20*i+20]=hashlib.sha1(c[i<<12:i+1<<12]).digest()
al=sorted(pg|{ho+20*i+j>>12 for i in pg for j in(0,19)}); print('pages',al,'shared with the other sets:',set(al)&set(allp))
open('fast_cam/pages.bin','wb').write(b''.join(c[i<<12:i+1<<12] for i in al)); open('fast_cam/pages.old','wb').write(b''.join(d[i<<12:i+1<<12] for i in al)); json.dump(al,open('fast_cam/pages.json','w'))
