#!/usr/bin/env python3
import csv, pathlib, random, subprocess, sys, tempfile
sys.dont_write_bytecode=True
root=pathlib.Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'tools'))
from ota_delta import compress,pack
with tempfile.TemporaryDirectory() as d:
 exe=pathlib.Path(d)/'fixture';subprocess.run(['g++','-std=c++17','-Os','-s','-I'+str(root),str(root/'tests/entity_wire_fixture.cpp'),'-o',str(exe)],check=True)
 rng=random.Random(806);mixed=b''.join(rng.randbytes(4096) if i%4==0 else bytes((j//32+i)%256 for j in range(4096)) for i in range(256))+rng.randbytes(37)
 writer=csv.writer(sys.stdout);writer.writerow(['dataset','method','block_bytes','original_bytes','package_bytes','pct'])
 for name,data in [('host_elf',exe.read_bytes()),('synthetic_mixed',mixed)]:
  for n in [1024,2048,4096,8192,16384]:
   size=12+sum(5+min(len(b),len(compress(b))) for i in range(0,len(data),n) for b in [data[i:i+n]])
   writer.writerow([name,'LZMA1-dict4k',n,len(data),size,round(size/len(data)*100,3)])
 old=rng.randbytes(1024*1024);new=bytearray(b'abc'+old+bytes(34))
 for i in range(0,256,11):new[i*4096:(i+1)*4096]=bytes([i])*4096 if i%2 else rng.randbytes(4096)
 for i in range(5,256,13):new[i*4096+30:i*4096+130]=bytes([i])*100
 pkg,counts=pack(old,bytes(new));writer.writerow(['synthetic_shifted','delta+LZMA1',4096,len(new),len(pkg),round(len(pkg)/len(new)*100,3)])
