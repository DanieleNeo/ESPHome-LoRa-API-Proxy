#!/usr/bin/env python3
"""Real Noise Python-to-Python loopback. Requires noiseprotocol (no stubs).
Does NOT qualify the ESP32 / Noise-C peer. Run separately when installed.
"""
import pathlib, sys, socket, threading, struct, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from ota_upload import NoiseStream, read_exact, upload, PROLOGUE
from noise.connection import NoiseConnection
key=bytes(range(1,33));image=bytes(range(256))*257

def run(client_key=key,prologue=PROLOGUE):
    a,b=socket.socketpair();a.settimeout(4);b.settimeout(4);received=bytearray();errors=[];ok=[]
    def server():
        def read_frame():
            h=read_exact(b,3);assert h[0]==1;n=int.from_bytes(h[1:],'big');assert 1<=n<=528
            return read_exact(b,n)
        def send_frame(p):
            frame=b'\x01'+struct.pack('>H',len(p))+p
            for i in range(0,len(frame),13):b.sendall(frame[i:i+13])
        try:
            with b:
                n=NoiseConnection.from_name(b'Noise_NNpsk0_25519_ChaChaPoly_SHA256');n.set_as_responder();n.set_psks(psk=key);n.set_prologue(prologue);n.start_handshake()
                assert not n.read_message(read_frame());send_frame(bytes(n.write_message()));assert n.handshake_finished
                buf=bytearray();expected=None
                while True:
                    buf.extend(n.decrypt(read_frame()))
                    if len(buf)<4:continue
                    length=struct.unpack_from('>I',buf)[0]
                    if len(buf)<length+4:continue
                    body=bytes(buf[4:4+length]);del buf[:4+length]
                    if body[0]==1:expected=struct.unpack_from('<I',body,1)[0]
                    elif body[0]==2:
                        assert struct.unpack_from('<I',body,1)[0]==len(received);received.extend(body[5:])
                    elif body[0]==3:
                        assert expected==len(received);send_frame(bytes(n.encrypt(b'\x00')));ok.append(True);return
                    else:raise AssertionError('unexpected command')
                    send_frame(bytes(n.encrypt(b'\x00')))
        except Exception as exc:errors.append(exc)
    t=threading.Thread(target=server);t.start()
    error=None
    try:
        with a, tempfile.TemporaryDirectory() as d:
            f=pathlib.Path(d)/'bundle';f.write_bytes(image)
            assert upload(NoiseStream(a,client_key),f)==len(image)
    except Exception as exc:error=exc
    t.join(6);assert not t.is_alive()
    if client_key==key and prologue==PROLOGUE:assert not error and not errors and ok and bytes(received)==image,(error,errors)
    else:assert error is not None and not received and not ok
run();run(bytes(range(2,34)));run(prologue=b'other service')
print('PASS: real Python Noise loopback upload, fragmented replies, wrong key and different prologue rejected; not Noise-C interoperability')
