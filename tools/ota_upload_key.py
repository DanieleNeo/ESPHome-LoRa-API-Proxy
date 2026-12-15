#!/usr/bin/env python3
"""Generate a dedicated 256-bit Noise upload PSK without displaying it."""
import argparse
import base64
import os
import pathlib
import secrets


def generate(path):
    path = pathlib.Path(path)
    key = secrets.token_bytes(32)
    while not any(key):
        key = secrets.token_bytes(32)
    # O_EXCL also refuses existing symlinks. No secrets in command output.
    fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    with os.fdopen(fd, 'wb') as out:
        out.write(base64.b64encode(key) + b'\n')
        out.flush()
        os.fsync(out.fileno())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', required=True, type=pathlib.Path)
    args = parser.parse_args()
    generate(args.out)
    print('Upload PSK created; keep it private and provision it locally.')
    if os.name == 'nt':
        print('Windows: restrict access using the file ACL; mode 0600 is not an ACL.')


if __name__ == '__main__':
    main()
