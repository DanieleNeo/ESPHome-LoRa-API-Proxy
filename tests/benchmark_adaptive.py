"""Production LZSS selector vs host raw LZMA/DEFLATE; synthetic fixtures, no target timing."""
import pathlib, subprocess, tempfile, os, lzma, zlib
root=pathlib.Path(__file__).resolve().parent
try:
    import lz4.block as lz4
except ImportError:
    lz4=None
with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/'samples'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-DADAPTIVE_BENCHMARK',str(root/'compression_samples.cpp'),'-o',str(exe)],check=True)
    rows=subprocess.check_output([str(exe)],text=True).splitlines()
filters=[{'id':lzma.FILTER_LZMA1,'dict_size':4096,'lc':3,'lp':0,'pb':2}]
print('Synthetic serialized samples. Bytes include 4-byte compression envelope; raw fallback has no envelope. SF9/BW125/CR4/5/P8: sum of packet airtime including RF overhead and budget margin; excludes ACK, retries and gaps.')
print('sample | raw B | selected B | LZMA1 B | DEFLATE B | LZ4 B | SF7 raw/selected ms | SF9 raw/selected ms | SF10 raw/selected ms')
for row in rows:
    name,h,*nums=row.split(); raw=bytes.fromhex(h);v=list(map(int,nums))
    z=zlib.compressobj(6,zlib.DEFLATED,-15);df=z.compress(raw)+z.flush();assert zlib.decompress(df,-15)==raw
    l=lzma.compress(raw,format=lzma.FORMAT_RAW,filters=filters);assert lzma.decompress(l,format=lzma.FORMAT_RAW,filters=filters)==raw
    l4='n/a'
    if lz4:
        q=lz4.compress(raw,store_size=False);assert lz4.decompress(q,uncompressed_size=len(raw))==raw;l4=str(len(q)+4)
    print(f'{name} | {len(raw)} | {v[3]} | {len(l)+4} | {len(df)+4} | {l4} | {v[1]}/{v[2]} | {v[4]}/{v[5]} | {v[7]}/{v[8]}')
