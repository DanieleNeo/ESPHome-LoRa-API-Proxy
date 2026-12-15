#!/usr/bin/env python3
import os,pathlib,random,subprocess,sys,tempfile,uuid
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d);rng=random.Random(806);key=ec.generate_private_key(ec.SECP256R1())
 (p/'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
 old=rng.randbytes(1024*1024)
 # Deliberately shift data by a non-multiple of 4 and replace sectors with
 # both compressible and incompressible data. This is not a real firmware pair.
 image=bytearray(b'abc'+old+bytes(34))
 for i in range(0,256,11): image[i*4096:(i+1)*4096]=bytes([i])*4096 if i%2 else rng.randbytes(4096)
 for i in range(5,256,13): image[i*4096+30:i*4096+130]=bytes([i])*100
 (p/'old.bin').write_bytes(old);(p/'image.bin').write_bytes(image)
 subprocess.run([sys.executable,str(root/'tools/ota_manifest.py'),'--image',str(p/'image.bin'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',str(uuid.UUID(int=806)),'--key',str(p/'key.pem'),'--out',str(p/'manifest'),'--public-out',str(p/'pub')],check=True)
 subprocess.run([sys.executable,str(root/'tools/ota_delta.py'),'--base',str(p/'old.bin'),'--image',str(p/'image.bin'),'--out',str(p/'package')],check=True)
 subprocess.run([sys.executable,str(root/'tools/ota_delta.py'),'--image',str(p/'image.bin'),'--out',str(p/'full')],check=True)
 subprocess.run([sys.executable,str(root/'tools/ota_bundle.py'),'--manifest',str(p/'manifest'),'--image',str(p/'image.bin'),'--base',str(p/'old.bin'),'--out',str(p/'bundle')],check=True)
 flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_orchestrator.cpp'),'-lcrypto','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test'),str(p/'manifest'),str(p/'pub'),str(p/'image.bin'),str(p/'old.bin'),str(p/'package'),str(p/'full'),str(p/'bundle')],check=True)
