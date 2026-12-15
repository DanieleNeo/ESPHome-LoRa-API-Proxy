#!/usr/bin/env python3
"""Offline reference delta builder. Original target must be signed separately.
LAPDLT01: base size, target size, base SHA256; records (output len, payload len,
codec) and payload. No radio/runtime integration. Immutable exact base required.
"""
import argparse, hashlib, lzma, pathlib, struct, os, tempfile
from collections import defaultdict
BLOCK=4096
HEADER=struct.Struct('<8sII32s')
RECORD=struct.Struct('<HHB')
FILTER=[{'id':lzma.FILTER_LZMA1,'dict_size':4096,'lc':3,'lp':0,'pb':2,'preset':9}]
def compress(b):
    return lzma.compress(b,format=lzma.FORMAT_RAW,filters=FILTER)
def index_base(base):
    # Sparse candidate table, bounded per key. A same-offset candidate is also
    # tried; incompressible/very repetitive input cannot cause unbounded search.
    idx=defaultdict(list)
    for i in range(0,len(base)-7,4):
        a=idx[base[i:i+8]]
        if len(a)<8:a.append(i)
    return idx
def instructions(base,idx,b,offset):
    out=bytearray();lit=bytearray();i=0
    def flush():
        if lit:out.extend(struct.pack('<BH',0,len(lit)));out.extend(lit);lit.clear()
    while i<len(b):
        key=bytes(b[i:i+8]);best=0;src=0
        if len(key)==8:
            cand=idx.get(key,[])
            if base[offset+i:offset+i+8]==key:cand=[offset+i,*cand]
            for k in cand:
                maxlen=min(len(b)-i,len(base)-k);n=8
                while n+32<=maxlen and b[i+n:i+n+32]==base[k+n:k+n+32]:n+=32
                while n<maxlen and b[i+n]==base[k+n]:n+=1
                if n>best:best,src=n,k
                if n==len(b)-i:break
        if best>=8:
            flush();out.extend(struct.pack('<BHI',1,best,src));i+=best
        else:lit.append(b[i]);i+=1
    flush();return bytes(out)
def pack(base,target):
    if not 0<len(target)<=0xffffffff or (base is not None and not 0<len(base)<=0xffffffff):raise ValueError('invalid image length')
    idx=index_base(base) if base is not None else None
    out=bytearray(HEADER.pack(b'LAPDLT01',len(base) if base is not None else 0,len(target),hashlib.sha256(base).digest() if base is not None else bytes(32)));counts={0:0,2:0,3:0,4:0}
    for off in range(0,len(target),BLOCK):
        b=target[off:off+BLOCK];delta=instructions(base,idx,b,off) if base is not None else None
        candidates=[(0,b),(2,compress(b))]
        if delta is not None and len(delta)<=BLOCK:
            candidates.extend([(3,delta),(4,struct.pack('<H',len(delta))+compress(delta))])
        codec,p=min(candidates,key=lambda x:len(x[1]));counts[codec]+=1
        out.extend(RECORD.pack(len(b),len(p),codec));out.extend(p)
    return bytes(out),counts
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--base',type=pathlib.Path,help='omit for full RAW/LZMA package');p.add_argument('--image',type=pathlib.Path,required=True);p.add_argument('--out',type=pathlib.Path,required=True);a=p.parse_args()
    if a.out.resolve() in (a.base.resolve() if a.base else None,a.image.resolve()):p.error('output must differ from inputs')
    data,counts=pack(a.base.read_bytes() if a.base else None,a.image.read_bytes());tmp=None
    try:
        with tempfile.NamedTemporaryFile(dir=a.out.parent,delete=False) as f:tmp=f.name;f.write(data)
        os.replace(tmp,a.out)
    finally:
        if tmp and os.path.exists(tmp):os.unlink(tmp)
    print(f'{len(data)} package bytes; codec counts {counts}')
if __name__=='__main__':main()
