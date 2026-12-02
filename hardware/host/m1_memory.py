"""
Memory report of the m1_textmatch firmware from the linker map: RAM per memory range, and the bytes that each
part of the application occupies (object file x section), grouped into radar chain / M1 matcher / model /
RTOS+drivers. These are the "memory" figures of README experiment E1 (measured, not estimated: they are what the
linker placed).

  python host/m1_memory.py                                   # firmware/build/m1_textmatch_aop.release.map
  python host/m1_memory.py --map other.map --json out.json
"""
import argparse
import collections
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_MAP = os.path.join(os.path.dirname(HERE), 'results', 'memory', 'm1_textmatch_aop.release.map')

MEM = re.compile(r'^\s+(M4F_\w+)\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+([0-9a-f]{8})')
ENTRY = re.compile(r'^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(\S+?\.(?:obj|o|lib\s*:\s*\S+))\s+\((\S+)\)')

GROUPS = [
    ('M1 encoder weights + bias + requant (model_weights.h)', lambda o, s: o == 'model.obj' and 'rodata' in s),
    ('M1 encoder code + arena + scratch (model.c)', lambda o, s: o == 'model.obj'),
    ('self-test vector (diagnostic, removable)', lambda o, s: 'model_test' in s),
    ('M1 window buffers: ring, window, gate scratch, int8 input (.gestbuf)', lambda o, s: o == 'm1.obj' and 'gestbuf' in s),
    ('M1 label bank (32 x 64 float + names)', lambda o, s: o == 'm1.obj' and 'gM1Bank' in s),
    ('M1 matcher: tasks, stacks, CLI, telemetry (m1.c, m1_core.c)', lambda o, s: o in ('m1.obj', 'm1_core.obj')),
    ('INA228 energy measurement (ina_meas.c)', lambda o, s: o == 'ina_meas.obj'),
    ('preprocessing: ring, noise gate (gest_core.c)', lambda o, s: o == 'gest_core.obj'),
    ('CMSIS-NN kernels (library)', lambda o, s: 'cmsisnn' in o),
    ('radar chain: HWA micro-Doppler, EDMA, SPI, CLI (udop_*.c)', lambda o, s: o.startswith('udop_')),
    ('FreeRTOS, drivers, mmWave link, libc, diag', lambda o, s: True),
]


def parse(path):
    mem, items = {}, []
    for line in open(path, encoding='utf-8', errors='replace'):
        m = MEM.match(line)
        if m:
            mem[m[1]] = dict(length=int(m[3], 16), used=int(m[4], 16), unused=int(m[5], 16))
            continue
        m = ENTRY.match(line)
        if m:
            obj = m[3].split(':')[-1].strip() if ':' in m[3] else m[3]
            if '.lib' in m[3]:
                obj = m[3].split()[0]
            items.append((obj, m[4], int(m[2], 16)))
    return mem, items


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--map', default=DEFAULT_MAP)
    ap.add_argument('--json')
    args = ap.parse_args()
    mem, items = parse(args.map)
    total = sum(v['length'] for v in mem.values())
    used = sum(v['used'] for v in mem.values())
    print(f'{os.path.basename(args.map)}')
    for k, v in mem.items():
        print(f"  {k:<10} {v['used'] / 1024:7.1f} KB used of {v['length'] / 1024:6.1f} KB")
    print(f'  total      {used / 1024:7.1f} KB used of {total / 1024:6.1f} KB M4F RAM (code, constants and data all in RAM)')
    by = collections.OrderedDict((g, 0) for g, _ in GROUPS)
    for obj, sec, size in items:
        o = os.path.basename(obj)
        for g, f in GROUPS:
            if f(o, sec):
                by[g] += size
                break
    print('by component (bytes placed by the linker):')
    for g, b in by.items():
        print(f'  {b / 1024:7.1f} KB  {g}')
    m1 = sum(b for g, b in by.items() if g.startswith('M1') or g.startswith('CMSIS'))
    print(f'  => M1 inference (encoder + kernels + matcher + bank + buffers, no self-test vector): {m1 / 1024:.1f} KB')
    if args.json:
        json.dump(dict(memory=mem, components=by, m1_total_bytes=m1), open(args.json, 'w'), indent=1)


if __name__ == '__main__':
    main()
