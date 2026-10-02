# Stereo input extension candidate

The existing mono room response shape is retained. Final stereo-output level uses an explicit shared fixed calibration described below. Stereo input now drives two independent signal histories through the same single-source ISM geometry and identically configured FDNs:

- `M = (L + R) / 2` drives the existing stereo wet response
- `S = (L - R) / 2` drives the added ISM, scatter send, predelay, and late tank
- The added early history's ear outputs receive the existing blur and predelay, then their mean is added to wet Left and subtracted from wet Right
- The added late tank's scalar Mid readout is multiplied by its exact existing per-sample Late Width smoother, decoded with opposite signs, and diffused by an independent copy of the existing Side allpass bank

The added early/late signals are mixed to one scalar Side signal and pass through one independent wet high-pass state. That filtered scalar is added to wet Left and subtracted from wet Right only at the final wet mix. Keeping the signal histories separate through the filters avoids numerical Mid leakage from filtering two different sums in float arithmetic.

Both histories use the same tap build, source and listener positions, handoff, parameter snapshot, and control targets. They own separate audio delay/filter state. No second physical source position, parameter, UI control, plugin identifier, or version is introduced. Both histories continue processing silence so modulation and control time stay aligned.

## Invariants and limits

With zero input Side, the added audio history remains zero. The frozen unit-gain candidate matches static equal-mono rendering exactly. This final version applies a common stereo-output gain of 0.764779806 (-2.32927208 dB), so equal-mono rendering retains the baseline waveform up to that disclosed fixed gain. The added response changes polarity under an input-channel swap and contributes zero mathematical Mid. The scalar added signal retains exact odd polarity through its high-pass. Final floating-point addition and inherited filter roundoff can still create small rendered decomposition residuals, so superposition and fold-down are verified with explicit tolerances.

A pure antiphase input produces an antiphase wet output. This is required by the swap-odd, zero-added-Mid contract. It produces a nonzero stereo response and intentionally cancels on mono fold-down. No input normalization or content-dependent gain is applied.

Exact whole-output channel-swap symmetry is not claimed. The unchanged mono room response already contains output Side from its geometric ear responses and late decode. A swap-equivariant system must output equal channels for equal input channels, which would remove that established mono-to-stereo behavior.

This extension fixes stereo input erasure. It does not by itself fix local late-output narrowing for a mono stimulus; that readout question requires a separate, validated change.

## Realtime publication and lifecycle

Tap construction stays off the realtime audio path. An atomic publication gate covers paired ISM publications and FDN geometry queues. The audio callback attempts this gate once at its start. If unavailable, it retains its preceding geometry snapshot. Otherwise it adopts both histories' pending publications and releases the gate. Stereo engine calls suppress automatic adoption both at entry and when an ISM fade finishes. No tap bank is copied during adoption, and the callback never waits on the producer.

The Mid and Side histories adopt together. ISM fades can still defer the next audible bank while the FDN and geometry metadata advance, as in the baseline; this is not a claim of a single audible epoch across early and late engines.

All additional buffers and engines allocate in `prepareToPlay`, only for stereo input into stereo output. A true mono-input bus has identically zero source Side and uses the original single runtime without a signal-dependent gate. Release resets the added ISM, FDN, smear, blur, late diffuser, scalar high-pass, and early predelay state. Output bus changes require the normal host release/layout-change/prepare lifecycle. Surround and HOA signal routing remains unchanged.

The bounded first implementation duplicates the stereo ISM and FDN audio runtime. It therefore increases stereo DSP and memory substantially; measured timing and memory must accompany any adoption decision. Sharing immutable tap tables and unused surround-only capacity is a possible later optimization, not part of this candidate.

## Fixed stereo-output calibration

`fr::kStereoOutputWetCalibration` is 0.764779806, applied to both Mid and Side after the wet high-pass whenever the output is stereo. It is also applied for mono-input/stereo-output, preserving input-format consistency. The bus validator still rejects mono output; surround/HOA retain their existing calibration. The factor does not depend on source balance, signal energy, frequency, or input content.

The deterministic target is -1.0 LU wet versus dry at the shipped defaults, measured on 6 seconds of independent pink channels with equal input power, using the existing BS.1770 test's 3-6 second window. Unit-gain v2 measures +1.32927208 LU, giving -2.32927208 dB calibration. It sits inside the conservative -2.92 to -1.79 dB interval allowed by the unchanged stereo loudness, transient, and peak goals. No acceptance limits are widened.

At fixed total stereo input energy, measured unit-gain wet-minus-dry loudness is +1.65210 LU for duplicated mono, +1.32927 LU for independent channels, and +1.23748 LU for antiphase. Applying the common factor predicts -0.67717, -1.00000, and -1.09180 LU respectively. Actual waveform dry/wet recombination at 38% predicts -0.18440, -0.25020, and -0.27942 LU; these are not obtained by shifting mixed-output loudness. Fresh final-processor validation is required before treating these predictions as final render measurements.

The validation bundle retains the unit-gain implementation, complete source snapshots, unsuccessful historical-level checks, and calibration evidence.
