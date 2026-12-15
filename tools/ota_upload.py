#!/usr/bin/env python3
"""Upload a signed .lapbundle using the dedicated Noise PSK channel.
No insecure fallback; this tool only uploads, never starts or activates OTA.
"""
import argparse
import pathlib
import socket
import base64
import getpass
import os
from contextlib import contextmanager
import struct
import time


def read_exact(conn, n):
    out = bytearray()
    while len(out) < n:
        part = conn.recv(n - len(out))
        if not part:
            raise ConnectionError("connection closed before reply; publication status unknown")
        out.extend(part)
    return bytes(out)


def request(conn, body):
    if not 1 <= len(body) <= 4101:
        raise ValueError("invalid request size")
    conn.sendall(struct.pack('>I', len(body)) + body)
    result = read_exact(conn, 1)[0]
    if result:
        raise RuntimeError(f"upload refused (status {result})")


PROLOGUE = b'LAP-OTA-UPLOAD-v1'
MAX_PLAIN = 512
TAG = 16
HANDSHAKE = 48


def decode_key(value):
    raw = base64.b64decode(value, validate=True)
    if len(raw) != 32 or not any(raw):
        raise ValueError('expected nonzero 32-byte base64 upload key')
    return raw


class NoiseStream:
    """Strict bounded record transport. No plaintext fallback or retry."""
    def __init__(self, sock, key, timeout=30):
        # Same standard Noise implementation underlying aioesphomeapi.
        from noise.connection import NoiseConnection
        self.sock = sock
        self.deadline = time.monotonic() + 10
        self.session_deadline = time.monotonic() + 600
        if timeout <= 0:
            raise ValueError('timeout must be positive')
        self.idle_timeout = min(30, timeout)
        self.noise = NoiseConnection.from_name(b'Noise_NNpsk0_25519_ChaChaPoly_SHA256')
        self.noise.set_as_initiator()
        self.noise.set_psks(psk=key)
        self.noise.set_prologue(PROLOGUE)
        self.noise.start_handshake()
        first = bytes(self.noise.write_message())
        if len(first) != HANDSHAKE:
            raise ValueError('unexpected Noise handshake length')
        self._send(first)
        if self.noise.read_message(self._recv(HANDSHAKE, HANDSHAKE)) or not self.noise.handshake_finished:
            raise ValueError('unexpected Noise handshake payload')
        self.deadline = self.session_deadline

    def _limit(self):
        remaining = self.deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError('Noise session deadline expired; publication status unknown')
        self.sock.settimeout(min(self.idle_timeout, remaining))

    def _read_exact(self, n):
        out = bytearray()
        while len(out) < n:
            self._limit()
            part = self.sock.recv(n - len(out))
            if not part:
                raise ConnectionError('connection closed before reply; publication status unknown')
            out.extend(part)
        return bytes(out)

    def _send(self, payload):
        self._limit()
        self.sock.sendall(b'\x01' + struct.pack('>H', len(payload)) + payload)

    def _recv(self, minimum, maximum):
        header = self._read_exact(3)
        length = int.from_bytes(header[1:], 'big')
        if header[0] != 1 or not minimum <= length <= maximum:
            raise ValueError('invalid Noise record')
        return self._read_exact(length)

    def sendall(self, data):
        for offset in range(0, len(data), MAX_PLAIN):
            plain = data[offset:offset+MAX_PLAIN]
            sealed = bytes(self.noise.encrypt(plain))
            if len(sealed) != len(plain) + TAG:
                raise ValueError('invalid Noise ciphertext size')
            self._send(sealed)

    def recv(self, n):
        if n <= 0:
            return b''
        # Application server sends precisely one status byte per record.
        # Reject authenticated extra bytes rather than interpreting them as
        # the answer to a later request.
        sealed = self._recv(TAG + 1, TAG + 1)
        plain = bytes(self.noise.decrypt(sealed))
        if len(plain) != 1:
            raise ValueError('invalid Noise reply size')
        return plain


@contextmanager
def connect(host, port, key, timeout=30):
    with socket.create_connection((host, port), timeout=timeout) as sock:
        yield NoiseStream(sock, key, timeout)


def upload(conn, path):
    with pathlib.Path(path).open('rb') as f:
        f.seek(0, 2)
        size = f.tell()
        if not 208 <= size <= 0xffffffff:
            raise ValueError("unsupported package size")
        f.seek(0)
        request(conn, b'\x01' + struct.pack('<I', size))
        offset = 0
        while offset < size:
            data = f.read(min(4096, size - offset))
            if not data:
                raise IOError("package truncated during upload")
            request(conn, b'\x02' + struct.pack('<I', offset) + data)
            offset += len(data)
        if f.read(1):
            raise IOError("package changed size during upload")
        request(conn, b'\x03')
    return size


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--host', required=True)
    p.add_argument('--port', required=True, type=int)
    p.add_argument('--key-file', type=pathlib.Path, help='file containing base64 upload PSK; otherwise prompt or LAP_OTA_UPLOAD_KEY')
    p.add_argument('--bundle', required=True, type=pathlib.Path)
    a = p.parse_args()
    value = a.key_file.read_text().strip() if a.key_file else os.environ.pop('LAP_OTA_UPLOAD_KEY', None) or getpass.getpass('Upload PSK (base64): ')
    with connect(a.host, a.port, decode_key(value)) as conn:
        size = upload(conn, a.bundle)
    print(f'{size} bytes published; no OTA job started')


if __name__ == '__main__':
    main()
