#!/bin/bash
# build_images.sh <build id>: kernel image and iOS volume from one cloud build, checked; writes nothing to the phone
set -e; cd "$(dirname "$0")/.."; R=$1
cmp kernel/mach_kernel.sys logs/$R/build-log/xnu-src/BUILD/obj/RELEASE_ARM_SC6820I/mach_kernel.sys; echo "kernel is from build $R"
(cd loader; ../venv/Scripts/python.exe -I build.py | tail -1); cp loader/recovery_xnu.img loader/ios_kernel.img
venv/Scripts/python.exe -I ios6/mkios.py logs/$R/build-log/testroot/sbin/launchd 170 ios_system.img
PYTHONIOENCODING=utf-8 venv/Scripts/python.exe -I ios6/check_volume.py ios6/ios_system.img > logs/volume.txt; grep -E 'same|VOLUME' logs/volume.txt; grep -q 'VOLUME OK' logs/volume.txt
gzip -1 -c ios6/ios_system.img > ios6/ios_system.img.gz
IK=$(md5sum < loader/ios_kernel.img | cut -c1-32); IS=$(md5sum < ios6/ios_system.img | cut -c1-32)
sed -i "s/^IK=[0-9a-f]*; IS=[0-9a-f]*;/IK=$IK; IS=$IS;/" stage1/swap_system.sh; echo "IMAGES READY kernel $IK volume $IS"
