#!/bin/bash
# swap_system.sh check|ios|android : puts iOS, or the saved Android, into system (p9) and KERNEL (p5). Runs in TWRP.
# Touches nothing else: no boot loader, EFS, modem, RECOVERY or userdata (one temporary file in /data).
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."
A=${ADB:-adb}; K=/dev/block/mmcblk0p5; S=/dev/block/mmcblk0p9; T=/data/local/tmp/swap.gz; TK=/data/local/tmp/swapk.img
md(){ md5sum < "$1" | cut -c1-32; }; for f in kernel system recovery; do [ -s backup/$f.img ] || { echo "STOP: backup/$f.img is missing"; exit 1; }; done
AK=$(md backup/kernel.img); AS=$(md backup/system.img); AR=$(md backup/recovery.img)     # your own copies, taken from this very phone
IK=00000000000000000000000000000000; IS=00000000000000000000000000000000; SB=229888      # 4096-byte blocks in p9
log_first(){ echo $((($(stat -c %s ios6/ios_system.img) / 512 + 64 + 8191) / 8192 * 8192)); }
s(){ timeout ${2:-60} "$A" shell "$1" </dev/null | tr -d '\r'; }
die(){ echo "STOP: $1"; exit 1; }
sum(){ s "busybox md5sum $1" 300 | cut -c1-32; }
part(){ s "busybox dd if=$1 bs=4096 count=$2 2>/dev/null | busybox md5sum" 400 | cut -c1-32; }
local_sum(){ [ "$(md5sum < "$1" | cut -c1-32)" = "$2" ] || die "wrong file $1"; }
local_sum backup/kernel.img $AK; local_sum backup/system.img $AS; local_sum backup/recovery.img $AR; local_sum loader/ios_kernel.img $IK
[ "$(gzip -dc ios6/ios_system.img.gz | md5sum | cut -c1-32)" = $IS ] || die "ios_system.img.gz"
[ "$(gzip -dc backup/system.img.gz | md5sum | cut -c1-32)" = $AS ] || die "system.img.gz"
echo "files on the laptop: ok"
MODE=$("$A" devices | tr -d '\r' | awk 'NR>1 && NF==2 {print $2}'); case "$MODE" in device|recovery) ;; *) die "need exactly one phone, got '$MODE'";; esac
s 'id' | grep -q 'uid=0' || die root
s '[ -x /sbin/recovery ] && busybox pidof recovery >/dev/null && [ ! -e /system/build.prop ] && echo TWRP' | grep -qx TWRP && MODE=recovery
P=$(s 'cat /proc/partitions'); for l in '10240 mmcblk0p5' '10240 mmcblk0p6' '919552 mmcblk0p9' '3817472 mmcblk0'; do echo "$P" | grep -qE " $l\$" || die "partition size $l"; done
[ "$(sum /dev/block/mmcblk0p6)" = $AR ] || die "RECOVERY is not the saved TWRP"
B=$(s 'cat /sys/class/power_supply/battery/capacity'); echo "phone in mode '$MODE', battery $B%, TWRP in RECOVERY: ok"; [ "$B" -ge 50 ] || die "battery low"
CK=$(sum $K); echo "KERNEL now: $CK"; case $CK in $AK|$IK) ;; *) echo "note: KERNEL holds neither image";; esac
[ "$1" = check ] && { echo "CHECK OK, nothing written"; exit 0; }
[ "$MODE" = recovery ] || die "start TWRP first"
case $1 in ios) GZ=ios6/ios_system.img.gz; WS=$IS; WK=$IK; FK=loader/ios_kernel.img; N=$(($(stat -c %s ios6/ios_system.img) / 4096)); [ "$CK" = $AK ] && [ "$(sum $S)" != $AS ] && [ "$2" != again ] && die "system differs from its copy on the laptop";;
  android) GZ=backup/system.img.gz; WS=$AS; WK=$AK; FK=backup/kernel.img; N=$SB;; *) die "check, ios or android";; esac
[ $N -le $SB ] || die "too large"
s 'busybox umount /system 2>/dev/null; busybox mount | busybox grep " /data "' | grep -q mmcblk0p12 || die "/data is not mounted"
s 'busybox mount' | grep -q mmcblk0p9 && die "system is still mounted"
s 'mkdir -p /data/local/tmp'; "$A" push "$(cygpath -w $GZ)" $T 2>&1 | tail -1; "$A" push "$(cygpath -w $FK)" $TK 2>&1 | tail -1
[ "$(s "busybox gunzip -c $T | busybox md5sum" 400 | cut -c1-32)" = $WS ] && [ "$(sum $TK)" = $WK ] || { s "rm $T $TK"; die "copy to the phone, nothing written"; }
echo "writing system..."; s "busybox gunzip -c $T | busybox dd of=$S bs=4096 2>&1; sync; echo 3 > /proc/sys/vm/drop_caches" 580
[ "$(part $S $N)" = $WS ] || die "system does not match after writing; KERNEL untouched, TWRP still works"
echo "system: verified"
echo "writing KERNEL..."; s "busybox dd if=$TK of=$K bs=4096 2>&1; sync; echo 3 > /proc/sys/vm/drop_caches"
[ "$(sum $K)" = $WK ] || die "KERNEL does not match after writing; TWRP still works"
if [ $1 = ios ]; then      # empty the log places behind the volume: the next start then ends in TWRP by itself
  F=$(log_first); [ $F -gt $((N * 8)) ] && [ $((F + 8 * 8192)) -le 1839104 ] || die "log area"
  for i in 0 1 2 3 4 5 6 7; do s "busybox dd if=/dev/zero of=$S bs=512 count=1 seek=$((F + i * 8192)) conv=notrunc 2>/dev/null"; done; s sync; echo "log places emptied"
fi
s "rm $T $TK; sync"; echo "ALL VERIFIED OK"
