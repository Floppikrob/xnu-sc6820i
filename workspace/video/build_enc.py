"""Builds the H.264 encoder plugin for iOS 6 (enc.c + libavc), or with "test" a program for TWRP."""
import os,sys,subprocess,importlib.util,concurrent.futures as cf
os.chdir(os.path.dirname(os.path.abspath(__file__)))
sp=importlib.util.spec_from_file_location('build','build.py'); a=sys.argv; T='test' in a; sys.argv=['x']; b=importlib.util.module_from_spec(sp); sp.loader.exec_module(b)
A=b.A; b.D[:]=['-DARM','-DARMV7','-DDEFAULT_ARCH=D_ARCH_ARM_A9Q']; b.I[:]=['-I'+A+'/'+x for x in('common','common/arm','encoder','encoder/arm','encoder/armv8')]
S=[x for x in b.cm('encoder/libavcenc.cmake','')+b.cm('common/common.cmake','') if '/x86/' not in x and '/svc/' not in x and 'armv8' not in x and 'av8' not in x and 'ithread.c' not in x and 'thread_pool' not in x]
S=list(dict.fromkeys(S))
os.makedirs('obj_enc',exist_ok=True)
def one(s):
    o='obj_enc/'+os.path.basename(s)+'.o'
    if s[0]=='.' and os.path.exists(o): return o,''
    src=s; fl=['-O3','-mthumb','-std=gnu11','-Wno-multichar','-Wno-four-char-constants','-Wno-missing-field-initializers','-fno-strict-aliasing','-fno-builtin-printf','-w' if s[0]=='.' else '-Wall']
    if s.endswith('.s'):
        src='obj_enc/'+os.path.basename(s)+'.S'; open(src,'w').write('.syntax unified\n.arch armv7-a\n.fpu neon\n.arm\n#include "../'+s+'"\n'); fl=['-x','assembler-with-cpp']
    r=subprocess.run(b.Z+fl+b.D+b.I+['-DENC_HPEL='+os.environ.get('HPEL','1')]+(['-DENC_TEST'] if T else [])+['-c',src,'-o',o],env=b.env,capture_output=True,text=True)
    return o,(s+'\n'+r.stderr[:1500]) if r.returncode or (s[0]!='.' and r.stderr) else ''
with cf.ThreadPoolExecutor(4) as p: R=list(p.map(one,S+['enc.c']+(['threads.c'] if T else ['lib.c'])))
bad=[e for _,e in R if e]; print(len(R),'files,',len(bad),'complaints'); print('\n'.join(bad[:6]))
if any(not os.path.exists(o) for o,_ in R): sys.exit(1)
if T: c=[z for z in b.Z if z!='-fPIC']+['-static','-O3','-o','bench_enc']
else: c=b.Z+['-shared','-nostdlib','-O3','-Wl,-Bsymbolic','-Wl,-z,max-page-size=4096','-Wl,--gc-sections','-Wl,-z,undefs','-Wl,-z,norelro','-Wl,-T,room.ld','-o','enc.elf']
r=subprocess.run(c+[o for o,_ in R],env=b.env,capture_output=True,text=True); print(r.stderr[:3000]); sys.exit(r.returncode)
