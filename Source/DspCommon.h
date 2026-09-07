#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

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

inline float dbToGain (float db) noexcept
{
    return std::pow (10.0f, db * 0.05f);
}

/** Distance-dependent one-pole coefficient for air absorption.
    Returns g in y = (1-g) x + g y_prev. g→0 is transparent (high fc).
    airAbsorption == 0 ⇒ 0 (bypass, Habets amplitude unchanged). */
inline float airPoleFromDistance (float distanceM, float sampleRate, float airAbsorption) noexcept
{
    if (airAbsorption <= 1.0e-8f)
        return 0.0f;

    const float r = std::max (0.0f, distanceM);
    const float fs = std::max (1.0f, sampleRate);
    // Mild ISO-9613-ish tilt: farther / stronger α → lower cutoff.
    const float fc = clampf (18000.0f / (1.0f + 90.0f * airAbsorption * r), 600.0f, 18000.0f);
    return std::exp (-kTwoPi * fc / fs);
}

/** EDR-style late gain at the early→late join. bandEnergy is pre-fade
    ISM pressure² in the crossover window; rt60 is the FDN T60. */
inline float handoffGainFromEdr (float tMixSeconds, float bandEnergy, float rt60) noexcept
{
    const float t = clampf (tMixSeconds, 0.020f, 0.20f);
    const float t60 = clampf (rt60, 0.15f, 12.0f);
    const float pTheory = std::pow (10.0f, -3.0f * t / t60);
    const float pRms = std::sqrt (std::max (bandEnergy, 0.0f) + 1.0e-12f);
    // Blend theoretical decay (floor — avoids a hollow join when the
    // window is sparse) with measured ISM envelope (ceiling — avoids boom).
    return clampf (0.22f * pTheory + 0.55f * pRms, 0.10f, 0.62f);
}

} // namespace fr
