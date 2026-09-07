#include "ImageSourceEngine.h"

#include <cmath>

namespace fr {

namespace {

Vec3 clampInside (Vec3 p, float lx, float ly, float lz, float margin) noexcept
{
    p.x = clampf (p.x, margin, std::max (margin, lx - margin));
    p.y = clampf (p.y, margin, std::max (margin, ly - margin));
    p.z = clampf (p.z, margin, std::max (margin, lz - margin));
    return p;
}

float dist3 (float x, float y, float z, float ox, float oy, float oz) noexcept
{
    const float dx = x - ox;
    const float dy = y - oy;
    const float dz = z - oz;
    return std::sqrt (dx * dx + dy * dy + dz * dz);
}

} // namespace

IsmBuildResult ImageSourceEngine::buildTaps (const IsmConfig& raw)
{
    IsmBuildResult out;
    IsmConfig cfg = raw;

    cfg.lx = clampf (cfg.lx, 1.5f, 30.0f);
    cfg.ly = clampf (cfg.ly, 1.5f, 30.0f);
    cfg.lz = clampf (cfg.lz, 1.5f, 20.0f);
    cfg.order = clampi (cfg.order, 1, 5);
    cfg.beta = clampf (cfg.beta, 0.50f, 0.999f);
    cfg.speedOfSound = clampf (cfg.speedOfSound, 300.0f, 400.0f);
    cfg.sampleRate = clampf (cfg.sampleRate, 22050.0f, 192000.0f);
    cfg.airAbsorption = clampf (cfg.airAbsorption, 0.0f, 0.02f);

    const float margin = 0.05f;
    cfg.src = clampInside (cfg.src, cfg.lx, cfg.ly, cfg.lz, margin);
    cfg.lis = clampInside (cfg.lis, cfg.lx, cfg.ly, cfg.lz, margin);

    const float halfEar = 0.5f * clampf (cfg.earSeparation, 0.0f, 0.40f);
    float earLx = clampf (cfg.lis.x - halfEar, margin, cfg.lx - margin);
    float earRx = clampf (cfg.lis.x + halfEar, margin, cfg.lx - margin);

    const int N = cfg.order;
    const float c = cfg.speedOfSound;
    const float fs = cfg.sampleRate;
    const float inv4pi = 1.0f / (4.0f * kPi);
    // De Sena Randomized Image Method: ~8 cm positional jitter (once per geometry).
    const float jitterM = cfg.randomize ? 0.08f : 0.0f;

    std::array<IsmTap, IsmBuildResult::kMaxTaps> scratch {};
    int nTaps = 0;

    for (int l = -N; l <= N; ++l)
    {
        for (int m = -N; m <= N; ++m)
        {
            for (int n = -N; n <= N; ++n)
            {
                for (int p = 0; p <= 1; ++p)
                {
                    for (int q = 0; q <= 1; ++q)
                    {
                        for (int r = 0; r <= 1; ++r)
                        {
                            const int hitsX0 = std::abs (l - p);
                            const int hitsXL = std::abs (l);
                            const int hitsY0 = std::abs (m - q);
                            const int hitsYW = std::abs (m);
                            const int hitsZ0 = std::abs (n - r);
                            const int hitsZH = std::abs (n);
                            const int order = hitsX0 + hitsXL + hitsY0 + hitsYW + hitsZ0 + hitsZH;

                            if (order > N)
                                continue;
                            if (order == 0 && ! cfg.includeDirect)
                                continue;

                            float ix = (1 - 2 * p) * cfg.src.x + 2.0f * (float) l * cfg.lx;
                            float iy = (1 - 2 * q) * cfg.src.y + 2.0f * (float) m * cfg.ly;
                            float iz = (1 - 2 * r) * cfg.src.z + 2.0f * (float) n * cfg.lz;

                            // De Sena RIM: jitter image *position* by ~0.08 m once per geometry.
                            if (cfg.randomize)
                            {
                                const uint32_t h = hash6 (l, m, n, p, q, r, cfg.seed);
                                ix += hashToSigned (h) * jitterM;
                                iy += hashToSigned (hashU32 (h ^ 0x9e3779b9u)) * jitterM;
                                iz += hashToSigned (hashU32 (h ^ 0x85ebca6bu)) * jitterM;
                            }

                            const float rL = std::max (0.05f, dist3 (ix, iy, iz, earLx, cfg.lis.y, cfg.lis.z));
                            const float rR = std::max (0.05f, dist3 (ix, iy, iz, earRx, cfg.lis.y, cfg.lis.z));

                            // Habets / Allen–Berkley per-wall product (equal β on all six faces).
                            const float betaProd = std::pow (cfg.beta, (float) hitsX0)
                                                 * std::pow (cfg.beta, (float) hitsXL)
                                                 * std::pow (cfg.beta, (float) hitsY0)
                                                 * std::pow (cfg.beta, (float) hitsYW)
                                                 * std::pow (cfg.beta, (float) hitsZ0)
                                                 * std::pow (cfg.beta, (float) hitsZH);
                            const float airL = std::exp (-cfg.airAbsorption * rL);
                            const float airR = std::exp (-cfg.airAbsorption * rR);

                            IsmTap tap;
                            tap.order = order;
                            tap.delaySeconds = 0.5f * (rL + rR) / c;
                            packLagrange3 (std::max (1.0f, (rL / c) * fs), tap.delayIntL, tap.hL);
                            packLagrange3 (std::max (1.0f, (rR / c) * fs), tap.delayIntR, tap.hR);
                            tap.gainL = betaProd * airL * inv4pi / rL;
                            tap.gainR = betaProd * airR * inv4pi / rR;

                            if (std::abs (tap.gainL) + std::abs (tap.gainR) < 1.0e-6f)
                                continue;

                            if (nTaps < IsmBuildResult::kMaxTaps)
                            {
                                scratch[(size_t) nTaps] = tap;
                                ++nTaps;
                            }
                            else
                            {
                                int weakest = 0;
                                float weakestE = scratch[0].gainL * scratch[0].gainL
                                                 + scratch[0].gainR * scratch[0].gainR;
                                for (int i = 1; i < IsmBuildResult::kMaxTaps; ++i)
                                {
                                    const float e = scratch[(size_t) i].gainL * scratch[(size_t) i].gainL
                                                    + scratch[(size_t) i].gainR * scratch[(size_t) i].gainR;
                                    if (e < weakestE)
                                    {
                                        weakestE = e;
                                        weakest = i;
                                    }
                                }

                                const float eNew = tap.gainL * tap.gainL + tap.gainR * tap.gainR;
                                if (eNew > weakestE)
                                    scratch[(size_t) weakest] = tap;
                            }
                        }
                    }
                }
            }
        }
    }

    float energy = 0.0f;
    float tMax = 0.0f;

    for (int i = 0; i < nTaps; ++i)
    {
        const auto& t = scratch[(size_t) i];
        energy += t.gainL * t.gainL + t.gainR * t.gainR;
        tMax = std::max (tMax, t.delaySeconds);
    }

    if (cfg.applyMakeup)
    {
        const float makeup = 10.0f;
        float peak = 0.0f;
        for (int i = 0; i < nTaps; ++i)
        {
            scratch[(size_t) i].gainL *= makeup;
            scratch[(size_t) i].gainR *= makeup;
            peak = std::max (peak, std::max (std::abs (scratch[(size_t) i].gainL),
                                             std::abs (scratch[(size_t) i].gainR)));
        }
        if (peak > 0.85f)
        {
            const float s = 0.85f / peak;
            for (int i = 0; i < nTaps; ++i)
            {
                scratch[(size_t) i].gainL *= s;
                scratch[(size_t) i].gainR *= s;
            }
            energy *= s * s;
        }
        else
        {
            energy *= makeup * makeup;
        }
    }

    // Early→late split ~50–80 ms with a 12 ms equal-power crossfade (cos).
    const float tMix = clampf (0.050f + 0.30f * std::min (tMax, 0.10f), 0.050f, 0.080f);
    const float fade = 0.012f;
    const float fade0 = tMix - 0.5f * fade;
    float fadeEnergy = 0.0f;

    int kept = 0;
    for (int i = 0; i < nTaps; ++i)
    {
        auto tap = scratch[(size_t) i];
        const float x = clampf ((tap.delaySeconds - fade0) / fade, 0.0f, 1.0f);
        const float w = std::cos (x * kPi * 0.5f);
        tap.gainL *= w;
        tap.gainR *= w;
        if (x > 0.0f && x < 1.0f)
            fadeEnergy += tap.gainL * tap.gainL + tap.gainR * tap.gainR;
        if (w < 0.02f)
            continue;
        scratch[(size_t) kept] = tap;
        ++kept;
    }
    nTaps = kept;

    out.count = nTaps;
    out.taps = scratch;
    out.maxDelaySeconds = tMax;
    out.energy = energy;
    out.lateHandoffSeconds = fade0;

    // Match EDR at t_mix: pressure ~ 10^(-3 t / T60); use fade-window energy as the local envelope.
    const float decay = std::pow (10.0f, -3.0f * tMix / 2.5f);
    out.lateHandoffGain = clampf (0.14f * decay + 0.35f * std::sqrt (fadeEnergy + 1.0e-8f),
                                 0.06f, 0.55f);
    return out;
}

void ImageSourceEngine::prepare (double sampleRate, float maxDelaySeconds)
{
    sampleRate_ = (float) sampleRate;
    const int need = nextPowerOfTwo ((int) std::ceil (std::max (0.25f, maxDelaySeconds) * sampleRate_) + 8);
    delay_.assign ((size_t) need, 0.0f);
    delayMask_ = need - 1;
    writePos_ = 0;
    banks_[0] = {};
    banks_[1] = {};
    publishedIndex_.store (0, std::memory_order_relaxed);
    publishedGen_.store (0, std::memory_order_relaxed);
    audioGen_.store (0, std::memory_order_relaxed);
    writeBank_ = 1;
}

void ImageSourceEngine::reset() noexcept
{
    std::fill (delay_.begin(), delay_.end(), 0.0f);
    writePos_ = 0;
}

void ImageSourceEngine::publish (const IsmBuildResult& built) noexcept
{
    const uint32_t live = publishedGen_.load (std::memory_order_acquire);
    int spins = 0;
    while (audioGen_.load (std::memory_order_acquire) != live && spins < 4000)
    {
        ++spins;
    }

    banks_[writeBank_] = built;
    publishedIndex_.store (writeBank_, std::memory_order_release);
    publishedGen_.store (live + 1, std::memory_order_release);
    writeBank_ = 1 - writeBank_;
}

void ImageSourceEngine::process (const float* in, float* outL, float* outR, int numSamples) noexcept
{
    if (delay_.empty() || in == nullptr || outL == nullptr || outR == nullptr)
        return;

    const int idx = publishedIndex_.load (std::memory_order_acquire);
    const auto& bank = banks_[idx];
    audioGen_.store (publishedGen_.load (std::memory_order_acquire), std::memory_order_release);

    float* buf = delay_.data();
    const int mask = delayMask_;
    int w = writePos_;
    const int nTaps = bank.count;
    const float maxDelay = (float) mask - 4.0f;

    for (int n = 0; n < numSamples; ++n)
    {
        buf[w] = in[n];

        float accL = 0.0f;
        float accR = 0.0f;

        for (int t = 0; t < nTaps; ++t)
        {
            const auto& tap = bank.taps[(size_t) t];
            const int dL = clampi (tap.delayIntL, 1, (int) maxDelay - 2);
            const int dR = clampi (tap.delayIntR, 1, (int) maxDelay - 2);
            accL += applyLagrange3 (buf, mask, w, dL, tap.hL) * tap.gainL;
            accR += applyLagrange3 (buf, mask, w, dR, tap.hR) * tap.gainR;
        }

        outL[n] = accL;
        outR[n] = accR;
        w = (w + 1) & mask;
    }

    writePos_ = w;
}

int ImageSourceEngine::activeTapCount() const noexcept
{
    const int idx = publishedIndex_.load (std::memory_order_acquire);
    return banks_[idx].count;
}

float ImageSourceEngine::publishedHandoffSeconds() const noexcept
{
    const int idx = publishedIndex_.load (std::memory_order_acquire);
    return banks_[idx].lateHandoffSeconds;
}

float ImageSourceEngine::publishedHandoffGain() const noexcept
{
    const int idx = publishedIndex_.load (std::memory_order_acquire);
    return banks_[idx].lateHandoffGain;
}

} // namespace fr
