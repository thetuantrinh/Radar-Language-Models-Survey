# Table VIII: Illustrative GUM Budget Template (Not a Measurement) for the Permittivity Measurand Serialized by [15], Evaluated at a Hypothetical Operating Point: ε<sub>r</sub> = 4, Γ = -0.333, 77 GHz, SNR<sub>post</sub> = 15 dB, 16 Frames; c<sub>Γ</sub> = |∂ ε<sub>r</sub> / ∂ Γ| |Γ| = 6.00 (10).

*Written by `scripts/emit_gum.py` to `gum_budget.tex`.*

| Input quantity | Value source | Type | Distr. | u<sub>rel</sub> % | c<sub>Γ</sub> u<sub>rel</sub> | ν<sub>i</sub> |
|---|---|---|---|---|---|---|
| Thermal noise on amplitude, 1 frame | predicted, 1/√(2 SNR) | B<sup>a</sup> | Normal | 12.57 | 0.75 | 50 |
| Thermal noise, mean of 16 frames | predicted; s/√(n) if measured | B<sup>a</sup> | Normal | 3.14 | 0.19 | 50 |
| Calibration transfer, reference reflector | assumed ±0.5 dB RCS | B | Rect. | 3.32 | 0.20 | 50 |
| Range normalisation (A ∝ R<sup>-2</sup>) | assumed ±1 cm at 0.5 m | B | Rect. | 2.31 | 0.14 | 50 |
| Incidence misalignment | assumed ±5° | B | Rect. | 0.22 | 0.01 | 50 |

**Combined and expanded uncertainty of ε<sub>r</sub>** (first order; Monte Carlo [148] 95 % interval in brackets)

- 1 frame: u<sub>c</sub> = 0.79, ν<sub>eff</sub> = 61, k = 2.00; U<sub>95</sub> = <b>1.59</b> [2.76, 6.02]
- 16 frames: u<sub>c</sub> = 0.31, ν<sub>eff</sub> = 139, k = 1.98; U<sub>95</sub> = <b>0.61</b> [3.47, 4.67]

**Sensitivity of U<sub>95</sub> (16 frames) to one assumption at a time**

- SNR<sub>post</sub> = 10 dB: 0.82
- SNR<sub>post</sub> = 15 dB: 0.61
- SNR<sub>post</sub> = 20 dB: 0.53
- inter-frame correlation ρ = 0.1: 0.76
- inter-frame correlation ρ = 0.3: 1.00
- calibration half-width 0.25 dB: 0.50
- calibration half-width 1 dB: 0.92
- ε<sub>r</sub> = 2.5: 0.24
- ε<sub>r</sub> = 9: 2.43

**Known one-sided bias, reported separately, not combined**

Surface roughness σ<sub>h</sub> = 100 µm: Δε<sub>r</sub> = -0.29 at 77 GHz (ρ<sub>rough</sub> = 0.949), -0.18 at 60 GHz

**Notes.** Every input value is *assumed*; none is measured, so the table is a template showing what a reported budget must contain, not a result. Model: |Γ| from the target-to-reference amplitude ratio, then (9); c<sub>Γ</sub> converts a relative uncertainty on |Γ| into u(ε<sub>r</sub>). <sup>a</sup>The thermal term is *predicted* from an SNR model, which is a Type B evaluation; it becomes Type A, with ν = n-1, only when evaluated from the scatter of n repeated frames. Averaging reduces only that term, and by √((1+(n-1)ρ)/n) rather than 1/√(n) when frame noise is correlated (ρ); calibration transfer is systematic and does not average. Inputs are treated as uncorrelated; if the reference and target ranges share one ranging error, the two range terms partially cancel and the table is conservative. Type B ν<sub>i</sub> = 50 encodes ≈ 10 % reliability of each assumed half-width (GUM G.4.2); k is the t-quantile at ν<sub>eff</sub> (Welch–Satterthwaite). At 16 frames the first-order and Monte Carlo intervals agree to within 0.1; at one frame the Monte Carlo interval is visibly asymmetric, so linearization already fails there, and near Γ → -1 (conductors) only the Monte Carlo result is valid.
