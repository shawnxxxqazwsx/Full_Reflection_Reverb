# Shared paired room and virtual point sources

This is an opt-in rendering path. Existing sessions use the separate restored11 legacy path unless an explicit new-mode state selects this room. Plugin identity, version, existing parameter IDs, serialization/UI integration and final receiver/output stages remain processor responsibilities.

## DSP boundary

`MultiSourceRoom` owns four prepared source front ends and one `ComplexFdn`. A source has a stable nonzero ID, enabled state, room position, gain and an L/R routing row. Zero ID means no source. Source list order is irrelevant. IDs survive reordering; a different ID resets only that slot's source history. No source owns an FDN.

The default scene routes L to a source 0.5 m left of the supplied center and R to a source 0.5 m right of it, each at gain 0.5. The 1 m virtual separation is unrelated to microphone spacing in the input recording. Gains never change with signal correlation, source count or source position. Two co-located equal-input half-gain sources match one unit-gain source. Co-located opposite sources cancel as a physical source pair should.

Per source, the engine processes:

1. Smoothed gain and explicit L/R routing
2. Its own image-source response and independent audio history
3. Coherent reflection, diffuse/scatter and last-order sends
4. Its own handoff gain, onset predelay, predelay transition and velvet conditioning
5. A geometry-dependent injection vector into the shared tank

`process` returns summed raw listening ER and raw paired late output separately. It does not apply the old ER blur, user ER predelay, final late Mid/Side allpass, receiver field, wet high-pass, wet trim, dry mix or output gain. Apply the desired final stages once after these sums.

## Spatial and energy contract

The source direction is receiver-to-source in room coordinates. The point-direction ACN/SN3D encoder is evaluated to third order. The 16 modes are divided by 2, giving unit norm. A fixed Householder transform maps the front reference direction onto the recovered mono injection divided by 4; multiplying by 4 restores the historical injection norm. Consequently every static source column has squared norm 16, and the centered front source excites the recovered real mono injection.

Spatial weights are derived from geometry and an orthonormal change of basis. They are not independent source-ID decorrelators. Source moves interpolate injection columns smoothly, without signal-dependent renormalization. During the transition, the convex interpolation need not retain exactly the static-column norm.

Range and travel time enter through the actual ISM paths, source-specific handoff and EDR send measurement. The engine does not apply another inverse-distance gain or add a second direct travel delay to the already timed handoff. The short velvet bridge uses that source's steering coefficient on the shortest line; it is not fed from a pre-summed L+R or W-only input.

Input energy for several sources is governed by the steering Gram matrix, including interference terms for correlated sources. A 16-port spatial representation cannot distinguish arbitrary numbers of independent spatial modes. Same-direction sources can have dependent spatial columns; co-located sources intentionally have identical transfer functions. Nonzero antiphase response is expected for the separated stereo reference geometry, not for every possible placement and frequency.

## Paired tank

`ComplexFdn` is a production adaptation of the recovered `ComplexFdn.h` experiment. It uses explicit narrow friendship in FdnReverb rather than a preprocessor access override. Real and imaginary coordinates retain separate audio memories while sharing identical room configurations and control trajectories. The per-sample feedback is:

    real = cos(pi/4) H(realRead)/4 - sin(pi/4) H(imagRead)/4 + realDrive
    imag = sin(pi/4) H(realRead)/4 + cos(pi/4) H(imagRead)/4 + imagDrive

The receiver is the recovered complex observation `originalMid + i * originalSide/gamma`, with gamma = 0.168/0.25 = 0.672. Width multiplies decoded Side once. The scalar entry points remain available for direct comparison with the recovered experiment. The multisource path adds independently conditioned source drives before advancing that same tank once.

`legacyRealTank()` and `legacyImagTank()` expose the two existing FDN stores so the processor can reuse them in its mutually exclusive legacy mode. Do not process legacy aliases and the paired mode simultaneously. Prepare through MultiSourceRoom only. A mode switch must reset signal histories and commit destination geometry under the processor's mode/publication protocol; the engine does not perform cross-mode output fades.

For stereo mode commits, `resetStereoOnly()` resets the paired tank and only used source front ends. `resetTankStereoOnly()` resets just the shared tank for a legacy destination, whose front ends the processor resets separately. Both omit clearing inactive HOA input sample arrays. All scalar feedback and input histories still reset. A bus-layout change must use full prepare/reset before immersive processing; ordinary prepare/release paths retain the full reset behavior.

The same paired reset may be staged by calling `legacyRealTank().resetStereoOnly()`, `legacyImagTank().resetStereoOnly()`, `resetSourceHistory(index)` for each of the four slots, then `clearSourceTransitionHold()`. Each source call clears only an occupied or previously primed frontend; invalid indices are ignored. No audio processing or geometry adoption may occur between these steps. The caller schedules the bounded steps during a muted control transition and resumes only after all required destination histories are clear. This pause belongs to mode switching, not the reverb predelay. Scene/config publications and their producer ownership survive the reset. The helper itself does not prescribe callback timing or guarantee a hardware deadline.

The processor uses eight bounded reset stages with one stage budgeted per 64 input samples. After the wet fade-out, clearing takes a nominal 512 samples, rounded to callback boundaries; the final commit callback remains entirely muted and normal DSP resumes on the next callback. Dry history and dry/gain ramps continue during the pause. A mode reversal while clearing restarts a complete destination reset. This control transition adds no steady-state reverb predelay or reported receiver latency. Measured muted reset work is smaller than the former one-shot reset, but source edits and ordinary callbacks still show variable cloud CPU peaks; these measurements are not a hardware deadline guarantee.

`projectPosition(position, config)` is the shared placement rule for scene display and DSP builds, including the listener. It enforces finite XYZ coordinates, the 0.2 m room-box inset, and the acoustic plan polygon together. Already-valid coordinates are returned exactly, and repeating the projection does not move the result. This avoids a nearest-wall polygon projection pushing a source outside the editor's box limits. Requested placement targets can remain separate from this effective position during room-size automation.

## Thread and publication contract

- `prepare` and `reset`: audio consumer and producer stopped, or otherwise excluded by the owning processor's synchronization protocol
- `buildScene`: non-audio work; returns owned immutable tap data plus sanitized scene, angular moments and source modes
- `publish`: exactly one non-audio producer; returns the published generation
- `setConfig`, `adoptPendingScene`, `process`: exactly one audio consumer
- `audioMetadata` and the source-bank diagnostic: audio-thread reads only

All four source histories are prepared up front. Geometry publication uses existing ISM bank ownership and a triple-buffered scene snapshot. Only the producer may wait on the short publication gate. The audio consumer tries it once and retains its old scene on contention. A whole scene is deferred until all ISM 20 ms geometry transitions have completed; source handoff/steering metadata cannot adopt ahead of those tap banks. Latest publication wins.

For a processor-owned receiver stage, publish room and receiver data under the processor gate, use the generation returned by `publish`, call `adoptPendingScene` under that gate, and select receiver data for `audioMetadata().generation`. Then call `process(..., false)` to suppress a second automatic scene adoption during that callback.

Gain/routing/position edits retain source histories. Replacing a stable ID clears only its source front end. These clears are bounded and allocate nothing, but they are more work than an ordinary callback and do not promise a clickless identity replacement. Cross-mode fades and any stronger add/remove transition UX are processor responsibilities. The shared late tank is never cleared by adding or removing a source.

Reset clears signal histories while preserving pending geometry and slot ownership; it is not a concurrent queue-clear operation.

## Receiver geometry metadata

`BuiltScene.totalReflectedWeight` and `weightedDirX2` aggregate all reflected branches: half the sum of squared L/R specular, diffuse and last-order gains, multiplied by declared source gain squared and `(routeL² + routeR²)`. This declares independent unit-power input channels, excludes silent routes, and is invariant when a scalar moves between source gain and routing. The second value additionally multiplies by arrival direction X squared. Their ratio is the preferred02 all-reflected angular second moment. This prior is independent of current audio; correlated or duplicated routes do not obey its incoherent power-addition assumption. `activeSources` counts enabled nonzero source IDs with nonzero declared routed power.

## Verified gates

`MultiSourceRoomRegression` covers 44.1, 48 and 96 kHz:

- Multisource input conditioning matches the recovered scalar input law (relative error at most 2.3e-9 in the tested impulse)
- Separated antiphase excites the shared late tail; the old scalar L+R baseline would cancel
- Co-located opposite sources cancel exactly
- Two co-located half-gain sources equal one unit-gain source
- Source permutation and static block partitioning match exactly
- Coherent physical ER mirrors exactly in the symmetric geometry
- Source superposition residual is below 3e-6; outputs remain finite and tails decay
- Audio processing allocates nothing, and tank allocation is independent of source count

The existing listening ER HF grains use different per-ear seeds, so their sample waveforms do not obey exact mirror covariance even with positional randomization disabled. The complex late feedback also does not promise exact mirrored waveforms. Those stochastic/spatial layers require statistical assessment rather than an incorrect waveform-null gate.

`MultiSourcePublicationRegression` exercises 121 concurrent publications, verifies every adopted scene generation against actual ISM bank stamps, reaches the newest pending scene, and tests source add/remove with no callback/adoption allocations and unchanged tank storage.

Measured allocations during four-source prepare were approximately 42.0 MB at 44.1/48 kHz and 46.4 MB at 96 kHz. The shared pair accounts for approximately 21.5/21.6 MB, including the existing immersive input buffers. These numbers cover this DSP engine's preparation, not the processor's other legacy front ends, JUCE buffers, UI or loaded assets.
