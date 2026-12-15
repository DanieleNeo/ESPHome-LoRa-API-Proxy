#!/usr/bin/env python3
"""Offline independent-sector package. Sign the original image, not this container.
Requires Python lz4 or a locally installed liblz4 shared library for compression.
No device access; the package is not directly accepted by the live radio.
"""
import argparse
import ctypes as C
import ctypes.util
import pathlib
import struct
import os
import tempfile

BLOCK = 4096
MAGIC = b'LAPCMP01'
HEADER = struct.Struct('<8sI')
RECORD = struct.Struct('<HHB')

def lz4_encoder():
    try:
        import lz4.block
        return lambda b: lz4.block.compress(b, mode='high_compression', compression=12, store_size=False)
    except ImportError:
        name = ctypes.util.find_library('lz4')
        if not name:
            raise RuntimeError('Install Python lz4 or liblz4')
        lib = C.CDLL(name)
        fn = lib.LZ4_compress_HC
        fn.argtypes = [C.c_void_p, C.c_void_p, C.c_int, C.c_int, C.c_int]
        fn.restype = C.c_int
        def compress(b):
            dst = C.create_string_buffer(len(b) + len(b)//255 + 16)
            n = fn(b, dst, len(b), len(dst), 12)
            if n <= 0:
                raise RuntimeError('LZ4 compression failed')
            return dst.raw[:n]
        return compress

def pack(source, output, compress):
    size = os.fstat(source.fileno()).st_size
    if not 0 < size <= 0xffffffff:
        raise ValueError('image length outside manifest range')
    output.write(HEADER.pack(MAGIC, size))
    remaining = size
    stored = 0
    compressed = 0
    while remaining:
        n = min(BLOCK, remaining)
        raw = source.read(n)
        if len(raw) != n:
            raise ValueError('image truncated while reading')
        encoded = compress(raw)
        # Avoid expansion and records with no payload gain after metadata.
        codec = int(len(encoded) + RECORD.size < n)
        payload = encoded if codec else raw
        output.write(RECORD.pack(n, len(payload), codec))
        output.write(payload)
        stored += len(payload)
        compressed += codec
        remaining -= n
    if source.read(1):
        raise ValueError('image grew while reading')
    return size, stored, compressed

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image', type=pathlib.Path, required=True)
    p.add_argument('--out', type=pathlib.Path, required=True)
    a = p.parse_args()
    if a.image.resolve() == a.out.resolve():
        p.error('input and output must differ')
    temp = None
    try:
        with a.image.open('rb') as src, tempfile.NamedTemporaryFile(dir=a.out.parent, delete=False) as dst:
            temp = dst.name
            size, stored, compressed = pack(src, dst, lz4_encoder())
        os.replace(temp, a.out)
        print(f'{size} original bytes; {stored} payload bytes; {a.out.stat().st_size} package bytes; {compressed} compressed sectors')
    finally:
        if temp and os.path.exists(temp):
            os.unlink(temp)

if __name__ == '__main__':
    main()
