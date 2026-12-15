#!/usr/bin/env python3
"""Offline signing of a single application image. Requires cryptography."""
import argparse
import hashlib
import pathlib
import re
import struct
import uuid
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

BODY_SIZE = 128
CHUNK_SIZE = 128

def public_bytes(key):
    return key.public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)

def make_manifest(image, board, target, release, build_id, key):
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError('P-256 private key required')
    if not re.fullmatch(r'[a-z0-9_-]{1,31}', board):
        raise ValueError('invalid board ID')
    if len(target) != 6 or not any(target) or target[0] & 1:
        raise ValueError('individual unicast MAC required')
    if not 0 < release < 2**64 or not 0 < len(image) < 2**32:
        raise ValueError('invalid release or image length')
    if len(build_id) != 16 or not any(build_id):
        raise ValueError('invalid build ID')
    kid = hashlib.sha256(public_bytes(key.public_key())).digest()[:16]
    body = struct.pack('<8s32s6s16sQI32s16sH4x', b'LAPOTA01', board.encode(), target,
                       kid, release, len(image), hashlib.sha256(image).digest(), build_id, CHUNK_SIZE)
    assert len(body) == BODY_SIZE
    r, s = utils.decode_dss_signature(key.sign(body, ec.ECDSA(hashes.SHA256())))
    return body + r.to_bytes(32, 'big') + s.to_bytes(32, 'big')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=pathlib.Path, required=True)
    parser.add_argument('--board', required=True)
    parser.add_argument('--target', required=True, help='six-byte MAC, e.g. 02:00:00:00:00:01')
    parser.add_argument('--release', type=int, required=True)
    parser.add_argument('--build-id', type=uuid.UUID, required=True)
    parser.add_argument('--key', type=pathlib.Path, required=True)
    parser.add_argument('--out', type=pathlib.Path, required=True)
    parser.add_argument('--public-out', type=pathlib.Path, required=True)
    args = parser.parse_args()
    import getpass
    pem = args.key.read_bytes()
    try:
        key = serialization.load_pem_private_key(pem, password=None)
    except TypeError:
        key = serialization.load_pem_private_key(pem, password=getpass.getpass('Signing key passphrase: ').encode())
    if not re.fullmatch(r'(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}', args.target):
        parser.error('invalid target MAC')
    manifest = make_manifest(args.image.read_bytes(), args.board, bytes.fromhex(args.target.replace(':','')),
                             args.release, args.build_id.bytes, key)
    # Never overwrite existing files (including input/signing key).
    with args.out.open('xb') as f: f.write(manifest)
    with args.public_out.open('xb') as f: f.write(public_bytes(key.public_key()))
    print(f'Manifest: {len(manifest)} bytes; key ID: {manifest[46:62].hex()}')

if __name__ == '__main__': main()
