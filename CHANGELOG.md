# Changelog

## Unreleased: HF reflection scatter

No version bump. No new parameter. Parameter IDs and ranges are unchanged. No limiter. No soft clip. UI, manufacturer, bundle id, and the plugin version are unchanged. `wetSettingGain` and the five K-weight trims were not refit. The loudness window stays **−4.50…+2.15 LU**. HOA W-only stays **−3…+0.25 LU**. The FDN low-shelf, ISO air absorption, the FDN velvet, modulation, and the 8 Hz loop high-pass are unchanged. `kEarlyFdnInject` is still **0.16**, and that feed is still the coherent image. This branch stacks on DSP batch 5 (`2e0bd6d`).

- **Listening reflections.** Each image used to be one fractional delay. The sum of those delays is the high-frequency comb: sparse clicks, and notches between arrivals a few milliseconds apart. `scatterCoeff` is steeper at high frequencies, but the running path only moves a broadband mean onto the diffuse bus. `ErWetBlur` is an allpass on the already-summed early field, so it cannot fill a magnitude notch. The low-shelf, the air filter, the FDN velvet, modulation, and the 8 Hz loop high-pass were measured against that comb and left in place.

  The listening outputs only (`earlyL`/`earlyR`, and the scattered speaker or HOA field) now split each image with one real pole at 2.4 kHz. The low band stays on the specular sample. Of the high band, amplitude **0.22** stays on that sample and the rest goes to **32** jittered velvet reads of one shared high-passed input. Spacing is 0.40 ms (about 12.8 ms across the cluster). Signs are ±. Amplitudes satisfy \(a_0^2 + N a_s^2 = 1\) with \(a_s = 0.17245\). The offset pattern is seeded by the tap delay, the image order, and the ear, so one FIR does not factor out of the sum. A regular grid was rejected: every offset on the same gap is a second comb. Satellite reads are integer and scaled by the air-filter magnitude at 8 kHz, so the shelf is not undone. The primary path still runs the per-tap air filter. The specular inject (`specL`/`specR`, the bed mono sum, HOA `specN`) is the unscattered image. A render that does not ask for the listening field is bit-identical.

- **How the comb was measured.** `IsmSanityCheck`, factory room 6×4×3 m, order 3, scatter 0.30, air 0.0012, RT60 3.2 s, makeup on, direct sound off, 48 kHz, one-sample impulse, 8192-point FFT. The residual is a ±20 Hz smooth of dB(|H|) minus a 1-octave smooth, over 4–14 kHz. RMS is that residual. Notch depth is the mean of the deepest seventh of the signed residual. Crest is peak/RMS of the 4–14 kHz slice of the first 40 ms.

  | | Before | After |
  | --- | ---: | ---: |
  | Full IR RMS, L / R (avg) | 4.89 / 4.65 (**4.77 dB**) | 4.19 / 4.08 (**4.13 dB**) |
  | Notch depth, L / R | 8.27 / 7.18 | **7.40 / 6.75** |
  | 0–40 ms L, RMS / notch | 5.06 / 8.69 | **4.23 / 7.41** |
  | Crest 0–40 ms, L / R | 6.56 / 6.57 | **4.56 / 4.11** |
  | 150–700 Hz mean level | | **−0.09 dB** |
  | Early L energy ratio | | **1.160** |
  | Specular inject, max abs delta | | **0** |

  The 0–24 ms left-ear RMS is 5.29 → 5.44 because that window cuts the velvet. The locked checks are the full-IR residual (more than 0.45 dB), the notch depth (more than 0.40 dB), the 0–40 ms residual (more than 0.50 dB), the crest (at least 20% on each ear), the 150–700 Hz window (1 dB), and a zero specular delta.

- **Loudness, not retuned.** Gated BS.1770 versus encoded dry, pink −18 dBFS RMS, 48 kHz, steady 3–6 s. Before is DSP batch 5. The compensation formula was not changed.

  | Layout | Before | After |
  | --- | ---: | ---: |
  | Stereo | −1.24 (38% −0.31) | **−1.29** (38% −0.32) |
  | 9.1.6 | −0.98 | **−1.05** (38% −0.25) |
  | ITU | −0.87 | **−0.93** (38% −0.23) |
  | Auro | −1.52 | **−1.59** (38% −0.37) |
  | FOA | −0.73 (W −0.35) | **−0.87** (W **−0.43**) |
  | HOA2 | −0.72 (W −0.04) | **−0.89** (W **−0.12**) |
  | HOA3 | −0.69 (W +0.11) | **−0.90** (W **+0.03**) |

  Spreads: stereo **−2.86…−0.74**, 9.1.6 **−1.31…−0.39**, HOA3 **−1.87…−0.64**, ITU **−1.20…−0.35**, Auro **−1.78…−1.00**, FOA **−1.82…−0.72**, HOA2 **−1.89…−0.68**. Stereo level-linearity stays **−1.29 LU**. Transient **−0.65 LU**. Air knob 0 / 0.02 on the default room is **−1.19 / −1.55 LU**; the cathedral early corner is **−0.17 / −2.95**. 44.1 kHz **−1.22 LU**, T30 **3.117 s**; 96 kHz **−1.20 LU**, T30 **3.174 s**. Processor mid T30 stays **3.117 s**, 6–10 kHz **2.074 s**, broadband reference **2.494 s**. Unmodulated L/R correlation stays **0.570**, modulated **0.512**. The sub-40 Hz ratio stays **0.720**.

- **Peaks, no limiter.** The 1 dB locks were not rewritten. Full-early combined corner (2×2×2 m, RT60 8 s, Early/Late 0, Output +12, −8 dBFS RMS): stereo +18.76 → **+18.60**, 9.1.6 +14.86 → **+14.66**, ITU +16.51 → **+16.11**, Auro +14.11 → **+13.83**, FOA +20.49 → **+20.57**, HOA2 +20.97 → **+21.05**, HOA3 +21.14 → **+21.22 dBFS**. Default Early/Late 0.70, same room, HOA3: Output 0 +9.02 → **+8.79**, Output +12 +21.02 → **+20.79**.

  Old sessions keep their parameter values. The listening early timbre is the part that changes: high frequencies of each image are a short cluster instead of one click. Knobs, IDs, and the inject coefficient are the same.

## Unreleased: Early and Late levels, factory presets, all-wall material

No version bump. Manufacturer code `FlRf`, plugin code `FrRv`, and bundle id `com.fullreflection.reverb` are unchanged. Existing APVTS ids are unchanged. Display name stays Lumora Veil. No limiter. The wet crossfade is unchanged at the default trims.

- **Knob faces.** Every rotary black face carries the reference lattice: even spacing, one soft dot size, full through the middle, then a radial gradient that thins the dots out to nothing at the rim. The light rim, meter, panel, and buttons stay clear. The arc and pointer stay above the dots.
- **Early and Late.** The console Early/Late mix knob is two knobs, Early and Late, both defaulting to 0 dB (`earlyLevel`, `lateLevel`, −60…+12 dB). They trim the early and late buses after the stored `earlyLateMix` crossfade (still default 0.70, still host-automatable, no longer drawn). At 0 dB the wet sum matches the previous tree. Master keeps Scatter at (114, 150), Pre-Delay at (264, 204) Ø80, the TAIL rule at y=348, HF Damping at (114, 450) Ø80, Modulation at (264, 396), Stereo Width at (264, 504), the unlabeled hairline at y=590, and the locked RT60, T60 Low, T60 High, meter, Dry/Wet, and Output positions. Early sits at (56, 258) and Late at (168, 258).
- **All walls.** Reflections keeps the six face materials and adds one extra combo, Set all walls. Choosing a material writes that choice onto every face.
- **Factory presets.** The header list has clear English names. None contain Hall or Room. Each preset only writes parameters the engine already has: existing size or fan geometry, RT60, HF damping, scatter, modulation, stereo width, pre-delay, Early/Late trims, and an optional material on all six faces. The Size menu still does not write RT60. Size and fan menu labels drop the star and the old Hall / Room / “-ish” wording; the geometry keys are unchanged.

## Unreleased: DSP batch 5

No version bump. Parameter IDs and ranges are unchanged. No new parameter. No third-octave GEQ. No limiter. UI, manufacturer, and bundle id are unchanged. Modulation, velvet noise, air absorption, `wetSettingGain`, and the early-to-late handoff gain are unchanged. This branch stacks on DSP batch 4 (`78be57a`).

- **FDN loop attenuation.** Each delay line used two constant gains blended by a one-pole at 4 kHz. That blend is the low-band gain at DC and does not reach the high-band gain at Nyquist, so T60 Low and T60 High were not the two ends of one curve. The blend inside the loop is now the first-order low shelf of Välimäki, Prawda, and Schlecht (IEEE SPL 31, 2024, eq. 6), the pre-filter only. Crossover stays at 4 kHz. The paper’s 300 Hz example is not used.

  The shelf endpoints are the two existing knobs. DC gain is \(10^{-3 m / (T_{60,\mathrm{lo}} f_s)}\) with \(T_{60,\mathrm{lo}} = \mathrm{RT60}\times\texttt{t60Lo}\). Nyquist gain is the same formula with \(T_{60,\mathrm{hi,knob}} = \mathrm{RT60}\times\texttt{t60Hi}\). HF damping, room keep, and `ceilingColor` stay on a second shelf cascaded after it: DC gain 1, Nyquist gain \(g(T_{60,\mathrm{hi}})/g(T_{60,\mathrm{hi,knob}})\), same crossover. At HF damping 0 with those keeps at 1 the second shelf is unity, so the shortening is not inside the T60 shelf. \(T_{60,\mathrm{hi}}\) is still \(\mathrm{RT60}\times\texttt{t60Hi}\times\) HF damping × the keeps. A longer delay raises both endpoint gains to \(m_2/m_1\) and reuses the same crossover. `LoopShelfCheck` locks DC, Nyquist, the 4 kHz geometric mean, and that length scaling.

- **T60, remeasured.** HF 0 and both T60 knobs at 1 collapse the shelf to the old constant gain. Schroeder T30 (HF 0, knob 3.20 s) is unchanged: broadband **3.317 / 3.289 / 3.290 s** and 6–10 kHz **3.326 / 3.296 / 3.301 s** at modulation 0 / 30% / 100%. With HF damping on, 6–10 kHz moves toward the air-band target because Nyquist is actually \(g(T_{60,\mathrm{hi}})\):

  | Case | Before | After | Air-band target |
  | --- | ---: | ---: | ---: |
  | Factory broadband, HF 0.28, mod 30%, room 4.333 m | 2.571 s | **2.509 s** | body 3.20 / air 1.852 |
  | Factory 6–10 kHz, same point | 2.295 s | **2.073 s** | 1.852 s |
  | Dome broadband, HF 0.28, mod 0, room 15.333 m | 2.478 s | **2.480 s** | |
  | Dome 6–10 kHz, same point | 1.945 s | **1.679 s** | 1.408 s |

  `IsmSanityCheck` still requires factory broadband inside **2.50–2.72 s**, HF 0 within 10% of 3.20 s, and the dome air band shorter at HF 0.28 than at HF 0. The 8 Hz loop high-pass is still a separate stage after the shelves.

- **Join level.** The velvet bridge still uses the old one-pole first-arrival weight, trim 1.35, and the same timing. `handoffGainFromEdr` is untouched. One pass of the shelf is darker than the old blend, so a broadband impulse’s late onset is quieter. Studio Live, RT60 0.35 s, HF 0.35: join/pre **0.0848 → 0.0749**. The assert is now 0.070 (was 0.080). The 4 ms handoff bins: peak still **28 ms at −20.71 dB**; deepest later bin **52 ms at −32.68 dB** (**11.97 dB** down; previous tree **11.85 dB**; assert remains 13.5 dB). After the fade, FDN is **−19.06 dB** (was **−18.88 dB**).
- **Sub-40 Hz and the processor.** On `FdnReverb::process` at RT60 8 s, HF 0.28, the 7–8 s / 4–5 s sub-40 Hz ratio stays **0.720** and the late low-passed energy stays **4.22e-5**. Its share of broadband moves **0.0194 → 0.0216** because the air band is shorter (`eAll/n` 2.173e-3 → 1.950e-3), not because the sub is growing. `FrrDspBatch2` allows that share up to 0.030 (was 0.020). Constant-input tail mean is **−3.90e-5**. Through `processBlock` at the shipped defaults: 125–250 Hz **3.306 s**, 500 Hz–1 kHz **3.117 s** (previous tree documented 3.146 s; still inside ±10% of 3.20 s), 6–10 kHz **2.072 s**, broadband reference **2.496 s**. Unmodulated L/R correlation stays **0.570**, modulated **0.512**. The 2×2×2 HOA3 peak cell stays **+9.02 / +21.02 dBFS**. `FrrDspBatch1` still passes. The five K-weight trims were not refit. Gated loudness versus encoded dry moved because the air band is shorter: stereo **−1.05 → −1.24 LU** (38% mix −0.31), 9.1.6 **−0.81 → −0.98**, ITU **−0.70 → −0.87**, Auro **−1.35 → −1.52**, FOA **−0.68 → −0.73** (W-only −0.35), HOA2 **−0.68 → −0.72** (W-only −0.04), HOA3 **−0.66 → −0.69** (W-only +0.11). Grid spreads: stereo **−2.86…−0.61**, 9.1.6 **−1.31…−0.39**, HOA3 **−1.87…−0.57**, ITU **−1.14…−0.24**, Auro **−1.78…−0.99**, FOA **−1.82…−0.60**, HOA2 **−1.89…−0.59**. Stereo level-linearity stays **−1.24 LU**. Transient **−0.74 LU**. Air knob 0 / 0.02 on the default room is **−1.13 / −1.48 LU**; the cathedral early corner stays **−0.12 / −2.59**. 44.1 kHz **−1.17 LU**, T30 **3.117 s**; 96 kHz **−1.26 LU**, T30 **3.173 s**. The window stays **−4.50…+2.15 LU**. HOA W-only stays **−3…+0.25 LU**.

## Unreleased: DSP batch 4

No version bump. Parameter IDs and ranges are unchanged. `dryWet` stays default 1.0. Size still does not write RT60. The five K-weight trims and the bus ratios \(R\) are not refit. There is no limiter and no soft clip. This branch stacks on the squash of batches 1–3 (`5a7cdf7`). The loudness window stays **−4.50…+2.15 LU**. HOA W-only stays **−3…+0.25 LU**. It was not widened.

- **Air, second stage.** The batch 3 one-pole matched ISO 9613-1 only at 1 kHz and 8 kHz and under-absorbed above that. At the default knob (0.0012 = 1× ISO, 48 kHz) the error in dB, positive meaning under-absorbed, was:

  | Path | 16 kHz one-pole | 16 kHz shelf |
  | ---: | ---: | ---: |
  | 10 m | +1.07 | −0.03 |
  | 40 m | +6.89 | −0.00 |
  | 80 m | +16.40 | −0.01 |

  The running filter is that one-pole plus an RBJ high shelf and a broadband gain. 1 kHz and 8 kHz stay on ISO (10 m |H|·g is still **0.99464** and **0.88584**; α is still **0.004665** and **0.105291 dB/m**). Full default-knob table, one-pole → shelf:

  | | 10 m | 40 m | 80 m |
  | --- | ---: | ---: | ---: |
  | 1 kHz | +0.00 → +0.00 | +0.00 → +0.00 | −0.00 → −0.00 |
  | 4 kHz | −0.03 → −0.00 | −0.43 → −0.09 | −1.75 → −0.67 |
  | 8 kHz | +0.00 → +0.00 | +0.00 → +0.00 | +0.00 → −0.00 |
  | 10 kHz | +0.12 → +0.00 | +1.01 → +0.13 | +2.78 → −0.08 |
  | 12 kHz | +0.33 → −0.00 | +2.55 → +0.20 | +6.56 → −0.27 |
  | 16 kHz | +1.07 → −0.03 | +6.89 → −0.00 | +16.40 → −0.01 |
  | 20 kHz | +2.22 → +0.15 | +12.47 → +0.58 | +28.27 → +0.26 |

  The knob stays `airAbsorption`, 0…0.02, default 0.0012, host unit **1/m**. It is a scale, not α in dB/m. 0 still bypasses. Air is still applied on the early taps only. The FDN loop gain is unchanged. A shelf dark enough to follow ISO at the 200 m design clamp (knob 0.02 on a 12 m path, x = 200 m) restores 1 kHz with a broadband gain and lifts the lows. The fit rejects that: measured gain **1.013**, 100 Hz versus 1 kHz **+1.04 dB**, 1 kHz **+0.00 dB** versus ISO, 16 kHz **+32.51 dB** short. That shortfall is the limit of this two-stage fit. It is not closed by boosting bass.

- **Wet setting gain, anchors refit.** Compensation stays parameter-derived. Shipped defaults still return exactly 1. The one-knob curves are unchanged. Two corners were off: stacking RT60 8 s, Scatter 0 and HF 0 over-predicted late power (Auro full-late Vocal Booth **−4.38 LU**), and the stereo cathedral early corner was **+1.93 LU** after the shelf (batch 3 one-pole was **+2.01 LU**). The late power is now divided by \(1 + 3.98 \cdot \mathrm{excess}\), where excess is the product of how far each of those three factors sits above 1. Any one of them on its default leaves the divisor at 1. Stereo cathedral early power is **0.080** instead of **0.041** (other buses stay 0.041). Gated BS.1770 versus encoded dry, pink −18 dBFS RMS, 48 kHz, steady 3–6 s. Before is batch 3; after is this tree:

  | Layout | Default before | Default after | Spread before | Spread after |
  | --- | ---: | ---: | ---: | ---: |
  | Stereo | −1.04 (38% −0.26) | −1.05 (38% −0.26) | −4.17…+2.01 | −1.85…−0.46 |
  | 9.1.6 | −0.79 (−0.19) | −0.81 (−0.20) | −3.77…−0.35 | −1.05…−0.39 |
  | ITU | −0.68 (−0.17) | −0.70 (−0.17) | −3.73…+0.02 | −0.94…+0.02 |
  | Auro | −1.33 (−0.32) | −1.35 (−0.32) | −4.38…−0.40 | −1.53…−0.40 |
  | FOA | −0.64 (−0.17) | −0.68 (−0.18) | −4.10…−0.54 | −1.07…−0.60 |
  | HOA2 | −0.63 (−0.17) | −0.68 (−0.18) | −4.06…−0.53 | −1.07…−0.59 |
  | HOA3 | −0.61 (−0.16) | −0.66 (−0.17) | −4.02…−0.50 | −1.20…−0.55 |

  W-only after: FOA **−0.31**, HOA2 **0.00**, HOA3 **+0.15** (before −0.27 / +0.04 / +0.19). Air is not a factor in the formula. Stereo cells at the knob ends, same window: air 0 default **−0.95 LU**, air 0 cathedral early **−0.12**, air 0.02 default **−1.28**, air 0.02 cathedral early **−2.59**. Stereo level-linearity stays **−1.05 LU**. Transient **−0.36 LU**. 44.1 kHz **−0.99 LU**, T30 **3.148 s**; 96 kHz **−1.14 LU**, T30 **3.192 s**. Processor mid T30 **3.146 s**, broadband **2.569 s**.

- **Peaks, remeasured, no limiter.** Full-early combined corner stayed within 0.02 dB of the batch 3 locks: stereo **+18.75**, 9.1.6 **+14.85**, ITU **+16.52**, Auro **+14.09**, FOA **+20.50**, HOA2 **+20.98**, HOA3 **+21.15 dBFS**. Default Early/Late 0.70 HOA3 cell: Output 0 **+9.03**, Output +12 **+21.03**. FDN delay-crossfade ratio stays **0.72** (steady 0.4468, jump 0.3212).

## Unreleased: DSP batch 3

No version bump. Parameter IDs and ranges are unchanged. `dryWet` stays default 1.0. Size still does not write RT60. The five K-weight trims and the bus ratios \(R\) are not refit. This branch stacks on DSP batch 2.

- **ISM→FDN handoff.** Early energy on the default 6×4×3 m room (scatter 0, RT60 3.2 s) falls to a quarter of its peak at **32.00 ms**. D3 fade0 is **41.00 ms**, fade **18.00 ms**. The shortest FDN line is still about 46 ms, so the tank cannot start in that gap. A parallel velvet reads the pre-delay buffer and is added on the shortest line’s output, spanning at most the last 40 ms before the line onset. Trim is 1.35. `IsmSanityCheck` mixes ER (delayed by the 8 ms pre-delay) and FDN at Early/Late 0.70 and prints 4 ms bins. The early peak is 28 ms at **−20.48 dB**. The deepest later bin through 100 ms is 52 ms at **−32.53 dB** (**12.05 dB** down; the assert is 13.5 dB). No later bin exceeds the peak (hottest is the peak). FDN energy in the peak bin is under 1% of the ER energy. After the fade, ER is **−200 dB** and FDN is **−18.88 dB**.

  | ms | ER dB | FDN dB | wet dB |
  | ---: | ---: | ---: | ---: |
  | 16 | −13.11 | −200 | −28.30 |
  | 20 | −7.87 | −200 | −23.06 |
  | 24 | −6.64 | −200 | −21.83 |
  | 28 | −5.29 | −200 | −20.48 |
  | 32 | −10.01 | −200 | −25.20 |
  | 36 | −12.26 | −127 | −27.45 |
  | 40 | −20.17 | −30.36 | −31.30 |
  | 44 | −23.60 | −30.36 | −32.34 |
  | 48 | −19.39 | −31.38 | −31.54 |
  | 52 | −29.48 | −29.71 | −32.53 |
  | 56 | −31.50 | −26.48 | −29.71 |
  | 60 | −35.71 | −23.80 | −26.89 |
  | 64 | −200 | −23.65 | −26.74 |

- **FDN delay crossfade on this tree.** Batch 2 locked the RT60 3.2→8 s adjacent-sample ratio at **0.90** (steady 0.400, jump 0.360). The 12 ms velvet inject moves that ratio to **0.72** (steady 0.446, jump 0.322). `FrrDspBatch2` locks 0.72 here, and still requires the jump under 4× the steady step.
- **Velvet-noise diffusion.** The documented injection path (after the fractional pre-delay, before `inputScale_` and the delay lines) is a deterministic sparse ±1 FIR built in `prepare` (LCG seed `0x51F1E7`). Td = 0.5 ms, first tap at sample 0, tank uses taps inside 12 ms, amplitude \(1/\sqrt{N}\). Lines 0–5 stay bare. Abel echo density η on the first 30 ms: **0.046 → 0.390**. Unmodulated L/R correlation **0.570**, modulated **0.509**, floor 0.50. `FrrDspBatch2` asserts the density rise and the correlation floor. Loop gain is unchanged. Factory broadband T30 (HF 0.28, modulation 30%, room mean 4.333 m) moves **2.651 → 2.571 s** because the −5…−35 dB fit no longer starts on a one-sample onset. 6–10 kHz stays **2.295 s**. `IsmSanityCheck` window is **2.50–2.72 s**. Processor broadband on the shipped defaults is **2.568 s**; 500 Hz–1 kHz is **3.146 s**.
- **Air, ISO 9613-1:1993, fixed atmosphere.** 20 °C, 50% RH, 101.325 kPa. No new parameter. `airAbsorption` stays 0…0.02, default 0.0012, unit 1/m. The knob is a scale, not α in dB/m. 0 bypasses (pole 0, gain 1). 0.0012 means 1× ISO. α(1 kHz) = **0.004665 dB/m**, α(8 kHz) = **0.105291 dB/m**. A one-pole plus a broadband gain matches \(10^{-\alpha r \cdot\mathrm{scale}/20}\) only at those two frequencies. At 10 m and the default knob, |H|·g is **0.99464** and **0.88584**. Limits: below 1 kHz the level stays at the 1 kHz loss; a one-pole can add at most about 18 dB more loss at 8 kHz than at 1 kHz and longer paths sit on a 180 Hz pole floor; the 1 kHz term does not saturate. `wetSettingGain` does not include this absorption. The 1.1.0 cutoff (2.2–14 kHz) and \(\mathrm{e}^{-0.2\alpha r}\) are not what the code implements.
- **Loudness, re-measured, trims not refit.** Gated BS.1770 versus encoded dry, pink −18 dBFS RMS, 48 kHz, steady 3–6 s. Defaults: stereo **−1.04 LU** (38% −0.26), 9.1.6 **−0.79** (−0.19), ITU **−0.68** (−0.17), Auro **−1.33** (−0.32), FOA **−0.64** (−0.17, W-only −0.27), HOA2 **−0.63** (−0.17, W-only +0.04), HOA3 **−0.61** (−0.16, W-only +0.19). Spreads: stereo **−4.17…+2.01**, 9.1.6 **−3.77…−0.35**, HOA3 **−4.02…−0.50**, ITU **−3.73…+0.02**, Auro **−4.38…−0.40**, FOA **−4.10…−0.54**, HOA2 **−4.06…−0.53**. The +2.01 cell is stereo, RT60 0.50 s, mix 0, scatter 1, HF 1, cathedral (early path, ISO air). The −4.38 cell is Auro, RT60 8 s, mix 1, scatter 0, HF 0, Vocal Booth. `FrrDspBatch1` now requires **−4.50…+2.15 LU**, and HOA W-only **−3…+0.25 LU**. Stereo level-linearity stays **−1.04 LU** from scale 0.0593 through 2.97. Transient **−0.32 LU** at full level and at −20 dB. Stereo at 44.1 kHz **−0.98 LU**, T30 **3.148 s**; at 96 kHz **−1.13 LU**, T30 **3.192 s**.
- **Peaks on this tree, no limiter.** Full-early combined corner (2×2×2 m, RT60 8 s, Early/Late 0, Output +12, −8 dBFS): stereo **+18.76**, 9.1.6 **+14.86**, ITU **+16.51**, Auro **+14.11**, FOA **+20.49**, HOA2 **+20.97**, HOA3 **+21.14 dBFS**. Default Early/Late 0.70, same room, HOA3: Output 0 **+9.02 dBFS**, Output +12 **+21.02 dBFS**. Gain-0 matrix worst **+10.12 dBFS** (HOA3, RT60 0.30 s, large room, −8). Output-+12 sweep worst **+21.37 dBFS** (HOA3, RT60 3.20 s, 2×2×2, −8). Early-only sweep worst **+9.60 dBFS**. 6×4×3 m at −18 dBFS worst **−1.49 dBFS**. History only: pre-compensation early-only +23.55 dBFS, and the batch 2 locks +20.99 / +8.28 / +20.28.

## Unreleased: DSP batch 2

No version bump. Parameter IDs and ranges are unchanged. `dryWet` stays default 1.0. Size still does not write RT60. This branch stacks on DSP batch 1.

- **FDN DC, at the source.** The all-ones Hadamard mode only loses the absorption, so a constant drive builds a DC resonance. Fully zero-mean injection removes the musical Mid image (unmodulated L/R correlation fell to 0.405; the contract is > 0.55). The inject therefore keeps its common term (diff weight 0.46). An 8 Hz one-pole high-pass inside `absorb()` kills the mode. The 25 Hz wet high-pass stays a safety net. On `FdnReverb::process` directly (RT60 8 s, before the 25 Hz high-pass): sub-40 Hz energy at 7–8 s / 4–5 s is **0.938**, late low-pass share of broadband **0.0033**, constant-input tail mean **2.64e-5**. Unmodulated correlation **0.570**, modulated **0.512** (floor 0.50). `FrrDspBatch2` asserts those two correlations (window ±0.015) and the 0.50 floor. Factory broadband T30 moved **2.662 → 2.651 s** and stays in the 2.60–2.72 s window. The 8 Hz loop high-pass is not free: at RT60 3.2 s it shortens T60 by about **15% at 31.5 Hz (about 2.71 s)**, about **4% at 63 Hz**, and a negligible amount from 125 Hz up. There is no absorption compensation for that. Mid-band T60 stays on the knob.
- **Loudness trims, re-measured, not refit.** Gated BS.1770 versus encoded dry, pink −18 dBFS RMS, 48 kHz, defaults, steady 3–6 s, same trims as batch 1: stereo **−1.02 LU** (38% mix −0.24), 9.1.6 **−0.79** (−0.20), ITU **−0.70** (−0.18), Auro **−1.38** (−0.34), FOA **−1.00** (−0.24, W-only −0.63), HOA2 **−1.01** (−0.24, W-only −0.32), HOA3 **−1.00** (−0.24, W-only −0.17). Stereo at 44.1 kHz **−1.12 LU**, 500 Hz–1 kHz T30 **3.195 s**; at 96 kHz **−1.45 LU**, T30 **3.198 s**. Processor mid T30 at 48 kHz **3.214 s**. On this branch the default-mix peak cell is produced by `FrrDspBatch2`: HOA3, RT60 8 s, true 2×2×2 m, −8 dBFS RMS, Early/Late left at 0.70, Output 0 **+8.28 dBFS**, Output +12 **+20.28 dBFS** (within 1 dB). These two post-compensation peaks are different cells, both remeasured on this tree (8 Hz loop high-pass and `wetSettingGain`): the **full-early** combined corner is HOA3 **+20.99 dBFS** (2×2×2 m, RT60 8 s, Early/Late 0, Output +12, −8 dBFS; Auro 13.1 on that corner is **+13.79 dBFS**). The **Early/Late 0.70** cell on the same room is Output 0 **+8.28 dBFS** and Output +12 **+20.28 dBFS**. Other current ceilings: gain-0 matrix **+9.04 dBFS** (HOA3, RT60 0.30 s, 2×2×2 m, −8), output-+12 sweep **+20.96 dBFS** (HOA3, RT60 3.20 s, 2×2×2, −8), early-only sweep **+9.18 dBFS** (this is the compensated value of the old early-only cell), 6×4×3 m at −18 dBFS **−1.56 dBFS**. History only, before knob compensation: #11 output-+12 worst **+25.59 dBFS** and early-only **+23.55 dBFS** (no 8 Hz blocker); this branch’s 8 Hz blocker without compensation, same Early/Late 0.70 cell, **+13.72 / +25.72 dBFS**. LFE/L **−32.35 dB** (9.1.6) and **−33.17 dB** (Auro). M5 normalized (inject1−0)/inject0 is **+0.35 to +0.44 dB**. The full −4…+2 loudness grid was re-run on this tree (not only the defaults). Spreads: stereo **−3.44…+1.57 LU** (default −1.02), 9.1.6 **−3.18…−0.05** (−0.79), HOA3 **−3.49…−0.92** (−1.00), ITU **−3.14…+0.40** (−0.70), Auro **−3.76…−0.01** (default −1.38; loud corner −3.76 with its own \(R = 2.310\)), FOA **−3.55…−0.98**, HOA2 **−3.52…−0.99**. The point-by-point After column in the batch 1 section is that same run. Versus the grid before the 8 Hz blocker every edge moved by less than 0.1 LU.
- **H1.** ISM geometry publishes a crossfade over ~20 ms (equal power, three banks). Only the audio thread writes `fadeFrom_`. `publish()` exchanges one atomic bank index (release). If the audio thread is inside `process()`, the new geometry stays in a message-thread pending slot and is applied at the start of the next `process()` while `audioBusy_` is still 0. It does not write the bank being read, including after the old 8000-spin timeout. A rebuild during the fade does not drop the bank still being heard. `FrrDspBatch2` publishes from another thread during a block and requires that block to match a render that did not publish (max difference 0). Source step, steady adjacent sample 0.529, jump 0.483, ratio **0.91**.
- **H3.** FDN delay-length changes crossfade two fixed reads over ~20 ms (no Doppler slew). RT60 3.2→8 s on this head: steady 0.400, jump 0.360, ratio **0.90**. The tank config reads back **8.000 s**.
- **M6.** Bypass crossfades over 15 ms (prepare snaps if bypass is already on). Sine 440 Hz step ratio **1.26**. Pre-delay now delays the early path as well as the late path (the FDN inject is not delayed a second time). Onset shift: 8 ms → **8.00 ms**, 50 ms → **50.00 ms**. A Pre-Delay target that changes during the 20 ms equal-power crossfade freezes the blend already playing and fades from that to the new target, so the read does not step. The FDN input pre-delay (`armPredelay`) does the same freeze: a 1 kHz adjacent step mid-fade is 0.0126 against 0.0139 during the fade. Scatter, early inject, FDN gains and late width ramp ~20 ms after the first block.
- **H2.** Product polygonal ISM is BFS with a 4096 visit cap and an inaudible-branch prune. The node table is one per thread (`thread_local`), so two instances rebuilding geometry at once cannot overwrite each other's walk. DFS remains for comparison. Order-2 L-shape: DFS 14 images, BFS 14, **missing 0**. Polygon order 5 with DFS capped at 256: DFS kept 3, BFS kept 53, **missing 0**. `FrrDspBatch2` runs two threads against a sequential L-shape reference.
- **M1.** L-shape order 4 keeps 44 images, drops **3** occluded and 890 invalid. Valid+Visible is segment blocking, not diffraction. Image sources sit outside the room, so a notch-rectangle coordinate test is the wrong gate (7 mirrors land in that outside rectangle).
- **M2.** A wall that is parallel to the longest wall of the same cardinal and more than 0.25 m off its line uses the global β (`hitsShared`). Fan and ellipse segments stay on the face trim (fanHall Left β still changes ER energy: 1.293e-2 → 1.145e-2). L-shape: 6 walls, **2** shared, **1** unique Right, 16 images with `hitsShared`.
- **Honesty.** `hoaBinauralMonitor` is gone from the DSP. The `binauralMonitor` parameter ID remains so sessions load; the name is `Binaural Monitor (unused)` and the parameter is not automatable. `processBlock` difference with the toggle on is **0**. Early pre-delay matches the late pre-delay. Speaker pan is described as a 4-loudspeaker amplitude pan (energy ≈ 1), not VBAP. The EDC step check runs on `processBlock` (max adjacent 10 ms jump in 20–160 ms **2.33 dB**). Processor T30 on one 8 s impulse, modulation 30%: 125–250 Hz **3.269 s**, 500 Hz–1 kHz **3.214 s**, 6–10 kHz **2.303 s**. HOA3 dry/wet 0, R-only, matches `encodeHoaAcnSn3d` on ACN 0–15 (max error **1.6e-8**).

## Unreleased: DSP batch 1

No version bump. Parameter IDs and ranges are unchanged. The one default change is `dryWet` **0.38 → 1.0** (100% wet); other defaults are unchanged. A saved session keeps its stored Dry/Wet. Size still does not write RT60. Stereo `process()` is still the stereo entry; 9.1.6, Auro 13.1 and FOA/HOA stay on their buses.

> **Sessions saved before the 25 Hz wet high-pass and the K-weighted trims will play the wet bus about 10 dB louder relative to dry. Rebalance them.** There is no legacy gain path (the product is unreleased). `getStateInformation` writes `frrStateVersion` 1 so a later migration can see the tag; old XML without the tag still loads. **New instances open at 100% wet**, which is the send/aux level. On an insert you hear no dry until you lower Dry/Wet.

- **C1.** `prepareToPlay` calls `applyLateConfig()` after `rebuildEarly()`. A fresh instance was running `FdnConfig` defaults (RT60 2.5, HF 0.35, modulation 0, Late Width 1.0), and late parameters restored by `setStateInformation` before `prepare` were dropped. After prepare the tank matches the APVTS (shipped defaults 3.20 / 0.28 / 0.30 / 1.20). `FrrDspBatch1` renders an impulse on a fresh processor and on setState-then-prepare.
- **C2.** Removed the cross-line `diff` term in `process`, `processSurround` and `processSurroundMimo`, so the feedback matrix is the unitary Hadamard again. Modulation depth is a delay excursion (peak **0.25 ms** at 100%, about **1.9 cents** on the 0.71 Hz line, about **0.6 cents** at the 30% default). A 0→1 jump ramps over **32 ms**. Each line is a quadrature oscillator with a fixed incommensurate phase. Modulated reads are a first-order Thiran allpass. Modulation 0 keeps integer taps. Measured T30 (Schroeder, −5 to −35 dB fit, HF damping 0, knob **3.20 s**). The “before” columns are the cross-line diff term; 6–10 kHz was not measured on that build:

  | Modulation | Broadband before | 500 Hz–1 kHz before | Broadband after | 500 Hz–1 kHz after | 6–10 kHz after |
  | --- | ---: | ---: | ---: | ---: | ---: |
  | 0% | 3.308 s | 3.308 s | 3.308 s | 3.308 s | 3.308 s |
  | 30% | 1.827 s | 2.016 s | 3.284 s | 3.284 s | 3.288 s |
  | 100% | 1.039 s | 1.225 s | 3.292 s | 3.277 s | 3.296 s |

  6–10 kHz at modulation 30% is **−0.6%** vs modulation 0 (3.288 s vs 3.308 s); at 100% it is **−0.4%** (3.296 s). `IsmSanityCheck` requires broadband and 500 Hz–1 kHz within 10% of 3.20 s, and 6–10 kHz at modulation 30% within 10% of modulation 0.
- **Default tail.** Presets tuned by ear need re-listening. With modulation on, the tail at the 3.2 s knob is longer than before this batch: HF damping 0, broadband T30 was **1.827 s** at modulation 30% and **1.039 s** at 100%, and is now **3.284 s** and **3.292 s** (about 1.8 s before, about 3.3 s now). **RT60 is the mid-frequency T60 (roughly ISO 3382 T_mid); HF Damping shortens the highs.** Through `processBlock` at the shipped defaults (RT60 3.2 s, HF 0.28, modulation 30%) the 500 Hz–1 kHz T30 is **3.202 s**. `FrrDspBatch1` requires that figure within ±10% of 3.2 s. Broadband Schroeder T30 is a reference figure only: **2.662 s** on the FDN at HF 0.28 / modulation 30% / room mean 4.333 m (6–10 kHz **2.295 s**; `IsmSanityCheck` window **2.60–2.72 s**), and **2.626 s** on the processor output. HF damping multiplies only the air band by `hfKeep = 1/(1+2.6·hf)` (0.579 at 0.28), so `t60Hi` is **1.852 s** while `t60Lo` stays **3.20 s**. One Schroeder slope on the full-band energy, from −5 to −35 dB, falls between those two decays. `k = min(1, hf/0.28)` only fades the extra room-size and `ceilingColor` shortening; at this room those keeps are 1, so they are not what pulls the broadband reference down.
- **HF damping.** At HF 0, `roomKeep` and `ceilKeep` are 1, so a large room plus a dome is no longer shortened (`t60Hi` **2.415 s → 3.200 s** on a 3.20 s knob). The fix fades out with `k = min(1, hf/0.28)` and matches the a915317 formulas exactly at HF 0.28 and above (Fan/Wrap domes: fanIntimate `t60Hi` 0.921633 s, symphonyWrap 1.246738 s, fanArena 1.760285 s, ellipseCourt 1.048681 s, each on that preset’s suggested RT60). Measured Schroeder T30, fanArena room mean 15.333 m, dome `ceilingColor` 0.08, knob 3.20 s, modulation 0: HF 0 broadband **3.308 s**, 6–10 kHz **3.308 s**; HF 0.28 broadband **2.625 s**, 6–10 kHz **1.940 s** (parameter `t60Hi` 1.408 s — the 6–10 kHz fit sits above the one-pole split).
- **H4.** Mono/stereo dry into a wider output is encoded for that layout. Mono into Ambisonics is W only (SN3D). Stereo into Ambisonics is two virtual sources at ±30° through `encodeHoaAcnSn3d`, equal-power. Mono into a bed goes to centre (equal-power L/R only if the bed has no centre). Stereo into a bed is L to L and R to R. A matching full-bus input (FOA-in, bed-in) stays a channel passthrough. **Bypass uses that same encoded dry**, including output gain, on every layout. The gain is `gainSm_` (the 30 ms output smoother), not a raw read of the knob, so toggling Bypass mid-ramp does not step the level. `FrrDspBatch1` compares a bypass window during a 0→+12 dB ramp with a render that never bypasses. It no longer returns the raw buffer (which left stereo L on W and R on ACN1). `FrrDspBatch1` checks bypass against dry/wet 0 at +6 dB output gain; the maximum sample error is 0.
- **H5.** Mono/stereo into FOA/HOA still uses `processSurround` (not MIMO) but Late Width goes through `applyLateWidthHoa`, not the bed mean. At width 1.2, W energy stays **1.000×** the width-1 render and Y goes to **1.440×**. The bed law on the same HOA field moved W to **1.395×**.
- **M5.** Speaker-bed early injection into the FDN is the pre-pan specular mono bus `0.5·(xL·gL + xR·gR)`, the same sum stereo injects. Scatter 0, modulation 0, three source positions, 100–625 ms. The compared figure is (inject 1 − inject 0) / inject 0, so a common output makeup cancels. Versus stereo:

  | Bed | Source | (inject1−0)/inject0 |
  | --- | --- | ---: |
  | 9.1.6 | left | +0.40 dB |
  | 9.1.6 | centre | +0.35 dB |
  | 9.1.6 | highBack | +0.36 dB |
  | Auro 13.1 | left | +0.39 dB |
  | Auro 13.1 | centre | +0.32 dB |
  | Auro 13.1 | highBack | +0.32 dB |

  The 25 Hz wet high-pass moved these ratios (the previous unweighted-trim build read −1.21 to −1.05 dB). They stay inside ±1.5 dB. Raw inject=1 versus stereo is about **−2.67 dB** (9.1.6) and **−3.21 dB** (Auro): **reference only, includes trim**. Raw inject1−inject0 is about **−2.3 dB** (9.1.6) and **−2.8 to −2.9 dB** (Auro), also reference only and also includes the trim. The normalized ratio above cancels a common makeup.
- **Dry/Wet default.** New instances open at **100% wet** (`dryWet` default 1.0) for send use. The ID stays `dryWet` and the range stays 0…1. `setStateInformation` restores a stored value, so an existing session does not jump to 100%. `FrrDspBatch1` checks a fresh processor is 1.0 and a session saved at 0.38 reloads 0.38.
- **Wet level.** The previous unweighted makeup (stereo +10.18 dB, beds +17.70 dB, one shared ambi +14.02 dB) was aligning sub-bass. The root cause is the FDN’s DC-aligned mode: the Hadamard +1 eigenvector loop only loses the absorption, so a DC resonance forms in the tank. The 25 Hz 2nd-order Butterworth high-pass on the wet sum is a safety net in front of a per-bus trim. The trim is gated BS.1770 loudness against the **encoded dry** (dry/wet 0; bypass now writes that same signal). FOA, HOA2 and HOA3 each have their own trim. LFE is high-passed and does not take the trim. Channel weights follow BS.1770: side surrounds at ±90° and wides are 1.41 (+1.5 dB), rear surrounds are 1.0, ITU/Auro ~110° surrounds stay 1.41, LFE is 0. `outputGain` is still −24…+12 dB, default 0. The RT60 knob stops at **8 s**. There is no soft clipper. IN/OUT/ER/LATE meters read post-trim levels. Wet samples that are NaN or denormal are replaced with 0. A constant-power dry/wet norm, `1/sqrt((1−dw)²+dw²)`, is 1 at 0% and 100% and **+2.77 dB** at a 38% mix. Pink noise, each channel −18 dBFS RMS, 48 kHz, other knobs at their defaults, gated LUFS, steady 3–6 s. “Before” is trim = 1 after the high-pass. Target window for 100% wet is 0 to −3 LU.

  | Layout | Trim | 100% wet before | 100% wet after | 38% mix after |
  | --- | ---: | ---: | ---: | ---: |
  | Stereo | +19.36 dB | −20.36 LU | −1.02 LU | −0.24 LU |
  | 9.1.6 | +21.03 dB | −22.03 LU | −0.79 LU | −0.20 LU |
  | ITU 9.1.6 | +21.03 dB | −22.03 LU | −0.70 LU | −0.18 LU |
  | Auro 13.1 | +21.03 dB | −22.13 LU | −1.38 LU | −0.34 LU |
  | FOA | +22.91 dB | −23.91 LU | −1.00 LU | −0.24 LU |
  | HOA2 | +23.22 dB | −24.22 LU | −1.01 LU | −0.24 LU |
  | HOA3 | +23.37 dB | −24.37 LU | −1.00 LU | −0.24 LU |

  `FrrDspBatch1` requires 100% wet in [−3, +0.15] LU and the 38% mix in [−3, +1.5] LU, both versus encoded dry. At −18 dBFS RMS on the default room, wet, 38% mix and a 50 ms burst all peak under 0 dBFS (loudest wet −2.36 dBFS on HOA3, loudest 38% mix −4.06 dBFS on HOA3, loudest burst −3.51 dBFS on HOA3). LFE/L power is −32.18 dB (9.1.6) and −32.93 dB (Auro), about 21 dB below a trimmed full-range channel. C2 did not cause the old deficit: the cross-line term was applied after the output read, and lengthening T60 raised steady-state energy by about 2.5 dB.

  **Peaks, 100% wet. The plug-in does not limit and does not soft-clip.** Pink, 3 s. Users have to gain-stage: the combined corner below exceeds 0 dBFS on every layout. The cell table further down is history, measured before setting compensation (gain-0 worst +13.59 dBFS, output +12 worst +25.59 dBFS, early-only worst +23.55 dBFS). Current post-compensation peaks are in the no-limiter paragraph below. Regression ceilings stay +16 dBFS (gain-0 matrix) and +28 dBFS (the separate output-+12 and early-only sweeps). They are headroom checks, not a product limit, and they do not include the combined corner.

  W-only Ambisonic loudness versus encoded-dry W, remeasured with the 8 Hz loop high-pass: FOA −0.63 LU, HOA2 −0.32 LU, HOA3 −0.17 LU. Stereo at 44.1 kHz is −1.12 LU with 500 Hz–1 kHz T30 **3.195 s**; at 96 kHz it is −1.45 LU and **3.198 s**. K-weighting coefficients are computed per sample rate from BS.1770 and checked against the 48 kHz table.

  History, before setting compensation. Gain-0 peaks on 6×4×3 m and 20×16×12 m (the old table; “small” there meant 6×4×3 m):

  | Layout | RT60 | Room | −18 dBFS | −8 dBFS |
  | --- | ---: | --- | ---: | ---: |
  | Stereo | 0.30 s | 6×4×3 | −9.87 | +0.13 |
  | Stereo | 0.30 s | large | −22.66 | −12.66 |
  | Stereo | 3.20 s | 6×4×3 | −5.38 | +4.62 |
  | Stereo | 3.20 s | large | −12.18 | −2.18 |
  | Stereo | 8.00 s | 6×4×3 | −0.80 | **+9.20** |
  | Stereo | 8.00 s | large | −7.83 | +2.17 |
  | 9.1.6 | 0.30 s | 6×4×3 | −16.01 | −6.01 |
  | 9.1.6 | 0.30 s | large | −22.50 | −12.50 |
  | 9.1.6 | 3.20 s | 6×4×3 | −12.11 | −2.11 |
  | 9.1.6 | 3.20 s | large | −19.16 | −9.16 |
  | 9.1.6 | 8.00 s | 6×4×3 | −8.72 | +1.28 |
  | 9.1.6 | 8.00 s | large | −14.64 | −4.64 |
  | ITU 9.1.6 | 0.30 s | 6×4×3 | −15.61 | −5.60 |
  | ITU 9.1.6 | 0.30 s | large | −23.73 | −13.73 |
  | ITU 9.1.6 | 3.20 s | 6×4×3 | −11.56 | −1.56 |
  | ITU 9.1.6 | 3.20 s | large | −18.87 | −8.87 |
  | ITU 9.1.6 | 8.00 s | 6×4×3 | −8.87 | +1.13 |
  | ITU 9.1.6 | 8.00 s | large | −14.64 | −4.64 |
  | Auro 13.1 | 0.30 s | 6×4×3 | −16.11 | −6.11 |
  | Auro 13.1 | 0.30 s | large | −21.81 | −11.82 |
  | Auro 13.1 | 3.20 s | 6×4×3 | −12.25 | −2.25 |
  | Auro 13.1 | 3.20 s | large | −17.96 | −7.96 |
  | Auro 13.1 | 8.00 s | 6×4×3 | −9.00 | +1.00 |
  | Auro 13.1 | 8.00 s | large | −14.74 | −4.74 |
  | FOA | 0.30 s | 6×4×3 | −2.83 | +7.17 |
  | FOA | 0.30 s | large | −16.29 | −6.29 |
  | FOA | 3.20 s | 6×4×3 | −2.82 | +7.18 |
  | FOA | 3.20 s | large | −14.32 | −4.32 |
  | FOA | 8.00 s | 6×4×3 | −2.06 | +7.94 |
  | FOA | 8.00 s | large | −11.42 | −1.43 |
  | HOA2 | 0.30 s | 6×4×3 | −2.52 | +7.48 |
  | HOA2 | 0.30 s | large | −15.98 | −5.98 |
  | HOA2 | 3.20 s | 6×4×3 | −2.51 | +7.49 |
  | HOA2 | 3.20 s | large | −14.01 | −4.01 |
  | HOA2 | 8.00 s | 6×4×3 | −1.75 | +8.25 |
  | HOA2 | 8.00 s | large | −11.11 | −1.12 |
  | HOA3 | 0.30 s | 6×4×3 | −2.37 | +7.63 |
  | HOA3 | 0.30 s | large | −15.83 | −5.83 |
  | HOA3 | 3.20 s | 6×4×3 | −2.36 | +7.64 |
  | HOA3 | 3.20 s | large | −13.86 | −3.86 |
  | HOA3 | 8.00 s | 6×4×3 | −1.60 | +8.40 |
  | HOA3 | 8.00 s | large | −10.96 | −0.97 |

- **No limiter.** Output is not limited or soft-clipped. The worst case in the peak matrix is one corner, not the separate sweeps above: input **−8 dBFS RMS**, a true **2×2×2 m** room (positions clamped, wall β left at 0.98), **RT60 8 s**, Early/Late **0** (full early), Output **+12 dB**, 100% wet, pink, 3 s. `FrrDspBatch1` requires each layout within 1 dB of:

  | Layout | Peak |
  | --- | ---: |
  | Stereo | +18.54 dBFS |
  | 9.1.6 | +14.66 dBFS |
  | ITU 9.1.6 | +16.30 dBFS |
  | Auro 13.1 | +13.79 dBFS |
  | FOA | +20.34 dBFS |
  | HOA2 | +20.82 dBFS |
  | HOA3 | **+20.99 dBFS** |

  Remeasured on this branch (setting compensation plus the 8 Hz loop high-pass). The gain-0 matrix (output 0 dB) peaks at **+9.04 dBFS** (HOA3, RT60 0.30 s, true 2×2×2 m, −8 dBFS RMS; ceiling +16). Before the blocker that worst was +9.25 dBFS (HOA3, RT60 0.30 s, large room). The separate output-+12 sweep peaks at **+20.96 dBFS** (HOA3, RT60 3.20 s, 2×2×2, −8; +20.87 before the blocker). The separate early-only sweep peaks at **+9.18 dBFS** (HOA3, large, −8). Every −18 dBFS row on 6×4×3 m stays under 0 dBFS (loudest **−1.56 dBFS**). Gain-stage the send. A 0 dBFS bus will clip the combined corner.

- **Setting loudness compensation.** `wetSettingGain` is computed from RT60, Early/Late, Scatter, HF damping and room mean. It is not a signal follower, so it does not pump and the wet/dry ratio does not depend on input level. Early and late are uncorrelated: \(P=(1-m)^2 R e+m^2 l\), \(g=\sqrt{P_\mathrm{def}/P}\), with \(e\) and \(l\) equal to 1 at the shipped defaults, so \(g=1\) there and the K-weight trim is unchanged (defaults stay −1.02 / −0.79 / −0.70 / −1.38 / −1.00 / −1.01 / −1.00 LU, remeasured with the 8 Hz loop high-pass). \(R\) is per bus (stereo 1.208, 9.1.6 and ITU 2.004, Auro 2.310, FOA 19.19, HOA2 22.27, HOA3 26.18). \(e\) follows Size and Scatter. \(l\) follows RT60, Size, Scatter and HF damping. Short RT60 raises the Size exponent (1 at 3.2 s, 2.26 at 0.5 s). Size anchors are Vocal Booth, the default room and Cathedral-ish, so they include that preset’s wall β and positions. Wall Beta or a position moved alone is not a separate term. The gain is a 30 ms linear smoother (snapped in `prepareToPlay`), applied with the wet trim, not on LFE, and the ER/LATE meters use it. A ±30 dB clamp is only a divide-by-zero safety; the grid below does not hit it. While the gain tracks a knob in about 30 ms, the tank still settles over the decay.

  The wet path is linear. Stereo defaults, gated BS.1770, 3–6 s: pink from about **−40 LUFS to −6 LUFS** (scales 0.0593, 0.374, 0.747, 1.49, 2.97 versus −18 dBFS RMS, plus the −18 dBFS RMS pink itself) all read **−1.02 LU** versus encoded dry on this branch (batch 1, before the 8 Hz blocker, read −1.00 LU). A drum/vocal-like transient (40 ms noise plus 120 ms harmonic decay, one hit each 0.5 s) reads **−0.28 LU** at full level and at −20 dB (−0.30 LU before the blocker).

  Spread versus encoded dry, gated BS.1770. **Before** is the uncompensated bus (modulation 0, 2–4 s of a 4 s render; the default row there is a few tenths off the 3–6 s figure). **After** is this branch: compensation plus the 8 Hz loop high-pass (modulation 30%, 3–6 s of 6 s). Loud = RT60 8 s, full late, Scatter 0, HF 0, Vocal Booth. Quiet = RT60 0.5 s, full early, Scatter 1, HF 1, Cathedral-ish.

  | Point | Stereo before | Stereo after | 9.1.6 before | 9.1.6 after | HOA3 before | HOA3 after |
  | --- | ---: | ---: | ---: | ---: | ---: | ---: |
  | RT60 0.5 s | −7.48 | −1.05 | −5.89 | −0.77 | −1.68 | −0.99 |
  | RT60 1 s | −5.60 | −1.02 | −4.55 | −0.73 | −1.55 | −0.99 |
  | RT60 2 s | −3.00 | −1.03 | −2.68 | −0.78 | −1.30 | −1.00 |
  | RT60 3.2 s | −0.75 | −1.02 | −0.70 | −0.79 | −0.90 | −1.00 |
  | RT60 5 s | +1.95 | −1.18 | +1.71 | −0.86 | −0.18 | −1.05 |
  | RT60 8 s | +4.99 | −1.06 | +4.53 | −0.85 | +1.05 | −1.06 |
  | Size booth | +1.08 | −1.16 | +0.87 | −0.88 | +2.86 | −1.01 |
  | Size cathedral | −4.35 | −1.12 | −4.15 | −0.42 | −9.80 | −1.02 |
  | Full early | +2.32 | −0.97 | +4.05 | −0.82 | +8.74 | −0.99 |
  | Full late | +1.50 | −1.04 | +1.03 | −0.77 | −5.44 | −1.10 |
  | Scatter 0 | +1.07 | −1.04 | +1.38 | −0.77 | +2.47 | −0.92 |
  | Scatter 1 | −3.31 | −0.92 | −3.73 | −0.84 | −6.99 | −1.46 |
  | HF 0 | +0.10 | −1.11 | 0.00 | −0.81 | −0.71 | −1.02 |
  | HF 1 | −1.76 | −0.94 | −1.54 | −0.79 | −1.08 | −0.98 |
  | Loud corner | +8.53 | −3.44 | +7.51 | −3.18 | +1.41 | −3.49 |
  | Quiet corner | −16.14 | +1.57 | −17.06 | −1.02 | −12.31 | −1.16 |

  Spot-check spreads on this branch: ITU **−3.14…+0.40 LU**, Auro **−3.76…−0.01 LU** (own \(R = 2.310\); the Vocal Booth / RT60 8 s / full-late / Scatter 0 / HF 0 corner is −3.76 LU; it was −4.01 LU while Auro borrowed the 9.1.6 ratio), FOA **−3.55…−0.98 LU**, HOA2 **−3.52…−0.99 LU**. On batch 1 alone (no 8 Hz blocker) those spreads were stereo −3.38…+1.57, 9.1.6 −3.26…−0.08, HOA3 −3.46…−0.92, ITU −3.21…+0.38, Auro −3.83…−0.03, FOA −3.52…−1.00, HOA2 −3.49…−1.00. Every edge moved by less than 0.1 LU, inside 0.5 LU, so the anchors were not refit. `FrrDspBatch1` requires every layout on the grid inside **−4…+2 LU**. Defaults stay inside the existing −3…+0.15 LU check.

## 1.2.12 — Lumora Veil, v4-2 D-Y1 console (UI only)

UI only. No DSP file, parameter ID, range, default or APVTS layout changed; stereo and immersive paths untouched. Size still does not write RT60. Dry/Wet stays at its current default (38 %); the 100 % wet default belongs to the DSP change in PR #11.

- **Knob disc fine-grain texture:** Added Baby Audio style fine-grain texture (matte injection-molded speckle) to the near-black center disc of every rotary knob on Master and Advanced (as well as Character and Reflections). Rendered deterministically under the colored track arc, pointer dot, and inner bevel so those remain crisp. The raised rim, meter bridge, panel, and buttons remain completely un-grained.
- **Product name:** the user-visible name is **Lumora Veil** (ASCII). That is `getName()`, the centre-header title, the DAW plugin list, and the Standalone window title. Manufacturer code `FlRf`, plugin code `FrRv`, bundle id `com.fullreflection.reverb`, and every parameter ID are unchanged, so an existing session still finds and restores this plugin.
- **Bundle filename:** `PRODUCT_NAME` renames the built bundles to `Lumora Veil.vst3`, `Lumora Veil.component`, and the Standalone app `Lumora Veil`. The CMake artefact folder stays `FullReflectionReverb_artefacts`. Remove a previously installed `Full Reflection Reverb.vst3`, `.component`, or Standalone app, or a host can show two entries for the same plugin code.

- **Art direction:** v4-2 D-Y1, equal-OKLCH-lightness revision. One flat faceplate `#E2E3E6` with hairline dividers at x=378 and x=722 (y=66..612). Magenta `#C8177A` (`accent()`, spec §2.1) is only the logo, LED tabs, active-tab names (`brandInk`), focus ring, toggle LEDs and the Bypass icon. Dropdown arrows are neutral grey. Knob arcs: decay `#F6DC2E`, mix `#0DC79D`, space `#40B5FC`, tone `#C78FEF`. Readout ink: `#725F02`, `#037258`, `#036799`, `#79459B`. Meter IN/OUT `#FEF3E0`, ER `#40B5FC`, LATE `#F6DC2E`, peak hold `#FFFBF4`. All colours live in `Source/UiTokens.h`.
- **C4h bevel:** every knob, including the Ø48 Engine knobs, and the meter outer ring wear the same light-grey cap (`raisedRimPx`, about 5–10 px). The rim is a full circle, lighter at the upper left (`bezTop`) and slightly darker at the lower right (`bezBot`). One cached contact shadow follows that whole rim (fixed blur 8 px, offset `(2, 3)`), strongest under the bottom and still visible on the sides. It is not a blurred disc and not a bottom-only crescent. The black face stays `#040405`. No recessed wells, no black gaps, no halo around RT60.
- **Type:** Comfortaa Light 300 / SemiBold 600 / Bold 700 are the unmodified upstream static TTFs (title, inactive LED names, active LED names and group titles). Figtree 600/650/700/750/800 are named static instances with tabular figures frozen in. Both are SIL OFL 1.1. `Fonts/NOTICE.txt` plus both `OFL.txt` files are copied into the built VST3/AU/Standalone bundles and installed by `cmake --install`. Design sizes stay at least 10 px. Typefaces are held with `juce::SharedResourcePointer`, not function-local statics.
- **Advanced Engine:** ISM Order and FDN Inject centres are (487, 462) and (613, 462), names at y=502. Randomize ISM is (430, 554)–(670, 582). Knob hit radius is R+4.
- **Master top row:** Early/Late (84, 176) Ø64, Pre-Delay (194, 176) Ø80, Scatter (304, 176) Ø64, names aligned at y=234. TAIL (title y=280) is only HF Damping (118, 350), Modulation (270, 350) and Stereo Width (194, 496). Character and Reflections keep Early/Late (118, 162) and Scatter (270, 162) and do not show Pre-Delay there.
- **Advanced plan:** the left column is a black plan for Src X/Y and Lis X/Y (screen (30, 124)–(358, 446)). Tiles follow the live room size and the existing plan geometry; 6×4 m is only the default drawing. Origin, 5 cm box margin and polygonal clamp match `ImageSourceEngine`. The source diamond carries an S and the listener circle an L (Figtree 10 px / 800). Coordinate chips read in `#FEF3E0` on `#15171D`. Src Z and Lis Z stay those IDs and are knobs labelled Src Height and Lis Height at (118, 510) and (270, 510). Early/Late and Scatter are hidden on this page only. Drag moves X/Y, Shift is 1:5, double-click resets that point (including Z), arrows nudge, Tab switches source and listener. No elevation strip and no Z sliders.
- **Fixed on every tab:** header, LED tabs, centre RT60 (Ø168), concentric meter, peak badges, Mix with Dry/Wet and Output (Ø64). Early/Late and Scatter stay put on Master, Character and Reflections.
- **Knobs:** continuous thin value arc, round caps, no LED dots. Bipolar knobs (T60 Low, T60 High, Output) fill from the APVTS default and draw the default tick plus a zero-length dot. Output's 0 dB tick is at +45° on the real −24…+12 dB range.
- **Meter:** four continuous concentric arcs (IN, OUT, ER, LATE), flat caps, −60…+6 dBFS over 270°. The part above 0 dB is `#FF4D6D`. Peak-hold dots and 3 dB ticks. UI ballistics: attack 5 ms, release 300 ms, hold 1.5 s, fall 20 dB/s, 30 Hz. Levels are the existing `peakIn` / `peakOut` / `peakEr` / `peakLate` atomics. Silence reads `-inf dB`.
- **Pages:** Master is the top trio plus TAIL + T60. Character is ROOM + CEILING + MODEL. Advanced is the plan, the two height knobs and ENGINE (`Randomize ISM` kept; it is a real parameter). Reflections is FACES + WALL. No Binaural control is drawn; `binauralMonitor` is still stored and still unread. Hover help only while a control is hovered.
- **Interaction:** vertical drag (RT60 travel 320 px), Shift/Ctrl/Cmd fine-drag at 1/5, wheel, double-click back to the APVTS default, focus ring, accessibility title and value. UI scale steps 75 / 100 / 125 / 150 / 200 %.

## 1.2.11 — Knobs console polish (UI only)

UI only. No DSP file, parameter ID, range, default or APVTS layout changed; stereo and immersive paths untouched. Size still does not write RT60.

- **Top row locked:** RT60 · Early/Late · meter bridge · Scatter · Dry/Wet. RT60 and Dry/Wet are 152 px, Early/Late and Scatter 132 px (1.15×); page knobs are 76 px (primary) or 44 px (compact). Early/Late draws the gold/teal split at the pointer and reads `E 30 · 70 L`.
- **Knob family:** flat face, ±135° value ring with a same-hue dark track, thin light pointer, ticks on heroes only. Every knob has a fixed readout cell with units (`s`, `ms`, `%`, `dB`, `m`, `×`, `/m`). Vertical drag, Shift (or Ctrl/Cmd) fine-drag at 1/5 speed, mouse wheel, double-click resets to the APVTS default, hover brightens the track, keyboard focus ring, accessibility title and value.
- **Meter bridge:** IN / OUT / ER / LATE, -60…+6 dBFS in 2 dB segments, instant attack, 35 dB/s release, 1.5 s peak hold, numeric hold readout, idle segments visible at silence. Reads the processor's existing lock-free peaks from a 30 Hz editor timer; no processor change. Shows `BYPASSED` while bypassed.
- **Tabs:** Master, Character, Low, Advanced, Reflections. Selected tab has a gold frame and underline plus bold text. Each page has one honest note line (no Late level exists; Low has no bass EQ; Size never writes RT60).
- **Footer help strip:** hovered (or focused) control name, value with unit, and one sentence.
- **Scaling:** 1100×640 design size in fixed steps 75 / 100 / 125 / 150 % (header `UI` button). One transform scales geometry and fonts.
- **Palette:** all colours in `Source/UiTokens.h`; derived colours are brightness shades or tints of a token. No alpha blends across hues.
- **Honesty:** `binauralMonitor` is not read by the processor, so its toggle is labelled `Binaural (unused)`. Fixed `Â·` mojibake in the header subtitle and `★` in Size names.
- The archived Plan / Elevation editor moved to `PlanEditor.*` and still builds with `-DFRR_LISTENING_DEBUG_UI=OFF`.
- New optional `FrrUiSnapshot` tool (`-DFRR_BUILD_UI_SNAPSHOT=ON`) renders the editor to PNG and self-tests the knob interactions. Screenshots in `docs/ui/`.

## 1.2.10 — Round 5 closeout: bed late path matches processSurround

Stereo `process()` is still the stereo entry. Needs a Mac A/B. **Listening is not claimed fixed.** No new DSP feature. P2 allocation and the Round 3 / Round 4 allpasses are unchanged.

- `bedLateDiffuserOnBus` is the same predicate `processSurround` uses: speaker beds only (`nOut > 2` and not HOA/FOA). Stereo stays on `LateChannelDiffuser`. LFE is still the caller's bypass index.
- Offline coverage now runs the 9.1.6 tank and the bed diffuser in 480-sample blocks, the way the processor does, and checks that path against the one-shot diffuser. `IsmSanityCheck` prints the block correlation, the LFE delta, and the one-shot match.

## 1.2.9 — Optional polish, not a review round

Kept. Not Round 3, not Round 6. Round 3 remains 1.2.7.

Stereo `process()` is still the stereo entry. Needs a Mac A/B. Not a listening-fixed claim. Allocation and the 96 kHz hall stretch from 1.2.5 stay (line 15 still 18946→31450, ×1.660). Size still does not write RT60. The four-hero corner console is unchanged.

- **Order-1 push** `0.66+0.24·s` → `0.78+0.14·s`. At scatter 0.30 a wall tap was still about 0.79, under the 0.93 cap. `s=0` is still the old specular path. Power-complementary split is unchanged.
- **Stereo late diffuser mix** 0.58 → 0.60. Mix 0.63 landed at correlation 0.202, on the 0.20 floor. Side decode (`kSideW`) is not wider.
- Offline `IsmSanityCheck` (not a listening claim): order-1 specular energy at default scatter is **0.139×** s=0 (was 0.209). ER blur correlation stays **0.292**. Late L/R diffuser correlation **0.264** (was 0.309). FDN late correlation stays **0.571**, modulated **0.528**. Handoff EDC step stays **0.369 dB**. Large-room RT60 8 s gap fraction stays **0.000**. Late energy 1.0–1.4 s at RT60 8 vs 3.2 stays **55.69×**.

## 1.2.8 — Speaker-bed late is not one overhead image

Stereo `process()` is still the stereo entry. HOA / FOA are unchanged. Needs a Mac A/B.

- **9.1.6 front heights were the locked pair.** On a 48 kHz impulse (RT60 2.4 s, Late Width 1, no modulation) the tail from 50–300 ms had Tfl/Tfr correlation **0.429**, while L/R was **0.031**. The decode adds the same long lines to both heights, and the tank lines are already mixed, so splitting those weights barely moved the number (0.429 → 0.377).
- **Bed late output** now runs one unitary Schroeder allpass per speaker (`BedLateDiffuser`, g = 0.52, delays about 3–12 ms, different per slot). LFE is copied. `|H|=1`. Atmos, ITU, and Auro share it. Ambisonic buses do not. Stereo keeps `LateChannelDiffuser` and does not take this path.
- Offline `IsmSanityCheck` (not a listening claim): Tfl/Tfr |corr| **0.429 → 0.117**, Tfl energy ratio 0.989, LFE sample delta 0. L/R stays 0.031 → 0.027. Auro HL/HR **0.305 → 0.090**, HL energy 0.994, LFE delta 0. Stereo contracts from 1.2.7 are unchanged (FDN corr 0.571, EDC step 0.369 dB).

## 1.2.7 — Less order-1 image, denser long-line tail

README parameter table now matches `DspCommon.h`: RT60 **3.20 s**, Early/Late **0.70**, Scatter **0.30**, Late Width **1.20**, Dry/Wet **38%**. Size rows stay suggestions and still do not write `rt60`. Shipped editor text is the knobs console, not Plan.

Stereo `process()` is still the stereo entry. Needs a Mac A/B. UI from 1.2.6 is unchanged.

- **Order-1 images lose more energy to the diffuse bus** when scatter &gt; 0 (`ImageSourceEngine`, push `0.66+0.24·s`, still capped at 0.93, still identity at s=0). Wet ER gain is `0.58−0.16·s` (0.53 at the default 0.30, was 0.62). Listening ER blur mix is higher (`0.42+0.50·s`) with slightly lower allpass g, so the centred-burst correlation falls instead of riding the common −g·x term. The stereo late diffuser mix is 0.58.
- **Lines 6–15 pass a unitary Schroeder allpass** (about 1.3–4.6 ms, `|H|=1`) after the absorber and before the Hadamard, in stereo, speaker-bed, and HOA. Loop gain is unchanged, so the knob is still T60. Lines 0–5 stay bare so the 18–28 ms join does not move. This is the density fix once RT60 stretch has opened those lines.
- FDN Mid/Side decode is untouched (`kSideW` / `inMix_` stay). A wider Side was already on the correlation floor.
- Offline `IsmSanityCheck` (not a listening claim): order-1 specular energy at default scatter is 0.209× the s=0 field (was ~0.33). ER blur correlation of a centred burst is 0.292 (was ~0.53). Late L/R diffuser correlation is 0.309 (was ~0.55). FDN late correlation stays 0.571, modulated 0.528. Handoff EDC step 0.369 dB. Large-room RT60 8 s, 8 ms frames from 0.45–1.15 s: none under 0.25× the median. 96 kHz hall stretch is unchanged (line 15 ×1.66).

## 1.2.6 — Four-hero console (RT60 · Dry/Wet · Early/Late · Scatter)

Look only. DSP is unchanged from 1.2.5. Needs a Mac A/B.

- **Always visible:** large RT60 (left, gold) and Dry/Wet (right, teal), with Early/Late and Scatter directly under them. They do not move when the tab changes. Early/Late draws a gold-to-teal arc. Dry/Wet reads out in percent.
- **Centre:** vertical sample-peak bars In / Out / ER / Late (In neutral gold, Out teal, ER gold, Late teal). Not loudness. Five tabs sit under the bridge: Master, Character, Low, Advanced, Reflections.
- **Master** is Pre-Delay, HF Damping, Output, Modulation, and Stereo Width (`lateWidth`). There is no separate late-level parameter, so none was added.
- **Character** is Width (`roomWidth`, metres), Height, Ceiling Focus, Ceiling Aim, plus Shape / Size / Ceiling. Size still does not write RT60.
- **Low** is T60 Low and T60 High only.
- **Advanced** is ISM Order, Depth, FDN Inject, Randomize ISM, Binaural Monitor, and source / listener XYZ.
- **Reflections** is Wall Beta, Air Absorption, the six face trims, and face materials.
- Flat silk-screen, STRICT tokens (`#121820`, `#1c222a`, `#242a32`, gold `#c8a874`, teal `#78a8a4`). No Plan canvas. Mix stays a rotary.

## 1.2.5 — Large-room RT60 stretch is not clipped

Stereo `process()` is still the stereo entry. Needs a Mac A/B. Heroes stay the four rotaries (no Plan). The corner console — RT60 over Early/Late, Dry/Wet over Scatter — is 1.2.6.

- **Room scale and RT60 stretch no longer share one 2.40× buffer.** `length_[]` still caps at 2.40× for a large hall. Lines 6–15 then multiply by `fdnLineStretch` (~1.66 at 8 s, cap 1.85) into a buffer allocated at 2.40×1.85. Lines 0–5 stay within 10%, so the 18–28 ms join is unchanged. Gains use the stretched integer length. `totalDelaySeconds()` still reports room scale only (material tilt does not retune it).

## 1.2.4 — Longer late gaps, Side smear, four hero knobs

Still knobs-only. Stereo `process()` is still the stereo entry. Needs a Mac A/B. Offline numbers are in `IsmSanityCheck`.

- **Long FDN lines open with RT60** (`fdnLineStretch`). Lines 6–15 go to ~1.66× at 8 s (cap 1.85). Lines 0–5 stay within 10% so the 18–28 ms join does not hole. Gains follow the integer length, so the knob is still T60.
- **Tail level rises with RT60** (`lateTailLift`, 1 at 2.5 s, ~1.45 at 8 s). The slope is unchanged. A long T60 was decaying from a quiet intercept.
- **Late L/R allpasses** on the stereo listening bus only (different lengths, mix 0.48). A centred tank no longer stays a point image. Surround / HOA do not get it. Decode Side weight 0.142 → 0.168. Mono inject difference 0.34 → 0.46. Σ b² stays 16.
- **ER blur** adds a third, longer L/R allpass. Amount 0.26 + 0.66·scatter.
- **Editor (this version):** four rotary heroes left to right — RT60, Early/Late, Scatter, Dry/Wet. The shipped console is **1.2.6**: RT60 over Early/Late on the left, Dry/Wet over Scatter on the right, vertical In/Out/ER/Late peaks in the centre. Tabs stay Master, Character, Low, Advanced, Reflections. No Plan. Room Width is metres; Late Width is the stereo Side knob. Size does not write RT60. Colours: bg `#121820`, gold `#c8a874`, teal `#78a8a4`.

## 1.2.3 — Late length, less ER lock, Size no longer writes RT60

Stereo `process()` is still the stereo entry (not the HOA tank). No Scheme L, no convolution, no Plan canvas. Needs a Mac A/B before anyone calls the listening complaints fixed. Offline checks below are what this tree actually measured.

- **Air-band T60 tracks RT60.** The old in-loop one-pole (`0.80 × HF`) added a delay-length-dependent loss that held the top end near ~1 s even at RT60 = 8. Loop gain is now a complementary split around 4 kHz: body = `RT60 × T60 Low`, air = `RT60 × T60 High × HF damping` (plus a mild large-room / ceilingColor darkening). `T60 High` above 1 does something; it used to clamp to zero extra. `T60 Low` multiplies RT60 directly (the old `0.55 + 0.45×ratio` map was quieter than the label).
- **Late gaps open a little with RT60** (`fdnRt60Stretch`, ~1 at 2.5 s, ~1.26 at 8 s), rounded to whole samples. Gains use that length, so the knob stays T60. A fractional Lagrange read inside the feedback loop was lossy and is not used for the steady delay. Onset subtracts the same stretched line, so the join does not open a hole. No tank clear. A hard RT60 jump can tick once. At this version a hall already on the 2.40× room-scale cap could not stretch further. **1.2.5** allocates 2.40×1.85 and applies `fdnLineStretch` on top of that cap (96 kHz line 15: 18946→31450, ×1.66 at RT60 8 s). Short lines stay within 10% so the handoff does not move out of the join.
- **Mono FDN inject is no longer all-ones.** Same drive energy (`Σ b² = 16`), with a zero-mean side component so the first late pass is less of a Mid blob. Stereo Pearson contract is unchanged (Mid > 2× Side, correlation in range).
- **First-order ER:** when `scatter > 0`, more of that energy moves onto the diffuse bus (still power-complementary). `scatter = 0` is the old specular path. Listening ER (after the 0.16 inject is summed) runs a short L/R allpass blur; the inject itself is not blurred.
- **FDN input scale** `0.50 → 0.56 × handoffGain` so the tail is not buried once ER precedence drops. `kEarlyFdnInject` stays 0.16.
- **Size / Fan-Wrap no longer write `rt60`.** The table value is a suggestion (editor: "Suggests RT60 x.xx s — not applied"). Geometry, positions, and Wall Beta still apply. This was wiping listening-test RT60.
- Knobs-only layout: Dry/Wet, Early/Late, Output, RT60, Scatter, Late Width, HF, Modulation, Pre-Delay sit on one rotary row. Advanced face β / T60 / inject / air are rotaries, not faders. IDs unchanged.

## 1.2.2 — Listening mix / spaciousness (knobs-only)

Product defaults only (saved sessions / Size rows keep their stored values). Stereo `process()` contract unchanged. No Scheme L / architecture swap / convolution.

- Wet bus: `wet = (1−mix)·ER·kEarly + mix·Late` with `kEarly = 0.70 − 0.28·s` (always < 1, falls with scatter; floor 0.42 so booths stay audible)
- New APVTS defaults: `earlyLateMix` 0.70, `scatter` 0.30, `lateWidth` 1.20, `dryWet` 0.38, `rt60` 3.20 s, `hfDamping` 0.28, `modulation` 0.30. `randomizeIsm` stays On
- FDN Side decode `kSideW` 0.130 → 0.142 (still Mid > 2× Side, Pearson in 0.55–0.95)
- Size preset RT60 / β table unchanged. `airAbsorption` / `wallBeta` defaults unchanged

## 1.2.1 — E2 ceiling DSP, E3 polygon ER, HOA, review fixes, Scheme I

Release snapshot at **`65e5da9`**. Default bus **stereo**. Early = ISM; late = FDN. Official editor = Plan / Elevation / per-wall β / scatter. Listening-debug **OFF**.

**Not in this release:** Scheme L, diffraction portals, convolution on the main path, >3OA, object beds. Ceiling Focus / materials / EDC dump are host or test-only — not product chrome.

- **D′:** Named `kEarlyFdnInject = 0.16` (historical early→FDN feed; scale stays 0.16). **Power-complementary** RAZR/Ewert split: \(E_\mathrm{spec}=(1-s)E\) on ER (\(\sqrt{1-s}\) on the spec bus), \(E_\mathrm{diff}=sE\) (\(\sqrt{s}\)) through a 4-stage allpass smear → FDN. Last-order remaining spec+diff also feed the tank when \(s>0\). `scatter` default 0 (near-old peaks/EDC); two-tier wall/ceiling. **No FDN makeup as fake scatter.** D3 18–28 ms kept. ER∥FDN; H1/H2. Export: ER-only, FDN-only pre/post fade, Full Schroeder EDC. Accept: no EDC step in the D3 handoff band (0.829 dB); s↑ sparser ER + earlier FDN; inject on/off delta; no click changing s.
- **H:** Product Plan / Elevation (right dock) / per-wall β / `scatter` entry on ROOM PLAN. `FRR_LISTENING_DEBUG_UI` and `FRR_DEV_DEBUG_UI` default OFF (H5). Focus / EDC dump / materials stay debug/host-only. DSP-frozen: same-preset checksum identical with UI show/hide. No T60/wet/order default retune. IDs not renamed.
- **E:** Each Valid+Visible (and shoe-box) image encodes **AmbiX ACN+SN3D** by arrival direction; order follows the host; stereo `process()` stays isolated.
- **F:** HOA host downmix table (`hoaDownmixStereo`) + optional `binauralMonitor` (default OFF). Off does not change the main-bus hash.
- **G:** Per-face materials + `t60Lo` / `t60Hi`. Neutral + 1.0 is identity. Distinct from `ceilingColor` / Ceiling Focus / Aim.
- **M11 / Scheme I:** HOA/FOA late is a MIMO FDN (**AmbiX ACN+SN3D** encode → 16 Hadamard lines → decode). All current-order input channels feed the tank; W-only eat is gone. Early ISM remains a point source from W, then all early ACN fade into the MIMO send (D3 handoff). Stereo / 9.1.6 Atmos+ITU / Auro 13.1 keep the mono-in surround path. **VST3 cap 3OA.**

- **E2:** Flat / Barrel / Dome / Wide Barrel affect ISM Z lattice + mild FDN colour. Does not raise `airAbsorption`; colour fades when user HF / room extra is already dark
- **C:** Barron-style early efficiency constrains barrel/dome stacked gain: overhead arrivals are reduced vs lateral. ER-only — FDN colour is not a concave-mirror. Coordinates with wall β / airAbsorption / D4 (does not raise them)
- **C (SEE/Barron ship):** ER metadata (`firstCeilingDelay`, elevation / lateral bias, overhead ratio, 15 ms Ωeff proxy). Host params `ceilingFocus` (ER concave focus; dome > barrel) and `ceilingAim` (lateral↔overhead). Focus never enters the FDN. Order-0 floor/ceiling images on a polygon also use B’s Visible LOS. Official editor stays hidden (no new chrome)
- **E3:** Vineyard / L-Shape / Polygon use piecewise wall-image ER (8-pt wrap / 6-pt L / 8-gon). Shoe-box / corridor stay exact
- **B:** Polygon ISM keeps an image only if **Valid** (backtracked hit ∈ wall segment) **and** **Visible** (physical segments hit no other face). Invalid/occluded are dropped and counted — never a shoe-box retopology. DFS frontier capped at 4096 with 1/r·β energy prune. Shoe-box / corridor stay the exact grid. Clamp (H3) stays explicit for exterior points.
- **M5:** Late Width now spreads speaker-bed / surround decode (quiet LFE skipped) and widens HOA Y. Stereo `process()` Mid/Side path unchanged
- **E1:** HOA2 (`ambisonic(2)`, 9 ch) and HOA3 (`ambisonic(3)`, 16 ch) ACN/SN3D. FOA / stereo / 9.1.6 / Auro unchanged
- **H1:** Geometry rebuild (Src / Shape / Ceiling) no longer `reset()`s the FDN tank
- **H2:** FDN length retune is queued and applied at `process()` block start (no audio-thread data race)
- **H3:** Src/lis inside the bbox but outside a plan are clamped in; no silent shoe-box fallback
- **H4:** `getName()` is `Full Reflection Reverb` (ASCII)
- **H5:** `FRR_LISTENING_DEBUG_UI` defaults **OFF**; `macos-build.sh` ships the v7e Plan
- Official listening-debug knob UI is opt-in (`-DFRR_LISTENING_DEBUG_UI=ON`)

## 1.2.0 — v2.3-strict-r3 editor + Immersive 9.1.6 + Geometry Phase 2

### Geometry Phase 2 / C1 — piecewise-linear wall images

- `planShape` is now geometry-dirty. Rebuild stays on the message thread; `processBlock` still allocates nothing
- **Fan Hall / Ellipse / Horseshoe:** 2D piecewise-linear wall image sources (visibility-traced sequences) + shoe-box floor/ceiling. Replaces the a2622b2 listener→image XY scale. Approximation — not optical TIR
- **Shoe-box / Corridor:** exact existing lattice (bit-identical times)
- **Vineyard / L-Shape / Polygon:** piecewise wall images as of 1.2.1 (were bbox in the first 1.2.0 cut)
- Ceiling type is DSP as of 1.2.1 (was drawing-only in the first 1.2.0 cut)
- Tests: distinguishable vs shoe-box **and** vs the old scale warp; Habets / shoe-box regressions unchanged

### Per-wall β (C2)

- `wallBetaL/R/F/B/Floor/Ceil` are editor-visible (ROOM PLAN → Per-wall β). Global `wallBeta` still scales all six
- Size / Fan-Wrap presets reset face trims to 0.98 so the global slider means “all walls”
- Habets product checks unchanged

### Plan paint (C3 / v7e)

- Ellipse: gold boundary + teal axes + two inner dashed ellipses
- Horseshoe: deeper U + flat proscenium; three inner U-bowl dashes
- Corridor: crosshair; bbox handles are hollow gold squares
- Fan Hall stays STRICT-ORIGINAL. Chrome / Mix knobs unchanged

UI Phase 1 (drawing + presets), immersive buses, and Geometry Phase 2. Stereo listening from 1.1.0 is unchanged.

### Editor (v2.3-strict-r3)

- Window rebuilt to locked r3 regions: title + Bypass; **EARLY** (ISM Order, Wall Beta, Room Height, Randomize ISM); centre **ROOM PLAN** + **ELEVATION**; **LATE** (Pre-Delay, HF Damping, Output Gain); **MIX** (Dry/Wet, RT60, Early/Late + Src Z / Lis Z)
- Elevation dock (~160 px): Flat / Barrel / Dome roof paths, H brace writes `roomHeight` (APVTS 2–14 m), floor span follows `roomWidth`
- Plan two-color: gold walls / Stage / S / handles; teal guides + L. Non-Fan guides are sparse grid / axes / polyline. Fan concentric arcs stay on Fan Hall; vineyard / horseshoe use their own bowl arcs
- Shared `PlanLook` for every PlanShape at Fan Hall craft (fillets / cubics / double wall). Ceiling enum is visual. Not polished-v2/v3
- 8 Fan/Wrap Size rows write existing room IDs plus `planShape` / `ceilingType`
- Honest English tooltips: Fan / Ellipse / Horseshoe / Vineyard / L / Polygon name the ER approximation; ceiling names vault DSP

### Immersive — 9.1.6 (usable)

- Default bus stays **stereo**. `process()` / Mid–Side FDN decode are the same path as 1.1.0
- Hosts may select Atmos `create9point1point6` or ITU `create9point1point6ITU` (mono/stereo in allowed)
- Early: image direction → 4-speaker VBAP (no LFE). Late: 16 FDN lines decoded across the bed + quiet LFE
- **Auro-3D 13.1 (usable):** 7.1 bed + HL/HR/HLs/HRs/HC + VOG. JUCE has no named factory — the plug-in advertises a 14-channel typed set (`topFrontCentre` + `topMiddle`). Stereo `process()` unchanged
- **Ambisonic FOA / HOA (usable):** AmbiX ACN / SN3D `ambisonic(1|2|3)`. Early images encoded from room direction. Late: 16 FDN lines as spherical virtual sources. *(1.2.0 first cut used W-only HOA-in; **1.2.1 Scheme I MIMO** feeds all current-order ACN.)* Stereo `process()` unchanged. VST3 ≤ 3OA.

### Tests

- Fan/Wrap preset table + 9.1.6 / Auro 13.1 / FOA encode–decode smoke + Phase 2 shape ER diffs

## 1.1.0 — Algorithm Sprint 1 + factory Size presets

DSP-only sprint toward true full-reflection stereo, plus 12 factory shoe-box Size presets. Editor layout / RoomPlan unchanged except a small **Size** combo in the existing Room header.

### Per-wall reflection coefficients β

- Allen–Berkley lattice now multiplies the correct face β on each hit (Habets-style products)
- Faces: Left (x=0), Right (x=Lx), Front (y=0), Back (y=Ly), Floor (z=0), Ceiling (z=Lz)
- New host IDs (no editor knobs): `wallBetaL`, `wallBetaR`, `wallBetaF`, `wallBetaB`, `wallBetaFloor`, `wallBetaCeil` (default 0.98)
- Existing `wallBeta` stays the editor slider / global scale: \(\beta_i = \texttt{wallBeta}\times(\texttt{face}_i/0.98)\). With faces at default, Wall Beta still means “all walls”

### Frequency-dependent air absorption

- Replaces broadband \(\mathrm{e}^{-\alpha r}\) on the ISM path. The 2.2–14 kHz cutoff and \(\mathrm{e}^{-0.2\alpha r}\) below are the 1.1.0 heuristic. DSP batch 3 replaces both: the knob is an ISO 9613-1 scale matched only at 1 kHz and 8 kHz
- Per-path one-pole (farther → lower cutoff) + mild LF residual \(\mathrm{e}^{-0.2\alpha r}\) (1.1.0; not what the current code implements)
- New host ID `airAbsorption` (default 0.0012 /m, hidden). α = 0 bypasses poles so Habets 1/(4πr) checks stay exact
- One-pole state is preallocated; reset on geometry publish (no alloc in `processBlock`)

### Stronger early→late handoff

- `tMix` stays in **50–80 ms**: first 4 ms EDR bin whose remaining ISM energy ≤ 45% of the total, else 80 ms
- 16 ms equal-power cosine fade from `fade0 = tMix − 8 ms`; FDN gain from `handoffGainFromEdr` (theory \(10^{-3t/T_{60}}\) + pre-fade window energy)
- RT60 changes recompute that gain without rebuilding taps
- FDN onset = `predelay + fade0 − shortest line`, so the tank overlaps the ISM fade instead of starting after it

### Factory Size presets

- `Source/RoomSizePresets.h`: 12 non-cubic rooms (Studio Live ★ = shipped default 6×4×3, β=0.98, RT60=2.5)
- Writes only `roomWidth/Depth/Height`, `src/lis` XYZ, `wallBeta`, `rt60` via `beginChangeGesture` / `setValueNotifyingHost` / `endChangeGesture`
- Leaves `ismOrder`, `randomizeIsm`, mix, dry/wet, predelay, HF, output, bypass
- ★ = near-specular set. Fan Hall / curved-wall ISM is **Phase 2** — not faked here

### Room size ranges (booth → 20 m+ hall)

- APVTS `roomWidth` / `roomDepth` **2–24 m** (was 2–20; 20 m left no headroom for “20 m+”)
- `roomHeight` **2–14 m** (was 2–12)
- Source / listener XYZ maxima follow the new box (23.8 / 13.8 m); still clamped 5 cm inside on rebuild
- ISM engine already allows up to 30×30×20 m internally; delay buffer stays 1.8 s; tap cap 2048. Order-5 24×16×10 m stays under both
- FDN `roomMean` clamp raised to 24 m (line-length scale still capped at 2.40×)

### Stereo listening polish

- Join: 18 ms equal-power fade; EDR gain compresses high-β makeup, boosts short RT60 so booths/control rooms do not hole out; FDN keeps six short lines ≤ ~55 ms in large halls so onset can still hit 50–80 ms
- Density / brightness: slightly more incommensurate FDN lengths; Jot HF pole `0.80 × hfDamping` (was 0.72) so high-β rooms are less brittle
- Width: late matrix Mid 0.25 / Side 0.095 (Pearson ~0.84); Mid stays well above Side
- Air (1.1.0 heuristic, superseded by DSP batch 3): one-pole cutoff 2.2–14 kHz; α = 0 still Habets-exact. The current law matches ISO 9613-1 at 1 kHz and 8 kHz only
- β: `scaledWallBeta()` is the documented global×trim map; lower β measurably cuts ISM energy after 30 ms
- RIM default On: compare Randomize ISM off vs on with a noise sweep in a cubic-ish box to hear sweeping-echo come and go
- `IsmSanityCheck` now sweeps all 12 Size presets plus RT60 0.35 / 4.5 s

### Tests

- `IsmSanityCheck`: multi-wall β products, `cfg.beta` fallback, air poles vs distance, hybrid join smoke, all 12 Size presets build taps, large-hall tap/delay cap, stereo listen sweep

## 1.0.4 — Late stereo Mid energy

- FDN output matrix no longer uses alternating opposite L/R signs (`outR ≈ −outL`), which cancelled Mid
- Late field is shared-mid + mild orthogonal side (Pearson ~0.80); `IsmSanityCheck` asserts tail Mid ≫ Side

## 1.0.3 — English-only plugin GUI

- Plugin editor draws **English-only** labels (no CJK in `PluginEditor`); host parameter names stay English
- Removed PingFang / CJK typeface special-casing; default JUCE sans is used

## 1.0.2 — Mac parameter labels

- Host-facing AudioParameter **names are English-only** (IDs unchanged) so VST3/AU hosts do not mojibake Chinese names
- Editor keeps bilingual / Chinese labels and **unconditionally** requests **PingFang SC** on Mac (`FontOptions` + `setDefaultSansSerifTypefaceName`); no Latin-only enumerator fallback
- README notes that automation lists are English; Chinese is GUI-only

## 1.0.1 — Polish

- FDN delay-line lengths now follow room W/D/H: `applyRoomScale()` on the message thread after the same audio handshake as ISM publish (no alloc in `processBlock`)
- Source/listener APVTS values are nudged inside the box when the room shrinks
- Broader `.gitignore` (`build-*/`, Xcode `xcuserdata`, `.cache`)
- Editor labels shortened so bilingual text is less likely to clip; title remains **全反射混响**

## 1.0.0 — Full plugin

Complete hybrid engine on the PR branch: Allen–Berkley ISM (early) + Jot FDN (late).

### Implemented

- Shoe-box image lattice with per-wall hit counts, `A = β_product / (4π r)`, `τ = r/c`
- 3rd-order Lagrange fractional delay; mild air absorption; stereo ear offset
- Randomized ISM (~0.08 m, De Sena), default ON; non-cubic 6×4×3 m default
- 16-line Hadamard FDN, `g_i = 10^(-3 m_i / (T60 fs))`, Jot one-pole `G(z) = g (1-a)/(1-a z^{-1})`
- Lagrange integer + 4 weights packed on geometry commit (no `round(d)` in the audio loop)
- RIM: ±0.08 m image-position jitter; optional ER feed into FDN inputs
- Early→late split in 50–80 ms with 12 ms equal-power fade
- APVTS parameters, bilingual editor, MIT sources, JUCE 8.0.10 via FetchContent
- Console `IsmSanityCheck` vs closed-form Allen–Berkley times

### Verified here (Linux cloud VM)

- `IsmSanityCheck` — direct + six first-order wall times, 0.0000 ms error
- Release build of **VST3** and **Standalone** (x86_64 Linux)

### Remains for Mac-side (cannot finish on Linux)

These are **link / package / sign** steps, not missing source:

```bash
./scripts/macos-build.sh
# produces:
#   build/FullReflectionReverb_artefacts/Release/VST3/Lumora Veil.vst3
#   build/FullReflectionReverb_artefacts/Release/AU/Lumora Veil.component

auval -v aufx FrRv FlRf

# optional ad-hoc sign (not Apple notarization):
codesign --force --deep --sign - \
  "build/FullReflectionReverb_artefacts/Release/VST3/Lumora Veil.vst3"
codesign --force --deep --sign - \
  "build/FullReflectionReverb_artefacts/Release/AU/Lumora Veil.component"
```

- AU (`.component`) is generated only on Apple (`FORMATS` includes AU only if `APPLE`)
- `COPY_PLUGIN_AFTER_BUILD` + hardened runtime are enabled on Apple
- Deployment target defaults to macOS 10.13 (`CMAKE_OSX_DEPLOYMENT_TARGET`)
- Host scan in Logic / Live / Reaper after copy to `~/Library/Audio/Plug-Ins/`
