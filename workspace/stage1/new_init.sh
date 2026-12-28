#!/bin/bash
# new_init.sh <build id> check|write : puts our own first program from a build into the iOS volume on the phone (in TWRP) and leaves everything else there as it is.
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; A=${ADB:-adb}; S=/dev/block/mmcblk0p9; P="venv/Scripts/python.exe -I stage1/patch_file.py"
die(){ echo "STOP: $1"; exit 1; }
s(){ timeout 60 "$A" shell "$1" </dev/null | tr -d '\r'; }
get(){ s "busybox dd if=$S bs=4096 skip=$1 count=$2 of=/tmp/p.bin 2>/dev/null"; "$A" pull /tmp/p.bin "$(cygpath -w "$3")" >/dev/null 2>&1; s 'rm /tmp/p.bin'; [ "$(stat -c %s "$3")" = $(($2 * 4096)) ] || die "read $1"; }
s 'busybox pidof recovery >/dev/null && [ ! -e /system/build.prop ] && echo TWRP' | grep -qx TWRP || die "not in TWRP"
s 'busybox mount' | grep -q mmcblk0p9 && die "system is mounted"
s 'cat /proc/partitions' | grep -qE ' 919552 mmcblk0p9$' || die "partition size"
D=logs/patch/$1; rm -rf $D; mkdir -p $D; get 0 1 $D/vh.bin; $P head $D/vh.bin | tee $D/head.txt; grep -q '^EXT' $D/head.txt || die header
: > $D/cat.bin; for e in $(grep '^EXT' $D/head.txt | cut -d' ' -f2- | tr -d '\r'); do get ${e%:*} ${e#*:} $D/x.bin; cat $D/x.bin >> $D/cat.bin; done; rm $D/x.bin
$P make $D/vh.bin $D/cat.bin "${INIT:-logs/$1/build-log/testroot/sbin/launchd}" $D > $D/make.txt 2>&1; cat $D/make.txt; grep -q '^CATALOG GOOD' $D/make.txt || die "catalog"; read -r _ _ DB DN < <(grep '^WRITE data' $D/make.txt | tr -d '\r'); read -r _ _ NB _ < <(grep '^WRITE node' $D/make.txt | tr -d '\r'); [ -n "$NB" ] && [ -n "$DB" ] || die "plan"
get $DB $DN $D/data_old.bin; get $NB 1 $D/n.bin; cmp $D/n.bin $D/node_old.bin || die "node"
grep -q '^MOVED' $D/make.txt || [ "$(head -c 4 $D/data_old.bin | od -An -tx1 | tr -d ' ')" = cefaedfe ] || die "that is no program"
[ "$2" = write ] || { echo "CHECK OK, nothing written"; exit 0; }
put(){ "$A" push "$(cygpath -w "$1")" /tmp/w.bin >/dev/null 2>&1; [ "$(s 'busybox md5sum /tmp/w.bin' | cut -c1-32)" = "$(md5sum < "$1" | cut -c1-32)" ] || die "copy"
  s "busybox dd if=/tmp/w.bin of=$S bs=4096 seek=$2 conv=notrunc 2>/dev/null; sync; echo 3 > /proc/sys/vm/drop_caches; rm /tmp/w.bin"; get $2 $3 $D/back.bin; cmp $D/back.bin "$1" || die "written data differ"; }
put $D/data.bin $DB $DN; put $D/node.bin $NB 1; echo "FIRST PROGRAM REPLACED"
if grep -q '^MOVED' $D/make.txt; then bash stage1/fix_volume.sh after$1 write | tail -7; fi    # the map learns the new place
