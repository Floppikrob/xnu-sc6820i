#!/bin/bash
# $1 message, $2 build run id, $3 seconds
cd "$(dirname "$0")"; cp loader/{start.S,main.c,link.ld,build.py,font.h} repo/loader/; cp kernel/kdis.py repo/kernel/; cd repo; R="-R ${GH_REPO:?set GH_REPO to your fork, for example name/xnu-sc6820i}"
git add -A; git add -f loader/font.h; git diff --cached --quiet || git commit -q -m "$1"
git -c credential.helper= -c credential.helper='!gh auth git-credential' push -q || exit 1
ID=$(gh workflow run sim.yml $R -f run=$2 -f seconds=${3:-20} -f raw=${4:-0} | grep -oE '[0-9]+$'); echo "sim $ID"
for i in $(seq 1 120); do S=$(gh run view $ID $R --json status,conclusion -q '.status+" "+(.conclusion//"")'); case "$S" in completed*) break;; esac; sleep 3; done
echo "$S"; mkdir -p ../logs/sim$ID; gh run download $ID $R -D ../logs/sim$ID 2>/dev/null
gh run view $ID $R --log | grep -E '	(Simulate|Tools)	' | cut -f3- | cut -c30-240 | grep -v '##\[\|\[36'
