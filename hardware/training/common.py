"""
Shared paths, class list and data loaders for the M1 (contrastive radar-text matching) demonstration
on the IWRL6432AOPEVM.

The recordings are NOT part of this repository. Point TI_ROOT (environment variable) at a folder laid out as
below, or edit the paths:
  IWR1243  $TI_ROOT/ml_projects/data/valid/class_<k>.bin   float32 [N, 8, 20, 40], 5111 windows, 10 classes
           channels = re/im of 4 virtual antennas; the IWRL6432 firmware feeds re/im of TX0-RX0..2,
           so the model uses channels 0..5. Train/test split = the fixed 'train' mask stored in
           $TI_ROOT/ml_projects/mbv3/data/source_real6.npz (4088 / 1023), same class order.
  IWRL6432 $TI_ROOT/Software/V2.4/temp/demo/gesture_labeled.npz   float32 [442, 6, 20, 40]
           session 1 recorded on the EVM itself (labels of left/right and push up/down were inferred
           from the recording protocol, not recorded); a second session would go to
           data/iwrl6432_session2/*.npz (x [N,6,20,40], y [N]). No second session was recorded.
"""
import glob
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)                         # hardware/
FW_DIR = os.path.join(ROOT, 'firmware')
RESULTS = os.path.join(ROOT, 'results')
ARTIFACTS = os.path.join(ROOT, 'models')

TI_ROOT = os.environ.get('TI_ROOT', 'TI_ROOT_NOT_SET')
V22 = os.environ.get('TINYRADAR_V22', os.path.join(TI_ROOT, 'Software', 'V2.2'))
IWR1243_DIR = os.path.join(TI_ROOT, 'ml_projects', 'data', 'valid')
SPLIT_NPZ = os.path.join(TI_ROOT, 'ml_projects', 'mbv3', 'data', 'source_real6.npz')
IWRL6432_S1 = os.path.join(TI_ROOT, 'Software', 'V2.4', 'temp', 'demo', 'gesture_labeled.npz')
IWRL6432_S2_DIR = os.path.join(ROOT, 'data', 'iwrl6432_session2')

# Model output order of the existing gesture firmware (gest_cfg.h) and of the IWR1243 class files
CLASSES = ['no-ges', 'counter-clockwise', 'clockwise', 'push_up', 'push_down',
           'zoom-in', 'zoom-out', 'left', 'right', 'none-ges']
IN_SHAPE = (6, 20, 40)                               # [re/im x TX0-RX0..2][frames][Doppler bins]


def load_iwr1243():
    """-> x [5111, 6, 20, 40] float32, y [5111] int64, train mask [5111] bool"""
    xs, ys = [], []
    for k in range(len(CLASSES)):
        a = np.fromfile(os.path.join(IWR1243_DIR, f'class_{k}.bin'), dtype=np.float32).reshape(-1, 8, 20, 40)
        xs.append(a[:, :6])
        ys.append(np.full(len(a), k, dtype=np.int64))
    x, y = np.ascontiguousarray(np.concatenate(xs)), np.concatenate(ys)
    s = np.load(SPLIT_NPZ)
    if not np.array_equal(s['Y'], y):
        raise RuntimeError('class order of source_real6.npz differs from class_<k>.bin; cannot reuse its split')
    return x, y, s['train'].astype(bool)


def load_iwrl6432_session1():
    d = np.load(IWRL6432_S1)
    return d['x'].astype(np.float32), d['y'].astype(np.int64)


def load_iwrl6432_session2():
    """All .npz files of session 2 (clean, one class per recording). Returns (None, None) if not recorded yet."""
    files = sorted(glob.glob(os.path.join(IWRL6432_S2_DIR, '*.npz')))
    if not files:
        return None, None
    xs, ys = [], []
    for f in files:
        d = np.load(f)
        xs.append(d['x'].astype(np.float32))
        ys.append(d['y'].astype(np.int64))
    return np.concatenate(xs), np.concatenate(ys)


def save_json(path, obj):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(obj, f, indent=1)
