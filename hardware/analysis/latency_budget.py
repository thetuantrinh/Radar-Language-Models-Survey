"""
Measured GUM budget for the on-chip M1 latency (Reviewer 3, comments 6 and 8: the budget template of Table VIII
applied to a quantity measured on hardware).

Measurand: the processing time of ONE M1 inference (noise gate + quantize + int8 encoder + cosine match) on the
IWRL6432 Cortex-M4F while the radar runs (operating condition), and separately the int8 encoder alone.

Measurement model (wall-clock timer ClockP, 1 us resolution, derived from the 40 MHz crystal):
    t = (t_obs - d_ovh) * (1 + d_clk) + d_res
  t_obs  observed duration (Type A, from the 200 m1Bench runs with the radar running)
  d_ovh  timer-call overhead inside the timed interval (Type B, rectangular, assumed half-width)
  d_clk  relative frequency error of the timer clock (Type B, rectangular: crystal tolerance, assumed)
  d_res  timer resolution, difference of two 1-us readings (Type B, triangular, half-width 1 us)

  python latency_budget.py                                    # newest results/e1_*/steps.json
  python latency_budget.py --run ../results/latency/e1_20261119_163639 --mean   # budget of the mean
Writes <run>/latency_budget.json and <run>/latency_budget.tex.
"""
import argparse
import glob
import json
import math
import os
import statistics as st

import numpy as np

from gum_core import Component, evaluate, latex_table, print_budget, save

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(os.path.dirname(HERE), 'results', 'latency')

# Type B inputs. ASSUMED values are marked; replace them when a datasheet or calibration value is available.
CLK_PPM = 100.0          # crystal tolerance + ageing + temperature, +-100 ppm (ASSUMED; EVM crystal datasheet)
OVH_US = 5.0             # ClockP_getTimeUsec() calls inside the interval, half-width 5 us (ASSUMED, positive bias
                         # bounded by the 0.6 us scatter of the radar-off run times 8 calls)


def budget(xs_us, single, label):
    n = len(xs_us)
    m, s = st.fmean(xs_us), st.stdev(xs_us)
    u_obs = s if single else s / math.sqrt(n)
    comps = [
        Component('t_obs', m, u_obs, 'A', 't', n - 1,
                  f'measured, {n} runs, radar on' + ('' if single else ', mean'), 'us',
                  'Observed duration $t_{\\mathrm{obs}}$' + (' (one inference)' if single else ' (mean)')),
        Component('d_ovh', 0.0, OVH_US / math.sqrt(3), 'B', 'rect', 50, f'assumed, $\\pm${OVH_US:.0f}\\,\\textmu s',
                  'us', 'Timer-call overhead $\\delta_{\\mathrm{ovh}}$'),
        Component('d_clk', 0.0, CLK_PPM * 1e-6 / math.sqrt(3), 'B', 'rect', 50, f'assumed, $\\pm${CLK_PPM:.0f}\\,ppm',
                  '', 'Timer clock error $\\delta_{\\mathrm{clk}}$'),
        Component('d_res', 0.0, 1.0 / math.sqrt(6), 'B', 'tri', float('inf'), 'timer resolution 1\\,\\textmu s',
                  'us', 'Resolution $\\delta_{\\mathrm{res}}$'),
    ]

    def model(x):
        return (x['t_obs'] - x['d_ovh']) * (1 + x['d_clk']) + x['d_res']

    res = evaluate(model, comps)
    res.update(label=label, n=n, mean_us=m, sd_us=s, min_us=min(xs_us), max_us=max(xs_us),
               p99_us=float(np.percentile(xs_us, 99)), single=single)
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--run', help='results/e1_* folder (default: newest)')
    ap.add_argument('--mean', action='store_true', help='budget of the mean instead of one inference')
    args = ap.parse_args()
    run = args.run or sorted(glob.glob(os.path.join(RESULTS, 'e1_*')))[-1]
    S = json.load(open(os.path.join(run, 'steps.json')))
    rows = S['bench_radar_on']
    out = {}
    for key, label in (('total', 'M1 inference (gate + quantize + encoder + match)'), ('net', 'int8 encoder')):
        xs = [r[key] for r in rows]
        res = budget(xs, not args.mean, label)
        print_budget(res, label, 'us')
        print(f"  spread: min {res['min_us']} max {res['max_us']} P99 {res['p99_us']:.0f} us\n")
        out[key] = res
    off = [r['total'] for r in S['bench_radar_off']]
    out['radar_off_total_mean_us'] = st.fmean(off)
    out['radar_interference_us'] = out['total']['mean_us'] - st.fmean(off)
    out['pipeline_latency_lines'] = [l for l in S.get('latency_pipeline', []) if l.startswith('LATENCY ')]
    out['clock_check'] = S.get('clock_check')
    save(os.path.join(run, 'latency_budget.json'), out)
    r = out['total']
    note = ('Measured on the IWRL6432 Cortex-M4F (int8 CMSIS-NN encoder, 1.03\\,M MACs), radar running at 20\\,fps. '
            'Type A from %d consecutive runs; assumed Type B inputs are labelled. The PC-clock cross-check excludes '
            'the $4\\times$ error of the DWT cycle counter on this device. Radar interference adds %.0f\\,\\textmu s '
            'to the mean against the radar-off runs.' % (r['n'], out['radar_interference_us']))
    tex = latex_table(r, 'Measured Uncertainty Budget of One M1 Inference on the Radar SoC (Authors\' Measurement, '
                      'Not a Corpus Result).', 'tab:gum_latency', '$t$', '\\textmu s', note)
    open(os.path.join(run, 'latency_budget.tex'), 'w', encoding='utf-8').write(tex)
    print('->', os.path.join(run, 'latency_budget.json'), 'and latency_budget.tex')


if __name__ == '__main__':
    main()
