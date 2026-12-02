# Related Fields: Conventional mmWave Radar Sensing (2021–2026)

Background literature for the review: conventional (non-language) radar sensing, grouped by application.
Every entry was checked against Crossref (arXiv for preprints) on 2026-12-02; years are publication-issue
years. 93 works in 9 areas.

## Overview

| Application area | Radar modality | Technical focus | Works | Years |
|---|---|---|:-:|:-:|
| [Human Activity Recognition](#human-activity-recognition) | 4D Point Cloud / Micro-Doppler | Multi-link channel robustness, in-memory computing for healthcare, TinyML implementations, and non-line-of-sight (NLOS) spectrogram analysis. | 11 | 2023–2026 |
| [Human / Hand / Skeleton Pose Estimation](#human--hand--skeleton-pose-estimation) | Sparse Point Clouds / Raw Cubes | Transformer-based end-to-end estimation, skeletal probability map-guided fusion, egocentric radar-IMU integration, and RF vision for occluded hands. | 16 | 2023–2026 |
| [People Counting & Occupancy](#people-counting--occupancy) | Stationary / 4D mmWave | Stationary detection via Multimodal-LLMs, hybrid DCNN-transfer learning for clutter mitigation, and door open-close discrimination. | 9 | 2023–2026 |
| [Vital Sign & Health Monitoring](#vital-sign--health-monitoring) | FMCW Phase / Higher Harmonics | Nonlinear spectral approaches for heartbeat estimation, mitigation of respiration harmonics, and missing data models for body movement robustness. | 12 | 2022–2026 |
| [Hand Gesture & Sign Language](#hand-gesture--sign-language) | Micro-Doppler / UWB / Range-Doppler | Continuous Chinese sign language via DeepSeek semantic enhancement, uncertainty-aware deep learning, and cumulative distribution density features. | 16 | 2021–2026 |
| [Air-Writing & Handwriting](#air-writing--handwriting) | FMCW / Acoustic-Radar | Writing-style-independent recognition, alphanumeric gesture classification, and optimized ResYOLO-Transformers. | 7 | 2024–2026 |
| [Target Detection & Recognition](#target-detection--recognition) | Graph Fourier / IQ Signals | Marine target detection with preference-aware loss, zero-shot active jamming recognition, and spatial-temporal graph transforms. | 7 | 2021–2026 |
| [Imaging, SAR & Displacement](#imaging-sar--displacement) | Complex Phase / SAR | Joint phase-envelope autofocus for backprojection, SAR image captioning via multimodal large models, and real-time displacement evaluation. | 9 | 2022–2026 |
| [Material & Object Perception](#material--object-perception) | Sub-THz / Microwave Pulse | Sub-THz classification for ISAC, nondestructive testing of debonding defects, and complex permittivity extraction. | 6 | 2021–2025 |

## Human Activity Recognition

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | TinyHAR-Net: Design and Implementation of a TinyML-Based Human Activity Recognition Framework on STM32 | Hossan, I., Mary, M. N. J., and Motin, M. A. | 2026 | IEEE Embedded Systems Letters | [10.1109/LES.2025.3639944](https://doi.org/10.1109/LES.2025.3639944) |
| 2 | An Efficient Human Activity Recognition In-Memory Computing Architecture Development for Healthcare Monitoring | Ji, X. et al. | 2026 | IEEE Journal of Biomedical and Health Informatics | [10.1109/JBHI.2024.3392648](https://doi.org/10.1109/JBHI.2024.3392648) |
| 3 | Performance Enhancement of Human Activity Recognition Using Millimeter-Wave Multi-Link Channels | Wang, Y. et al. | 2026 | IEEE Open Journal of Antennas and Propagation | [10.1109/OJAP.2025.3638652](https://doi.org/10.1109/OJAP.2025.3638652) |
| 4 | A Non-Line-of-Sight Human Activity Recognition Method Based on Radar Multispectrogram | Ding, C. et al. | 2025 | IEEE Transactions on Aerospace and Electronic Systems | [10.1109/TAES.2025.3579771](https://doi.org/10.1109/TAES.2025.3579771) |
| 5 | Human Activity Recognition Trained on Simulated Millimeter-Wave Radar Data With Domain Adaptation | Hu, Y. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3558216](https://doi.org/10.1109/TIM.2025.3558216) |
| 6 | Human-Centered Fully Adaptive Radar for Gesture Recognition in Smart Environments | Kurtoğlu, E. and Gurbuz, S. Z. | 2025 | IEEE Transactions on Human-Machine Systems | [10.1109/THMS.2025.3591369](https://doi.org/10.1109/THMS.2025.3591369) |
| 7 | Deep Reinforcement Learning in Human Activity Recognition: A Survey and Outlook | Nikpour, B., Sinodinos, D., and Armanfard, N. | 2025 | IEEE Transactions on Neural Networks and Learning Systems | [10.1109/TNNLS.2024.3360990](https://doi.org/10.1109/TNNLS.2024.3360990) |
| 8 | Crucial Region Search and Feature Discrimination for Radar-Based Human Activity Recognition | Wang, D. et al. | 2025 | IEEE Internet of Things Journal | [10.1109/JIOT.2025.3580799](https://doi.org/10.1109/JIOT.2025.3580799) |
| 9 | Human Behavior Analysis Using Radar Data: A Survey | Miazek, P. et al. | 2024 | IEEE Access | [10.1109/ACCESS.2024.3474100](https://doi.org/10.1109/ACCESS.2024.3474100) |
| 10 | Multi-STMT: Multi-Level Network for Human Activity Recognition Based on Wearable Sensors | Zhang, H. and Xu, L. | 2024 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2024.3365155](https://doi.org/10.1109/TIM.2024.3365155) |
| 11 | Radar-based human activity recognition with adaptive thresholding towards resource constrained platforms | Li, Z. et al. | 2023 | Scientific Reports | [10.1038/s41598-023-30631-x](https://doi.org/10.1038/s41598-023-30631-x) |

## Human / Hand / Skeleton Pose Estimation

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | RF-PoseR: A Human Pose Rectifier for mmWave Radar-based Pose Estimation | Chen, Q. et al. | 2026 | IEEE Internet of Things Journal | [10.1109/JIOT.2026.3651437](https://doi.org/10.1109/JIOT.2026.3651437) |
| 2 | A Global-Local Network for Human Pose Estimation with Completed mmWave Radar Point Clouds | Dong, M. et al. | 2026 | IEEE Sensors Journal | [10.1109/JSEN.2026.3650914](https://doi.org/10.1109/JSEN.2026.3650914) |
| 3 | PoseGraphNet: Pose prior and graph structure for 3D human pose estimation using mmWave radar | Su, Y. et al. | 2026 | Measurement | [10.1016/j.measurement.2025.118851](https://doi.org/10.1016/j.measurement.2025.118851) |
| 4 | Through-Wall Multiperson 3-D Pose Estimation With MIMO Radar in Large-Scale Scenarios | Sun, S. et al. | 2026 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2026.3712914](https://doi.org/10.1109/TIM.2026.3712914) |
| 5 | Real-Time Hand Pose Estimation Using FMCW Radar on Resource-Limited Edge Devices | Trinh, T. T. et al. | 2026 | IEEE Sensors Journal | [10.1109/JSEN.2026.3686129](https://doi.org/10.1109/JSEN.2026.3686129) |
| 6 | 3D-Sitpose: Millimeter Wave Radar-Based Human Sitting Posture Estimation | Yuan, W. et al. | 2026 | ACM Transactions on Sensor Networks | [10.1145/3793858](https://doi.org/10.1145/3793858) |
| 7 | CPFormer: End-to-End Multi-Person Human Pose Estimation From Raw Radar Cubes With Transformers | Chen, L. and Wang, G. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3542078](https://doi.org/10.1109/JSEN.2025.3542078) |
| 8 | Knowledge-Embedded Transformer for 3-D Human Pose Estimation | Chen, S. and He, Y. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3569914](https://doi.org/10.1109/TIM.2025.3569914) |
| 9 | Advanced Millimeter Wave Radar-Based Human Pose Estimation Enabled by a Deep Learning Neural Network Trained With Optical Motion Capture Ground Truth Data | Engel, L. et al. | 2025 | IEEE Journal of Microwaves | [10.1109/JMW.2025.3535525](https://doi.org/10.1109/JMW.2025.3535525) |
| 10 | Learning to Analyze Human Skeletal by Radar-Camera Supervision | Jiang, Z. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3550240](https://doi.org/10.1109/TIM.2025.3550240) |
| 11 | mmEgoHand: Egocentric Hand Pose Estimation and Gesture Recognition with Head-mounted Millimeter-wave Radar and IMU | Lv, Y. et al. | 2025 | arXiv preprint | [10.48550/arXiv.2501.13805](https://doi.org/10.48550/arXiv.2501.13805) |
| 12 | mmPoint-Attention: A Unified Attention Framework for Human Pose and Activity Recognition From mmWave Radar Point Clouds | Shi, X., Bouazizi, M., and Ohtsuki, T. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3577772](https://doi.org/10.1109/JSEN.2025.3577772) |
| 13 | mmHPE: Robust Multiscale 3-D Human Pose Estimation Using a Single mmWave Radar | Wu, Y. et al. | 2025 | IEEE Internet of Things Journal | [10.1109/JIOT.2024.3476350](https://doi.org/10.1109/JIOT.2024.3476350) |
| 14 | ProbRadarM3F: mmWave Radar-Based Human Skeletal Pose Estimation With Probability Map-Guided Multiformat Feature Fusion | Zhu, B. et al. | 2025 | IEEE Transactions on Aerospace and Electronic Systems | [10.1109/TAES.2025.3594328](https://doi.org/10.1109/TAES.2025.3594328) |
| 15 | Ske-Fi: Estimating Hand Poses via RF Vision Under Low Contrast and Occlusion | Xu, J. et al. | 2024 | IEEE Internet of Things Journal | [10.1109/JIOT.2023.3312316](https://doi.org/10.1109/JIOT.2023.3312316) |
| 16 | Egocentric Human Pose Estimation using Head-mounted mmWave Radar | Li, W. et al. | 2023 | Proceedings of the 21st ACM Conference on Embedded Networked Sensor Systems | [10.1145/3625687.3625799](https://doi.org/10.1145/3625687.3625799) |

## People Counting & Occupancy

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | Bi-Direction People Counting Exploiting Door Open-Close Discrimination Using 4D Millimeter Wave Radar | Yang, Z. et al. | 2026 | IEEE Sensors Journal | [10.1109/JSEN.2025.3609465](https://doi.org/10.1109/JSEN.2025.3609465) |
| 2 | Space Boundary-Aware People Tracking and Counting Method Using MIMO Radar | Cheng, Q. et al. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3577228](https://doi.org/10.1109/JSEN.2025.3577228) |
| 3 | Spiking Neural Networks for People Counting Based on FMCW Radar | Martin-Martin, A. et al. | 2025 | IEEE Access | [10.1109/ACCESS.2025.3557317](https://doi.org/10.1109/ACCESS.2025.3557317) |
| 4 | Hybrid DCNN–Transfer Learning Model Coupled With Background Clutter Mitigation for FMCW Radar-Based People Counting Improvement | Mboyi Gilles Yowel, M., Oh, D. H., and Han, J. H. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3545718](https://doi.org/10.1109/TIM.2025.3545718) |
| 5 | People counting using IR-UWB radar sensors and machine learning techniques | Njanda, A. J. N. et al. | 2024 | Systems and Soft Computing | [10.1016/j.sasc.2024.200095](https://doi.org/10.1016/j.sasc.2024.200095) |
| 6 | An IoT System for Smart Building Combining Multiple mmWave FMCW Radars Applied to People Counting | Vales, V. B. et al. | 2024 | IEEE Internet of Things Journal | [10.1109/JIOT.2024.3434707](https://doi.org/10.1109/JIOT.2024.3434707) |
| 7 | Context-adaptable radar-based people counting via few-shot learning | Mauro, G. et al. | 2023 | Applied Intelligence | [10.1007/s10489-023-04778-z](https://doi.org/10.1007/s10489-023-04778-z) |
| 8 | Grouped People Counting Using mm-Wave FMCW MIMO Radar | Ren, L., Yarovoy, A. G., and Fioranelli, F. | 2023 | IEEE Internet of Things Journal | [10.1109/JIOT.2023.3282797](https://doi.org/10.1109/JIOT.2023.3282797) |
| 9 | An Indoor People Counting and Tracking System using mmWave sensor and sub-sensors | Li, S. and Hishiyama, R. | 2023 | IFAC-PapersOnLine | [10.1016/j.ifacol.2023.10.577](https://doi.org/10.1016/j.ifacol.2023.10.577) |

## Vital Sign & Health Monitoring

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | A Nonlinear Spectral Approach for Radar-Based Heartbeat Estimation via Autocorrelation of Higher Harmonics | Shimomura, K., Lee, C. H., and Sakamoto, T. | 2026 | IEEE Microwave and Wireless Technology Letters | [10.1109/LMWT.2025.3650557](https://doi.org/10.1109/LMWT.2025.3650557) |
| 2 | Heart Rate Extraction Technique With Mitigation of Respiration Harmonic for Bio-Radar Sensors | Park, J. E. et al. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2024.3491753](https://doi.org/10.1109/JSEN.2024.3491753) |
| 3 | Millimeter-Wave Radar Vital Signs Measurement With Random Body Movement Using Missing Data Model | Qiao, X. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3547495](https://doi.org/10.1109/TIM.2025.3547495) |
| 4 | A survey on machine learning approaches for vital sign monitoring using radar | Shirazi, M. H. et al. | 2025 | Measurement | [10.1016/j.measurement.2025.117707](https://doi.org/10.1016/j.measurement.2025.117707) |
| 5 | Non-contact monitoring of human cardiorespiratory activity during sleep using FMCW millimeter wave radar | Wu, E. K. et al. | 2025 | Measurement | [10.1016/j.measurement.2024.116144](https://doi.org/10.1016/j.measurement.2024.116144) |
| 6 | Vision-Guided MIMO Radar Beamforming for Enhanced Vital Signs Detection in Crowds | Jiang, S. et al. | 2024 | IEEE Transactions on Aerospace and Electronic Systems | [10.1109/TAES.2024.3379492](https://doi.org/10.1109/TAES.2024.3379492) |
| 7 | RadarNet: Non-Contact ECG Signal Measurement Based on FMCW Radar | Li, B. et al. | 2024 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2024.3476545](https://doi.org/10.1109/TIM.2024.3476545) |
| 8 | Human Vital Signs Estimation Using Resonance Sparse Spectrum Decomposition | Singh, A. et al. | 2024 | IEEE Transactions on Human-Machine Systems | [10.1109/THMS.2024.3381074](https://doi.org/10.1109/THMS.2024.3381074) |
| 9 | Vital Sign Monitoring in Dynamic Environment via mmWave Radar and Camera Fusion | Wang, Y. et al. | 2024 | IEEE Transactions on Mobile Computing | [10.1109/TMC.2023.3288850](https://doi.org/10.1109/TMC.2023.3288850) |
| 10 | Vital Signs Detection in the Presence of Nonperiodic Body Movements | Xu, D. et al. | 2024 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2024.3450071](https://doi.org/10.1109/TIM.2024.3450071) |
| 11 | Monitoring of Heart Movements Using an FMCW Radar and Correlation With an ECG | Grisot, R. et al. | 2023 | IEEE Transactions on Radar Systems | [10.1109/TRS.2023.3298348](https://doi.org/10.1109/TRS.2023.3298348) |
| 12 | Blending camera and 77 GHz radar sensing for equitable, robust plethysmography | Vilesov, A. et al. | 2022 | ACM Transactions on Graphics | [10.1145/3528223.3530161](https://doi.org/10.1145/3528223.3530161) |

## Hand Gesture & Sign Language

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | Fine-Grained Radar Hand Gesture Recognition Method Based on Variable-Channel DRSN | Chen, P. et al. | 2026 | Electronics | [10.3390/electronics15020437](https://doi.org/10.3390/electronics15020437) |
| 2 | mmWave Radar-Based Continuous Sign Language Recognition: Lightweight Modeling, Contextual Optimization, and Embedded Implementation | Lin, Z. et al. | 2026 | IEEE Internet of Things Journal | [10.1109/JIOT.2025.3644894](https://doi.org/10.1109/JIOT.2025.3644894) |
| 3 | Complex-Valued (2+1)D Convolutional Neural Networks for Real-Time Hand Gesture Recognition on Edge Devices With FMCW Radar | Trinh, T. T. et al. | 2026 | IEEE Transactions on Aerospace and Electronic Systems | [10.1109/TAES.2026.3709269](https://doi.org/10.1109/TAES.2026.3709269) |
| 4 | Continuous Chinese Sign Language Recognition Using Millimeter-Wave Radar with DeepSeek Semantic Enhancement | Zhang, L. et al. | 2026 | IEEE Sensors Journal | [10.1109/JSEN.2025.3599380](https://doi.org/10.1109/JSEN.2025.3599380) |
| 5 | Robust hand gesture detection and recognition using 4D millimeter-wave radar in a ubiquitous scene | Cai, J. et al. | 2025 | Measurement | [10.1016/j.measurement.2025.117545](https://doi.org/10.1016/j.measurement.2025.117545) |
| 6 | Domain-Generalized Gesture Recognition via mmWave Radar Signal Multiview Learning | Chen, Q. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3637962](https://doi.org/10.1109/TIM.2025.3637962) |
| 7 | A Robust Real-Time Multiuser Gesture Recognition System for Human--Computer Interaction Using mmWave Radar Sensors | Han, W., Hasan, K., and Yuce, M. R. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3582311](https://doi.org/10.1109/TIM.2025.3582311) |
| 8 | Hand Gesture Recognition With Uncertainty Awareness via FMCW Radar Sensing and Deep Learning | Tuan Trinh, T. et al. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3573743](https://doi.org/10.1109/JSEN.2025.3573743) |
| 9 | Gesture-mmWAVE: Compact and Accurate Millimeter-Wave Radar-Based Dynamic Gesture Recognition for Embedded Devices | Jin, B. et al. | 2024 | IEEE Transactions on Human-Machine Systems | [10.1109/THMS.2024.3385124](https://doi.org/10.1109/THMS.2024.3385124) |
| 10 | A Survey of Gesture Recognition Using Frequency Modulated Continuous Wave Radar | Qiu, X. et al. | 2024 | Journal of Computer and Communications | [10.4236/jcc.2024.126008](https://doi.org/10.4236/jcc.2024.126008) |
| 11 | Objective Evaluation of Clutter Suppression for Micro-Doppler Spectrograms of Hand Gesture/Sign Language Based on Pseudo-Reference Image | Li, B. et al. | 2023 | IEEE Transactions on Geoscience and Remote Sensing | [10.1109/TGRS.2023.3278298](https://doi.org/10.1109/TGRS.2023.3278298) |
| 12 | Deep Combination of Radar With Optical Data for Gesture Recognition: Role of Attention in Fusion Architectures | Towakel, P., Windridge, D., and Nguyen, H. X. | 2023 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2023.3307768](https://doi.org/10.1109/TIM.2023.3307768) |
| 13 | Hand Gesture Recognition using MIMO Radar and Lightweight Convolutional Neural Network | Trinh, T. T. et al. | 2023 | Int. Conf. Control, Automation and Information Sciences (ICCAIS) | [10.1109/ICCAIS59597.2023.10382331](https://doi.org/10.1109/ICCAIS59597.2023.10382331) |
| 14 | SoDar: Multitarget Gesture Recognition Based on SIMO Doppler Radar | Yu, Z. et al. | 2022 | IEEE Transactions on Human-Machine Systems | [10.1109/THMS.2022.3149408](https://doi.org/10.1109/THMS.2022.3149408) |
| 15 | Sign Language/Gesture Recognition Based on Cumulative Distribution Density Features Using UWB Radar | Li, B. et al. | 2021 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2021.3092072](https://doi.org/10.1109/TIM.2021.3092072) |
| 16 | Gesture-Radar: A Dual Doppler Radar Based System for Robust Recognition and Quantitative Profiling of Human Gestures | Wang, Z. et al. | 2021 | IEEE Transactions on Human-Machine Systems | [10.1109/THMS.2020.3036637](https://doi.org/10.1109/THMS.2020.3036637) |

## Air-Writing & Handwriting

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | Tiny Deep Learning Models With Hybrid Compression Techniques for Gesture-Based Air Handwriting Recognition of English Alphabets on Edge Device | Lamaakal, I. et al. | 2026 | IEEE Internet of Things Journal | [10.1109/JIOT.2025.3624283](https://doi.org/10.1109/JIOT.2025.3624283) |
| 2 | Air-Written Multi-Character Detection and Classification Using Vision-Based Hand Gestures and an Optimized ResYOLO-Transformer | Satti, S. K. and Prasad, M. | 2026 | IEEE Sensors Journal | [10.1109/JSEN.2025.3645357](https://doi.org/10.1109/JSEN.2025.3645357) |
| 3 | mmAlphabet: Air Writing Alphabet Recognition System Based on mmWave FMCW Radar and Convolutional Neural Network | Huang, C. W., Wang, C. Y., and Wang, J. C. | 2025 | Lecture Notes in Computer Science | [10.1007/978-3-031-78104-9_29](https://doi.org/10.1007/978-3-031-78104-9_29) |
| 4 | FMCW Radar-Based In-Air Alphanumeric Gesture Recognition With Machine Learning | Kim, W. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3573779](https://doi.org/10.1109/TIM.2025.3573779) |
| 5 | MagicWrite: One-Dimensional Acoustic Tracking-Based Air Writing System | Pan, H. et al. | 2025 | IEEE Transactions on Mobile Computing | [10.1109/TMC.2025.3526185](https://doi.org/10.1109/TMC.2025.3526185) |
| 6 | mmDigit: A Real-Time Digit Recognition Framework in Air-Writing Using FMCW Radar | Tian, J. et al. | 2025 | IEEE Internet of Things Journal | [10.1109/JIOT.2024.3507369](https://doi.org/10.1109/JIOT.2024.3507369) |
| 7 | Radar-based Air-writing for Embedded Devices | Arsalan, M. | 2024 | Optimization of Spiking Neural Networks for Radar Applications | [10.1007/978-3-658-45318-3_4](https://doi.org/10.1007/978-3-658-45318-3_4) |

## Target Detection & Recognition

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | Digital Array Ubiquitous Radar Target Detection via Graph Representation and Spatial-Temporal Graph Fourier Transform | Chen, X. et al. | 2026 | IEEE Journal on Miniaturization for Air and Space Systems | [10.1109/JMASS.2026.3656926](https://doi.org/10.1109/JMASS.2026.3656926) |
| 2 | Moving Target Detection Using Passive Bistatic Radars in Presence of Interfering Target and I/Q Imbalances | Nikaein, H., Reza Jabbari, M., and Gazor, S. | 2026 | IEEE Transactions on Radar Systems | [10.1109/TRS.2026.3658846](https://doi.org/10.1109/TRS.2026.3658846) |
| 3 | Distributed MIMO Radar Target Detection in Multipath Clutter Environments With Time Reversal | Lian, H. et al. | 2025 | IEEE Transactions on Aerospace and Electronic Systems | [10.1109/TAES.2024.3510687](https://doi.org/10.1109/TAES.2024.3510687) |
| 4 | Radar target tracking based on motion characteristic and distribution pattern matching | Wang, J., Li, S., and Shi, K. | 2025 | Signal Processing | [10.1016/j.sigpro.2025.110034](https://doi.org/10.1016/j.sigpro.2025.110034) |
| 5 | Learning and Model-Based Approaches for Radar Target Detection | Salehi, A. et al. | 2024 | IEEE Transactions on Cognitive Communications and Networking | [10.1109/TCCN.2024.3391327](https://doi.org/10.1109/TCCN.2024.3391327) |
| 6 | Camera-Assisted Radar Detection Clustering for Extended Target Tracking | Zeng, J. et al. | 2024 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2024.3400347](https://doi.org/10.1109/TIM.2024.3400347) |
| 7 | Radar Command Group Time Entropy Signature as a Visual Monitoring Enhancement for Air Traffic Controllers | Wee, H. J. et al. | 2021 | IEEE Transactions on Human-Machine Systems | [10.1109/THMS.2021.3076044](https://doi.org/10.1109/THMS.2021.3076044) |

## Imaging, SAR & Displacement

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | A near-field 30–40 GHz millimeter-wave phase imaging method for non-destructive testing and evaluation | Ding, Y. et al. | 2026 | NDT & E International | [10.1016/j.ndteint.2025.103529](https://doi.org/10.1016/j.ndteint.2025.103529) |
| 2 | An Insight Into the Displacement Evaluation During Real-Time Radar Measurements | Ferro, L. et al. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3594433](https://doi.org/10.1109/JSEN.2025.3594433) |
| 3 | Millimeter-Wave SAR imaging of Sparse Trajectory via Untrained Complex-valued Neural Network | Hu, T. et al. | 2025 | IEEE Transactions on Aerospace and Electronic Systems | [10.1109/TAES.2025.3617036](https://doi.org/10.1109/TAES.2025.3617036) |
| 4 | Integration of mmWave FMCW Radar and Stereo Camera for 3D Automotive SAR Imaging | Lee, H. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3551416](https://doi.org/10.1109/TIM.2025.3551416) |
| 5 | Active Multikernel Sparse Representation for Synthetic Aperture Radar Automatic Target Recognition | Tong, X. and Wang, Y. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3550226](https://doi.org/10.1109/TIM.2025.3550226) |
| 6 | Phase-Envelope Joint Autofocus Algorithm for Backprojection Imaging | Wan, B. et al. | 2025 | IEEE Geoscience and Remote Sensing Letters | [10.1109/LGRS.2025.3580587](https://doi.org/10.1109/LGRS.2025.3580587) |
| 7 | Multichannel Enhanced Millimeter-Wave SAR Imaging via Low-Rank Tensor-Train Decomposition | Zhang, B. et al. | 2025 | IEEE Journal of Selected Topics in Applied Earth Observations and Remote Sensing | [10.1109/JSTARS.2024.3509477](https://doi.org/10.1109/JSTARS.2024.3509477) |
| 8 | Synthetic Aperture Radar image analysis based on deep learning: A review of a decade of research | Passah, A. et al. | 2023 | Engineering Applications of Artificial Intelligence | [10.1016/j.engappai.2023.106305](https://doi.org/10.1016/j.engappai.2023.106305) |
| 9 | Resolution Enhancement for Millimeter-Wave Radar ROI Image with Bayesian Compressive Sensing | Xie, P. et al. | 2022 | Sensors | [10.3390/s22155757](https://doi.org/10.3390/s22155757) |

## Material & Object Perception

| # | Title | Authors | Year | Venue | DOI |
|:-:|---|---|:-:|---|---|
| 1 | An Accelerated GSTC-Based Integral Equation Method Using Characteristic Basis Functions for Metasurface-Based Radar Absorbing Material | Kim, I. et al. | 2025 | IEEE Antennas and Wireless Propagation Letters | [10.1109/LAWP.2025.3593991](https://doi.org/10.1109/LAWP.2025.3593991) |
| 2 | Characterization and Comparison of Piezoresistive Materials and Their Performance on Pressure-Sensitive Mats | Martínez-Cesteros, J. et al. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3614471](https://doi.org/10.1109/JSEN.2025.3614471) |
| 3 | Small Distance Increment Method for Measuring Complex Permittivity With mmWave Radar | Song, H. et al. | 2025 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2025.3584141](https://doi.org/10.1109/TIM.2025.3584141) |
| 4 | Nondestructive Testing of Debonding Defects in Radar Absorbing Materials Based on Microwave Pulse Thermography Method | Zhu, X. et al. | 2025 | IEEE Sensors Journal | [10.1109/JSEN.2025.3582609](https://doi.org/10.1109/JSEN.2025.3582609) |
| 5 | Mixture-Based Dielectric Permittivity Measurements Through Gallium-Excited Cavities | Karatay, A. and Yaman, F. | 2024 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2024.3428598](https://doi.org/10.1109/TIM.2024.3428598) |
| 6 | Permittivity Extraction From Synthetic Aperture Radar (SAR) Images of Multilayered Media | Liu, C., Qaseer, M. T. A., and Zoughi, R. | 2021 | IEEE Transactions on Instrumentation and Measurement | [10.1109/TIM.2021.3113118](https://doi.org/10.1109/TIM.2021.3113118) |
