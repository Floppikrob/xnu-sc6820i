"""convert.py <libMali.so> <out.dylib> <table.h>: Samsung's library, taken from the user's own phone, becomes a Mach-O library
for iOS 6. It asks nobody for anything: what it needs is filled in by shim.c from the table. The result is never published."""
import struct,sys,hashlib,re
P=0x1000; up=lambda x:(x+P-1)&~(P-1)
d=open(sys.argv[1],'rb').read()
def uleb(n):
    o=b''
    while True:
        b=n&127; n>>=7; o+=bytes([b|(128 if n else 0)])
        if not n: return o
ph=[struct.unpack_from('<8I',d,struct.unpack_from('<I',d,28)[0]+32*i) for i in range(struct.unpack_from('<H',d,44)[0])]
so,=struct.unpack_from('<I',d,32); n,si=struct.unpack_from('<2H',d,48); H=[struct.unpack_from('<10I',d,so+40*i) for i in range(n)]
sec={d[H[si][4]+h[0]:d.index(b'\0',H[si][4]+h[0])].decode():h for h in H}
L=[p for p in ph if p[0]==1]; t,w=L; assert t[2]==0 and t[1]==0
data0=w[2]&~(P-1); assert up(t[5])<=data0
fend=up(w[2]+w[4]); top=up(w[2]+w[5]); mem=bytearray(fend); mem[:t[4]]=d[:t[4]]; mem[w[2]:w[2]+w[4]]=d[w[1]:w[1]+w[4]]
bss=(w[2]+w[4],w[2]+w[5])
st=sec['.dynstr'][4]; sy=[]
for i in range(sec['.dynsym'][5]//16):
    a,v,z,inf,o,x=struct.unpack_from('<3I2BH',d,sec['.dynsym'][4]+16*i); sy.append((d[st+a:d.index(b'\0',st+a)].decode(),v,x))
own=[]; ask=[]
for a,t_ in((0x8304,0x8400),(0x8804,0x8900)):         # the only two that load an address from within the code: computed instead
    assert mem[a:a+4]==bytes.fromhex('14319fe5'); x=t_-a-8; assert 0<=x<256; struct.pack_into('<I',mem,a,0xe28f3000|x)
for r in('.rel.dyn','.rel.plt'):
    s=sec[r]
    for i in range(s[5]//8):
        a,inf=struct.unpack_from('<2I',d,s[4]+8*i); k=inf&255; q=sy[inf>>8]
        if a<data0: assert a in(0x8420,0x8920,0xdd0d0); continue
        if k==23: own.append(a)
        elif q[2]: struct.pack_into('<I',mem,a,q[1]); own.append(a)
        else: assert k in(21,22); struct.pack_into('<I',mem,a,0); ask.append((a,q[0]))
R=b'\x11'
for a in sorted(own): R+=b'\x21'+uleb(a-data0)+b'\x51'
R+=b'\0'
leaf=uleb(0)+uleb(0); leaf=uleb(len(leaf))+leaf+b'\0'; root=b'\0\x01_mali_base\0'; T=root+uleb(len(root)+1)+leaf
pad=lambda b:b+bytes(-len(b)%4); R,T=pad(R),pad(T)
strs=pad(b'\0_mali_base\0'); nl=struct.pack('<IBBHI',1,0xf,1,0,0)
lo=fend; link=R+T; oS=lo+len(link); link+=nl; oN=lo+len(link); link+=strs; link+=bytes(-(lo+len(link))%16); oC=lo+len(link)
name=b'/usr/lib/sc6820i_mali.dylib'; ident=b'sc6820i_mali\0'; pages=(oC+P-1)//P; cdl=44+len(ident)+20*pages; sigl=(20+cdl+15)&~15
sct=lambda n,g,a,z,al,fl:struct.pack('<16s16s9I',n,g,a,z,a,al,0,0,fl,0,0)
seg=lambda n,va,vs,fo,fs,mx,ini,S:struct.pack('<2I16s4I4I',1,56+68*len(S),n,va,vs,fo,fs,mx,ini,len(S),0)+b''.join(S)
lc=[seg(b'__TEXT',0,data0,0,data0,5,5,[sct(b'__text',b'__TEXT',P*7,data0-P*7,4,0x80000400)]),
    seg(b'__DATA',data0,top-data0,data0,fend-data0,3,3,[sct(b'__data',b'__DATA',data0,fend-data0,3,0)]),
    seg(b'__LINKEDIT',top,up(oC+sigl-lo),lo,oC+sigl-lo,1,1,[])]
def dy(c,n):
    n+=b'\0'; n+=bytes(-len(n)%4); return struct.pack('<6I',c,24+len(n),24,2,0x10000,0x10000)+n
lc+=[dy(0xd,name),struct.pack('<12I',0x80000022,48,lo,len(R),0,0,0,0,0,0,lo+len(R),len(T)),struct.pack('<6I',2,24,oS,1,oN,len(strs)),
     struct.pack('<20I',0xb,80,0,0,0,1,1,0,*([0]*12)),struct.pack('<2I',0x1b,24)+hashlib.md5(bytes(mem)).digest(),struct.pack('<4I',0x25,16,0x60000,0x60000),
     dy(0xc,b'/usr/lib/libSystem.B.dylib'),struct.pack('<4I',0x1d,16,oC,sigl)]
C=b''.join(lc); assert 28+len(C)<=0x5000
mem[:28+len(C)]=struct.pack('<7I',0xfeedface,12,9,6,len(lc),len(C),0x85)+C
img=bytes(mem)+link; assert len(img)==oC
cd=struct.pack('>9I4BI',0xfade0c02,cdl,0x20001,2,44+len(ident),44,0,pages,oC,20,1,0,12,0)+ident+b''.join(hashlib.sha1(img[i*P:min((i+1)*P,oC)]).digest() for i in range(pages))
sig=struct.pack('>5I',0xfade0cc0,20+cdl,1,0,20)+cd; open(sys.argv[2],'wb').write(img+sig+bytes(sigl-len(sig)))
f=sorted((q[0][5:],q[1]) for q in sy if q[2] and q[0].startswith('shim_'))
with open(sys.argv[3],'w',newline='\n') as o:
    o.write('/* made by convert.py */\n#define MALI_BYTES 0x%x\nstatic const struct { unsigned at; const char *name; } mali_asks[] = {\n'%top)
    o.write(''.join(' { 0x%x, "%s" },\n'%x for x in ask)+'};\nstatic const struct { unsigned at; const char *name; } mali_has[] = {\n'+''.join(' { 0x%x, "%s" },\n'%(v,k) for k,v in f)+'};\n')
print(len(img),'bytes,',len(own),'own addresses, asks for',len(ask),'has',len(f))
