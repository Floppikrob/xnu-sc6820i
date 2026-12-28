import os,sys,subprocess,importlib.util
os.chdir('video'); sp=importlib.util.spec_from_file_location('build','build.py'); sys.argv=['x']; b=importlib.util.module_from_spec(sp); sp.loader.exec_module(b)
o=[]
for s in('../filecheck/shot.c','lib.c'):
    t='obj_enc/f_'+os.path.basename(s)+'.o'; o.append(t)
    r=subprocess.run(b.Z+['-O2','-mthumb','-std=gnu11','-Wno-multichar','-Wno-four-char-constants','-Wno-incompatible-library-redeclaration','-fno-builtin','-w','-c',s,'-o',t],env=b.env,capture_output=True,text=True); print(r.stderr[:2500])
r=subprocess.run(b.Z+['-shared','-nostdlib','-Wl,-Bsymbolic','-Wl,-z,max-page-size=4096','-Wl,--gc-sections','-Wl,-z,undefs','-Wl,-z,norelro','-Wl,-T,room.ld','-o','fc.elf']+o,env=b.env,capture_output=True,text=True); print(r.stderr[:1500]); sys.exit(r.returncode)
