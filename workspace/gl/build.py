"""gl/build.py <out name> <sources...>: builds a library for iOS 6 out of C (see video/mkdylib.py)."""
import os,sys,subprocess,importlib.util,json
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/../video'); name,*S=sys.argv[1:]
sp=importlib.util.spec_from_file_location('build','build.py'); sys.argv=['x']; b=importlib.util.module_from_spec(sp); sp.loader.exec_module(b); o=[]
os.makedirs('obj_gl',exist_ok=True)
for s in ['../gl/'+x for x in S]+['lib.c']:
    t='obj_gl/'+os.path.basename(s)+'.o'; o.append(t)
    r=subprocess.run(b.Z+['-O2','-mthumb','-std=gnu11','-fno-strict-aliasing','-Wno-incompatible-library-redeclaration','-Wno-deprecated-non-prototype','-Wno-incompatible-pointer-types','-Wno-int-conversion','-fno-builtin','-c',s,'-o',t],env=b.env,capture_output=True,text=True)
    print(r.stderr[:3500],end='')
    if r.returncode: sys.exit(1)
r=subprocess.run(b.Z+['-shared','-nostdlib','-Wl,-Bsymbolic','-Wl,-z,max-page-size=4096','-Wl,--gc-sections','-Wl,-z,undefs','-Wl,-z,norelro','-Wl,-T,room.ld','-o',name+'.elf']+o,env=b.env,capture_output=True,text=True); print(r.stderr[:2500],end='')
if r.returncode: sys.exit(1)
for c in(['check.py',name+'.elf'],['../gl/where.py',name+'.elf'],['mkdylib.py',name+'.elf',name+'.dylib','/usr/lib/sc6820i_'+name+'.dylib','gl_name']):
    if subprocess.run([sys.executable,'-I']+c).returncode: sys.exit(1)
