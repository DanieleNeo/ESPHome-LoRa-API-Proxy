"""Host-only, reproducible compression experiment. Does not change the radio wire."""
import lzma, math, os, pathlib, subprocess, tempfile, zlib
try:
    import lz4.block as lz4
except ImportError:
    lz4 = None
root = pathlib.Path(__file__).resolve().parent
filters = [{'id': lzma.FILTER_LZMA1, 'dict_size': 4096, 'lc': 3, 'lp': 0, 'pb': 2}]

def air(n):
    # SF9/BW125/CR4/5/P8, same formula/margin as channel.h.
    return sum(math.ceil((8+4.25+8+5*max(0, math.ceil((8*(min(160,n-i)+34)-36+44)/36)))*4.096)+10 for i in range(0,n,160))

with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/'samples'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2',str(root/'compression_samples.cpp'),'-o',str(exe)],check=True)
    rows=subprocess.check_output([str(exe)],text=True).splitlines()
print('Synthetic codec fixtures; lengths include hypothetical 3-byte compressed envelope (codec ID + decoded length). No compression for raw fallback.')
print('Sample | raw | XZ | raw LZMA1 (4 KiB dict) | raw DEFLATE | LZ4 block | best candidate | raw airtime ms | best airtime ms')
for row in rows:
    name,h=row.split(); raw=bytes.fromhex(h)
    comp=zlib.compressobj(6,zlib.DEFLATED,-15);df=comp.compress(raw)+comp.flush();assert zlib.decompress(df,-15)==raw
    l=lzma.compress(raw,format=lzma.FORMAT_RAW,filters=filters);assert lzma.decompress(l,format=lzma.FORMAT_RAW,filters=filters)==raw
    x=lzma.compress(raw,format=lzma.FORMAT_XZ,preset=0);assert lzma.decompress(x)==raw
    sizes={'raw':len(raw),'XZ':len(x)+3,'LZMA1':len(l)+3,'DEFLATE':len(df)+3}
    if lz4:
        l4=lz4.compress(raw,store_size=False);assert lz4.decompress(l4,uncompressed_size=len(raw))==raw;sizes['LZ4']=len(l4)+3
    best=min(sizes,key=lambda k:(air(sizes[k]),sizes[k]))
    print(f'{name} | {len(raw)} | {sizes["XZ"]} | {sizes["LZMA1"]} | {sizes["DEFLATE"]} | {sizes.get("LZ4","n/a")} | {best} | {air(len(raw))} | {air(sizes[best])}')
