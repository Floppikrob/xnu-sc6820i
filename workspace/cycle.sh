#!/bin/bash
# $1 message, $2 sim seconds: build kernel in the cloud, take it, simulate it
cd "$(dirname "$0")"
bash mkpatch.sh | tail -1 | grep -q "patch ok" || { echo "PATCH FAILED"; exit 1; }
bash run_build.sh "$1" > logs/last.txt 2>&1
RID=$(grep -oE '^run [0-9]+' logs/last.txt | cut -d' ' -f2)
if ! grep -q '^completed success' logs/last.txt; then grep -vE 'mach_kernelrpc|\[36' logs/last.txt | head -40; exit 1; fi
cp logs/$RID/build-log/xnu-src/BUILD/obj/RELEASE_ARM_SC6820I/mach_kernel{,.sys} kernel/; cp logs/$RID/build-log/rootfs.img kernel/; echo "kernel from run $RID"
bash run_sim.sh "Simulate the kernel of run $RID" $RID ${2:-20} ${3:-0} > logs/lastsim.txt 2>&1
sed -n '/sim payload/,/QEMU 8/p;/---- screen/,/^      1 Inv/p' logs/lastsim.txt | cut -c1-240 | head -190
