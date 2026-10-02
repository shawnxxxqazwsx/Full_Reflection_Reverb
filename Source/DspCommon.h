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
    // Hash arithmetic is modulo 2^32, including negative lattice coordinates.
    // Convert before multiplying: a cast of a signed-overflow result is too late.
    uint32_t h = seed;
    h = hashU32 (h ^ (static_cast<uint32_t> (a) * 374761393u));
    h = hashU32 (h ^ (static_cast<uint32_t> (b) * 668265263u));
    h = hashU32 (h ^ (static_cast<uint32_t> (c) * 1274126177u));
    h = hashU32 (h ^ (static_cast<uint32_t> (d) * 2246822519u));
    h = hashU32 (h ^ (static_cast<uint32_t> (e) * 3266489917u));
    h = hashU32 (h ^ (static_cast<uint32_t> (f) * 668265261u));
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
    // A positive delay fraction reads older samples. The read-position
    // interpolation helpers below intentionally use the opposite direction.
    const int i1 = writePos - delayInt;
    return h[0] * buf[(i1 + 1) & mask]
         + h[1] * buf[i1 & mask]
         + h[2] * buf[(i1 - 1) & mask]
         + h[3] * buf[(i1 - 2) & mask];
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

/** ISO 9613-1:1993 pure-tone attenuation, dB/m.
    Fixed atmosphere only: 20 °C, 50 % RH, 101.325 kPa. The Air Absorption
    parameter does not select temperature, humidity or pressure.
    h is the molar water-vapour concentration in percent (hr = 50). */
inline float iso9613AlphaDbPerM (float freqHz) noexcept
{
    constexpr float T = 293.15f;
    constexpr float T0 = 293.15f;
    constexpr float T01 = 273.16f;
    constexpr float pr = 101.325f;
    constexpr float pa = 101.325f;
    constexpr float hr = 50.0f;
    const float f = std::max (1.0f, freqHz);
    const float psat = pr * std::pow (10.0f, -6.8346f * std::pow (T01 / T, 1.261f) + 4.6151f);
    const float h = hr * psat / pa;
    const float frO = (pa / pr) * (24.0f + 4.04e4f * h * (0.02f + h) / (0.391f + h));
    const float frN = (pa / pr) * std::sqrt (T0 / T)
                    * (9.0f + 280.0f * h * std::exp (-4.170f * (std::pow (T / T0, -1.0f / 3.0f) - 1.0f)));
    const float relax = (T / T0) * (T / T0) * std::sqrt (T / T0); // (T/T0)^{2.5}; invert below
    const float termO = 0.01275f * std::exp (-2239.1f / T) / (frO + (f * f) / frO);
    const float termN = 0.1068f * std::exp (-3352.0f / T) / (frN + (f * f) / frN);
    const float classical = 1.84e-11f * (pr / pa) * std::sqrt (T / T0);
    return 8.686f * f * f * (classical + (termO + termN) / relax);
}

/** High-shelf coefficients, normalized a0 = 1.
    Identity (b0 = 1, rest 0) is a bypass. */
struct AirShelfCoeffs
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
};

struct AirFilter
{
    float pole = 0.0f; // one-pole g; 0 = bypass
    float gain = 1.0f; // broadband multiplier on the Habets amplitude
    AirShelfCoeffs shelf {};
};

inline bool airShelfIsIdentity (const AirShelfCoeffs& s) noexcept
{
    return std::abs (s.b0 - 1.0f) <= 1.0e-6f
        && std::abs (s.b1) <= 1.0e-6f
        && std::abs (s.b2) <= 1.0e-6f
        && std::abs (s.a1) <= 1.0e-6f
        && std::abs (s.a2) <= 1.0e-6f;
}

/** RBJ high shelf. db = 0 is unity. Negative db cuts above f0; the lows stay at 0 dB. */
inline AirShelfCoeffs airHighShelf (float f0Hz, float db, float Q, float sampleRate) noexcept
{
    AirShelfCoeffs s;
    if (db > -0.05f)
        return s;
    const float fs = std::max (1000.0f, sampleRate);
    const float A = std::pow (10.0f, db * 0.025f); // 10^(dB/40)
    const float f0 = clampf (f0Hz, 100.0f, fs * 0.45f);
    const float w0 = kTwoPi * f0 / fs;
    const float cw = std::cos (w0);
    const float sw = std::sin (w0);
    const float alpha = sw / (2.0f * std::max (Q, 0.25f));
    const float sA = std::sqrt (std::max (A, 1.0e-10f));
    const float b0 = A * ((A + 1.0f) + (A - 1.0f) * cw + 2.0f * sA * alpha);
    const float b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw);
    const float b2 = A * ((A + 1.0f) + (A - 1.0f) * cw - 2.0f * sA * alpha);
    const float a0 = (A + 1.0f) - (A - 1.0f) * cw + 2.0f * sA * alpha;
    const float a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cw);
    const float a2 = (A + 1.0f) - (A - 1.0f) * cw - 2.0f * sA * alpha;
    const float inv = 1.0f / std::max (std::abs (a0), 1.0e-12f);
    s.b0 = b0 * inv;
    s.b1 = b1 * inv;
    s.b2 = b2 * inv;
    s.a1 = a1 * inv;
    s.a2 = a2 * inv;
    return s;
}

inline float airShelfMag (const AirShelfCoeffs& s, float freqHz, float sampleRate) noexcept
{
    if (airShelfIsIdentity (s))
        return 1.0f;
    const float fs = std::max (1.0f, sampleRate);
    const float w = kTwoPi * std::max (1.0f, freqHz) / fs;
    const float c1 = std::cos (w);
    const float s1 = std::sin (w);
    const float c2 = std::cos (2.0f * w);
    const float s2 = std::sin (2.0f * w);
    const float reB = s.b0 + s.b1 * c1 + s.b2 * c2;
    const float imB = -(s.b1 * s1 + s.b2 * s2);
    const float reA = 1.0f + s.a1 * c1 + s.a2 * c2;
    const float imA = -(s.a1 * s1 + s.a2 * s2);
    const float num = std::sqrt (reB * reB + imB * imB);
    const float den = std::sqrt (std::max (reA * reA + imA * imA, 1.0e-20f));
    return num / den;
}

/** One-pole matched only at 1 kHz and 8 kHz. Batch 3 model, kept so the
    shelf fit can see what that stage did below 8 kHz, and so tests can
    print the old error next to the new one. Not what `process` runs. */
inline AirFilter airOnePoleOnlyFromDistance (float distanceM, float sampleRate, float airAbsorption) noexcept
{
    AirFilter out;
    if (airAbsorption <= 1.0e-8f)
        return out;

    const float r = std::max (0.0f, distanceM);
    const float fs = std::max (1.0f, sampleRate);
    const float scale = airAbsorption / 0.0012f;
    const float a1 = iso9613AlphaDbPerM (1000.0f) * scale * r;
    const float a8 = iso9613AlphaDbPerM (8000.0f) * scale * r;
    const float tilt = std::max (0.0f, a8 - a1);

    auto mag = [fs] (float pole, float freq) noexcept
    {
        if (pole <= 1.0e-8f)
            return 1.0f;
        const float w = kTwoPi * freq / fs;
        const float den = 1.0f - 2.0f * pole * std::cos (w) + pole * pole;
        const float num = (1.0f - pole) * (1.0f - pole);
        return std::sqrt (num / std::max (den, 1.0e-12f));
    };

    float g = 0.0f;
    if (tilt > 0.02f)
    {
        const float want = std::pow (10.0f, -tilt * 0.05f);
        const float floorG = std::exp (-kTwoPi * 180.0f / fs);
        float lo = 0.0f;
        float hi = floorG;
        for (int n = 0; n < 24; ++n)
        {
            const float mid = 0.5f * (lo + hi);
            const float ratio = mag (mid, 8000.0f) / std::max (mag (mid, 1000.0f), 1.0e-8f);
            if (ratio > want)
                lo = mid;
            else
                hi = mid;
        }
        g = 0.5f * (lo + hi);
        const float darkest = mag (floorG, 8000.0f) / std::max (mag (floorG, 1000.0f), 1.0e-8f);
        if (want < darkest)
            g = floorG;
    }
    out.pole = g;
    const float target1k = std::pow (10.0f, -a1 * 0.05f);
    out.gain = target1k / std::max (mag (g, 1000.0f), 1.0e-4f);
    return out;
}

namespace detail
{

inline float airPoleMagCos (float g, float cosine) noexcept
{
    if (g <= 1.0e-10f)
        return 1.0f;
    const float den = 1.0f - 2.0f * g * cosine + g * g;
    return (1.0f - g) / std::sqrt (std::max (den, 1.0e-18f));
}

inline float airShelfMagCS (const AirShelfCoeffs& s, float c1, float s1, float c2, float s2) noexcept
{
    if (airShelfIsIdentity (s))
        return 1.0f;
    const float reB = s.b0 + s.b1 * c1 + s.b2 * c2;
    const float imB = -(s.b1 * s1 + s.b2 * s2);
    const float reA = 1.0f + s.a1 * c1 + s.a2 * c2;
    const float imA = -(s.a1 * s1 + s.a2 * s2);
    return std::sqrt (reB * reB + imB * imB) / std::sqrt (std::max (reA * reA + imA * imA, 1.0e-20f));
}

struct AirTrig
{
    float c1 = 1.0f, s1 = 0.0f, c2 = 1.0f, s2 = 0.0f, cosine = 1.0f;
    float hz = 0.0f;
    bool live = false;
};

inline AirTrig airTrigAt (float hz, float fs) noexcept
{
    AirTrig t;
    t.hz = hz;
    t.live = hz > 0.0f && hz < fs * 0.49f;
    if (! t.live)
        return t;
    const float w = kTwoPi * hz / fs;
    t.c1 = std::cos (w);
    t.s1 = std::sin (w);
    t.c2 = std::cos (2.0f * w);
    t.s2 = std::sin (2.0f * w);
    t.cosine = t.c1;
    return t;
}

/** One-pole plus a high shelf. `xMeters` is distance × (airAbsorption/0.0012).
    The one-pole is solved so 1 kHz and 8 kHz stay on the ISO magnitude after
    the shelf, unless that pole would make 200 Hz more than 1 dB hotter than
    1 kHz. Shelf Q and depth are a short grid chosen so 16 kHz follows
    ISO 9613-1. A shelf whose skirt already lifts 200 Hz is rejected, so the
    200 m design clamp leaves the highs short rather than boosting the lows.
    Paths are quantised to 0.25 m. */
inline AirFilter designAirFilter (float xMeters, float sampleRate) noexcept
{
    AirFilter out;
    const float fs = std::max (1000.0f, sampleRate);
    const float x = clampf (xMeters, 0.0f, 200.0f);
    if (x <= 1.0e-4f)
        return out;

    const float a1 = iso9613AlphaDbPerM (1000.0f) * x;
    const float a8 = iso9613AlphaDbPerM (8000.0f) * x;
    const float tilt = a8 - a1;
    if (tilt <= 0.02f)
    {
        const float target1k = std::pow (10.0f, -a1 * 0.05f);
        out.gain = target1k;
        return out;
    }

    const AirTrig t1 = airTrigAt (1000.0f, fs);
    const AirTrig tLo = airTrigAt (200.0f, fs);
    const AirTrig t2 = airTrigAt (2000.0f, fs);
    const AirTrig t4 = airTrigAt (4000.0f, fs);
    const AirTrig t8 = airTrigAt (8000.0f, fs);
    const AirTrig t10 = airTrigAt (10000.0f, fs);
    const AirTrig t12 = airTrigAt (12000.0f, fs);
    const AirTrig t16 = airTrigAt (16000.0f, fs);
    const AirTrig t18 = airTrigAt (18000.0f, fs);
    const AirTrig t20 = airTrigAt (20000.0f, fs);
    const float fShelf = std::min (15200.0f, fs * 0.45f);
    const float cosShelf = std::cos (kTwoPi * fShelf / fs);
    const float sinShelf = std::sin (kTwoPi * fShelf / fs);

    const float target1 = std::pow (10.0f, -a1 * 0.05f);
    const float want81 = std::pow (10.0f, -tilt * 0.05f);
    // Same 180 Hz floor as the one-pole stage. A darker pole restores 1 kHz
    // with a broadband gain and leaves the lows hot.
    const float floorG = std::exp (-kTwoPi * 180.0f / fs);

    const AirFilter legacy = airOnePoleOnlyFromDistance (x, fs, 0.0012f);
    auto legacyErr = [&] (const AirTrig& tr) noexcept
    {
        if (! tr.live)
            return 0.0f;
        const float m = legacy.gain * airPoleMagCos (legacy.pole, tr.cosine);
        const float iso = std::pow (10.0f, -iso9613AlphaDbPerM (tr.hz) * x * 0.05f);
        return 20.0f * std::log10 (std::max (m, 1.0e-12f) / std::max (iso, 1.0e-12f));
    };
    const float leg2 = legacyErr (t2);
    const float leg4 = legacyErr (t4);

    float bestScore = 1.0e30f;
    float bestQ = 0.5f;
    float bestDb = 0.0f;

    auto consider = [&] (float Q, float db) noexcept
    {
        Q = clampf (Q, 0.35f, 2.80f);
        db = std::min (0.0f, std::max (-48.0f, db));
        // Shelf built with the precomputed w0 so the grid does not repeat the trig.
        AirShelfCoeffs shelf;
        if (db <= -0.05f)
        {
            const float A = std::pow (10.0f, db * 0.025f);
            const float alpha = sinShelf / (2.0f * std::max (Q, 0.25f));
            const float sA = std::sqrt (std::max (A, 1.0e-10f));
            const float b0 = A * ((A + 1.0f) + (A - 1.0f) * cosShelf + 2.0f * sA * alpha);
            const float b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosShelf);
            const float b2 = A * ((A + 1.0f) + (A - 1.0f) * cosShelf - 2.0f * sA * alpha);
            const float a0 = (A + 1.0f) - (A - 1.0f) * cosShelf + 2.0f * sA * alpha;
            const float a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cosShelf);
            const float a2 = (A + 1.0f) - (A - 1.0f) * cosShelf - 2.0f * sA * alpha;
            const float inv = 1.0f / std::max (std::abs (a0), 1.0e-12f);
            shelf.b0 = b0 * inv;
            shelf.b1 = b1 * inv;
            shelf.b2 = b2 * inv;
            shelf.a1 = a1 * inv;
            shelf.a2 = a2 * inv;
            if (std::abs (shelf.a2) >= 0.999f || std::abs (shelf.a1) >= 1.0f + shelf.a2 - 1.0e-4f)
                return;
        }
        const float s1 = airShelfMagCS (shelf, t1.c1, t1.s1, t1.c2, t1.s2);
        const float s8 = airShelfMagCS (shelf, t8.c1, t8.s1, t8.c2, t8.s2);
        const float target = want81 / std::max (s8 / std::max (s1, 1.0e-9f), 1.0e-9f);
        auto bassDb = [&] (float pole) noexcept
        {
            if (! tLo.live)
                return 0.0f;
            const float mLo = airPoleMagCos (pole, tLo.cosine)
                            * airShelfMagCS (shelf, tLo.c1, tLo.s1, tLo.c2, tLo.s2);
            const float m1 = airPoleMagCos (pole, t1.cosine) * s1;
            return 20.0f * std::log10 (std::max (mLo, 1.0e-12f) / std::max (m1, 1.0e-12f));
        };
        // A shelf that is already hotter at 200 Hz than at 1 kHz cannot be
        // gain-matched at 1 kHz without lifting the lows.
        if (bassDb (0.0f) > 1.0f)
            return;
        float gHi = floorG;
        if (bassDb (floorG) > 1.0f)
        {
            float loB = 0.0f, hiB = floorG;
            for (int n = 0; n < 16; ++n)
            {
                const float mid = 0.5f * (loB + hiB);
                if (bassDb (mid) > 1.0f)
                    hiB = mid;
                else
                    loB = mid;
            }
            gHi = loB;
        }
        auto pr = [&] (float g) noexcept
        {
            return airPoleMagCos (g, t8.cosine) / std::max (airPoleMagCos (g, t1.cosine), 1.0e-9f);
        };
        float g = 0.0f;
        if (target >= pr (0.0f))
            g = 0.0f;
        else if (target <= pr (gHi))
            g = gHi;
        else
        {
            float lo = 0.0f, hi = gHi;
            for (int n = 0; n < 16; ++n)
            {
                const float mid = 0.5f * (lo + hi);
                if (pr (mid) > target)
                    lo = mid;
                else
                    hi = mid;
            }
            g = 0.5f * (lo + hi);
        }
        const float gain = target1 / std::max (airPoleMagCos (g, t1.cosine) * s1, 1.0e-9f);
        auto errOf = [&] (const AirTrig& tr) noexcept
        {
            if (! tr.live)
                return 0.0f;
            const float m = gain * airPoleMagCos (g, tr.cosine)
                          * airShelfMagCS (shelf, tr.c1, tr.s1, tr.c2, tr.s2);
            const float iso = std::pow (10.0f, -iso9613AlphaDbPerM (tr.hz) * x * 0.05f);
            return 20.0f * std::log10 (std::max (m, 1.0e-12f) / std::max (iso, 1.0e-12f));
        };
        const float e8 = errOf (t8);
        const float e16 = t16.live ? errOf (t16) : 0.0f;
        float score = e8 * e8 * 800.0f + e16 * e16 * 400.0f;
        auto add = [&] (const AirTrig& tr, float w) noexcept
        {
            if (! tr.live)
                return;
            const float e = errOf (tr);
            score += w * e * e;
            if (tr.hz < 7500.0f)
            {
                const float leg = (tr.hz < 3000.0f) ? leg2 : leg4;
                const float over = std::abs (e) - (std::abs (leg) + 0.35f);
                if (over > 0.0f)
                    score += 80.0f * over * over;
            }
        };
        add (t10, 10.0f);
        add (t12, 12.0f);
        add (t18, 5.0f);
        add (t20, 6.0f);
        add (t4, 4.0f);
        add (t2, 2.0f);
        if (score < bestScore)
        {
            bestScore = score;
            bestQ = Q;
            bestDb = db;
        }
    };

    for (int iq = 0; iq < 18; ++iq)
    {
        const float Q = 0.45f + (float) iq * 0.12f;
        for (int id = 0; id < 34; ++id)
            consider (Q, (float) id * -1.25f);
    }
    const float q0 = bestQ;
    const float db0 = bestDb;
    for (int iq = -5; iq <= 5; ++iq)
        for (int id = -6; id <= 6; ++id)
            consider (q0 + (float) iq * 0.03f, db0 + (float) id * 0.20f);

    // Rebuild the winner once (the grid only stored Q and depth).
    out.shelf = airHighShelf (fShelf, bestDb, bestQ, fs);
    const float s1 = airShelfMagCS (out.shelf, t1.c1, t1.s1, t1.c2, t1.s2);
    const float s8 = airShelfMagCS (out.shelf, t8.c1, t8.s1, t8.c2, t8.s2);
    const float target = want81 / std::max (s8 / std::max (s1, 1.0e-9f), 1.0e-9f);
    auto bassDb = [&] (float pole) noexcept
    {
        if (! tLo.live)
            return 0.0f;
        const float mLo = airPoleMagCos (pole, tLo.cosine)
                        * airShelfMagCS (out.shelf, tLo.c1, tLo.s1, tLo.c2, tLo.s2);
        const float m1 = airPoleMagCos (pole, t1.cosine) * s1;
        return 20.0f * std::log10 (std::max (mLo, 1.0e-12f) / std::max (m1, 1.0e-12f));
    };
    float gHi = floorG;
    if (bassDb (0.0f) > 1.0f)
        gHi = 0.0f;
    else if (bassDb (floorG) > 1.0f)
    {
        float loB = 0.0f, hiB = floorG;
        for (int n = 0; n < 18; ++n)
        {
            const float mid = 0.5f * (loB + hiB);
            if (bassDb (mid) > 1.0f)
                hiB = mid;
            else
                loB = mid;
        }
        gHi = loB;
    }
    auto pr = [&] (float pole) noexcept
    {
        return airPoleMagCos (pole, t8.cosine) / std::max (airPoleMagCos (pole, t1.cosine), 1.0e-9f);
    };
    float g = 0.0f;
    if (target < pr (0.0f) && target > pr (gHi))
    {
        float lo = 0.0f, hi = gHi;
        for (int n = 0; n < 22; ++n)
        {
            const float mid = 0.5f * (lo + hi);
            if (pr (mid) > target)
                lo = mid;
            else
                hi = mid;
        }
        g = 0.5f * (lo + hi);
    }
    else if (target <= pr (gHi))
        g = gHi;
    out.pole = g;
    out.gain = target1 / std::max (airPoleMagCos (g, t1.cosine) * s1, 1.0e-9f);
    return out;
}

} // namespace detail

/** Distance law for the existing `airAbsorption` knob (0…0.02, default 0.0012).
    The knob stays a 1/m scale. It is not α in dB/m.
    0 bypasses (Habets exact). 0.0012 means 1× ISO.
    A one-pole plus a high shelf, with a broadband gain:
      |H(f)| · gain = 10^(−α_iso(f) · r · (airAbsorption/0.0012) / 20)
    locked at 1 kHz and 8 kHz while the shelf can still reach 16 kHz without
    lifting the lows. Air stays on the early taps only; it is not inside the
    FDN loop.
    Below 1 kHz the level stays at the 1 kHz loss. The fit rejects a shelf
    or a pole that would leave 200 Hz more than 1 dB hotter than 1 kHz,
    because restoring 1 kHz with a broadband gain would then boost the bass.
    On the default knob, 10 / 40 / 80 m stay on ISO at 16 kHz (within 0.05 dB)
    and at 12 kHz (within 0.3 dB). When r · (airAbsorption/0.0012) hits the
    200 m design clamp, that bass limit leaves the highs short: at 48 kHz,
    knob 0.02 on a 12 m path, 8 kHz is about +4.6 dB and 16 kHz about +33 dB
    versus ISO, while 1 kHz stays on the target and 100 Hz is about +1 dB
    versus 1 kHz. The 1 kHz term does not saturate.
    `process` skips a pole ≤ 1e-6 and an identity shelf. */
inline AirFilter airFilterFromDistance (float distanceM, float sampleRate, float airAbsorption) noexcept
{
    AirFilter out;
    if (airAbsorption <= 1.0e-8f)
        return out;

    const float fs = std::max (1000.0f, sampleRate);
    const float x = std::max (0.0f, distanceM) * (airAbsorption / 0.0012f);
    // 0.25 m buckets. 10 / 40 / 80 m land on a bucket centre.
    constexpr int kBuckets = 801; // 0 … 200 m
    int bucket = (int) std::lround (x / 0.25f);
    if (bucket < 0)
        bucket = 0;
    if (bucket >= kBuckets)
        bucket = kBuckets - 1;

    struct Cache
    {
        float fs = -1.0f;
        unsigned stamp = 1;
        unsigned seen[kBuckets] {};
        AirFilter tab[kBuckets] {};
    };
    static thread_local Cache cache;
    if (cache.fs != fs)
    {
        cache.fs = fs;
        if (++cache.stamp == 0u)
        {
            std::memset (cache.seen, 0, sizeof (cache.seen));
            cache.stamp = 1;
        }
    }
    if (cache.seen[bucket] != cache.stamp)
    {
        cache.tab[bucket] = detail::designAirFilter ((float) bucket * 0.25f, fs);
        cache.seen[bucket] = cache.stamp;
    }
    return cache.tab[bucket];
}

inline float airOnePoleMag (float pole, float freqHz, float sampleRate) noexcept
{
    if (pole <= 1.0e-8f)
        return 1.0f;
    const float fs = std::max (1.0f, sampleRate);
    const float w = kTwoPi * std::max (1.0f, freqHz) / fs;
    const float den = 1.0f - 2.0f * pole * std::cos (w) + pole * pole;
    const float num = (1.0f - pole) * (1.0f - pole);
    return std::sqrt (num / std::max (den, 1.0e-12f));
}

/** |gain · one-pole · shelf| at `freqHz`. */
inline float airFilterMag (const AirFilter& filt, float freqHz, float sampleRate) noexcept
{
    return filt.gain * airOnePoleMag (filt.pole, freqHz, sampleRate)
         * airShelfMag (filt.shelf, freqHz, sampleRate);
}

/** One early-tap sample. Pole state and shelf states are per tap, allocated
    with the engine (not on the audio thread). An identity shelf is skipped. */
inline float applyAirSample (float x, float pole, const AirShelfCoeffs& shelf,
                             float& poleState, float& z1, float& z2) noexcept
{
    if (pole > 1.0e-6f)
    {
        poleState += (1.0f - pole) * (x - poleState);
        x = poleState;
    }
    if (! airShelfIsIdentity (shelf))
    {
        const float y = shelf.b0 * x + z1;
        z1 = shelf.b1 * x - shelf.a1 * y + z2;
        z2 = shelf.b2 * x - shelf.a2 * y;
        x = y;
    }
    return x;
}

/** Pole only. Prefer airFilterFromDistance when the broadband gain is needed. */
inline float airPoleFromDistance (float distanceM, float sampleRate, float airAbsorption) noexcept
{
    return airFilterFromDistance (distanceM, sampleRate, airAbsorption).pole;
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
    auro,
    foa,
    hoa2,
    hoa3
};

/** Makeup after the 25 Hz wet high-pass. The Hadamard +1 eigenvector
    circulates with only the absorption loss, so a DC resonance builds in
    the tank. An 8 Hz one-pole high-pass inside the loop absorption removes
    that mode; this high-pass and the trims stay as the safety net. At RT60
    3.2 s that one-pole shortens T60 by about 15% at 31.5 Hz (about 2.71 s)
    and about 4% at 63 Hz. From 125 Hz up the cost is negligible. There is
    no extra absorption to hide it; mid-band T60 stays on the knob. The
    gains were fit at trim = 1 after the 25 Hz high-pass (pink, each channel
    −18 dBFS RMS, 48 kHz, shipped defaults, steady 3–6 s): stereo −20.36 LU,
    9.1.6 and ITU −22.03, Auro −22.13, FOA −23.91, HOA2 −24.22, HOA3 −24.37.
    Trim = deficit − 1 LU. Re-measured with the loop blocker in place, the
    same gains still land near −1 LU, so they were not refit. Beds share
    the 9.1.6 figure. LFE does not use this gain. outputGain and decode
    weights are unchanged. The APVTS RT60 range stops at 8 s. */
inline constexpr float kWetTrimStereo = 9.28966387f; // +19.36 dB
inline constexpr float kWetTrimBed    = 11.25900469f; // +21.03 dB
inline constexpr float kWetTrimFoa    = 13.97976915f; // +22.91 dB
inline constexpr float kWetTrimHoa2   = 14.48771854f; // +23.22 dB
inline constexpr float kWetTrimHoa3   = 14.74008541f; // +23.37 dB

/** Fixed stereo-output calibration after preserving input Side. The same
    scalar applies to both signal components and to mono/stereo input buses.
    -2.32927208 dB puts the default equal-energy independent pink test at
    -1 LU wet versus dry. Apply only when the output has two channels;
    mono output and immersive buses retain wetLoudnessTrim alone. */
inline constexpr float kStereoOutputWetCalibration = 0.764779806f;

inline float wetLoudnessTrim (WetTrimBus bus) noexcept
{
    switch (bus)
    {
        case WetTrimBus::bed:  return kWetTrimBed;
        case WetTrimBus::auro: return kWetTrimBed;
        case WetTrimBus::foa:  return kWetTrimFoa;
        case WetTrimBus::hoa2: return kWetTrimHoa2;
        case WetTrimBus::hoa3: return kWetTrimHoa3;
        default:               return kWetTrimStereo;
    }
}

/** Shoe-box means the Size anchors were measured on. Default is the
    shipped 6×4×3 m room. Vocal Booth and Cathedral-ish are the small
    and large Size presets (geometry + wall β + positions, not RT60). */
inline constexpr float kDefaultRoomMean = (6.0f + 4.0f + 3.0f) / 3.0f;
inline constexpr float kBoothRoomMean   = (2.4f + 2.0f + 2.3f) / 3.0f;
inline constexpr float kHallRoomMean    = (20.0f + 14.0f + 12.0f) / 3.0f;

/** Early-bus power / late-bus power at the shipped defaults (mix extremes,
    gated BS.1770, pink −18 dBFS RMS, setting gain divided out). ITU shares
    the 9.1.6 ratio. Auro does not: the same measurement is 2.310, and
    9.1.6 on that run was 2.005 against the stored 2.004. */
inline float wetEarlyLatePowerRatio (WetTrimBus bus) noexcept
{
    switch (bus)
    {
        case WetTrimBus::bed:  return 2.004f;
        case WetTrimBus::auro: return 2.310f;
        case WetTrimBus::foa:  return 19.19f;
        case WetTrimBus::hoa2: return 22.27f;
        case WetTrimBus::hoa3: return 26.18f;
        default:               return 1.208f;
    }
}

inline float wetEarlySizeAtBooth (WetTrimBus bus) noexcept
{
    switch (bus)
    {
        case WetTrimBus::bed:  return 2.52f;
        case WetTrimBus::auro: return 2.52f;
        case WetTrimBus::foa:  return 2.89f;
        case WetTrimBus::hoa2: return 2.72f;
        case WetTrimBus::hoa3: return 2.64f;
        default:               return 3.53f;
    }
}

/** Cathedral-ish early power. 0.041 left every bus but stereo near −1 LU
    on the full-early corner. Stereo measured +1.93 LU there; 0.080 is
    0.041 × 10^((1.93+1)/10), which is about −1 LU, and it barely moves
    the default-mix hall cell because that cell is late-dominated. */
inline float wetEarlySizeAtHall (WetTrimBus bus) noexcept
{
    return bus == WetTrimBus::stereo ? 0.080f : 0.041f;
}

namespace detail
{
    inline bool nearKnob (float a, float b) noexcept
    {
        return std::abs (a - b) <= 1.0e-4f;
    }

    /** Piecewise: log(y) versus log(x) or versus x. End segments extrapolate.
        An anchor hit returns that anchor, so the default factors stay 1. */
    inline float pieceLog (float x, float x0, float y0, float x1, float y1, bool logX) noexcept
    {
        if (! (y0 > 0.0f) || ! (y1 > 0.0f))
            return 1.0f;
        if (nearKnob (x, x0))
            return y0;
        if (nearKnob (x, x1))
            return y1;
        float t = 0.0f;
        if (logX)
        {
            if (! (x > 0.0f) || ! (x0 > 0.0f) || ! (x1 > 0.0f) || nearKnob (x0, x1))
                return y0;
            t = std::log (x / x0) / std::log (x1 / x0);
        }
        else
        {
            if (nearKnob (x0, x1))
                return y0;
            t = (x - x0) / (x1 - x0);
        }
        return std::exp (std::log (y0) + t * (std::log (y1) - std::log (y0)));
    }

    inline float interpLog (float x, const float* xs, const float* ys, int n, bool logX) noexcept
    {
        if (n <= 1)
            return ys[0];
        if (x <= xs[0])
            return pieceLog (x, xs[0], ys[0], xs[1], ys[1], logX);
        if (x >= xs[n - 1])
            return pieceLog (x, xs[n - 2], ys[n - 2], xs[n - 1], ys[n - 1], logX);
        for (int i = 0; i < n - 1; ++i)
            if (x <= xs[i + 1])
                return pieceLog (x, xs[i], ys[i], xs[i + 1], ys[i + 1], logX);
        return ys[n - 1];
    }
}

/** Knob-derived wet makeup. Early and late are uncorrelated, so
    P = (1−mix)² · R · e + mix² · l, with e and l equal to 1 at the
    shipped defaults. gain = sqrt(Pdefault / P) restores that default
    power. It is not a signal follower: the same settings always produce
    the same gain, at every input level.
    e follows Size (room mean) and Scatter. l follows RT60, Size, Scatter
    and HF damping. Short RT60 raises the Size exponent (1 at 3.2 s,
    2.26 at 0.5 s) because a cathedral late bus at 0.5 s measured about
    3.6 dB quieter than the product of the one-knob curves.
    Stacking the loud-late one-knob curves (RT60 8 s, Scatter 0, HF 0)
    over-predicted power and left that corner about 3.4 LU too quiet.
    The late stack divisor is 1 unless all three of those factors are
    above their defaults, so a single knob still uses its own anchor.
    Air absorption is not a factor. At the default knob the grid stays
    inside the same window. Knob 0 and 0.02, measured on the stereo
    default and on the cathedral early corner, also stay inside
    −4.50…+2.15 LU, so there is no air term.
    Size anchors are the factory presets, so they include that preset's
    wall β and source/listener positions. Wall Beta or a position moved
    on its own is not a separate term. Room mean below Vocal Booth or
    above Cathedral-ish extrapolates the end segment. The result is
    clamped to ±30 dB only so a zero-power corner cannot explode. */
inline float wetSettingGain (WetTrimBus bus, float rt60, float earlyLateMix,
                             float scatter, float hfDamping, float roomMean) noexcept
{
    if (! std::isfinite (rt60) || ! std::isfinite (earlyLateMix) || ! std::isfinite (scatter)
        || ! std::isfinite (hfDamping) || ! std::isfinite (roomMean))
        return 1.0f;

    rt60 = clampf (rt60, 0.15f, 12.0f);
    earlyLateMix = clampf (earlyLateMix, 0.0f, 1.0f);
    scatter = clampf (scatter, 0.0f, 1.0f);
    hfDamping = clampf (hfDamping, 0.0f, 1.0f);
    roomMean = clampf (roomMean, 1.0f, 30.0f);

    if (detail::nearKnob (rt60, kDefaultRt60)
        && detail::nearKnob (earlyLateMix, kDefaultEarlyLateMix)
        && detail::nearKnob (scatter, kDefaultScatter)
        && detail::nearKnob (hfDamping, kDefaultHfDamping)
        && detail::nearKnob (roomMean, kDefaultRoomMean))
        return 1.0f;

    const float rtX[] = { 0.50f, 1.00f, 2.00f, kDefaultRt60, 5.00f, 8.00f };
    const float rtY[] = { 0.042f, 0.188f, 0.498f, 1.0f, 2.03f, 4.29f };
    const float scX[] = { 0.0f, kDefaultScatter, 1.0f };
    const float eScY[] = { 2.30f, 1.0f, 0.20f };
    const float lScY[] = { 1.36f, 1.0f, 0.617f };
    const float hfX[] = { 0.0f, kDefaultHfDamping, 1.0f };
    const float hfY[] = { 1.25f, 1.0f, 0.755f };
    const float roomX[] = { kBoothRoomMean, kDefaultRoomMean, kHallRoomMean };
    const float lRoomY[] = { 1.06f, 1.0f, 0.55f };
    const float eRoomY[] = { wetEarlySizeAtBooth (bus), 1.0f, wetEarlySizeAtHall (bus) };

    const float eSize = clampf (detail::interpLog (roomMean, roomX, eRoomY, 3, true), 0.02f, 8.0f);
    const float eSc = clampf (detail::interpLog (scatter, scX, eScY, 3, false), 0.05f, 4.0f);
    const float e = eSize * eSc;

    const float lRt = clampf (detail::interpLog (rt60, rtX, rtY, 6, true), 0.01f, 12.0f);
    const float lSize = clampf (detail::interpLog (roomMean, roomX, lRoomY, 3, true), 0.15f, 3.0f);
    const float lSc = clampf (detail::interpLog (scatter, scX, lScY, 3, false), 0.25f, 3.0f);
    const float lHf = clampf (detail::interpLog (hfDamping, hfX, hfY, 3, false), 0.30f, 3.0f);
    const float alpha = 1.0f + 1.26f * clampf ((kDefaultRt60 - rt60) / 2.7f, 0.0f, 1.0f);
    const float lRaw = lRt * std::pow (lSize, alpha) * lSc * lHf;
    // 3.98 brings the measured full-late booth corner (RT60 8, scatter 0,
    // HF 0) up by 3.38 dB. Zero when any of those three sits on its default.
    const float lateExcess = std::max (0.0f, lRt - 1.0f)
                           * std::max (0.0f, lSc - 1.0f)
                           * std::max (0.0f, lHf - 1.0f);
    const float l = lRaw / (1.0f + 3.98f * lateExcess);

    const float R = wetEarlyLatePowerRatio (bus);
    const float m = earlyLateMix;
    const float p = (1.0f - m) * (1.0f - m) * R * e + m * m * l;
    constexpr float kMix = kDefaultEarlyLateMix;
    const float pDef = (1.0f - kMix) * (1.0f - kMix) * R + kMix * kMix;
    const float g = std::sqrt (std::max (pDef, 1.0e-8f) / std::max (p, 1.0e-8f));
    // ±30 dB safety only. The quietest common corner (HOA3, RT60 0.5 s,
    // full late, cathedral Size) needs about +24 dB; a tighter clamp
    // would miss the loudness window.
    return clampf (g, 0.0316227766f, 31.6227766f);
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

/** One T60 knob times RT60. No HF damping, room keep, or ceilingColor.
    Shared by the low shelf's two ends so T60 Low and T60 High stay the
    same map. */
inline float lateT60KnobBand (float rt60, float ratio) noexcept
{
    const float t60 = clampf (rt60, 0.15f, 12.0f);
    const float r = clampf (ratio, 0.25f, 2.25f);
    return clampf (t60 * r, 0.12f, 14.0f);
}

/** Honest late T60 split. t60Lo = RT60 × T60 Low (1 = identity).
    t60Hi = RT60 × T60 High × HF damping × room/ceiling keep.
    At HF damping 0, roomKeep and ceilKeep are 1: no extra air-band
    shortening from room size or ceilingColor. Those keeps fade toward
    the pre-batch (a915317) formulas and match them exactly once HF
    damping is at or above the default 0.28. HF damping shortens the
    air band only — it does not freeze that band near 1 s. The shelf
    that connects the two knobs does not include this shortening. */
inline void lateT60Bands (float rt60, float t60LoRatio, float t60HiRatio,
                          float hfDamping, float roomMean, float ceilingColor,
                          float& t60Lo, float& t60Hi) noexcept
{
    const float t60 = clampf (rt60, 0.15f, 12.0f);
    const float hiR = clampf (t60HiRatio, 0.25f, 2.25f);
    t60Lo = lateT60KnobBand (rt60, t60LoRatio);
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

/** Low/high boundary of the FDN loop attenuation. The one-pole split
    used this frequency. The low shelf keeps it. Not the 300 Hz example
    in Välimäki, Prawda, and Schlecht, IEEE SPL 31, 2024. */
inline constexpr float kFdnBandSplitHz = 4000.0f;

/** Per-loop gain for a delay of `delaySamples` and a target T60.
    Same ceiling as the old constant loop gains (strictly below 1). */
inline float fdnLoopGain (float delaySamples, float t60Seconds, float sampleRate) noexcept
{
    const float fs = std::max (1.0f, sampleRate);
    const float t60 = std::max (t60Seconds, 1.0e-3f);
    const float m = std::max (delaySamples, 1.0f);
    return clampf (std::pow (10.0f, -3.0f * m / (t60 * fs)), 0.0f, 0.999f);
}

/** First-order low-shelf attenuation. Direct form, a0 = 1.
    DC gain is gDc, Nyquist gain is gNyquist.
    Välimäki, Prawda, Schlecht, "Two-Stage Attenuation Filter for
    Artificial Reverberation", IEEE Signal Processing Letters 31, 2024,
    eq. (6): the first stage only. G = gDc/gNyquist, u = tan(ωc/2),
    H(z) = gNyquist · (G u + √G + (G u − √G) z⁻¹) / (u + √G + (u − √G) z⁻¹).
    A longer delay does not redesign this filter: raise both gains to
    m2/m1 and run the same formula at the same crossover. */
struct FdnShelfCoeffs
{
    float b0 = 1.0f;
    float b1 = 0.0f;
    float a1 = 0.0f;
};

inline FdnShelfCoeffs fdnLowShelf (float gDc, float gNyquist, float crossoverHz,
                                   float sampleRate) noexcept
{
    FdnShelfCoeffs s;
    const float fs = std::max (1.0f, sampleRate);
    float gL = gDc;
    float gH = gNyquist;
    if (! std::isfinite (gL) || ! (gL > 1.0e-8f))
        gL = 1.0e-8f;
    if (! std::isfinite (gH) || ! (gH > 1.0e-8f))
        gH = 1.0e-8f;

    if (std::abs (gL - gH) <= 1.0e-6f * std::max (gL, gH))
    {
        s.b0 = gL;
        s.b1 = 0.0f;
        s.a1 = 0.0f;
        return s;
    }

    float fc = crossoverHz;
    if (! std::isfinite (fc) || ! (fc > 1.0f))
        fc = kFdnBandSplitHz;
    const float nyquist = 0.5f * fs;
    fc = std::min (fc, nyquist * 0.98f);
    const float u = std::tan (kPi * fc / fs);
    const float G = gL / gH;
    const float sqrtG = std::sqrt (G);
    const float den = u + sqrtG;
    const float inv = 1.0f / den;
    const float Gu = G * u;
    s.b0 = gH * (Gu + sqrtG) * inv;
    s.b1 = gH * (Gu - sqrtG) * inv;
    s.a1 = (u - sqrtG) * inv;
    return s;
}

/** |H| of one shelf. freqHz ≤ 0 is DC. freqHz ≥ Nyquist is Nyquist. */
inline float fdnShelfMagnitude (const FdnShelfCoeffs& c, float freqHz, float sampleRate) noexcept
{
    const float fs = std::max (1.0f, sampleRate);
    if (! (freqHz > 0.0f))
    {
        const float den = 1.0f + c.a1;
        return std::abs (den) > 1.0e-20f ? std::abs (c.b0 + c.b1) / std::abs (den) : 0.0f;
    }
    if (freqHz >= 0.5f * fs)
    {
        const float den = 1.0f - c.a1;
        return std::abs (den) > 1.0e-20f ? std::abs (c.b0 - c.b1) / std::abs (den) : 0.0f;
    }
    const float w = kTwoPi * freqHz / fs;
    const float cw = std::cos (w);
    const float sw = std::sin (w);
    const float nr = c.b0 + c.b1 * cw;
    const float ni = -c.b1 * sw;
    const float dr = 1.0f + c.a1 * cw;
    const float di = -c.a1 * sw;
    const float dm = std::sqrt (dr * dr + di * di);
    if (! (dm > 1.0e-20f))
        return 0.0f;
    return std::sqrt (nr * nr + ni * ni) / dm;
}

/** One sample of the shelf. Transposed direct form II. */
inline float processFdnShelf (float x, const FdnShelfCoeffs& c, float& z) noexcept
{
    const float y = c.b0 * x + z;
    float nz = c.b1 * x - c.a1 * y;
    if (! std::isfinite (nz) || std::abs (nz) < 1.0e-20f)
        nz = 0.0f;
    z = nz;
    if (! std::isfinite (y))
        return 0.0f;
    return y;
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
