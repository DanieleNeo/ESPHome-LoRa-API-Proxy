#!/usr/bin/env python3
import os,pathlib,subprocess,sys,tempfile,uuid,random
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d);key=ec.generate_private_key(ec.SECP256R1());(p/'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
 base=random.Random(817).randbytes(65536);(p/'base').write_bytes(base)
 def run(*a):subprocess.run([sys.executable,*map(str,a)],check=True)
 for i in (42,43):
  (p/f'image{i}').write_bytes(base[:32768]+bytes([i])*13+base[32768:])
  run(root/'tools/ota_manifest.py','--image',p/f'image{i}','--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release',i,'--build-id',uuid.UUID(int=i),'--key',p/'key.pem','--out',p/f'manifest{i}','--public-out',p/f'pub{i}')
  run(root/'tools/ota_bundle.py','--manifest',p/f'manifest{i}','--image',p/f'image{i}','--base',p/'base','--out',p/f'bundle{i}')
 flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),'-I'+str(root/'tests/ota_flash_stubs'),str(root/'tests/test_ota_bundle_banks.cpp'),'-lcrypto','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test'),str(p/'bundle42'),str(p/'bundle43'),str(p/'pub42')],check=True)
