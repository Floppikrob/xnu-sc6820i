# finds the cache slide from a trap: slide.py <pc> <lr>  (pc on an undefined instruction, lr just after a call)
import struct,sys
from capstone import *
d=open('ios6/files/System_Library_Caches_com.apple.dyld_dyld_shared_cache_armv7','rb').read()
mo,mc,io,ic=struct.unpack('<4I',d[16:32]); M=[struct.unpack('<QQQII',d[mo+32*i:mo+32*i+32]) for i in range(mc)]
def off(a): return next((a-m[0]+m[2] for m in M if m[0]<=a<m[0]+m[1]),None)
imgs=sorted((struct.unpack('<Q',d[io+32*i:io+32*i+8])[0],d[(p:=struct.unpack('<I',d[io+32*i+24:io+32*i+28])[0]):d.index(b'\0',p)].decode()) for i in range(ic))
def where(pc):
    b,n=[x for x in imgs if x[0]<=pc][-1]; h=off(b); o=h+28; best=(0,'?')
    for _ in range(struct.unpack('<I',d[h+16:h+20])[0]):
        c,s=struct.unpack('<2I',d[o:o+8])
        if c==2:
            so,ns,to,_=struct.unpack('<4I',d[o+8:o+24])
            for k in range(ns):
                x,t,se,de,v=struct.unpack('<IBBHI',d[so+12*k:so+12*k+12])
                if t&0xe==0xe and t&0xe0==0 and best[0]<v<=pc: best=(v,d[to+x:d.index(b'\0',to+x)].decode('latin1'))
        o+=s
    return n.split('/')[-1],best[1],hex(pc-best[0])
if __name__=='__main__':
    pc,lr=[int(x,16) for x in sys.argv[1:3]]; md=Cs(CS_ARCH_ARM,CS_MODE_THUMB)
    for sl in range(-0x8000000,0x8000000,0x1000):
        a=off(pc-sl); b=off((lr&~1)-sl)
        if not a or not b: continue
        w=struct.unpack('<H',d[a:a+2])[0]; h1,h2=struct.unpack('<2H',d[b-4:b])
        if (w&0xff00==0xde00) and (h1&0xf800==0xf000 and h2&0xc000==0xc000):
            u=pc-sl; print('slide',hex(sl),hex(u),where(u))
            for i in md.disasm(d[a-0xa0:a+4],u-0xa0): print('  ',hex(i.address),i.mnemonic,i.op_str)
