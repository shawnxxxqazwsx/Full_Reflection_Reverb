#include "FdnReverb.h"

#include <algorithm>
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

// Fixed incommensurate start phases (not a runtime RNG — the tail stays reproducible).
constexpr float kModPhase0[FdnReverb::kLines] = {
    0.13f, 2.71f, 4.02f, 1.07f, 5.51f, 3.33f, 0.88f, 4.80f,
    2.15f, 5.90f, 1.64f, 3.96f, 0.42f, 5.18f, 2.47f, 4.39f
};

// Per-line fraction of the peak excursion. Max is 1 so 100% stays at kModPeakSec.
constexpr float kModDepthScale[FdnReverb::kLines] = {
    0.72f, 1.00f, 0.64f, 0.88f, 0.76f, 0.96f, 0.68f, 0.84f,
    0.80f, 0.92f, 0.70f, 1.00f, 0.66f, 0.90f, 0.74f, 0.86f
};

// Peak one-sided delay excursion at modulation = 1.
// The fastest line is 0.71 Hz, so 0.25 ms is about 1.9 cents
// (2π·0.71·0.00025 ≈ 0.00112) and about 0.6 cents at the 30% default.
// That stays a slow chorus on the tail rather than a vibrato.
constexpr float kModPeakSec = 0.00025f;

// Depth ramp. A 0→1 jump is about 12 samples of delay at 48 kHz. 32 ms
// (inside 20–50 ms) moves that excursion slower than a click and
// still settles inside a note attack.
constexpr float kModSmoothSec = 0.032f;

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

    // Room scale caps at 2.40×. RT60 stretch of the long lines caps at 1.85×
    // on top of that. Allocate both or a large hall clips the stretch to a no-op.
    const float maxFs = std::max ((float) sampleRate, 96000.0f);
    constexpr float kAllocScale = 2.40f * 1.85f;
    for (int i = 0; i < kLines; ++i)
    {
        const int cap = (int) std::ceil ((float) kBase48k[i] * (maxFs / 48000.0f) * kAllocScale) + 32;
        allocated_[i] = std::max (64, cap);
        lines_[(size_t) i].assign ((size_t) allocated_[i], 0.0f);
    }

    const int predNeed = nextPowerOfTwo ((int) std::ceil (std::max (sampleRate, 96000.0) * 0.75) + 8);
    predelay_.assign ((size_t) predNeed, 0.0f);
    predMask_ = predNeed - 1;
    for (int c = 0; c < 16; ++c)
        hoaPred_[(size_t) c].assign ((size_t) predNeed, 0.0f);

    // Long-line diffusion. Delays stay a few milliseconds so the extra
    // group delay is nowhere near the handoff. Lines 0–5 are skipped.
    {
        constexpr float kMs[10] = { 1.31f, 1.73f, 2.11f, 2.47f, 2.89f,
                                    3.17f, 3.53f, 3.91f, 4.27f, 4.63f };
        constexpr float kG[10] = { 0.42f, 0.46f, 0.50f, 0.44f, 0.52f,
                                   0.48f, 0.55f, 0.43f, 0.51f, 0.57f };
        const float fs = std::max (22050.0f, (float) sampleRate);
        for (int i = 0; i < kLines; ++i)
        {
            apW_[(size_t) i] = 0;
            apBuf_[(size_t) i].fill (0.0f);
            if (i < 6)
            {
                apD_[(size_t) i] = 0;
                apG_[(size_t) i] = 0.0f;
                continue;
            }
            const int k = i - 6;
            apD_[(size_t) i] = clampi ((int) std::lround (kMs[k] * 0.001f * fs), 4, kApMax - 2);
            apG_[(size_t) i] = kG[k];
        }
    }

    // Late stereo: shared Mid + mean-zero Side.
    // History: (i&1) decode made outR ≈ −outL (Side-only). The 0.25/0.095 pair
    // fixed that but left Pearson ~0.84 — too mono for a hall tail.
    // Subtract the all-ones component so Side cannot leak into Mid, then raise
    // Side so the tail has audible width without going L ≈ −R.
    // Target measured Pearson ~0.58–0.75; Mid energy still > 2× Side.
    constexpr float kMidW = 0.25f;
    constexpr float kSideW = 0.168f;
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
    float sUnit[kLines];
    for (int i = 0; i < kLines; ++i)
    {
        sUnit[i] = side[i] * invRms;
        outL_[(size_t) i] = kMidW + kSideW * sUnit[i];
        outR_[(size_t) i] = kMidW - kSideW * sUnit[i];
    }

    // The diff pattern is zero-mean and orthogonal to the output Side
    // vector so L and R stay level-matched. A common term stays in the
    // inject: it is the musical Mid image (L/R correlation). Dropping it
    // makes the tank side-only. The all-ones loop is stopped by the 8 Hz
    // blocker in absorb(), not by orthogonalising the decode (that would
    // silence Mid). The 25 Hz wet high-pass stays a safety net. Σ b² = 16.
    float u[kLines];
    float uMean = 0.0f;
    for (int i = 0; i < kLines; ++i)
    {
        u[i] = ((i & 4) != 0) ? 1.0f : -1.0f;
        uMean += u[i];
    }
    uMean /= (float) kLines;
    float dot = 0.0f;
    for (int i = 0; i < kLines; ++i)
    {
        u[i] -= uMean;
        dot += u[i] * sUnit[i];
    }
    const float sEnergy = (float) kLines; // sUnit is unit-RMS
    for (int i = 0; i < kLines; ++i)
        u[i] -= sUnit[i] * (dot / sEnergy);
    float uE = 0.0f;
    for (int i = 0; i < kLines; ++i)
        uE += u[i] * u[i];
    const float uInv = 1.0f / std::sqrt (std::max (1.0e-12f, uE / (float) kLines));
    for (int i = 0; i < kLines; ++i)
        u[i] *= uInv;

    // Same mix as before the loop blocker (diff 0.46). The blocker, not a
    // smaller common term, is what removes the DC eigenmode.
    constexpr float kInDiff = 0.46f;
    const float kInCommon = std::sqrt (std::max (0.0f, 1.0f - kInDiff * kInDiff));
    float mixE = 0.0f;
    for (int i = 0; i < kLines; ++i)
    {
        inMix_[(size_t) i] = kInCommon + kInDiff * u[i];
        mixE += inMix_[(size_t) i] * inMix_[(size_t) i];
    }
    const float mixN = std::sqrt (16.0f / std::max (1.0e-12f, mixE));
    for (int i = 0; i < kLines; ++i)
        inMix_[(size_t) i] *= mixN;

    applyDelayLengths();
    updateModOscillators();
    buildVelvet();
    reset();
    updateGains();
}

void FdnReverb::updateModOscillators() noexcept
{
    const float fs = std::max (1.0f, cfg_.sampleRate);
    modSmoothStep_ = 1.0f / (fs * kModSmoothSec);
    for (int i = 0; i < kLines; ++i)
    {
        const float w = kTwoPi * kModHz[i] / fs;
        modRotC_[(size_t) i] = std::cos (w);
        modRotS_[(size_t) i] = std::sin (w);
    }
}

void FdnReverb::advanceModulation() noexcept
{
    const float target = cfg_.modulation;
    const float step = modSmoothStep_;
    const float delta = target - modDepthSm_;
    if (delta > step)
        modDepthSm_ += step;
    else if (delta < -step)
        modDepthSm_ -= step;
    else
        modDepthSm_ = target;
    modDepthNow_ = modDepthSm_;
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
        if (allocated_[i] > 0 && write_[i] >= allocated_[i])
            write_[i] %= allocated_[i];
    updateDelayTargets();
    for (int i = 0; i < kLines; ++i)
    {
        delayNow_[i] = delayTarget_[i];
        delayFadeFrom_[i] = delayTarget_[i];
    }
    delayFadeLeft_ = 0;
}

void FdnReverb::reset() noexcept
{
    for (int i = 0; i < kLines; ++i)
    {
        std::fill (lines_[(size_t) i].begin(), lines_[(size_t) i].end(), 0.0f);
        write_[(size_t) i] = 0;
        shelfZ_[(size_t) i] = 0.0f;
        hfZ_[(size_t) i] = 0.0f;
        modPhase_[(size_t) i] = kModPhase0[i];
        modSin_[(size_t) i] = std::sin (kModPhase0[i]);
        modCos_[(size_t) i] = std::cos (kModPhase0[i]);
        thiranY_[(size_t) i] = 0.0f;
        apW_[(size_t) i] = 0;
        apBuf_[(size_t) i].fill (0.0f);
        dcX_[(size_t) i] = 0.0f;
        dcY_[(size_t) i] = 0.0f;
    }
    modDepthSm_ = 0.0f;
    modDepthNow_ = 0.0f;
    heardAudio_ = false;
    predPrimed_ = false;
    predFadeLeft_ = 0;
    predFromG_ = 1.0f;
    predAuxG_ = 0.0f;
    delayFadeLeft_ = 0;
    widthSm_ = cfg_.lateWidth;
    std::fill (predelay_.begin(), predelay_.end(), 0.0f);
    for (int c = 0; c < 16; ++c)
        std::fill (hoaPred_[(size_t) c].begin(), hoaPred_[(size_t) c].end(), 0.0f);
    predWrite_ = 0;
    std::fill (velvetHist_.begin(), velvetHist_.end(), 0.0f);
    for (int c = 0; c < 16; ++c)
        velvetW_[c] = 0;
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
    // Knob is 0.50–1.50; materials multiply before this. Keep the product
    // (carpet × low, glass × high) instead of squashing it back to 0.50–1.50.
    cfg_.t60HiRatio = clampf (cfg.t60HiRatio, 0.25f, 2.25f);
    cfg_.t60LoRatio = clampf (cfg.t60LoRatio, 0.25f, 2.25f);
    cfg_.takeoverSeconds = cfg.takeoverSeconds;
    cfg_.velvet = cfg.velvet >= 0.5f ? 1.0f : 0.0f;
    // length_[] stays the integer room scale, capped at 2.40× (the geometry
    // queue owns that). RT60 stretch is applied here, on top of that cap,
    // into delayNow_ in whole samples. The buffer is 2.40×1.85, so a hall
    // already on the room-scale ceiling still opens lines 6–15. Lines 0–5
    // stay within 10% of the handoff. Not a fractional Lagrange read.
    // The audible read crossfades between the old and new integer lengths
    // (~20 ms, equal power). tunedDelaySamples reports the new length.
    noteDelayRetune();
    updateModOscillators();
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
    cfg_.t60HiRatio = clampf (q.cfg.t60HiRatio, 0.25f, 2.25f);
    cfg_.t60LoRatio = clampf (q.cfg.t60LoRatio, 0.25f, 2.25f);
    cfg_.takeoverSeconds = q.cfg.takeoverSeconds;
    cfg_.velvet = q.cfg.velvet >= 0.5f ? 1.0f : 0.0f;
    if (q.cfg.sampleRate > 1.0f)
        cfg_.sampleRate = q.cfg.sampleRate;
    if (q.retune)
    {
        for (int i = 0; i < kLines; ++i)
        {
            length_[i] = q.length[i];
            if (allocated_[i] > 0 && write_[i] >= allocated_[i])
                write_[i] %= allocated_[i];
        }
    }
    if (q.retune)
        noteDelayRetune();
    else
        updateDelayTargets();
    updateModOscillators();
    updateGains();
    appliedQueueGen_ = g;
}

void FdnReverb::updateDelayTargets() noexcept
{
    for (int i = 0; i < kLines; ++i)
    {
        const int capI = std::max (18, allocated_[i] - 4);
        const float base = (float) std::max (17, length_[i]);
        // Integer samples. A fractional feedback read (Lagrange) is lossy
        // and was shortening T60 whenever the stretch was not a whole sample.
        // Short lines stay near the handoff; long lines open with RT60.
        const float stretchLine = fdnLineStretch (cfg_.rt60, i);
        const int rounded = std::max (17, (int) std::lround (std::min ((float) capI, base * stretchLine)));
        delayTarget_[i] = (float) std::min (capI, rounded);
    }
}

void FdnReverb::noteDelayRetune() noexcept
{
    std::array<float, kLines> prevTarget = delayNow_;
    const int prevLeft = delayFadeLeft_;
    const int prevLen = std::max (1, delayFadeLen_);
    updateDelayTargets();
    bool changed = false;
    for (int i = 0; i < kLines; ++i)
        if (std::abs (prevTarget[(size_t) i] - delayTarget_[i]) > 0.5f)
            changed = true;
    if (! heardAudio_ || ! changed)
    {
        for (int i = 0; i < kLines; ++i)
        {
            delayNow_[i] = delayTarget_[i];
            delayFadeFrom_[i] = delayTarget_[i];
        }
        delayFadeLeft_ = 0;
        return;
    }
    const float fs = std::max (1.0f, cfg_.sampleRate);
    delayFadeLen_ = std::max (1, (int) std::lround (0.020f * fs));
    if (prevLeft > 0)
    {
        const float t = 1.0f - (float) prevLeft / (float) prevLen;
        const float w1 = std::sin (t * 1.5707963f);
        const float w = w1 * w1;
        for (int i = 0; i < kLines; ++i)
            delayFadeFrom_[i] += w * (prevTarget[(size_t) i] - delayFadeFrom_[i]);
    }
    else
    {
        for (int i = 0; i < kLines; ++i)
            delayFadeFrom_[i] = prevTarget[(size_t) i];
    }
    for (int i = 0; i < kLines; ++i)
        delayNow_[i] = delayTarget_[i];
    delayFadeLeft_ = delayFadeLen_;
}

void FdnReverb::tickSmoothers() noexcept
{
    if (heardAudio_)
    {
        const float a = gainSmoothCoeff_;
        for (int i = 0; i < kLines; ++i)
        {
            gain_[i] += a * (gainTarget_[i] - gain_[i]);
            gainHi_[i] += a * (gainHiTarget_[i] - gainHi_[i]);
            gainHf_[i] += a * (gainHfTarget_[i] - gainHf_[i]);
        }
        rebuildLoopShelves();
        const float dw = cfg_.lateWidth - widthSm_;
        if (dw > widthStep_)
            widthSm_ += widthStep_;
        else if (dw < -widthStep_)
            widthSm_ -= widthStep_;
        else
            widthSm_ = cfg_.lateWidth;
        inputScale_ += a * (inputScaleTarget_ - inputScale_);
    }
    if (delayFadeLeft_ > 0)
        --delayFadeLeft_;
}

void FdnReverb::armPredelay (float targetSamples) noexcept
{
    if (! predPrimed_ || ! heardAudio_)
    {
        predFromS_ = predToS_ = targetSamples;
        predFromG_ = 1.0f;
        predAuxG_ = 0.0f;
        predFadeLeft_ = 0;
        predPrimed_ = true;
        return;
    }
    predFadeLen_ = std::max (1, (int) std::lround (0.020f * std::max (1.0f, cfg_.sampleRate)));
    if (predFadeLeft_ > 0 && std::abs (targetSamples - predToS_) > 0.5f)
    {
        // Same rule as ErPredelay: a new target must not jump the tap that
        // is already in the blend. Freeze the mix that is playing and fade
        // from that to the new delay.
        const float t = 1.0f - (float) predFadeLeft_ / (float) std::max (1, predFadeLen_);
        const float gF = std::cos (t * 1.5707963f);
        const float gT = std::sin (t * 1.5707963f);
        const float wAux = gF * predAuxG_;
        const float wFrom = gF * predFromG_;
        const float wTo = gT;
        struct Tap { float d, w; };
        Tap taps[3] = { { predAuxS_, wAux }, { predFromS_, wFrom }, { predToS_, wTo } };
        if (std::abs (taps[0].w) < std::abs (taps[1].w)) std::swap (taps[0], taps[1]);
        if (std::abs (taps[1].w) < std::abs (taps[2].w)) std::swap (taps[1], taps[2]);
        if (std::abs (taps[0].w) < std::abs (taps[1].w)) std::swap (taps[0], taps[1]);
        if (std::abs (taps[2].w) < 1.0e-4f)
        {
            predAuxS_ = taps[0].d;
            predAuxG_ = taps[0].w;
            predFromS_ = taps[1].d;
            predFromG_ = taps[1].w;
        }
        else
        {
            const float e1 = taps[1].w * taps[1].w;
            const float e2 = taps[2].w * taps[2].w;
            const float es = std::max (1.0e-12f, e1 + e2);
            predAuxS_ = taps[0].d;
            predAuxG_ = taps[0].w;
            predFromS_ = (taps[1].d * e1 + taps[2].d * e2) / es;
            predFromG_ = std::sqrt (es);
        }
        predToS_ = targetSamples;
        predFadeLeft_ = predFadeLen_;
        return;
    }
    if (predFadeLeft_ <= 0 && std::abs (targetSamples - predToS_) > 0.5f)
    {
        predFromS_ = predToS_;
        predFromG_ = 1.0f;
        predAuxG_ = 0.0f;
        predToS_ = targetSamples;
        predFadeLeft_ = predFadeLen_;
    }
    else if (predFadeLeft_ <= 0)
    {
        predToS_ = targetSamples;
    }
}

void FdnReverb::advancePredelayFade() noexcept
{
    if (predFadeLeft_ <= 0)
        return;
    --predFadeLeft_;
    if (predFadeLeft_ == 0)
    {
        predFromG_ = 1.0f;
        predAuxG_ = 0.0f;
    }
}

float FdnReverb::readPredelay (const float* pred, int pw) noexcept
{
    if (predFadeLeft_ <= 0)
        return interpolateLagrange3 (pred, predMask_, (float) pw - predToS_);
    const float t = 1.0f - (float) predFadeLeft_ / (float) std::max (1, predFadeLen_);
    const float gFrom = std::cos (t * 1.5707963f);
    const float gTo = std::sin (t * 1.5707963f);
    float y = gTo * interpolateLagrange3 (pred, predMask_, (float) pw - predToS_);
    if (predFromG_ != 0.0f)
        y += gFrom * predFromG_ * interpolateLagrange3 (pred, predMask_, (float) pw - predFromS_);
    if (predAuxG_ != 0.0f)
        y += gFrom * predAuxG_ * interpolateLagrange3 (pred, predMask_, (float) pw - predAuxS_);
    return y;
}

void FdnReverb::beginBlock (int numSamples) noexcept
{
    consumeQueuedUpdate();
    (void) numSamples;
    updateGains();
}

float FdnReverb::readLine (int i, bool modulate, float invFs) noexcept
{
    if (delayFadeLeft_ <= 0)
        return readDelay (i, delayNow_[i], modulate, invFs);
    const float t = 1.0f - (float) delayFadeLeft_ / (float) std::max (1, delayFadeLen_);
    const float g0 = std::cos (t * 1.5707963f);
    const float g1 = std::sin (t * 1.5707963f);
    // One modulation advance. Both taps are fixed lengths, so the mix is
    // not a pitch glide. Thiran runs on the destination only.
    const float a = readDelay (i, delayFadeFrom_[i], false, invFs);
    const float b = readDelay (i, delayTarget_[i], modulate, invFs);
    return g0 * a + g1 * b;
}

float FdnReverb::readDelay (int i, float delay, bool modulate, float invFs) noexcept
{
    const int cap = std::max (8, allocated_[i]);
    float d = delay > 4.0f ? delay : (float) std::max (17, length_[i]);
    if (modulate)
    {
        // Quadrature recursion. One rotation per sample; renorm every 128
        // writes so the radius does not drift. No per-sample std::sin.
        float s = modSin_[(size_t) i];
        float c = modCos_[(size_t) i];
        const float ns = s * modRotC_[(size_t) i] + c * modRotS_[(size_t) i];
        const float nc = c * modRotC_[(size_t) i] - s * modRotS_[(size_t) i];
        s = ns;
        c = nc;
        if ((write_[(size_t) i] & 127) == 0)
        {
            const float inv = 1.0f / std::sqrt (std::max (1.0e-12f, s * s + c * c));
            s *= inv;
            c *= inv;
        }
        modSin_[(size_t) i] = s;
        modCos_[(size_t) i] = c;
        modPhase_[(size_t) i] = s;
        const float depth = modDepthNow_ * kModDepthScale[i] * kModPeakSec / invFs;
        d -= depth * s;
    }
    if (d < 4.0f)
        d = 4.0f;
    if (d > (float) cap - 3.0f)
        d = (float) cap - 3.0f;
    if (! modulate)
    {
        int rp = write_[i] - (int) std::lround (d);
        rp %= cap;
        if (rp < 0)
            rp += cap;
        return lines_[(size_t) i][(size_t) rp];
    }

    // First-order Thiran allpass (|H|=1). Lagrange-3 inside the loop was a
    // lowpass and shortened the air-band T60 whenever modulation was on.
    // D = 1+frac relative to tap (id−1) keeps the pole at |a| ≤ 1/3.
    const int id = (int) std::floor (d);
    const float frac = d - (float) id;
    const int base = id - 1;
    const float a = -frac / (2.0f + frac);
    auto wrap = [cap] (int rp) noexcept
    {
        rp %= cap;
        if (rp < 0)
            rp += cap;
        return rp;
    };
    const float x0 = lines_[(size_t) i][(size_t) wrap (write_[i] - base)];
    const float x1 = lines_[(size_t) i][(size_t) wrap (write_[i] - base - 1)];
    float y = a * x0 + x1 - a * thiranY_[(size_t) i];
    if (std::abs (y) < 1.0e-20f)
        y = 0.0f;
    thiranY_[(size_t) i] = y;
    return y;
}

void FdnReverb::writeDelay (int i, float sample) noexcept
{
    const int cap = std::max (8, allocated_[i]);
    int w = write_[i];
    if (w < 0 || w >= cap)
        w = 0;
    lines_[(size_t) i][(size_t) w] = sample;
    ++w;
    if (w >= cap)
        w = 0;
    write_[i] = w;
}

void FdnReverb::buildVelvet() noexcept
{
    const float fs = std::max (8000.0f, cfg_.sampleRate);
    velvetTd_ = std::max (8, (int) std::lround (kVelvetTdSec * fs));
    uint32_t rng = 0x51F1E7u;
    auto rnd = [&rng]() noexcept
    {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    };
    for (int i = 0; i < kVelvetMax; ++i)
    {
        const int jitter = (i == 0) ? 0 : (int) (rnd() % (uint32_t) velvetTd_);
        velvetAt_[(size_t) i] = i * velvetTd_ + jitter;
        velvetSign_[(size_t) i] = (rnd() & 1u) ? 1.0f : -1.0f;
    }
    const int tankSamp = std::max (velvetTd_, (int) std::lround (kTankVelvetSec * fs));
    velvetTankN_ = 1;
    for (int i = 0; i < kVelvetMax; ++i)
        if (velvetAt_[(size_t) i] < tankSamp)
            velvetTankN_ = i + 1;
    const int one = nextPowerOfTwo (velvetAt_[(size_t) (velvetTankN_ - 1)] + 8);
    velvetHistLen_ = std::max (16, one);
    velvetHist_.assign ((size_t) velvetHistLen_ * 16u, 0.0f);
    for (int c = 0; c < 16; ++c)
        velvetW_[c] = 0;
}

float FdnReverb::diffuseInject (int channel, float raw) noexcept
{
    if (cfg_.velvet < 0.5f || velvetTankN_ <= 0 || velvetHistLen_ <= 0 || velvetHist_.empty())
        return raw;
    const int ch = clampi (channel, 0, 15);
    const int base = ch * velvetHistLen_;
    const int mask = velvetHistLen_ - 1;
    int w = velvetW_[ch];
    if (w < 0 || w > mask)
        w = 0;
    velvetHist_[(size_t) (base + w)] = raw;
    const float norm = 1.0f / std::sqrt ((float) velvetTankN_);
    float y = 0.0f;
    for (int i = 0; i < velvetTankN_; ++i)
    {
        const int idx = (w - velvetAt_[(size_t) i]) & mask;
        y += velvetSign_[(size_t) i] * velvetHist_[(size_t) (base + idx)];
    }
    velvetW_[ch] = (w + 1) & mask;
    return y * norm;
}

float FdnReverb::bridgeDrive (const float* pred, int pw, float predDelaySamples, float minLineSamples) noexcept
{
    if (pred == nullptr || cfg_.velvet < 0.5f || cfg_.takeoverSeconds < 0.0f || velvetTankN_ <= 0)
        return 0.0f;
    const float fs = std::max (1.0f, cfg_.sampleRate);
    const float tankOnset = predDelaySamples + minLineSamples;
    const float wantStart = (cfg_.predelaySeconds + cfg_.takeoverSeconds) * fs;
    float span = tankOnset - wantStart;
    if (span < 0.004f * fs)
        return 0.0f;
    const float spanMax = 0.040f * fs;
    if (span > spanMax)
        span = spanMax;
    float bridgeStart = tankOnset - span;
    if (bridgeStart < 4.0f)
    {
        span = tankOnset - 4.0f;
        bridgeStart = 4.0f;
        if (span < 0.004f * fs)
            return 0.0f;
    }
    int nUse = 0;
    for (int i = 0; i < kVelvetMax; ++i)
    {
        if ((float) velvetAt_[(size_t) i] >= span)
            break;
        ++nUse;
    }
    if (nUse <= 0)
        return 0.0f;
    // Same per-tap amplitude as the tank velvet, so the join level matches
    // even when the bridge is longer than the 12 ms tank smear.
    const float norm = 1.0f / std::sqrt ((float) velvetTankN_);
    float y = 0.0f;
    for (int i = 0; i < nUse; ++i)
    {
        const float d = bridgeStart + (float) velvetAt_[(size_t) i];
        y += velvetSign_[(size_t) i] * interpolateLagrange3 (pred, predMask_, (float) pw - d);
    }
    int s = 0;
    float minD = 1.0e9f;
    for (int i = 0; i < kLines; ++i)
    {
        const float d = delayNow_[i] > 1.0f ? delayNow_[i] : (float) std::max (1, length_[i]);
        if (d < minD)
        {
            minD = d;
            s = i;
        }
    }
    // The velvet bridge is the early→late join, not the decay curve.
    // It keeps the previous first-arrival weight: the one-pole blend of
    // the low-band gain and the HF-damped air-band gain. The shelf
    // replaces that blend inside the loop only. Trim and timing stay.
    const float p = bridgeBlend_;
    const float gAir = gainHi_[(size_t) s] * gainHf_[(size_t) s];
    const float gLoop = (1.0f - p) * gain_[(size_t) s] + p * gAir;
    // The bridge is only the shortest line. On the default room the tank's
    // first 20 ms is several lines, so one line sits under that body.
    // 1.35 keeps the worst wet bin about 12 dB under the early peak.
    // It does not pull the RT60 8 s / full-late loudness corner back inside
    // −4 LU; that corner is documented, and the K-weight trims are not refit.
    constexpr float kBridgeTrim = 1.35f;
    return y * norm * inputScale_ * gLoop * inMix_[(size_t) s] * kBridgeTrim;
}

float FdnReverb::diffuseLong (int i, float x) noexcept
{
    const int d = apD_[(size_t) i];
    if (d < 4)
        return x;
    auto& buf = apBuf_[(size_t) i];
    int w = apW_[(size_t) i];
    if (w < 0 || w >= kApMax)
        w = 0;
    int r = w - d;
    if (r < 0)
        r += kApMax;
    const float g = apG_[(size_t) i];
    const float xd = buf[(size_t) r];
    const float y = -g * x + xd;
    buf[(size_t) w] = x + g * y;
    if (++w >= kApMax)
        w = 0;
    apW_[(size_t) i] = w;
    return y;
}

float FdnReverb::absorb (int i, float s) noexcept
{
    // Low shelf: DC is T60 Low, Nyquist is the T60 High knob.
    // HF shelf: DC is 1, Nyquist is the extra air-band shortening
    // (HF damping, room keep, ceilingColor). Unity when that is off,
    // so it is not folded into the T60 shelf.
    float y = processFdnShelf (s, t60Shelf_[(size_t) i], shelfZ_[(size_t) i]);
    y = processFdnShelf (y, hfShelf_[(size_t) i], hfZ_[(size_t) i]);
    // 8 Hz one-pole high-pass inside the loop. The all-ones mode would
    // otherwise circulate at gLo. Magnitude is ~1 above a few hundred hertz.
    const float R = dcBlockR_;
    float hp = y - dcX_[i] + R * dcY_[i];
    dcX_[i] = y;
    if (! std::isfinite (hp) || std::abs (hp) < 1.0e-20f)
        hp = 0.0f;
    dcY_[i] = hp;
    return hp;
}

void FdnReverb::rebuildLoopShelves() noexcept
{
    const float fs = std::max (1.0f, cfg_.sampleRate);
    for (int i = 0; i < kLines; ++i)
    {
        t60Shelf_[(size_t) i] = fdnLowShelf (gain_[(size_t) i], gainHi_[(size_t) i],
                                             kFdnBandSplitHz, fs);
        hfShelf_[(size_t) i] = fdnLowShelf (1.0f, gainHf_[(size_t) i], kFdnBandSplitHz, fs);
        if (hfShelf_[(size_t) i].b1 == 0.0f && hfShelf_[(size_t) i].a1 == 0.0f
            && std::abs (hfShelf_[(size_t) i].b0 - 1.0f) <= 1.0e-6f)
            hfZ_[(size_t) i] = 0.0f;
    }
}

FdnReverb::LineAttenuation FdnReverb::lineAttenuation (int line) const noexcept
{
    LineAttenuation a;
    if (line < 0 || line >= kLines)
        return a;
    a.t60 = t60Shelf_[(size_t) line];
    a.hf = hfShelf_[(size_t) line];
    return a;
}

void FdnReverb::updateGains() noexcept
{
    const float fs = std::max (1.0f, cfg_.sampleRate);
    float tLo = 0.0f, tHiFull = 0.0f;
    lateT60Bands (cfg_.rt60, cfg_.t60LoRatio, cfg_.t60HiRatio, cfg_.hfDamping,
                  cfg_.roomMean, cfg_.ceilingColor, tLo, tHiFull);
    // Shelf ends are the two knobs. HF damping stays on its own shelf.
    const float tHiKnob = lateT60KnobBand (cfg_.rt60, cfg_.t60HiRatio);
    bridgeBlend_ = std::exp (-kTwoPi * kFdnBandSplitHz / fs);
    dcBlockR_ = std::exp (-kTwoPi * 8.0f / fs);
    gainSmoothCoeff_ = 1.0f - std::exp (-1.0f / (fs * 0.020f));
    widthStep_ = 1.0f / (fs * 0.020f);

    for (int i = 0; i < kLines; ++i)
    {
        // Gains follow the destination length so T60 tracks the knob while
        // the read is still crossfading. A new length is the old gains
        // raised to m2/m1; fdnLoopGain is that power, not a new design.
        const float m = delayTarget_[i] > 1.0f ? delayTarget_[i]
                                                : (delayNow_[i] > 1.0f ? delayNow_[i]
                                                                        : (float) std::max (1, length_[i]));
        gainTarget_[(size_t) i] = fdnLoopGain (m, tLo, fs);
        gainHiTarget_[(size_t) i] = fdnLoopGain (m, tHiKnob, fs);
        const float gFull = fdnLoopGain (m, tHiFull, fs);
        const float gKnob = gainHiTarget_[(size_t) i];
        float gHf = 1.0f;
        if (gKnob > 1.0e-8f)
            gHf = gFull / gKnob;
        // Keeps and HF damping only shorten the air band, so this Nyquist
        // gain stays at or below 1. A hair over 1 is float noise.
        if (! std::isfinite (gHf) || gHf > 1.0f)
            gHf = 1.0f;
        if (gHf < 0.0f)
            gHf = 0.0f;
        gainHfTarget_[(size_t) i] = gHf;
        if (! heardAudio_)
        {
            gain_[(size_t) i] = gainTarget_[(size_t) i];
            gainHi_[(size_t) i] = gainHiTarget_[(size_t) i];
            gainHf_[(size_t) i] = gainHfTarget_[(size_t) i];
        }
    }

    // 0.56 (was 0.50): the tail has to be loud enough to hear once ER
    // precedence is reduced. Still scaled by the EDR handoff gain.
    inputScaleTarget_ = 0.56f * cfg_.handoffGain;
    if (! heardAudio_)
    {
        inputScale_ = inputScaleTarget_;
        widthSm_ = cfg_.lateWidth;
    }
    rebuildLoopShelves();
}

float FdnReverb::tunedDelaySeconds() const noexcept
{
    const float fs = std::max (1.0f, cfg_.sampleRate);
    float seconds = 0.0f;
    for (int i = 0; i < kLines; ++i)
        seconds += (float) tunedDelaySamples (i) / fs;
    return seconds;
}

float FdnReverb::inputDcSum() const noexcept
{
    float s = 0.0f;
    for (int i = 0; i < kLines; ++i)
        s += inMix_[(size_t) i];
    return s;
}

int FdnReverb::tunedDelaySamples (int line) const noexcept
{
    if (line < 0 || line >= kLines)
        return 0;
    const float d = delayNow_[line] > 1.0f ? delayNow_[line] : (float) std::max (1, length_[line]);
    return std::max (1, (int) std::lround (d));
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

    beginBlock (numSamples);

    const float fs = cfg_.sampleRate;
    // Align first late energy with the ISM join: onset = predelay + handoff,
    // minus the shortest FDN line (otherwise the tank adds ~28 ms and hollows the join).
    float minD = 1.0e9f;
    int shortLine = 0;
    for (int i = 0; i < kLines; ++i)
    {
        const float d = delayNow_[i] > 1.0f ? delayNow_[i] : (float) std::max (1, length_[i]);
        if (d < minD)
        {
            minD = d;
            shortLine = i;
        }
    }
    const float minLineSec = std::max (1.0f, minD) / fs;
    const float targetOnset = cfg_.predelaySeconds + cfg_.handoffSeconds;
    const float predSec = clampf (targetOnset - minLineSec, 1.0f / fs, 0.70f);
    const float maxPred = (float) predMask_ - 4.0f;
    const float predDelay = clampf (predSec * fs, 1.0f, maxPred);
    armPredelay (predDelay);
    const float hadamardScale = 0.25f; // 1/sqrt(16) — unitary Hadamard
    const float invFs = 1.0f / std::max (1.0f, fs);
    const float lift = lateTailLift (cfg_.rt60);

    float* pred = predelay_.data();
    int pw = predWrite_;

    for (int n = 0; n < numSamples; ++n)
    {
        tickSmoothers();
        advanceModulation();
        const bool modulate = modDepthNow_ > 1.0e-5f;
        pred[pw] = in[n];
        const float raw = readPredelay (pred, pw);
        const float x = diffuseInject (0, raw) * inputScale_;
        advancePredelayFade();

        float z[kLines];
        for (int i = 0; i < kLines; ++i)
            z[i] = diffuseLong (i, absorb (i, readLine (i, modulate, invFs)));

        float accL = 0.0f;
        float accR = 0.0f;
        for (int i = 0; i < kLines; ++i)
        {
            accL += z[i] * outL_[i];
            accR += z[i] * outR_[i];
        }
        const float bridge = bridgeDrive (pred, pw, predToS_, minD);
        accL += bridge * outL_[(size_t) shortLine];
        accR += bridge * outR_[(size_t) shortLine];
        accL *= lift;
        accR *= lift;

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
            writeDelay (i, z[i] * hadamardScale + x * inMix_[i]);

        const float width = widthSm_;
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

    heardAudio_ = true;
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

    beginBlock (numSamples);

    const float fs = cfg_.sampleRate;
    float minD = 1.0e9f;
    int shortLine = 0;
    for (int i = 0; i < kLines; ++i)
    {
        const float d = delayNow_[i] > 1.0f ? delayNow_[i] : (float) std::max (1, length_[i]);
        if (d < minD)
        {
            minD = d;
            shortLine = i;
        }
    }
    const float minLineSec = std::max (1.0f, minD) / fs;
    const float targetOnset = cfg_.predelaySeconds + cfg_.handoffSeconds;
    const float predSec = clampf (targetOnset - minLineSec, 1.0f / fs, 0.70f);
    const float maxPred = (float) predMask_ - 4.0f;
    const float predDelay = clampf (predSec * fs, 1.0f, maxPred);
    armPredelay (predDelay);
    const float hadamardScale = 0.25f;
    const int chUse = clampi (nOut, 1, 16);
    const float invFs = 1.0f / std::max (1.0f, fs);
    const float lift = lateTailLift (cfg_.rt60);

    float* pred = predelay_.data();
    int pw = predWrite_;

    for (int n = 0; n < numSamples; ++n)
    {
        tickSmoothers();
        advanceModulation();
        const bool modulate = modDepthNow_ > 1.0e-5f;
        pred[pw] = in[n];
        const float raw = readPredelay (pred, pw);
        const float x = diffuseInject (0, raw) * inputScale_;
        advancePredelayFade();

        float z[kLines];
        for (int i = 0; i < kLines; ++i)
            z[i] = diffuseLong (i, absorb (i, readLine (i, modulate, invFs)));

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
            writeDelay (i, z[i] * hadamardScale + x * inMix_[i]);

        {
            const float bridge = bridgeDrive (pred, pw, predToS_, minD);
            const int rows = surroundCh_ > 0 ? (surroundCh_ < chUse ? surroundCh_ : chUse) : chUse;
            for (int c = 0; c < rows; ++c)
            {
                const float w = surroundCh_ > 0
                    ? surroundW_[(size_t) (c * kLines + shortLine)]
                    : (c == 0 ? outL_[(size_t) shortLine]
                              : (c == 1 ? outR_[(size_t) shortLine] : 0.0f));
                acc[c] += bridge * w;
            }
        }

        for (int c = 0; c < chUse; ++c)
            acc[c] *= lift;
        const float width = widthSm_;
        if (lateWidthHoa_)
            applyLateWidthHoa (acc, chUse, width);
        else
            applyLateWidthBed (acc, chUse, width);

        for (int c = 0; c < chUse; ++c)
            if (out[c] != nullptr)
                out[c][n] = acc[c];

        pw = (pw + 1) & predMask_;
    }

    heardAudio_ = true;
    predWrite_ = pw;
}

void FdnReverb::processSurroundMimo (const float* const* in, int nIn,
                                     float* const* out, int nOut, int numSamples) noexcept
{
    if (in == nullptr || out == nullptr || nIn <= 0 || nOut <= 0 || predelay_.empty())
        return;

    beginBlock (numSamples);

    const float fs = cfg_.sampleRate;
    float minD = 1.0e9f;
    int shortLine = 0;
    for (int i = 0; i < kLines; ++i)
    {
        const float d = delayNow_[i] > 1.0f ? delayNow_[i] : (float) std::max (1, length_[i]);
        if (d < minD)
        {
            minD = d;
            shortLine = i;
        }
    }
    const float minLineSec = std::max (1.0f, minD) / fs;
    const float targetOnset = cfg_.predelaySeconds + cfg_.handoffSeconds;
    const float predSec = clampf (targetOnset - minLineSec, 1.0f / fs, 0.70f);
    const float maxPred = (float) predMask_ - 4.0f;
    const float predDelay = clampf (predSec * fs, 1.0f, maxPred);
    armPredelay (predDelay);
    const float hadamardScale = 0.25f;
    const int chUse = clampi (nOut, 1, 16);
    const int inUse = clampi (nIn, 1, surroundInCh_ > 0 ? surroundInCh_ : nIn);
    const int inRows = clampi (inUse, 1, 16);
    const float invFs = 1.0f / std::max (1.0f, fs);
    const bool haveEnc = surroundInCh_ > 0;
    const float lift = lateTailLift (cfg_.rt60);

    int pw = predWrite_;

    for (int n = 0; n < numSamples; ++n)
    {
        tickSmoothers();
        advanceModulation();
        const bool modulate = modDepthNow_ > 1.0e-5f;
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
                delayed[c] = diffuseInject (c, readPredelay (pred.data(), pw));
            }
            for (int i = 0; i < kLines; ++i)
            {
                float x = 0.0f;
                for (int c = 0; c < inRows; ++c)
                    x += delayed[c] * surroundInW_[(size_t) (c * kLines + i)];
                xLine[i] = x * inputScale_;
            }
        }
        else
        {
            auto& pred0 = hoaPred_[0];
            const float x = pred0.empty() ? 0.0f
                : diffuseInject (0, readPredelay (pred0.data(), pw)) * inputScale_;
            for (int i = 0; i < kLines; ++i)
                xLine[i] = x;
        }

        float z[kLines];
        for (int i = 0; i < kLines; ++i)
            z[i] = diffuseLong (i, absorb (i, readLine (i, modulate, invFs)));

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
            // Encoded HOA already spreads across lines. The all-ones fallback
            // uses the same decorrelated mono inject as stereo.
            const float drive = haveEnc ? xLine[i] : xLine[i] * inMix_[i];
            writeDelay (i, z[i] * hadamardScale + drive);
        }

        {
            auto& pred0 = hoaPred_[0];
            const float bridge = pred0.empty() ? 0.0f
                : bridgeDrive (pred0.data(), pw, predToS_, minD);
            // Encoded HOA: W (channel 0) already carries the omni pressure.
            // bridgeDrive includes the stereo inMix of the short line; undo it
            // and use the W→line weight so the bridge matches that inject.
            const float spatial = haveEnc
                ? (std::abs (inMix_[(size_t) shortLine]) > 1.0e-6f
                       ? surroundInW_[(size_t) shortLine] / inMix_[(size_t) shortLine]
                       : 0.0f)
                : 1.0f;
            const int rows = surroundCh_ > 0 ? (surroundCh_ < chUse ? surroundCh_ : chUse) : chUse;
            for (int c = 0; c < rows; ++c)
            {
                const float w = surroundCh_ > 0
                    ? surroundW_[(size_t) (c * kLines + shortLine)]
                    : (c == 0 ? outL_[(size_t) shortLine]
                              : (c == 1 ? outR_[(size_t) shortLine] : 0.0f));
                acc[c] += bridge * spatial * w;
            }
        }

        for (int c = 0; c < chUse; ++c)
            acc[c] *= lift;
        applyLateWidthHoa (acc, chUse, widthSm_);
        advancePredelayFade();

        for (int c = 0; c < chUse; ++c)
            if (out[c] != nullptr)
                out[c][n] = acc[c];

        pw = (pw + 1) & predMask_;
    }

    heardAudio_ = true;
    predWrite_ = pw;
}

} // namespace fr
