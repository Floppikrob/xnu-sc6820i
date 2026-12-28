# make.py <debs> <our first program (copied)> <out program> : packages laid out as dpkg would leave them
import sys,os,glob,re,shutil,tarfile,io
H=os.path.dirname(os.path.abspath(__file__)); exec(open(os.path.join(H,'look.py')).read().split('seen={}')[0])
sys.path.insert(0,os.path.join(H,'..','repo','tools')); import pack
debs,prog,out=sys.argv[1:4]
KEEP={'/sbin/'+x for x in('fsck','fsck_hfs','fstyp','fstyp_hfs','mount','mount_hfs','newfs_hfs')}|{'/usr/sbin/nvram'}   # firmware-sbin: Apple's own stay
E={};order=[];status=[];ALT=[]
def real(p):                                   # iOS keeps these behind links
    for a in('/etc','/var','/tmp'):
        if p==a or p.startswith(a+'/'): return '/private'+p
    return p
def put(kind,p,mode,u,g,d=b''):
    p=real(p)
    if kind==1 and p in('/','/private/etc','/private/var','/private/tmp'): return
    if p in E:
        if E[p][0]==1 and kind==1: return
        raise SystemExit('twice '+p)
    E[p]=(kind,p,mode,u,g,d); order.append(p)
for f in sorted(glob.glob(debs+'/*.deb')):
    ctl=data=None
    for n,b in ar(open(f,'rb').read()):
        if n.startswith('control'): ctl=tar(n,b)
        if n.startswith('data'): data=tar(n,b)
    C={os.path.basename(m.name):(m,ctl.extractfile(m).read()) for m in ctl if m.isfile()}
    c=C['control'][1].decode('utf-8').strip('\n').split('\n'); name=re.search(r'^Package: (\S+)',C['control'][1].decode(),re.M)[1]
    lst=['/.']
    for m in data:
        p='/'+m.name.lstrip('./').rstrip('/')
        if p=='/': continue
        assert '..' not in p.split('/'); lst.append(p); mode=m.mode&0o7777
        if p in KEEP: continue
        if m.isdir(): put(1,p,mode,m.uid,m.gid)
        elif m.issym(): put(3,p,0o755,m.uid,m.gid,m.linkname.encode())
        elif m.islnk():
            q=data.getmember(m.linkname) if m.linkname in data.getnames() else None; assert q and q.isfile(),(f,p)
            put(2,p,mode,m.uid,m.gid,data.extractfile(q).read())
        else: assert m.isfile(),(f,p); put(2,p,mode,m.uid,m.gid,data.extractfile(m).read())
    con=[]
    if 'conffiles' in C:
        import hashlib
        for x in C['conffiles'][1].decode().split(): con.append(' %s %s'%(x,hashlib.md5(E[real(x)][5]).hexdigest()))
    status.append('\n'.join([c[0],'Status: install ok installed']+c[1:]+(['Conffiles:']+con if con else []))+'\n')
    D='/private/var/lib/dpkg/info/'+name
    ALT.append((2,D+'.list',0o644,'\n'.join(lst)+'\n'))
    for k,(m,b) in C.items():
        if k!='control': ALT.append((2,D+'.'+k,0o755 if k in('preinst','postinst','prerm','postrm','extrainst_') else 0o644,b))
for k,p,mode,d in ALT: put(k,p,mode,0,0,d if isinstance(d,bytes) else d.encode())
# What iOS itself stands for; Cydia's own start-up script writes the full set later.
status.append('Package: firmware\nEssential: yes\nStatus: install ok installed\nPriority: required\nSection: System\nInstalled-Size: 0\nArchitecture: iphoneos-arm\nVersion: 6.1.6\nDescription: almost impressive Apple frameworks\nMaintainer: Jay Freeman (saurik) <saurik@saurik.com>\nTag: role::cydia\nName: iOS Firmware\n')
L='/private/var/lib/dpkg/'
put(2,L+'info/firmware.list',0o644,0,0,b'/.\n'); put(2,L+'status',0o644,0,0,'\n'.join(status).encode()); put(2,L+'available',0o644,0,0)
put(2,'/.cydia_no_stash',0o644,0,0)            # the apps stay where they are
# SpringBoard finds the new app when it has to make its list anew.
E['r1']=(4,'/private/var/mobile/Library/Caches/com.apple.mobile.installation.plist',0,0,0,b''); order.append('r1')
# Services of iOS that were left out so far: the keyboard's above all.
import zipfile,plistlib
Z=zipfile.ZipFile(os.path.join(H,'..','ios6','ota','ios616_3gs.zip')); PRE='AssetData/payload/replace/'; names=set(Z.namelist())
for j in('TextInput.kbd','mobilecheckpoint.checkpointd','appsupport.cplogd','sandboxd','networkd','networkd_privileged','WebBookmarks.webbookmarksd','AddressBook',
         'FileCoordination','search.appindexer','searchd','syncdefaultsd','recentsd','itunesstored','aggregated.dbservice'):
    q='System/Library/LaunchDaemons/com.apple.%s.plist'%j; b=Z.read(PRE+q); d=plistlib.loads(b)
    exe=(d.get('Program') or d['ProgramArguments'][0]).lstrip('/'); print('service',j,'ok' if PRE+exe in names else 'NOT IN THE UPDATE', 'disabled' if d.get('Disabled') else '', d if j=='TextInput.kbd' else '')
    put(2,'/'+q,0o644,0,0,b)
for p in list(E):                              # every folder is there before what lies in it
    if p[0]!='/': continue
    q=os.path.dirname(p)
    while q not in('/',''):
        if q not in E: E[q]=(1,q,0o755,0,0,b''); order.append(q)
        q=os.path.dirname(q)
order.sort(key=lambda p:(E[p][0]!=1,E[p][0]==4,p))
shutil.copyfile(prog,out); pack.write(out,[E[p] for p in order],616)
print(len(order),'entries,',sum(E[p][0]==2 for p in order),'files,',os.path.getsize(out),'bytes'); print('folders made if missing:',[p for p in order if E[p][0]==1 and p.count('/')<3])
open(os.path.join(H,'paths.txt'),'w').write('\n'.join('%d %s'%(E[p][0],E[p][1]) for p in order))
