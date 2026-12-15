#!/usr/bin/env python3
"""Offline checks for a resolved ESP-IDF partition CSV; never flashes a device."""
import argparse
import csv
from pathlib import Path


def number(s):
    s = s.strip().upper()
    if s.endswith(('K', 'M')):
        return int(s[:-1], 0) * (1024 if s[-1] == 'K' else 1048576)
    return int(s, 0)


def check(path, role, flash, image, bundle=0):
    if flash <= 0 or image <= 0 or role not in ('gateway', 'node'):
        raise ValueError('invalid flash/image size or role')
    parts = {}
    for row in csv.reader(Path(path).read_text().splitlines()):
        if not row or not row[0].strip() or row[0].lstrip().startswith('#'):
            continue
        if len(row) not in (5, 6):
            raise ValueError('expected resolved partition CSV with five or six columns')
        name, kind, subtype, offset, size = (x.strip() for x in row[:5])
        flags = set(row[5].strip().split(':')) if len(row) == 6 else set()
        if name in parts or not offset:
            raise ValueError('duplicate label or unresolved offset: ' + name)
        off, size = number(offset), number(size)
        kind = {'0x00':'app','0x0':'app','0':'app','0x01':'data','0x1':'data','1':'data'}.get(kind,kind)
        if off < 0x9000 or size <= 0 or off % (65536 if kind == 'app' else 4096) or size % 4096 or off + size > flash:
            raise ValueError('invalid bounds/alignment: ' + name)
        parts[name] = (kind, subtype, off, size, flags)
    ordered = sorted(parts.values(), key=lambda p:p[2])
    if any(a[2]+a[3] > b[2] for a,b in zip(ordered,ordered[1:])):
        raise ValueError('overlapping partitions')
    def require(kind, subtypes, minimum, label=None):
        candidates = [p for n,p in parts.items() if (label is None or n == label) and p[0] == kind and p[1] in subtypes and p[3] >= minimum]
        if len(candidates) != 1:
            raise ValueError('missing, ambiguous or undersized partition: ' + (label or '/'.join(subtypes)))
        return candidates[0]
    require('data',('ota','0x00','0x0','0'),8192)
    require('data',('nvs','0x02','0x2','2'),12288)
    for i in range(2):
        require('app',(f'ota_{i}',hex(16+i),str(16+i)),image)
    if role == 'gateway':
        if bundle <= 0:
            raise ValueError('gateway requires maximum bundle byte count')
        for name in ('lap_bundle_a','lap_bundle_b'):
            require('data',('0x40','64'),bundle,name)
    return len(parts)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--partitions',required=True,type=Path)
    p.add_argument('--role',required=True,choices=('gateway','node'))
    p.add_argument('--flash',required=True,type=number)
    p.add_argument('--image',required=True,type=number,help='maximum application image size')
    p.add_argument('--bundle',default=0,type=number)
    a=p.parse_args()
    try:
        n=check(a.partitions,a.role,a.flash,a.image,a.bundle)
    except (ValueError,OSError) as exc:
        p.exit(2,f'FAIL: {exc}\n')
    print(f'PASS: {n} partition entries; static layout only, not target qualification')

if __name__=='__main__':
    main()
