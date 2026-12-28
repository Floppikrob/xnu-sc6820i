# ext4get.py [regex] : takes files out of backup/system.img (the phone's own Android) into logs/fw. Without a regex: firmware and settings of Wi-Fi, Bluetooth, sound.
import struct,sys,os
f=open('backup/system.img','rb')
def rd(o,n): f.seek(o); return f.read(n)
sb=rd(1024,1024); bs=1024<<struct.unpack_from('<I',sb,24)[0]; ipg=struct.unpack_from('<I',sb,40)[0]
isz=struct.unpack_from('<H',sb,88)[0]; first=struct.unpack_from('<I',sb,20)[0]; inc=struct.unpack_from('<I',sb,96)[0]
ds=struct.unpack_from('<H',sb,254)[0] if inc&0x80 else 32
def inode(n):
    g,i=divmod(n-1,ipg); gd=rd((first+1)*bs+g*ds,ds); t=struct.unpack_from('<I',gd,8)[0]
    return rd(t*bs+i*isz,isz)
def ext(b):
    m,n,_,d,_=struct.unpack_from('<HHHHI',b,0); assert m==0xf30a
    for k in range(n):
        if d==0:
            l,c,hi,lo=struct.unpack_from('<IHHI',b,12+12*k); yield l,c,(hi<<32|lo)
        else:
            l,lo,hi,_=struct.unpack_from('<IIHH',b,12+12*k); yield from ext(rd((hi<<32|lo)*bs,bs))
def data(i):
    size=struct.unpack_from('<I',i,4)[0]; out=bytearray(size); fl=struct.unpack_from('<I',i,32)[0]
    if (struct.unpack_from('<H',i,0)[0]>>12)==10 and size<60: return i[40:40+size]
    if fl&0x80000:
        for l,c,p in ext(i[40:100]):
            if c>32768: continue
            d=rd(p*bs,c*bs); out[l*bs:l*bs+len(d)]=d
    else:
        p=list(struct.unpack_from('<15I',i,40)); b=p[:12]
        def ind(x,lev):
            if not x: return [0]*(bs//4)**lev
            q=struct.unpack('<%dI'%(bs//4),rd(x*bs,bs))
            return list(q) if lev==1 else sum((ind(y,lev-1) for y in q),[])
        n=(size+bs-1)//bs
        for lev in 1,2:
            if len(b)<n: b+=ind(p[11+lev],lev)
        for k in range(n):
            if b[k]: out[k*bs:k*bs+bs]=rd(b[k]*bs,bs)
    return bytes(out[:size])
def ls(i):
    d=data(i);o=0
    while o<len(d):
        n,rl,nl,t=struct.unpack_from('<IHBB',d,o)
        if rl<8: break
        if n: yield d[o+8:o+8+nl].decode('utf8','replace'),n,t
        o+=rl
def walk(n,p):
    for name,k,t in ls(inode(n)):
        if name in('.','..'): continue
        q=p+'/'+name
        yield q,k,t
        if t==2: yield from walk(k,q)
if __name__=='__main__':
    import re
    for q,k,t in walk(2,''):
        if t in(1,7) and re.search(sys.argv[1] if len(sys.argv)>1 else r'^/etc/|/wifi/|\.hcd$|hw/audio|libvbeq|tinymix$|brcm_patch|audio_para|\.cal$|bt_vendor|bcm',q) and not re.search('hyphen|/fonts|\.ogg',q):
            d=data(inode(k)); print(len(d),q, '->'+d.decode('latin1') if t==7 else '')
            if t==1:
                w='logs/fw'+q; os.makedirs(os.path.dirname(w),exist_ok=True); open(w,'wb').write(d)
