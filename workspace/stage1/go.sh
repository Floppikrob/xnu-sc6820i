#!/bin/bash
# go.sh <build id> <n>: simulate once more, make images, and only with every check passed write and run on the phone
cd "$(dirname "$0")/.."
bash run_sim.sh "Simulate the kernel of run $1, whole log" $1 60 2 > logs/lastsim.txt 2>&1
for w in 'ALL CHECKS PASSED' 'ALL WRITE CHECKS PASSED' 'ALL LAUNCHD CHECKS PASSED' 'DISK OK' 'FSCK OK' 'PROCESS 1 WAS HANDED OVER'; do grep -q "$w" logs/lastsim.txt || { echo "STOP: missing $w"; exit 1; }; done
grep -qE '^ *FAILED|SOME .*FAILED|panic' logs/lastsim.txt && { echo "STOP: a check failed"; exit 1; }
echo "SIMULATION OK"; bash stage1/build_images.sh $1 && bash stage1/run_phone.sh $2
