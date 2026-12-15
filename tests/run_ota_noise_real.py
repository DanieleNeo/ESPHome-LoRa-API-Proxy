#!/usr/bin/env python3
"""Real Noise-C/Python interop; requires ESPHome fork headers + native library.
No stubs, no automatic downloads, no fallback. Set LAP_NOISE_C_CFLAGS and
LAP_NOISE_C_LIBS (e.g. -I/path/include and /path/libnoiseprotocol.a ...).
Use a native Linux build of the same fork/revision as ESPHome, not stock old noise-c.
"""
import argparse, base64, os, pathlib, random, select, shlex, socket, struct, subprocess, sys, tempfile, time
from cryptography.hazmat.primitives.asymmetric import ec
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
import ota_upload as u
from ota_prepare_upload import prepare


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--sanitize',action='store_true');p.add_argument('--server',type=pathlib.Path,help='prebuilt native lap_noise_real executable');args=p.parse_args()
    from noise.connection import NoiseConnection  # real dependency; no fallback
    if args.server and args.sanitize:p.error('--sanitize must be set at native CMake build time when --server is used')
    if args.server and not args.server.is_file():p.error('--server does not exist')
    cflags=shlex.split(os.environ.get('LAP_NOISE_C_CFLAGS',''))
    libs=shlex.split(os.environ.get('LAP_NOISE_C_LIBS',''))
    if not args.server and (not cflags or not libs):p.error('set LAP_NOISE_C_CFLAGS and LAP_NOISE_C_LIBS to the real ESPHome fork')
    with tempfile.TemporaryDirectory() as d:
        t=pathlib.Path(d);key=ec.generate_private_key(ec.SECP256R1());image=random.Random(817).randbytes(65549)
        (t/'image').write_bytes(image);(t/'base').write_bytes(image[:-20]+b'x'*20)
        data=prepare(t/'image','esp32-s3-devkitc-1','02:00:00:00:00:01',42,key,t/'base')
        (t/'bundle').write_bytes(data)
        from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
        (t/'pub').write_bytes(key.public_key().public_bytes(Encoding.X962,PublicFormat.UncompressedPoint))
        flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie'] if args.sanitize else ['-O2']
        server = args.server.resolve() if args.server else t/'test'
        if not args.server:
            subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-DLAP_NOISE_REAL_HOST_TEST',*flags,*cflags,'-I'+str(root/'tests/sim/stubs'),str(root/'tests/test_ota_supervisor.cpp'),'-pthread','-lcrypto',*libs,'-o',str(t/'test')],check=True)
        with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
        proc=subprocess.Popen([str(server),str(t/'bundle'),str(t/'pub'),str(t),f'noise:{port}'],stdout=subprocess.PIPE,text=True)
        psk=bytes(range(1,33))
        def raw():return socket.create_connection(('127.0.0.1',port),timeout=3)
        def connect(k=psk):return u.connect('127.0.0.1',port,k,timeout=3)
        def wait():time.sleep(.7) # server reconnect backoff
        def refused(f):
            try:f()
            except TimeoutError:raise # a hang is not a successful rejection
            except (OSError, ValueError, RuntimeError):return
            raise AssertionError('unauthorized operation accepted')
        def wrong_key():
            with connect(bytes(range(2,34))) as c:u.request(c,b'\x01'+struct.pack('<I',len(data)))
        def wrong_prologue():
            with raw() as s:
                n=NoiseConnection.from_name(b'Noise_NNpsk0_25519_ChaChaPoly_SHA256');n.set_as_initiator();n.set_psks(psk=psk);n.set_prologue(b'wrong');n.start_handshake();msg=bytes(n.write_message());s.sendall(b'\x01'+struct.pack('>H',len(msg))+msg);u.read_exact(s,3)
        def bad_record():
            with raw() as s:s.sendall(b'\x01\xff\xff');u.read_exact(s,1)
        def replay():
            with connect() as c:
                body=b'\x01'+struct.pack('<I',len(data));sealed=bytes(c.noise.encrypt(struct.pack('>I',len(body))+body));c._send(sealed);assert c.recv(1)==b'\0';c._send(sealed);refused(lambda:c.recv(1))
            wait()
            with connect() as c:
                c._send(sealed);refused(lambda:c.recv(1))
        def tamper():
            with connect() as c:
                body=b'\x01'+struct.pack('<I',len(data));sealed=bytearray(c.noise.encrypt(struct.pack('>I',len(body))+body));sealed[-1]^=1;c._send(sealed);refused(lambda:c.recv(1))
        try:
            if not select.select([proc.stdout], [], [], 10)[0]:
                raise TimeoutError('native server did not announce readiness')
            assert proc.stdout.readline().strip()==f'READY {port}', 'native server did not announce expected port'
            for f in (wrong_key,wrong_prologue,bad_record):refused(f);wait();assert not (t/'published.bundle').exists()
            for f in (tamper,replay):f();wait();assert not (t/'published.bundle').exists()
            # Exercise the production CLI, not a second upload implementation.
            (t/'psk').write_text(base64.b64encode(psk).decode('ascii'))
            subprocess.run([sys.executable,str(root/'tools/ota_upload.py'),'--host','127.0.0.1','--port',str(port),'--key-file',str(t/'psk'),'--bundle',str(t/'bundle')],check=True,timeout=15)
            wait();assert (t/'published.bundle').read_bytes()==data
            with connect() as c:u.request(c,b'\x01'+struct.pack('<I',len(data)));u.request(c,b'\x02'+struct.pack('<I',0)+data[:10])
            wait();assert (t/'published.bundle').read_bytes()==data
            def bad_bundle():
                b=bytearray(data);b[144]^=1;(t/'bad').write_bytes(b)
                with connect() as c:u.upload(c,t/'bad')
            refused(bad_bundle);wait();assert (t/'published.bundle').read_bytes()==data
            with connect() as c:
                u.request(c,b'\x01'+struct.pack('<I',len(data)))
                c.sendall(struct.pack('>I',4102))
                refused(lambda:c.recv(1))
            wait();assert (t/'published.bundle').read_bytes()==data
            with connect() as c:refused(lambda:u.request(c,b'\x05'))
            wait();assert (t/'published.bundle').read_bytes()==data
            print('PASS: production CLI, oversized application frame and unauthorized opcode; published bundle preserved')
            (t/'stop-noise').touch();out,_=proc.communicate(timeout=10);print(out,end='');assert proc.returncode==0
            print('PASS: wrong key/prologue, malformed/tampered/replayed records and interrupted or invalid signed upload; actual TCP interop')
        finally:
            if proc.poll() is None:proc.kill();proc.wait()

if __name__=='__main__':main()
