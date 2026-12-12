from pathlib import Path
import subprocess, tempfile, os
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'survey_driver'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-I'+str(root/'tests/survey_stubs'),'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_survey_driver.cpp'),str(root/'components/lora_survey/lora_survey.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
