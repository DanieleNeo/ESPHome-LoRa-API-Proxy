"""Optional Linux host simulation; requires g++ and OpenSSL development headers."""
from pathlib import Path
import os, subprocess, tempfile, argparse, sys, random, uuid
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--backend',choices=['both','legacy','async'],default='both')
args=parser.parse_args()
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    # Small genuinely signed/differential fixture for the local runtime seam.
    old=random.Random(809).randbytes(8192);image=b'abc'+old+bytes(34)
    image=image[:4096]+bytes([42])*4096+image[8192:]
    (tmp/'old.bin').write_bytes(old);(tmp/'image.bin').write_bytes(image)
    key=ec.generate_private_key(ec.SECP256R1())
    (tmp/'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
    subprocess.run([sys.executable,str(root/'tools/ota_manifest.py'),'--image',str(tmp/'image.bin'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--build-id',str(uuid.UUID(int=809)),'--key',str(tmp/'key.pem'),'--out',str(tmp/'manifest'),'--public-out',str(tmp/'pub')],check=True)
    subprocess.run([sys.executable,str(root/'tools/ota_bundle.py'),'--manifest',str(tmp/'manifest'),'--image',str(tmp/'image.bin'),'--base',str(tmp/'old.bin'),'--out',str(tmp/'bundle')],check=True)
    # The firmware's include layout is normally created by ESPHome codegen.
    wire=tmp/'esphome'/'components'/'lora_api_wire';wire.parent.mkdir(parents=True)
    wire.symlink_to(root/'components'/'lora_api_wire',target_is_directory=True)
    (wire.parent/"lora_api_gateway").symlink_to(root/"components"/"lora_api_gateway",target_is_directory=True)
    cxx=os.environ.get('CXX','g++')
    flags=[cxx,'-std=c++17','-Wall','-Wextra','-Werror','-O2','-DUSE_SENSOR','-DUSE_BINARY_SENSOR','-DUSE_TEXT_SENSOR','-DUSE_SWITCH','-DUSE_NUMBER','-DUSE_BUTTON','-DUSE_SELECT','-DUSE_LIGHT','-DUSE_COVER','-DUSE_CLIMATE','-DUSE_FAN','-DUSE_LOCK','-DUSE_VALVE','-I'+str(root/'tests/sim/stubs'),'-I'+str(tmp)]
    sources=['tests/sim/transport.cpp','components/lora_api_gateway/lora_api_gateway.cpp','components/lora_api_node/lora_api_node.cpp','components/lora_radio/lora_radio.cpp','components/lora_gateway_survey/lora_gateway_survey.cpp']
    for backend in ('legacy','async') if args.backend=='both' else (args.backend,):
        extra=['-I'+str(root/'tests/sim/async_stubs')] if backend=='async' else []
        for rel in ('components/lora_radio/lora_radio.cpp','components/lora_api_gateway/mdns_registry.cpp'):
            subprocess.run(flags+extra+['-fsyntax-only',str(root/rel)],check=True)
        exe=tmp/('transport_sim_'+backend)
        subprocess.run(flags+extra+[str(root/s) for s in sources]+['-lcrypto','-o',str(exe)],check=True)
        subprocess.run([str(exe),str(tmp/'bundle'),str(tmp/'pub'),str(tmp/'old.bin'),str(tmp/'image.bin')],check=True)
