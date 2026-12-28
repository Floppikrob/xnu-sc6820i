#!/bin/bash
# setup.sh : makes the working folder around a clone of this repository.
#   mkdir star && cd star && git clone https://github.com/<you>/xnu-sc6820i repo && bash repo/workspace/setup.sh
# The scripts expect this layout and Windows with Git Bash (they use cygpath and venv/Scripts). Nothing that exists is overwritten.
set -e
cd "$(dirname "$0")/../.."
[ -f repo/workspace/setup.sh ] || { echo "STOP: the clone has to be called repo"; exit 1; }
cp -rn repo/workspace/. . 2>/dev/null || true; rm -f setup.sh
mkdir -p loader kernel backup ios6/ota ios6/files logs/phone logs/datavol packages/debs video/obj xnu
cp -n repo/loader/* loader/ 2>/dev/null || true; cp -n repo/kernel/* kernel/ 2>/dev/null || true
PY=${PYTHON:-python}; "$PY" --version 2>/dev/null | grep -q "^Python 3" || { echo "STOP: Python 3 not found, set PYTHON=<path to python.exe>"; exit 1; }
[ -x venv/Scripts/python.exe ] || "$PY" -m venv venv
venv/Scripts/python.exe -m pip install -q ziglang==0.17.1 capstone keystone-engine
# the empty data volume, of the size of this phone's userdata partition
[ -s logs/datavol/data ] || venv/Scripts/python.exe -c "import sys; sys.path.insert(0, 'repo/tools'); import mkhfs; mkhfs.Volume('iOS Data', blocks=642232, nodes=2048, mark=b'StarData').write('logs/datavol/data')"
# a tiny program for TWRP: its dd cannot reach beyond 2 GB
[ -s wtest/at ] || venv/Scripts/python.exe -m ziglang cc -target arm-linux-musleabi -mcpu=cortex_a5 -static -O1 -o wtest/at wtest/at.c
echo "READY in $PWD"
