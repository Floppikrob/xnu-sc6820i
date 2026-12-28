"""Builds the H.264 decoder plugin for iOS 6: libavc + plugin.c -> ELF -> Mach-O (mkdylib.py)."""
import os,sys,subprocess,glob,concurrent.futures as cf
os.chdir(os.path.dirname(os.path.abspath(__file__)))
A='../libavc-1.11.1'        # AOSP's libavc, tag 1.11.1; only the two H.264 plugins need it
env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=os.path.abspath('../zigcache'),ZIG_LOCAL_CACHE_DIR=os.path.abspath('../zigcache'))
Z=[sys.executable,'-m','ziglang','cc','-target','thumb-linux-musleabihf','-mcpu=cortex_a5+neon+vfp4+reserve_r9','-fPIC','-fvisibility=hidden','-fno-sanitize=undefined','-fno-stack-protector','-fno-unwind-tables','-fno-asynchronous-unwind-tables']
D=['-DARM','-DARMV7','-DMULTICORE','-DDEFAULT_ARCH=D_ARCH_ARM_A9Q','-DMD5_DISABLE','-DPROFILE_ENABLE']
I=['-I'+A+'/'+x for x in('common','common/arm','common/mvc','decoder','decoder/arm')]
def cm(f,v):
    if not os.path.exists(A+'/'+f): return []
    import re
    return [A+m for m in re.findall(r"\$\{AVC_ROOT\}(/[\w/.]+\.[cs])\"",open(A+"/"+f).read())]
T='test' in sys.argv; D+=['-DTEST'] if T else []
S=[x for x in cm('decoder/libavcdec.cmake','')+cm('common/common.cmake','') if '/x86/' not in x and '/svc/' not in x and 'armv8' not in x and 'av8' not in x and 'ithread.c' not in x]
S=list(dict.fromkeys(S))+['plugin.c','lib.c']
def one(s):
    o='obj/'+('test_' if T and s=='plugin.c' else '')+os.path.basename(s)+'.o'
    if os.path.exists(o) and os.path.getmtime(o)>max(os.path.getmtime(s),0): return o,''
    fl=['-x','assembler-with-cpp'] if s.endswith('.s') else ['-O3','-mthumb','-std=gnu11','-Wno-multichar','-fno-strict-aliasing',*(['-Dih264d_format_convert=not_used'] if 'format_conv.c' in s else []),'-w' if s[0]=='.' else '-Wall','-fno-builtin-printf']
    src=s
    if s.endswith('.s'):
        src='obj/'+os.path.basename(s)+'.S'; open(src,'w').write('.syntax unified\n.arch armv7-a\n.fpu neon\n.arm\n#include "../'+s+'"\n')
    r=subprocess.run(Z+fl+D+I+['-c',src,'-o',o],env=env,capture_output=True,text=True)
    return o,(s+'\n'+r.stderr[:1500] if r.returncode else r.stderr[:1500] if s[0]!='.' else '')
if __name__=='__main__':
    with cf.ThreadPoolExecutor(4) as p: R=list(p.map(one,S))
    bad=[e for _,e in R if e]
    print(len(S),'files,',len(bad),'complaints'); print('\n'.join(bad[:6]))
    if any(not os.path.exists(o) for o,_ in R): sys.exit(1)
    r=subprocess.run(Z+['-shared','-nostdlib','-O3','-Wl,-Bsymbolic','-Wl,-z,max-page-size=4096','-Wl,--gc-sections','-Wl,-z,undefs','-Wl,-z,norelro','-Wl,-T,room.ld','-o','test.elf' if T else 'plugin.elf']+[o for o,_ in R]+['-lcompiler_rt'][:0],env=env,capture_output=True,text=True)
    print(r.stderr[:3000]); sys.exit(r.returncode)
