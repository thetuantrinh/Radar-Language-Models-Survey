"""
Train the M1 radar encoder against the frozen text embeddings (contrastive radar-text matching):
logits = s * cos(f_radar(x), W e_class), cross-entropy over the label bank of the classes seen in
training (InfoNCE with the class descriptions as candidates, as in CLIP zero-shot classification).

  python train_m1.py                                    # all 10 classes  -> artifacts/m1_full/
  python train_m1.py --holdout zoom-in zoom-out --tag zs  # E3: two classes never seen in training
  python train_m1.py --finetune-s2                      # + IWRL6432 session-2 windows (when recorded)

Outputs in artifacts/<tag>/: encoder.pt, encoder.onnx, text_proj.pt, bank.npy [K, D] (all K labels of
text_emb.npz, normalized), metrics.json. Evaluation: IWR1243 test split (1023 windows), IWRL6432
session 1 (442 windows, inferred labels) and session 2 (if present).
"""
import argparse
import os
import time

import numpy as np
import torch
import torch.nn.functional as F

from common import ARTIFACTS, CLASSES, IN_SHAPE, load_iwr1243, load_iwrl6432_session1, load_iwrl6432_session2, save_json
from m1_model import EMB_DIM, M1Encoder, TextProjection, similarity_logits


def augment(x, rng):
    """gain, additive noise and a +-2 frame time shift; x [B, C, T, W] torch"""
    b = x.shape[0]
    g = torch.from_numpy(rng.uniform(0.7, 1.3, (b, 1, 1, 1)).astype(np.float32))
    x = x * g + 0.01 * torch.randn_like(x)
    s = int(rng.integers(-2, 3))
    if s:
        x = torch.roll(x, s, dims=2)
        if s > 0:
            x[:, :, :s] = 0
        else:
            x[:, :, s:] = 0
    return x


def evaluate(enc, bank, x, y, classes_idx=None, bs=512):
    """top-1 accuracy of nearest-label matching. classes_idx restricts the candidate labels."""
    enc.eval()
    with torch.no_grad():
        z = torch.cat([enc(torch.from_numpy(x[i:i + bs])) for i in range(0, len(x), bs)])
        b = bank if classes_idx is None else bank[classes_idx]
        p = (F.normalize(z, dim=-1) @ b.t()).argmax(1).numpy()
    if classes_idx is not None:
        p = np.asarray(classes_idx)[p]
    return float((p == y).mean()), p


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--tag', default='m1_full')
    ap.add_argument('--holdout', nargs='*', default=[], help='class names never seen in training (zero-shot test)')
    ap.add_argument('--epochs', type=int, default=40)
    ap.add_argument('--lr', type=float, default=1e-3)
    ap.add_argument('--batch', type=int, default=64)
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--finetune-s2', action='store_true', help='add the session-2 training windows (IWRL6432)')
    ap.add_argument('--text', default=os.path.join(ARTIFACTS, 'text_emb.npz'))
    args = ap.parse_args()

    torch.manual_seed(args.seed)
    rng = np.random.default_rng(args.seed)
    out = os.path.join(ARTIFACTS, args.tag)
    os.makedirs(out, exist_ok=True)

    t = np.load(args.text, allow_pickle=False)
    names = [str(n) for n in t['names']]
    assert names[:len(CLASSES)] == CLASSES, 'text_emb.npz must start with the 10 classes in model order'
    temb = torch.from_numpy(t['emb'])                        # [K, T, E]
    hold = [CLASSES.index(c) for c in args.holdout]
    seen = [k for k in range(len(CLASSES)) if k not in hold]

    x, y, tr = load_iwr1243()
    xtr, ytr = x[tr], y[tr]
    xte, yte = x[~tr], y[~tr]
    if args.finetune_s2:
        xs2, ys2 = load_iwrl6432_session2()
        if xs2 is None:
            raise SystemExit('no session-2 data in data/iwrl6432_session2/')
        n = len(xs2)
        idx = rng.permutation(n)
        k = n // 2                                            # half for adaptation, half held out
        xtr, ytr = np.concatenate([xtr, xs2[idx[:k]]]), np.concatenate([ytr, ys2[idx[:k]]])
        np.save(os.path.join(out, 's2_test_idx.npy'), idx[k:])
    keep = np.isin(ytr, seen)
    xtr, ytr = xtr[keep], ytr[keep]
    remap = {c: i for i, c in enumerate(seen)}
    ytr_s = torch.from_numpy(np.array([remap[v] for v in ytr]))

    enc = M1Encoder(EMB_DIM)
    tp = TextProjection(temb.shape[2], EMB_DIM)
    logit_scale = torch.nn.Parameter(torch.tensor(np.log(1 / 0.07), dtype=torch.float32))
    params = list(enc.parameters()) + list(tp.parameters()) + [logit_scale]
    opt = torch.optim.AdamW(params, lr=args.lr, weight_decay=1e-4)
    steps = args.epochs * int(np.ceil(len(xtr) / args.batch))
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=args.lr, total_steps=steps)
    xtr_t = torch.from_numpy(xtr)
    seen_t = torch.tensor(seen)

    t0 = time.time()
    for ep in range(args.epochs):
        enc.train()
        perm = torch.randperm(len(xtr_t))
        tot, n = 0.0, 0
        for i in range(0, len(perm), args.batch):
            b = perm[i:i + args.batch]
            xb = augment(xtr_t[b].clone(), rng)
            bank = tp(temb[seen_t])                           # [K_seen, D]
            logits = similarity_logits(enc(xb), bank, logit_scale.exp().clamp(max=100))
            loss = F.cross_entropy(logits, ytr_s[b])
            opt.zero_grad()
            loss.backward()
            opt.step()
            sched.step()
            tot += loss.item() * len(b)
            n += len(b)
        if ep % 5 == 4 or ep == args.epochs - 1:
            with torch.no_grad():
                bank_all = tp(temb[:len(CLASSES)])
            acc_te, _ = evaluate(enc, bank_all, xte[np.isin(yte, seen)], yte[np.isin(yte, seen)], seen)
            print(f'epoch {ep + 1:3d}  loss {tot / n:.4f}  IWR1243 test (seen classes) {acc_te * 100:.2f} %  '
                  f'scale {logit_scale.exp().item():.1f}  {time.time() - t0:.0f} s')

    enc.eval()
    with torch.no_grad():
        bank_all = tp(temb)                                   # every label of text_emb.npz, incl. extras
    bank10 = bank_all[:len(CLASSES)]
    m = dict(tag=args.tag, holdout=args.holdout, seen=[CLASSES[k] for k in seen], emb_dim=EMB_DIM,
             text_encoder=str(t['encoder']), text_encoder_params=int(t['encoder_params']),
             logit_scale=float(logit_scale.exp()), epochs=args.epochs, n_train=int(len(xtr)),
             encoder_params=int(sum(p.numel() for p in enc.parameters())))
    m['iwr1243_test_acc_all10'], _ = evaluate(enc, bank10, xte, yte)
    sel = np.isin(yte, seen)
    m['iwr1243_test_acc_seen'], _ = evaluate(enc, bank10, xte[sel], yte[sel], seen)
    if hold:
        hs = np.isin(yte, hold)
        m['zeroshot_acc_among_holdout'], _ = evaluate(enc, bank10, xte[hs], yte[hs], hold)
        m['zeroshot_acc_among_all10'], _ = evaluate(enc, bank10, xte[hs], yte[hs])
        m['chance_among_holdout'] = 1.0 / len(hold)
    x1, y1 = load_iwrl6432_session1()
    m['iwrl6432_s1_acc'], p1 = evaluate(enc, bank10, x1, y1)
    m['iwrl6432_s1_note'] = 'session 1: left/right and push up/down labels inferred, not recorded'
    xs2, ys2 = load_iwrl6432_session2()
    if xs2 is not None:
        idx = np.load(os.path.join(out, 's2_test_idx.npy')) if args.finetune_s2 else np.arange(len(xs2))
        m['iwrl6432_s2_acc'], _ = evaluate(enc, bank10, xs2[idx], ys2[idx])
        m['iwrl6432_s2_n'] = int(len(idx))
    for k, v in m.items():
        print(f'  {k}: {v}')

    torch.save(enc.state_dict(), os.path.join(out, 'encoder.pt'))
    torch.save(tp.state_dict(), os.path.join(out, 'text_proj.pt'))
    np.save(os.path.join(out, 'bank.npy'), bank_all.numpy().astype(np.float32))
    np.save(os.path.join(out, 'bank_names.npy'), np.array(names))
    torch.onnx.export(enc, torch.zeros(1, *IN_SHAPE), os.path.join(out, 'encoder.onnx'),
                      input_names=['input'], output_names=['embedding'], opset_version=13, dynamo=False)
    save_json(os.path.join(out, 'metrics.json'), m)
    print('saved', out)


if __name__ == '__main__':
    main()
