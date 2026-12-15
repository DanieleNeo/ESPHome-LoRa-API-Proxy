#!/usr/bin/env python3
import os,pathlib,subprocess,sys,tempfile,uuid
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d);key=ec.generate_private_key(ec.SECP256R1());(p/'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
 (p/'image').write_bytes(bytes(range(256))*32+b'new firmware');(p/'base').write_bytes(bytes(range(256))*32)
 def run(*a):subprocess.run([sys.executable,*map(str,a)],check=True)
 run(root/'tools/ota_manifest.py','--image',p/'image','--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',uuid.UUID(int=42),'--key',p/'key.pem','--out',p/'manifest','--public-out',p/'pub')
 run(root/'tools/ota_bundle.py','--manifest',p/'manifest','--image',p/'image','--base',p/'base','--out',p/'bundle')
 flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_supervisor.cpp'),'-pthread','-lcrypto','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test'),str(p/'bundle'),str(p/'pub'),str(p),'unused'],check=True)
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_device_manager.cpp'),'-lcrypto','-o',str(p/'manager_test')],check=True)
 subprocess.run([str(p/'manager_test'),str(p/'manifest')],check=True)
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_fast_migration.cpp'),'-o',str(p/'fast_test')],check=True)
 subprocess.run([str(p/'fast_test')],check=True)
 subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_network_session.cpp'),'-o',str(p/'network_session_test')],check=True)
 subprocess.run([str(p/'network_session_test')],check=True)
