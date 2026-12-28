#!/bin/bash
# next_kernel.sh <old n> <new n> "<msg>": once run <old n> has started, builds the current source; after that run ended and with every check passed, writes only the kernel and runs it
cd "$(dirname "$0")/.."
for i in $(seq 1 1500); do grep -qE "restarted|STOP" logs/go$1.out && break; sleep 3; done
grep -q "restarted" logs/go$1.out || { echo "STOP: run $1 did not start"; exit 1; }
cp logs/lastsim.txt logs/sim_run$1.txt; bash stage1/build.sh "$3"
ID=$(grep -oE 'kernel from run [0-9]+' logs/cycle.out | grep -oE '[0-9]+$'); [ -n "$ID" ] || { echo "STOP: no kernel"; exit 1; }
for w in 'ALL CHECKS PASSED' 'ALL WRITE CHECKS PASSED' 'ALL LAUNCHD CHECKS PASSED' 'DISK OK' 'FSCK OK' 'PROCESS 1 WAS HANDED OVER'; do grep -q "$w" logs/lastsim.txt || { echo "STOP: missing $w"; exit 1; }; done
grep -qE '^ *FAILED|SOME .*FAILED|panic' logs/lastsim.txt && { echo "STOP: a check failed"; exit 1; }
echo "SIMULATION OK $ID"
for i in $(seq 1 1500); do grep -qE "RUN FINISHED|did not come back" logs/go$1.out && break; sleep 3; done
grep -q "RUN FINISHED" logs/go$1.out || { echo "STOP: run $1 did not end"; exit 1; }
mkdir -p logs/phone/run$1-log; cp logs/phone/start*.txt logs/phone/pic*.png logs/phone/run$1-log/ 2>/dev/null
bash stage1/again.sh $2 $ID
