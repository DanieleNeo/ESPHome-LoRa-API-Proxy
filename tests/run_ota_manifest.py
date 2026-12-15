#!/usr/bin/env python3
import os, pathlib, subprocess, sys, tempfile, uuid
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)
    key=ec.generate_private_key(ec.SECP256R1())
    other=ec.generate_private_key(ec.SECP256R1())
    (p/'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
    (p/'other.pub').write_bytes(other.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint))
    (p/'image.bin').write_bytes(bytes(range(256))*8)
    subprocess.run([sys.executable,str(root/'tools/ota_manifest.py'),'--image',str(p/'image.bin'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',str(uuid.UUID(int=42)),'--key',str(p/'key.pem'),'--out',str(p/'manifest'),'--public-out',str(p/'pub')],check=True)
    flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if '--sanitize' in sys.argv else ['-O2']
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,str(root/'tests/test_ota_manifest.cpp'),'-lcrypto','-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test'),str(p/'manifest'),str(p/'pub'),str(p/'other.pub'),str(p/'image.bin')],check=True)

    # Independent larger signed fixture: two full sectors and a short final chunk.
    (p/'transfer.bin').write_bytes(bytes((i*37+i//127)%256 for i in range(8192+37)))
    subprocess.run([sys.executable,str(root/'tools/ota_manifest.py'),'--image',str(p/'transfer.bin'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',str(uuid.UUID(int=43)),'--key',str(p/'key.pem'),'--out',str(p/'transfer.manifest'),'--public-out',str(p/'transfer.pub')],check=True)
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,str(root/'tests/test_ota_transfer.cpp'),'-lcrypto','-o',str(p/'transfer_test')],check=True)
    subprocess.run([str(p/'transfer_test'),str(p/'transfer.manifest'),str(p/'transfer.pub'),str(p/'transfer.bin')],check=True)
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_transport.cpp'),'-lcrypto','-o',str(p/'transport_test')],check=True)
    subprocess.run([str(p/'transport_test'),str(p/'transfer.manifest'),str(p/'transfer.pub'),str(p/'transfer.bin')],check=True)
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,'-I'+str(root/'tests/ota_flash_stubs'),'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_flash.cpp'),'-lcrypto','-o',str(p/'flash_test')],check=True)
    subprocess.run([str(p/'flash_test'),str(p/'transfer.manifest'),str(p/'transfer.pub'),str(p/'transfer.bin')],check=True)
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,str(root/'tests/test_ota_boot.cpp'),'-lcrypto','-o',str(p/'boot_test')],check=True)
    subprocess.run([str(p/'boot_test'),str(p/'transfer.manifest'),str(p/'transfer.pub'),str(p/'transfer.bin')],check=True)
    for cfg in [['-DCONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1'],['-DCONFIG_BOOTLOADER_APP_ROLLBACK=1','-DCONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_BY_APP=1']]:
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,*cfg,'-I'+str(root/'tests/ota_flash_stubs'),'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_boot_esp32.cpp'),'-lcrypto','-o',str(p/'boot_esp32_test')],check=True)
        subprocess.run([str(p/'boot_esp32_test'),str(p/'transfer.manifest'),str(p/'transfer.pub'),str(p/'transfer.bin')],check=True)
    for cfg in [[],['-DCONFIG_BOOTLOADER_APP_ROLLBACK=1','-DCONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_ON_STARTUP=1'],['-DCONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=1','-DCONFIG_BOOTLOADER_APP_ANTI_ROLLBACK=1']]:
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,*cfg,'-I'+str(root/'tests/ota_flash_stubs'),'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_boot_config.cpp'),'-o',str(p/'boot_config_test')],check=True)
        subprocess.run([str(p/'boot_config_test')],check=True)
    # Real Linux files, separate processes and fsync/rename boundaries. This
    # tests the adapter contract, not ESP32 flash or physical power failure.
    if sys.platform.startswith('linux'):
        (p/'large.bin').write_bytes(bytes((i*37+i//127)%256 for i in range(1024*1024+37)))
        subprocess.run([sys.executable,str(root/'tools/ota_manifest.py'),'--image',str(p/'large.bin'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',str(uuid.UUID(int=44)),'--key',str(p/'key.pem'),'--out',str(p/'large.manifest'),'--public-out',str(p/'large.pub')],check=True)
        subprocess.run([str(p/'transport_test'),str(p/'large.manifest'),str(p/'large.pub'),str(p/'large.bin')],check=True)
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror',*flags,str(root/'tests/test_ota_file_resume.cpp'),'-lcrypto','-o',str(p/'disk_test')],check=True)
        store=p/'store';store.mkdir()
        for mode,offset,code in [('one_block',0,0),('partial_write',4096,77),('after_write',4096,77),('after_checkpoint',4096,77),('finish',8192,0),('finish',1024*1024+37,0)]:
            result=subprocess.run([str(p/'disk_test'),str(p/'large.manifest'),str(p/'large.pub'),str(p/'large.bin'),str(store),mode,str(offset)])
            assert result.returncode==code,(mode,result.returncode)
        assert (store/'inactive.bin').read_bytes()==(p/'large.bin').read_bytes()
        print('PASS: six process executions, three forced exits, durable 1 MiB + 37 byte image identical to source',flush=True)
