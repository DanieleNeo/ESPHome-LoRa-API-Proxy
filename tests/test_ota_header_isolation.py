#!/usr/bin/env python3
"""Exercise ESPHome's aggregate header inclusion for optional network adapters.
This is host syntax, not an ESP-IDF build or a Noise interoperability test.
"""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
wire = root / 'components/lora_api_wire'
noise = ('ota_noise_esp32.h', 'ota_noise_task_esp32.h')

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    core = work / 'esphome/core'
    core.mkdir(parents=True)
    (core / 'defines.h').write_text('#pragma once\n')
    # The inactive headers must not even include these SDK dependencies.
    for name in ('mbedtls/ssl.h', 'esp_partition.h', 'freertos/FreeRTOS.h',
                 'esphome/components/noise/noise_handshake.h'):
        f = work / name
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text('#error inactive network adapter included SDK dependency\n')
    unit = work / 'aggregate.cpp'
    command = [os.environ.get('CXX', 'g++'), '-std=c++17', '-Wall', '-Wextra',
               '-Werror', '-fsyntax-only', '-I'+str(work), '-I'+str(wire),
               '-I'+str(root/'tests/sim/stubs'), str(unit)]
    for label, headers, defines in (
            ('ordinary build', noise, []),
            ('radio-only OTA node', noise, ['-DUSE_LAP_OTA_NODE'])):
        unit.write_text(''.join(f'#include "{h}"\n' for h in headers))
        subprocess.run(command+defines, check=True)
        print('PASS: aggregate header isolation — '+label)
    # Prove these tests would catch a mistakenly active adapter.
    for header, define in ((noise[0], '-DUSE_LAP_OTA_GATEWAY'),):
        unit.write_text(f'#include "{header}"\n')
        result = subprocess.run(command+[define], capture_output=True, text=True)
        assert result.returncode and 'inactive network adapter included SDK dependency' in result.stderr, result.stderr
    print('PASS: explicit opt-in still exposes adapter dependencies')
