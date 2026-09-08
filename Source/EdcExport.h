#pragma once

#include "DspCommon.h"
#include "FdnReverb.h"
#include "ImageSourceEngine.h"
#include "ScatterSmear.h"

#include <vector>

namespace fr {

/** Broadband Schroeder EDC: EDC[i] = Σ_{k=i}^{N-1} (L²+R²). */
inline void schroederEdc (const float* L, const float* R, int n, float* edc) noexcept
{
    double acc = 0.0;
    for (int i = n - 1; i >= 0; --i)
    {
        acc += (double) L[i] * L[i] + (double) R[i] * R[i];
        edc[i] = (float) acc;
    }
}

/** Max |local dB hop − median hop| on EDC[i0, i1). Near 0 = no step. */
inline float edcStepMetric (const float* edc, int i0, int i1, int hop) noexcept
{
    if (edc == nullptr || hop < 1 || i1 - i0 < hop * 4)
        return 0.0f;

    float slopes[512];
    int nS = 0;
    for (int i = i0; i + hop < i1 && nS < 512; i += hop)
    {
        const float a = std::max (edc[i], 1.0e-20f);
        const float b = std::max (edc[i + hop], 1.0e-20f);
        slopes[nS++] = 10.0f * std::log10 (b / a);
    }
    if (nS < 4)
        return 0.0f;

    float tmp[512];
    for (int i = 0; i < nS; ++i)
        tmp[i] = slopes[i];
    for (int i = 1; i < nS; ++i)
    {
        const float v = tmp[i];
        int j = i;
        while (j > 0 && tmp[j - 1] > v)
        {
            tmp[j] = tmp[j - 1];
            --j;
        }
        tmp[j] = v;
    }
    const float med = tmp[nS / 2];
    float maxDev = 0.0f;
    for (int i = 0; i < nS; ++i)
        maxDev = std::max (maxDev, std::abs (slopes[i] - med));
    return maxDev;
}

struct ParallelRender
{
    std::vector<float> erL, erR;
    std::vector<float> fdnL, fdnR;
    std::vector<float> fullL, fullR;
};

/** ER-only + FDN-only (post-fade send) + Full mix. Audio-thread-style: publish then process. */
inline void renderErFdnFull (const IsmBuildResult& early, const FdnConfig& fc,
                             float injectScale, int n, ParallelRender& out)
{
    out.erL.assign ((size_t) n, 0.0f);
    out.erR.assign ((size_t) n, 0.0f);
    out.fdnL.assign ((size_t) n, 0.0f);
    out.fdnR.assign ((size_t) n, 0.0f);
    out.fullL.assign ((size_t) n, 0.0f);
    out.fullR.assign ((size_t) n, 0.0f);

    std::vector<float> in ((size_t) n, 0.0f), send ((size_t) n, 0.0f);
    in[0] = 1.0f;

    ImageSourceEngine ism;
    ism.prepare ((double) fc.sampleRate, 1.80f);
    ism.publish (early);

    std::vector<float> dL ((size_t) n, 0.0f), dR ((size_t) n, 0.0f);
    std::vector<float> lastL ((size_t) n, 0.0f), lastR ((size_t) n, 0.0f);
    ism.process (in.data(), out.erL.data(), out.erR.data(),
                 dL.data(), dR.data(), lastL.data(), lastR.data(), n);

    ScatterSmear smear;
    smear.prepare ((double) fc.sampleRate);
    const float wetS = early.scatteredEnergy > 1.0e-10f ? 1.0f : 0.0f;
    smear.snapWet (wetS);
    smear.process (dL.data(), dR.data(), n, wetS);

    FdnReverb fdn;
    fdn.prepare ((double) fc.sampleRate);
    fdn.setConfig (fc);
    for (int i = 0; i < n; ++i)
        send[(size_t) i] = in[(size_t) i]
                         + injectScale * 0.5f
                         * (out.erL[(size_t) i] + out.erR[(size_t) i]
                            + dL[(size_t) i] + dR[(size_t) i]
                            + lastL[(size_t) i] + lastR[(size_t) i]);
    fdn.process (send.data(), out.fdnL.data(), out.fdnR.data(), n);

    constexpr float mix = 0.42f;
    for (int i = 0; i < n; ++i)
    {
        out.fullL[(size_t) i] = (1.0f - mix) * out.erL[(size_t) i] + mix * out.fdnL[(size_t) i];
        out.fullR[(size_t) i] = (1.0f - mix) * out.erR[(size_t) i] + mix * out.fdnR[(size_t) i];
    }
}

/** FDN-only with a chosen onset (pre-fade: handoff=0; post-fade: fade0). */
inline void renderFdnOnly (const IsmBuildResult& early, FdnConfig fc, float injectScale,
                           float handoffSeconds, int n, float* outL, float* outR)
{
    fc.handoffSeconds = handoffSeconds;
    ParallelRender r;
    renderErFdnFull (early, fc, injectScale, n, r);
    for (int i = 0; i < n; ++i)
    {
        outL[i] = r.fdnL[(size_t) i];
        outR[i] = r.fdnR[(size_t) i];
    }
}

} // namespace fr
