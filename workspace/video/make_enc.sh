#!/bin/bash
# make_enc.sh: builds the encoder plugin and puts it on the phone while iOS runs
cd "$(dirname "$0")"; PY="../venv/Scripts/python.exe -I"; export PYTHONIOENCODING=utf-8 MSYS_NO_PATHCONV=1
$PY build_enc.py 2>&1 | tail -5; $PY check.py enc.elf | tail -2; $PY where.py enc.elf; cp where.json where_enc.json
$PY mkdylib.py enc.elf H264H4.videoencoder /System/Library/VideoEncoders/H264H4.videoencoder H264H4EncoderRegister
