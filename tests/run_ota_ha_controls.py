from pathlib import Path
import os,subprocess,tempfile,sys
root=Path(__file__).resolve().parents[1]
subprocess.run([sys.executable,str(root/'tests/test_ota_ha_controls.py')],check=True)
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'esphome/components';p.mkdir(parents=True)
    for component in ('lora_api_wire','lora_api_gateway'):
        (p/component).symlink_to(root/'components'/component,target_is_directory=True)
    args=[os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-I'+str(root/'tests/sim/stubs'),'-I'+d]
    subprocess.run(args+['-fsyntax-only',str(root/'tests/test_ota_ha_controls.cpp')],check=True)
    flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
    subprocess.run(args+flags+[str(root/'tests/test_ota_ha_controls.cpp'),'-o',str(Path(d)/'test')],check=True)
    subprocess.run([str(Path(d)/'test')],check=True)
