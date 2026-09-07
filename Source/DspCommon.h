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

/** 3rd-order Lagrange interpolation from a power-of-two circular buffer. */
inline float interpolateLagrange3 (const float* buf, int mask, float readPos) noexcept
{
    const float floorPos = std::floor (readPos);
    const int i1 = (int) floorPos;
    const float f = readPos - floorPos;

    const float y0 = buf[(i1 - 1) & mask];
    const float y1 = buf[i1 & mask];
    const float y2 = buf[(i1 + 1) & mask];
    const float y3 = buf[(i1 + 2) & mask];

    const float d0 = f + 1.0f;
    const float d1 = f;
    const float d2 = f - 1.0f;
    const float d3 = f - 2.0f;

    const float h0 = (d1 * d2 * d3) * (-1.0f / 6.0f);
    const float h1 = (d0 * d2 * d3) * ( 1.0f / 2.0f);
    const float h2 = (d0 * d1 * d3) * (-1.0f / 2.0f);
    const float h3 = (d0 * d1 * d2) * ( 1.0f / 6.0f);

    return h0 * y0 + h1 * y1 + h2 * y2 + h3 * y3;
}

inline float dbToGain (float db) noexcept
{
    return std::pow (10.0f, db * 0.05f);
}

} // namespace fr
