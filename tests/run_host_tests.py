import pathlib, subprocess, tempfile, os
root=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    for source in ('test.cpp', 'test_mdns.cpp', 'test_radio.cpp', 'test_control.cpp', 'test_immediate.cpp', 'test_survey.cpp', 'test_alpha2.cpp', 'test_alpha3.cpp', 'test_alpha4.cpp', 'test_alpha5.cpp', 'test_alpha6.cpp', 'test_alpha7.cpp', 'test_alpha8.cpp', 'test_alpha9.cpp'):
        exe=pathlib.Path(d)/(pathlib.Path(source).stem+('.exe' if os.name=='nt' else ''))
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2',str(root/source),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
