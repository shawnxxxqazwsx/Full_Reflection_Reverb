# Changelog

## 1.0.0 — Full plugin

Complete hybrid engine on the PR branch: Allen–Berkley ISM (early) + Jot FDN (late).

### Implemented

- Shoe-box image lattice with per-wall hit counts, `A = β_product / (4π r)`, `τ = r/c`
- 3rd-order Lagrange fractional delay; mild air absorption; stereo ear offset
- Randomized ISM (~0.08 m, De Sena), default ON; non-cubic 6×4×3 m default
- 16-line Householder FDN, `g_i = 10^(-3 m_i / (T60 fs))`, Jot one-pole `G(z) = g (1-a)/(1-a z^{-1})`
- Early→late split in 50–80 ms with 12 ms equal-power fade
- APVTS parameters, bilingual editor, MIT sources, JUCE 8.0.10 via FetchContent
- Console `IsmSanityCheck` vs closed-form Allen–Berkley times

### Verified here (Linux cloud VM)

- `IsmSanityCheck` — direct + six first-order wall times, 0.0000 ms error
- Release build of **VST3** and **Standalone** (x86_64 Linux)

### Remains for Mac-side (cannot finish on Linux)

- Configure with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` and Xcode as in the README
- AU (`.component`) is generated only on Apple (`FORMATS AU` is gated)
- Host scan in Logic / Live / Reaper; `auval -v aufx FrRv FlRf`
- Optional codesign / notarization of the `.vst3` and `.component` bundles
- `COPY_PLUGIN_AFTER_BUILD` copies into `~/Library/Audio/Plug-Ins/` on Apple only
