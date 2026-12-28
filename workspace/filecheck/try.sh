#!/bin/bash
# builds the file check, puts it on the phone and runs it there: try.sh [directory on the phone]
export PYTHONIOENCODING=utf-8 MSYS_NO_PATHCONV=1; PY="../venv/Scripts/python.exe -I"; P="timeout 110 venv/Scripts/python.exe repo/tools/phone.py"
mkdir -p video/obj_enc; venv/Scripts/python.exe filecheck/make.py | grep -v '^$'; cd video; $PY check.py fc.elf && $PY where.py fc.elf && $PY mkdylib.py fc.elf fc.dylib /private/var/tmp/fc.dylib fc_name; cd ..
$P put video/fc.dylib /private/var/tmp/fc.dylib </dev/null | tail -1
$P sh "cd /private/var/tmp; for d in ${1:-/private/var/tmp}; do FCDIR=\$d DYLD_INSERT_LIBRARIES=/private/var/tmp/fc.dylib /bin/date 2>&1; done" </dev/null
