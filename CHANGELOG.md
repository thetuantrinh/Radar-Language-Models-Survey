# Changelog

## v2.0-r2 (2026-12-02)

Release accompanying the manuscript.

- Study-level record of the 81-study corpus, screening records of all retrieval routes, LLM
  prompt and protocol, and the scripts that reproduce the reported numbers.
- Evidence level on one rule: column `text_version`; 41 F, 10 P,
  30 A. Per-item status columns `R1_status` … `R4_status` and evidence columns for every item.
- R2 rulings: PReD and SignalLLM report SNR sweeps only for communication or pooled radar and communication
  tasks (R2 = 0). RadarChat, coded from its abstract in the first revision, audited at full text
  (version of record): R2 = 1 at eight levels, on chamber-recorded waveforms with AWGN added digitally.
  KEF-HRRP and GPR-OFA (abstract) and GDPL-SAR (preprint) audited at full text from their versions of record:
  KEF-HRRP R2 = 1 at five levels (measured C-band HRRP, noise added digitally); GPR-OFA R2 = 0 and
  L2u to L2a (own raw GPR data); GDPL-SAR codes unchanged. ATRNet-SARCap, InSAR-Cap and SAR-VLM-KT
  audited at full text: R2 = 0; ATRNet-SARCap and InSAR-Cap L2u to L2b (distributed image data sets).
  5 studies satisfy R2.
- Full-text re-audit of R1, R3 and R4 for the studies added in the first revision (no value changed).
- PRISMA flow: full-text adjudications joined to candidates by record id; 93 included
  reports, every study reached (`scripts/check_flow_corpus.py`).
- Scripted rule applied to the title-rule and Semantic Scholar routes (`scripts/cross_check_arms.py`).
- GUM example: a ±0.5 dB RCS interval is ±0.5 dB in amplitude; U95 = 0.61 at 16 frames.
- `hardware/`: firmware, int8 models, raw UART logs, linker map and GUM latency budget of the on-chip
  M1 measurement (23.86 ms, 151.1 KB, 37.1 %); both figures reproduce from the committed files.
- `docs/related_fields.md`: 93 works in tables, checked against Crossref/arXiv (titles, DOIs, years,
  authors corrected; one duplicate removed).
- The three `.csv` files of the study-level record, the analysis scripts (`scripts/`) and the LaTeX files
  (`results/*.tex`, `paper/*.tex`) are withheld until acceptance (coming soon); they are submitted with the
  manuscript as supplementary material. `results/` and `paper/` show the same tables and numbers as Markdown.
