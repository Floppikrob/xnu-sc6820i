"""mkdylib.py <elf> <out> <install name> <exported symbol...>: a shared ELF linked at 0x1000 becomes an armv7 Mach-O library for iOS 6."""
import struct,sys,json,hashlib,re
P=0x1000
up=lambda x:(x+P-1)&~(P-1)
def uleb(n):
    o=b''
    while True:
        b=n&127; n>>=7
        o+=bytes([b|(128 if n else 0)])
        if not n: return o
def main(elf,out,name,exports,dylibs,where):
    e=open(elf,'rb').read(); assert e[:4]==b'\x7fELF'
    sho,=struct.unpack_from('<I',e,32); shn,shs=struct.unpack_from('<2H',e,48)
    S=[struct.unpack_from('<10I',e,sho+40*i) for i in range(shn)]
    str0=S[shs][4]; nm=lambda s:e[str0+s[0]:e.index(b'\0',str0+s[0])].decode()
    sec={nm(s):s for s in S}
    top=max(s[3]+s[5] for s in S if s[2]&2); mem=bytearray(up(top)); bss=0
    data0=min(s[3] for s in S if s[2]&2 and s[2]&1); assert data0%P==0
    fend=max(s[3]+s[5] for s in S if s[2]&2 and s[1]!=8)
    for s in S:
        if s[2]&2 and s[1]!=8: mem[s[3]:s[3]+s[5]]=e[s[4]:s[4]+s[5]]
        if s[2]&2 and not s[2]&1: assert s[3]+s[5]<=data0,nm(s)
    ini=sec.get('.init_array'); assert not ini or ini[3]==data0
    ds=sec['.dynsym']; st=sec['.dynstr'][4]; sy=[]
    for i in range(ds[5]//16):
        n,v,z,inf,oth,sx=struct.unpack_from('<3I2BH',e,ds[4]+16*i); sy.append((e[st+n:e.index(b'\0',st+n)].decode(),v,sx,inf&15))
    rebase=[];bind=[]
    for r in('.rel.dyn','.rel.plt'):
        if r not in sec: continue
        s=sec[r]
        for i in range(s[5]//8):
            a,inf=struct.unpack_from('<2I',e,s[4]+8*i); t=inf&255; q=sy[inf>>8]
            assert a>=data0,f'relocation {t} of {q[0]} in the code at {a:x}'
            if t==23: rebase.append(a)
            elif t in(2,21,22):
                if t==22: struct.pack_into('<I',mem,a,0)
                add,=struct.unpack_from('<I',mem,a)
                if q[2]: struct.pack_into('<I',mem,a,add+q[1]); rebase.append(a)
                else: bind.append((a,q[0],add)); struct.pack_into('<I',mem,a,0)
            else: raise SystemExit(f'relocation {t}')
    und=sorted({b[1] for b in bind})
    lost=[u for u in und if u not in where]
    if lost: raise SystemExit('not found in iOS: '+' '.join(lost))
    R=b'\x11'
    for a in sorted(rebase): R+=b'\x21'+uleb(a-data0)+b'\x51'
    R+=b'\0'
    B=b'\x51'
    for a,n,add in sorted(bind,key=lambda b:(where[b[1]],b[1],b[0])):
        o=where[n]+1; assert o<16
        B+=bytes([0x10|o])+b'\x40_'+n.encode()+b'\0\x60'+(uleb(add) if add<64 else b'\0')+b'\x71'+uleb(a-data0)+b'\x90'; assert add<64
    B+=b'\0'
    ex={n:v for n,v,x,t in sy if x and n in exports}; assert len(ex)==len(exports)==1
    en,ev=list(ex.items())[0]
    leaf=uleb(0)+uleb(ev); leaf=uleb(len(leaf))+leaf+b'\0'
    root=b'\0\x01_'+en.encode()+b'\0'; T=root+uleb(len(root)+1)+leaf
    pad=lambda b:b+bytes(-len(b)%4)
    R,B,T=pad(R),pad(B),pad(T)
    strs=b'\0'; nl=b''
    def sym(n,t,s,d,v):
        nonlocal strs,nl
        nl+=struct.pack('<IBBHI',len(strs),t,s,d,v); strs+=b'_'+n.encode()+b'\0'
    sym(en,0xf,1,8 if ev&1 else 0,ev&~1)
    for u in und: sym(u,1,0,(where[u]+1)<<8,0)
    strs=pad(strs)
    fdata=up(fend); lo=fdata
    link=R+B+T; oR,oB,oT=lo,lo+len(R),lo+len(R)+len(B); oS=lo+len(link); link+=nl; oN=lo+len(link); link+=strs
    link+=bytes(-(lo+len(link))%16); oC=lo+len(link)
    ident=name.split('/')[-1].encode()+b'\0'; pages=(oC+P-1)//P; cdl=44+len(ident)+20*pages; sigl=12+8+cdl; sigl=(sigl+15)&~15
    seg=lambda n,va,vs,fo,fs,mx,ini,secs:struct.pack('<2I16s4I4I',1,56+68*len(secs),n,va,vs,fo,fs,mx,ini,len(secs),0)+b''.join(secs)
    sct=lambda n,g,a,z,fo,al,fl:struct.pack('<16s16s9I',n,g,a,z,fo,al,0,0,fl,0,0)
    lc=[seg(b'__TEXT',0,data0,0,data0,5,5,[sct(b'__text',b'__TEXT',P,data0-P,P,4,0x80000400)]),
        seg(b'__DATA',data0,up(top)-data0,data0,fdata-data0,3,3,[*([sct(b'__mod_init_func',b'__DATA',data0,ini[5],data0,2,9)] if ini and ini[5] else []),sct(b'__data',b'__DATA',data0+(ini[5] if ini else 0),fdata-data0-(ini[5] if ini else 0),data0+(ini[5] if ini else 0),2,0)]),
        seg(b'__LINKEDIT',up(top),up(oC+sigl-lo),lo,oC+sigl-lo,1,1,[])]
    def dy(c,n):
        n=n.encode()+b'\0'; n+=bytes(-len(n)%4); return struct.pack('<6I',c,24+len(n),24,2,0x10000,0x10000)+n
    lc.append(dy(0xd,name))
    lc.append(struct.pack('<12I',0x80000022,48,oR,len(R),oB,len(B),0,0,0,0,oT,len(T)))
    lc.append(struct.pack('<6I',2,24,oS,1+len(und),oN,len(strs)))
    lc.append(struct.pack('<20I',0xb,80,0,0,0,1,1,len(und),*([0]*12)))
    lc.append(struct.pack('<2I',0x1b,24)+hashlib.md5(bytes(mem)).digest())
    lc.append(struct.pack('<4I',0x25,16,0x60000,0x60000))
    lc+= [dy(0xc,d) for d in dylibs]
    lc.append(struct.pack('<4I',0x1d,16,oC,sigl))
    L=b''.join(lc); assert 28+len(L)<=P
    img=bytearray(mem[:data0])+mem[data0:fdata]+link
    img[:28+len(L)]=struct.pack('<7I',0xfeedface,12,9,6,len(lc),len(L),0x85)+L
    assert len(img)==oC
    cd=struct.pack('>9I4BI',0xfade0c02,cdl,0x20001,2,44+len(ident),44,0,pages,oC,20,1,0,12,0)+ident
    cd+=b''.join(hashlib.sha1(bytes(img[i*P:min((i+1)*P,oC)])).digest() for i in range(pages)); assert len(cd)==cdl
    sig=struct.pack('>5I',0xfade0cc0,20+cdl,1,0,20)+cd
    img+=sig+bytes(sigl-len(sig)); open(out,'wb').write(img)
    print(f'{out}: {len(img)} bytes, {len(rebase)} own addresses, {len(bind)} from {len(dylibs)} libraries, code to {data0:x}, data to {top:x}')
if __name__=='__main__':
    c=json.load(open('where.json')); main(sys.argv[1],sys.argv[2],sys.argv[3],sys.argv[4:],c['dylibs'],c['where'])
