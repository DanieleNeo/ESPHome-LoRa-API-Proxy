"""Host syntax checks of optional entity-domain configurations (not target builds)."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    wire=Path(d)/'esphome'/'components'/'lora_api_wire'
    wire.parent.mkdir(parents=True)
    wire.symlink_to(root/'components'/'lora_api_wire',target_is_directory=True)
    for variant,defines in [('no entity domains',[]),('Numeric Sensor only',['-DUSE_SENSOR'])]:
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only',*defines,'-I'+str(root/'tests/sim/stubs'),'-I'+d,str(root/'components/lora_api_node/lora_api_node.cpp')],check=True)
        print('PASS: node host syntax with '+variant)
    flags=['-DUSE_LAP_OTA_NODE','-DCONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1']
    command=[os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only',*flags,'-I'+str(root/'tests/ota_flash_stubs'),'-I'+str(root/'tests/sim/stubs'),'-I'+d,str(root/'components/lora_api_node/lora_api_node.cpp')]
    subprocess.run(command,check=True)
    print('PASS: opt-in node OTA owner target branch host syntax (ESP-IDF/mbedTLS declaration stubs)')
    for conflict in ('USE_SAFE_MODE','USE_OTA','USE_WEB_SERVER'):
        result=subprocess.run(command+['-D'+conflict],capture_output=True,text=True)
        assert result.returncode!=0 and 'requires exclusive boot confirmation' in result.stderr
    print('PASS: compile-time rejection of conflicting safe_mode/native OTA/web_server')
