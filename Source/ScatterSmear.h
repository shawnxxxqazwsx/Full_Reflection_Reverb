#pragma once

#include "DspCommon.h"

#include <array>
#include <cmath>

namespace fr {

/** Short nested-allpass smear for D′ diffuse → FDN (Ewert 2025 / RAZR).
    4 stages, ~0.4–2 ms. Temporally smears E_diff only. Audio-thread state
    is not cleared on geometry publish (no click when s changes). s=0 silence. */
class ScatterSmear
{
public:
    static constexpr int kStages = 4;
    static constexpr int kMaxDelay = 256;

    void prepare (double sampleRate) noexcept
    {
        const float fs = (float) std::max (22050.0, sampleRate);
        // Prime-ish lengths so the cascade does not ring as one delay.
        constexpr float kMs[kStages] = { 0.40f, 0.71f, 1.15f, 1.85f };
        for (int i = 0; i < kStages; ++i)
        {
            int d = (int) std::lround (kMs[i] * 0.001f * fs);
            delay_[i] = clampi (d, 3, kMaxDelay - 2);
            g_[i] = 0.52f + 0.06f * (float) i;
            w_[i] = 0;
            bufL_[i].fill (0.0f);
            bufR_[i].fill (0.0f);
        }
        wet_ = 0.0f;
    }

    void reset() noexcept
    {
        for (int i = 0; i < kStages; ++i)
        {
            bufL_[i].fill (0.0f);
            bufR_[i].fill (0.0f);
            w_[i] = 0;
        }
        wet_ = 0.0f;
    }

    /** Offline / first block: skip the 8 ms wet ramp (live path keeps the pole). */
    void snapWet (float w) noexcept { wet_ = clampf (w, 0.0f, 1.0f); }

    /** In-place stereo. One-pole wet (≈8 ms @ 48 k) so s jumps do not click. */
    void process (float* L, float* R, int n, float targetWet = 1.0f) noexcept
    {
        if (L == nullptr || n <= 0)
            return;
        const float dest = clampf (targetWet, 0.0f, 1.0f);
        const float coeff = 0.008f; // ~8 ms to settle, no zipper
        for (int i = 0; i < n; ++i)
        {
            wet_ += coeff * (dest - wet_);
            const float xL = L[i];
            const float xR = (R != nullptr) ? R[i] : xL;
            const float yL = cascade (bufL_, xL);
            const float yR = cascade (bufR_, xR);
            L[i] = yL * wet_;
            if (R != nullptr)
                R[i] = yR * wet_;
        }
    }

private:
    float cascade (std::array<std::array<float, kMaxDelay>, kStages>& buf, float x) noexcept
    {
        for (int s = 0; s < kStages; ++s)
        {
            const int d = delay_[s];
            const int r = w_[s] - d;
            const int ri = r < 0 ? r + kMaxDelay : r;
            const float xd = buf[s][(size_t) ri];
            const float g = g_[s];
            const float y = -g * x + xd;
            buf[s][(size_t) w_[s]] = x + g * y;
            w_[s] = w_[s] + 1;
            if (w_[s] >= kMaxDelay)
                w_[s] = 0;
            x = y;
        }
        return x;
    }

    std::array<std::array<float, kMaxDelay>, kStages> bufL_ {};
    std::array<std::array<float, kMaxDelay>, kStages> bufR_ {};
    std::array<int, kStages> delay_ {{ 19, 34, 55, 89 }};
    std::array<float, kStages> g_ {{ 0.52f, 0.58f, 0.64f, 0.70f }};
    std::array<int, kStages> w_ {};
    float wet_ = 0.0f;
};

/** Wall vs ceiling two-tier s. s=0 stays 0. Ceiling/floor arrivals scatter more. */
inline float scatterForArrival (float scatter, float dirZ) noexcept
{
    if (scatter <= 1.0e-8f)
        return 0.0f;
    const float sWall = scatterMean (scatter);
    const float sCeil = scatterMean (clampf (scatter * 1.20f, 0.0f, 1.0f));
    const float elev = dirZ * dirZ;
    return sWall + (sCeil - sWall) * elev;
}

inline float ampFromEnergyFrac (float frac) noexcept
{
    frac = clampf (frac, 0.0f, 1.0f);
    return frac <= 0.0f ? 0.0f : std::sqrt (frac);
}

/** Ewert 2025 / RAZR: power-complementary IS split |Hσ|²+|Hδ|²=1.
    Broadband collapse of the complementary shelves: E_spec=(1−s)·E, E_diff=s·E.
    Last-order remaining spec is routed to the FDN with kLastOrderLeak (energy),
    not a second amplitude×s mix (that punched a hole). s=0 is identity. */
struct PowerComplementSplit
{
    float specL = 0.0f, specR = 0.0f;
    float diffL = 0.0f, diffR = 0.0f;
    float lateL = 0.0f, lateR = 0.0f;
};

inline float splitEnergy (const PowerComplementSplit& o) noexcept
{
    return o.specL * o.specL + o.specR * o.specR
         + o.diffL * o.diffL + o.diffR * o.diffR
         + o.lateL * o.lateL + o.lateR * o.lateR;
}

inline PowerComplementSplit powerComplementSplit (float gL, float gR, float sTap,
                                                  bool lastOrderToFdn) noexcept
{
    sTap = clampf (sTap, 0.0f, 1.0f);
    const float specA = ampFromEnergyFrac (1.0f - sTap);
    const float diffA = ampFromEnergyFrac (sTap);
    PowerComplementSplit o;
    o.diffL = gL * diffA;
    o.diffR = gR * diffA;
    if (lastOrderToFdn && sTap > 1.0e-8f)
    {
        const float leakA = ampFromEnergyFrac (kLastOrderLeak);
        const float keepA = ampFromEnergyFrac (1.0f - kLastOrderLeak);
        o.specL = gL * specA * keepA;
        o.specR = gR * specA * keepA;
        o.lateL = gL * specA * leakA;
        o.lateR = gR * specA * leakA;
    }
    else
    {
        o.specL = gL * specA;
        o.specR = gR * specA;
    }
    return o;
}

} // namespace fr
