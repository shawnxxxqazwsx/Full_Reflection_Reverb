# Selected listening baseline — 2026-09-30

The user explicitly selected current comparison **03 / C / dual independent L/R** (10:50 UTC: “03显著更好”). This is the baseline for subsequent listening. Historical 02 labels describe different earlier comparisons and must not be substituted.

## Frozen geometry and input

Box 6 × 4 × 3 metres. Listener centre (3, 3, 1.6) m; left source (2.5, 1, 1.6), right source (3.5, 1, 1.6). Each source gain 0.5, left routes (1,0), right routes (0,1). Receiver spacing 0.175 m along X. No measured HRTF or head direction model. The shared complex late tank is a statistical approximation, not explicit geometric tracing of every late reflection.

Nos.wav: 48 kHz, stereo PCM24, 2,007,000 frames / 41.8125 s. SHA256 8a37d7dbf4f5758935bfe3b642ae96d08890a6aafa0e55e3917db2bf7206c3e0. User describes NOS-like recording with 40 cm microphone spacing; microphone angle/directivity unspecified. This recording spacing does not replace virtual source or receiver spacing.

## Delivered mapping

- 01 A: centre single source with Mid routing; Library libfile_160fbe9ef0288191b7592dc09437d7b5
- 02 B: two positions, both Mid routing; Library libfile_611a7d8528bc8191a14e58f42a184efe
- 03 C: two positions, independent L/R routing; Library libfile_24dea6673b508191a123d185e5630aa3
- Top and side view: Library libfile_e2955d008fd08191bbe346c481733a5e

A→B changes spatial distribution. B→C isolates routing with the same source positions and gains. The three files use 0.5 original stereo dry + 0.5 wet, a common gain 12.132797642264656, and 12 s appended tail. Output 53.8125 s, PCM24 stereo 48 kHz. The common 544-sample receiver/host latency was removed; intentional 8 ms predelay and geometric propagation remain. No per-file or per-channel normalization. B versus A RMS −1.226 dB; C versus B +0.08896 dB. These are RMS differences, not LUFS.

All six surfaces use Neutral parameters, reflection amplitude 0.98 and scatter 0.30. This is not a verified physical wall material. Late RT60 3.2 s is an independent control, not derived from these wall parameters. Air filtering and finite-order geometry remain approximations.

## Recovery scope

The five recovered paired-core source files match their historical hashes. Positive-length scalar processing matches recovered code byte-for-byte in 48 cases / 6,019,200 floats, including sample rates, block partitions and automation. Empty process-call semantics were intentionally corrected. This does not establish byte identity of the entire historical 02 processor/render pipeline. Receiver coefficients were independently checked against the recorded formula; partitioned convolution changes floating-point summation order.

Current selected C raw renders were byte-identical before and after unused-slot and reset-only optimizations. After the final control/UI changes, the complete selected C raw render was checked again: all 20,668,352 bytes match exactly (SHA256 c13db09e59711394a23e6fbbe4236da20953e80f2cee6c551dc40430c4b1b19f). Mode transitions include a muted staged-reset interval in addition to fades. Small-block real-time deadlines remain a measured limitation on this shared Linux environment. Mac AU and DAW validation have not been performed.

## Control and performance validation

Actual processor tests pass at 44.1/48/96 kHz, including mode reversal during staged reset, zero wet during partial reset/final commit, next-callback DSP resume, state persistence, anti-phase excitation, live input-send updates, coherent geometry epochs and zero observed callback allocations. The actual JUCE UI harness passes 89 checks, including room shrink/shape changes and preserving requested positions when the effective room clips them. 405,000 projection cases pass. Ten UI screenshots were inspected at 75–200% scaling.

Staged reset deliberately mutes wet processing while clearing one bounded component per step; dry continues. In two final 64-sample runs, reset callbacks peaked at 0.225–0.366 ms and the first resumed block at 0.991–0.997 ms. The dedicated run measured final commit at 0.161 ms. At 256 samples, reset peaked at 1.028–1.366 ms and resume at 3.812–3.967 ms. These are observed shared-cloud measurements, not worst-case guarantees. Ordinary callbacks and source edits still occasionally overrun their deadlines. No audio quality assertion is derived from CPU timing.

Linux VST3 compiles successfully. Native window close/reopen could not be exercised because the cloud Xvfb server could not establish listening sockets; headless component interaction and header hit testing passed. No Mac/AU/DAW validation or installation has been performed.

A stored stereo-source scene remains intact when the host switches to a non-stereo output layout. The plan and legacy source-height control then follow the actual legacy DSP path; returning to stereo restores physical-source editing. This was tested with supported first-order ambisonic output.
