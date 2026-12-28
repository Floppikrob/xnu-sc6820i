import sys,glob,os,io,tarfile,lzma,gzip,bz2,struct
def ar(b):
    assert b[:8]==b'!<arch>\n'; i=8
    while i+60<=len(b):
        n=b[i:i+16].decode().strip().rstrip('/'); s=int(b[i+48:i+58]); yield n,b[i+60:i+60+s]; i+=60+s+(s&1)
def tar(n,b):
    if n.endswith('.lzma') or n.endswith('.xz'): b=lzma.decompress(b)
    elif n.endswith('.gz'): b=gzip.decompress(b)
    elif n.endswith('.bz2'): b=bz2.decompress(b)
    return tarfile.open(fileobj=io.BytesIO(b))
seen={};tot=0;nf=0
for f in sorted(glob.glob(sys.argv[1]+'/*.deb')):
    parts=dict(ar(open(f,'rb').read())); c=d=None
    for n,b in parts.items():
        if n.startswith('control'): c=tar(n,b)
        if n.startswith('data'): d=tar(n,b)
    scr=[m.name for m in c if os.path.basename(m.name) in('preinst','postinst','prerm','postrm','extrainst_','triggers')]
    sp=[];mach=0;bad=[]
    for m in d:
        p=os.path.normpath('/'+m.name).replace('\\','/')
        if '..' in m.name.split('/'): bad.append(m.name)
        if m.isfile(): nf+=1; tot+=(m.size+4095)//4096*4096
        if m.isfile() and m.mode&0o6000: sp.append('%s %o %d:%d'%(p,m.mode,m.uid,m.gid))
        if not m.isdir():
            if p in seen: bad.append('twice '+p+' '+seen[p])
            seen[p]=os.path.basename(f)
        if m.isfile():
            h=d.extractfile(m).read(4)
            if h in(b'\xce\xfa\xed\xfe',b'\xca\xfe\xba\xbe'): mach+=1
    print(os.path.basename(f),'scripts',scr,'programs',mach,'setuid',sp,'odd',bad[:4])
    if 'cydia_1' in f or 'substrate' in f or 'firmware' in f:
        for m in c:
            if os.path.basename(m.name) in('preinst','postinst','extrainst_'):
                t=c.extractfile(m).read(); print('   ---',m.name,len(t),t[:900].decode('utf-8','replace') if t[:2]==b'#!' else t[:4])
print('files',nf,'space',tot)
tops={}
for p in seen: k='/'.join(p.split('/')[:3]); tops[k]=tops.get(k,0)+1
print(tops)
