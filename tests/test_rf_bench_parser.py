"""Synthetic parser fixtures; not hardware benchmark measurements."""
from pathlib import Path
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from analyze_rf_bench import parse, decode, analyze
chunks={i:f'1234:1:{863000+(i-1)*1200}:50:{24 if i<6 else 21}:'+('c8c6ca00'*(24 if i<6 else 21)) for i in range(1,7)}
assert len(decode(chunks))==141
assert decode({k:v for k,v in chunks.items() if k!=3}) is None
assert decode({**chunks,3:chunks[3].replace('1234:', '1235:')}) is None
assert decode({**chunks,6:chunks[6][:-2]+'ff'}) is None
text='RF_BENCH_BEGIN version=1\nRF_BENCH_RESULT case=GFSK_XOSC_8 repeat=1 bins=141 samples=8 elapsed_us=123456\n'
text+='\n'.join(f'[I] RF_BENCH_TRACE case=GFSK_XOSC_8 repeat=1 chunk={i} data={v}' for i,v in chunks.items())
text+='\nRF_BENCH_END reason=complete restore_ok=1\n'
runs=parse(text);assert len(runs)==1 and len(runs[0]['results'])==1 and decode(runs[0]['chunks'][('GFSK_XOSC_8',1)])==decode(chunks)
with tempfile.TemporaryDirectory() as d:
    analyze(runs[0],Path(d));assert (Path(d)/'traces.csv').read_text().count('\n')==142
assert len(parse(text+text))==2
print('PASS: RF benchmark parser separates sessions, validates coherent traces, rejects missing/mixed/bad chunks, exports CSV; synthetic data only')
