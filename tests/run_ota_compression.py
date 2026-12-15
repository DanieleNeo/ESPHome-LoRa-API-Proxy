#!/usr/bin/env python3
import os, pathlib, random, subprocess, sys, tempfile, uuid
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d);rng=random.Random(805)
    key=ec.generate_private_key(ec.SECP256R1())
    (p/'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
    image=b''.join(rng.randbytes(4096) if i%4==0 else bytes((j//32+i)%256 for j in range(4096)) for i in range(256))+rng.randbytes(37)
    (p/'image.bin').write_bytes(image)
    subprocess.run([sys.executable,str(root/'tools/ota_manifest.py'),'--image',str(p/'image.bin'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',str(uuid.UUID(int=805)),'--key',str(p/'key.pem'),'--out',str(p/'manifest'),'--public-out',str(p/'pub')],check=True)
    subprocess.run([sys.executable,str(root/'tools/ota_compress.py'),'--image',str(p/'image.bin'),'--out',str(p/'package')],check=True)
    flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,str(root/'tests/test_ota_compression.cpp'),'-lcrypto','-llz4','-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test'),str(p/'manifest'),str(p/'pub'),str(p/'image.bin'),str(p/'package')],check=True)
