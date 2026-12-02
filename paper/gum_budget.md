# Table VIII: Illustrative GUM Budget Template (Not a Measurement) for the Permittivity Measurand Serialized by [15], Evaluated at a Hypothetical Operating Point: ε<sub>r</sub> = 4, Γ = -0.333, 77 GHz, SNR<sub>post</sub> = 15 dB, 16 Frames; c<sub>Γ</sub> = |∂ ε<sub>r</sub> / ∂ Γ| |Γ| = 6.00 (10). Measured Counterpart: On-Chip Latency 23.86 ms, U<sub>95</sub> = 0.10 ms (Sec. IV-E).

*As typeset in the manuscript (source `gum_budget.tex`). Reference numbers in brackets are those of the manuscript.*

| Input quantity | Value source | Type | Distr. | u<sub>rel</sub> % | c<sub>Γ</sub> u<sub>rel</sub> | ν<sub>i</sub> |
|---|---|---|---|---|---|---|
| Thermal noise on amplitude, 1 frame | predicted, 1/√(2 SNR) | B<sup>a</sup> | Normal | 12.57 | 0.75 | 50 |
| Thermal noise, mean of 16 frames | predicted; s/√(n) if measured | B<sup>a</sup> | Normal | 3.14 | 0.19 | 50 |
| Calibration transfer, reference reflector | assumed ±0.5 dB RCS (= ±0.5 dB amplitude)<sup>b</sup> | B | Rect. | 3.32 | 0.20 | 50 |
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

**Notes.** Every input is *assumed*: a template of what a budget must contain, not a result. |Γ| from the target-to-reference amplitude ratio, then (9); c<sub>Γ</sub> maps relative u(|Γ|) to u(ε<sub>r</sub>). <sup>a</sup>Predicted from an SNR model (Type B); Type A, ν = n-1, only if evaluated from n repeated frames. Averaging reduces only that term, by √((1+(n-1)ρ)/n) for inter-frame correlation ρ; calibration does not average. On our IWRL6432 captures the lag-1 correlation is ρ̂<sub>1</sub> = 0.52, so 102 frames carry only about 32 independent ones: averaging must be evaluated, not assumed. Inputs treated as uncorrelated (conservative if the two ranges share an error). <sup>b</sup>As σ ∝ A<sup>2</sup>, 10log<sub>10</sub>(σ/σ<sub>0</sub>) = 20log<sub>10</sub>(A/A<sub>0</sub>): a ±0.5 dB RCS interval is the same ±0.5 dB in amplitude, so u<sub>rel</sub> = (ln 10/20)(0.5/√(3)) = 3.32 % to first order (3.42 % and U<sub>95</sub> = 0.62 at 16 frames from the exact half-width 10<sup>0.5/20</sup>-1); Monte Carlo draws the interval on the dB scale. Type B ν<sub>i</sub> = 50 (≈ 10 % reliability, GUM G.4.2); k from t at ν<sub>eff</sub> (Welch–Satterthwaite). Monte Carlo and first order agree to within 0.1 at 16 frames; at one frame the Monte Carlo interval is asymmetric, and near Γ → -1 only Monte Carlo is valid.
