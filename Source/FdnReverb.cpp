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

// Incommensurate LFO rates (Hz). Off at modulation=0 keeps the integer tap path.
constexpr float kModHz[FdnReverb::kLines] = {
    0.11f, 0.13f, 0.17f, 0.19f, 0.23f, 0.29f, 0.31f, 0.37f,
    0.41f, 0.43f, 0.47f, 0.53f, 0.59f, 0.61f, 0.67f, 0.71f
};

/** Bed/surround Late Width: scale each live channel away from the bed mean.
    Quiet slots (LFE) stay put so width does not lift the sub. */
inline void applyLateWidthBed (float* acc, int n, float width) noexcept
{
    if (acc == nullptr || n <= 1 || std::abs (width - 1.0f) < 1.0e-5f)
        return;
    float amax = 0.0f;
    for (int c = 0; c < n; ++c)
        amax = std::max (amax, std::abs (acc[c]));
    float mean = 0.0f;
    int k = 0;
    for (int c = 0; c < n; ++c)
    {
        if (amax > 1.0e-12f && std::abs (acc[c]) < 0.12f * amax)
            continue;
        mean += acc[c];
        ++k;
    }
    if (k <= 0)
        return;
    mean /= (float) k;
    for (int c = 0; c < n; ++c)
    {
        if (amax > 1.0e-12f && std::abs (acc[c]) < 0.12f * amax)
            continue;
        acc[c] = mean + (acc[c] - mean) * width;
    }
}

/** HOA MIMO Late Width: widen Y (ACN1), mild on X (ACN3). W/Z unchanged. */
inline void applyLateWidthHoa (float* acc, int n, float width) noexcept
{
    if (acc == nullptr || n <= 1 || std::abs (width - 1.0f) < 1.0e-5f)
        return;
    if (n >= 2)
        acc[1] *= width;
    if (n >= 4)
        acc[3] *= 0.65f + 0.35f * width;
}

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
    for (int c = 0; c < 16; ++c)
        hoaPred_[(size_t) c].assign ((size_t) predNeed, 0.0f);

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

void FdnReverb::computeDelayLengths (const FdnConfig& cfg, int* out) const noexcept
{
    const float fsScale = cfg.sampleRate / 48000.0f;
    const float longScale = clampf (cfg.roomMean / 4.333f, 0.65f, 2.40f);
    // Keep the shortest lines near ~45–55 ms so large halls can still join at 50–80 ms.
    const float shortScale = clampf (cfg.roomMean / 4.333f, 0.65f, 1.15f);

    for (int i = 0; i < kLines; ++i)
    {
        const float roomScale = (i < 6) ? shortScale : longScale;
        int len = (int) std::lround ((float) kBase48k[i] * fsScale * roomScale);
        len = std::max (17, len);
        if (allocated_[i] > 0)
            len = std::min (len, allocated_[i]);
        out[i] = len;
    }
}

void FdnReverb::applyDelayLengths() noexcept
{
    computeDelayLengths (cfg_, length_.data());
    for (int i = 0; i < kLines; ++i)
        if (length_[i] > 0 && write_[i] >= length_[i])
            write_[i] %= length_[i];
}

void FdnReverb::reset() noexcept
{
    for (int i = 0; i < kLines; ++i)
    {
        std::fill (lines_[(size_t) i].begin(), lines_[(size_t) i].end(), 0.0f);
        write_[(size_t) i] = 0;
        lpState_[(size_t) i] = 0.0f;
        modPhase_[(size_t) i] = (float) i * 0.41f;
    }
    std::fill (predelay_.begin(), predelay_.end(), 0.0f);
    for (int c = 0; c < 16; ++c)
        std::fill (hoaPred_[(size_t) c].begin(), hoaPred_[(size_t) c].end(), 0.0f);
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
    cfg_.modulation = clampf (cfg.modulation, 0.0f, 1.0f);
    cfg_.lateWidth = clampf (cfg.lateWidth, 0.50f, 1.60f);
    cfg_.ceilingColor = clampf (cfg.ceilingColor, 0.0f, 0.12f);
    cfg_.t60HiRatio = clampf (cfg.t60HiRatio, 0.50f, 1.50f);
    cfg_.t60LoRatio = clampf (cfg.t60LoRatio, 0.50f, 1.50f);
    // Lengths stay put here so RT60/HF/predelay can update on the audio thread.
    updateGains();
}

void FdnReverb::queueUpdate (const FdnConfig& cfg, bool retuneLengths) noexcept
{
    const int live = queueIdx_.load (std::memory_order_acquire);
    const int w = 1 - live;
    queue_[w].cfg = cfg;
    queue_[w].retune = retuneLengths;
    if (retuneLengths)
        computeDelayLengths (cfg, queue_[w].length);
    queueIdx_.store (w, std::memory_order_release);
    queueGen_.fetch_add (1, std::memory_order_release);
}

void FdnReverb::queueConfig (const FdnConfig& cfg) noexcept
{
    queueUpdate (cfg, false);
}

void FdnReverb::applyRoomScale (const FdnConfig& cfg) noexcept
{
    queueUpdate (cfg, true);
}

void FdnReverb::consumeQueuedUpdate() noexcept
{
    const uint32_t g = queueGen_.load (std::memory_order_acquire);
    if (g == appliedQueueGen_)
        return;
    const int idx = queueIdx_.load (std::memory_order_acquire);
    const QueuedUpdate q = queue_[(size_t) idx];
    // Geometry queue owns room / handoff / ceiling. Late knobs stay with setConfig
    // (audio thread) so a queued rebuild cannot stomp RT60 mid-block.
    cfg_.roomMean = clampf (q.cfg.roomMean, 1.5f, 24.0f);
    cfg_.handoffSeconds = clampf (q.cfg.handoffSeconds, 0.0f, 0.40f);
    cfg_.handoffGain = clampf (q.cfg.handoffGain, 0.0f, 1.5f);
    cfg_.ceilingColor = clampf (q.cfg.ceilingColor, 0.0f, 0.12f);
    cfg_.t60HiRatio = clampf (q.cfg.t60HiRatio, 0.50f, 1.50f);
    cfg_.t60LoRatio = clampf (q.cfg.t60LoRatio, 0.50f, 1.50f);
    if (q.cfg.sampleRate > 1.0f)
        cfg_.sampleRate = q.cfg.sampleRate;
    if (q.retune)
    {
        for (int i = 0; i < kLines; ++i)
        {
            length_[i] = q.length[i];
            if (length_[i] > 0 && write_[i] >= length_[i])
                write_[i] %= length_[i];
        }
    }
    updateGains();
    appliedQueueGen_ = g;
}

void FdnReverb::updateGains() noexcept
{
    const float fs = std::max (1.0f, cfg_.sampleRate);
    const float t60 = std::max (0.15f, cfg_.rt60 * (0.55f + 0.45f * cfg_.t60LoRatio));
    // Large rooms pick up a little extra HF loss; user HF already dark
    // fades that extra out so airAbsorption + HF do not double-muffle.
    const float extra = clampf (0.20f * std::log10 (std::max (cfg_.roomMean, 4.333f) / 4.333f),
                                0.0f, 0.26f);
    // Vault colour is extra scatter, not more airAbsorption. It fades when the
    // user HF slider or D4 room extra is already dark.
    const float ceilExtra = cfg_.ceilingColor
                            * (1.0f - 0.70f * cfg_.hfDamping)
                            * (1.0f - 0.55f * extra / 0.26f);
    // G: T60(f) high-band. Neutral / t60Hi=1 → 0 extra. Distinct from ceilingColor.
    const float matHf = clampf ((1.0f - cfg_.t60HiRatio) * 0.28f, 0.0f, 0.22f);
    const float hf = clampf (cfg_.hfDamping + extra * (1.0f - 0.65f * cfg_.hfDamping)
                             + ceilExtra + matHf,
                             0.0f, 1.0f);
    const float lp = clampf (0.80f * hf, 0.0f, 0.92f);

    for (int i = 0; i < kLines; ++i)
    {
        const float m = (float) length_[i];
        gain_[(size_t) i] = std::pow (10.0f, -3.0f * m / (t60 * fs));
        lp_[(size_t) i] = lp;
    }

    inputScale_ = 0.50f * cfg_.handoffGain;
}

float FdnReverb::totalDelaySeconds() const noexcept
{
    const uint32_t g = queueGen_.load (std::memory_order_acquire);
    const int idx = queueIdx_.load (std::memory_order_acquire);
    const bool pending = (g != appliedQueueGen_) && queue_[(size_t) idx].retune;
    int samples = 0;
    if (pending)
    {
        for (int i = 0; i < kLines; ++i)
            samples += queue_[(size_t) idx].length[i];
        const float fs = std::max (1.0f, queue_[(size_t) idx].cfg.sampleRate);
        return (float) samples / fs;
    }
    for (int i = 0; i < kLines; ++i)
        samples += length_[i];
    return (float) samples / std::max (1.0f, cfg_.sampleRate);
}

void FdnReverb::process (const float* in, float* outL, float* outR, int numSamples) noexcept
{
    if (in == nullptr || outL == nullptr || outR == nullptr || predelay_.empty())
        return;

    consumeQueuedUpdate();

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
    const float modAmt = cfg_.modulation;
    const bool modulate = modAmt > 1.0e-5f;
    const float invFs = 1.0f / std::max (1.0f, fs);
    const float width = cfg_.lateWidth;
    const float diff = modulate ? modAmt * 0.09f : 0.0f;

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
            float s;
            if (! modulate)
            {
                int rp = write_[i] - len;
                while (rp < 0)
                    rp += len;
                s = line[(size_t) rp];
            }
            else
            {
                float ph = modPhase_[i] + kTwoPi * kModHz[i] * invFs;
                if (ph > kTwoPi)
                    ph -= kTwoPi;
                modPhase_[i] = ph;
                const float depth = modAmt * (1.55f + 0.50f * (float) (i % 7));
                s = interpolateLagrange3Wrapped (line.data(), len,
                                                 (float) write_[i] - (float) len + depth * std::sin (ph));
            }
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
            line[(size_t) write_[i]] = z[i] * hadamardScale + x
                                       + diff * (z[(i + 5) & (kLines - 1)] - z[i]);
            write_[i] = write_[i] + 1;
            if (write_[i] >= len)
                write_[i] = 0;
        }

        if (std::abs (width - 1.0f) < 1.0e-5f)
        {
            outL[n] = accL;
            outR[n] = accR;
        }
        else
        {
            const float mid = 0.5f * (accL + accR);
            const float sid = 0.5f * (accL - accR) * width;
            outL[n] = mid + sid;
            outR[n] = mid - sid;
        }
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

void FdnReverb::setSurroundEncode (const float* weights, int nIn) noexcept
{
    surroundInCh_ = clampi (nIn, 0, 16);
    surroundInW_.fill (0.0f);
    if (weights == nullptr || surroundInCh_ <= 0)
        return;
    const int n = surroundInCh_ * kLines;
    for (int i = 0; i < n; ++i)
        surroundInW_[(size_t) i] = weights[i];
}

void FdnReverb::processSurround (const float* in, float* const* out, int nOut, int numSamples) noexcept
{
    if (in == nullptr || out == nullptr || nOut <= 0 || predelay_.empty())
        return;

    consumeQueuedUpdate();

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
    const float modAmt = cfg_.modulation;
    const bool modulate = modAmt > 1.0e-5f;
    const float invFs = 1.0f / std::max (1.0f, fs);
    const float diff = modulate ? modAmt * 0.09f : 0.0f;
    const float width = cfg_.lateWidth;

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
            float s;
            if (! modulate)
            {
                int rp = write_[i] - len;
                while (rp < 0)
                    rp += len;
                s = line[(size_t) rp];
            }
            else
            {
                float ph = modPhase_[i] + kTwoPi * kModHz[i] * invFs;
                if (ph > kTwoPi)
                    ph -= kTwoPi;
                modPhase_[i] = ph;
                const float depth = modAmt * (1.55f + 0.50f * (float) (i % 7));
                s = interpolateLagrange3Wrapped (line.data(), len,
                                                 (float) write_[i] - (float) len + depth * std::sin (ph));
            }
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
            line[(size_t) write_[i]] = z[i] * hadamardScale + x
                                       + diff * (z[(i + 5) & (kLines - 1)] - z[i]);
            write_[i] = write_[i] + 1;
            if (write_[i] >= len)
                write_[i] = 0;
        }

        applyLateWidthBed (acc, chUse, width);

        for (int c = 0; c < chUse; ++c)
            if (out[c] != nullptr)
                out[c][n] = acc[c];

        pw = (pw + 1) & predMask_;
    }

    predWrite_ = pw;
}

void FdnReverb::processSurroundMimo (const float* const* in, int nIn,
                                     float* const* out, int nOut, int numSamples) noexcept
{
    if (in == nullptr || out == nullptr || nIn <= 0 || nOut <= 0 || predelay_.empty())
        return;

    consumeQueuedUpdate();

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
    const int inUse = clampi (nIn, 1, surroundInCh_ > 0 ? surroundInCh_ : nIn);
    const int inRows = clampi (inUse, 1, 16);
    const float modAmt = cfg_.modulation;
    const bool modulate = modAmt > 1.0e-5f;
    const float invFs = 1.0f / std::max (1.0f, fs);
    const float diff = modulate ? modAmt * 0.09f : 0.0f;
    const bool haveEnc = surroundInCh_ > 0;
    const float width = cfg_.lateWidth;

    int pw = predWrite_;

    for (int n = 0; n < numSamples; ++n)
    {
        for (int c = 0; c < inRows; ++c)
        {
            auto& pred = hoaPred_[(size_t) c];
            if (pred.empty())
                continue;
            pred[(size_t) pw] = (in[c] != nullptr) ? in[c][n] : 0.0f;
        }

        float xLine[kLines] {};
        if (haveEnc)
        {
            float delayed[16] {};
            for (int c = 0; c < inRows; ++c)
            {
                auto& pred = hoaPred_[(size_t) c];
                if (pred.empty())
                    continue;
                delayed[c] = interpolateLagrange3 (pred.data(), predMask_, (float) pw - predDelay);
            }
            for (int i = 0; i < kLines; ++i)
            {
                float x = 0.0f;
                for (int c = 0; c < inRows; ++c)
                    x += delayed[c] * surroundInW_[(size_t) (c * kLines + i)];
                xLine[i] = x * inS;
            }
        }
        else
        {
            auto& pred0 = hoaPred_[0];
            const float x = pred0.empty() ? 0.0f
                : interpolateLagrange3 (pred0.data(), predMask_, (float) pw - predDelay) * inS;
            for (int i = 0; i < kLines; ++i)
                xLine[i] = x;
        }

        float z[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            auto& line = lines_[(size_t) i];
            const int len = length_[i];
            float s;
            if (! modulate)
            {
                int rp = write_[i] - len;
                while (rp < 0)
                    rp += len;
                s = line[(size_t) rp];
            }
            else
            {
                float ph = modPhase_[i] + kTwoPi * kModHz[i] * invFs;
                if (ph > kTwoPi)
                    ph -= kTwoPi;
                modPhase_[i] = ph;
                const float depth = modAmt * (1.55f + 0.50f * (float) (i % 7));
                s = interpolateLagrange3Wrapped (line.data(), len,
                                                 (float) write_[i] - (float) len + depth * std::sin (ph));
            }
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
            line[(size_t) write_[i]] = z[i] * hadamardScale + xLine[i]
                                       + diff * (z[(i + 5) & (kLines - 1)] - z[i]);
            write_[i] = write_[i] + 1;
            if (write_[i] >= len)
                write_[i] = 0;
        }

        applyLateWidthHoa (acc, chUse, width);

        for (int c = 0; c < chUse; ++c)
            if (out[c] != nullptr)
                out[c][n] = acc[c];

        pw = (pw + 1) & predMask_;
    }

    predWrite_ = pw;
}

} // namespace fr
