"""Compile identical benchmark against two repository roots; output CSV for each.
Usage: python tests/benchmark_memory.py /path/to/alpha14 /path/to/alpha15
Host allocator accounting is requested bytes only; not ESP32 heap/flash.
"""
import argparse
import os
import pathlib
import subprocess
import tempfile
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('roots',nargs='+',type=pathlib.Path)
args=p.parse_args()
source=pathlib.Path(__file__).with_name('benchmark_memory.cpp').resolve()
with tempfile.TemporaryDirectory() as d:
    for i,root in enumerate(args.roots):
        exe=pathlib.Path(d)/f'bench{i}'
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-O2','-Wall','-Wextra','-Wno-mismatched-new-delete','-I'+str(root.resolve()),str(source),'-o',str(exe)],check=True)
        print(f'--- {root} ---',flush=True)
        subprocess.run([str(exe)],check=True)
