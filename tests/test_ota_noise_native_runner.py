#!/usr/bin/env python3
"""Tests runner input handling and CMake configuration only; never crypto."""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile
from run_ota_noise_native import unpack, source_root, verify_deps, NOISE, SODIUM

with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    files = t/'deps'
    files.mkdir()
    for name in (NOISE, SODIUM, 'noiseprotocol-0.3.1-py3-none-any.whl'):
        (files/name).write_bytes(name.encode())
    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in files.iterdir()}
    (files/'sha256.json').write_text(json.dumps(hashes))
    assert verify_deps(files).name.endswith('py3-none-any.whl')
    (files/NOISE).write_bytes(b'tampered')
    try:
        verify_deps(files)
    except ValueError as exc:
        assert 'SHA256 mismatch' in str(exc)
    else:
        raise AssertionError('tampered input accepted')
    print('PASS: expected dependency list and hash mismatch rejection (synthetic files)')
    with zipfile.ZipFile(t/'bad.zip','w') as z:
        z.writestr('../escaped','bad')
    try:
        unpack(t/'bad.zip',t/'bad')
    except ValueError:
        pass
    else:
        raise AssertionError('unsafe path accepted')
    assert not (t/'escaped').exists()
    print('PASS: unsafe ZIP member rejected')
    for dirname, version in [('noise', '0.1.31'), ('sodium', '1.10021.12')]:
        with zipfile.ZipFile(t/f'{dirname}.zip','w') as z:
            z.writestr(f'{dirname}/idf_component.yml',f'version: "{version}"\n')
            target = 'noise_c' if dirname == 'noise' else 'sodium'
            alias = 'esphome::noise_c' if dirname == 'noise' else 'esphome::sodium'
            z.writestr(f'{dirname}/CMakeLists.txt',f'add_library({target} STATIC dummy.c)\nadd_library({alias} ALIAS {target})\n')
            z.writestr(f'{dirname}/dummy.c','int dummy(void) {return 0;}')
        unpack(t/f'{dirname}.zip', t/f'{dirname}-src')
        assert source_root(t/f'{dirname}-src', version).name == dirname
        try:
            source_root(t/f'{dirname}-src','0.0.0')
        except ValueError:
            pass
        else:
            raise AssertionError('wrong version accepted')
    print('PASS: exact component version and nested archive recognition')
    # Configure-only with placeholder CMake targets; cannot execute any Noise test.
    src = Path(__file__).resolve().parent/'noise_native'
    subprocess.run(['cmake','-S',str(src),'-B',str(t/'build'),'-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
                    '-DCMAKE_BUILD_TYPE=Release',f'-DLAP_NOISE_SOURCE={t}/noise-src/noise',
                    f'-DLAP_SODIUM_SOURCE={t}/sodium-src/sodium','-DLAP_SANITIZE=ON'],check=True)
    cmds = json.loads((t/'build/compile_commands.json').read_text())
    cpp = next(x['command'] for x in cmds if x['file'].endswith('test_ota_supervisor.cpp'))
    assert '-UNDEBUG' in cpp and '-DLAP_NOISE_REAL_HOST_TEST' in cpp and '-fsanitize=address,undefined' in cpp
    assert '-DNDEBUG' not in cpp or cpp.rindex('-UNDEBUG') > cpp.rindex('-DNDEBUG')
    for flag in ('NOISE_USE_PROTOCOL_NAME_TABLE=0','NOISE_USE_FALLBACK=0','NOISE_USE_HFS=0','NOISE_USE_CUSTOM_RAND=0'):
        assert flag in cpp
    print('PASS: CMake configure with synthetic targets; assertion and protocol compile flags verified; NOT a real library build')
