#!/usr/bin/env python3
"""Build a single immutable OTA bundle from a signed manifest and target/base.
Publish to a local filesystem atomically; this is not a gateway upload service.
"""
import argparse, hashlib, os, pathlib, struct, tempfile
from ota_delta import pack

def bundle(manifest, image, base=None):
    if len(manifest)!=192 or manifest[:8]!=b'LAPOTA01' or struct.unpack_from('<I',manifest,70)[0]!=len(image) or manifest[74:106]!=hashlib.sha256(image).digest():
        raise ValueError('manifest does not identify target image')
    full,_=pack(None,image)
    delta,_=pack(base,image) if base is not None else (b'',{})
    return struct.pack('<8sII',b'LAPBND01',len(full),len(delta))+manifest+full+delta

def publish(path, data):
    tmp=None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as f:
            tmp=f.name;f.write(data);f.flush();os.fsync(f.fileno())
        os.replace(tmp,path)
        # POSIX durable directory entry. On Windows publication is atomic but
        # the same directory fsync contract is not provided here.
        if os.name=='posix':
            fd=os.open(path.parent,os.O_RDONLY|os.O_DIRECTORY)
            try:os.fsync(fd)
            finally:os.close(fd)
    finally:
        if tmp and os.path.exists(tmp):os.unlink(tmp)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('manifest','image','out'):p.add_argument('--'+arg,type=pathlib.Path,required=True)
    p.add_argument('--base',type=pathlib.Path);a=p.parse_args()
    if a.out.resolve() in [x.resolve() for x in (a.manifest,a.image,a.base) if x]:p.error('output must differ from inputs')
    try:data=bundle(a.manifest.read_bytes(),a.image.read_bytes(),a.base.read_bytes() if a.base else None);publish(a.out,data)
    except (ValueError,OSError) as exc:p.error(str(exc))
    print(f'{len(data)} bytes; bundle published')
if __name__=='__main__':main()
