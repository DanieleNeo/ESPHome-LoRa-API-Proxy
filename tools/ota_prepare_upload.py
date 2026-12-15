#!/usr/bin/env python3
"""Prepare/sign/compress an ESPHome application image and upload it in one step.
No activation, native OTA or automatic release-number selection. No network
operation until the bundle has been built. --prepare-only retains it offline.
"""
import argparse
import getpass
import os
import pathlib
import re
import tempfile
import uuid
from cryptography.hazmat.primitives import serialization
from ota_manifest import make_manifest
from ota_bundle import bundle
from ota_upload import connect, decode_key, upload


def prepare(image, board, target, release, signing_key, base=None, build_id=None):
    if not re.fullmatch(r'(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}', target):
        raise ValueError('invalid target MAC')
    image = pathlib.Path(image).read_bytes()
    manifest = make_manifest(image, board, bytes.fromhex(target.replace(':','')), release,
                             (build_id or uuid.uuid4()).bytes, signing_key)
    return bundle(manifest, image, pathlib.Path(base).read_bytes() if base else None)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image', type=pathlib.Path, required=True)
    p.add_argument('--board', required=True)
    p.add_argument('--target', required=True)
    p.add_argument('--release', type=int, required=True)
    p.add_argument('--signing-key', type=pathlib.Path, required=True)
    p.add_argument('--base', type=pathlib.Path)
    p.add_argument('--build-id', type=uuid.UUID)
    p.add_argument('--host')
    p.add_argument('--port', type=int, default=8443)
    p.add_argument('--key-file', type=pathlib.Path)
    p.add_argument('--prepare-only', type=pathlib.Path, metavar='BUNDLE')
    a = p.parse_args()
    if bool(a.host) == bool(a.prepare_only):
        p.error('specify exactly one of --host or --prepare-only')
    # Reject overwriting any existing path, especially the signing key/image.
    if a.prepare_only and a.prepare_only.exists():
        p.error('bundle output exists; refusing overwrite')
    pem = a.signing_key.read_bytes()
    try:
        key = serialization.load_pem_private_key(pem, password=None)
    except TypeError:
        key = serialization.load_pem_private_key(pem, password=getpass.getpass('Signing key passphrase: ').encode())
    data = prepare(a.image, a.board, a.target, a.release, key, a.base, a.build_id)
    if a.prepare_only:
        with a.prepare_only.open('xb') as f:
            f.write(data)
        print(f'{len(data)} bytes prepared; no upload or job started')
        return
    value = a.key_file.read_text().strip() if a.key_file else os.environ.pop('LAP_OTA_UPLOAD_KEY', None) or getpass.getpass('Upload PSK (base64): ')
    psk = decode_key(value)
    with tempfile.TemporaryDirectory(prefix='lap-ota-') as tmp:
        path = pathlib.Path(tmp)/'firmware.lapbundle'
        path.write_bytes(data)
        with connect(a.host, a.port, psk) as conn:
            size = upload(conn, path)
    print(f'{size} bytes published; no OTA job started')


if __name__ == '__main__':
    main()
