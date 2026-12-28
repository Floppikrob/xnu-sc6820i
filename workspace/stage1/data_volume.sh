#!/bin/bash
# data_volume.sh check|write : ERASES Android's data partition (userdata, p12) and puts an empty iOS volume there (logs/datavol, made by repo/tools/mkhfs.py).
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; A=${ADB:-adb}; S=/dev/block/mmcblk0p12; D=logs/datavol
die(){ echo "STOP: $1"; exit 1; }
s(){ timeout 100 "$A" shell "$1" </dev/null | tr -d '\r'; }
s 'busybox pidof recovery >/dev/null && [ ! -e /system/build.prop ] && echo TWRP' | grep -qx TWRP || die "not in TWRP"
s 'cat /proc/partitions' | grep -qE '^ *179 +12 +2568959 mmcblk0p12$' || die "partition size"
T=$(s 'ls -l /dev/block/platform/*/by-name/ 2>/dev/null | grep -i userdata'); echo "name: $T"
s 'dd if=/dev/block/mmcblk0 bs=512 skip=2 count=8 of=/tmp/gpt 2>/dev/null; true'; "$A" pull /tmp/gpt "$(cygpath -w $D/gpt)" >/dev/null 2>&1
venv/Scripts/python.exe -I -c "
import struct,sys
e=open(sys.argv[1],'rb').read()[11*128:12*128]; n=e[56:128].decode('utf-16-le').rstrip('\0'); a,b=struct.unpack('<2Q',e[32:48]); print('entry 12:',n,(b-a+1)//2,'KiB'); sys.exit(n!='userdata')" $D/gpt || die "partition 12 is not userdata"
[ "$(stat -c %s $D/data)" = 16879616 ] && [ "$(stat -c %s $D/data.end)" = 4096 ] || die "volume files"
[ "$1" = write ] || { echo "CHECK OK, nothing written"; exit 0; }
for i in 1 2 3 4; do s 'for m in /sdcard /data; do busybox umount $m 2>/dev/null; done; true'; s 'busybox mount' | grep -q mmcblk0p12 || break; sleep 1; done
s 'busybox mount' | grep mmcblk0p12 && die "the partition is in use, nothing written"
put(){ "$A" push "$(cygpath -w "$1")" /tmp/w.bin >/dev/null 2>&1; [ "$(s 'busybox md5sum /tmp/w.bin' | cut -c1-32)" = "$(md5sum < "$1" | cut -c1-32)" ] || die copy; N=$(($(stat -c %s "$1") / 4096))
  s "busybox dd if=/tmp/w.bin of=$S bs=4096 seek=$2 conv=notrunc 2>/dev/null; sync; echo 3 > /proc/sys/vm/drop_caches; rm /tmp/w.bin"
  [ "$(s "busybox dd if=$S bs=4096 skip=$2 count=$N 2>/dev/null | busybox md5sum" | cut -c1-32)" = "$(md5sum < "$1" | cut -c1-32)" ] || die "written data differ"; }
put $D/data 0
# The last block lies beyond 2 GB, where TWRP's dd cannot go.
"$A" push "$(cygpath -w wtest/at)" /tmp/at >/dev/null 2>&1; "$A" push "$(cygpath -w $D/data.end)" /tmp/e.bin >/dev/null 2>&1
[ "$(s 'busybox md5sum /tmp/e.bin' | cut -c1-32)" = "$(md5sum < $D/data.end | cut -c1-32)" ] || die copy
s "chmod 755 /tmp/at; /tmp/at w $S 642231 /tmp/e.bin; sync; echo 3 > /proc/sys/vm/drop_caches; /tmp/at r $S 642231 /tmp/e2.bin"
[ "$(s 'busybox md5sum /tmp/e2.bin' | cut -c1-32)" = "$(md5sum < $D/data.end | cut -c1-32)" ] || die "last block differs"
s 'rm /tmp/e.bin /tmp/e2.bin /tmp/at /tmp/w.bin 2>/dev/null'; echo "DATA VOLUME WRITTEN"
