#!/bin/bash
# run_phone.sh <n>: keeps the old logs as run<n>, writes both images, starts the phone, waits for TWRP, fetches the log
cd "$(dirname "$0")/.."; A=${ADB:-adb}
[ -d logs/phone/run$1 ] && { echo "run$1 exists"; exit 1; }
mkdir -p logs/phone/run$1; mv logs/phone/start*.txt logs/phone/run$1/ 2>/dev/null
bash stage1/swap_system.sh ios > logs/swap.txt 2>&1; tail -2 logs/swap.txt; grep -q 'ALL VERIFIED OK' logs/swap.txt || { echo "STOP: not written"; exit 1; }
$A reboot; echo "restarted $(date +%T)"; sleep 25
for i in $(seq 1 1200); do if $A devices | tr -d '\r' | grep -qE '(device|recovery)$'; then echo "phone is back $(date +%T)"; sleep 10; bash stage1/get_log.sh | grep '===='; echo "RUN FINISHED"; exit; fi; sleep 3; done; echo "phone did not come back by $(date +%T)"
