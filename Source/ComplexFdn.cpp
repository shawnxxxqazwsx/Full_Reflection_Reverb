#include "ComplexFdn.h"
#include <algorithm>
#include <cmath>

namespace fr {

void ComplexFdn::prepare (double fs)
{
    real_.prepare (fs); imag_.prepare (fs);
    geometryWrite_ = 2; geometryRead_ = 0;
    geometryMiddle_.store (1, std::memory_order_relaxed);
}
void ComplexFdn::reset() noexcept { real_.reset(); imag_.reset(); }
void ComplexFdn::resetStereoOnly() noexcept { real_.resetStereoOnly(); imag_.resetStereoOnly(); }
void ComplexFdn::setConfig (const FdnConfig& c) noexcept { real_.setConfig (c); imag_.setConfig (c); }
void ComplexFdn::applyRoomScale (const FdnConfig& c) noexcept { publishGeometry (c, true); }
void ComplexFdn::queueConfig (const FdnConfig& c) noexcept { publishGeometry (c, false); }
void ComplexFdn::publishGeometry (const FdnConfig& c, bool retune) noexcept
{
    auto& q = geometry_[geometryWrite_]; q.cfg = c; q.retune = retune;
    real_.computeDelayLengths (c, q.length);
    int total = 0; for (int length : q.length) total += length;
    const float seconds = float (total) / std::max (1.f, c.sampleRate);
    real_.totalDelaySecondsSnapshot_.store (seconds, std::memory_order_relaxed);
    imag_.totalDelaySecondsSnapshot_.store (seconds, std::memory_order_relaxed);
    geometryWrite_ = geometryMiddle_.exchange (geometryWrite_ | kGeometryDirty,
                                               std::memory_order_acq_rel) & 3;
}
const ComplexFdn::GeometryUpdate* ComplexFdn::consumeGeometry() noexcept
{
    if ((geometryMiddle_.load (std::memory_order_acquire) & kGeometryDirty) == 0) return nullptr;
    geometryRead_ = geometryMiddle_.exchange (geometryRead_, std::memory_order_acq_rel) & 3;
    return &geometry_[geometryRead_];
}
void ComplexFdn::adoptPendingGeometry() noexcept
{
    if (const auto* q = consumeGeometry()) { real_.adoptQueuedUpdate (*q); imag_.adoptQueuedUpdate (*q); }
}
void ComplexFdn::begin (int n, bool adopt) noexcept
{
    const auto* q = adopt ? consumeGeometry() : nullptr;
    real_.beginBlock (n, q); imag_.beginBlock (n, q);
}
void ComplexFdn::tickTank (const float* driveR, const float* driveI,
                           float br, float bi, float& L, float& R) noexcept
{
    const float invFs = 1.f / real_.cfg_.sampleRate;
    const bool modulate = real_.modDepthNow_ > 1.e-5f;
    float zr[kLines], zi[kLines];
    for (int i = 0; i < kLines; ++i)
    {
        zr[i] = real_.diffuseLong (i, real_.absorb (i, real_.readLine (i, modulate, invFs)));
        zi[i] = imag_.diffuseLong (i, imag_.absorb (i, imag_.readLine (i, modulate, invFs)));
    }
    float mid = 0, side = 0;
    for (int i = 0; i < kLines; ++i)
    {
        const float cm = .5f * (real_.outL_[i] + real_.outR_[i]);
        const float cs = .5f * (real_.outL_[i] - real_.outR_[i]);
        mid += cm * zr[i] - (cs / gamma) * zi[i];
        side += cs * zr[i] + gamma * cm * zi[i];
    }
    const int shortest = real_.shortLine_;
    const float cm = .5f * (real_.outL_[shortest] + real_.outR_[shortest]);
    const float cs = .5f * (real_.outL_[shortest] - real_.outR_[shortest]);
    mid += cm * br - (cs / gamma) * bi;
    side += cs * br + gamma * cm * bi;
    const float lift = lateTailLift (real_.cfg_.rt60);
    mid *= lift; side *= lift * real_.widthSm_;
    L = mid + side; R = mid - side;
    for (int len = 1; len < kLines; len <<= 1)
        for (int i = 0; i < kLines; i += len << 1)
            for (int j = 0; j < len; ++j)
            {
                const float ar = zr[i+j], br2 = zr[i+j+len];
                const float ai = zi[i+j], bi2 = zi[i+j+len];
                zr[i+j] = ar + br2; zr[i+j+len] = ar - br2;
                zi[i+j] = ai + bi2; zi[i+j+len] = ai - bi2;
            }
    for (int i = 0; i < kLines; ++i)
    {
        const float rr = .25f * (rotationCos_ * zr[i] - rotationSin_ * zi[i]);
        const float ii = .25f * (rotationSin_ * zr[i] + rotationCos_ * zi[i]);
        real_.writeDelay (i, rr + (driveR ? driveR[i] : 0.f));
        imag_.writeDelay (i, ii + (driveI ? driveI[i] : 0.f));
    }
}
void ComplexFdn::process (const float* in, float* L, float* R, int n) noexcept
{ processComplex (in, nullptr, L, R, n); }
void ComplexFdn::processComplex (const float* inR, const float* inI,
                                float* L, float* R, int N) noexcept
{
    if (! L || ! R || N <= 0 || real_.predelay_.empty()) return;
    begin (N, true);
    auto* pr = real_.predelay_.data(); auto* pi = imag_.predelay_.data();
    int pw = real_.predWrite_;
    for (int n = 0; n < N; ++n)
    {
        real_.tickSmoothers(); imag_.tickSmoothers();
        real_.advanceModulation(); imag_.advanceModulation();
        pr[pw] = inR ? inR[n] : 0.f; pi[pw] = inI ? inI[n] : 0.f;
        const float xR = real_.diffuseInject (0, real_.readPredelay (pr, pw)) * real_.inputScale_;
        const float xI = imag_.diffuseInject (0, imag_.readPredelay (pi, pw)) * imag_.inputScale_;
        real_.advancePredelayFade(); imag_.advancePredelayFade();
        const float br = real_.bridgeDrive (pr, pw, real_.predToS_, real_.minLineSamples_);
        const float bi = imag_.bridgeDrive (pi, pw, imag_.predToS_, real_.minLineSamples_);
        float dr[kLines], di[kLines];
        for (int i = 0; i < kLines; ++i) { dr[i] = xR * real_.inMix_[i]; di[i] = xI * imag_.inMix_[i]; }
        tickTank (dr, di, br, bi, L[n], R[n]);
        pw = (pw + 1) & real_.predMask_;
    }
    real_.predWrite_ = imag_.predWrite_ = pw;
    real_.heardAudio_ = imag_.heardAudio_ = true;
}
void ComplexFdn::SourceState::reset() noexcept
{
    std::fill (pred.begin(), pred.end(), 0.f); std::fill (velvet.begin(), velvet.end(), 0.f);
    predWrite = velvetWrite = 0; from = to = auxiliary = 0;
    fromGain = 1; auxiliaryGain = 0; fadeLeft = 0;
    primed = heard = steeringPrimed = false; steering.fill (0.f); scale = scaleTarget;
}
void ComplexFdn::prepareSource (SourceState& s) const
{
    s.pred.assign (real_.predelay_.size(), 0.f);
    s.velvet.assign (size_t (real_.velvetHistLen_), 0.f);
    s.fadeLength = std::max (1, int (std::lround (.020f * real_.cfg_.sampleRate)));
    s.reset();
}
void ComplexFdn::setSourceHandoff (SourceState& s, float handoff, float bandEnergy,
                                  float gain, float fade, float takeover) const noexcept
{
    s.handoff = handoff; s.bandEnergy = bandEnergy; s.handoffGain = gain;
    s.fadeSeconds = fade; s.takeover = takeover;
}
void ComplexFdn::armSourcePredelay (SourceState& s, float targetSamples) const noexcept
{
    if (! s.primed || ! s.heard)
    {
        s.from = s.to = targetSamples;
        s.fromGain = 1.0f;
        s.auxiliaryGain = 0.0f;
        s.fadeLeft = 0;
        s.primed = true;
        return;
    }
    s.fadeLength = std::max (1, (int) std::lround (0.020f * std::max (1.0f, real_.cfg_.sampleRate)));
    if (s.fadeLeft > 0 && std::abs (targetSamples - s.to) > 0.5f)
    {
        // Same rule as ErPredelay: a new target must not jump the tap that
        // is already in the blend. Freeze the mix that is playing and fade
        // from that to the new delay.
        const float t = 1.0f - (float) s.fadeLeft / (float) std::max (1, s.fadeLength);
        const float gF = std::cos (t * 1.5707963f);
        const float gT = std::sin (t * 1.5707963f);
        const float wAux = gF * s.auxiliaryGain;
        const float wFrom = gF * s.fromGain;
        const float wTo = gT;
        struct Tap { float d, w; };
        Tap taps[3] = { { s.auxiliary, wAux }, { s.from, wFrom }, { s.to, wTo } };
        if (std::abs (taps[0].w) < std::abs (taps[1].w)) std::swap (taps[0], taps[1]);
        if (std::abs (taps[1].w) < std::abs (taps[2].w)) std::swap (taps[1], taps[2]);
        if (std::abs (taps[0].w) < std::abs (taps[1].w)) std::swap (taps[0], taps[1]);
        if (std::abs (taps[2].w) < 1.0e-4f)
        {
            s.auxiliary = taps[0].d;
            s.auxiliaryGain = taps[0].w;
            s.from = taps[1].d;
            s.fromGain = taps[1].w;
        }
        else
        {
            const float e1 = taps[1].w * taps[1].w;
            const float e2 = taps[2].w * taps[2].w;
            const float es = std::max (1.0e-12f, e1 + e2);
            s.auxiliary = taps[0].d;
            s.auxiliaryGain = taps[0].w;
            s.from = (taps[1].d * e1 + taps[2].d * e2) / es;
            s.fromGain = std::sqrt (es);
        }
        s.to = targetSamples;
        s.fadeLeft = s.fadeLength;
        return;
    }
    if (s.fadeLeft <= 0 && std::abs (targetSamples - s.to) > 0.5f)
    {
        s.from = s.to;
        s.fromGain = 1.0f;
        s.auxiliaryGain = 0.0f;
        s.to = targetSamples;
        s.fadeLeft = s.fadeLength;
    }
    else if (s.fadeLeft <= 0)
    {
        s.to = targetSamples;
    }
}

float ComplexFdn::readSourcePredelay (const SourceState& s) const noexcept

{
    const float* pred = s.pred.data(); const int pw = s.predWrite;
    if (s.fadeLeft <= 0)
        return interpolateLagrange3 (pred, real_.predMask_, (float) pw - s.to);
    const float t = 1.0f - (float) s.fadeLeft / (float) std::max (1, s.fadeLength);
    const float gFrom = std::cos (t * 1.5707963f);
    const float gTo = std::sin (t * 1.5707963f);
    float y = gTo * interpolateLagrange3 (pred, real_.predMask_, (float) pw - s.to);
    if (s.fromGain != 0.0f)
        y += gFrom * s.fromGain * interpolateLagrange3 (pred, real_.predMask_, (float) pw - s.from);
    if (s.auxiliaryGain != 0.0f)
        y += gFrom * s.auxiliaryGain * interpolateLagrange3 (pred, real_.predMask_, (float) pw - s.auxiliary);
    return y;
}

float ComplexFdn::conditionSource (SourceState& s, float input, float& bridge) const noexcept
{
    const float fs = real_.cfg_.sampleRate;
    const float predSec = clampf (real_.cfg_.predelaySeconds + s.handoff
                                  - real_.minLineSamples_ / fs, 1.f / fs, .70f);
    armSourcePredelay (s, clampf (predSec * fs, 1.f, float (real_.predMask_) - 4.f));
    if (s.heard) s.scale += real_.gainSmoothCoeff_ * (s.scaleTarget - s.scale);
    else s.scale = s.scaleTarget;
    s.pred[size_t (s.predWrite)] = input;
    const float raw = readSourcePredelay (s);
    float conditioned = raw;
    if (real_.cfg_.velvet >= .5f && ! s.velvet.empty())
    {
        const int mask = int (s.velvet.size()) - 1;
        s.velvet[size_t (s.velvetWrite)] = raw; conditioned = 0;
        for (int i = 0; i < real_.velvetTankN_; ++i)
            conditioned += real_.velvetSign_[i] * s.velvet[size_t ((s.velvetWrite - real_.velvetAt_[i]) & mask)];
        conditioned /= std::sqrt (float (real_.velvetTankN_));
        s.velvetWrite = (s.velvetWrite + 1) & mask;
    }
    if (s.fadeLeft > 0 && --s.fadeLeft == 0) { s.fromGain = 1; s.auxiliaryGain = 0; }
    bridge = 0;
    if (real_.cfg_.velvet >= .5f && s.takeover >= 0.f)
    {
        const float onset = s.to + real_.minLineSamples_;
        float span = std::min (onset - (real_.cfg_.predelaySeconds + s.takeover) * fs, .040f * fs);
        float start = onset - span;
        if (start < 4.f) { span = onset - 4.f; start = 4.f; }
        if (span >= .004f * fs)
        {
            float y = 0;
            for (int i = 0; i < int (real_.velvetAt_.size()) && float (real_.velvetAt_[i]) < span; ++i)
                y += real_.velvetSign_[i] * interpolateLagrange3 (s.pred.data(), real_.predMask_,
                         float (s.predWrite) - start - float (real_.velvetAt_[i]));
            const int line = real_.shortLine_;
            const float air = real_.gainHi_[line] * real_.gainHf_[line];
            const float gLoop = (1.f - real_.bridgeBlend_) * real_.gain_[line] + real_.bridgeBlend_ * air;
            // The caller supplies the steering coefficient of the shortest line.
            bridge = y / std::sqrt (float (real_.velvetTankN_)) * s.scale * gLoop * 1.35f;
        }
    }
    s.predWrite = (s.predWrite + 1) & real_.predMask_;
    return conditioned * s.scale;
}
void ComplexFdn::processSources (const SourceInput* input, int count, float* L,
                                 float* R, int N, bool adoptGeometry) noexcept
{
    if (! L || ! R || N <= 0 || real_.predelay_.empty()) return;
    begin (N, adoptGeometry);
    for (int c = 0; c < count; ++c)
        if (input[c].state)
        {
            auto& s = *input[c].state;
            const float gain = s.bandEnergy >= 0.f
                ? handoffGainFromEdr (s.handoff + .5f * s.fadeSeconds, s.bandEnergy, real_.cfg_.rt60)
                : s.handoffGain;
            s.scaleTarget = .56f * gain;
            if (! s.steeringPrimed && input[c].steering)
            {
                std::copy_n (input[c].steering, kLines, s.steering.begin());
                s.steeringPrimed = true;
            }
        }
    for (int n = 0; n < N; ++n)
    {
        real_.tickSmoothers(); imag_.tickSmoothers();
        real_.advanceModulation(); imag_.advanceModulation();
        float drive[kLines] {}, bridge = 0;
        for (int c = 0; c < count; ++c)
        {
            const auto& in = input[c];
            if (! in.state || ! in.steering || in.state->pred.empty()) continue;
            float b = 0;
            const float x = conditionSource (*in.state, in.samples ? in.samples[n] : 0.f, b);
            for (int i = 0; i < kLines; ++i)
            {
                // Smooth geometry edits without changing any room feedback state.
                // Static columns retain their exact norm; moving columns take a
                // convex path, with no signal-dependent normalization or gain.
                auto& weight = in.state->steering[size_t (i)];
                weight += real_.gainSmoothCoeff_ * (in.steering[i] - weight);
                drive[i] += x * weight;
            }
            bridge += b * in.state->steering[size_t (real_.shortLine_)];
        }
        tickTank (drive, nullptr, bridge, 0.f, L[n], R[n]);
    }
    for (int c = 0; c < count; ++c) if (input[c].state) input[c].state->heard = true;
    real_.heardAudio_ = imag_.heardAudio_ = true;
}
void ComplexFdn::referenceInjection (float* weights) const noexcept
{ if (weights) std::copy (real_.inMix_.begin(), real_.inMix_.end(), weights); }
std::size_t ComplexFdn::allocatedTankBytes() const noexcept
{
    std::size_t bytes = 2 * sizeof (FdnReverb);
    for (const auto* tank : { &real_, &imag_ })
    {
        for (const auto& line : tank->lines_) bytes += line.capacity() * sizeof (float);
        bytes += tank->predelay_.capacity() * sizeof (float) + tank->velvetHist_.capacity() * sizeof (float);
        for (const auto& pred : tank->hoaPred_) bytes += pred.capacity() * sizeof (float);
    }
    return bytes;
}
std::size_t ComplexFdn::allocatedSourceBytes (const SourceState& s) const noexcept
{ return sizeof (s) + (s.pred.capacity() + s.velvet.capacity()) * sizeof (float); }
} // namespace fr
