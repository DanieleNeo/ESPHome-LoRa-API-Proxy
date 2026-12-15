#!/usr/bin/env python3
"""Independent 4 KiB sectors, including 5 B/record and raw fallback.
The executable is a host binary, not an ESP32 firmware. No RF measurement.
"""
import csv, ctypes as C, ctypes.util, lzma, pathlib, random, subprocess, sys, tempfile, time, zlib
sys.dont_write_bytecode=True
root=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from ota_compress import lz4_encoder, BLOCK, HEADER, RECORD

def deflate(b):
    z=zlib.compressobj(9,zlib.DEFLATED,-12);return z.compress(b)+z.flush()

def lzma4k(b):
    return lzma.compress(b,format=lzma.FORMAT_RAW,filters=[{'id':lzma.FILTER_LZMA2,'dict_size':4096,'preset':9}])

def zstd_encoder():
    lib=C.CDLL(ctypes.util.find_library('zstd'))
    f=lib.ZSTD_compress;f.argtypes=[C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_int];f.restype=C.c_size_t
    err=lib.ZSTD_isError;err.argtypes=[C.c_size_t];err.restype=C.c_uint
    def encode(b):
        dst=C.create_string_buffer(8192);n=f(dst,len(dst),b,len(b),19)
        if err(n):raise RuntimeError('zstd error')
        return dst.raw[:n]
    return encode

with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/'fixture'
    subprocess.run(['g++','-std=c++17','-Os','-s','-I'+str(root),str(root/'tests/entity_wire_fixture.cpp'),'-o',str(exe)],check=True)
    rng=random.Random(805)
    datasets={'host_cpp_elf':exe.read_bytes(),'synthetic_mixed':b''.join(rng.randbytes(4096) if i%4==0 else bytes((j//32+i)%256 for j in range(4096)) for i in range(256))+rng.randbytes(37),'synthetic_random':rng.randbytes(1024*1024)}
    methods={'LZ4-HC12':lz4_encoder(),'DEFLATE-9':deflate,'LZMA2-4KiB':lzma4k,'Zstd-19':zstd_encoder()}
    writer=csv.writer(sys.stdout);writer.writerow(['dataset','algorithm','original_bytes','payload_bytes','package_bytes','package_pct','compressed_sectors','encode_ms_host'])
    for name,image in datasets.items():
        for algo,fn in methods.items():
            start=time.perf_counter();payload=packed=0;blocks=0
            for i in range(0,len(image),BLOCK):
                b=image[i:i+BLOCK];z=fn(b);use=len(z)+RECORD.size<len(b);payload+=len(z) if use else len(b);packed+=use;blocks+=1
            total=payload+HEADER.size+blocks*RECORD.size
            writer.writerow([name,algo,len(image),payload,total,round(100*total/len(image),3),packed,round((time.perf_counter()-start)*1000,1)])
