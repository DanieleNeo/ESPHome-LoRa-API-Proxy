#!/usr/bin/env python3
"""Independent LZMA1 host interoperability and malformed-input tests."""
import os, pathlib, subprocess, sys, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/'test'
    flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,str(root/'tests/test_ota_lzma_fixed.cpp'),'-llzma','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
