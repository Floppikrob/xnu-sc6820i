#!/bin/bash
# when_ready.sh <n>: waits for the running build; only with every check passed makes both images, writes them and runs them
cd "$(dirname "$0")/.."
for i in $(seq 1 500); do grep -q "BUILD ENDED" logs/cycle.out && break; sleep 3; done
ID=$(grep -oE 'kernel from run [0-9]+' logs/cycle.out | grep -oE '[0-9]+$'); [ -n "$ID" ] || { echo "STOP: no kernel"; exit 1; }
for w in 'ALL CHECKS PASSED' 'ALL WRITE CHECKS PASSED' 'ALL LAUNCHD CHECKS PASSED' 'DISK OK' 'FSCK OK' 'PROCESS 1 WAS HANDED OVER'; do grep -q "$w" logs/lastsim.txt || { echo "STOP: missing $w"; exit 1; }; done
grep -qE '^ *FAILED|SOME .*FAILED|panic' logs/lastsim.txt && { echo "STOP: a check failed"; exit 1; }
grep -q "$ID" logs/lastsim.txt || echo "note: the simulation does not name build $ID"
echo "SIMULATION OK $ID"; bash stage1/build_images.sh $ID && bash stage1/run_phone.sh $1
