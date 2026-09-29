#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace fr {

inline constexpr float kSpeedOfSound = 343.0f;
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf (float v, float lo, float hi) noexcept
{
    return std::min (hi, std::max (lo, v));
}

inline int clampi (int v, int lo, int hi) noexcept
{
    return std::min (hi, std::max (lo, v));
}

inline int nextPowerOfTwo (int n) noexcept
{
    int p = 1;
    while (p < n)
        p <<= 1;
    return p;
}

inline uint32_t hashU32 (uint32_t x) noexcept
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline uint32_t hash6 (int a, int b, int c, int d, int e, int f, uint32_t seed) noexcept
{
    uint32_t h = seed;
    h = hashU32 (h ^ (uint32_t) (a * 374761393));
    h = hashU32 (h ^ (uint32_t) (b * 668265263));
    h = hashU32 (h ^ (uint32_t) (c * 1274126177));
    h = hashU32 (h ^ (uint32_t) (d * 2246822519u));
    h = hashU32 (h ^ (uint32_t) (e * 3266489917u));
    h = hashU32 (h ^ (uint32_t) (f * 668265261));
    return h;
}

inline float hashToSigned (uint32_t h) noexcept
{
    return ((h & 0xffffffu) / 16777215.0f) * 2.0f - 1.0f;
}

inline void packLagrange3 (float delaySamples, int& delayInt, float h[4]) noexcept
{
    const float floorPos = std::floor (delaySamples);
    delayInt = (int) floorPos;
    const float f = delaySamples - floorPos;
    const float d0 = f + 1.0f;
    const float d1 = f;
    const float d2 = f - 1.0f;
    const float d3 = f - 2.0f;
    h[0] = (d1 * d2 * d3) * (-1.0f / 6.0f);
    h[1] = (d0 * d2 * d3) * ( 1.0f / 2.0f);
    h[2] = (d0 * d1 * d3) * (-1.0f / 2.0f);
    h[3] = (d0 * d1 * d2) * ( 1.0f / 6.0f);
}

inline float applyLagrange3 (const float* buf, int mask, int writePos,
                             int delayInt, const float h[4]) noexcept
{
    const int i1 = writePos - delayInt;
    return h[0] * buf[(i1 - 1) & mask]
         + h[1] * buf[i1 & mask]
         + h[2] * buf[(i1 + 1) & mask]
         + h[3] * buf[(i1 + 2) & mask];
}

/** 3rd-order Lagrange from a fractional read index (FDN predelay). */
inline float interpolateLagrange3 (const float* buf, int mask, float readPos) noexcept
{
    const float floorPos = std::floor (readPos);
    const int i1 = (int) floorPos;
    int unused = 0;
    float h[4];
    packLagrange3 (readPos - floorPos, unused, h);
    return h[0] * buf[(i1 - 1) & mask]
         + h[1] * buf[i1 & mask]
         + h[2] * buf[(i1 + 1) & mask]
         + h[3] * buf[(i1 + 2) & mask];
}

/** Lagrange on a length-N circular line (FDN taps are not power-of-two). */
inline float interpolateLagrange3Wrapped (const float* buf, int len, float readPos) noexcept
{
    if (len <= 4 || buf == nullptr)
        return 0.0f;
    const float L = (float) len;
    float p = readPos - L * std::floor (readPos / L);
    if (p < 0.0f)
        p += L;
    const float floorPos = std::floor (p);
    int i1 = (int) floorPos;
    int unused = 0;
    float h[4];
    packLagrange3 (p - floorPos, unused, h);
    auto at = [buf, len] (int i) noexcept
    {
        i %= len;
        if (i < 0)
            i += len;
        return buf[i];
    };
    return h[0] * at (i1 - 1) + h[1] * at (i1) + h[2] * at (i1 + 1) + h[3] * at (i1 + 2);
}

inline float dbToGain (float db) noexcept
{
    return std::pow (10.0f, db * 0.05f);
}

/** Distance-dependent one-pole coefficient for air absorption.
    Returns g in y = (1-g) x + g y_prev. g→0 is transparent (high fc).
    airAbsorption == 0 ⇒ 0 (bypass, Habets amplitude unchanged).
    Cutoff stays in 2.2–14 kHz so far paths darken without mud or ice. */
inline float airPoleFromDistance (float distanceM, float sampleRate, float airAbsorption) noexcept
{
    if (airAbsorption <= 1.0e-8f)
        return 0.0f;

    const float r = std::max (0.0f, distanceM);
    const float fs = std::max (1.0f, sampleRate);
    const float fc = clampf (14000.0f / (1.0f + 55.0f * airAbsorption * r), 2200.0f, 14000.0f);
    return std::exp (-kTwoPi * fc / fs);
}

/** Editor/host mapping: face trim around 0.98, scaled by the global Wall Beta. */
inline float scaledWallBeta (float globalBeta, float faceTrim, float defaultBeta = 0.98f) noexcept
{
    const float def = std::max (1.0e-4f, defaultBeta);
    return clampf (globalBeta * (faceTrim / def), 0.50f, 0.999f);
}

/** Parallel ER∥FDN early→tank inject. Historical ~0.16 early feed.

    Provenance: every process() / processSurround() sample is
        fdnIn = dry + kEarlyFdnInject * early_pressure
    Last-order IS taps already live on that early bus (not a second send).
    D′ energy split is E_spec=(1−s)·E on the ER branch and E_diff=s·E
    through a short allpass smear into the same inject (scale stays 0.16;
    no FDN makeup as fake scatter). Last-order remaining spec+diff also
    feed the tank when s>0 (not ER-only).

    D3 fade is 18–28 ms (roomMean 4.33→14.3 m) equal-power cosine, centred
    on tMix. Conservation (ε allowed): in the fade window, faded-ER energy
    plus kEarlyFdnInject² · early (parallel send) tracks the EDR remainder.
    handoffGainFromEdr already compresses bandEnergy, and FDN
    inputScale_ = 0.56 * handoffGain, so 0.16 is not 1/√2. fdnInject=1
    keeps this coefficient bit-identical (scatter only dims ER in the wet mix). */
inline constexpr float kEarlyFdnInject = 0.16f;

/** Product wet bus: wet = (1−mix)·ER·kEarly + mix·Late.
    kEarly < 1 so specular images cannot nail direction inside fully-wet.
    Falls with scatter; floor keeps booths / small rooms audible. */
inline constexpr float kDefaultEarlyLateMix = 0.70f;
inline constexpr float kDefaultScatter      = 0.30f;
inline constexpr float kDefaultLateWidth    = 1.20f;
inline constexpr float kDefaultDryWet       = 1.0f; // 100% wet. Sends. Saved sessions keep their stored value.
inline constexpr float kDefaultRt60         = 3.20f;
inline constexpr float kDefaultHfDamping    = 0.28f;
inline constexpr float kDefaultModulation   = 0.30f;

inline float earlyWetGain (float scatter) noexcept
{
    scatter = clampf (scatter, 0.0f, 1.0f);
    // 0.58 at s=0 (still audible), 0.53 at the product default, 0.42 at s=1.
    // Lower than the 0.70…0.42 curve so the wet bus is less of an image of the source.
    return 0.58f - 0.16f * scatter;
}

/** Which listening bus the wet makeup belongs to. FOA / HOA2 / HOA3 do
    not share a gain: their decode energies differ. */
enum class WetTrimBus : int
{
    stereo = 0,
    bed,
    foa,
    hoa2,
    hoa3
};

/** Makeup after the 25 Hz wet high-pass. The trim is a safety net on top
    of the FDN's DC-aligned mode: the Hadamard +1 eigenvector circulates
    with only the absorption loss, so a DC resonance builds in the tank.
    Measured gated BS.1770 deficit versus encoded dry, trim = 1, after the
    high-pass (pink, each channel −18 dBFS RMS, 48 kHz, shipped defaults,
    steady 3–6 s): stereo −20.36 LU, 9.1.6 and ITU −22.03, Auro −22.13,
    FOA −23.91, HOA2 −24.22, HOA3 −24.37. The gains are those deficits
    minus 1 LU, so fully-wet lands near −1 LU. Beds share the 9.1.6 figure
    (Auro is 0.1 LU quieter). LFE does not use this gain. outputGain and
    decode weights are unchanged. The APVTS RT60 range stops at 8 s. */
inline constexpr float kWetTrimStereo = 9.28966387f; // +19.36 dB
inline constexpr float kWetTrimBed    = 11.25900469f; // +21.03 dB
inline constexpr float kWetTrimFoa    = 13.97976915f; // +22.91 dB
inline constexpr float kWetTrimHoa2   = 14.48771854f; // +23.22 dB
inline constexpr float kWetTrimHoa3   = 14.74008541f; // +23.37 dB

inline float wetLoudnessTrim (WetTrimBus bus) noexcept
{
    switch (bus)
    {
        case WetTrimBus::bed:  return kWetTrimBed;
        case WetTrimBus::foa:  return kWetTrimFoa;
        case WetTrimBus::hoa2: return kWetTrimHoa2;
        case WetTrimBus::hoa3: return kWetTrimHoa3;
        default:               return kWetTrimStereo;
    }
}

/** Drop NaNs and denormals on the wet sample. ScopedNoDenormals covers
    the audio thread when the host leaves FTZ/DAZ alone; this still catches
    a poisoned sample. */
inline float finiteOrZero (float x) noexcept
{
    if (! std::isfinite (x) || std::abs (x) < 1.0e-20f)
        return 0.0f;
    return x;
}

/** 2nd-order Butterworth high-pass on the wet sum, before the makeup.
    Safety net for the FDN DC resonance (Hadamard +1 eigenvector, absorption
    only). 25 Hz, inside the 20–30 Hz brief. The mid decode then cannot
    turn that mode into a sub-40 Hz loudness bias. */
struct WetHighpass
{
    static constexpr float kFc = 25.0f;
    float b0 = 1.0f, b1 = -2.0f, b2 = 1.0f, a1 = 0.0f, a2 = 0.0f;

    void setSampleRate (double sampleRate) noexcept
    {
        const float fs = std::max (1000.0f, (float) sampleRate);
        const float k = std::tan (kPi * kFc / fs);
        const float s2 = 1.41421356237f;
        const float norm = 1.0f / (1.0f + s2 * k + k * k);
        b0 = norm;
        b1 = -2.0f * norm;
        b2 = norm;
        a1 = 2.0f * (k * k - 1.0f) * norm;
        a2 = (1.0f - s2 * k + k * k) * norm;
    }

    struct State
    {
        float z1 = 0.0f, z2 = 0.0f;
        void reset() noexcept { z1 = z2 = 0.0f; }
    };

    float tick (State& s, float x) const noexcept
    {
        x = finiteOrZero (x);
        const float y = b0 * x + s.z1;
        if (! std::isfinite (y))
        {
            s.reset();
            return 0.0f;
        }
        s.z1 = finiteOrZero (b1 * x - a1 * y + s.z2);
        s.z2 = finiteOrZero (b2 * x - a2 * y);
        return y;
    }
};

/** Linear dry/wet of two equal-RMS uncorrelated signals dips at partial
    mixes: at 0.38, (1−dw)²+dw² = 0.529 (−2.76 dB). This restores that dip.
    Unity at dry/wet 0 and 1. The APVTS default is 1, so a new instance
    does not use the partial-mix boost. It scales dry and wet together,
    so the knob ratio stays. */
inline float dryWetConstantPower (float dryWet) noexcept
{
    const float d = 1.0f - dryWet;
    const float w = dryWet;
    return 1.0f / std::sqrt (std::max (d * d + w * w, 1.0e-8f));
}

/** Listening-bus blur of specular ER (not the 0.16 FDN inject).
    s=0 stays mostly peaky. Product scatter (~0.30) smears ITD so
    first-order images do not own the wet azimuth. */
inline float erImageBlurAmount (float scatter) noexcept
{
    scatter = clampf (scatter, 0.0f, 1.0f);
    return 0.42f + 0.50f * scatter; // 0.42 … 0.92
}

/** Long-line stretch vs RT60. ~1 near 2.5 s, ~1.66 at 8 s, cap 1.85.
    Allocation is room-scale 2.40× times this cap, so a hall already on
    the room-scale ceiling can still open lines 6–15. Loop gains use the
    stretched length, so the knob remains T60. Short lines use
    fdnLineStretch and stay near the handoff. */
inline float fdnRt60Stretch (float rt60) noexcept
{
    const float t = clampf (rt60, 0.15f, 12.0f);
    return clampf (1.0f + 0.120f * (t - 2.5f), 0.92f, 1.85f);
}

/** Line 0–5 stay within ~10% so onset still meets the ISM join.
    Line 6–15 take the full stretch (mean free path, not a longer T60). */
inline float fdnLineStretch (float rt60, int line) noexcept
{
    const float full = fdnRt60Stretch (rt60);
    if (line < 6)
        return clampf (1.0f + 0.22f * (full - 1.0f), 1.0f, 1.10f);
    return full;
}

/** Constant output trim. 1 at ≤2.5 s, ~1.45 at 8 s. Does not change
    the decay slope — a long T60 was decaying from a quiet intercept. */
inline float lateTailLift (float rt60) noexcept
{
    const float t = clampf (rt60, 0.15f, 12.0f);
    const float u = clampf ((t - 2.5f) / 5.5f, 0.0f, 1.0f);
    return 1.0f + 0.45f * u;
}

/** Honest late T60 split. t60Lo = RT60 × T60 Low (1 = identity).
    t60Hi = RT60 × T60 High × HF damping × room/ceiling keep.
    At HF damping 0, roomKeep and ceilKeep are 1: no extra air-band
    shortening from room size or ceilingColor. Those keeps fade toward
    the pre-batch (a915317) formulas and match them exactly once HF
    damping is at or above the default 0.28. HF damping shortens the
    air band only — it does not freeze that band near 1 s. */
inline void lateT60Bands (float rt60, float t60LoRatio, float t60HiRatio,
                          float hfDamping, float roomMean, float ceilingColor,
                          float& t60Lo, float& t60Hi) noexcept
{
    const float t60 = clampf (rt60, 0.15f, 12.0f);
    const float loR = clampf (t60LoRatio, 0.25f, 2.25f);
    const float hiR = clampf (t60HiRatio, 0.25f, 2.25f);
    t60Lo = clampf (t60 * loR, 0.12f, 14.0f);
    const float hf = clampf (hfDamping, 0.0f, 1.0f);
    const float hfKeep = 1.0f / (1.0f + 2.6f * hf); // 0 → 1, 0.28 → ~0.58, 1 → ~0.28
    const float room = std::max (roomMean, 1.5f);
    const float roomDark = clampf (0.18f * std::log10 (room / 4.333f), 0.0f, 0.22f);
    const float ceilAmt = clampf (ceilingColor, 0.0f, 0.12f) * 2.2f;
    // a915317 keeps. Restored exactly at the default HF point and above.
    const float roomKeepOld = 1.0f / (1.0f + roomDark * (1.0f - 0.55f * hf));
    const float ceilKeepOld = std::max (0.55f, 1.0f - ceilAmt);
    // k = 0 at HF 0 (no extra shortening). k = 1 at HF ≥ default.
    const float k = std::min (1.0f, hf / kDefaultHfDamping);
    float roomKeep = roomKeepOld;
    float ceilKeep = ceilKeepOld;
    if (k < 1.0f)
    {
        const float roomKeepFix = 1.0f / (1.0f + roomDark * hf);
        const float ceilKeepFix = 1.0f - ceilAmt * hf;
        roomKeep = roomKeepFix * (1.0f - k) + roomKeepOld * k;
        ceilKeep = ceilKeepFix * (1.0f - k) + ceilKeepOld * k;
    }
    t60Hi = clampf (t60 * hiR * hfKeep * roomKeep * ceilKeep, 0.08f, 14.0f);
}

/** Fraction of last-order IS energy treated as leftover that would have
    become order N+1. Metered always; extra inject only when scatter>0. */
inline constexpr float kLastOrderLeak = 0.22f;

/** s(f): HF scatters more than LF. scatter=0 → all specular (Habets).
    freqNorm 0 ≈ 250 Hz, 1 ≈ 4 kHz+. */
inline float scatterCoeff (float scatter, float freqNorm) noexcept
{
    scatter = clampf (scatter, 0.0f, 1.0f);
    freqNorm = clampf (freqNorm, 0.0f, 1.0f);
    const float sLf = scatter * 0.35f;
    return sLf + (scatter - sLf) * freqNorm;
}

/** Energy-weighted mean s for specular keep / inject meters (250 Hz–4 kHz). */
inline float scatterMean (float scatter) noexcept
{
    return 0.45f * scatterCoeff (scatter, 0.15f) + 0.55f * scatterCoeff (scatter, 0.85f);
}

inline float specularKeep (float scatter) noexcept
{
    const float k = 1.0f - scatterMean (scatter);
    return k <= 0.0f ? 0.0f : std::sqrt (k);
}

/** Extra inject on top of kEarlyFdnInject. Zero when scatter=0. */
inline float injectScatterBoost (float scatter, float lastOrderE, float scatteredE,
                                 float totalE) noexcept
{
    if (scatter <= 1.0e-8f)
        return 0.0f;
    const float extra = (scatteredE + kLastOrderLeak * lastOrderE)
                        / std::max (totalE, 1.0e-12f);
    return clampf (0.55f * extra, 0.0f, 0.80f);
}

inline float fadeSecondsFromRoom (float lx, float ly, float lz) noexcept
{
    const float roomMean = (lx + ly + lz) * (1.0f / 3.0f);
    return clampf (0.018f + 0.008f * (roomMean - 4.333f) / 10.0f, 0.018f, 0.028f);
}

/** Inject coefficient stays the documented 0.16. Scatter dims ride the
    smeared diffuse / last-order buses, not a makeup on this scale. */
inline float injectScaleFromMeters (float, float, float, float) noexcept
{
    return kEarlyFdnInject;
}

inline uint32_t bufferChecksum (const float* a, int n) noexcept
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i)
    {
        uint32_t u = 0;
        std::memcpy (&u, a + i, sizeof (float));
        h ^= u;
        h *= 16777619u;
    }
    return h;
}

/** EDR-style late gain at the early→late join. bandEnergy is pre-fade
    ISM pressure² in the crossover window; rt60 is the FDN T60. */
inline float handoffGainFromEdr (float tMixSeconds, float bandEnergy, float rt60) noexcept
{
    const float t = clampf (tMixSeconds, 0.020f, 0.20f);
    const float t60 = clampf (rt60, 0.15f, 12.0f);
    const float pTheory = std::pow (10.0f, -3.0f * t / t60);
    const float pRms = std::sqrt (std::max (bandEnergy, 0.0f) + 1.0e-12f);
    // Compress measured envelope so makeup / high-β windows do not boom.
    const float pNorm = clampf (pRms / 0.22f, 0.35f, 1.70f);
    const float g = 0.28f * pTheory * std::sqrt (pNorm);
    const float shortT = clampf (t60 / 0.90f, 0.70f, 1.0f);
    // Short rooms (booth / control) need extra onset or the 50 ms join holes out.
    const float presence = clampf (1.20f / std::max (t60, 0.40f), 1.0f, 2.20f);
    // Later tMix (large halls) gets a little more tank so the 50–80 ms join
    // does not dip when ISM density thins. Studio-sized tMix stays 1.0 so the
    // short-RT60 presence boost still wins against long T60.
    const float sizeEase = (t > 0.055f) ? clampf (t / 0.062f, 1.00f, 1.22f) : 1.0f;
    return clampf (g * shortT * presence * sizeEase, 0.16f, 0.55f);
}

} // namespace fr
