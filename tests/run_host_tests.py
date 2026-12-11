import pathlib, subprocess, tempfile, os
root=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/('test.exe' if os.name=='nt' else 'test')
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-O2',str(root/'test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
