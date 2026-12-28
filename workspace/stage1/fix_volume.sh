#!/bin/bash
# fix_volume.sh <name> check|write : checks the iOS volume on the phone (in TWRP) and corrects the map of used blocks and the counters. The old blocks stay in logs/patch/<name>.
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; A=${ADB:-adb}; S=/dev/block/mmcblk0p9; D=logs/patch/$1; P="venv/Scripts/python.exe -I"
die(){ echo "STOP: $1"; exit 1; }
s(){ timeout 60 "$A" shell "$1" </dev/null | tr -d '\r'; }
get(){ s "busybox dd if=$S bs=4096 skip=$1 count=$2 of=/tmp/p.bin 2>/dev/null"; "$A" pull /tmp/p.bin "$(cygpath -w "$3")" >/dev/null 2>&1; s 'rm /tmp/p.bin'; [ "$(stat -c %s "$3")" = $(($2 * 4096)) ] || die "read $1"; }
s 'busybox pidof recovery >/dev/null && [ ! -e /system/build.prop ] && echo TWRP' | grep -qx TWRP || die "not in TWRP"
s 'busybox mount' | grep -q mmcblk0p9 && die "system is mounted"
s 'cat /proc/partitions' | grep -qE ' 919552 mmcblk0p9$' || die "partition size"
[ -e $D ] && die "$D exists"; mkdir -p $D
load(){ get 0 1 $1/vh.bin; $P - $1/vh.bin <<'X' | tr -d '\r' > $1/ext.txt
import sys,struct
v=open(sys.argv[1],'rb').read()[1024:1536]; assert v[:2]==b'HX'
for n,o in(('map',112),('ext',192),('cat',272)):
    e=[struct.unpack('>2I',v[o+16+8*i:o+24+8*i]) for i in range(8)]; print(n,*['%d:%d'%x for x in e if x[1]])
X
  while read -r n rest <&3; do : > $1/$n.bin; for e in $rest; do get ${e%:*} ${e#*:} $1/x.bin; cat $1/x.bin >> $1/$n.bin; done; done 3< $1/ext.txt; rm $1/x.bin; }
load $D; $P stage1/fix_cat.py $D || die catalog; $P stage1/check_map.py $D/vh.bin $D/cat.bin $D/map.bin $D/ext.bin $D | tee $D/report.txt; grep -q 'NEW MAP' $D/report.txt || die report; grep -q TWICE $D/report.txt && die "blocks used twice"
$P stage1/check_cat.py $D | grep -vE '^COUNT|^tree|^seen|^leaves' && die "links"
[ "$2" = write ] || { echo "CHECK OK, nothing written"; exit 0; }
[ "$(cut -d' ' -f2- $D/ext.txt | wc -w)" = 3 ] || die "pieces"
put(){ W=$(md5sum < "$1" | cut -c1-32); "$A" push "$(cygpath -w "$1")" /tmp/w.bin >/dev/null 2>&1; [ "$(s 'busybox md5sum /tmp/w.bin' | cut -c1-32)" = $W ] || die copy; s "busybox dd if=/tmp/w.bin of=$S bs=4096 seek=$2 conv=notrunc 2>/dev/null; sync; echo 3 > /proc/sys/vm/drop_caches; rm /tmp/w.bin"; }
at(){ grep "^$1 " $D/ext.txt | cut -d' ' -f2 | cut -d: -f1; }
put $D/map_new.bin $(at map); put $D/cat_new.bin $(at cat); put $D/vh_new.bin 0
mkdir $D/after; load $D/after; cmp $D/after/map.bin $D/map_new.bin && cmp $D/after/cat.bin $D/cat_new.bin && cmp $D/after/vh.bin $D/vh_new.bin || die "written data differ"
$P stage1/check_map.py $D/after/vh.bin $D/after/cat.bin $D/after/map.bin $D/after/ext.bin | tail -3; $P stage1/check_cat.py $D/after; echo "VOLUME REPAIRED"
