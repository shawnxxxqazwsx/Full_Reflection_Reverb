# PR14 light console + selected03 DSP deployment candidate

## Exact sources

- UI upstream: `cursor/full-reflection-reverb-plugin-774f` at `33533aebb5e23bbf2f8a6fab2036962c38a1f943`; the UI implementation is the underlying PR14 squash `32a9e72`
- Read first: `.cursor/handoffs/2026-09-30-0907-lumora-veil.md`. Its historical process/status statements do not supersede the current deployment request
- DSP source: the exact `Full_Reflection_Reverb-scatter-continuity-source-evidence.zip` checkpoint, Library `libfile_69f0c229c3a881919816431b98310333`, descended from selected03 Stage3/hash6/portable optimizations
- The initial integration matched all46 production Source files in that checkpoint. This is not a rollback to the older DSP at `33533ae`. The Mac portability revision changes four Source files only to move geometry construction storage off small worker stacks, plus an explicit non-FMA contraction build policy; see `MacGeometryStackAndFloatContract.md`. The full selected03 reference render remains byte-identical
- ConsoleLook, ConsoleKnob, MeterBridge and UiTokens are byte-identical to upstream PR14. Later editor changes retain the Sources window/button and correctly disable legacy Src Height while physical-source mode is active
- No material-area, short-RT diffuser, roof/Auro or subsequent cache experiment is adopted here. The isolated scatter correction deliberately changes the range below .30, while preserving zero and .30-and-above behavior; it is not a claim of universal acoustic identity

## Build and staging

`FRR_COPY_PLUGIN_AFTER_BUILD` now defaults OFF on every platform. A successful compile must not overwrite the user's installed AU/VST3 before testing. Opt in only after explicit deployment approval, or copy the validated bundles with backups. Manufacturer, bundle ID, plugin code, parameter IDs/defaults and project version remain unchanged

The inherited Mac script builds universal arm64/x86_64 bundles. Use a fresh build directory, official JUCE 8.0.10, Release, tests ON and `FRR_COPY_PLUGIN_AFTER_BUILD=OFF`. Validate supported architectures, AU validation, VST3 discovery, GUI controls, state save/restore and actual DAW audio. Linux results are not Mac or host certification

## Reproduce selected03/C, rather than factory legacy mode

New instances intentionally start with physical-source mode disabled for existing behavior/state compatibility. Enable **Sources → Physical point sources (stereo output)** and choose **Stereo pair: 1 m**. For the selected listening scene use:

- Stereo input and output; box 6 × 4 × 3 m; listener (3, 3, 1.6) m
- Left source (2.5, 1, 1.6), gain .5, input routes L=1/R=0
- Right source (3.5, 1, 1.6), gain .5, input routes L=0/R=1
- Receiver spacing .175 m, Scatter .30, RT60 3.2 s, Pre-Delay 8 ms, HF Damping .28, Modulation .30, Early/Late legacy ratio .70, Early and Late trims 0 dB
- Six Neutral materials, reflection amplitude .98; wet 100% for a send. Do not add a limiter or normalize channels independently

The exact renderer settings remain in `renders/C_pair_stereo/config.json`. Historical raw wet output is 20,668,352 bytes, SHA256 `c13db09e59711394a23e6fbbe4236da20953e80f2cee6c551dc40430c4b1b19f`. The delivered audition used a separate .5 original dry + .5 wet mix with common gain 12.132797642264656 and latency removal; merely opening the plugin at 100% wet is not that audition mix

## Limits

The same three inherited high-frequency comb/notch assertions in IsmSanityCheck remain open. Thresholds are not weakened. 96 kHz and small-buffer worst-case realtime performance remains unqualified. There is no output limiter; the user controls level. Mac/AU/DAW installation and listening require the separate local validation step

Upstream `docs/ui/v42-*.png` screenshots predate the current Early/Late split/preset header and are not authoritative for this build. Use the fresh integration screenshots supplied with validation
