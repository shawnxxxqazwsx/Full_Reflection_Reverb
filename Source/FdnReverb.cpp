#include "FdnReverb.h"

#include <cmath>

namespace fr {

namespace {

// Coprime-ish base lengths in samples at 48 kHz (~28–52 ms). Scaled with fs and room size.
// Incommensurate lengths; sum ≈ 1.00 s at 48 kHz (target 0.5–1.5 s for T60=2.5).
constexpr int kBase48k[FdnReverb::kLines] = {
    2203, 2293, 2417, 2519, 2609, 2693, 2777, 2879,
    2999, 3119, 3251, 3343, 3461, 3581, 3697, 3947
};

} // namespace

void FdnReverb::prepare (double sampleRate)
{
    cfg_.sampleRate = (float) sampleRate;

    // Worst-case line length (max room scale × 96 kHz) — allocated once, never in processBlock.
    const float maxFs = std::max ((float) sampleRate, 96000.0f);
    for (int i = 0; i < kLines; ++i)
    {
        const int cap = (int) std::ceil ((float) kBase48k[i] * (maxFs / 48000.0f) * 2.40f) + 32;
        allocated_[i] = std::max (64, cap);
        lines_[(size_t) i].assign ((size_t) allocated_[i], 0.0f);
    }

    const int predNeed = nextPowerOfTwo ((int) std::ceil (std::max (sampleRate, 96000.0) * 0.75) + 8);
    predelay_.assign ((size_t) predNeed, 0.0f);
    predMask_ = predNeed - 1;

    // Late stereo: shared Mid + mean-zero Side.
    // History: (i&1) decode made outR ≈ −outL (Side-only). The 0.25/0.095 pair
    // fixed that but left Pearson ~0.84 — too mono for a hall tail.
    // Subtract the all-ones component so Side cannot leak into Mid, then raise
    // Side so the tail has audible width without going L ≈ −R.
    // Target measured Pearson ~0.62–0.75; Mid energy still > 2× Side.
    constexpr float kMidW = 0.25f;
    constexpr float kSideW = 0.130f;
    float side[kLines];
    float sideSum = 0.0f;
    for (int i = 0; i < kLines; ++i)
    {
        const float s1 = ((i >> 1) & 1) ? -1.0f : 1.0f;
        const float s2 = ((i >> 2) & 1) ? -1.0f : 1.0f;
        const float s3 = ((i >> 3) & 1) ? -1.0f : 1.0f;
        side[i] = 0.62f * s1 + 0.27f * s2 + 0.11f * s3;
        sideSum += side[i];
    }
    const float sideMean = sideSum / (float) kLines;
    float sideE = 0.0f;
    for (int i = 0; i < kLines; ++i)
    {
        side[i] -= sideMean;
        sideE += side[i] * side[i];
    }
    const float invRms = 1.0f / std::sqrt (std::max (1.0e-12f, sideE / (float) kLines));
    for (int i = 0; i < kLines; ++i)
    {
        const float s = side[i] * invRms;
        outL_[(size_t) i] = kMidW + kSideW * s;
        outR_[(size_t) i] = kMidW - kSideW * s;
    }

    applyDelayLengths();
    reset();
    updateGains();
}

void FdnReverb::applyDelayLengths() noexcept
{
    const float fsScale = cfg_.sampleRate / 48000.0f;
    const float longScale = clampf (cfg_.roomMean / 4.333f, 0.65f, 2.40f);
    // Keep the shortest lines near ~45–55 ms so large halls can still join at 50–80 ms.
    const float shortScale = clampf (cfg_.roomMean / 4.333f, 0.65f, 1.15f);

    for (int i = 0; i < kLines; ++i)
    {
        const float roomScale = (i < 6) ? shortScale : longScale;
        int len = (int) std::lround ((float) kBase48k[i] * fsScale * roomScale);
        len = std::max (17, len);
        if (allocated_[i] > 0)
            len = std::min (len, allocated_[i]);
        length_[i] = len;
        if (write_[i] >= length_[i])
            write_[i] = 0;
    }
}

void FdnReverb::reset() noexcept
{
    for (int i = 0; i < kLines; ++i)
    {
        std::fill (lines_[(size_t) i].begin(), lines_[(size_t) i].end(), 0.0f);
        write_[(size_t) i] = 0;
        lpState_[(size_t) i] = 0.0f;
    }
    std::fill (predelay_.begin(), predelay_.end(), 0.0f);
    predWrite_ = 0;
}

void FdnReverb::setConfig (const FdnConfig& cfg) noexcept
{
    cfg_.rt60 = clampf (cfg.rt60, 0.15f, 12.0f);
    cfg_.hfDamping = clampf (cfg.hfDamping, 0.0f, 1.0f);
    cfg_.predelaySeconds = clampf (cfg.predelaySeconds, 0.0f, 0.20f);
    cfg_.handoffSeconds = clampf (cfg.handoffSeconds, 0.0f, 0.40f);
    cfg_.handoffGain = clampf (cfg.handoffGain, 0.0f, 1.5f);
    cfg_.roomMean = clampf (cfg.roomMean, 1.5f, 24.0f);
    // Lengths stay put here so RT60/HF/predelay can update on the audio thread.
    updateGains();
}

void FdnReverb::applyRoomScale (const FdnConfig& cfg) noexcept
{
    setConfig (cfg);

    const uint32_t live = publishedGen_.load (std::memory_order_acquire);
    int spins = 0;
    while (audioGen_.load (std::memory_order_acquire) != live && spins < 4000)
        ++spins;

    applyDelayLengths();
    reset();
    updateGains();
    publishedGen_.store (live + 1, std::memory_order_release);
}

void FdnReverb::updateGains() noexcept
{
    const float fs = std::max (1.0f, cfg_.sampleRate);
    const float t60 = std::max (0.15f, cfg_.rt60);

    for (int i = 0; i < kLines; ++i)
    {
        const float m = (float) length_[i];
        gain_[(size_t) i] = std::pow (10.0f, -3.0f * m / (t60 * fs));

        // Jot loop filter G(z) = g (1-a)/(1-a z^-1); a=0 leaves DC T60 intact.
        lp_[(size_t) i] = clampf (0.80f * cfg_.hfDamping, 0.0f, 0.92f);
    }

    inputScale_ = 0.50f * cfg_.handoffGain;
}

float FdnReverb::totalDelaySeconds() const noexcept
{
    int samples = 0;
    for (int i = 0; i < kLines; ++i)
        samples += length_[i];
    return (float) samples / std::max (1.0f, cfg_.sampleRate);
}

void FdnReverb::process (const float* in, float* outL, float* outR, int numSamples) noexcept
{
    if (in == nullptr || outL == nullptr || outR == nullptr || predelay_.empty())
        return;

    audioGen_.store (publishedGen_.load (std::memory_order_acquire), std::memory_order_release);

    const float fs = cfg_.sampleRate;
    // Align first late energy with the ISM join: onset = predelay + handoff,
    // minus the shortest FDN line (otherwise the tank adds ~28 ms and hollows the join).
    int minLen = length_[0];
    for (int i = 1; i < kLines; ++i)
        minLen = std::min (minLen, length_[i]);
    const float minLineSec = (float) std::max (1, minLen) / fs;
    const float targetOnset = cfg_.predelaySeconds + cfg_.handoffSeconds;
    const float predSec = clampf (targetOnset - minLineSec, 1.0f / fs, 0.70f);
    const float maxPred = (float) predMask_ - 4.0f;
    const float predDelay = clampf (predSec * fs, 1.0f, maxPred);
    const float inS = inputScale_;
    const float hadamardScale = 0.25f; // 1/sqrt(16) — unitary Hadamard

    float* pred = predelay_.data();
    int pw = predWrite_;

    for (int n = 0; n < numSamples; ++n)
    {
        pred[pw] = in[n];
        const float x = interpolateLagrange3 (pred, predMask_, (float) pw - predDelay) * inS;

        float z[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            auto& line = lines_[(size_t) i];
            const int len = length_[i];
            int rp = write_[i] - len;
            while (rp < 0)
                rp += len;
            const float s = line[(size_t) rp];
            const float a = lp_[i];
            z[i] = gain_[i] * (1.0f - a) * s + a * lpState_[i];
            lpState_[i] = z[i];
        }

        float accL = 0.0f;
        float accR = 0.0f;
        for (int i = 0; i < kLines; ++i)
        {
            accL += z[i] * outL_[i];
            accR += z[i] * outR_[i];
        }

        // In-place fast Walsh–Hadamard (unitary after 1/sqrt(N)).
        for (int len = 1; len < kLines; len <<= 1)
        {
            for (int i = 0; i < kLines; i += len << 1)
            {
                for (int j = 0; j < len; ++j)
                {
                    const float a = z[i + j];
                    const float b = z[i + j + len];
                    z[i + j] = a + b;
                    z[i + j + len] = a - b;
                }
            }
        }

        for (int i = 0; i < kLines; ++i)
        {
            auto& line = lines_[(size_t) i];
            const int len = length_[i];
            line[(size_t) write_[i]] = z[i] * hadamardScale + x;
            write_[i] = write_[i] + 1;
            if (write_[i] >= len)
                write_[i] = 0;
        }

        outL[n] = accL;
        outR[n] = accR;
        pw = (pw + 1) & predMask_;
    }

    predWrite_ = pw;
}

void FdnReverb::setSurroundDecode (const float* weights, int nOut) noexcept
{
    surroundCh_ = clampi (nOut, 0, 16);
    surroundW_.fill (0.0f);
    if (weights == nullptr || surroundCh_ <= 0)
        return;
    const int n = surroundCh_ * kLines;
    for (int i = 0; i < n; ++i)
        surroundW_[(size_t) i] = weights[i];
}

void FdnReverb::processSurround (const float* in, float* const* out, int nOut, int numSamples) noexcept
{
    if (in == nullptr || out == nullptr || nOut <= 0 || predelay_.empty())
        return;

    audioGen_.store (publishedGen_.load (std::memory_order_acquire), std::memory_order_release);

    const float fs = cfg_.sampleRate;
    int minLen = length_[0];
    for (int i = 1; i < kLines; ++i)
        minLen = std::min (minLen, length_[i]);
    const float minLineSec = (float) std::max (1, minLen) / fs;
    const float targetOnset = cfg_.predelaySeconds + cfg_.handoffSeconds;
    const float predSec = clampf (targetOnset - minLineSec, 1.0f / fs, 0.70f);
    const float maxPred = (float) predMask_ - 4.0f;
    const float predDelay = clampf (predSec * fs, 1.0f, maxPred);
    const float inS = inputScale_;
    const float hadamardScale = 0.25f;
    const int chUse = clampi (nOut, 1, 16);

    float* pred = predelay_.data();
    int pw = predWrite_;

    for (int n = 0; n < numSamples; ++n)
    {
        pred[pw] = in[n];
        const float x = interpolateLagrange3 (pred, predMask_, (float) pw - predDelay) * inS;

        float z[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            auto& line = lines_[(size_t) i];
            const int len = length_[i];
            int rp = write_[i] - len;
            while (rp < 0)
                rp += len;
            const float s = line[(size_t) rp];
            const float a = lp_[i];
            z[i] = gain_[i] * (1.0f - a) * s + a * lpState_[i];
            lpState_[i] = z[i];
        }

        float acc[16] {};
        if (surroundCh_ > 0)
        {
            const int rows = surroundCh_ < chUse ? surroundCh_ : chUse;
            for (int c = 0; c < rows; ++c)
                for (int i = 0; i < kLines; ++i)
                    acc[c] += z[i] * surroundW_[(size_t) (c * kLines + i)];
        }
        else
        {
            // Fallback: existing stereo decode on 0/1 so a missing matrix is still audible.
            for (int i = 0; i < kLines; ++i)
            {
                acc[0] += z[i] * outL_[i];
                if (chUse > 1)
                    acc[1] += z[i] * outR_[i];
            }
        }

        for (int len = 1; len < kLines; len <<= 1)
        {
            for (int i = 0; i < kLines; i += len << 1)
            {
                for (int j = 0; j < len; ++j)
                {
                    const float a = z[i + j];
                    const float b = z[i + j + len];
                    z[i + j] = a + b;
                    z[i + j + len] = a - b;
                }
            }
        }

        for (int i = 0; i < kLines; ++i)
        {
            auto& line = lines_[(size_t) i];
            const int len = length_[i];
            line[(size_t) write_[i]] = z[i] * hadamardScale + x;
            write_[i] = write_[i] + 1;
            if (write_[i] >= len)
                write_[i] = 0;
        }

        for (int c = 0; c < chUse; ++c)
            if (out[c] != nullptr)
                out[c][n] = acc[c];

        pw = (pw + 1) & predMask_;
    }

    predWrite_ = pw;
}

} // namespace fr
