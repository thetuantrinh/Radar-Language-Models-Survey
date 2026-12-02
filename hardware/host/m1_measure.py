"""
E1 (latency) + E2 (energy) measurement sequence for the m1_textmatch firmware, and its evaluation with
uncertainties (GUM: Type A from repetitions, Type B from instrument specifications, Welch-Satterthwaite).

  python host/m1_measure.py --port COM3                       # full sequence, ~10 min
  python host/m1_measure.py --port COM3 --reps 10 --T 10000
  python host/m1_measure.py --analyze results/run_20261120_101500   # re-evaluate a saved run

Prerequisites (README, experiment E1/E2): firmware flashed, functional mode, the hand OUT of the beam (static scene),
board powered from a stable supply, 10 min warm-up. Writes results/run_<time>/: raw.log (every UART line),
steps.json (parsed answers) and summary.json + summary.tex (numbers for the manuscript).

Type B inputs below are ASSUMPTIONS until checked against the INA228 datasheet (SBOS938) and the EVM BOM /
schematic (shunt part numbers): edit TYPE_B, then run --analyze again.
"""
import argparse
import datetime
import json
import math
import os
import re
import statistics as st
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# relative standard uncertainties (1 sigma); rectangular half-widths a are entered as a / sqrt(3)
TYPE_B = {
    'ina_gain':      (0.0005 / math.sqrt(3), 'INA228 shunt-voltage gain error, +-0.05 % (datasheet max; verify)'),
    'shunt_tol':     (0.01 / math.sqrt(3),   'shunt resistor tolerance, +-1 % (assumed; check the EVM BOM)'),
    'rail_voltage':  (0.02 / math.sqrt(3),   'rail voltage vs nominal for E = Q * V_nom, +-2 % (assumed; or use VBUS)'),
}
NU_B = 50                                    # degrees of freedom of a Type B input (~10 % reliability, GUM G.4.2)

BENCH = re.compile(r'BENCH (\d+) gate (\d+) quant (\d+) net (\d+) match (\d+) total (\d+) us .*sensor (\d) raw (\d)')
ENERGY = re.compile(r'ENERGY mode (\d) T_us (\d+) N (\d+) sensor (\d)')
RAIL = re.compile(r'ENERGYRAIL (\S+) addr (\S+) Q_uC ([-\d.]+) I_mA ([-\d.]+) E_QV_mJ ([-\d.]+) E_reg_mJ ([-\d.]+) VBUS_V ([-\d.]+)')
LAT = re.compile(r'LATENCY (.+?)\s{2,}\s*(\d+)\s+(\d+|-)\s+(\d+|-)\s+(\d+|-)\s+(\d+|-)')


def parse_energy(lines):
    e = None
    for l in lines:
        m = ENERGY.search(l)
        if m:
            e = dict(mode=int(m[1]), T_s=int(m[2]) * 1e-6, N=int(m[3]), sensor=int(m[4]), rails={})
        m = RAIL.search(l)
        if m and e is not None:
            e['rails'][m[1]] = dict(Q_C=float(m[3]) * 1e-6, I_A=float(m[4]) * 1e-3, E_QV_J=float(m[5]) * 1e-3,
                                    E_reg_J=float(m[6]) * 1e-3, vbus=float(m[7]))
    if e:
        e['E_J'] = sum(r['E_QV_J'] for r in e['rails'].values())
        e['P_W'] = e['E_J'] / e['T_s']
    return e


def parse_bench(lines):
    return [dict(gate=int(m[2]), quant=int(m[3]), net=int(m[4]), match=int(m[5]), total=int(m[6]),
                 sensor=int(m[7]), raw=int(m[8])) for m in (BENCH.search(l) for l in lines) if m]


def run(args):
    from m1_uart import Board
    stamp = datetime.datetime.now().strftime('%Y%m%d_%H%M%S')
    out = os.path.join(os.path.dirname(HERE), 'results', f'run_{stamp}')
    os.makedirs(out, exist_ok=True)
    log = open(os.path.join(out, 'raw.log'), 'w', encoding='utf-8')
    b = Board(args.port, args.baud, log=log)
    steps = {}

    def cmd(c, timeout=15.0):
        print('>>>', c)
        return b.command(c, timeout=timeout)

    b.drain(1.0)
    steps['status'] = cmd('m1Status')
    steps['ina'] = cmd('inaStatus')
    steps['selftest'] = cmd('m1SelfTest')
    if not any('SELFTEST PASS' in l for l in steps['selftest']):
        print('WARNING: m1SelfTest did not pass; the int8 encoder on the board differs from the PC simulator')

    # E1a: in-pipeline latency with the radar running (matcher at 10 Hz, M1 lines off)
    cmd('sensorStart 0 0 0 0') if args.start else None
    cmd('m1Cfg 1 2 10 0')
    cmd('latency reset')
    print(f'in-pipeline latency for {args.pipeline_s} s ...')
    b.drain(args.pipeline_s)
    steps['latency_pipeline'] = cmd('latency')
    # E1b: isolated benchmark, radar running, then stopped
    steps['bench_radar_on'] = parse_bench(cmd(f'm1Bench {args.bench}', timeout=120))
    cmd('sensorStop 0')
    b.drain(1.0)
    steps['bench_radar_off'] = parse_bench(cmd(f'm1Bench {args.bench}', timeout=120))

    # E2a: compute energy, radar stopped: idle / busy / full inference / encoder only
    steps['energy_off'] = []
    for r in range(args.reps):
        for mode in (0, 1, 2, 3):
            e = parse_energy(cmd(f'm1Energy {args.T} {mode}', timeout=args.T / 1000 + 20))
            e['rep'] = r
            steps['energy_off'].append(e)
            print(f"  rep {r} mode {mode}: P {e['P_W'] * 1e3:.2f} mW N {e['N']}")
    # E2b: system power in real-time operation, radar running, matcher off vs on (10 windows/s)
    cmd('sensorStart 0 0 0 0')
    b.drain(2.0)
    steps['energy_on'] = []
    for r in range(args.reps):
        for en in (0, 1):
            cmd(f'm1Cfg {en} 2 10 0')
            b.drain(0.5)
            e = parse_energy(cmd(f'm1Energy {args.T} 0', timeout=args.T / 1000 + 20))
            e.update(rep=r, matcher=en)
            steps['energy_on'].append(e)
            print(f"  rep {r} radar on, matcher {en}: P {e['P_W'] * 1e3:.2f} mW")
    cmd('m1Cfg 1 2 10 1')
    steps['bank'] = cmd('m1Bank')
    log.close()
    b.close()
    json.dump(steps, open(os.path.join(out, 'steps.json'), 'w'), indent=1)
    analyze(out)


def mean_u(xs):
    """mean, Type A standard uncertainty of the mean, dof"""
    n = len(xs)
    m = st.fmean(xs)
    s = st.stdev(xs) if n > 1 else float('nan')
    return m, s / math.sqrt(n), n - 1


def combine(value, uA, nuA, rel_b):
    """u_c with Type A (absolute) and relative Type B inputs; Welch-Satterthwaite nu_eff; k for 95 %"""
    comps = [(uA, nuA)] + [(abs(value) * r, NU_B) for r in rel_b]
    uc = math.sqrt(sum(u * u for u, _ in comps))
    den = sum((u ** 4) / nu for u, nu in comps if u > 0 and nu > 0)
    nu = uc ** 4 / den if den > 0 else float('inf')
    try:
        from scipy.stats import t
        k = float(t.ppf(0.975, nu))
    except ImportError:
        k = 2.0
    return dict(value=value, u_A=uA, nu_A=nuA, u_c=uc, nu_eff=nu, k=k, U95=k * uc)


def analyze(out):
    steps = json.load(open(os.path.join(out, 'steps.json')))
    rel_b = [v for v, _ in TYPE_B.values()]
    S = {'type_b': {k: d for k, (_, d) in TYPE_B.items()}}

    for key in ('bench_radar_off', 'bench_radar_on'):
        rows = steps[key]
        if rows:
            S[key] = {f: dict(zip(('mean_us', 'uA_us', 'dof'), mean_u([r[f] for r in rows])),
                              min_us=min(r[f] for r in rows), max_us=max(r[f] for r in rows))
                      for f in ('gate', 'quant', 'net', 'match', 'total')}
            S[key]['raw_window'] = bool(rows[0]['raw'])

    eo = steps['energy_off']
    by = {m: [e for e in eo if e['mode'] == m] for m in (0, 1, 2, 3)}
    S['power_mW'] = {name: dict(zip(('mean', 'uA', 'dof'), mean_u([e['P_W'] * 1e3 for e in by[m]])))
                     for m, name in ((0, 'idle'), (1, 'busy'), (2, 'infer'), (3, 'net'))}
    # per inference: wall-clock time from the energy runs, total and incremental (over the active-CPU baseline)
    for m, name in ((2, 'infer'), (3, 'net')):
        rows = [e for e in by[m] if e['N'] > 0]
        if not rows:
            continue
        t_inf = [e['T_s'] / e['N'] for e in rows]
        e_tot = [e['E_J'] / e['N'] for e in rows]
        pb = st.fmean(e['P_W'] for e in by[1])
        e_inc = [(e['E_J'] - pb * e['T_s']) / e['N'] for e in rows]
        S[f'per_{name}'] = {
            't_ms': combine(*mean_u([x * 1e3 for x in t_inf])[:2], len(t_inf) - 1, []),
            'E_total_mJ': combine(st.fmean(e_tot) * 1e3, mean_u(e_tot)[1] * 1e3, len(e_tot) - 1, rel_b),
            'E_incremental_mJ': combine(st.fmean(e_inc) * 1e3, mean_u(e_inc)[1] * 1e3, len(e_inc) - 1, rel_b),
            'note': 'E_total: all measured rails during back-to-back inference / N; E_incremental: minus the '
                    'busy-spin baseline power over the same time (energy attributable to the computation)'}
    eon = steps.get('energy_on', [])
    if eon:
        p0 = [e['P_W'] * 1e3 for e in eon if e['matcher'] == 0]
        p1 = [e['P_W'] * 1e3 for e in eon if e['matcher'] == 1]
        d = [b - a for a, b in zip(p0, p1)]
        S['realtime'] = {'P_radar_only_mW': dict(zip(('mean', 'uA', 'dof'), mean_u(p0))),
                         'P_radar_matcher_mW': dict(zip(('mean', 'uA', 'dof'), mean_u(p1))),
                         'dP_matcher_mW': combine(st.fmean(d), mean_u(d)[1], len(d) - 1, rel_b),
                         'windows_per_s': 10.0}
        S['realtime']['E_per_window_mJ'] = S['realtime']['dP_matcher_mW']['value'] / 10.0
    json.dump(S, open(os.path.join(out, 'summary.json'), 'w'), indent=1)

    tex = ['% Generated by host/m1_measure.py --analyze ' + os.path.basename(out) + ' -- do not edit by hand.']

    def mac(name, v, fmt='{:.2f}'):
        tex.append('\\newcommand{\\' + name + '}{' + fmt.format(v) + '}')
    if 'bench_radar_off' in S:
        mac('HWnetMs', S['bench_radar_off']['net']['mean_us'] / 1e3)
        mac('HWtotalMs', S['bench_radar_off']['total']['mean_us'] / 1e3)
        mac('HWmatchUs', S['bench_radar_off']['match']['mean_us'], '{:.0f}')
    if 'per_infer' in S:
        mac('HWinferEmJ', S['per_infer']['E_incremental_mJ']['value'], '{:.3f}')
        mac('HWinferEUmJ', S['per_infer']['E_incremental_mJ']['U95'], '{:.3f}')
        mac('HWinferEtotmJ', S['per_infer']['E_total_mJ']['value'], '{:.3f}')
    for k in ('idle', 'busy', 'infer'):
        mac('HWpower' + k.capitalize() + 'mW', S['power_mW'][k]['mean'], '{:.1f}')
    open(os.path.join(out, 'summary.tex'), 'w').write('\n'.join(tex) + '\n')
    print(json.dumps(S, indent=1))
    print('->', os.path.join(out, 'summary.json'), 'and summary.tex')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port', default='COM3')
    ap.add_argument('--baud', type=int, default=115200)
    ap.add_argument('--reps', type=int, default=5)
    ap.add_argument('--T', type=int, default=10000, help='ms per energy run')
    ap.add_argument('--bench', type=int, default=200)
    ap.add_argument('--pipeline-s', type=float, default=60.0)
    ap.add_argument('--start', action='store_true', help='send sensorStart first (if not autostarted)')
    ap.add_argument('--analyze', metavar='RUN_DIR')
    args = ap.parse_args()
    if args.analyze:
        analyze(args.analyze)
    else:
        run(args)


if __name__ == '__main__':
    main()
