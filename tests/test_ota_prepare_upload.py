#!/usr/bin/env python3
import hashlib, pathlib, sys, tempfile, uuid, subprocess, struct
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from ota_prepare_upload import prepare
from ota_upload import decode_key
import base64
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp); key=ec.generate_private_key(ec.SECP256R1()); image=bytes(range(256))*40
    (p/'image').write_bytes(image);(p/'base').write_bytes(image[:-20]+b'x'*20)
    (p/'key').write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    data=prepare(p/'image','esp32-s3-devkitc-1','02:00:00:00:00:01',42,key,p/'base',uuid.UUID(int=42))
    magic,full,delta=struct.unpack_from('<8sII',data);assert magic==b'LAPBND01' and full and delta and len(data)==208+full+delta
    manifest=data[16:208];assert manifest[74:106]==hashlib.sha256(image).digest();assert struct.unpack_from('<Q',manifest,62)[0]==42
    key.public_key().verify(utils.encode_dss_signature(int.from_bytes(manifest[128:160],'big'),int.from_bytes(manifest[160:192],'big')),manifest[:128],ec.ECDSA(hashes.SHA256()))
    args=[sys.executable,str(root/'tools/ota_prepare_upload.py'),'--image',str(p/'image'),'--base',str(p/'base'),'--signing-key',str(p/'key'),'--board','esp32-s3-devkitc-1','--target','02:00:00:00:00:01','--release','42','--prepare-only',str(p/'bundle')]
    subprocess.run(args,check=True);old=(p/'bundle').read_bytes();assert old[:16]==data[:16]
    assert subprocess.run(args,capture_output=True).returncode!=0 and (p/'bundle').read_bytes()==old
    assert decode_key(base64.b64encode(bytes(range(32))).decode())==bytes(range(32))
    for value in ('bad',base64.b64encode(bytes(32)).decode(),base64.b64encode(b'a'*31).decode()):
        try:decode_key(value)
        except ValueError:pass
        else:raise AssertionError('invalid key')
print('PASS: offline one-command signed full+delta bundle, exact manifest digest/signature, no overwrite and strict PSK decoding')
