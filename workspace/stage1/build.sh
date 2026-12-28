#!/bin/bash
# build.sh "<msg>": cloud build and simulation without a time limit of its own; run in the background, output in logs/cycle.out
cd "$(dirname "$0")/.."; bash cycle.sh "$1" 60 2 > logs/cycle.out 2>&1; tail -1 logs/lastsim.txt > /dev/null; echo "BUILD ENDED" >> logs/cycle.out
