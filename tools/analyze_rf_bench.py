#!/usr/bin/env python3
"""Parse RF-BENCH v1 ESPHome log. No nonstandard dependencies.
Usage: python tools/analyze_rf_bench.py gateway.log [--out results]
Only complete 141-bin traces are used for RSSI comparisons; timings and traces
are separate, and missing records are reported, never synthesized.
"""
import argparse
import csv
import re
import statistics
from pathlib import Path

CASES = {"LORA_BASE_RC": 1, "LORA_HF_RC_MS": 1, "LORA_HF_RC": 1, "LORA_HF_XOSC": 1,
         "LORA_FAST_XOSC": 3, "GFSK_XOSC_1": 3, "GFSK_XOSC_4": 3,
         "GFSK_XOSC_8": 3, "GFSK_XOSC_16": 3, "GFSK_XOSC_32": 3, "GFSK_SETTLE_8": 3, "GFSK_REF_8": 3}
METRICS = ("busy_wait", "spi_frame", "standby", "clear_irq", "frequency", "set_rx", "rssi_read",
           "retune", "bin", "loop_slice", "loop_gap", "sample_spacing", "actual_settle", "statistics")

def decode(chunks):
    if set(chunks) != set(range(1, 7)):
        return None
    rows, tag, seq = [], None, None
    try:
        for i in range(1, 7):
            b, s, f, step, n, payload = chunks[i].split(':')
            b, s, f, step, n = map(int, (b, s, f, step, n))
            if i == 1:
                tag, seq = b, s
            if (b, s) != (tag, seq) or not (1 <= b <= 0xffffffff and 1 <= s <= 3):
                return None
            if f != 863000 + len(rows)*50 or step != 50 or n != (24 if i < 6 else 21) or len(payload) != n*8:
                return None
            raw = bytes.fromhex(payload)
            if len(raw) != n*4:
                return None
            for j in range(n):
                mean, peak, floor, occ = raw[j*4:j*4+4]
                if peak > mean or occ > 100:
                    return None
                rows.append((f+j*50, -mean/2, -peak/2, -floor/2, occ))
    except (ValueError, TypeError):
        return None
    return rows if len(rows) == 141 else None

def parse(text):
    runs = []
    run = None
    for line in text.splitlines():
        line = re.sub(r'\x1b\[[0-9;]*m', '', line)
        m = re.search(r'RF_BENCH_(BEGIN|RESULT|METRIC|TRACE|REPORT|END)\s+(.*)', line)
        if not m:
            continue
        kind, rest = m.groups()
        d = dict(re.findall(r'(\w+)=([^\s]+)', rest))
        if kind == 'BEGIN':
            run = {'begin': d, 'end': {}, 'results': {}, 'metrics': {}, 'chunks': {}, 'reports': {}}
            runs.append(run)
        if run is None:
            # A log stream may start after the BEGIN record. Mark it incomplete.
            run = {'begin': {}, 'end': {}, 'results': {}, 'metrics': {}, 'chunks': {}, 'reports': {}}
            runs.append(run)
        if kind == 'END':
            run['end'] = d
        elif kind not in ('BEGIN',):
            try:
                key = (d['case'], int(d['repeat']))
                if key[0] not in CASES or not 1 <= key[1] <= CASES[key[0]]:
                    continue
                if kind == 'RESULT' and int(d['bins']) == 141 and int(d['elapsed_us']) > 0:
                    run['results'][key] = d
                elif kind == 'METRIC' and d['metric'] in METRICS:
                    run['metrics'].setdefault(key, {})[d['metric']] = d
                elif kind == 'TRACE':
                    run['chunks'].setdefault(key, {})[int(d['chunk'])] = d['data']
                elif kind == 'REPORT':
                    run['reports'][key] = d
            except (KeyError, ValueError):
                continue
    return runs

def write_csv(path, fields, rows):
    with path.open('w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(fields)
        w.writerows(rows)

def analyze(run, folder):
    folder.mkdir(parents=True, exist_ok=True)
    results = run['results']
    traces = {key: decoded for key, chunks in run['chunks'].items() if (decoded := decode(chunks)) is not None}
    print('End:', run['end'] or 'MISSING')
    print(f'Complete timing records: {len(results)}/{sum(CASES.values())}; complete traces: {len(traces)}/{sum(CASES.values())}')
    print('Case                        N     median ms      min ms      max ms    FPS')
    summary = []
    for case, expected in CASES.items():
        values = [int(d['elapsed_us'])/1000 for (c, _), d in results.items() if c == case]
        if not values:
            print(f'{case:25}  0/{expected}   MISSING')
            continue
        med = statistics.median(values)
        row = (case, len(values), expected, med, min(values), max(values), 1000/med)
        summary.append(row)
        print(f'{case:25} {len(values):2}/{expected} {med:12.3f} {min(values):11.3f} {max(values):11.3f} {1000/med:7.2f}')
    write_csv(folder/'summary.csv', ('case','runs','expected','median_ms','min_ms','max_ms','acquisition_fps'), summary)
    write_csv(folder/'runs.csv', ('case','repeat','bins','samples','elapsed_us','settle_us','spacing_us','bw_hz','heap_free','complete_trace','metric_count'),
              [(c,r,*[d.get(k,'') for k in ('bins','samples','elapsed_us','settle_us','spacing_us','bw_hz','heap_free')], (c,r) in traces,len(run['metrics'].get((c,r),{}))) for (c,r),d in results.items()])
    write_csv(folder/'metrics.csv', ('case','repeat','metric','n','min_us','mean_us','max_us','total_us'),
              [(c,r,m,*[d.get(k,'') for k in ('n','min_us','mean_us','max_us','total_us')]) for (c,r), metrics in run['metrics'].items() for m,d in metrics.items()])
    write_csv(folder/'traces.csv', ('case','repeat','frequency_khz','mean_dbm','peak_dbm','p10_dbm','occupancy_pct'),
              [(c,r,*row) for (c,r), rows in traces.items() for row in rows])
    # Compare median RSSI per frequency to the slower GFSK reference, not a
    # calibrated RF source. On-air signals may have changed between runs.
    ref = [rows for (c,_), rows in traces.items() if c == 'GFSK_REF_8']
    if ref:
        out=[]
        for case in CASES:
            if not (case.startswith('GFSK_XOSC') or case=='GFSK_SETTLE_8'): continue
            candidate=[rows for (c,_), rows in traces.items() if c==case]
            if not candidate: continue
            diffs=[abs(statistics.median(r[i][1] for r in candidate)-statistics.median(r[i][1] for r in ref)) for i in range(141)]
            out.append((case,len(candidate),len(ref),statistics.median(diffs),max(diffs)))
        write_csv(folder/'relative_rssi.csv', ('case','candidate_runs','reference_runs','median_abs_delta_db','max_abs_delta_db'), out)
    print('CSV output:', folder)
    print('FPS = acquisition only, not sustained HA refresh. RSSI comparisons are uncalibrated.')

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('log',type=Path);ap.add_argument('--out',type=Path,default=Path('rf-bench-results'))
    args=ap.parse_args();runs=parse(args.log.read_text(encoding='utf-8',errors='replace'))
    if not runs:
        ap.error('No RF_BENCH records found')
    for i,run in enumerate(runs,1):
        print(f'\n=== Benchmark session {i} ===');analyze(run,args.out/f'run-{i:02d}')
if __name__=='__main__':main()
