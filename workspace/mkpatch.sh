#!/bin/bash
cd "$(dirname "$0")"; venv/Scripts/python.exe -I mkpatch.py | tr -d "\r"
