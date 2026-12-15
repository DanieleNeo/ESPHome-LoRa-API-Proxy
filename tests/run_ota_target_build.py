#!/usr/bin/env python3
"""Compile-only gate in isolated checkout with disposable test credentials.
No device access, upload, flashing, or installation. Requires installed ESPHome.
"""
import argparse
import base64
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CONFIGS = ('ota-gateway-qualification.local.yaml', 'ota-node-qualification.local.yaml')


def fixture_secrets():
    from cryptography.hazmat.primitives.asymmetric import ec
    from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
    def key():
        return base64.b64encode(os.urandom(32)).decode()
    return dict(wifi_ssid='qualification-only', wifi_password='not-a-real-password',
                gateway_ota_password='qualification-only', gateway_api_key=key(),
                tracker_api_key=key(), lora_radio_key=key(), lap_test_node_key=key(),
                lap_test_upload_key=key(), lap_test_node_mac='02:00:00:00:00:01',
                lap_test_signing_public=ec.generate_private_key(ec.SECP256R1()).public_key()
                .public_bytes(Encoding.X962, PublicFormat.UncompressedPoint).hex())


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--config-only', action='store_true')
    p.add_argument('--target', choices=('both', 'gateway', 'node'), default='both',
                   help='compile both fixtures (default), or only the selected fixture')
    p.add_argument('--esphome', default='esphome', help='installed ESPHome executable')
    a = p.parse_args()
    cli = shutil.which(a.esphome)
    if not cli:
        p.exit(2, 'BLOCKED: ESPHome executable unavailable; no target build executed\n')
    import json
    with tempfile.TemporaryDirectory(prefix='lap-target-qualification-') as tmp:
        work = Path(tmp)
        for name in ('components', 'docs'):
            shutil.copytree(ROOT/name, work/name, ignore=shutil.ignore_patterns('__pycache__'))
        for name in (*CONFIGS, 'proxy.local.yaml', 'tracker.local.yaml'):
            shutil.copy2(ROOT/name, work/name)
        # JSON string quoting is valid YAML. Never echo test secrets.
        (work/'secrets.yaml').write_text(''.join(f'{k}: {json.dumps(v)}\n' for k,v in fixture_secrets().items()))
        subprocess.run([cli, 'version'], cwd=work, check=True)
        configs = CONFIGS if a.target == 'both' else (CONFIGS[0 if a.target == 'gateway' else 1],)
        for name in configs:
            for verb in (('config',) if a.config_only else ('config','compile')):
                print(f'=== {verb}: {name} ===', flush=True)
                subprocess.run([cli, verb, name], cwd=work, check=True)
        print('PASS: ' + ('both qualification configurations ' if a.target == 'both' else f'{a.target} qualification configuration ') + ('validated' if a.config_only else 'compiled') + '; no device was accessed')


if __name__ == '__main__':
    main()
