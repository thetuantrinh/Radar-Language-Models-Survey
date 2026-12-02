# Radar–Language Models: Systematic Mapping Review — Data and Code

[![Release](https://img.shields.io/badge/release-v2.0--r2-blue.svg)](https://github.com/thetuantrinh/Radar-Language-Models-Survey/releases/tag/v2.0-r2)
[![Studies](https://img.shields.io/badge/studies-81-informational.svg)](docs/study_list.md)
[![Related works](https://img.shields.io/badge/related%20works-93-informational.svg)](docs/related_fields.md)
[![Hardware](https://img.shields.io/badge/hardware-IWRL6432-orange.svg)](hardware/README.md)
[![Python](https://img.shields.io/badge/python-3.10%2B-blue.svg)](requirements.txt)
[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

Study-level record, screening records, analysis code and on-chip measurement for the manuscript

> **Radar Sensing and Measurement in the Era of Language Models: A Systematic Mapping Review of Aperture Bounds, Uncertainty Quantification, and Embedded Deployment**
> The Tuan Trinh, Phan Xuan Tan, Khoa Nguyen Dang, Xuanque Nguyen, Minhhuy Le

The review maps **81 radar–language studies** published from 2024 to 2026-09-06
(47 instrumentation-side, 34 SAR remote sensing). The studies were identified in OpenAlex and Semantic
Scholar under PRISMA 2020 and are mapped on three axes: signal abstraction level (L1–L4), alignment mechanism
(M1–M4b) and task class (T1–T6). The review audits each study against four measurement-reporting items:
R1 uncertainty budget, R2 output vs. controlled SNR, R3 calibration and R4 phase-noise tolerance.

> **Coming soon:** the three `.csv` files of the study-level record (`data/corpus_audit.csv`,
> `data/screening/prisma_assessment.csv`, `data/screening/arm_disagreements.csv`) are submitted with the
> manuscript as supplementary material and will be published here on acceptance. Everything else, including
> the study list, the screening records in JSON, the scripts and the hardware files, is public now.

## Table of contents

- [Resources](#resources)
- [Main results reproduced here](#main-results-reproduced-here)
- [Included studies (81)](#included-studies-81)
  - [Instrumentation-side (47)](#instrumentation-side-47)
  - [SAR remote sensing (34)](#sar-remote-sensing-34)
- [Related fields](#related-fields)
- [Hardware deployment](#hardware-deployment)
- [Repository structure](#repository-structure)
- [Reproduce](#reproduce)
- [How evidence is recorded](#how-evidence-is-recorded)
- [Citation](#citation)
- [License](#license)

## Resources

| | What | Where |
|---|---|---|
| 📄 | Study list: the 81 studies with codes and DOIs | [docs/study_list.md](docs/study_list.md) |
| 📊 | Study-level record (`.csv`, coming soon) and data dictionary | [data/README.md](data/README.md) |
| 🔎 | Screening and eligibility records of every route | [data/screening/](data/screening/) |
| 🤖 | Prompt and protocol of the LLM-assisted assessment | [docs/llm_screening_protocol.md](docs/llm_screening_protocol.md) |
| ✅ | PRISMA-ScR checklist | [docs/PRISMA-ScR_checklist.md](docs/PRISMA-ScR_checklist.md) |
| 📚 | Related fields: 93 works on conventional mmWave radar sensing | [docs/related_fields.md](docs/related_fields.md) |
| 🔧 | Hardware deployment: on-chip M1 matcher on the TI IWRL6432 | [hardware/README.md](hardware/README.md) |
| 📈 | Tables, PRISMA flow and numbers as typeset in the manuscript | [paper/](paper/) |
| 🧮 | Numbers written by the analysis scripts | [results/](results/) |
| ⚙️ | Analysis scripts and reproduction check (coming soon) | `scripts/` |
| 📝 | Changes in this release | [CHANGELOG.md](CHANGELOG.md) |

## Main results reproduced here

| Result | Value | Source |
|---|---|---|
| Studies passing a 2D product to the language model | 57 of 81 (70.4 %, 95 % CI 59.7–79.2 %) | [results/audit_numbers.md](results/audit_numbers.md) |
| Studies audited at full text reporting R1, R3 or R4 | 0 of 51 (95 % upper bound 5.7 % per item) | [results/audit_numbers.md](results/audit_numbers.md) |
| Studies reporting output vs. ≥ 3 controlled SNR levels (R2) | 5 of 51, all with noise added digitally (3 simulated, 2 recorded) | [results/audit_numbers.md](results/audit_numbers.md) |
| Eligibility agreement, scripted rule vs. LLM-assisted assessment (OpenAlex) | κ = 0.68 (n = 344) | [results/audit_numbers.md](results/audit_numbers.md) |
| Same, title-rule / Semantic Scholar routes | κ = 0.21 (n = 473) / 0.61 (n = 42) | [results/arm_numbers.md](results/arm_numbers.md) |
| PRISMA flow: records assessed → included reports → studies | 874 → 93 → 81 | [results/flow_numbers.md](results/flow_numbers.md) |
| GUM example (Table VIII), expanded uncertainty at 16 frames | U95 = 0.61 | [results/gum_numbers.md](results/gum_numbers.md) |
| On-chip M1 matcher (authors' measurement, not a corpus result) | 23.86 ms per window (U95 = 0.10 ms), 151.1 KB RAM, 37.1 % on 10 labels | [hardware/README.md](hardware/README.md) |

## Included studies (81)

Generated from the study-level record `data/corpus_audit.csv` (coming soon); also in [docs/study_list.md](docs/study_list.md). **L** abstraction level, **M** alignment mechanism, **T** task class
(definitions in Sec. III of the manuscript). **Ev.** F full text (version of record, accepted copy or only
version), P full text of a preprint of a published paper, A abstract only. **R2** 1 reported, 0 checked and
not reported, n/a not assessable. **DOI / URL** links the DOI where one is registered, otherwise the publisher's or institution's page.

### Instrumentation-side (47)

| Study | Year | Venue | L | M | T | Ev. | R2 | DOI / URL |
|---|:-:|---|:-:|:-:|:-:|:-:|:-:|---|
| FM-ZSL-IoT | 2024 | ECAI | L3 | M1 | T1 | F | 0 | [10.3233/faia240942](https://doi.org/10.3233/faia240942) |
| LLMCount | 2024 | arXiv | L2 | M4b | T1 | F | 0 | [10.48550/arXiv.2409.16209](https://doi.org/10.48550/arXiv.2409.16209) |
| RSLM | 2024 | Int. Radar Conf. | L2 | M1 | T1 | P | 0 | [10.1109/radar58436.2024.10993898](https://doi.org/10.1109/radar58436.2024.10993898) |
| BREATH | 2025 | arXiv | L4 | M4a | T3 | F | 0 | [arXiv:2510.15895](https://arxiv.org/abs/2510.15895) |
| EW-Jamming VLM | 2025 | IEEE TAES | L2 | M1 | T5 | A | n/a | [10.1109/TAES.2025.3586834](https://doi.org/10.1109/TAES.2025.3586834) |
| GPR-OFA | 2025 | Autom. Constr. | L2 | M4b | T1 | F | 0 | [10.1016/j.autcon.2025.105979](https://doi.org/10.1016/j.autcon.2025.105979) |
| LLM-ISAC | 2025 | IEEE GLOBECOM | L1 | M2 | T2 | A | n/a | [10.1109/GLOBECOM59602.2025.11432346](https://doi.org/10.1109/GLOBECOM59602.2025.11432346) |
| LLMaterial | 2025 | UbiComp Comp. | L4 | M4a | T4 | F | 0 | [10.1145/3714394.3756289](https://doi.org/10.1145/3714394.3756289) |
| LPI-VLM | 2025 | Sci. Rep. | L2 | M1 | T5 | F | 1 | [10.1038/s41598-025-15411-z](https://doi.org/10.1038/s41598-025-15411-z) |
| MmExpert | 2025 | ACM MobiHoc | L2 | M2 | T3 | F | 0 | [10.1145/3704413.3764420](https://doi.org/10.1145/3704413.3764420) |
| mmPencil | 2025 | ACM IMWUT | L2 | M2 | T1 | F | 0 | [10.1145/3749504](https://doi.org/10.1145/3749504) |
| Omni-Weather | 2025 | ICLR | L2 | M2 | T3 | F | 0 | [arXiv:2512.21643](https://arxiv.org/abs/2512.21643) |
| PseudoText-JAM | 2025 | Proc. SPIE | L2 | M1 | T5 | A | n/a | [10.1117/12.3060944](https://doi.org/10.1117/12.3060944) |
| Psyche-Wave | 2025 | IEEE BIBM | L4 | M4a | T1 | A | n/a | [10.1109/BIBM66473.2025.11356898](https://doi.org/10.1109/BIBM66473.2025.11356898) |
| Radar2Text | 2025 | IEEE IMBioC | L2 | M2 | T3 | A | n/a | [10.1109/IMBioC63524.2025.10989725](https://doi.org/10.1109/IMBioC63524.2025.10989725) |
| RadarPLM-Marine | 2025 | arXiv | L2 | M2 | T1 | F | 0 | [10.48550/arXiv.2509.12089](https://doi.org/10.48550/arXiv.2509.12089) |
| RadarQA | 2025 | NeurIPS | L2 | M2 | T3 | F | 0 | [10.52202/085713-4385](https://doi.org/10.52202/085713-4385) |
| RadarVLM | 2025 | arXiv | L2 | M1 | T2 | F | 0 | [10.48550/arXiv.2511.21105](https://doi.org/10.48550/arXiv.2511.21105) |
| RestAware | 2025 | arXiv | L4 | M4a | T3 | F | 0 | [10.48550/arXiv.2508.00848](https://doi.org/10.48550/arXiv.2508.00848) |
| RF-HAR-MLLM | 2025 | IEEE ICMAC | L2 | M2 | T1 | A | n/a | [10.1109/ICMAC64768.2025.11003262](https://doi.org/10.1109/ICMAC64768.2025.11003262) |
| SignalLLM | 2025 | arXiv | L2 | M4b | T1 | F | 0 | [arXiv:2509.17197](https://arxiv.org/abs/2509.17197) |
| Talk2Radar | 2025 | ICRA | L3 | M2 | T2 | P | 0 | [10.1109/ICRA55743.2025.11128399](https://doi.org/10.1109/ICRA55743.2025.11128399) |
| GPR-Align | 2026 | IEEE CISAT | L2 | M2 | T4 | A | n/a | [10.1109/cisat71030.2026.11682617](https://doi.org/10.1109/cisat71030.2026.11682617) |
| HRRP-Proto-LLM | 2026 | IET IRC | L4 | M4a | T1 | P | 0 | [10.1049/icp.2026.1107](https://doi.org/10.1049/icp.2026.1107) |
| KEF-HRRP | 2026 | Signal Process. | L2 | M2 | T1 | F | 1 | [10.1016/j.sigpro.2025.110199](https://doi.org/10.1016/j.sigpro.2025.110199) |
| LLM-BiMIMO | 2026 | FUSION | L2 | M2 | T1 | A | n/a | [10.23919/FUSION67272.2026.11726773](https://doi.org/10.23919/FUSION67272.2026.11726773) |
| LLM-LAE-Loc | 2026 | IEEE Network | L1 | M2 | T2 | P | 1 | [10.1109/mnet.2026.3661282](https://doi.org/10.1109/mnet.2026.3661282) |
| LLM-SAC | 2026 | IEEE TWC | L1 | M2 | T6 | A | n/a | [10.1109/TWC.2026.3666846](https://doi.org/10.1109/TWC.2026.3666846) |
| MASK-VARF | 2026 | IGARSS | L2 | M1 | T1 | A | n/a | [10.1109/igarss60577.2026.11730596](https://doi.org/10.1109/igarss60577.2026.11730596) |
| mmMind | 2026 | arXiv | L3 | M2 | T3 | F | 0 | [10.48550/arXiv.2608.04127](https://doi.org/10.48550/arXiv.2608.04127) |
| mmWave-Bench | 2026 | CVPR Findings | L3 | M4b | T3 | F | 0 | [10.1109/CVPRF71909.2026.00216](https://doi.org/10.1109/CVPRF71909.2026.00216) |
| PaliGemma-GPR | 2026 | IEEE TGRS | L2 | M2 | T3 | A | n/a | [10.1109/tgrs.2026.3701293](https://doi.org/10.1109/tgrs.2026.3701293) |
| PISPL | 2026 | Remote Sens. | L4 | M4a | T1 | F | 0 | [10.3390/rs18142316](https://doi.org/10.3390/rs18142316) |
| PReD | 2026 | arXiv | L2 | M2 | T5 | F | 0 | [10.48550/arXiv.2603.28183](https://doi.org/10.48550/arXiv.2603.28183) |
| Radar-MAS | 2026 | IJCNN | L4 | M4a | T5 | A | n/a | [10.1109/IJCNN69854.2026.11728748](https://doi.org/10.1109/IJCNN69854.2026.11728748) |
| Radar4D-VLM | 2026 | arXiv | L3 | M2 | T3 | F | 0 | [arXiv:2608.04130](https://arxiv.org/abs/2608.04130) |
| RadarChat | 2026 | Results Eng. | L2 | M4b | T5 | F | 1 | [10.1016/j.rineng.2026.111637](https://doi.org/10.1016/j.rineng.2026.111637) |
| RadarLLM-Motion | 2026 | AAAI | L3 | M3 | T3 | F | 0 | [10.1609/aaai.v40i7.37500](https://doi.org/10.1609/aaai.v40i7.37500) |
| RadarSigLIP | 2026 | ICRA Workshop | L2 | M2 | T2 | F | 0 | [10.48550/arXiv.2605.07367](https://doi.org/10.48550/arXiv.2605.07367) |
| RAGent | 2026 | arXiv | L4 | M4a | T1 | F | 0 | [10.48550/arXiv.2603.27571](https://doi.org/10.48550/arXiv.2603.27571) |
| SEAS | 2026 | IEEE TAES | L4 | M4a | T1 | A | n/a | [10.1109/TAES.2026.3697182](https://doi.org/10.1109/TAES.2026.3697182) |
| Sig2text | 2026 | IET RSN | L2 | M2 | T5 | P | 1 | [10.1049/rsn2.70113](https://doi.org/10.1049/rsn2.70113) |
| SKD-4R | 2026 | IEEE IV | L3 | M1 | T3 | A | n/a | [10.1109/iv66570.2026.11623924](https://doi.org/10.1109/iv66570.2026.11623924) |
| SLM-CogRadar | 2026 | IEEE MLSP | L4 | M4a | T6 | F | 0 | [10.48550/arXiv.2608.11596](https://doi.org/10.48550/arXiv.2608.11596) |
| STAR-GPT2 | 2026 | IEEE DLCV | L4 | M4a | T1 | A | n/a | [10.1109/DLCV69906.2026.11635671](https://doi.org/10.1109/DLCV69906.2026.11635671) |
| TENT | 2026 | IEEE TMC | L3 | M1 | T1 | P | 0 | [10.1109/tmc.2025.3650710](https://doi.org/10.1109/tmc.2025.3650710) |
| UWB-LLM | 2026 | Chin. J. IoT | L2 | M2 | T1 | F | 0 | [URL (DOI not registered)](http://www.wlwxb.com.cn/cn/article/151526201) |

### SAR remote sensing (34)

| Study | Year | Venue | L | M | T | Ev. | R2 | DOI / URL |
|---|:-:|---|:-:|:-:|:-:|:-:|:-:|---|
| PolSAR-VQA | 2024 | IGARSS | L2 | M4b | T4 | A | n/a | [10.1109/IGARSS53475.2024.10641895](https://doi.org/10.1109/IGARSS53475.2024.10641895) |
| SARShip-VQA | 2024 | arXiv | L2 | M4b | T3 | F | 0 | [10.48550/arXiv.2411.01445](https://doi.org/10.48550/arXiv.2411.01445) |
| ATRNet-SARCap | 2025 | IEEE JSTARS | L2 | M2 | T3 | F | 0 | [10.1109/JSTARS.2025.3603036](https://doi.org/10.1109/JSTARS.2025.3603036) |
| FUSAR-KLIP | 2025 | arXiv | L2 | M1 | T3 | F | 0 | [arXiv:2509.23927](https://arxiv.org/abs/2509.23927) |
| GDPL-SAR | 2025 | Nexus | L2 | M1 | T1 | F | 0 | [10.1016/j.ynexs.2025.100069](https://doi.org/10.1016/j.ynexs.2025.100069) |
| RAG-BiT | 2025 | IEEE CISES | L2 | M1 | T1 | A | n/a | [10.1109/CISES66934.2025.11265275](https://doi.org/10.1109/CISES66934.2025.11265275) |
| RSVQA-SAR | 2025 | IEEE JSTARS | L4 | M4a | T3 | P | 0 | [10.1109/JSTARS.2025.3596678](https://doi.org/10.1109/JSTARS.2025.3596678) |
| SAR-CoT | 2025 | arXiv | L2 | M4b | T1 | F | 0 | [arXiv:2507.09535](https://arxiv.org/abs/2507.09535) |
| SAR-TEXT | 2025 | arXiv | L2 | M1 | T3 | F | 0 | [10.48550/arXiv.2507.18743](https://doi.org/10.48550/arXiv.2507.18743) |
| SARChat-Bench-2M | 2025 | arXiv | L2 | M2 | T3 | F | 0 | [arXiv:2502.08168](https://arxiv.org/abs/2502.08168) |
| SARCLIP | 2025 | IEEE TGRS | L2 | M1 | T1 | A | n/a | [10.1109/TGRS.2025.3630131](https://doi.org/10.1109/TGRS.2025.3630131) |
| SAREval | 2025 | Remote Sens. | L2 | M4b | T3 | F | 0 | [10.3390/rs18010082](https://doi.org/10.3390/rs18010082) |
| SARVLM | 2025 | arXiv | L2 | M1 | T1 | F | 0 | [10.48550/arXiv.2510.22665](https://doi.org/10.48550/arXiv.2510.22665) |
| SCDF | 2025 | IEEE TAES | L2 | M1 | T1 | A | n/a | [10.1109/taes.2025.3648374](https://doi.org/10.1109/taes.2025.3648374) |
| VGRSS | 2025 | IEEE TGRS | L2 | M2 | T2 | A | n/a | [10.1109/TGRS.2025.3562717](https://doi.org/10.1109/TGRS.2025.3562717) |
| VSC-Net | 2025 | IEEE JSTARS | L2 | M1 | T1 | A | n/a | [10.1109/jstars.2025.3530442](https://doi.org/10.1109/jstars.2025.3530442) |
| BD-ShipVG | 2026 | IGARSS | L2 | M2 | T2 | A | n/a | [10.1109/igarss60577.2026.11731060](https://doi.org/10.1109/igarss60577.2026.11731060) |
| CSI-FSAR | 2026 | Int. J. Remote Sens. | L2 | M1 | T1 | A | n/a | [10.1080/01431161.2026.2720317](https://doi.org/10.1080/01431161.2026.2720317) |
| DGS-CapNet | 2026 | J. Radars | L2 | M2 | T3 | F | 0 | [10.12000/JR25250](https://doi.org/10.12000/JR25250) |
| FSAR-Cap | 2026 | IEEE GRSL | L2 | M2 | T3 | P | 0 | [10.1109/LGRS.2026.3663901](https://doi.org/10.1109/LGRS.2026.3663901) |
| FUSAR-R1 | 2026 | arXiv | L2 | M2 | T1 | F | 0 | [arXiv:2607.16819](https://arxiv.org/abs/2607.16819) |
| IFGCLIP | 2026 | IEEE M2GARSS | L2 | M1 | T3 | A | n/a | [10.1109/m2garss67833.2026.11582071](https://doi.org/10.1109/m2garss67833.2026.11582071) |
| InSAR-Cap | 2026 | Preprints.org | L2 | M2 | T3 | F | 0 | [10.20944/preprints202605.0685.v1](https://doi.org/10.20944/preprints202605.0685.v1) |
| InSAR-Chat | 2026 | Fringe Workshop | L3 | M2 | T3 | A | n/a | [URL (no DOI)](https://research.utwente.nl/en/publications/7e052fd4-94af-4687-a775-b9fe198553c7) |
| Qwen3-VL-SARCap | 2026 | IEEE CISA | L2 | M2 | T3 | A | n/a | [10.1109/cisa67324.2026.11584682](https://doi.org/10.1109/cisa67324.2026.11584682) |
| RFI-MADNet | 2026 | IEEE JSTARS | L2 | M4b | T1 | A | n/a | [10.1109/jstars.2026.3699595](https://doi.org/10.1109/jstars.2026.3699595) |
| SAR-Caption Ranker | 2026 | ICASSP | L2 | M4b | T3 | A | n/a | [10.1109/ICASSP55912.2026.11464332](https://doi.org/10.1109/ICASSP55912.2026.11464332) |
| SAR-GenTrans | 2026 | GEO DATA | L2 | M2 | T3 | F | 0 | [10.22761/GD.2026.0004](https://doi.org/10.22761/GD.2026.0004) |
| SAR-RAG | 2026 | Proc. SPIE | L2 | M2 | T1 | P | 0 | [10.1117/12.3114882](https://doi.org/10.1117/12.3114882) |
| SAR-VLM-KT | 2026 | J. Radars | L2 | M1 | T1 | F | 0 | [10.12000/JR25174](https://doi.org/10.12000/JR25174) |
| SARLANG-1M | 2026 | IEEE TGRS | L2 | M2 | T3 | P | 0 | [10.1109/TGRS.2026.3652099](https://doi.org/10.1109/TGRS.2026.3652099) |
| SGA-Net | 2026 | IGARSS | L2 | M1 | T1 | A | n/a | [10.1109/igarss60577.2026.11730701](https://doi.org/10.1109/igarss60577.2026.11730701) |
| TVLightFormer | 2026 | Remote Sens. | L2 | M2 | T2 | F | 0 | [10.3390/rs18091430](https://doi.org/10.3390/rs18091430) |
| WavSARVG | 2026 | IGARSS | L2 | M2 | T2 | A | n/a | [10.1109/igarss60577.2026.11730841](https://doi.org/10.1109/igarss60577.2026.11730841) |

## Related fields

[docs/related_fields.md](docs/related_fields.md) lists 93 works of conventional (non-language) mmWave radar
sensing from 2021 to 2026, the background against which the radar–language studies are read. Every entry was
checked against Crossref (arXiv for preprints). Each area has its own table with title, authors, year, venue
and DOI.

| Application area | Radar modality | Works | Years |
|---|---|:-:|:-:|
| [Human Activity Recognition](docs/related_fields.md#human-activity-recognition) | 4D point cloud / micro-Doppler | 11 | 2023–2026 |
| [Human / Hand / Skeleton Pose Estimation](docs/related_fields.md#human--hand--skeleton-pose-estimation) | Sparse point clouds / raw cubes | 16 | 2023–2026 |
| [People Counting & Occupancy](docs/related_fields.md#people-counting--occupancy) | Stationary / 4D mmWave | 9 | 2023–2026 |
| [Vital Sign & Health Monitoring](docs/related_fields.md#vital-sign--health-monitoring) | FMCW phase / higher harmonics | 12 | 2022–2026 |
| [Hand Gesture & Sign Language](docs/related_fields.md#hand-gesture--sign-language) | Micro-Doppler / UWB / range-Doppler | 16 | 2021–2026 |
| [Air-Writing & Handwriting](docs/related_fields.md#air-writing--handwriting) | FMCW / acoustic-radar | 7 | 2024–2026 |
| [Target Detection & Recognition](docs/related_fields.md#target-detection--recognition) | Graph Fourier / IQ signals | 7 | 2021–2026 |
| [Imaging, SAR & Displacement](docs/related_fields.md#imaging-sar--displacement) | Complex phase / SAR | 9 | 2022–2026 |
| [Material & Object Perception](docs/related_fields.md#material--object-perception) | Sub-THz / microwave pulse | 6 | 2021–2025 |

## Hardware deployment

[hardware/](hardware/README.md) holds the authors' own measurement on a radar SoC. It tests one claim of the
review: that a contrastive (M1) radar encoder, matched against text embeddings computed offline, fits the
timing and memory budget of a microcontroller. **It is not a corpus result.**

* **Device:** TI IWRL6432AOPEVM, Arm Cortex-M4F with 512 KB RAM.
* **Model:** int8 CNN encoder (40.7 k parameters, 1.03 M MACs).
* **Input:** one 20-frame micro-Doppler window, a 6 × 20 × 40 int8 tensor.
* **Matching:** cosine similarity against 10 label embeddings, made offline from `all-MiniLM-L6-v2`. The text
  encoder does not run on the chip.

| Quantity | Value |
|---|---|
| Latency per window (noise gate, quantization, encoder, matching) | 23.86 ms, U95 = 0.10 ms (200 runs); encoder 22.30 ms |
| Last chirp → matched label | 31.9 ms |
| RAM of the matcher (from the linker map) | 151.1 KB of 512 KB (whole image 471.5 KB) |
| Accuracy on the deployment device (442 windows, 10 labels, chance 10 %) | int8 37.1 % (95 % CI 32.7–41.7 %), fp32 36.2 % |
| Zero-shot, 2 labels withheld from training | 47 % vs. 50 % chance |

The measurement fixes timing and memory for a matcher of this size. It does not show a useful recognizer:
four labels were inferred from the recording protocol, only one session was recorded, and energy was not
measured. The folder has the following parts:

* [firmware/](hardware/firmware/): firmware sources and the generated int8 model;
* [models/](hardware/models/): the trained models;
* [training/](hardware/training/): training scripts;
* [host/](hardware/host/): PC-side UART tools;
* [analysis/](hardware/analysis/): the GUM budget scripts;
* [results/](hardware/results/): raw logs and the linker map.

The latency and memory figures can be regenerated from the committed logs without the board. See
[hardware/README.md](hardware/README.md) for the timing boundary, the memory breakdown and how to build
and flash the firmware.

## Repository structure

```
.
├── data/
│   ├── corpus_audit.csv        study-level record, one row per study (coming soon; see data/README.md)
│   ├── screening/              screening and eligibility decisions of every route
│   └── audit/                  full-text audit entries and lookup tables
├── scripts/                    analysis pipeline (coming soon)
├── results/                    numbers written by the scripts (Markdown; .tex coming soon)
├── paper/                      tables, PRISMA flow and numbers as typeset in the manuscript (Markdown; .tex coming soon)
├── hardware/                   on-chip M1 demonstration: firmware, models, raw logs, GUM latency budget
└── docs/
    ├── study_list.md           the 81 studies with codes and DOIs
    ├── llm_screening_protocol.md   prompt and protocol of the LLM-assisted assessment
    ├── PRISMA-ScR_checklist.md
    └── related_fields.md       93 works of conventional mmWave radar sensing, by application
```

## Reproduce

```bash
pip install -r requirements.txt
python scripts/reproduce.py
```

The analysis scripts (`scripts/`), the LaTeX files they write (`results/*.tex`), the LaTeX sources of the
manuscript's tables (`paper/*.tex`) and the three `.csv` files are coming soon: they are submitted with the
manuscript as supplementary material and will be added here on acceptance. Their content is shown now as
Markdown in [results/](results/) and [paper/](paper/).

With those files in place, `reproduce.py` runs five scripts and then checks that every output equals the
committed version:

* `build_audit.py`
* `emit_flow.py`
* `check_flow_corpus.py`
* `cross_check_arms.py`
* `emit_gum.py`

Retrieval and bibliography-maintenance scripts are not included. The search query is given verbatim in
Sec. I-B of the manuscript, and the retrieved records that entered eligibility are in
[data/screening/](data/screening/).

The hardware figures are reproduced without the device:

```bash
cd hardware/analysis && python latency_budget.py --run ../results/latency/e1_20261119_163639
cd ../host && python m1_memory.py --json ../results/memory/memory_report.json
```

## How evidence is recorded

Each study records the sources inspected and the version read (`text_version`). Each reporting item has one
of three statuses:

* **reported**: the evidence is quoted.
* **checked_not_reported**: the full text was searched for the item, and its result tables and figures were
  read.
* **not_assessable**: only the abstract was read, and the item is absent from it.

Full-text audits are coded in two ways:

* **F**: version of record, accepted copy or only version (41 studies).
* **P**: preprint of a published paper whose version of record could not be read (10 studies).

The remaining 30 studies are coded from the abstract (**A**). See [data/README.md](data/README.md).

## Citation

If you use this record or code, please cite the manuscript (citation details will be added on
publication) and this release; see [CITATION.cff](CITATION.cff).

## License

Code and data are released under the [MIT License](LICENSE). Firmware files carrying a Texas Instruments
header remain under TI's BSD-3-Clause licence. Cited works belong to their authors and publishers.
