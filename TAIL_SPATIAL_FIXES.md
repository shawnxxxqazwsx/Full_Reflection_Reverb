# Stereo late-tail correction

This change builds on the audited core fixes for baseline
`33533aebb5e23bbf2f8a6fab2036962c38a1f943`. Version 1.2.12, plugin and parameter
identifiers, UI, speaker-bed and HOA processing are unchanged.

## Model

The stereo late output previously blended `0.4*x + 0.6*A(x)`, where `A` is a
three-stage allpass cascade. Its parallel paths produced repeated magnitude
minima of about -13.98 dB. The output now uses the allpass cascade directly.
The fixed gain `sqrt(0.42913024) = 0.655080331` preserves the former stage's
white-noise energy. This analytical calibration is not a claim that every
musical input has identical loudness.

The two allpass banks now process Mid and Side independently, then reconstruct
left and right. Independent left/right diffusion could turn a pure Mid input
into nearly equal Mid and Side energy and largely undo narrowing by Late Width.
The new basis preserves the tank's Mid/Side magnitude balance and lets the
existing width scaling commute with diffusion. Pure Mid remains Mid; pure Side
remains Side. Individual left/right responses intentionally include cross-channel
mixing. The wet input remains the existing mono sum; this change does not restore
source stereo direction.

## Validation and changed test contracts

- `MsLateDiffuserCheck` checks an independent recurrence, flat branch magnitude,
  analytical energy, Mid/Side separation, width scaling, reset and block
  partition identity, finite bounded output, and processing allocations at
  44.1, 48, and 96 kHz.
- The unchanged full `FrrDspBatch1` and `ProcessorAuditRegression` pass.
- The old centred-burst correlation target (0.22–0.32) explicitly required
  generating Side from Mid. It is replaced by pure-Mid/pure-Side preservation.
- `FrrDspBatch2` retains its original 4x transient safety bound. Its old 0.72
  adjacent-sample fingerprint changes to about 0.81 with the new output basis;
  the replacement compares a deterministic no-change control and verifies exact
  pre-event identity. Cross-rate event/control checks showed no increased RT60
  transition discontinuity. The updated suite passes.
- The three previously documented ISM HF relative-improvement assertions remain
  failing and unchanged. This tail correction does not resolve the separate ER
  grain-kernel issue.

Original test failures and the explicit contract changes are retained in the
diagnostic evidence. Linux offline DSP validation does not cover a macOS AU or
DAW session. No limiter or soft clipping is introduced.

## Remaining listening investigation

The selected M/S model retains the Mid delays (7.1/13.4/23 ms), and scales the
Side delay set (9.4/17.8/29 ms) uniformly by 43.5/56.2. Both banks now have the
same mean allpass delay before sample rounding. An independent impulse-energy
centroid test checks the rounded delay sums at all three regression rates.
The updated test fails 18 checks against the prior timing and passes this model.
Full Batch1, the explicit updated-contract Batch2, ProcessorAudit, and cross-rate
width/RT60/real-time allocation checks pass. A fresh full Piano render matches
the selected timing experiment bit-for-bit.

This timing choice was preferred for naturalness and LF/HF coherence. It does
not establish restored lateral HF diffusion. HF Side arrives earlier, while
LF Side also shifts earlier. Localized upper-mid/HF narrowness remains under
investigation; the separate two-projection decoder experiment is not included.

## Internal diffuser propagation loss

The feedback diffusers on lines 6–15 now apply the corresponding T60 and HF
propagation loss to their internal delayed samples, before both allpass branches.
Previously that extra residence time incurred no loss: a flat 3.2 s setting
produced frozen modes with T60 approximately 3.215–3.527 s. The corrected
flat/no-blocker network has uniform 3.2 s modal decay within numerical precision.
This is a decay-accounting correction, not a proven cure for local Side holes.

Short-delay targets use the uncapped exponential rather than the main-line
0.999 ceiling. Double-precision smoothers settle correctly at high sample rates.
New shelf coefficients are cached on exact float inputs and sample rate; cached
and uncached corrected output are bit-identical across 9,651,600 test floats.

The independent regression covers repeated AP traversals, exponential network
similarity, shaped shelves, settling, reset and block partitioning. Final Batch1,
ProcessorAudit and updated-contract Batch2 pass; the same three ISM HF failures
remain. The old same-room history test now compares identical-time event and
no-update waveforms exactly, replacing an adjacent-window decay percentage.
The modulated correlation fingerprint is refreshed from 0.512 to 0.527452 with
the same +/-0.015 tolerance and the existing >0.50 bound retained; the prior
source already measured 0.526375. Original failing logs are preserved.

FDN-only CPU cost increased about 13–14% at steady settings and 18–24% during
continuous automation in the measured setup. Full-processor paired timings
had smaller median changes but substantial shared-host variability; they are
not a universal realtime-performance guarantee.
