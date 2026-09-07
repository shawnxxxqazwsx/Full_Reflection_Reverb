# Changelog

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
#   build/FullReflectionReverb_artefacts/Release/VST3/Full Reflection Reverb.vst3
#   build/FullReflectionReverb_artefacts/Release/AU/Full Reflection Reverb.component

auval -v aufx FrRv FlRf

# optional ad-hoc sign (not Apple notarization):
codesign --force --deep --sign - \
  "build/FullReflectionReverb_artefacts/Release/VST3/Full Reflection Reverb.vst3"
codesign --force --deep --sign - \
  "build/FullReflectionReverb_artefacts/Release/AU/Full Reflection Reverb.component"
```

- AU (`.component`) is generated only on Apple (`FORMATS` includes AU only if `APPLE`)
- `COPY_PLUGIN_AFTER_BUILD` + hardened runtime are enabled on Apple
- Deployment target defaults to macOS 10.13 (`CMAKE_OSX_DEPLOYMENT_TARGET`)
- Host scan in Logic / Live / Reaper after copy to `~/Library/Audio/Plug-Ins/`
