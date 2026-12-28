# cache.py <function> [n]  : disassemble an exported function of the iOS 6 shared cache
import struct,sys,mmap,capstone
F=open('ios6/files/System_Library_Caches_com.apple.dyld_dyld_shared_cache_armv7','rb'); D=mmap.mmap(F.fileno(),0,access=mmap.ACCESS_READ)
mo,mc,io,ic=struct.unpack('<4I',D[16:32])
M=[struct.unpack('<3Q',D[mo+32*i:mo+32*i+24]) for i in range(mc)]
def off(a):
    for b,s,f in M:
        if b<=a<b+s: return f+a-b
def cs(o): return D[o:D.find(b'\0',o)].decode('latin1')
IMG=[(struct.unpack('<Q',D[io+32*i:io+32*i+8])[0],cs(struct.unpack('<I',D[io+32*i+24:io+32*i+28])[0])) for i in range(ic)]
def syms(want):
    S={}
    for a,p in IMG:
        if not any(w in p for w in want): continue
        h=off(a); o=h+28
        for _ in range(struct.unpack('<I',D[h+16:h+20])[0]):
            c,s=struct.unpack('<2I',D[o:o+8])
            if c==2:
                so,n,to,_z=struct.unpack('<4I',D[o+8:o+24])
                for i in range(n):
                    x,t,se,de,v=struct.unpack('<IBBHI',D[so+12*i:so+12*i+12])
                    if t&0xe==0xe and v: S.setdefault(cs(to+x),(v,bool(de&8),p))
            o+=s
    return S
if __name__=='__main__':
    S=syms(['/usr/lib/system/libsystem_kernel','libsystem_c.','liblaunch','libxpc','libsystem_sandbox','libbsm','libproc'])
    inv={v[0]:k for k,v in S.items()}
    for name in sys.argv[2:]:
        if name not in S: print('no',name,[k for k in S if name.strip('_') in k][:12]); continue
        a,t,p=S[name]; print('==',name,hex(a),p)
        md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB if t else capstone.CS_MODE_ARM)
        end=min([v for v in inv if v>a]+[a+4*int(sys.argv[1])])
        for i in md.disasm(D[off(a):off(a)+min(end-a,4*int(sys.argv[1]))],a):
            n=''
            if i.mnemonic.startswith('b') and i.op_str.startswith('#'): n=inv.get(int(i.op_str[1:],16),'')
            print(' %x %s %s %s'%(i.address,i.mnemonic,i.op_str,n))
