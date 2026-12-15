#!/usr/bin/env python3
"""Independent host controls only, no substitute Noise cipher."""
import pathlib, sys, tempfile, os, stat, struct
from unittest.mock import patch
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from ota_upload_key import generate
from ota_upload import NoiseStream, decode_key
with tempfile.TemporaryDirectory() as d:
    a,b=pathlib.Path(d)/'a',pathlib.Path(d)/'b'
    generate(a);generate(b)
    assert decode_key(a.read_text().strip())!=decode_key(b.read_text().strip())
    if os.name=='posix': assert stat.S_IMODE(a.stat().st_mode)==0o600
    before=a.read_bytes()
    try:generate(a)
    except FileExistsError:pass
    else:raise AssertionError('overwrite')
    assert a.read_bytes()==before
    if os.name=='posix':
        link=pathlib.Path(d)/'link';link.symlink_to(a)
        try:generate(link)
        except FileExistsError:pass
        else:raise AssertionError('symlink overwrite')
        assert a.read_bytes()==before
print('PASS: independent random PSKs, strict decoding, exclusive creation, permissions and symlink protection')
class Socket:
    def __init__(self,data):self.data=data;self.timeouts=[]
    def settimeout(self,t):self.timeouts.append(t)
    def recv(self,n):part=self.data[:min(n,2)];self.data=self.data[len(part):];return part
class Cipher:
    def __init__(self):self.calls=0
    def decrypt(self,s):self.calls+=1;return b'\x00' # structural test only

def stream(data):
    obj=NoiseStream.__new__(NoiseStream);obj.sock=Socket(data);obj.noise=Cipher();obj.deadline=100;obj.idle_timeout=30;return obj
with patch('ota_upload.time.monotonic',return_value=95):
    obj=stream(b'\x01\x00\x11'+bytes(17));assert obj.recv(1)==b'\x00' and obj.noise.calls==1 and max(obj.sock.timeouts)==5
    for h in (b'\x00\x00\x11',b'\x01\x00\x12',b'\x01\x00\x10',b'\x01\xff\xff'):
        obj=stream(h+bytes(18))
        try:obj.recv(1)
        except ValueError:pass
        else:raise AssertionError('unexpected record accepted')
        assert obj.noise.calls==0
    obj=stream(b'\x01\x00\x11'+bytes(3))
    try:obj.recv(1)
    except ConnectionError:pass
    else:raise AssertionError('truncated record accepted')
with patch('ota_upload.time.monotonic',side_effect=[99,100]):
    obj=stream(b'\x01\x00\x11'+bytes(17))
    try:obj.recv(1)
    except TimeoutError:pass
    else:raise AssertionError('slow drip escaped absolute deadline')
    assert obj.noise.calls==0
print('PASS: fragmented one-byte status, extra/wrong-size record rejected before decryption, EOF and absolute deadline during partial read')
