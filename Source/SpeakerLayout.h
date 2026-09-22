#pragma once

#include "DspCommon.h"

#include <cmath>
#include <cstdint>

namespace fr {

/** Immersive output (drawing-free). Stereo remains the default bus and process path. */
enum class ImmersiveLayout : int
{
    stereo = 0,
    atmos916,   // Dolby Atmos 9.1.6 (JUCE create9point1point6)
    itu916,     // ITU 9.1.6 (JUCE create9point1point6ITU) — same count, different bed
    auro131,    // Auro-3D 13.1 (7.1 + 5 height + VOG). JUCE has no named factory.
    foa,        // First-order Ambisonics, ACN / SN3D (JUCE ambisonic(1))
    hoa2,       // Second-order, 9 channels (JUCE ambisonic(2))
    hoa3        // Third-order, 16 channels (JUCE ambisonic(3))
};

inline constexpr int kFoaChannels = 4;  // W Y Z X
inline constexpr int kHoa2Channels = 9;
inline constexpr int kHoa3Channels = 16;
inline constexpr int kMaxHoaChannels = 16;

inline int hoaChannelCount (ImmersiveLayout kind) noexcept
{
    switch (kind)
    {
        case ImmersiveLayout::foa:  return kFoaChannels;
        case ImmersiveLayout::hoa2: return kHoa2Channels;
        case ImmersiveLayout::hoa3: return kHoa3Channels;
        default:                    return 0;
    }
}

inline int hoaOrderOf (ImmersiveLayout kind) noexcept
{
    switch (kind)
    {
        case ImmersiveLayout::foa:  return 1;
        case ImmersiveLayout::hoa2: return 2;
        case ImmersiveLayout::hoa3: return 3;
        default:                    return 0;
    }
}

inline bool isAmbisonicKind (ImmersiveLayout kind) noexcept
{
    return hoaOrderOf (kind) >= 1;
}

/** Speaker-bed late allpass. Same predicate as PluginProcessor::processSurround:
    after the tank, only when the host bus is a bed (not stereo process(), not
    HOA/FOA). LFE bypass is the caller's lfe index, not this flag. */
inline bool bedLateDiffuserOnBus (ImmersiveLayout kind, int nOut) noexcept
{
    return nOut > 2 && ! isAmbisonicKind (kind);
}

enum class SpkRole : int
{
    L = 0, R, C, LFE,
    Lss, Rss, Lsr, Rsr,
    Lw, Rw,
    Tfl, Tfr, Tsl, Tsr, Trl, Trr,
    Hc,         // Auro height centre
    Vog,        // Auro Voice of God / top
    Count
};

inline constexpr int kMaxSpeakers = (int) SpkRole::Count; // 18 (Atmos uses 16, Auro 14)

struct SpeakerDef
{
    SpkRole role;
    float   azDeg;  // 0 = front, + = left
    float   elDeg;  // 0 = ear height, + = up
    bool    isLfe;
};

struct SpeakerLayout
{
    SpeakerDef spk[kMaxSpeakers] {};
    float      dirX[kMaxSpeakers] {}; // room: +X right, +Y back, +Z up
    float      dirY[kMaxSpeakers] {};
    float      dirZ[kMaxSpeakers] {};
    int        count = 0;
    int        lfeIndex = -1;
    ImmersiveLayout kind = ImmersiveLayout::stereo;
};

/** Room look: listener faces the front wall (Y = 0), so front = −Y, left = −X. */
inline void azElToRoomDir (float azDeg, float elDeg, float& x, float& y, float& z) noexcept
{
    const float az = azDeg * (kPi / 180.0f);
    const float el = elDeg * (kPi / 180.0f);
    const float ce = std::cos (el);
    const float front = ce * std::cos (az);
    const float left  = ce * std::sin (az);
    const float up    = std::sin (el);
    x = -left;
    y = -front;
    z = up;
}

inline void finalizeLayout (SpeakerLayout& L) noexcept
{
    L.lfeIndex = -1;
    for (int i = 0; i < L.count; ++i)
    {
        if (L.spk[i].isLfe)
        {
            L.lfeIndex = i;
            L.dirX[i] = 0.0f;
            L.dirY[i] = 0.0f;
            L.dirZ[i] = 0.0f;
            continue;
        }
        azElToRoomDir (L.spk[i].azDeg, L.spk[i].elDeg, L.dirX[i], L.dirY[i], L.dirZ[i]);
    }
}

/** Atmos 9.1.6 bed + height, matching JUCE create9point1point6() type order. */
inline SpeakerLayout makeAtmos916() noexcept
{
    SpeakerLayout L;
    L.kind = ImmersiveLayout::atmos916;
    const SpeakerDef defs[] = {
        { SpkRole::L,    30.0f,  0.0f, false },
        { SpkRole::R,   -30.0f,  0.0f, false },
        { SpkRole::C,     0.0f,  0.0f, false },
        { SpkRole::LFE,   0.0f,  0.0f, true  },
        { SpkRole::Lss,  90.0f,  0.0f, false },
        { SpkRole::Rss, -90.0f,  0.0f, false },
        { SpkRole::Lsr, 135.0f,  0.0f, false },
        { SpkRole::Rsr,-135.0f,  0.0f, false },
        { SpkRole::Lw,   60.0f,  0.0f, false },
        { SpkRole::Rw,  -60.0f,  0.0f, false },
        { SpkRole::Tfl,  45.0f, 45.0f, false },
        { SpkRole::Tfr, -45.0f, 45.0f, false },
        { SpkRole::Tsl,  90.0f, 45.0f, false },
        { SpkRole::Tsr, -90.0f, 45.0f, false },
        { SpkRole::Trl, 135.0f, 45.0f, false },
        { SpkRole::Trr,-135.0f, 45.0f, false }
    };
    L.count = (int) (sizeof (defs) / sizeof (defs[0]));
    for (int i = 0; i < L.count; ++i)
        L.spk[i] = defs[i];
    finalizeLayout (L);
    return L;
}

/** ITU 9.1.6 bed + height, matching JUCE create9point1point6ITU() types.
    Same 16-slot role order as Atmos so fillFdnDecode916 stays shared:
    L R C LFE Lss Rss Lsr Rsr Lw Rw Tfl Tfr Tsl Tsr Trl Trr.
    ITU has leftSurround / leftCentre instead of rear / wide — host map falls back. */
inline SpeakerLayout makeItu916() noexcept
{
    SpeakerLayout L;
    L.kind = ImmersiveLayout::itu916;
    const SpeakerDef defs[] = {
        { SpkRole::L,    30.0f,  0.0f, false },
        { SpkRole::R,   -30.0f,  0.0f, false },
        { SpkRole::C,     0.0f,  0.0f, false },
        { SpkRole::LFE,   0.0f,  0.0f, true  },
        { SpkRole::Lss,  90.0f,  0.0f, false },
        { SpkRole::Rss, -90.0f,  0.0f, false },
        { SpkRole::Lsr, 110.0f,  0.0f, false }, // ITU leftSurround (not Atmos rear)
        { SpkRole::Rsr,-110.0f,  0.0f, false },
        { SpkRole::Lw,   15.0f,  0.0f, false }, // ITU leftCentre
        { SpkRole::Rw,  -15.0f,  0.0f, false },
        { SpkRole::Tfl,  45.0f, 45.0f, false },
        { SpkRole::Tfr, -45.0f, 45.0f, false },
        { SpkRole::Tsl,  90.0f, 45.0f, false },
        { SpkRole::Tsr, -90.0f, 45.0f, false },
        { SpkRole::Trl, 135.0f, 45.0f, false },
        { SpkRole::Trr,-135.0f, 45.0f, false }
    };
    L.count = (int) (sizeof (defs) / sizeof (defs[0]));
    for (int i = 0; i < L.count; ++i)
        L.spk[i] = defs[i];
    finalizeLayout (L);
    return L;
}

/** Auro-3D 13.1: 7.1 bed + HL/HR/HLs/HRs/HC + VOG. Height layer at 30°, VOG at 90°. */
inline SpeakerLayout makeAuro131() noexcept
{
    SpeakerLayout L;
    L.kind = ImmersiveLayout::auro131;
    const SpeakerDef defs[] = {
        { SpkRole::L,    30.0f,  0.0f, false },
        { SpkRole::R,   -30.0f,  0.0f, false },
        { SpkRole::C,     0.0f,  0.0f, false },
        { SpkRole::LFE,   0.0f,  0.0f, true  },
        { SpkRole::Lss, 110.0f,  0.0f, false },
        { SpkRole::Rss,-110.0f,  0.0f, false },
        { SpkRole::Lsr, 135.0f,  0.0f, false },
        { SpkRole::Rsr,-135.0f,  0.0f, false },
        { SpkRole::Tfl,  30.0f, 30.0f, false },
        { SpkRole::Tfr, -30.0f, 30.0f, false },
        { SpkRole::Trl, 130.0f, 30.0f, false },
        { SpkRole::Trr,-130.0f, 30.0f, false },
        { SpkRole::Hc,    0.0f, 30.0f, false },
        { SpkRole::Vog,   0.0f, 90.0f, false }
    };
    L.count = (int) (sizeof (defs) / sizeof (defs[0]));
    for (int i = 0; i < L.count; ++i)
        L.spk[i] = defs[i];
    finalizeLayout (L);
    return L;
}

inline SpeakerLayout layoutFor (ImmersiveLayout kind) noexcept
{
    switch (kind)
    {
        case ImmersiveLayout::atmos916: return makeAtmos916();
        case ImmersiveLayout::itu916:   return makeItu916();
        case ImmersiveLayout::auro131:  return makeAuro131();
        case ImmersiveLayout::foa:
        case ImmersiveLayout::hoa2:
        case ImmersiveLayout::hoa3:
        case ImmersiveLayout::stereo:
        default:                       return {};
    }
}

/** Room (+X right, +Y back, +Z up) → Ambisonic ACN/SN3D (X front, Y left, Z up).
    `wyxz` is W, Y, Z, X to match JUCE `ambisonic(1)` channel order. */
inline void encodeFoaAcnSn3d (float dx, float dy, float dz, float wyxz[4]) noexcept
{
    wyxz[0] = 1.0f;
    wyxz[1] = wyxz[2] = wyxz[3] = 0.0f;
    const float n = std::sqrt (dx * dx + dy * dy + dz * dz);
    if (n < 1.0e-8f)
        return;
    dx /= n;
    dy /= n;
    dz /= n;
    const float ax = -dy; // front
    const float ay = -dx; // left
    const float az =  dz;
    wyxz[0] = 1.0f;
    wyxz[1] = ay;
    wyxz[2] = az;
    wyxz[3] = ax;
}

/** ACN / SN3D up to 3rd order. Channel count = (order+1)². Room axes as encodeFoa. */
inline void encodeHoaAcnSn3d (int order, float dx, float dy, float dz, float* out) noexcept
{
    const int nCh = order <= 0 ? 1 : (order > 3 ? 16 : (order + 1) * (order + 1));
    for (int i = 0; i < nCh; ++i)
        out[i] = 0.0f;
    out[0] = 1.0f;
    if (order < 1)
        return;

    const float n = std::sqrt (dx * dx + dy * dy + dz * dz);
    if (n < 1.0e-8f)
        return;
    dx /= n;
    dy /= n;
    dz /= n;
    const float x = -dy; // front
    const float y = -dx; // left
    const float z =  dz;
    out[1] = y;
    out[2] = z;
    out[3] = x;
    if (order < 2)
        return;

    const float x2 = x * x, y2 = y * y, z2 = z * z;
    const float s3 = std::sqrt (3.0f);
    out[4] = s3 * x * y;
    out[5] = s3 * y * z;
    out[6] = 0.5f * (3.0f * z2 - 1.0f);
    out[7] = s3 * x * z;
    out[8] = 0.5f * s3 * (x2 - y2);
    if (order < 3)
        return;

    const float s38 = std::sqrt (3.0f / 8.0f);
    const float s58 = std::sqrt (5.0f / 8.0f);
    const float s15 = std::sqrt (15.0f);
    const float s154 = 0.5f * s15;
    out[9]  = s58 * y * (3.0f * x2 - y2);
    out[10] = s15 * x * y * z;
    out[11] = s38 * y * (5.0f * z2 - 1.0f);
    out[12] = 0.5f * z * (5.0f * z2 - 3.0f);
    out[13] = s38 * x * (5.0f * z2 - 1.0f);
    out[14] = s154 * z * (x2 - y2);
    out[15] = s58 * x * (x2 - 3.0f * y2);
}

/** Shared virtual-source sphere for Scheme I MIMO (encode + decode). */
inline constexpr float kFdnSphereAzEl[16][2] = {
    {   0.0f,  0.0f }, {  45.0f,  0.0f }, {  90.0f,  0.0f }, { 135.0f,  0.0f },
    { 180.0f,  0.0f }, { -135.0f, 0.0f }, { -90.0f,  0.0f }, { -45.0f,  0.0f },
    {  30.0f, 35.0f }, { -30.0f, 35.0f }, { 150.0f, 35.0f }, { -150.0f, 35.0f },
    {   0.0f,-25.0f }, { 180.0f,-25.0f }, {  90.0f, 55.0f }, { -90.0f, 55.0f }
};

/** HOA → 16 FDN lines (row-major: ACN * 16). Raw SN3D; W=1 broadcasts like mono. */
inline void fillFdnEncodeHoa (int order, float* w) noexcept
{
    constexpr int N = 16;
    const int C = order <= 1 ? 4 : (order == 2 ? 9 : 16);
    for (int i = 0; i < C * N; ++i)
        w[i] = 0.0f;
    for (int line = 0; line < N; ++line)
    {
        float rx, ry, rz;
        azElToRoomDir (kFdnSphereAzEl[line][0], kFdnSphereAzEl[line][1], rx, ry, rz);
        float hoa[16];
        encodeHoaAcnSn3d (order, rx, ry, rz, hoa);
        for (int ch = 0; ch < C; ++ch)
            w[ch * N + line] = hoa[ch];
    }
}

/** 16 FDN lines → HOA (row-major: ACN * 16). FOA decode stays fillFdnDecodeFoa. */
inline void fillFdnDecodeHoa (int order, float* w) noexcept
{
    constexpr int N = 16;
    const int C = order <= 1 ? 4 : (order == 2 ? 9 : 16);
    for (int i = 0; i < C * N; ++i)
        w[i] = 0.0f;

    for (int line = 0; line < N; ++line)
    {
        float rx, ry, rz;
        azElToRoomDir (kFdnSphereAzEl[line][0], kFdnSphereAzEl[line][1], rx, ry, rz);
        float hoa[16];
        encodeHoaAcnSn3d (order, rx, ry, rz, hoa);
        for (int ch = 0; ch < C; ++ch)
            w[ch * N + line] += hoa[ch];
    }

    for (int ch = 0; ch < C; ++ch)
    {
        float e = 0.0f;
        for (int line = 0; line < N; ++line)
            e += w[ch * N + line] * w[ch * N + line];
        const float target = (ch == 0) ? 0.28f
                           : (ch < 4)  ? 0.16f
                           : (ch < 9)  ? 0.10f
                           :             0.070f;
        const float s = (e > 1.0e-12f) ? target / std::sqrt (e) : 0.0f;
        for (int line = 0; line < N; ++line)
            w[ch * N + line] *= s;
    }
}

/** 16 FDN lines → FOA (row-major: ACN * 16). Each line is a virtual source on a sphere. */
inline void fillFdnDecodeFoa (float* w /* 4 * 16 */) noexcept
{
    constexpr int N = 16;
    constexpr int C = kFoaChannels;
    for (int i = 0; i < C * N; ++i)
        w[i] = 0.0f;

    for (int line = 0; line < N; ++line)
    {
        float rx, ry, rz;
        azElToRoomDir (kFdnSphereAzEl[line][0], kFdnSphereAzEl[line][1], rx, ry, rz);
        float foa[4];
        encodeFoaAcnSn3d (rx, ry, rz, foa);
        for (int ch = 0; ch < C; ++ch)
            w[ch * N + line] += foa[ch];
    }

    const float target[C] = { 0.28f, 0.16f, 0.16f, 0.16f }; // W, Y, Z, X
    for (int ch = 0; ch < C; ++ch)
    {
        float e = 0.0f;
        for (int line = 0; line < N; ++line)
            e += w[ch * N + line] * w[ch * N + line];
        const float s = (e > 1.0e-12f) ? target[ch] / std::sqrt (e) : 0.0f;
        for (int line = 0; line < N; ++line)
            w[ch * N + line] *= s;
    }
}

/** 4-loudspeaker amplitude pan. LFE is never selected. Energy ∑w² ≈ 1. */
inline void panToSpeakers (const SpeakerLayout& L, float dx, float dy, float dz,
                           uint8_t idx[4], float w[4]) noexcept
{
    idx[0] = idx[1] = idx[2] = idx[3] = 0;
    w[0] = w[1] = w[2] = w[3] = 0.0f;

    const float n = std::sqrt (dx * dx + dy * dy + dz * dz);
    if (n < 1.0e-8f || L.count <= 0)
        return;
    dx /= n;
    dy /= n;
    dz /= n;

    float score[kMaxSpeakers] {};
    int   order[kMaxSpeakers] {};
    int   nCand = 0;
    for (int i = 0; i < L.count; ++i)
    {
        if (L.spk[i].isLfe)
            continue;
        const float s = dx * L.dirX[i] + dy * L.dirY[i] + dz * L.dirZ[i];
        score[nCand] = s > 0.0f ? s : 0.0f;
        order[nCand] = i;
        ++nCand;
    }

    for (int a = 0; a < nCand; ++a)
        for (int b = a + 1; b < nCand; ++b)
            if (score[b] > score[a])
            {
                const float ts = score[a]; score[a] = score[b]; score[b] = ts;
                const int ti = order[a]; order[a] = order[b]; order[b] = ti;
            }

    const int k = nCand < 4 ? nCand : 4;
    float e = 0.0f;
    for (int i = 0; i < k; ++i)
    {
        idx[i] = (uint8_t) order[i];
        const float g = score[i] * score[i];
        w[i] = g;
        e += g * g;
    }
    if (e < 1.0e-12f)
    {
        // Front-centre fallback so a tap never disappears.
        for (int i = 0; i < L.count; ++i)
        {
            if (L.spk[i].role == SpkRole::C)
            {
                idx[0] = (uint8_t) i;
                w[0] = 1.0f;
                return;
            }
        }
        idx[0] = 0;
        w[0] = 1.0f;
        return;
    }
    const float inv = 1.0f / std::sqrt (e);
    for (int i = 0; i < k; ++i)
        w[i] *= inv;
}

/** FDN line → 9.1.6 speaker decode (row-major: speaker * kLines). Stereo unused. */
inline void fillFdnDecode916 (float* w /* count * 16 */) noexcept
{
    constexpr int N = 16;
    for (int i = 0; i < N * N; ++i)
        w[i] = 0.0f;

    // Skip LFE (index 3). Extra line folds into centre.
    const int dest[N] = { 0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 2 };
    for (int line = 0; line < N; ++line)
    {
        const int d = dest[line];
        w[d * N + line] += 0.22f;
        const int neigh = dest[(line + 5) % N];
        if (neigh != 3)
            w[neigh * N + line] += 0.07f;
        // Heights get a little of the longer lines (8–15).
        if (line >= 8)
        {
            w[10 * N + line] += 0.04f;
            w[11 * N + line] += 0.04f;
        }
        w[3 * N + line] += 0.035f; // LFE: quiet, no extra filter
    }

    for (int ch = 0; ch < N; ++ch)
    {
        float e = 0.0f;
        for (int line = 0; line < N; ++line)
            e += w[ch * N + line] * w[ch * N + line];
        const float target = (ch == 3) ? 0.08f : 0.22f;
        const float s = (e > 1.0e-12f) ? target / std::sqrt (e) : 0.0f;
        for (int line = 0; line < N; ++line)
            w[ch * N + line] *= s;
    }
}

/** FDN line → Auro 13.1 (14 speakers, row-major: speaker * 16). Stereo unused. */
inline void fillFdnDecodeAuro131 (float* w /* 14 * 16 */) noexcept
{
    constexpr int N = 16;
    constexpr int S = 14;
    constexpr int kLfe = 3;
    for (int i = 0; i < S * N; ++i)
        w[i] = 0.0f;

    const int dest[N] = { 0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 2, 8, 9 };
    for (int line = 0; line < N; ++line)
    {
        const int d = dest[line];
        w[d * N + line] += 0.22f;
        const int neigh = dest[(line + 5) % N];
        if (neigh != kLfe)
            w[neigh * N + line] += 0.07f;
        if (line >= 8)
        {
            w[8 * N + line] += 0.035f;  // HL
            w[9 * N + line] += 0.035f;  // HR
            w[12 * N + line] += 0.03f;  // HC
            w[13 * N + line] += 0.025f; // VOG
        }
        w[kLfe * N + line] += 0.035f;
    }

    for (int ch = 0; ch < S; ++ch)
    {
        float e = 0.0f;
        for (int line = 0; line < N; ++line)
            e += w[ch * N + line] * w[ch * N + line];
        const float target = (ch == kLfe) ? 0.08f : 0.22f;
        const float s = (e > 1.0e-12f) ? target / std::sqrt (e) : 0.0f;
        for (int line = 0; line < N; ++line)
            w[ch * N + line] *= s;
    }
}

/** Host HOA (ACN/SN3D) → stereo. W+X mid, Y side. Z discarded. Not a main-bus write. */
inline void hoaDownmixStereo (int order, const float* hoa, float& L, float& R) noexcept
{
    L = R = 0.0f;
    if (hoa == nullptr)
        return;
    const float w = hoa[0];
    const float y = order >= 1 ? hoa[1] : 0.0f;
    const float x = order >= 1 ? hoa[3] : 0.0f;
    const float mid = 0.70710678f * w + 0.35f * x;
    const float side = 0.50f * y;
    L = mid + side;
    R = mid - side;
}

/** Optional binaural monitor (default OFF). ILD from Y. Not convolution; not the main bus. */
inline void hoaBinauralMonitor (int order, const float* hoa, float& L, float& R) noexcept
{
    hoaDownmixStereo (order, hoa, L, R);
    if (order < 1 || hoa == nullptr)
        return;
    const float ild = clampf (1.0f + 0.35f * hoa[1], 0.65f, 1.35f);
    L *= ild;
    R *= (2.0f - ild);
}

inline float downmixWeight (SpkRole role) noexcept
{
    switch (role)
    {
        case SpkRole::L:
        case SpkRole::R:   return 0.707f;
        case SpkRole::C:   return 1.00f;
        case SpkRole::LFE: return 0.00f;
        case SpkRole::Lw:
        case SpkRole::Rw:  return 0.60f;
        case SpkRole::Tfl:
        case SpkRole::Tfr:
        case SpkRole::Tsl:
        case SpkRole::Tsr:
        case SpkRole::Trl:
        case SpkRole::Trr:
        case SpkRole::Hc:  return 0.40f;
        case SpkRole::Vog: return 0.35f;
        default:           return 0.50f; // surrounds
    }
}

} // namespace fr
