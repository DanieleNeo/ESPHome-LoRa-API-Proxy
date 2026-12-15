#!/usr/bin/env python3
"""Compile the actual SDK macro predicate against old and new IDF variants."""
import os
from pathlib import Path
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[1]
# Exercise the header in the target macro variants, not a copied predicate.
variants = [
    (['CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1'], True),
    ([], False),
    (['CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=0'], False),
    (['CONFIG_BOOTLOADER_APP_ROLLBACK=1','CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_BY_APP=1'], True),
    (['CONFIG_BOOTLOADER_APP_ROLLBACK=1','CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_ON_STARTUP=1'], False),
    (['CONFIG_BOOTLOADER_APP_ROLLBACK=1'], False),
    (['CONFIG_BOOTLOADER_APP_ROLLBACK=0','CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1'], False),
    (['CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1','CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK=1'], False),
]
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d)/'policy.cpp'
    for macros, expected in variants:
        cpp.write_text('#include "ota_boot_esp32.h"\nstatic_assert(esphome::lora_api_wire::ota::esp32_boot_config_compatible() == '+str(expected).lower()+');\n')
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only',
                        '-I'+str(ROOT/'components/lora_api_wire'),'-I'+str(ROOT/'tests/ota_flash_stubs'),'-I'+str(ROOT/'tests/sim/stubs'),
                        *('-D'+m for m in macros),str(cpp)],check=True)
print('PASS: eight old/new IDF macro combinations, app confirmation required, automatic confirmation and hardware anti-rollback rejected')
