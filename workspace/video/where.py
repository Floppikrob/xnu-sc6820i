"""Which iOS library has each symbol the plugin asks for: read from the shared cache."""
import os,sys,json,struct
sys.path.insert(0,'.'); os.chdir('..')
import importlib.util
sp=importlib.util.spec_from_file_location('cache','logs/cache.py'); c=importlib.util.module_from_spec(sp); sp.loader.exec_module(c)
e=open('video/'+(sys.argv+['plugin.elf'])[1],'rb').read()
sho,=struct.unpack_from('<I',e,32); n,=struct.unpack_from('<H',e,48); S=[struct.unpack_from('<10I',e,sho+40*i) for i in range(n)]
ds=[s for s in S if s[1]==11][0]; st=S[ds[6]][4]
und=[e[st+a:e.index(b'\0',st+a)].decode() for a,v,z,i,o,x in(struct.unpack_from('<3I2BH',e,ds[4]+16*k) for k in range(1,ds[5]//16)) if x==0]
FW=['/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation','/System/Library/Frameworks/CoreVideo.framework/CoreVideo','/System/Library/Frameworks/CoreMedia.framework/CoreMedia','/System/Library/Frameworks/VideoToolbox.framework/VideoToolbox']
where={};
for i,f in enumerate(FW):
    s=c.syms([f])
    for u in und:
        if '_'+u in s and u not in where: where[u]=i
sysl=c.syms(['/usr/lib/system/','/usr/lib/libSystem'])
for u in und:
    if u not in where and '_'+u in sysl: where[u]=len(FW)
print(len(und),'asked;','missing:',[u for u in und if u not in where])
json.dump({'dylibs':FW+['/usr/lib/libSystem.B.dylib'],'where':where},open('video/where.json','w'),indent=1)
