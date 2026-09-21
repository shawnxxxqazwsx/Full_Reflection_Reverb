#pragma once

#include "DspCommon.h"

#include <array>
#include <cmath>

namespace fr {

/** Short nested-allpass smear for D′ diffuse → FDN (RAZR / Ewert-like).
    4 stages, ~0.4–2 ms. Bounded CPU. Audio-thread state is not cleared on
    geometry publish (no click when s changes). s=0 feeds silence. */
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

/** Stereo ER blur for the listening bus only. Different L/R allpass
    lengths so a specular ITD does not stay a point image. Amount is
    one-pole smoothed (~7 ms) so scatter moves do not click.
    Does not run on the FDN inject (that sum is taken first). */
class ErWetBlur
{
public:
    static constexpr int kStages = 3;
    static constexpr int kMaxDelay = 1024;

    void prepare (double sampleRate) noexcept
    {
        const float fs = (float) std::max (22050.0, sampleRate);
        constexpr float kMsL[kStages] = { 1.37f, 2.91f, 6.40f };
        constexpr float kMsR[kStages] = { 2.23f, 4.61f, 9.10f };
        for (int i = 0; i < kStages; ++i)
        {
            delayL_[i] = clampi ((int) std::lround (kMsL[i] * 0.001f * fs), 3, kMaxDelay - 2);
            delayR_[i] = clampi ((int) std::lround (kMsR[i] * 0.001f * fs), 3, kMaxDelay - 2);
            g_[i] = 0.36f + 0.06f * (float) i;
            wL_[i] = 0;
            wR_[i] = 0;
            bufL_[i].fill (0.0f);
            bufR_[i].fill (0.0f);
        }
        amt_ = 0.0f;
    }

    void reset() noexcept
    {
        for (int i = 0; i < kStages; ++i)
        {
            bufL_[i].fill (0.0f);
            bufR_[i].fill (0.0f);
            wL_[i] = 0;
            wR_[i] = 0;
        }
        amt_ = 0.0f;
    }

    void process (float* L, float* R, int n, float amount) noexcept
    {
        if (L == nullptr || R == nullptr || n <= 0)
            return;
        const float dest = clampf (amount, 0.0f, 1.0f);
        const float coeff = 0.012f;
        for (int i = 0; i < n; ++i)
        {
            amt_ += coeff * (dest - amt_);
            const float xL = L[i];
            const float xR = R[i];
            const float yL = cascade (bufL_, delayL_, wL_, xL);
            const float yR = cascade (bufR_, delayR_, wR_, xR);
            L[i] = xL + amt_ * (yL - xL);
            R[i] = xR + amt_ * (yR - xR);
        }
    }

private:
    float cascade (std::array<std::array<float, kMaxDelay>, kStages>& buf,
                   const std::array<int, kStages>& delay,
                   std::array<int, kStages>& w,
                   float x) noexcept
    {
        for (int s = 0; s < kStages; ++s)
        {
            const int d = delay[(size_t) s];
            const int r = w[(size_t) s] - d;
            const int ri = r < 0 ? r + kMaxDelay : r;
            const float xd = buf[(size_t) s][(size_t) ri];
            const float g = g_[(size_t) s];
            const float y = -g * x + xd;
            buf[(size_t) s][(size_t) w[(size_t) s]] = x + g * y;
            int nw = w[(size_t) s] + 1;
            if (nw >= kMaxDelay)
                nw = 0;
            w[(size_t) s] = nw;
            x = y;
        }
        return x;
    }

    std::array<std::array<float, kMaxDelay>, kStages> bufL_ {};
    std::array<std::array<float, kMaxDelay>, kStages> bufR_ {};
    std::array<int, kStages> delayL_ {{ 66, 140, 307 }};
    std::array<int, kStages> delayR_ {{ 107, 221, 437 }};
    std::array<float, kStages> g_ {{ 0.36f, 0.42f, 0.48f }};
    std::array<int, kStages> wL_ {};
    std::array<int, kStages> wR_ {};
    float amt_ = 0.0f;
};

/** Stereo late L/R allpasses. Different lengths so a centred tank
    does not stay a point image. Mix 0.60 (0.63 sat on the 0.20 floor at
    correlation 0.202; 0.72 fell to 0.069). Speaker beds use BedLateDiffuser;
    HOA / FOA do not. */
class LateChannelDiffuser
{
public:
    static constexpr int kStages = 3;
    static constexpr int kMaxDelay = 4096;

    void prepare (double sampleRate) noexcept
    {
        const float fs = (float) std::max (22050.0, sampleRate);
        constexpr float kMsL[kStages] = { 7.1f, 13.4f, 23.0f };
        constexpr float kMsR[kStages] = { 9.4f, 17.8f, 29.0f };
        constexpr float kG[kStages] = { 0.48f, 0.58f, 0.68f };
        for (int i = 0; i < kStages; ++i)
        {
            delayL_[(size_t) i] = clampi ((int) std::lround (kMsL[i] * 0.001f * fs), 4, kMaxDelay - 2);
            delayR_[(size_t) i] = clampi ((int) std::lround (kMsR[i] * 0.001f * fs), 4, kMaxDelay - 2);
            g_[(size_t) i] = kG[i];
            wL_[(size_t) i] = 0;
            wR_[(size_t) i] = 0;
            bufL_[(size_t) i].fill (0.0f);
            bufR_[(size_t) i].fill (0.0f);
        }
    }

    void reset() noexcept
    {
        for (int i = 0; i < kStages; ++i)
        {
            bufL_[(size_t) i].fill (0.0f);
            bufR_[(size_t) i].fill (0.0f);
            wL_[(size_t) i] = 0;
            wR_[(size_t) i] = 0;
        }
    }

    void process (float* L, float* R, int n) noexcept
    {
        if (L == nullptr || R == nullptr || n <= 0)
            return;
        constexpr float amt = 0.60f;
        for (int i = 0; i < n; ++i)
        {
            const float yL = cascade (bufL_, delayL_, wL_, L[i]);
            const float yR = cascade (bufR_, delayR_, wR_, R[i]);
            L[i] += amt * (yL - L[i]);
            R[i] += amt * (yR - R[i]);
        }
    }

private:
    float cascade (std::array<std::array<float, kMaxDelay>, kStages>& buf,
                   const std::array<int, kStages>& delay,
                   std::array<int, kStages>& w,
                   float x) noexcept
    {
        for (int s = 0; s < kStages; ++s)
        {
            const int d = delay[(size_t) s];
            const int r = w[(size_t) s] - d;
            const int ri = r < 0 ? r + kMaxDelay : r;
            const float xd = buf[(size_t) s][(size_t) ri];
            const float g = g_[(size_t) s];
            const float y = -g * x + xd;
            buf[(size_t) s][(size_t) w[(size_t) s]] = x + g * y;
            int nw = w[(size_t) s] + 1;
            if (nw >= kMaxDelay)
                nw = 0;
            w[(size_t) s] = nw;
            x = y;
        }
        return x;
    }

    std::array<std::array<float, kMaxDelay>, kStages> bufL_ {};
    std::array<std::array<float, kMaxDelay>, kStages> bufR_ {};
    std::array<int, kStages> delayL_ {{ 341, 643, 1104 }};
    std::array<int, kStages> delayR_ {{ 451, 854, 1392 }};
    std::array<float, kStages> g_ {{ 0.48f, 0.58f, 0.68f }};
    std::array<int, kStages> wL_ {};
    std::array<int, kStages> wR_ {};
};

/** Speaker-bed late diffuser. One unitary Schroeder allpass per slot,
    each a different delay (about 3–12 ms), so a shared FDN height row
    does not stay one overhead image. |H|=1, so the row energy stays.
    LFE is copied through (index passed in). Ambisonic buses must not
    call this — ACN phase is the encoding. Stereo process() does not. */
class BedLateDiffuser
{
public:
    static constexpr int kCh = 18;
    static constexpr int kMaxDelay = 4096;

    void prepare (double sampleRate) noexcept
    {
        const float fs = (float) std::max (22050.0, sampleRate);
        constexpr float kMs[kCh] = {
            3.17f, 5.41f, 4.07f, 6.53f, 7.73f, 6.19f, 8.93f, 9.61f,
            4.79f, 10.37f, 5.89f, 11.21f, 6.83f, 8.11f, 3.71f, 12.07f,
            7.07f, 9.13f
        };
        for (int c = 0; c < kCh; ++c)
        {
            delay_[(size_t) c] = clampi ((int) std::lround (kMs[c] * 0.001f * fs), 4, kMaxDelay - 2);
            w_[(size_t) c] = 0;
            buf_[(size_t) c].fill (0.0f);
        }
    }

    void reset() noexcept
    {
        for (int c = 0; c < kCh; ++c)
        {
            buf_[(size_t) c].fill (0.0f);
            w_[(size_t) c] = 0;
        }
    }

    void process (float* const* ch, int nCh, int n, int lfeIndex) noexcept
    {
        if (ch == nullptr || n <= 0 || nCh <= 0)
            return;
        constexpr float g = 0.52f;
        const int use = nCh < kCh ? nCh : kCh;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < use; ++c)
            {
                if (c == lfeIndex || ch[c] == nullptr)
                    continue;
                const int d = delay_[(size_t) c];
                const int r = w_[(size_t) c] - d;
                const int ri = r < 0 ? r + kMaxDelay : r;
                const float x = ch[c][i];
                const float xd = buf_[(size_t) c][(size_t) ri];
                const float y = -g * x + xd;
                buf_[(size_t) c][(size_t) w_[(size_t) c]] = x + g * y;
                int nw = w_[(size_t) c] + 1;
                if (nw >= kMaxDelay)
                    nw = 0;
                w_[(size_t) c] = nw;
                ch[c][i] = y;
            }
        }
    }

private:
    std::array<std::array<float, kMaxDelay>, kCh> buf_ {};
    std::array<int, kCh> delay_ {};
    std::array<int, kCh> w_ {};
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

} // namespace fr
