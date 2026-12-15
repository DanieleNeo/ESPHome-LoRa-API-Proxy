"""Host syntax checks of the gateway target seam (not ESP32 compilation)."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'esphome/components';p.mkdir(parents=True)
    for component in ('lora_api_wire','lora_api_gateway'):
        (p/component).symlink_to(root/'components'/component,target_is_directory=True)
    args=[os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only']
    sim=['-I'+str(root/'tests/sim/stubs'),'-I'+d]
    subprocess.run(args+['-I'+str(root/'tests/ota_flash_stubs')]+sim+[str(root/'tests/test_ota_gateway_target_syntax.cpp')],check=True)
    subprocess.run(args+sim+[str(root/'components/lora_api_gateway/lora_api_gateway.cpp')],check=True)
    print('PASS: ESP32 gateway composition and real gateway loop host syntax (declaration stubs)')

    subprocess.run(args+['-DUSE_LAP_OTA_GATEWAY','-I'+str(root/'tests/ota_worker_stubs'),'-I'+str(root/'tests/ota_flash_stubs')]+sim+[str(root/'components/lora_api_gateway/lora_api_gateway.cpp')],check=True)
    print('PASS: opt-in gateway lifecycle, banked owner and FreeRTOS/Noise adapter host syntax (synthetic declarations only)')
