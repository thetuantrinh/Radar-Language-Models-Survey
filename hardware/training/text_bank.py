"""
Offline text side of M1: embed the class descriptions with a frozen sentence encoder (run on the PC,
never on the radar). Output: artifacts/text_emb.npz
    names [K], prompts [K, T], emb [K, T, E] float32 (L2-normalized), encoder name, encoder parameter count

  python text_bank.py                                   # default all-MiniLM-L6-v2 (22.7 M parameters)
  python text_bank.py --encoder sentence-transformers/all-mpnet-base-v2
  python text_bank.py --extra "waving" "a hand waving side to side"   # add a new label (zero-shot)

The encoder size is itself a reported number: it is what an *online* open-vocabulary query would
have to run on the device (README, experiment E3), against the fixed-vocabulary bank that is precomputed here.
"""
import argparse
import os

import numpy as np

from common import ARTIFACTS, CLASSES
from prompts import DESCRIPTIONS


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--encoder', default='sentence-transformers/all-MiniLM-L6-v2')
    ap.add_argument('--out', default=os.path.join(ARTIFACTS, 'text_emb.npz'))
    ap.add_argument('--extra', nargs=2, action='append', metavar=('NAME', 'DESCRIPTION'), default=[],
                    help='extra label(s) with one description each, appended after the 10 classes')
    args = ap.parse_args()

    from sentence_transformers import SentenceTransformer
    enc = SentenceTransformer(args.encoder, device='cpu')
    n_params = sum(p.numel() for p in enc.parameters())

    names = list(CLASSES) + [n for n, _ in args.extra]
    prompts = [DESCRIPTIONS[c] for c in CLASSES] + [[d] * 3 for _, d in args.extra]
    t = len(prompts[0])
    flat = [p for ps in prompts for p in ps]
    e = enc.encode(flat, normalize_embeddings=True, convert_to_numpy=True).astype(np.float32)
    emb = e.reshape(len(names), t, -1)
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    np.savez(args.out, names=np.array(names), prompts=np.array(prompts), emb=emb,
             encoder=args.encoder, encoder_params=n_params)
    print(f'{args.encoder}: {n_params / 1e6:.1f} M parameters, {len(names)} labels x {t} prompts x {emb.shape[2]} dims '
          f'-> {args.out}')
    m = emb.mean(1)
    m /= np.linalg.norm(m, axis=1, keepdims=True)
    s = m @ m.T
    np.fill_diagonal(s, -1)
    i, j = np.unravel_index(s.argmax(), s.shape)
    print(f'most similar pair of class descriptions: {names[i]} / {names[j]} cos {s[i, j]:.3f}')


if __name__ == '__main__':
    main()
