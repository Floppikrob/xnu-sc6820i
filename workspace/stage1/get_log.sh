#!/bin/bash
# Reads our kernel's logs from the phone (in TWRP). Writes nothing on the phone. Output: logs/phone/startN.txt
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; A=${ADB:-adb}
F=$((($(stat -c %s ios6/ios_system.img) / 512 + 64 + 8191) / 8192 * 8192)); mkdir -p logs/phone
: > logs/phone/area.bin
S=$(stat -c %s logs/phone/area.bin); if [ $S != 33554432 ]; then echo "exec-out gave $S bytes, going through /tmp"
  "$A" shell "dd if=/dev/block/mmcblk0p9 of=/tmp/area.bin bs=4096 skip=$((F / 8)) count=8192" | tail -1; "$A" pull /tmp/area.bin logs/phone/area.bin | tail -1; "$A" shell rm /tmp/area.bin; fi
venv/Scripts/python.exe -I repo/tools/readlog.py logs/phone/area.bin 0 logs/phone; ls -la logs/phone
