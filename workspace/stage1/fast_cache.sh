#!/bin/bash
# fast_cache.sh check|write|undo : puts the pages of fast/patch.py into the shared cache on the phone's iOS volume (in TWRP), or the old ones back.
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; A=${ADB:-adb}; S=/dev/block/mmcblk0p9; P="venv/Scripts/python.exe -I"; D=logs/patch/fast_$(date +%H%M%S)
die(){ echo "STOP: $1"; exit 1; }
s(){ timeout 60 "$A" shell "$1" </dev/null | tr -d '\r'; }
get(){ s "busybox dd if=$S bs=4096 skip=$1 count=$2 of=/tmp/p.bin 2>/dev/null"; "$A" pull /tmp/p.bin "$(cygpath -w "$3")" >/dev/null 2>&1; s 'rm /tmp/p.bin'; [ "$(stat -c %s "$3")" = $(($2 * 4096)) ] || die "read $1"; }
s 'busybox pidof recovery >/dev/null && [ ! -e /system/build.prop ] && echo TWRP' | grep -qx TWRP || die "not in TWRP"
s 'busybox mount' | grep -q mmcblk0p9 && die "system is mounted"
s 'cat /proc/partitions' | grep -qE ' 919552 mmcblk0p9$' || die "partition size"
mkdir -p $D; get 0 1 $D/vh.bin; : > $D/cat.bin
for e in $($P -c "
import struct;v=open('$D/vh.bin','rb').read()[1024:1536];assert v[:2]==b'HX'
print(*['%d:%d'%x for x in [struct.unpack('>2I',v[288+8*i:296+8*i]) for i in range(8)] if x[1]])" | tr -d '\r'); do get ${e%:*} ${e#*:} $D/x.bin; cat $D/x.bin >> $D/cat.bin; done
$P - $D ${SET:-fast} <<'E' | tr -d '\r' > $D/plan.txt
import struct,sys,json
D=sys.argv[1]; cat=open(D+'/cat.bin','rb').read(); ns=struct.unpack('>H',cat[32:34])[0]; n=struct.unpack('>I',cat[24:28])[0]; hit=[]
while n:
    p=cat[n*ns:n*ns+ns]; fl,bl,kind,h,c=struct.unpack('>IIbBH',p[:12])
    for i in range(c):
        o=struct.unpack('>H',p[ns-2*i-2:ns-2*i])[0]; kl,par,nl=struct.unpack('>HIH',p[o:o+8]); r=p[o+2+kl:o+2+kl+248]
        if p[o+8:o+8+2*nl].decode('utf-16-be')=='dyld_shared_cache_armv7' and r[:2]==b'\0\2': hit.append(r)
    n=fl
assert len(hit)==1; f=hit[0][88:168]; size,_,blocks=struct.unpack('>QII',f[:16]); ext=[struct.unpack('>2I',f[16+8*i:24+8*i]) for i in range(8)]
assert size==240625750 and sum(x[1] for x in ext)==blocks,(size,blocks,ext)
for k,q in enumerate(json.load(open(sys.argv[2]+'/pages.json'))):
    w=q
    for a,l in ext:
        if w<l: print(k,a+w); break
        w-=l
E
N=$($P -c "import json;print(len(json.load(open('${SET:-fast}/pages.json'))))" | tr -d '\r'); [ "$(wc -l < $D/plan.txt)" = $N ] || die plan
F=old; T=bin; [ "$1" = undo ] && { F=bin; T=old; }
while read -r k b <&3; do for x in old bin; do dd if=${SET:-fast}/pages.$x bs=4096 skip=$k count=1 of=$D/$k.$x 2>/dev/null; done
  get $b 1 $D/$k.now; if cmp -s $D/$k.now $D/$k.$T; then echo "page $k at $b: already so"; else cmp -s $D/$k.now $D/$k.$F && echo "page $k at $b: as expected" || cp $D/$k.now $D/$k.other; fi; done 3< $D/plan.txt
ls $D/*.other >/dev/null 2>&1 && die "other contents on the phone"
[ "$1" = check ] && { echo "CHECK OK, nothing written"; exit 0; }
while read -r k b <&3; do W=$(md5sum < $D/$k.$T | cut -c1-32); "$A" push "$(cygpath -w $D/$k.$T)" /tmp/w.bin >/dev/null 2>&1; [ "$(s 'busybox md5sum /tmp/w.bin' | cut -c1-32)" = $W ] || die copy
  s "busybox dd if=/tmp/w.bin of=$S bs=4096 seek=$b conv=notrunc 2>/dev/null; sync; echo 3 > /proc/sys/vm/drop_caches; rm /tmp/w.bin"; get $b 1 $D/$k.back; cmp $D/$k.back $D/$k.$T || die "written data differ"; done 3< $D/plan.txt
echo "CACHE PAGES WRITTEN"
