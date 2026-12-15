#!/usr/bin/env python3
import os, pathlib, subprocess, sys, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    for test in ('test_ota_noise_record','test_ota_noise_task'):
        exe=pathlib.Path(tmp)/test
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie','-I'+str(root/'tests/sim/stubs'),'-pthread',str(root/'tests'/f'{test}.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
