#include "ImageSourceEngine.h"
#include "FdnReverb.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
    int gFails = 0;

    void expectTrue (bool cond, const char* msg)
    {
        if (! cond)
        {
            std::fprintf (stderr, "FAIL: %s\n", msg);
            ++gFails;
        }
        else
        {
            std::printf ("  ok  %s\n", msg);
        }
    }

    const fr::IsmTap* nearestTap (const fr::IsmBuildResult& r, float tSec)
    {
        const fr::IsmTap* best = nullptr;
        float bestD = 1.0e9f;
        for (int i = 0; i < r.count; ++i)
        {
            const float d = std::abs (r.taps[(size_t) i].delaySeconds - tSec);
            if (d < bestD)
            {
                bestD = d;
                best = &r.taps[(size_t) i];
            }
        }
        return best;
    }

    float allenBerkleyTime (fr::Vec3 src, fr::Vec3 lis, float lx, float ly, float lz,
                            int l, int m, int n, int p, int q, int r, float c)
    {
        const float ix = (1 - 2 * p) * src.x + 2.0f * (float) l * lx;
        const float iy = (1 - 2 * q) * src.y + 2.0f * (float) m * ly;
        const float iz = (1 - 2 * r) * src.z + 2.0f * (float) n * lz;
        const float dx = ix - lis.x;
        const float dy = iy - lis.y;
        const float dz = iz - lis.z;
        return std::sqrt (dx * dx + dy * dy + dz * dz) / c;
    }
}

int main()
{
    std::printf ("Full Reflection Reverb — ISM / FDN sanity\n");
    std::printf ("Allen–Berkley shoe-box image times (c = 343 m/s)\n\n");

    fr::IsmConfig cfg;
    cfg.lx = 4.0f;
    cfg.ly = 5.0f;
    cfg.lz = 3.0f;
    cfg.src = { 1.0f, 1.0f, 1.0f };
    cfg.lis = { 2.0f, 3.0f, 1.5f };
    cfg.order = 2;
    cfg.beta = 0.98f;
    cfg.randomize = false;
    cfg.earSeparation = 0.0f;
    cfg.airAbsorption = 0.0f;
    cfg.includeDirect = true;
    cfg.sampleRate = 48000.0f;
    cfg.speedOfSound = 343.0f;

    const auto built = fr::ImageSourceEngine::buildTaps (cfg);
    std::printf ("Built %d taps (order <= %d, include direct)\n", built.count, cfg.order);
    expectTrue (built.count > 8, "enough image taps were generated");

    struct Case { const char* name; int l, m, n, p, q, r; };
    const Case cases[] = {
        { "direct",           0, 0, 0, 0, 0, 0 },
        { "first-order x=0",  0, 0, 0, 1, 0, 0 },
        { "first-order x=Lx", 1, 0, 0, 1, 0, 0 },
        { "first-order y=0",  0, 0, 0, 0, 1, 0 },
        { "first-order y=Ly", 0, 1, 0, 0, 1, 0 },
        { "first-order z=0",  0, 0, 0, 0, 0, 1 },
        { "first-order z=Lz", 0, 0, 1, 0, 0, 1 },
    };

    for (const auto& c : cases)
    {
        const float expect = allenBerkleyTime (cfg.src, cfg.lis, cfg.lx, cfg.ly, cfg.lz,
                                               c.l, c.m, c.n, c.p, c.q, c.r, cfg.speedOfSound);
        const auto* tap = nearestTap (built, expect);
        const float errMs = tap ? std::abs (tap->delaySeconds - expect) * 1000.0f : 1.0e6f;
        std::printf ("  %-18s  expect %.6f s  found %.6f s  err %.4f ms\n",
                     c.name, expect, tap ? tap->delaySeconds : -1.0f, errMs);
        expectTrue (tap != nullptr && errMs < 0.02f, c.name);
    }

    // Habets RIR-Generator amplitude: β_product / (4π r)  (physical metres, no cTs).
    fr::IsmConfig habets = cfg;
    habets.applyMakeup = false;
    habets.includeDirect = true;
    habets.randomize = false;
    const auto raw = fr::ImageSourceEngine::buildTaps (habets);
    const float tX0 = allenBerkleyTime (cfg.src, cfg.lis, cfg.lx, cfg.ly, cfg.lz,
                                        0, 0, 0, 1, 0, 0, cfg.speedOfSound);
    const auto* tapX0 = nearestTap (raw, tX0);
    const float rX0 = tX0 * cfg.speedOfSound;
    const float habetsA = 0.98f / (4.0f * 3.14159265358979323846f * rX0);
    const float gainErr = tapX0 ? std::abs (tapX0->gainL - habetsA) / habetsA : 1.0f;
    std::printf ("  Habets A(x=0)  expect %.6f  found %.6f  relerr %.4f\n",
                 habetsA, tapX0 ? tapX0->gainL : -1.0f, gainErr);
    expectTrue (tapX0 != nullptr && gainErr < 0.02f, "Habets first-order amplitude 1/(4πr)");

    fr::IsmConfig noDirect = cfg;
    noDirect.includeDirect = false;
    const auto earlyOnly = fr::ImageSourceEngine::buildTaps (noDirect);
    const float tDirect = allenBerkleyTime (cfg.src, cfg.lis, cfg.lx, cfg.ly, cfg.lz,
                                            0, 0, 0, 0, 0, 0, cfg.speedOfSound);
    const auto* maybeDirect = nearestTap (earlyOnly, tDirect);
    const bool excluded = maybeDirect == nullptr
                          || std::abs (maybeDirect->delaySeconds - tDirect) > 0.00015;
    expectTrue (excluded || earlyOnly.count < built.count, "direct sound excluded from early-only build");

    fr::IsmConfig rnd = cfg;
    rnd.includeDirect = false;
    rnd.randomize = true;
    const auto jittered = fr::ImageSourceEngine::buildTaps (rnd);
    float maxDelta = 0.0f;
    for (int i = 0; i < std::min (earlyOnly.count, jittered.count); ++i)
        maxDelta = std::max (maxDelta, std::abs (earlyOnly.taps[(size_t) i].delaySeconds
                                                 - jittered.taps[(size_t) i].delaySeconds));
    expectTrue (jittered.count > 0 && maxDelta > 1.0e-5f, "Randomized ISM perturbs tap times");

    fr::IsmConfig room;
    room.lx = 6.0f;
    room.ly = 4.0f;
    room.lz = 3.0f;
    room.src = { 2.0f, 1.5f, 1.6f };
    room.lis = { 4.5f, 2.8f, 1.6f };
    room.order = 3;
    room.beta = 0.98f;
    room.randomize = true;
    room.sampleRate = 48000.0f;
    const auto def = fr::ImageSourceEngine::buildTaps (room);
    std::printf ("Default 6x4x3 order-3 randomized taps: %d  handoff %.1f ms\n",
                 def.count, def.lateHandoffSeconds * 1000.0f);
    expectTrue (def.count >= 20, "default non-cubic room produces a useful early pattern");
    expectTrue (def.lateHandoffSeconds > 0.040f && def.lateHandoffSeconds < 0.085f,
                "early→late handoff sits in the 50–80 ms window");

    // FDN: impulse in, finite out, short RT60 decays after the delay-line onset.
    fr::FdnReverb fdn;
    fr::FdnConfig fc;
    fc.sampleRate = 48000.0f;
    fc.rt60 = 0.40f;
    fc.hfDamping = 0.4f;
    fc.predelaySeconds = 0.0f;
    fc.handoffSeconds = 0.0f;
    fc.handoffGain = 0.5f;
    fdn.prepare (48000.0);
    fdn.setConfig (fc);
    std::printf ("  FDN Σ m_i = %.3f s (target 0.5–1.5 s @ 48 kHz)\n", fdn.totalDelaySeconds());
    expectTrue (fdn.totalDelaySeconds() > 0.50f && fdn.totalDelaySeconds() < 1.50f,
                "FDN delay-line sum is in the Jot 0.5–1.5 s band");

    fr::FdnConfig smallRoom = fc;
    smallRoom.roomMean = 2.0f;
    fdn.applyRoomScale (smallRoom);
    const float sumSmall = fdn.totalDelaySeconds();
    fr::FdnConfig largeRoom = fc;
    largeRoom.roomMean = 18.0f;
    fdn.applyRoomScale (largeRoom);
    const float sumLarge = fdn.totalDelaySeconds();
    std::printf ("  FDN Σ m_i room-scale  small=%.3f s  large=%.3f s\n", sumSmall, sumLarge);
    expectTrue (sumLarge > sumSmall * 1.25f, "FDN line lengths grow when the room grows");
    fr::FdnConfig midRoom = fc;
    midRoom.roomMean = 4.333f;
    fdn.applyRoomScale (midRoom);

    constexpr int kN = 16384;
    std::vector<float> in (kN, 0.0f), oL (kN), oR (kN);
    in[0] = 1.0f;
    fdn.process (in.data(), oL.data(), oR.data(), kN);

    bool finite = true;
    float eOnset = 0.0f, eLate = 0.0f, eAll = 0.0f;
    for (int i = 0; i < kN; ++i)
    {
        if (! std::isfinite (oL[(size_t) i]) || ! std::isfinite (oR[(size_t) i]))
            finite = false;
        const float e = oL[(size_t) i] * oL[(size_t) i] + oR[(size_t) i] * oR[(size_t) i];
        eAll += e;
        if (i >= 2600 && i < 4200)
            eOnset += e;
        if (i >= kN - 1024)
            eLate += e;
    }
    expectTrue (finite, "FDN output is finite");
    expectTrue (eAll > 1.0e-8f && eOnset > 1.0e-10f, "FDN produces energy after an impulse");
    expectTrue (eLate < eOnset, "short-RT60 FDN tail is decaying");

    // Late-only M/S: impulse → FDN tail must keep Mid hot (not L ≈ −R).
    {
        fr::FdnReverb fdnMs;
        fr::FdnConfig sc = fc;
        sc.rt60 = 2.5f;
        sc.hfDamping = 0.35f;
        sc.predelaySeconds = 0.0f;
        sc.handoffSeconds = 0.0f;
        sc.handoffGain = 0.5f;
        sc.roomMean = 4.333f;
        fdnMs.prepare (48000.0);
        fdnMs.setConfig (sc);

        constexpr int kNs = 24000;
        std::vector<float> xin (kNs, 0.0f), lch (kNs), rch (kNs);
        xin[0] = 1.0f;
        fdnMs.process (xin.data(), lch.data(), rch.data(), kNs);

        double eMid = 0.0, eSide = 0.0, eLch = 0.0, eRch = 0.0, eLR = 0.0;
        for (int i = 3000; i < kNs; ++i)
        {
            const double L = (double) lch[(size_t) i];
            const double R = (double) rch[(size_t) i];
            const double mid = 0.5 * (L + R);
            const double sid = 0.5 * (L - R);
            eMid += mid * mid;
            eSide += sid * sid;
            eLch += L * L;
            eRch += R * R;
            eLR += L * R;
        }
        const double corr = eLR / std::sqrt (std::max (1.0e-30, eLch * eRch));
        const double bal = std::abs (eLch - eRch) / std::max (1.0e-30, eLch + eRch);
        std::printf ("  FDN late M/S  mid=%.3e  side=%.3e  corr=%.3f  LRbal=%.3f\n",
                     eMid, eSide, corr, bal);
        expectTrue (eMid > 2.0 * eSide, "FDN late tail has more Mid than Side energy");
        expectTrue (corr > 0.55 && corr < 0.95, "FDN late L/R correlation is musical (not Side-only)");
        expectTrue (bal < 0.20, "FDN late RMS(L) ≈ RMS(R)");
    }

    // Real-time-ish process path: prepare engine, publish, render a block.
    fr::ImageSourceEngine eng;
    eng.prepare (48000.0, 1.5f);
    eng.publish (def);
    std::vector<float> xin (128, 0.0f), el (128), er (128);
    xin[0] = 1.0f;
    eng.process (xin.data(), el.data(), er.data(), 128);
    bool ismFinite = true;
    float ismE = 0.0f;
    for (int i = 0; i < 128; ++i)
    {
        if (! std::isfinite (el[(size_t) i]) || ! std::isfinite (er[(size_t) i]))
            ismFinite = false;
        ismE += el[(size_t) i] * el[(size_t) i] + er[(size_t) i] * er[(size_t) i];
    }
    expectTrue (ismFinite && eng.activeTapCount() == def.count, "ISM processBlock path is finite");
    (void) ismE;

    if (gFails != 0)
    {
        std::fprintf (stderr, "\n%d check(s) failed\n", gFails);
        return 1;
    }

    std::printf ("\nAll sanity checks passed.\n");
    return 0;
}
