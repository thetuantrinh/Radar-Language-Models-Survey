# Table IX: Evaluation Protocols and Self-Reported Results of Frameworks Audited at Full Text (Versions F or P), Grouped by Metric Family. Figures Are Comparable Only Within a Row; No Entry Has a Located Independent Reproduction.

*As typeset in the manuscript (source `eval_table.tex`). Reference numbers in brackets are those of the manuscript.*

| Framework | Data | Primary metric | Reported result (self-reported) | SNR levels |
|---|---|---|---|---|
| **(a) Measurement-domain metrics** |  |  |  |  |
| Talk2Radar [12] | Real (VoD val.) | 3D AP / AOS | Corridor mAP 23.51, mAOS 22.37; entire area mAP 16.71 | — |
| RadarPLM-Marine [70] | Real (IPIX) | Detection rate, P<sub>fa</sub>=0.005 | 81.96 % average; 57.58 % low-SCR | 2<sup>a</sup> |
| LLMCount [13] | Real | Counting accuracy | ≈75–100 % (read from figure) | — |
| LLM-LAE-Loc [91] | Simulated | 3D localization error | Over SNR -20 to 15 dB (its Fig. 2c) | 8 |
| RadarSigLIP [112] | Real (K-Radar) | Class F1; az./range MAE | F1 0.540; 7.0°; 10.9–16.6 m | — |
| **(b) Accuracy on a closed label or answer set (secondary metrics as reported)** |  |  |  |  |
| Sig2text [17] | Synthetic | Type acc.; parameter MSE | 0.999 at 0 dB; >0.94 at -10 dB | 11 |
| LPI-VLM [60] | Synthetic | Zero-shot accuracy | 0.915 overall | 6 |
| PReD [107] | Mixed | Multiple-choice QA acc. | 72.0–99.3 % across sub-tasks | 0<sup>c</sup> |
| RadarChat [111] | Rec. + AWGN | Recognition accuracy | 88.75 % at -8 dB to 94.58 % at 6 dB; 92.24 % average | 8 |
| KEF-HRRP [87] | Real + AWGN | Recognition accuracy | 97.81 % average; 87 % at 10 dB | 5 |
| mmPencil [16] | Real | Word accuracy | 97.60 % (200 words, seen users); 92.50 % (50 words, unseen)<sup>b</sup> | — |
| UWB-LLM [46] | Real | Counting acc.; PCC | 97.27 %; respiration PCC 0.990 | — |
| RAGent [113] | Real | Accuracy, macro-F1 | 93.39 % / 93.61 % | — |
| LLMaterial [15] | Real | Objects identified | 7 of 7 (one measurement each) | — |
| MmExpert [62] | Synthetic→real | Zero-shot action acc. | 85.1 % (15 classes) | — |
| **(c) Language-generation metrics** |  |  |  |  |
| RadarLLM-Motion [14] | Synth.; real test | BLEU-4, ROUGE-L, CIDEr | BLEU-4 11.4 (virtual), 5.0 (real); +128 % is a virtual-set figure | — |
| SARLANG-1M [100] | Real (SAR) | CIDEr; VQA accuracy | CIDEr 48.4–70.1; VQA 73.3 % | — |
| mmMind [97] | Real | METEOR; QA accuracy | METEOR 46.5; QA 89.2 % | — |

**Notes.** *SNR levels*: controlled input SNR levels at which the final output is reported (R2 requires ≥ 3). <sup>a</sup>Two recorded SCR groups, not controlled levels. <sup>b</sup>Different vocabulary, dataset and user pool; controlled seen-vs-unseen differences are 6.2 and 4.2 points. <sup>c</sup>Its SNR sweeps (App. C.3–C.4) cover communication modulation recognition and a protocol task pooling radar and communication emitters; no radar task is swept (R2 not met; 20 in the submitted revision).
