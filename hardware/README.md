# On-Chip Fixed-Vocabulary Matching (M1) on the IWRL6432

Firmware, models, measurement scripts and raw logs for the authors' own on-device measurement reported in
Sec. IV-E of the manuscript (macros `\HW...`, [`results/hw_numbers.tex`](results/hw_numbers.tex)).
**This is not a corpus result.** It checks one claim from the review: a contrastive (M1) radar encoder
matched against text embeddings that were computed offline fits the timing and memory of a radar SoC.

| Quantity | Value | Reproduce from |
|---|---|---|
| Latency per window, one inference | 23.86 ms, U95 = 0.10 ms (k = 1.97, 200 runs) | `analysis/latency_budget.py` |
| of which int8 encoder | 22.30 ms (1.03 M MACs, 40.7 k parameters) | same |
| Last chirp → matched label | 31.9 ms | `results/latency/.../raw.log` |
| RAM of the matcher | 151.1 KB of 512 KB M4F RAM (whole image 471.5 KB) | `host/m1_memory.py` |
| Accuracy, deployment device (IWRL6432, session 1, 442 windows, 10 labels) | int8 37.1 % (95 % CI 32.7–41.7 %), fp32 36.2 % | `models/m1_full/export.json` |
| Labels withheld from training (zero-shot, 2 labels) | 47 % vs. 50 % chance | `models/zs/metrics.json` |

## Device and configuration

* **Device:** TI IWRL6432AOPEVM, Arm Cortex-M4F with 512 KB RAM, FreeRTOS, mmWave L-SDK 05.05.04.02,
  TI Arm Clang 3.2.2 LTS, CMSIS-NN (from mmWave TinyRadar Studio V2.2).
* **Radar profile:** [`firmware/profiles/m1_0_1m_tdm_20fps.cfg`](firmware/profiles/m1_0_1m_tdm_20fps.cfg),
  20 frames/s, TDM-MIMO.
* **Input:** one window of 20 frames (1 s, advanced by 2 frames, so 10 windows/s). It holds the Doppler
  spectra of three virtual channels (TX0 to RX0–RX2) at one range bin, 40 Doppler bins each, as real and
  imaginary parts, in a 6 × 20 × 40 int8 tensor.
* **Model:** a 5-layer int8 CNN encoder that outputs a 64-d embedding. Cosine matching against a bank of
  10 label embeddings, produced offline from the text encoder `all-MiniLM-L6-v2` (22.7 M parameters)
  through a learned projection. The text encoder does **not** run on the device.

## What the latency covers

The timer starts when a complete window is handed to the matcher and stops when the best label is returned.
It is read from the wall clock while the radar runs and the scheduler is suspended. In between:

* a 10 dB noise gate and scaling (0.99 ms);
* quantization (0.49 ms);
* the int8 encoder (22.30 ms);
* cosine matching against the 10 label embeddings (87 µs).

It excludes:

* the radar chain: ADC capture, range FFT, clutter removal and Doppler FFT, which take 6.91 ms per frame;
* accumulating frames into a window;
* UART output.

The GUM budget combines:

* Type A: the scatter of the 200 runs;
* Type B: timer-call overhead (±5 µs), clock error (±100 ppm) and the 1 µs timer resolution.

A Monte Carlo propagation agrees with the GUM result. Over 1143 consecutive windows none was skipped, and
the int8 encoder matches the PC simulator bit for bit (`SELFTEST PASS` in `raw.log`).

## Memory breakdown (from the linker map)

| Component | KB |
|---|--:|
| Encoder weights, bias, requantization | 41.8 |
| Encoder code, tensor arena, scratch | 11.0 |
| Window buffers (ring, window, gate scratch, int8 input) | 48.4 |
| Label bank (10 used of 32 slots × 64 floats, names) | 8.8 |
| Matcher tasks, stacks, console, telemetry | 17.1 |
| CMSIS-NN kernels | 23.9 |
| **Matcher total** | **151.1** |
| *Excluded:* radar chain (HWA micro-Doppler, EDMA, SPI, CLI) | 180.4 |
| *Excluded:* FreeRTOS, drivers, mmWave link, libc | 62.9 |
| *Excluded:* self-test vector (diagnostic) | 18.8 |

## Limitations

* **Accuracy is low.** 37.1 % on 10 labels (chance 10 %). Four labels of this session (left/right, push
  up/down) were inferred from the recording protocol rather than recorded, and no second session was
  recorded.
* **The training-device score is not a generalization figure.** The 99.1 % (int8; fp32 100 %) on the test
  split of the training device (IWR1243) is inflated by overlapping windows.
* **The measurement covers timing and memory only.** It fixes them for a fixed-vocabulary matcher of this
  size. It does not show a useful recognizer, and it does not transfer to larger encoders, other inputs or
  other alignment mechanisms.
* **Zero-shot matching failed.** Among the two held-out labels it reached 47 % (chance 50 %); among all
  ten labels, no held-out label was ever chosen.
* **Energy was not measured.** The firmware contains INA228 measurement code, but no energy figure is
  reported.

## Layout

```
hardware/
├── firmware/
│   ├── src/            application: micro-Doppler chain (udop_*), M1 matcher (m1*.c), preprocessing, diagnostics
│   ├── model/          generated int8 encoder (model.c, model_weights.h), label bank, self-test vector
│   ├── profiles/       radar chirp/frame configuration
│   ├── ccs_project/    Code Composer Studio project (example.projectspec)
│   └── makefile        command-line build
├── training/           PyTorch training, text bank, export to firmware (needs the recordings, not included)
├── models/
│   ├── m1_full/        encoder trained on all 10 labels (deployed)
│   ├── zs/             encoder with 2 labels withheld (zero-shot test)
│   └── text_emb.npz    label text embeddings (all-MiniLM-L6-v2)
├── host/               PC-side UART tools: measurement, memory report, adding a label
├── analysis/           GUM latency budget (gum_core.py, latency_budget.py)
└── results/
    ├── latency/e1_20261119_163639/   raw UART log, parsed steps, budget (.json/.tex)
    ├── memory/                       linker map and memory_report.json
    └── hw_numbers.tex                values as used in the manuscript
```

## Reproduce the reported figures (no hardware needed)

```bash
pip install numpy scipy
cd hardware/analysis && python latency_budget.py --run ../results/latency/e1_20261119_163639
cd ../host && python m1_memory.py --json ../results/memory/memory_report.json
```

The first command rewrites `latency_budget.json` and `latency_budget.tex`; the result is identical to the
committed files. The second prints the memory breakdown above.

## Rebuild and run on the device

1. Install the TI tools at the versions listed under Device. Set `MCU_PLUS_SDK_PATH`,
   `CGT_TI_ARM_CLANG_PATH`, `SYSCFG_PATH` and `NN_ROOT` in `firmware/makefile`, or pass them to make.
2. Build: `gmake all` in `firmware/`, or import `firmware/ccs_project/example.projectspec` in CCS.
3. Flash `build/m1_textmatch_aop.release.appimage` with UniFlash or `arprog_cmdline.py`.
4. Measure (experiment **E1**): `python host/m1_measure.py --port <CLI COM port>` records the self-test,
   the bench runs with the radar on and off, and the pipeline latency into `results/run_<timestamp>/`.
   Then run `analysis/latency_budget.py --run <that folder>`. Needs `pyserial`.
5. Add a label from text offline (experiment **E3**):
   `python host/m1_label.py --idx 10 --name wave --text "a hand waving side to side" --port <COM port>`.
   Needs `torch` and `sentence-transformers`.

To retrain, set `TI_ROOT` to a folder with the recordings laid out as described in `training/common.py`.
Then run `training/text_bank.py`, `training/train_m1.py` and `training/export_fw.py`. Training needs
`torch`. The export step uses the int8 code generator (`backend.ml`) of mmWave TinyRadar Studio V2.2,
which is not included.

## Provenance and licence

The firmware is derived from the TI example `iwrl6432aop_udoppler_gesture`; its radar chain,
preprocessing and timing method are unchanged. Files that carry a Texas Instruments copyright header keep
it and remain under TI's BSD-3-Clause licence. The authors' additions (the M1 matcher, model export,
training and host scripts) are under the repository's MIT licence. The gesture recordings used for
training are not redistributed.
