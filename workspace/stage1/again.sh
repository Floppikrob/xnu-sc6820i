#!/bin/bash
# again.sh <n> [build id]: starts the iOS that is on the phone once more, without writing the volume again; with a build id, writes that kernel to KERNEL first. Only the log places behind it are emptied.
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; A=${ADB:-adb}; S=/dev/block/mmcblk0p9
die(){ echo "STOP: $1"; exit 1; }
s(){ timeout 60 "$A" shell "$1" </dev/null | tr -d '\r'; }
[ -d logs/phone/run$1 ] && die "run$1 exists"
s 'busybox pidof recovery >/dev/null && [ ! -e /system/build.prop ] && echo TWRP' | grep -qx TWRP || die "not in TWRP"
s 'busybox mount' | grep -q mmcblk0p9 && die "system is mounted"
s 'cat /proc/partitions' | grep -qE ' 919552 mmcblk0p9$' || die "partition size"
if [ -n "$2" ]; then
  cmp kernel/mach_kernel.sys logs/$2/build-log/xnu-src/BUILD/obj/RELEASE_ARM_SC6820I/mach_kernel.sys || die "kernel is not from build $2"
  (cd loader; ../venv/Scripts/python.exe -I build.py | tail -1) && cp loader/recovery_xnu.img loader/ios_kernel.img || die "loader"
  [ "$(stat -c %s loader/ios_kernel.img)" = 10485760 ] || die "kernel image size"
  s 'cat /proc/partitions' | grep -qE ' 10240 mmcblk0p5$' || die "KERNEL partition size"
  [ "$(s 'busybox md5sum /dev/block/mmcblk0p6' | cut -c1-32)" = "$(md5sum < backup/recovery.img | cut -c1-32)" ] || die "RECOVERY is not the saved TWRP"
  W=$(md5sum < loader/ios_kernel.img | cut -c1-32); "$A" push "$(cygpath -w loader/ios_kernel.img)" /tmp/k.img 2>&1 | tail -1
  [ "$(s 'busybox md5sum /tmp/k.img' | cut -c1-32)" = $W ] || die "copy to the phone, nothing written"
  s 'busybox dd if=/tmp/k.img of=/dev/block/mmcblk0p5 bs=4096 2>&1; sync; echo 3 > /proc/sys/vm/drop_caches; rm /tmp/k.img'
fi
[ "$(s 'busybox md5sum /dev/block/mmcblk0p5' | cut -c1-32)" = "$(md5sum < loader/ios_kernel.img | cut -c1-32)" ] || die "another kernel"
V=$(($(stat -c %s ios6/ios_system.img) / 512)); F=$(((V + 64 + 8191) / 8192 * 8192)); [ $F -gt $V ] && [ $((F + 8 * 8192)) -le 1839104 ] || die "log area"
mkdir -p logs/phone/run$1; mv logs/phone/start*.txt logs/phone/pic*.png logs/phone/run$1/ 2>/dev/null
for i in 0 1 2 3 4 5 6 7; do s "busybox dd if=/dev/zero of=$S bs=512 count=1 seek=$((F + i * 8192)) conv=notrunc 2>/dev/null"; done
# MALI=1: a short start that only tries the graphics processor and comes back
[ -n "$MALI" ] && s "printf STARMALI > /tmp/m; busybox dd if=/tmp/m of=$S bs=512 count=1 seek=$((F + 7 * 8192)) conv=notrunc,sync 2>/dev/null; rm /tmp/m"
s sync
# TWRP starts the phone's clock at 2013 again each time
T=$(date +%s); s "busybox date -u -s @$T >/dev/null; busybox hwclock -u -w -f /dev/rtc0" 2>/dev/null | grep -v tzdata; N=$(s 'cat /sys/class/rtc/rtc0/since_epoch'); echo "clock off by $((N - $(date +%s))) s"
$A reboot; echo "restarted $(date +%T)"; sleep 25
for i in $(seq 1 2900); do if $A devices | tr -d '\r' | grep -qE '(device|recovery)$'; then echo "phone is back $(date +%T)"; sleep 10; bash stage1/get_log.sh | grep '===='; echo "RUN FINISHED"; exit; fi; sleep 3; done; echo "phone did not come back by $(date +%T)"
