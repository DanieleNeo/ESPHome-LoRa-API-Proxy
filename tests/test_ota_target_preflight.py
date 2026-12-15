from pathlib import Path
import sys,tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from ota_target_preflight import check
base='''# Name, Type, SubType, Offset, Size, Flags
nvs,data,nvs,0x9000,0x6000,
otadata,data,ota,0xf000,0x2000,
app0,app,ota_0,0x20000,2M,
app1,app,ota_1,0x220000,2M,
lap_bundle_a,data,0x40,0x420000,1M,
lap_bundle_b,data,0x40,0x520000,1M,
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'partitions.csv'
 def run(text=base,role='gateway',flash=8*1048576,image=2*1048576,bundle=1048576):
  p.write_text(text);return check(p,role,flash,image,bundle)
 assert run()==6
 assert run('\n'.join(base.splitlines()[:5]),role='node')==4
 cases=[dict(flash=4*1048576),dict(image=2*1048576+1),dict(bundle=1048577),dict(text=base.replace('0x520000','0x421000')),dict(text=base.replace('0x520000','')),dict(text=base.replace('lap_bundle_b','lap_bundle_a')),dict(text=base.replace('0x220000','0x221000'))]
 for args in cases:
  try:run(**args)
  except ValueError:pass
  else:raise AssertionError(args)
 print('PASS: resolved gateway/node layouts; missing, overlap, alignment, capacity, flash size, and duplicate partition rejected')
