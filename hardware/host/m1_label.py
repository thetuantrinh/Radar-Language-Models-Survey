"""
Add a label to the radar's M1 bank from a text description, computed OFFLINE on the PC (README, experiment E3):
text encoder (all-MiniLM-L6-v2) -> trained text projection (artifacts/<tag>/text_proj.pt) -> unit vector ->
int8 row + scale -> "m1Label <idx> <name> <scale> <hex>" on the CLI. The radar never runs the text encoder.

  ../.venv/Scripts/python.exe host/m1_label.py --idx 10 --name waving --text "a hand waving side to side"
  ... --port COM3              # also send it to the board (otherwise only print the command)
  ... --tag zs                 # projection of the zero-shot model (artifacts/zs)
"""
import argparse
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'python'))
sys.path.insert(0, HERE)


def label_row(text, tag, encoder):
    import torch
    from sentence_transformers import SentenceTransformer
    from m1_model import TextProjection
    e = SentenceTransformer(encoder, device='cpu').encode([text], normalize_embeddings=True)
    sd = torch.load(os.path.join(ROOT, 'artifacts', tag, 'text_proj.pt'), map_location='cpu')
    tp = TextProjection(sd['lin.weight'].shape[1], sd['lin.weight'].shape[0])
    tp.load_state_dict(sd)
    with torch.no_grad():
        v = tp(torch.from_numpy(e)[None]).numpy()[0]           # [D], unit norm
    scale = float(np.abs(v).max() / 127.0)
    q = np.clip(np.rint(v / scale), -127, 127).astype(np.int8)
    return v, q, scale


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--idx', type=int, required=True)
    ap.add_argument('--name', required=True)
    ap.add_argument('--text', required=True)
    ap.add_argument('--tag', default='m1_full')
    ap.add_argument('--encoder', default='sentence-transformers/all-MiniLM-L6-v2')
    ap.add_argument('--port')
    args = ap.parse_args()
    if ' ' in args.name or len(args.name) > 23:
        raise SystemExit('name: no spaces, at most 23 characters')
    v, q, scale = label_row(args.text, args.tag, args.encoder)
    hexrow = ''.join(f'{int(b) & 0xFF:02x}' for b in q)
    cmd = f'm1Label {args.idx} {args.name} {scale:.9g} {hexrow}'
    bank = np.load(os.path.join(ROOT, 'artifacts', args.tag, 'bank.npy'))
    names = np.load(os.path.join(ROOT, 'artifacts', args.tag, 'bank_names.npy'))
    sims = bank @ v
    print(f'"{args.text}" -> nearest existing labels: ' +
          ', '.join(f'{names[i]} {sims[i]:.2f}' for i in np.argsort(-sims)[:3]))
    print(cmd)
    if args.port:
        from m1_uart import Board
        b = Board(args.port)
        for line in b.command(cmd):
            print(line)
        for line in b.command('m1Bank'):
            print(line)
        b.close()


if __name__ == '__main__':
    main()
