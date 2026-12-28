#!/bin/bash
# build.sh um|pg : builds one of the small tools into video/<name>.dylib
PY="../venv/Scripts/python.exe -I"
sed "s#../filecheck/fc.c#../sdtool/$1.c#; s#fc.elf#$1.elf#" filecheck/make.py > sdtool/make.py
mkdir -p video/obj_enc; venv/Scripts/python.exe sdtool/make.py | grep -v '^\s*$'; cd video; $PY check.py $1.elf && $PY where.py $1.elf && $PY mkdylib.py $1.elf $1.dylib /usr/lib/sc6820i_$1.dylib $1_name
