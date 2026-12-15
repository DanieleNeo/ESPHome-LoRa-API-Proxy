#!/usr/bin/env python3
"""Offline native interoperability with the pinned ESPHome registry sources.
Requires Linux, CMake, GCC, OpenSSL development files, Python and cryptography.
Inputs are public dependency archives collected by collect_noise_dependencies.ps1.
No device access and no network fetch by this runner; loopback TCP only.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
NOISE = 'noise-c-0.1.31.archive'
SODIUM = 'libsodium-1.10021.12.archive'


def unpack(archive, dest):
    dest.mkdir()
    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                p = (dest / info.filename).resolve()
                if not p.is_relative_to(dest.resolve()):
                    raise ValueError(f'unsafe archive member: {info.filename}')
            z.extractall(dest)
    elif tarfile.is_tarfile(archive):
        with tarfile.open(archive) as t:
            t.extractall(dest, filter='data')
    else:
        raise ValueError(f'invalid archive: {archive.name}')


def source_root(dest, version):
    import re
    matches = []
    for p in dest.rglob('idf_component.yml'):
        if not (p.parent / 'CMakeLists.txt').is_file():
            continue
        m = re.search(r'^version:\s*["\']?([^\s"\']+)', p.read_text(), re.M)
        if m and m.group(1) == version:
            matches.append(p.parent)
    if len(matches) != 1:
        raise ValueError(f'expected exactly one component version {version}, found {len(matches)}')
    return matches[0]


def verify_deps(directory):
    hashes = json.loads((directory / 'sha256.json').read_text(encoding='utf-8-sig'))
    wheels = list(directory.glob('noiseprotocol-0.3.1-*-none-any.whl'))
    # Also accept the normal PyPI name without an extra build tag.
    if not wheels:
        wheels = list(directory.glob('noiseprotocol-0.3.1-*-any.whl'))
    if len(wheels) != 1 or not wheels[0].name.endswith('-none-any.whl'):
        raise ValueError('expected one pure Python noiseprotocol 0.3.1 wheel')
    names = {NOISE, SODIUM, wheels[0].name}
    if set(hashes) != names:
        raise ValueError('unexpected dependency manifest entries')
    for name in sorted(names):
        actual = hashlib.sha256((directory / name).read_bytes()).hexdigest()
        if actual != hashes[name].lower():
            raise ValueError(f'SHA256 mismatch: {name}')
        print(f'{name}: SHA256 {actual}', flush=True)
    return wheels[0]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--deps', required=True, type=Path)
    p.add_argument('--sanitize', action='store_true')
    p.add_argument('--jobs', type=int, default=2)
    a = p.parse_args()
    if sys.platform != 'linux':
        p.error('native test requires Linux (or WSL)')
    if a.jobs < 1:
        p.error('--jobs must be positive')
    with tempfile.TemporaryDirectory(prefix='lap-noise-native-') as tmp:
        t = Path(tmp)
        unpack(a.deps.resolve(), t/'deps')
        wheel = verify_deps(t/'deps')
        unpack(t/'deps'/NOISE, t/'noise-src')
        unpack(t/'deps'/SODIUM, t/'sodium-src')
        noise = source_root(t/'noise-src', '0.1.31')
        sodium = source_root(t/'sodium-src', '1.10021.12')
        if not (sodium/'libsodium/src/libsodium').is_dir():
            raise ValueError('registry sodium archive lacks packaged submodule sources')
        env = os.environ.copy()
        subprocess.run([sys.executable, '-m', 'pip', 'install', '--no-index', '--no-deps', '--target', str(t/'site'), str(wheel)], check=True)
        env['PYTHONPATH'] = str(t/'site')
        subprocess.run(['cmake', '-S', str(ROOT/'tests/noise_native'), '-B', str(t/'build'),
                        '-DCMAKE_BUILD_TYPE=Debug', f'-DLAP_NOISE_SOURCE={noise}', f'-DLAP_SODIUM_SOURCE={sodium}',
                        f'-DLAP_SANITIZE={"ON" if a.sanitize else "OFF"}'], check=True)
        subprocess.run(['cmake', '--build', str(t/'build'), '--target', 'lap_noise_real', '--parallel', str(a.jobs)], check=True)
        subprocess.run([sys.executable, str(ROOT/'tests/run_ota_noise_real.py'), '--server', str(t/'build/lap_noise_real')], env=env, check=True, timeout=100)
        print('PASS: pinned native ESPHome Noise-C interoperability; no ESP32 hardware accessed', flush=True)


if __name__ == '__main__':
    main()
