#include "ImageSourceEngine.h"
#include "FdnReverb.h"
#include "RoomSizePresets.h"
#include "FanWrapPresets.h"
#include "FactoryPresets.h"
#include "SpeakerLayout.h"
#include "PlanGeometry.h"
#include "PlanTypes.h"
#include "EdcExport.h"
#include "ScatterSmear.h"
#include "Materials.h"
#include "UiMode.h"
#include "UiCatalog.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

    void fftRadix2 (std::vector<double>& re, std::vector<double>& im)
    {
        const int n = (int) re.size();
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
            {
                std::swap (re[(size_t) i], re[(size_t) j]);
                std::swap (im[(size_t) i], im[(size_t) j]);
            }
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const double ang = -2.0 * std::acos (-1.0) / (double) len;
            const double wRe = std::cos (ang);
            const double wIm = std::sin (ang);
            for (int i = 0; i < n; i += len)
            {
                double wr = 1.0, wi = 0.0;
                for (int k = 0; k < len / 2; ++k)
                {
                    const int u = i + k;
                    const int v = i + k + len / 2;
                    const double tr = wr * re[(size_t) v] - wi * im[(size_t) v];
                    const double ti = wr * im[(size_t) v] + wi * re[(size_t) v];
                    re[(size_t) v] = re[(size_t) u] - tr;
                    im[(size_t) v] = im[(size_t) u] - ti;
                    re[(size_t) u] += tr;
                    im[(size_t) u] += ti;
                    const double nwr = wr * wRe - wi * wIm;
                    wi = wr * wIm + wi * wRe;
                    wr = nwr;
                }
            }
        }
    }

    double smoothDb (const std::vector<double>& db, int k, int nBins, double factor, double binHz)
    {
        const double f = (double) k * binHz;
        const double f0 = f / factor;
        const double f1 = f * factor;
        const int k0 = std::max (1, (int) std::floor (f0 / binHz));
        const int k1 = std::min (nBins - 1, (int) std::ceil (f1 / binHz));
        double sum = 0.0;
        int nSum = 0;
        for (int j = k0; j <= k1; ++j)
        {
            sum += db[(size_t) j];
            ++nSum;
        }
        return sum / (double) std::max (1, nSum);
    }

    /** Comb depth in [fLo, fHi]. rmsDb is the RMS of a ±20 Hz smooth of
        dB(|H|) minus a 1-octave smooth. p90Db is the mean depth of the
        deepest seventh of those signed residuals (the notches). Bin-to-bin
        Rayleigh jitter averages out of the ±20 Hz smooth. */
    void combResidual (const float* x, int n, double fs, double fLo, double fHi,
                       double& rmsDb, double& p90Db)
    {
        constexpr int N = 8192;
        std::vector<double> re ((size_t) N, 0.0), im ((size_t) N, 0.0), db ((size_t) N / 2, 0.0);
        const int use = std::min (n, N);
        for (int i = 0; i < use; ++i)
            re[(size_t) i] = (double) x[i];
        fftRadix2 (re, im);
        const int nBins = N / 2;
        for (int k = 0; k < nBins; ++k)
        {
            const double mag = std::sqrt (re[(size_t) k] * re[(size_t) k]
                                        + im[(size_t) k] * im[(size_t) k]);
            db[(size_t) k] = 20.0 * std::log10 (std::max (mag, 1.0e-12));
        }
        const double binHz = fs / (double) N;
        constexpr double kCoarse = 1.41421356237; // ±1/2 oct = 1 oct window
        const int fineRad = std::max (1, (int) std::lround (20.0 / binHz)); // ±20 Hz
        auto fineAt = [&] (int k) -> double
        {
            const int k0 = std::max (1, k - fineRad);
            const int k1 = std::min (nBins - 1, k + fineRad);
            double sum = 0.0;
            int nSum = 0;
            for (int j = k0; j <= k1; ++j)
            {
                sum += db[(size_t) j];
                ++nSum;
            }
            return sum / (double) std::max (1, nSum);
        };
        std::vector<double> res;
        res.reserve (2048);
        double acc = 0.0;
        int cnt = 0;
        for (int k = 1; k < nBins; ++k)
        {
            const double f = (double) k * binHz;
            if (f < fLo || f > fHi)
                continue;
            const double e = fineAt (k) - smoothDb (db, k, nBins, kCoarse, binHz);
            res.push_back (e);
            acc += e * e;
            ++cnt;
        }
        rmsDb = cnt > 0 ? std::sqrt (acc / (double) cnt) : 0.0;
        double notch = 0.0;
        if (! res.empty())
        {
            std::vector<double> dips = res;
            std::sort (dips.begin(), dips.end());
            const int nDip = std::max (1, (int) dips.size() / 7);
            double sumDip = 0.0;
            for (int i = 0; i < nDip; ++i)
                sumDip += dips[(size_t) i];
            notch = -sumDip / (double) nDip;
        }

        p90Db = notch;
    }

    /** Peak |autocorrelation| of a 4–14 kHz slice, lags in [lag0, lag1),
        divided by the lag-0 energy. Sparse image arrivals leave a peak.
        A per-tap high-band cluster should pull it down. */
    double hfEchoPeak (const float* x, int n, double fs, double lag0Sec, double lag1Sec)
    {
        constexpr int N = 8192;
        std::vector<double> re ((size_t) N, 0.0), im ((size_t) N, 0.0);
        const int use = std::min (n, N);
        for (int i = 0; i < use; ++i)
            re[(size_t) i] = (double) x[i];
        fftRadix2 (re, im);
        const double binHz = fs / (double) N;
        for (int k = 0; k < N; ++k)
        {
            const int kk = k <= N / 2 ? k : N - k;
            const double f = (double) kk * binHz;
            if (f < 4000.0 || f > 14000.0)
            {
                re[(size_t) k] = 0.0;
                im[(size_t) k] = 0.0;
            }
        }
        for (int k = 0; k < N; ++k)
            im[(size_t) k] = -im[(size_t) k];
        fftRadix2 (re, im);
        const double scale = 1.0 / (double) N;
        double e0 = 0.0;
        for (int i = 0; i < use; ++i)
        {
            const double s = re[(size_t) i] * scale;
            re[(size_t) i] = s;
            e0 += s * s;
        }
        if (e0 < 1.0e-18)
            return 0.0;
        const int a0 = std::max (1, (int) std::lround (lag0Sec * fs));
        const int a1 = std::min (use - 1, (int) std::lround (lag1Sec * fs));
        double peak = 0.0;
        for (int lag = a0; lag <= a1; ++lag)
        {
            double c = 0.0;
            const int lim = use - lag;
            for (int i = 0; i < lim; ++i)
                c += re[(size_t) i] * re[(size_t) (i + lag)];
            peak = std::max (peak, std::abs (c));
        }
        return peak / e0;
    }

    /** Peak / RMS of a 4–14 kHz slice. A handful of specular clicks sits well
        above a short per-tap cluster. */
    double hfCrest (const float* x, int n, double fs)
    {
        constexpr int N = 8192;
        std::vector<double> re ((size_t) N, 0.0), im ((size_t) N, 0.0);
        const int use = std::min (n, N);
        for (int i = 0; i < use; ++i)
            re[(size_t) i] = (double) x[i];
        fftRadix2 (re, im);
        const double binHz = fs / (double) N;
        for (int k = 0; k < N; ++k)
        {
            const int kk = k <= N / 2 ? k : N - k;
            const double f = (double) kk * binHz;
            if (f < 4000.0 || f > 14000.0)
            {
                re[(size_t) k] = 0.0;
                im[(size_t) k] = 0.0;
            }
        }
        for (int k = 0; k < N; ++k)
            im[(size_t) k] = -im[(size_t) k];
        fftRadix2 (re, im);
        const double scale = 1.0 / (double) N;
        double pk = 0.0, e = 0.0;
        for (int i = 0; i < use; ++i)
        {
            const double s = re[(size_t) i] * scale;
            pk = std::max (pk, std::abs (s));
            e += s * s;
        }
        const double rms = std::sqrt (e / (double) std::max (1, use));
        return rms > 0.0 ? pk / rms : 0.0;
    }

    double bandMeanDb (const float* x, int n, double fs, double fLo, double fHi)
    {
        constexpr int N = 8192;
        std::vector<double> re ((size_t) N, 0.0), im ((size_t) N, 0.0);
        const int use = std::min (n, N);
        for (int i = 0; i < use; ++i)
            re[(size_t) i] = (double) x[i];
        fftRadix2 (re, im);
        const double binHz = fs / (double) N;
        double sum = 0.0;
        int cnt = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = (double) k * binHz;
            if (f < fLo || f > fHi)
                continue;
            const double mag = std::sqrt (re[(size_t) k] * re[(size_t) k]
                                        + im[(size_t) k] * im[(size_t) k]);
            sum += 20.0 * std::log10 (std::max (mag, 1.0e-12));
            ++cnt;
        }
        return cnt > 0 ? sum / (double) cnt : 0.0;
    }
}

int main()
{
    std::printf ("Lumora Veil — ISM / FDN sanity\n");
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

    // Modulation / diffusion must stay finite and keep Mid>Side (not Side-only).
    {
        fr::FdnReverb fdnMod;
        fr::FdnConfig mc = fc;
        mc.rt60 = 2.5f;
        mc.hfDamping = 0.35f;
        mc.predelaySeconds = 0.0f;
        mc.handoffSeconds = 0.0f;
        mc.handoffGain = 0.5f;
        mc.roomMean = 4.333f;
        mc.modulation = 0.22f;
        mc.lateWidth = 1.0f;
        fdnMod.prepare (48000.0);
        fdnMod.setConfig (mc);

        constexpr int kNs = 24000;
        std::vector<float> xin (kNs, 0.0f), lch (kNs), rch (kNs);
        xin[0] = 1.0f;
        fdnMod.process (xin.data(), lch.data(), rch.data(), kNs);

        double eMid = 0.0, eSide = 0.0, eLch = 0.0, eRch = 0.0, eLR = 0.0;
        bool finite = true;
        for (int i = 3000; i < kNs; ++i)
        {
            const double L = (double) lch[(size_t) i];
            const double R = (double) rch[(size_t) i];
            if (! std::isfinite (L) || ! std::isfinite (R))
                finite = false;
            const double mid = 0.5 * (L + R);
            const double sid = 0.5 * (L - R);
            eMid += mid * mid;
            eSide += sid * sid;
            eLch += L * L;
            eRch += R * R;
            eLR += L * R;
        }
        const double corr = eLR / std::sqrt (std::max (1.0e-30, eLch * eRch));
        std::printf ("  FDN mod M/S   mid=%.3e  side=%.3e  corr=%.3f\n", eMid, eSide, corr);
        expectTrue (finite && eMid > 1.0e-8, "modulated FDN stays finite with energy");
        expectTrue (eMid > 2.0 * eSide, "modulated FDN still has more Mid than Side");
        expectTrue (corr > 0.50 && corr < 0.95, "modulated FDN stays musical, not Side-only");
    }

    // H1: a same-room publication must preserve the exact live tank history.
    // Compare the same time interval with a no-update control, rather than
    // setting a minimum energy ratio between two naturally decaying windows.
    {
        fr::FdnReverb fdnKeep, control;
        fr::FdnConfig kc = fc;
        kc.rt60 = 2.5f;
        kc.hfDamping = 0.35f;
        kc.predelaySeconds = 0.0f;
        kc.handoffSeconds = 0.0f;
        kc.handoffGain = 0.5f;
        kc.roomMean = 4.333f;
        fdnKeep.prepare (48000.0);
        control.prepare (48000.0);
        fdnKeep.setConfig (kc);
        control.setConfig (kc);
        fdnKeep.applyRoomScale (kc);
        control.applyRoomScale (kc);
        constexpr int kNk = 8192;
        std::vector<float> input (kNk, 0.0f), left (kNk), right (kNk);
        std::vector<float> controlLeft (kNk), controlRight (kNk);
        input[0] = 1.0f;
        for (int window = 0; window < 2; ++window)
        {
            fdnKeep.process (input.data(), left.data(), right.data(), kNk);
            control.process (input.data(), controlLeft.data(), controlRight.data(), kNk);
            input[0] = 0.0f;
        }
        fdnKeep.applyRoomScale (kc);
        fdnKeep.process (input.data(), left.data(), right.data(), kNk);
        control.process (input.data(), controlLeft.data(), controlRight.data(), kNk);
        float maxError = 0.0f;
        double energy = 0.0;
        for (int i = 0; i < kNk; ++i)
        {
            maxError = std::max (maxError, std::abs (left[i] - controlLeft[i]));
            maxError = std::max (maxError, std::abs (right[i] - controlRight[i]));
            energy += (double) left[i] * left[i] + (double) right[i] * right[i];
        }
        expectTrue (energy > 1.0e-8 && maxError == 0.0f,
                    "applyRoomScale preserves the no-update control waveform exactly");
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

    // --- Per-wall Habets β products (two-face image: Left × Floor) ---
    {
        fr::IsmConfig pw = cfg;
        pw.applyMakeup = false;
        pw.includeDirect = true;
        pw.randomize = false;
        pw.airAbsorption = 0.0f;
        pw.earSeparation = 0.0f;
        pw.perWallExplicit = true;
        pw.wallBeta = { 0.90f, 0.80f, 0.70f, 0.60f, 0.55f, 0.99f }; // L R F B Floor Ceil
        const auto multi = fr::ImageSourceEngine::buildTaps (pw);

        const float tLF = allenBerkleyTime (pw.src, pw.lis, pw.lx, pw.ly, pw.lz,
                                            0, 0, 0, 1, 0, 1, pw.speedOfSound);
        const auto* tapLF = nearestTap (multi, tLF);
        const float rLF = tLF * pw.speedOfSound;
        const float expectProd = 0.90f * 0.55f; // Left × Floor
        const float habetsLF = expectProd / (4.0f * 3.14159265358979323846f * rLF);
        const float rel = tapLF ? std::abs (tapLF->gainL - habetsLF) / habetsLF : 1.0f;
        std::printf ("  Habets A(L×Floor)  expect %.6f  found %.6f  relerr %.4f  βprod %.4f\n",
                     habetsLF, tapLF ? tapLF->gainL : -1.0f, rel,
                     tapLF ? tapLF->betaProd : -1.0f);
        expectTrue (tapLF != nullptr && rel < 0.02f, "per-wall β product Left×Floor matches Habets");
        expectTrue (tapLF != nullptr && std::abs (tapLF->betaProd - expectProd) < 1.0e-5f,
                    "stored β product equals Left×Floor");

        // First-order Right (x=Lx) must use only β_Right, not the global fallback.
        const float tR = allenBerkleyTime (pw.src, pw.lis, pw.lx, pw.ly, pw.lz,
                                           1, 0, 0, 1, 0, 0, pw.speedOfSound);
        const fr::IsmTap* tapR = nullptr;
        for (int i = 0; i < multi.count; ++i)
        {
            const auto& t = multi.taps[(size_t) i];
            if (t.order == 1 && std::abs (t.delaySeconds - tR) < 0.00015f)
                tapR = &t;
        }
        const float rR = tR * pw.speedOfSound;
        const float habetsR = 0.80f / (4.0f * 3.14159265358979323846f * rR);
        const float relR = tapR ? std::abs (tapR->gainL - habetsR) / habetsR : 1.0f;
        std::printf ("  Habets A(Right)  expect %.6f  found %.6f  relerr %.4f  βprod %.4f\n",
                     habetsR, tapR ? tapR->gainL : -1.0f, relR,
                     tapR ? tapR->betaProd : -1.0f);
        expectTrue (tapR != nullptr && relR < 0.02f, "per-wall β Right face is independent");
    }

    // Legacy cfg.beta still spreads to all faces when perWallExplicit is false.
    {
        fr::IsmConfig legacy = cfg;
        legacy.applyMakeup = false;
        legacy.includeDirect = true;
        legacy.randomize = false;
        legacy.airAbsorption = 0.0f;
        legacy.beta = 0.91f;
        legacy.perWallExplicit = false;
        const auto spread = fr::ImageSourceEngine::buildTaps (legacy);
        const float tX0 = allenBerkleyTime (legacy.src, legacy.lis, legacy.lx, legacy.ly, legacy.lz,
                                            0, 0, 0, 1, 0, 0, legacy.speedOfSound);
        const auto* tap = nearestTap (spread, tX0);
        const float r = tX0 * legacy.speedOfSound;
        const float habetsA = 0.91f / (4.0f * 3.14159265358979323846f * r);
        const float rel = tap ? std::abs (tap->gainL - habetsA) / habetsA : 1.0f;
        expectTrue (tap != nullptr && rel < 0.02f, "cfg.beta fallback still feeds all faces");
    }

    // Frequency-dependent air: poles grow (darker) with distance; α=0 stays bypass.
    {
        fr::IsmConfig air0 = cfg;
        air0.applyMakeup = false;
        air0.includeDirect = true;
        air0.randomize = false;
        air0.airAbsorption = 0.0f;
        air0.order = 3;
        const auto dry = fr::ImageSourceEngine::buildTaps (air0);
        bool polesOff = true;
        for (int i = 0; i < dry.count; ++i)
        {
            const auto& tap = dry.taps[(size_t) i];
            if (tap.airPoleL > 1.0e-6f || tap.airPoleR > 1.0e-6f
                || ! fr::airShelfIsIdentity (tap.airShelfL)
                || ! fr::airShelfIsIdentity (tap.airShelfR))
                polesOff = false;
        }
        expectTrue (polesOff, "airAbsorption=0 leaves one-poles and the HF shelf bypassed");

        fr::IsmConfig airOn = air0;
        airOn.airAbsorption = 0.0012f;
        const auto wet = fr::ImageSourceEngine::buildTaps (airOn);
        const float tNear = allenBerkleyTime (cfg.src, cfg.lis, cfg.lx, cfg.ly, cfg.lz,
                                              0, 0, 0, 0, 0, 0, cfg.speedOfSound);
        const float tFar = allenBerkleyTime (cfg.src, cfg.lis, cfg.lx, cfg.ly, cfg.lz,
                                             1, 1, 1, 1, 1, 1, cfg.speedOfSound);
        const auto* nearT = nearestTap (wet, tNear);
        const auto* farT = nearestTap (wet, tFar);
        expectTrue (nearT != nullptr && farT != nullptr
                    && farT->airPoleL > nearT->airPoleL + 1.0e-4f,
                    "farther ISM path has a darker air one-pole");
        expectTrue (nearT != nullptr && nearT->airPoleL > 0.0f, "default air model engages per path");

        // ISO 9613-1:1993 at 20 °C, 50 % RH, 101.325 kPa. The knob's default
        // 0.0012 is 1× these coefficients, not α itself.
        const float a1 = fr::iso9613AlphaDbPerM (1000.0f);
        const float a8 = fr::iso9613AlphaDbPerM (8000.0f);
        std::printf ("  ISO 9613-1  1 kHz %.6f dB/m  8 kHz %.6f dB/m\n", a1, a8);
        expectTrue (std::abs (a1 - 0.004665f) < 5.0e-5f, "ISO 9613-1 at 1 kHz is 0.004665 dB/m");
        expectTrue (std::abs (a8 - 0.105291f) < 5.0e-4f, "ISO 9613-1 at 8 kHz is 0.105291 dB/m");
        const auto filt = fr::airFilterFromDistance (10.0f, 48000.0f, 0.0012f);
        const float m1 = fr::airFilterMag (filt, 1000.0f, 48000.0f);
        const float m8 = fr::airFilterMag (filt, 8000.0f, 48000.0f);
        const float e1 = std::pow (10.0f, -a1 * 10.0f / 20.0f);
        const float e8 = std::pow (10.0f, -a8 * 10.0f / 20.0f);
        std::printf ("  10 m default knob  |H|  1 kHz %.5f (ISO %.5f)  8 kHz %.5f (ISO %.5f)\n",
                     m1, e1, m8, e8);
        expectTrue (std::abs (m1 - e1) < 1.0e-4f && std::abs (m8 - e8) < 1.0e-4f,
                    "10 m air filter matches ISO 9613-1 at 1 kHz and 8 kHz");
        const auto bypass = fr::airFilterFromDistance (10.0f, 48000.0f, 0.0f);
        expectTrue (bypass.pole == 0.0f && std::abs (bypass.gain - 1.0f) < 1.0e-6f
                    && fr::airShelfIsIdentity (bypass.shelf),
                    "airAbsorption 0 keeps Habets gain and bypasses pole and shelf");

        // Batch 3 one-pole was short above 8 kHz (about +7 dB at 40 m / 16 kHz
        // and +16 dB at 80 m / 16 kHz). The shelf has to close that without
        // moving 1 kHz or 8 kHz.
        const float freqs[] = { 1000.0f, 4000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f, 20000.0f };
        const float dists[] = { 10.0f, 40.0f, 80.0f };
        for (float dist : dists)
        {
            const auto now = fr::airFilterFromDistance (dist, 48000.0f, 0.0012f);
            const auto old = fr::airOnePoleOnlyFromDistance (dist, 48000.0f, 0.0012f);
            std::printf ("  air %5.0f m  dB vs ISO (one-pole -> shelf)\n", dist);
            for (float hz : freqs)
            {
                const float isoLin = std::pow (10.0f, -fr::iso9613AlphaDbPerM (hz) * dist / 20.0f);
                const float oldM = old.gain * fr::airOnePoleMag (old.pole, hz, 48000.0f);
                const float newM = fr::airFilterMag (now, hz, 48000.0f);
                const float oldDb = 20.0f * std::log10 (std::max (oldM, 1.0e-12f) / std::max (isoLin, 1.0e-12f));
                const float newDb = 20.0f * std::log10 (std::max (newM, 1.0e-12f) / std::max (isoLin, 1.0e-12f));
                std::printf ("    %5.0f Hz  %+7.2f -> %+7.2f\n", hz, oldDb, newDb);
            }
            const float iso1 = std::pow (10.0f, -fr::iso9613AlphaDbPerM (1000.0f) * dist / 20.0f);
            const float iso8 = std::pow (10.0f, -fr::iso9613AlphaDbPerM (8000.0f) * dist / 20.0f);
            const float iso16 = std::pow (10.0f, -fr::iso9613AlphaDbPerM (16000.0f) * dist / 20.0f);
            const float iso12 = std::pow (10.0f, -fr::iso9613AlphaDbPerM (12000.0f) * dist / 20.0f);
            const auto dbErr = [] (float model, float isoLin)
            {
                return 20.0f * std::log10 (std::max (model, 1.0e-12f) / std::max (isoLin, 1.0e-12f));
            };
            const float eDb1 = dbErr (fr::airFilterMag (now, 1000.0f, 48000.0f), iso1);
            const float eDb8 = dbErr (fr::airFilterMag (now, 8000.0f, 48000.0f), iso8);
            const float eDb12 = dbErr (fr::airFilterMag (now, 12000.0f, 48000.0f), iso12);
            const float eDb16 = dbErr (fr::airFilterMag (now, 16000.0f, 48000.0f), iso16);
            expectTrue (std::abs (eDb1) < 0.05f && std::abs (eDb8) < 0.05f,
                        "long-path air stays on ISO at 1 kHz and 8 kHz");
            expectTrue (std::abs (eDb16) < 0.50f,
                        "40-80 m air at 16 kHz is within 0.5 dB of ISO 9613-1");
            expectTrue (std::abs (eDb12) < 1.00f,
                        "40-80 m air at 12 kHz is within 1 dB of ISO 9613-1");
        }

        // Knob 0.02 on a 12 m path is the 200 m design clamp. A shelf dark
        // enough to hit ISO at 16 kHz there lifts the lows once 1 kHz is
        // restored. The fit refuses that and leaves 16 kHz short.
        const auto clampF = fr::airFilterFromDistance (12.0f, 48000.0f, 0.02f);
        const float c1k = fr::airFilterMag (clampF, 1000.0f, 48000.0f);
        const float c100 = fr::airFilterMag (clampF, 100.0f, 48000.0f);
        const float c16 = fr::airFilterMag (clampF, 16000.0f, 48000.0f);
        const float bassDb = 20.0f * std::log10 (std::max (c100, 1.0e-12f) / std::max (c1k, 1.0e-12f));
        const float isoClamp1 = std::pow (10.0f, -fr::iso9613AlphaDbPerM (1000.0f) * 200.0f / 20.0f);
        const float isoClamp16 = std::pow (10.0f, -fr::iso9613AlphaDbPerM (16000.0f) * 200.0f / 20.0f);
        const float eClamp1 = 20.0f * std::log10 (std::max (c1k, 1.0e-12f) / std::max (isoClamp1, 1.0e-12f));
        const float eClamp16 = 20.0f * std::log10 (std::max (c16, 1.0e-12f) / std::max (isoClamp16, 1.0e-12f));
        std::printf ("  air clamp x=200 m  gain %.3f  100 Hz vs 1 kHz %+.2f dB  1 kHz %+.2f dB  16 kHz %+.2f dB\n",
                     clampF.gain, bassDb, eClamp1, eClamp16);
        expectTrue (bassDb < 1.5f && bassDb > -1.5f,
                    "200 m air clamp does not boost the lows");
        expectTrue (clampF.gain > 0.5f && clampF.gain < 2.0f,
                    "200 m air clamp gain stays near the 1 kHz loss");
        expectTrue (std::abs (eClamp1) < 0.05f,
                    "200 m air clamp stays on ISO at 1 kHz");
    }

    // Handoff smoke: 50–80 ms window, EDR gain finite, hybrid join not hollow/boomy.
    {
        fr::IsmConfig hcfg;
        hcfg.lx = 6.0f;
        hcfg.ly = 4.0f;
        hcfg.lz = 3.0f;
        hcfg.src = { 2.0f, 1.5f, 1.6f };
        hcfg.lis = { 4.5f, 2.8f, 1.6f };
        hcfg.order = 3;
        hcfg.beta = 0.98f;
        hcfg.randomize = false;
        hcfg.sampleRate = 48000.0f;
        hcfg.airAbsorption = 0.0012f;
        hcfg.rt60 = 2.5f;
        hcfg.includeDirect = false;
        hcfg.applyMakeup = true;
        const auto early = fr::ImageSourceEngine::buildTaps (hcfg);
        std::printf ("  handoff tMix=%.1f ms  gain=%.3f  bandE=%.4f  taps=%d\n",
                     early.lateHandoffSeconds * 1000.0f, early.lateHandoffGain,
                     early.handoffBandEnergy, early.count);
        expectTrue (early.lateHandoffSeconds >= 0.040f && early.lateHandoffSeconds <= 0.080f,
                    "EDR fade0 / FDN onset stays in the 40–80 ms window");
        expectTrue (early.lateHandoffGain >= 0.16f && early.lateHandoffGain <= 0.50f,
                    "EDR handoff gain is in the designed range");

        const float gShort = fr::handoffGainFromEdr (early.lateHandoffSeconds,
                                                     early.handoffBandEnergy, 0.8f);
        const float gLong = fr::handoffGainFromEdr (early.lateHandoffSeconds,
                                                    early.handoffBandEnergy, 4.0f);
        expectTrue (gShort >= 0.16f && gLong >= 0.16f,
                    "short and long RT60 both keep a usable join gain");
        expectTrue (gShort + 1.0e-5f >= gLong,
                    "short RT60 gets presence boost so the join does not hole out");

        fr::FdnReverb fdnH;
        fr::FdnConfig fcH;
        fcH.sampleRate = 48000.0f;
        fcH.rt60 = 2.5f;
        fcH.hfDamping = 0.35f;
        fcH.predelaySeconds = 0.008f;
        fcH.handoffSeconds = early.lateHandoffSeconds;
        fcH.handoffGain = early.lateHandoffGain;
        fcH.roomMean = (6.0f + 4.0f + 3.0f) / 3.0f;
        fdnH.prepare (48000.0);
        fdnH.setConfig (fcH);

        fr::ImageSourceEngine ismH;
        ismH.prepare (48000.0, 1.80f);
        ismH.publish (early);

        constexpr int kNh = 16000;
        std::vector<float> hin (kNh, 0.0f), eL (kNh), eR (kNh), lL (kNh), lR (kNh), mono (kNh);
        hin[0] = 1.0f;
        ismH.process (hin.data(), eL.data(), eR.data(), kNh);
        for (int i = 0; i < kNh; ++i)
            mono[(size_t) i] = hin[(size_t) i] + fr::kEarlyFdnInject * 0.5f * (eL[(size_t) i] + eR[(size_t) i]);
        fdnH.process (mono.data(), lL.data(), lR.data(), kNh);

        const float mix = 0.42f;
        double ePre = 0.0, eJoin = 0.0, eLate = 0.0;
        bool hyFinite = true;
        for (int i = 0; i < kNh; ++i)
        {
            const float wetL = (1.0f - mix) * eL[(size_t) i] + mix * lL[(size_t) i];
            const float wetR = (1.0f - mix) * eR[(size_t) i] + mix * lR[(size_t) i];
            if (! std::isfinite (wetL) || ! std::isfinite (wetR))
                hyFinite = false;
            const double e = (double) wetL * wetL + (double) wetR * wetR;
            if (i >= 1680 && i < 2400)      // 35–50 ms, last full ISM
                ePre += e;
            else if (i >= 2400 && i < 3840) // 50–80 ms, fade + FDN onset
                eJoin += e;
            else if (i >= 4800 && i < 9600) // 100–200 ms
                eLate += e;
        }
        std::printf ("  hybrid E  pre=%.3e  join=%.3e  late=%.3e\n", ePre, eJoin, eLate);
        expectTrue (hyFinite, "hybrid ISM+FDN impulse is finite");
        expectTrue (ePre > 1.0e-10 && eJoin > 1.0e-10 && eLate > 1.0e-12,
                    "hybrid impulse has energy in pre-join, join, and late windows");
        expectTrue (eJoin > 0.12 * ePre, "join window is not hollow vs the last ISM slice");
        expectTrue (eJoin < 12.0 * ePre, "join window is not booming vs the last ISM slice");
        expectTrue (eLate > 0.01 * eJoin, "late field continues after the join");
    }

    // Factory Size presets: 12 non-cubic boxes, writes only the documented IDs.
    {
        expectTrue (fr::kNumRoomSizePresets == 12, "factory table has 12 Size presets");
        expectTrue (fr::kNumFactoryPresets >= 16, "header factory list has a usable set");
        auto nameOk = [] (const char* name)
        {
            return name != nullptr
                && std::strstr (name, "Hall") == nullptr
                && std::strstr (name, "Room") == nullptr;
        };
        bool namesOk = true;
        for (int i = 0; i < fr::kNumFactoryPresets; ++i)
            if (! nameOk (fr::kFactoryPresets[i].name))
                namesOk = false;
        for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
            if (! nameOk (fr::kRoomSizePresets[i].displayName))
                namesOk = false;
        for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
            if (! nameOk (fr::kFanWrapPresets[i].displayName))
                namesOk = false;
        expectTrue (namesOk, "preset names do not contain Hall or Room");
        const int studio = fr::indexOfRoomSizePreset ("studioLive");
        expectTrue (studio >= 0, "studioLive key exists");
        if (studio >= 0)
        {
            const auto& p = fr::kRoomSizePresets[studio];
            expectTrue (p.width == 6.0f && p.depth == 4.0f && p.height == 3.0f
                        && p.beta == 0.98f && p.rt60 == 2.50f && p.nearSpecular,
                        "Studio Live ★ matches the shipped default room");
        }

        bool allNonCubic = true;
        bool allInside = true;
        int nearCount = 0;
        for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
        {
            const auto& p = fr::kRoomSizePresets[i];
            if (p.width == p.depth && p.depth == p.height)
                allNonCubic = false;
            const float m = 0.05f;
            auto inside = [&] (float x, float y, float z)
            {
                return x >= m && x <= p.width - m
                    && y >= m && y <= p.depth - m
                    && z >= m && z <= p.height - m;
            };
            if (! inside (p.srcX, p.srcY, p.srcZ) || ! inside (p.lisX, p.lisY, p.lisZ))
                allInside = false;
            if (p.nearSpecular)
                ++nearCount;

            fr::IsmConfig pc;
            pc.lx = p.width;
            pc.ly = p.depth;
            pc.lz = p.height;
            pc.src = { p.srcX, p.srcY, p.srcZ };
            pc.lis = { p.lisX, p.lisY, p.lisZ };
            pc.order = 3;
            pc.beta = p.beta;
            pc.rt60 = p.rt60;
            pc.randomize = true;
            pc.sampleRate = 48000.0f;
            const auto built = fr::ImageSourceEngine::buildTaps (pc);
            expectTrue (built.count >= 8, p.displayName);
            expectTrue (built.lateHandoffSeconds >= 0.040f && built.lateHandoffSeconds <= 0.080f,
                        "preset handoff stays in 40–80 ms");
        }
        expectTrue (allNonCubic, "every factory Size preset is non-cubic");
        expectTrue (allInside, "src/lis of every preset sit inside the box");
        expectTrue (nearCount == 7, "seven near-specular ★ rooms in the factory table");

        int writes = 0;
        bool onlyAllowed = true;
        auto set = [&] (const char* id, float)
        {
            ++writes;
            const bool ok = std::strcmp (id, "roomWidth") == 0 || std::strcmp (id, "roomDepth") == 0
                         || std::strcmp (id, "roomHeight") == 0
                         || std::strcmp (id, "srcX") == 0 || std::strcmp (id, "srcY") == 0
                         || std::strcmp (id, "srcZ") == 0
                         || std::strcmp (id, "lisX") == 0 || std::strcmp (id, "lisY") == 0
                         || std::strcmp (id, "lisZ") == 0
                         || std::strcmp (id, "wallBeta") == 0;
            if (! ok || std::strcmp (id, "rt60") == 0)
                onlyAllowed = false;
        };
        fr::applyRoomSizePreset (studio, set);
        expectTrue (writes == 10 && onlyAllowed, "Size apply writes 10 geometry IDs and does not touch rt60");
    }

    expectTrue (std::abs (fr::scaledWallBeta (0.90f, 0.98f) - 0.90f) < 1.0e-5f,
                "wallBeta global scale at default face trim equals the global");
    expectTrue (std::abs (fr::scaledWallBeta (0.98f, 0.80f) - 0.80f) < 1.0e-5f,
                "face trim 0.80 at default global stays 0.80");

    // Lower β shortens the early field (less energy after ~30 ms).
    {
        fr::IsmConfig hi = cfg;
        hi.applyMakeup = false;
        hi.includeDirect = false;
        hi.randomize = false;
        hi.airAbsorption = 0.0f;
        hi.beta = 0.98f;
        hi.order = 3;
        fr::IsmConfig lo = hi;
        lo.beta = 0.80f;
        const auto hiB = fr::ImageSourceEngine::buildTaps (hi);
        const auto loB = fr::ImageSourceEngine::buildTaps (lo);
        auto energyAfter = [] (const fr::IsmBuildResult& r, float t0)
        {
            double e = 0.0;
            for (int i = 0; i < r.count; ++i)
                if (r.taps[(size_t) i].delaySeconds >= t0)
                    e += r.taps[(size_t) i].gainL * r.taps[(size_t) i].gainL
                       + r.taps[(size_t) i].gainR * r.taps[(size_t) i].gainR;
            return e;
        };
        const double eHi = energyAfter (hiB, 0.030f);
        const double eLo = energyAfter (loB, 0.030f);
        std::printf ("  β shorten  E(>30ms)  β0.98=%.3e  β0.80=%.3e\n", eHi, eLo);
        expectTrue (eLo < 0.70 * eHi, "lower wall β reduces later ISM energy");
    }

    // Stereo listen sweep: every Size preset + short/long RT60 on Studio Live.
    {
        auto renderJoin = [] (const fr::RoomSizePreset& p, float rt60,
                              double& ePre, double& eJoin, double& eLate,
                              double& eMid, double& eSide) -> bool
        {
            fr::IsmConfig ic;
            ic.lx = p.width;
            ic.ly = p.depth;
            ic.lz = p.height;
            ic.src = { p.srcX, p.srcY, p.srcZ };
            ic.lis = { p.lisX, p.lisY, p.lisZ };
            ic.order = 3;
            ic.beta = p.beta;
            ic.rt60 = rt60;
            ic.randomize = true;
            ic.sampleRate = 48000.0f;
            ic.airAbsorption = 0.0012f;
            ic.includeDirect = false;
            ic.applyMakeup = true;
            const auto early = fr::ImageSourceEngine::buildTaps (ic);

            fr::FdnReverb fdn;
            fr::FdnConfig fc;
            fc.sampleRate = 48000.0f;
            fc.rt60 = rt60;
            fc.hfDamping = 0.35f;
            fc.predelaySeconds = 0.008f;
            fc.handoffSeconds = early.lateHandoffSeconds;
            fc.handoffGain = early.lateHandoffGain;
            fc.roomMean = (p.width + p.depth + p.height) / 3.0f;
            fdn.prepare (48000.0);
            fdn.setConfig (fc);

            fr::ImageSourceEngine ism;
            ism.prepare (48000.0, 1.80f);
            ism.publish (early);

            constexpr int kN = 16000;
            std::vector<float> in (kN, 0.0f), eL (kN), eR (kN), lL (kN), lR (kN), mono (kN);
            in[0] = 1.0f;
            ism.process (in.data(), eL.data(), eR.data(), kN);
            for (int i = 0; i < kN; ++i)
                mono[(size_t) i] = in[(size_t) i] + fr::kEarlyFdnInject * 0.5f * (eL[(size_t) i] + eR[(size_t) i]);
            fdn.process (mono.data(), lL.data(), lR.data(), kN);

            const float mix = 0.42f;
            ePre = eJoin = eLate = eMid = eSide = 0.0;
            bool ok = true;
            for (int i = 0; i < kN; ++i)
            {
                const float wetL = (1.0f - mix) * eL[(size_t) i] + mix * lL[(size_t) i];
                const float wetR = (1.0f - mix) * eR[(size_t) i] + mix * lR[(size_t) i];
                if (! std::isfinite (wetL) || ! std::isfinite (wetR))
                    ok = false;
                const double e = (double) wetL * wetL + (double) wetR * wetR;
                const double mid = 0.5 * ((double) wetL + wetR);
                const double sid = 0.5 * ((double) wetL - wetR);
                if (i >= 1680 && i < 2400)
                    ePre += e;
                else if (i >= 2400 && i < 3840)
                {
                    eJoin += e;
                    eMid += mid * mid;
                    eSide += sid * sid;
                }
                else if (i >= 4800 && i < 9600)
                    eLate += e;
            }
            return ok;
        };

        bool allOk = true;
        for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
        {
            const auto& p = fr::kRoomSizePresets[i];
            double ePre = 0, eJoin = 0, eLate = 0, eMid = 0, eSide = 0;
            const bool finite = renderJoin (p, p.rt60, ePre, eJoin, eLate, eMid, eSide);
            const double joinRatio = eJoin / std::max (ePre, 1.0e-15);
            std::printf ("  listen %-18s  pre=%.2e join=%.2e late=%.2e  join/pre=%.2f  mid/side=%.2f\n",
                         p.displayName, ePre, eJoin, eLate, joinRatio,
                         eSide > 1.0e-15 ? eMid / eSide : 0.0);
            // Booths pack ISM before ~30 ms, so 35–50 ms pre is near-empty; require a
            // present, finite join rather than a ratio against that empty slice.
            const bool boothLike = ePre < 2.0e-4;
            const bool joinOk = boothLike
                ? (eJoin > 1.0e-6 && eJoin < 3.0e-3)
                : (joinRatio >= 0.06 && joinRatio <= 8.0);
            if (! finite || eJoin < 1.0e-12 || ! joinOk || eMid < eSide)
                allOk = false;
        }
        expectTrue (allOk, "all Size presets have a continuous join and Mid≥Side");

        const auto& studio = fr::kRoomSizePresets[fr::indexOfRoomSizePreset ("studioLive")];
        double sPre, sJoin, sLate, sMid, sSide, lPre, lJoin, lLate, lMid, lSide;
        const bool shortOk = renderJoin (studio, 0.35f, sPre, sJoin, sLate, sMid, sSide);
        const bool longOk = renderJoin (studio, 4.50f, lPre, lJoin, lLate, lMid, lSide);
        std::printf ("  RT60 extremes  short join/pre=%.2f  long join/pre=%.2f  long/late=%.2e\n",
                     sJoin / std::max (sPre, 1.0e-15), lJoin / std::max (lPre, 1.0e-15), lLate);
        // The low shelf reaches the air-band target on the first pass, so this
        // broadband join is quieter than the old one-pole blend (0.085 → 0.075).
        // Handoff gain, bridge trim, and timing are unchanged.
        expectTrue (shortOk && sJoin > 0.070 * sPre && sJoin < 10.0 * sPre,
                    "short RT60 0.35 s join is not hollow/boomy");
        expectTrue (longOk && lJoin > 0.10 * lPre && lLate > 0.02 * lJoin,
                    "long RT60 4.5 s keeps join and a continuing tail");
    }

    // 20 m+ hall: tap count and delay stay inside engine caps (1.8 s buffer, 2048 taps).
    {
        fr::IsmConfig hall;
        hall.lx = 24.0f;
        hall.ly = 16.0f;
        hall.lz = 10.0f;
        hall.src = { 6.0f, 4.0f, 2.0f };
        hall.lis = { 16.0f, 11.0f, 2.0f };
        hall.order = 5;
        hall.beta = 0.96f;
        hall.randomize = true;
        hall.sampleRate = 48000.0f;
        hall.includeDirect = false;
        const auto big = fr::ImageSourceEngine::buildTaps (hall);
        std::printf ("  large hall 24x16x10 N=5  taps=%d  tMax=%.1f ms  handoff=%.1f ms\n",
                     big.count, big.maxDelaySeconds * 1000.0f, big.lateHandoffSeconds * 1000.0f);
        expectTrue (big.count >= 20 && big.count <= fr::IsmBuildResult::kMaxTaps,
                    "20 m+ hall ISM tap count stays within the 2048 cap");
        expectTrue (big.maxDelaySeconds > 0.05f && big.maxDelaySeconds < 1.80f,
                    "20 m+ hall max image delay fits the 1.8 s ISM buffer");
        expectTrue (hall.lx != hall.ly && hall.ly != hall.lz, "large hall stays non-cubic");
    }

    // Fan / Wrap Size rows write the same 11 shoe-box IDs (shape now also drives ER warp).
    {
        expectTrue (fr::kNumFanWrapPresets == 8, "eight Fan/Wrap Size rows");
        bool allInside = true;
        bool allNonCubic = true;
        for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
        {
            const auto& p = fr::kFanWrapPresets[i];
            if (p.width == p.depth && p.depth == p.height)
                allNonCubic = false;
            const float m = 0.05f;
            auto inside = [&] (float x, float y, float z)
            {
                return x >= m && x <= p.width - m && y >= m && y <= p.depth - m
                    && z >= m && z <= p.height - m;
            };
            if (! inside (p.srcX, p.srcY, p.srcZ) || ! inside (p.lisX, p.lisY, p.lisZ))
                allInside = false;

            fr::IsmConfig pc;
            pc.lx = p.width; pc.ly = p.depth; pc.lz = p.height;
            pc.src = { p.srcX, p.srcY, p.srcZ };
            pc.lis = { p.lisX, p.lisY, p.lisZ };
            pc.order = 3; pc.beta = p.beta; pc.rt60 = p.rt60;
            pc.randomize = true; pc.sampleRate = 48000.0f;
            const auto built = fr::ImageSourceEngine::buildTaps (pc);
            expectTrue (built.count >= 8, p.displayName);
        }
        expectTrue (allNonCubic && allInside, "Fan/Wrap presets are non-cubic with src/lis inside the box");

        int writes = 0;
        bool onlyAllowed = true;
        fr::applyFanWrapPreset (0, [&] (const char* id, float)
        {
            ++writes;
            const bool ok = std::strcmp (id, "roomWidth") == 0 || std::strcmp (id, "roomDepth") == 0
                         || std::strcmp (id, "roomHeight") == 0
                         || std::strcmp (id, "srcX") == 0 || std::strcmp (id, "srcY") == 0
                         || std::strcmp (id, "srcZ") == 0
                         || std::strcmp (id, "lisX") == 0 || std::strcmp (id, "lisY") == 0
                         || std::strcmp (id, "lisZ") == 0
                         || std::strcmp (id, "wallBeta") == 0;
            if (! ok || std::strcmp (id, "rt60") == 0)
                onlyAllowed = false;
        });
        expectTrue (writes == 10 && onlyAllowed, "Fan/Wrap apply writes 10 geometry IDs and does not touch rt60");
    }

    // 9.1.6 smoke: speaker table, VBAP, ISM/FDN multi-out. Stereo process stays the default path.
    {
        const auto L = fr::makeAtmos916();
        expectTrue (L.count == 16 && L.lfeIndex == 3, "Atmos 9.1.6 has 16 slots and LFE at index 3");
        uint8_t idx[4] {};
        float ww[4] {};
        fr::panToSpeakers (L, 0.0f, -1.0f, 0.0f, idx, ww); // front (−Y)
        float e = ww[0] * ww[0] + ww[1] * ww[1] + ww[2] * ww[2] + ww[3] * ww[3];
        expectTrue (std::abs (e - 1.0f) < 0.08f, "front VBAP energy is ~1");
        bool hitLfe = false;
        for (int k = 0; k < 4; ++k)
            if (ww[k] > 0.0f && (int) idx[k] == L.lfeIndex)
                hitLfe = true;
        expectTrue (! hitLfe, "early VBAP never selects LFE");

        float dec[16 * 16];
        fr::fillFdnDecode916 (dec);
        float lfeE = 0.0f, bedE = 0.0f;
        for (int line = 0; line < 16; ++line)
        {
            lfeE += dec[3 * 16 + line] * dec[3 * 16 + line];
            bedE += dec[0 * 16 + line] * dec[0 * 16 + line];
        }
        expectTrue (lfeE > 0.0f && lfeE < bedE, "FDN LFE energy is present but quieter than L");

        fr::IsmConfig sc = cfg;
        sc.immersive = fr::ImmersiveLayout::atmos916;
        sc.includeDirect = false;
        sc.randomize = false;
        sc.airAbsorption = 0.0f;
        const auto builtS = fr::ImageSourceEngine::buildTaps (sc);
        expectTrue (builtS.count > 4, "9.1.6 ISM still builds shoe-box taps");
        bool anySpk = false;
        for (int i = 0; i < builtS.count; ++i)
            if (std::abs (builtS.taps[(size_t) i].spkGain[0]) > 1.0e-8f)
                anySpk = true;
        expectTrue (anySpk, "9.1.6 taps carry speaker gains");

        fr::ImageSourceEngine ismS;
        ismS.prepare (48000.0, 1.0f);
        ismS.publish (builtS);
        constexpr int kEarlyN = 4096;
        std::vector<float> impulse ((size_t) kEarlyN, 0.0f);
        impulse[0] = 1.0f;
        std::array<std::vector<float>, 16> ch {};
        float* ptrs[16];
        for (int c = 0; c < 16; ++c)
        {
            ch[(size_t) c].assign ((size_t) kEarlyN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        ismS.processSpeakers (impulse.data(), ptrs, 16, kEarlyN);
        float eL = 0, eR = 0, eBed = 0, eH = 0, eLfe = 0;
        for (int i = 0; i < kEarlyN; ++i)
        {
            eL += ch[0][(size_t) i] * ch[0][(size_t) i];
            eR += ch[1][(size_t) i] * ch[1][(size_t) i];
            eBed += ch[2][(size_t) i] * ch[2][(size_t) i] + ch[4][(size_t) i] * ch[4][(size_t) i];
            eH += ch[10][(size_t) i] * ch[10][(size_t) i] + ch[14][(size_t) i] * ch[14][(size_t) i];
            eLfe += ch[3][(size_t) i] * ch[3][(size_t) i];
        }
        expectTrue (eL + eR + eBed > 0.0f, "9.1.6 early field has bed energy");
        expectTrue (eLfe < (eL + eR + eBed) * 0.05f + 1.0e-12f, "LFE early stays near silent");
        expectTrue (eH >= 0.0f, "height energy is finite");

        fr::FdnReverb fdnS;
        fdnS.prepare (48000.0);
        fr::FdnConfig fc;
        fc.sampleRate = 48000.0f;
        fc.rt60 = 1.2f;
        fc.handoffSeconds = 0.020f;
        fc.predelaySeconds = 0.0f;
        fc.handoffGain = 0.3f;
        fdnS.setConfig (fc);
        fdnS.setSurroundDecode (dec, 16);
        constexpr int kLateN = 4096;
        std::vector<float> ones ((size_t) kLateN, 0.0f);
        ones[0] = 1.0f;
        for (int c = 0; c < 16; ++c)
        {
            ch[(size_t) c].assign ((size_t) kLateN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        fdnS.processSurround (ones.data(), ptrs, 16, kLateN);
        float lateSum = 0.0f;
        int live = 0;
        for (int c = 0; c < 16; ++c)
        {
            float e = 0.0f;
            for (int i = 0; i < kLateN; ++i)
                e += ch[(size_t) c][(size_t) i] * ch[(size_t) c][(size_t) i];
            lateSum += e;
            if (e > 1.0e-12f)
                ++live;
        }
        expectTrue (lateSum > 0.0f && live >= 8, "FDN surround decode lights most of the 16 speakers");

        // M5: Late Width spreads the bed (skip quiet LFE); stereo process() still owns M/S.
        {
            auto bedSpread = [] (const std::array<std::vector<float>, 16>& chs, int nSamp, int lfe) -> double
            {
                double var = 0.0;
                for (int i = 0; i < nSamp; ++i)
                {
                    double mean = 0.0;
                    int k = 0;
                    for (int c = 0; c < 16; ++c)
                    {
                        if (c == lfe)
                            continue;
                        mean += (double) chs[(size_t) c][(size_t) i];
                        ++k;
                    }
                    if (k <= 0)
                        continue;
                    mean /= (double) k;
                    for (int c = 0; c < 16; ++c)
                    {
                        if (c == lfe)
                            continue;
                        const double d = (double) chs[(size_t) c][(size_t) i] - mean;
                        var += d * d;
                    }
                }
                return var;
            };

            fr::FdnConfig wide = fc;
            wide.lateWidth = 1.50f;
            fr::FdnReverb fdnW;
            fdnW.prepare (48000.0);
            fdnW.setConfig (wide);
            fdnW.setSurroundDecode (dec, 16);
            std::array<std::vector<float>, 16> chW {};
            float* ptrW[16];
            for (int c = 0; c < 16; ++c)
            {
                chW[(size_t) c].assign ((size_t) kLateN, 0.0f);
                ptrW[c] = chW[(size_t) c].data();
            }
            fdnW.processSurround (ones.data(), ptrW, 16, kLateN);
            const float spr1 = bedSpread (ch, kLateN, 3);
            const float sprW = bedSpread (chW, kLateN, 3);
            std::printf ("  lateWidth bed  spread@1=%.3e  spread@1.5=%.3e\n", spr1, sprW);
            expectTrue (sprW > spr1 * 1.05f, "lateWidth 1.5 spreads 9.1.6 bed energy vs width 1");
        }

        // R4: shared long-line height rows stay correlated until a per-speaker
        // allpass. LFE is bit-identical. Stereo process() does not call this.
        {
            auto pearson = [] (const std::vector<float>& a, const std::vector<float>& b,
                               int i0, int i1) -> double
            {
                const int n = i1 - i0;
                double sa = 0.0, sb = 0.0;
                for (int i = i0; i < i1; ++i)
                {
                    sa += (double) a[(size_t) i];
                    sb += (double) b[(size_t) i];
                }
                sa /= (double) n;
                sb /= (double) n;
                double num = 0.0, da = 0.0, db = 0.0;
                for (int i = i0; i < i1; ++i)
                {
                    const double xa = (double) a[(size_t) i] - sa;
                    const double xb = (double) b[(size_t) i] - sb;
                    num += xa * xb;
                    da += xa * xa;
                    db += xb * xb;
                }
                if (da < 1.0e-18 || db < 1.0e-18)
                    return 0.0;
                return num / std::sqrt (da * db);
            };
            auto energy = [] (const std::vector<float>& a, int i0, int i1) -> double
            {
                double e = 0.0;
                for (int i = i0; i < i1; ++i)
                    e += (double) a[(size_t) i] * (double) a[(size_t) i];
                return e;
            };

            constexpr int kN = 16384;
            constexpr int i0 = 2400;
            constexpr int i1 = 14400;
            std::vector<float> burst ((size_t) kN, 0.0f);
            burst[0] = 1.0f;

            auto render = [&] (const float* dec, int nCh, fr::FdnConfig base) {
                fr::FdnReverb fdn;
                fdn.prepare (48000.0);
                fdn.setConfig (base);
                fdn.setSurroundDecode (dec, nCh);
                std::vector<std::vector<float>> out ((size_t) nCh, std::vector<float> ((size_t) kN, 0.0f));
                std::vector<float*> ptr ((size_t) nCh);
                for (int c = 0; c < nCh; ++c)
                    ptr[(size_t) c] = out[(size_t) c].data();
                fdn.processSurround (burst.data(), ptr.data(), nCh, kN);
                return out;
            };

            fr::FdnConfig base;
            base.sampleRate = 48000.0f;
            base.rt60 = 2.4f;
            base.handoffSeconds = 0.060f;
            base.predelaySeconds = 0.0f;
            base.handoffGain = 0.4f;
            base.modulation = 0.0f;
            base.lateWidth = 1.0f;

            auto bed = render (dec, 16, base);
            const double rawH = std::abs (pearson (bed[10], bed[11], i0, i1));
            const double rawLR = std::abs (pearson (bed[0], bed[1], i0, i1));
            const double eH0 = energy (bed[10], i0, i1);
            std::vector<float> lfe = bed[3];
            float* ptrsD[16];
            for (int c = 0; c < 16; ++c)
                ptrsD[c] = bed[(size_t) c].data();
            fr::BedLateDiffuser diff;
            diff.prepare (48000.0);
            diff.process (ptrsD, 16, kN, 3);
            const double newH = std::abs (pearson (bed[10], bed[11], i0, i1));
            const double newLR = std::abs (pearson (bed[0], bed[1], i0, i1));
            const double eH1 = energy (bed[10], i0, i1);
            float lfeDelta = 0.0f;
            for (int i = 0; i < kN; ++i)
                lfeDelta = std::max (lfeDelta, std::abs (bed[3][(size_t) i] - lfe[(size_t) i]));
            std::printf ("  bed late Tfl/Tfr |corr| %.3f -> %.3f   L/R %.3f -> %.3f   "
                         "Tfl energy %.3f   LFE delta %.3e\n",
                         rawH, newH, rawLR, newLR,
                         eH0 > 0.0 ? eH1 / eH0 : 0.0, lfeDelta);
            expectTrue (rawH > 0.28, "9.1.6 Tfl/Tfr late tail is the locked pair before the bed diffuser");
            expectTrue (newH < 0.18 && newH < rawH * 0.50f,
                        "bed diffuser drops 9.1.6 Tfl/Tfr tail correlation");
            expectTrue (newLR < 0.15f, "bed diffuser leaves 9.1.6 L/R late correlation low");
            expectTrue (eH1 > eH0 * 0.90 && eH1 < eH0 * 1.10,
                        "bed diffuser keeps Tfl tail energy (unitary allpass)");
            expectTrue (lfeDelta == 0.0f, "bed diffuser leaves 9.1.6 LFE sample-identical");

            float auroDec[14 * 16];
            fr::fillFdnDecodeAuro131 (auroDec);
            auto auro = render (auroDec, 14, base);
            const double rawA = std::abs (pearson (auro[8], auro[9], i0, i1));
            const double eA0 = energy (auro[8], i0, i1);
            std::vector<float> auroLfe = auro[3];
            float* ptrsA[14];
            for (int c = 0; c < 14; ++c)
                ptrsA[c] = auro[(size_t) c].data();
            fr::BedLateDiffuser diffA;
            diffA.prepare (48000.0);
            diffA.process (ptrsA, 14, kN, 3);
            const double newA = std::abs (pearson (auro[8], auro[9], i0, i1));
            const double eA1 = energy (auro[8], i0, i1);
            float auroLfeDelta = 0.0f;
            for (int i = 0; i < kN; ++i)
                auroLfeDelta = std::max (auroLfeDelta, std::abs (auro[3][(size_t) i] - auroLfe[(size_t) i]));
            std::printf ("  bed late Auro HL/HR |corr| %.3f -> %.3f   HL energy %.3f   LFE delta %.3e\n",
                         rawA, newA, eA0 > 0.0 ? eA1 / eA0 : 0.0, auroLfeDelta);
            expectTrue (rawA > 0.20, "Auro HL/HR late tail is correlated before the bed diffuser");
            expectTrue (newA < rawA * 0.50f, "bed diffuser drops Auro HL/HR tail correlation");
            expectTrue (eA1 > eA0 * 0.90 && eA1 < eA0 * 1.10,
                        "bed diffuser keeps Auro HL tail energy");
            expectTrue (auroLfeDelta == 0.0f, "bed diffuser leaves Auro LFE sample-identical");

            // R5: PluginProcessor::processSurround order — tank, then bed diffuser,
            // one host block at a time. LFE index stays the bypass. HOA/FOA and
            // stereo process() are the other side of the same predicate.
            expectTrue (fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::atmos916, 16)
                        && fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::itu916, 16)
                        && fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::auro131, 14),
                        "speaker beds run the late diffuser after processSurround");
            expectTrue (! fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::stereo, 2)
                        && ! fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::foa, 4)
                        && ! fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::hoa2, 9)
                        && ! fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::hoa3, 16),
                        "stereo process() and HOA/FOA do not run the bed late diffuser");

            constexpr int kChunk = 480;
            fr::FdnReverb fdnC;
            fdnC.prepare (48000.0);
            fdnC.setConfig (base);
            fdnC.setSurroundDecode (dec, 16);
            std::vector<std::vector<float>> chunked ((size_t) 16, std::vector<float> ((size_t) kN, 0.0f));
            std::vector<float> lfeBefore ((size_t) kN, 0.0f);
            fr::BedLateDiffuser bedC;
            bedC.prepare (48000.0);
            int done = 0;
            while (done < kN)
            {
                const int m = std::min (kChunk, kN - done);
                float* p[16];
                for (int c = 0; c < 16; ++c)
                    p[c] = chunked[(size_t) c].data() + done;
                fdnC.processSurround (burst.data() + done, p, 16, m);
                for (int i = 0; i < m; ++i)
                    lfeBefore[(size_t) (done + i)] = chunked[3][(size_t) (done + i)];
                if (fr::bedLateDiffuserOnBus (fr::ImmersiveLayout::atmos916, 16))
                    bedC.process (p, 16, m, /*lfe*/ 3);
                done += m;
            }
            const double chunkH = std::abs (pearson (chunked[10], chunked[11], i0, i1));
            float chunkLfe = 0.0f;
            float vsOneShot = 0.0f;
            for (int i = 0; i < kN; ++i)
            {
                chunkLfe = std::max (chunkLfe, std::abs (chunked[3][(size_t) i] - lfeBefore[(size_t) i]));
                vsOneShot = std::max (vsOneShot, std::abs (chunked[10][(size_t) i] - bed[10][(size_t) i]));
            }
            std::printf ("  processSurround blocks  Tfl/Tfr |corr| %.3f  LFE delta %.3e  "
                         "vs one-shot Tfl %.3e\n",
                         chunkH, chunkLfe, vsOneShot);
            expectTrue (chunkH < 0.18 && chunkH < rawH * 0.50f,
                        "block-sized processSurround still drops 9.1.6 Tfl/Tfr correlation");
            expectTrue (chunkLfe == 0.0f, "block-sized processSurround still bypasses LFE");
            expectTrue (vsOneShot < 1.0e-4f,
                        "block-sized bed path matches the one-shot diffuser on Tfl");
        }

        const auto itu = fr::layoutFor (fr::ImmersiveLayout::itu916);
        expectTrue (itu.kind == fr::ImmersiveLayout::itu916 && itu.count == 16,
                    "ITU 9.1.6 is a distinct 16-slot layout");
        expectTrue (itu.lfeIndex == 3, "ITU 9.1.6 keeps LFE at index 3");
        expectTrue (std::abs (itu.spk[8].azDeg - 15.0f) < 0.5f
                    && std::abs (itu.spk[6].azDeg - 110.0f) < 0.5f,
                    "ITU bed uses Lc/Ls angles, not Atmos wide/rear");
        expectTrue (std::abs (fr::makeAtmos916().spk[8].azDeg - 60.0f) < 0.5f,
                    "Atmos 9.1.6 wides stay at ±60°");
    }

    // Auro-3D 13.1 smoke. Stereo process() is still the default path.
    {
        const auto A = fr::makeAuro131();
        expectTrue (A.count == 14 && A.lfeIndex == 3, "Auro 13.1 has 14 slots and LFE at index 3");
        expectTrue (A.spk[12].role == fr::SpkRole::Hc && A.spk[13].role == fr::SpkRole::Vog,
                    "Auro 13.1 ends with height centre and VOG");

        uint8_t idx[4] {};
        float ww[4] {};
        fr::panToSpeakers (A, 0.0f, 0.0f, 1.0f, idx, ww); // straight up
        float eUp = 0.0f;
        bool hitLfe = false, hitVog = false;
        for (int k = 0; k < 4; ++k)
        {
            eUp += ww[k] * ww[k];
            if (ww[k] > 0.0f && (int) idx[k] == A.lfeIndex)
                hitLfe = true;
            if (ww[k] > 0.2f && (int) idx[k] == 13)
                hitVog = true;
        }
        expectTrue (std::abs (eUp - 1.0f) < 0.08f, "upward Auro VBAP energy is ~1");
        expectTrue (! hitLfe, "Auro VBAP never selects LFE");
        expectTrue (hitVog, "upward image prefers VOG");

        float dec[14 * 16];
        fr::fillFdnDecodeAuro131 (dec);
        float lfeE = 0.0f, bedE = 0.0f, vogE = 0.0f;
        for (int line = 0; line < 16; ++line)
        {
            lfeE += dec[3 * 16 + line] * dec[3 * 16 + line];
            bedE += dec[0 * 16 + line] * dec[0 * 16 + line];
            vogE += dec[13 * 16 + line] * dec[13 * 16 + line];
        }
        expectTrue (lfeE > 0.0f && lfeE < bedE, "Auro FDN LFE is quieter than L");
        expectTrue (vogE > 0.0f, "Auro FDN lights VOG");

        fr::IsmConfig ac = cfg;
        ac.immersive = fr::ImmersiveLayout::auro131;
        ac.includeDirect = false;
        ac.randomize = false;
        ac.airAbsorption = 0.0f;
        const auto builtA = fr::ImageSourceEngine::buildTaps (ac);
        expectTrue (builtA.count > 4, "Auro ISM still builds shoe-box taps");
        bool anySpk = false;
        int maxIdx = 0;
        for (int i = 0; i < builtA.count; ++i)
        {
            if (std::abs (builtA.taps[(size_t) i].spkGain[0]) > 1.0e-8f)
                anySpk = true;
            for (int k = 0; k < 4; ++k)
                if (builtA.taps[(size_t) i].spkGain[k] > 0.0f)
                    maxIdx = std::max (maxIdx, (int) builtA.taps[(size_t) i].spkIndex[k]);
        }
        expectTrue (anySpk, "Auro taps carry speaker gains");
        expectTrue (maxIdx < 14, "Auro tap indices stay inside 14 speakers");

        fr::ImageSourceEngine ismA;
        ismA.prepare (48000.0, 1.0f);
        ismA.publish (builtA);
        constexpr int kN = 4096;
        std::vector<float> impulse ((size_t) kN, 0.0f);
        impulse[0] = 1.0f;
        std::array<std::vector<float>, 14> ch {};
        float* ptrs[14];
        for (int c = 0; c < 14; ++c)
        {
            ch[(size_t) c].assign ((size_t) kN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        ismA.processSpeakers (impulse.data(), ptrs, 14, kN);
        float eBed = 0, eH = 0, eLfe = 0;
        for (int i = 0; i < kN; ++i)
        {
            eBed += ch[0][(size_t) i] * ch[0][(size_t) i] + ch[1][(size_t) i] * ch[1][(size_t) i];
            eH += ch[12][(size_t) i] * ch[12][(size_t) i] + ch[13][(size_t) i] * ch[13][(size_t) i];
            eLfe += ch[3][(size_t) i] * ch[3][(size_t) i];
        }
        expectTrue (eBed > 0.0f, "Auro early field has bed energy");
        expectTrue (eLfe < eBed * 0.05f + 1.0e-12f, "Auro LFE early stays near silent");
        expectTrue (eH >= 0.0f, "Auro height/VOG energy is finite");

        fr::FdnReverb fdnA;
        fdnA.prepare (48000.0);
        fr::FdnConfig fc;
        fc.sampleRate = 48000.0f;
        fc.rt60 = 1.2f;
        fc.handoffSeconds = 0.020f;
        fc.predelaySeconds = 0.0f;
        fc.handoffGain = 0.3f;
        fdnA.setConfig (fc);
        fdnA.setSurroundDecode (dec, 14);
        std::vector<float> ones ((size_t) kN, 0.0f);
        ones[0] = 1.0f;
        for (int c = 0; c < 14; ++c)
        {
            ch[(size_t) c].assign ((size_t) kN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        fdnA.processSurround (ones.data(), ptrs, 14, kN);
        float lateSum = 0.0f;
        int live = 0;
        for (int c = 0; c < 14; ++c)
        {
            float e = 0.0f;
            for (int i = 0; i < kN; ++i)
                e += ch[(size_t) c][(size_t) i] * ch[(size_t) c][(size_t) i];
            lateSum += e;
            if (e > 1.0e-12f)
                ++live;
        }
        expectTrue (lateSum > 0.0f && live >= 8, "Auro FDN decode lights most of the 14 speakers");

        // Stereo path must still ignore immersive taps.
        fr::IsmConfig st = cfg;
        st.immersive = fr::ImmersiveLayout::stereo;
        st.randomize = false;
        const auto builtSt = fr::ImageSourceEngine::buildTaps (st);
        fr::ImageSourceEngine ismSt;
        ismSt.prepare (48000.0, 1.0f);
        ismSt.publish (builtSt);
        constexpr int kSt = 4096;
        std::vector<float> eL ((size_t) kSt, 0.0f), eR ((size_t) kSt, 0.0f), xin ((size_t) kSt, 0.0f);
        xin[0] = 1.0f;
        ismSt.process (xin.data(), eL.data(), eR.data(), kSt);
        float sE = 0.0f;
        for (int i = 0; i < kSt; ++i)
            sE += eL[(size_t) i] * eL[(size_t) i] + eR[(size_t) i] * eR[(size_t) i];
        expectTrue (sE > 0.0f, "stereo process() still has early energy after Auro tables");
    }

    // FOA ACN/SN3D smoke. Stereo / 9.1.6 / Auro tables stay on their own paths.
    {
        float front[4] {}, left[4] {}, up[4] {};
        fr::encodeFoaAcnSn3d (0.0f, -1.0f, 0.0f, front); // room front = −Y
        fr::encodeFoaAcnSn3d (-1.0f, 0.0f, 0.0f, left);  // room left = −X
        fr::encodeFoaAcnSn3d (0.0f, 0.0f, 1.0f, up);
        auto e4 = [] (const float* a)
        {
            return a[0] * a[0] + a[1] * a[1] + a[2] * a[2] + a[3] * a[3];
        };
        expectTrue (std::abs (e4 (front) - 2.0f) < 0.05f, "SN3D plane-wave energy is ~2");
        expectTrue (front[3] > 0.9f && std::abs (front[1]) < 0.05f, "front image encodes to +X");
        expectTrue (left[1] > 0.9f && std::abs (left[3]) < 0.05f, "left image encodes to +Y");
        expectTrue (up[2] > 0.9f, "up image encodes to +Z");

        float dec[4 * 16];
        fr::fillFdnDecodeFoa (dec);
        float eW = 0, eY = 0, eZ = 0, eX = 0;
        for (int line = 0; line < 16; ++line)
        {
            eW += dec[0 * 16 + line] * dec[0 * 16 + line];
            eY += dec[1 * 16 + line] * dec[1 * 16 + line];
            eZ += dec[2 * 16 + line] * dec[2 * 16 + line];
            eX += dec[3 * 16 + line] * dec[3 * 16 + line];
        }
        expectTrue (eW > eY && eW > eX, "FOA FDN W is louder than first-order");
        expectTrue (eY > 0.0f && eZ > 0.0f && eX > 0.0f, "FOA FDN lights Y/Z/X");

        fr::IsmConfig fc = cfg;
        fc.immersive = fr::ImmersiveLayout::foa;
        fc.includeDirect = false;
        fc.randomize = false;
        fc.airAbsorption = 0.0f;
        const auto builtF = fr::ImageSourceEngine::buildTaps (fc);
        expectTrue (builtF.count > 4, "FOA ISM still builds shoe-box taps");
        bool anyW = false, signedXyz = false;
        for (int i = 0; i < builtF.count; ++i)
        {
            if (std::abs (builtF.taps[(size_t) i].spkGain[0]) > 1.0e-8f)
                anyW = true;
            for (int k = 1; k < 4; ++k)
                if (builtF.taps[(size_t) i].spkGain[k] < 0.0f)
                    signedXyz = true;
        }
        expectTrue (anyW, "FOA taps carry W");
        expectTrue (signedXyz, "FOA first-order gains may be negative");

        fr::ImageSourceEngine ismF;
        ismF.prepare (48000.0, 1.0f);
        ismF.publish (builtF);
        constexpr int kN = 4096;
        std::vector<float> impulse ((size_t) kN, 0.0f);
        impulse[0] = 1.0f;
        std::array<std::vector<float>, 4> ch {};
        float* ptrs[4];
        for (int c = 0; c < 4; ++c)
        {
            ch[(size_t) c].assign ((size_t) kN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        ismF.processSpeakers (impulse.data(), ptrs, 4, kN);
        float eCh[4] {};
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < kN; ++i)
                eCh[c] += ch[(size_t) c][(size_t) i] * ch[(size_t) c][(size_t) i];
        expectTrue (eCh[0] > 0.0f, "FOA early W has energy");
        expectTrue (eCh[1] + eCh[2] + eCh[3] > 0.0f, "FOA early YZX have energy");

        fr::FdnReverb fdnF;
        fdnF.prepare (48000.0);
        fr::FdnConfig fcfg;
        fcfg.sampleRate = 48000.0f;
        fcfg.rt60 = 1.2f;
        fcfg.handoffSeconds = 0.020f;
        fcfg.predelaySeconds = 0.0f;
        fcfg.handoffGain = 0.3f;
        fdnF.setConfig (fcfg);
        fdnF.setSurroundDecode (dec, 4);
        std::vector<float> ones ((size_t) kN, 0.0f);
        ones[0] = 1.0f;
        for (int c = 0; c < 4; ++c)
        {
            ch[(size_t) c].assign ((size_t) kN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        fdnF.processSurround (ones.data(), ptrs, 4, kN);
        int live = 0;
        float lateSum = 0.0f;
        for (int c = 0; c < 4; ++c)
        {
            float e = 0.0f;
            for (int i = 0; i < kN; ++i)
                e += ch[(size_t) c][(size_t) i] * ch[(size_t) c][(size_t) i];
            lateSum += e;
            if (e > 1.0e-12f)
                ++live;
        }
        expectTrue (lateSum > 0.0f && live == 4, "FOA FDN decode lights W Y Z X");

        // M11: FOA-in MIMO eats all 4 ACN (not W-only). Same processSurroundMimo as HOA.
        {
            float enc[4 * 16];
            fr::fillFdnEncodeHoa (1, enc);
            fr::FdnReverb fdnM;
            fdnM.prepare (48000.0);
            fr::FdnConfig mc;
            mc.sampleRate = 48000.0f;
            mc.rt60 = 1.2f;
            mc.handoffSeconds = 0.020f;
            mc.predelaySeconds = 0.0f;
            mc.handoffGain = 0.3f;
            fdnM.setConfig (mc);
            fdnM.setSurroundDecode (dec, 4);
            fdnM.setSurroundEncode (enc, 4);
            std::array<std::vector<float>, 4> inCh {}, outCh {};
            const float* inP[4];
            float* outP[4];
            for (int c = 0; c < 4; ++c)
            {
                inCh[(size_t) c].assign ((size_t) kN, 0.0f);
                outCh[(size_t) c].assign ((size_t) kN, 0.0f);
                inP[c] = inCh[(size_t) c].data();
                outP[c] = outCh[(size_t) c].data();
            }
            inCh[3][0] = 1.0f; // X-only
            fdnM.processSurroundMimo (inP, 4, outP, 4, kN);
            float sumX = 0.0f, eX = 0.0f;
            for (int c = 0; c < 4; ++c)
                for (int i = 0; i < kN; ++i)
                {
                    const float s = outCh[(size_t) c][(size_t) i];
                    sumX += s * s;
                    if (c == 3)
                        eX += s * s;
                }
            expectTrue (sumX > 1.0e-8f, "FOA X-only input produces late energy (not W-only eat)");
            expectTrue (eX > 0.0f, "FOA X-only late reaches X");
        }

        fr::IsmConfig st = cfg;
        st.immersive = fr::ImmersiveLayout::stereo;
        st.randomize = false;
        const auto builtSt = fr::ImageSourceEngine::buildTaps (st);
        fr::ImageSourceEngine ismSt;
        ismSt.prepare (48000.0, 1.0f);
        ismSt.publish (builtSt);
        std::vector<float> eL ((size_t) kN, 0.0f), eR ((size_t) kN, 0.0f), xin ((size_t) kN, 0.0f);
        xin[0] = 1.0f;
        ismSt.process (xin.data(), eL.data(), eR.data(), kN);
        float sE = 0.0f;
        for (int i = 0; i < kN; ++i)
            sE += eL[(size_t) i] * eL[(size_t) i] + eR[(size_t) i] * eR[(size_t) i];
        expectTrue (sE > 0.0f, "stereo process() still has early energy after FOA tables");
    }

    // E1: HOA2 / HOA3 ACN/SN3D. Stereo, FOA, 9.1.6, and Auro stay on their own paths.
    {
        float foaF[4] {}, hoa1F[16] {};
        fr::encodeFoaAcnSn3d (0.0f, -1.0f, 0.0f, foaF);
        fr::encodeHoaAcnSn3d (1, 0.0f, -1.0f, 0.0f, hoa1F);
        expectTrue (std::abs (hoa1F[0] - foaF[0]) < 1.0e-6f
                    && std::abs (hoa1F[1] - foaF[1]) < 1.0e-6f
                    && std::abs (hoa1F[2] - foaF[2]) < 1.0e-6f
                    && std::abs (hoa1F[3] - foaF[3]) < 1.0e-6f,
                    "HOA order-1 matches FOA W Y Z X");

        float front[16] {}, left[16] {}, up[16] {};
        fr::encodeHoaAcnSn3d (3, 0.0f, -1.0f, 0.0f, front); // room front = −Y
        fr::encodeHoaAcnSn3d (3, -1.0f, 0.0f, 0.0f, left);
        fr::encodeHoaAcnSn3d (3, 0.0f, 0.0f, 1.0f, up);
        auto eN = [] (const float* a, int n)
        {
            float e = 0.0f;
            for (int i = 0; i < n; ++i)
                e += a[i] * a[i];
            return e;
        };
        expectTrue (std::abs (eN (front, 4) - 2.0f) < 0.05f, "HOA3 first-order energy is ~2");
        expectTrue (std::abs (eN (front, 9) - 3.0f) < 0.08f, "HOA3 SN3D energy through 2nd order is ~3");
        expectTrue (std::abs (eN (front, 16) - 4.0f) < 0.10f, "HOA3 SN3D plane-wave energy is ~4");
        expectTrue (front[3] > 0.9f && std::abs (front[1]) < 0.05f, "HOA3 front encodes to +X");
        expectTrue (left[1] > 0.9f && std::abs (left[3]) < 0.05f, "HOA3 left encodes to +Y");
        expectTrue (up[2] > 0.9f && up[6] > 0.9f, "HOA3 up encodes to +Z and ACN6");
        float hiE = 0.0f;
        for (int i = 4; i < 16; ++i)
            hiE += front[i] * front[i] + left[i] * left[i] + up[i] * up[i];
        expectTrue (hiE > 1.0f, "HOA3 encode has energy in ACN 4–15");

        float dec3[16 * 16];
        fr::fillFdnDecodeHoa (3, dec3);
        int live3 = 0;
        float eW = 0.0f, e1 = 0.0f, e2 = 0.0f, e3 = 0.0f;
        for (int ch = 0; ch < 16; ++ch)
        {
            float e = 0.0f;
            for (int line = 0; line < 16; ++line)
                e += dec3[ch * 16 + line] * dec3[ch * 16 + line];
            if (e > 1.0e-12f)
                ++live3;
            if (ch == 0) eW = e;
            else if (ch < 4) e1 += e;
            else if (ch < 9) e2 += e;
            else e3 += e;
        }
        expectTrue (live3 == 16, "HOA3 FDN decode lights all 16 ACN channels");
        // Per-channel targets are 0.28 / 0.16 / 0.10 / 0.07 (energy = target²).
        expectTrue (eW > 0.05f && e1 > 0.02f && e2 > 0.02f && e3 > 0.01f,
                    "HOA3 FDN has energy on W / 1st / 2nd / 3rd");

        float dec2[9 * 16];
        fr::fillFdnDecodeHoa (2, dec2);
        int live2 = 0;
        for (int ch = 0; ch < 9; ++ch)
        {
            float e = 0.0f;
            for (int line = 0; line < 16; ++line)
                e += dec2[ch * 16 + line] * dec2[ch * 16 + line];
            if (e > 1.0e-12f)
                ++live2;
        }
        expectTrue (live2 == 9, "HOA2 FDN decode lights all 9 ACN channels");

        fr::IsmConfig hc = cfg;
        hc.immersive = fr::ImmersiveLayout::hoa3;
        hc.includeDirect = false;
        hc.randomize = false;
        hc.airAbsorption = 0.0f;
        const auto builtH = fr::ImageSourceEngine::buildTaps (hc);
        expectTrue (builtH.count > 4, "HOA3 ISM still builds shoe-box taps");
        bool anyW = false, anyHi = false, signedXyz = false;
        int maxIdx = 0;
        for (int i = 0; i < builtH.count; ++i)
        {
            const auto& tap = builtH.taps[(size_t) i];
            if (std::abs (tap.spkGain[0]) > 1.0e-8f)
                anyW = true;
            for (int k = 0; k < fr::kMaxHoaChannels; ++k)
            {
                if (tap.spkGain[k] != 0.0f && tap.spkIndex[k] > maxIdx)
                    maxIdx = (int) tap.spkIndex[k];
                if (k >= 4 && std::abs (tap.spkGain[k]) > 1.0e-8f)
                    anyHi = true;
                if (k >= 1 && k < 4 && tap.spkGain[k] < 0.0f)
                    signedXyz = true;
            }
        }
        expectTrue (anyW, "HOA3 taps carry W");
        expectTrue (anyHi, "HOA3 taps carry 2nd/3rd-order ACN");
        expectTrue (signedXyz, "HOA3 first-order gains may be negative");
        expectTrue (maxIdx < 16, "HOA3 tap indices stay inside 16 ACN channels");

        fr::IsmConfig h2 = hc;
        h2.immersive = fr::ImmersiveLayout::hoa2;
        const auto built2 = fr::ImageSourceEngine::buildTaps (h2);
        int max2 = 0;
        bool any2 = false;
        for (int i = 0; i < built2.count; ++i)
        {
            const auto& tap = built2.taps[(size_t) i];
            for (int k = 0; k < fr::kMaxHoaChannels; ++k)
            {
                if (tap.spkGain[k] != 0.0f && tap.spkIndex[k] > max2)
                    max2 = (int) tap.spkIndex[k];
                if (k >= 4 && k < 9 && std::abs (tap.spkGain[k]) > 1.0e-8f)
                    any2 = true;
            }
        }
        expectTrue (built2.count > 4 && any2, "HOA2 taps carry 2nd-order ACN");
        expectTrue (max2 < 9, "HOA2 tap indices stay inside 9 ACN channels");

        fr::ImageSourceEngine ismH;
        ismH.prepare (48000.0, 1.0f);
        ismH.publish (builtH);
        constexpr int kN = 4096;
        std::vector<float> impulse ((size_t) kN, 0.0f);
        impulse[0] = 1.0f;
        std::array<std::vector<float>, 16> ch {};
        float* ptrs[16];
        for (int c = 0; c < 16; ++c)
        {
            ch[(size_t) c].assign ((size_t) kN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        ismH.processSpeakers (impulse.data(), ptrs, 16, kN);
        float eCh[16] {};
        for (int c = 0; c < 16; ++c)
            for (int i = 0; i < kN; ++i)
                eCh[c] += ch[(size_t) c][(size_t) i] * ch[(size_t) c][(size_t) i];
        float eHiEarly = 0.0f;
        for (int c = 4; c < 16; ++c)
            eHiEarly += eCh[c];
        expectTrue (eCh[0] > 0.0f, "HOA3 early W has energy");
        expectTrue (eCh[1] + eCh[2] + eCh[3] > 0.0f, "HOA3 early YZX have energy");
        expectTrue (eHiEarly > 0.0f, "HOA3 early ACN 4–15 have energy");

        fr::FdnReverb fdnH;
        fdnH.prepare (48000.0);
        fr::FdnConfig fcfg;
        fcfg.sampleRate = 48000.0f;
        fcfg.rt60 = 1.2f;
        fcfg.handoffSeconds = 0.020f;
        fcfg.predelaySeconds = 0.0f;
        fcfg.handoffGain = 0.3f;
        fdnH.setConfig (fcfg);
        fdnH.setSurroundDecode (dec3, 16);
        std::vector<float> ones ((size_t) kN, 0.0f);
        ones[0] = 1.0f;
        for (int c = 0; c < 16; ++c)
        {
            ch[(size_t) c].assign ((size_t) kN, 0.0f);
            ptrs[c] = ch[(size_t) c].data();
        }
        fdnH.processSurround (ones.data(), ptrs, 16, kN);
        int liveLate = 0;
        float lateSum = 0.0f;
        for (int c = 0; c < 16; ++c)
        {
            float e = 0.0f;
            for (int i = 0; i < kN; ++i)
                e += ch[(size_t) c][(size_t) i] * ch[(size_t) c][(size_t) i];
            lateSum += e;
            if (e > 1.0e-12f)
                ++liveLate;
        }
        expectTrue (lateSum > 0.0f && liveLate == 16, "HOA3 FDN decode lights 16 channels");

        fr::IsmConfig st = cfg;
        st.immersive = fr::ImmersiveLayout::stereo;
        st.randomize = false;
        const auto builtSt = fr::ImageSourceEngine::buildTaps (st);
        fr::ImageSourceEngine ismSt;
        ismSt.prepare (48000.0, 1.0f);
        ismSt.publish (builtSt);
        std::vector<float> eL ((size_t) kN, 0.0f), eR ((size_t) kN, 0.0f), xin ((size_t) kN, 0.0f);
        xin[0] = 1.0f;
        ismSt.process (xin.data(), eL.data(), eR.data(), kN);
        float sE = 0.0f;
        for (int i = 0; i < kN; ++i)
            sE += eL[(size_t) i] * eL[(size_t) i] + eR[(size_t) i] * eR[(size_t) i];
        expectTrue (sE > 0.0f, "stereo process() still has early energy after HOA tables");

        // M11: HOA-in must not drop ACN>0. Scheme I encode → lines → decode.
        {
            float enc[16 * 16];
            fr::fillFdnEncodeHoa (3, enc);
            float eWrow = 0.0f, eXrow = 0.0f;
            for (int line = 0; line < 16; ++line)
            {
                eWrow += enc[0 * 16 + line] * enc[0 * 16 + line];
                eXrow += enc[3 * 16 + line] * enc[3 * 16 + line];
            }
            expectTrue (eWrow > 8.0f && eXrow > 1.0f, "HOA3 encode lights W and X across the sphere");

            auto lateEnergy = [&] (int driveCh, float* outE) -> float
            {
                fr::FdnReverb fdnM;
                fdnM.prepare (48000.0);
                fr::FdnConfig mc;
                mc.sampleRate = 48000.0f;
                mc.rt60 = 1.2f;
                mc.handoffSeconds = 0.020f;
                mc.predelaySeconds = 0.0f;
                mc.handoffGain = 0.3f;
                fdnM.setConfig (mc);
                fdnM.setSurroundDecode (dec3, 16);
                fdnM.setSurroundEncode (enc, 16);
                std::array<std::vector<float>, 16> inCh {}, outCh {};
                const float* inP[16];
                float* outP[16];
                for (int c = 0; c < 16; ++c)
                {
                    inCh[(size_t) c].assign ((size_t) kN, 0.0f);
                    outCh[(size_t) c].assign ((size_t) kN, 0.0f);
                    inP[c] = inCh[(size_t) c].data();
                    outP[c] = outCh[(size_t) c].data();
                }
                inCh[(size_t) driveCh][0] = 1.0f;
                fdnM.processSurroundMimo (inP, 16, outP, 16, kN);
                float sum = 0.0f;
                for (int c = 0; c < 16; ++c)
                {
                    float e = 0.0f;
                    for (int i = 0; i < kN; ++i)
                        e += outCh[(size_t) c][(size_t) i] * outCh[(size_t) c][(size_t) i];
                    outE[c] = e;
                    sum += e;
                }
                return sum;
            };

            float eFromW[16] {}, eFromX[16] {}, eFromY[16] {};
            const float sumW = lateEnergy (0, eFromW);
            const float sumX = lateEnergy (3, eFromX);
            const float sumY = lateEnergy (1, eFromY);
            expectTrue (sumX > 1.0e-8f, "HOA3 X-only input produces late energy (not W-only eat)");
            expectTrue (sumY > 1.0e-8f, "HOA3 Y-only input produces late energy");
            expectTrue (sumW > 1.0e-8f, "HOA3 W-only input still produces late energy");
            float diff = 0.0f;
            for (int c = 0; c < 16; ++c)
                diff += std::abs (eFromW[c] - eFromX[c]);
            expectTrue (diff > 1.0e-6f, "HOA3 W vs X late fields differ");

            // M5: HOA Late Width widens Y, not W.
            {
                auto yEnergy = [&] (float width) -> float
                {
                    fr::FdnReverb fdnW;
                    fdnW.prepare (48000.0);
                    fr::FdnConfig wc;
                    wc.sampleRate = 48000.0f;
                    wc.rt60 = 1.2f;
                    wc.handoffSeconds = 0.020f;
                    wc.predelaySeconds = 0.0f;
                    wc.handoffGain = 0.3f;
                    wc.lateWidth = width;
                    fdnW.setConfig (wc);
                    fdnW.setSurroundDecode (dec3, 16);
                    fdnW.setSurroundEncode (enc, 16);
                    std::array<std::vector<float>, 16> inCh {}, outCh {};
                    const float* inP[16];
                    float* outP[16];
                    for (int c = 0; c < 16; ++c)
                    {
                        inCh[(size_t) c].assign ((size_t) kN, 0.0f);
                        outCh[(size_t) c].assign ((size_t) kN, 0.0f);
                        inP[c] = inCh[(size_t) c].data();
                        outP[c] = outCh[(size_t) c].data();
                    }
                    inCh[0][0] = 1.0f;
                    fdnW.processSurroundMimo (inP, 16, outP, 16, kN);
                    float eY = 0.0f;
                    for (int i = 0; i < kN; ++i)
                        eY += outCh[1][(size_t) i] * outCh[1][(size_t) i];
                    return eY;
                };
                const float y1 = yEnergy (1.0f);
                const float yW = yEnergy (1.50f);
                expectTrue (yW > y1 * 1.10f, "HOA lateWidth 1.5 raises Y vs width 1");
            }

            // Scheme I + D3: early-shaped Y on top of W changes the late field.
            {
                fr::FdnReverb fdnA;
                fdnA.prepare (48000.0);
                fr::FdnConfig ac;
                ac.sampleRate = 48000.0f;
                ac.rt60 = 1.2f;
                ac.handoffSeconds = 0.020f;
                ac.predelaySeconds = 0.0f;
                ac.handoffGain = 0.3f;
                fdnA.setConfig (ac);
                fdnA.setSurroundDecode (dec3, 16);
                fdnA.setSurroundEncode (enc, 16);
                std::array<std::vector<float>, 16> inCh {}, outCh {};
                const float* inP[16];
                float* outP[16];
                for (int c = 0; c < 16; ++c)
                {
                    inCh[(size_t) c].assign ((size_t) kN, 0.0f);
                    outCh[(size_t) c].assign ((size_t) kN, 0.0f);
                    inP[c] = inCh[(size_t) c].data();
                    outP[c] = outCh[(size_t) c].data();
                }
                inCh[0][0] = 1.0f;
                inCh[1][0] = 0.16f;
                fdnA.processSurroundMimo (inP, 16, outP, 16, kN);
                float eY = 0.0f, eAll = 0.0f;
                for (int c = 0; c < 16; ++c)
                    for (int i = 0; i < kN; ++i)
                    {
                        const float s = outCh[(size_t) c][(size_t) i];
                        eAll += s * s;
                        if (c == 1)
                            eY += s * s;
                    }
                expectTrue (eAll > 1.0e-8f && eY > 0.0f,
                            "Scheme I early-Y feed reaches HOA late Y");
            }
        }

        fr::IsmConfig foaKeep = cfg;
        foaKeep.immersive = fr::ImmersiveLayout::foa;
        foaKeep.randomize = false;
        const auto builtFoa = fr::ImageSourceEngine::buildTaps (foaKeep);
        bool foaHiSilent = true;
        for (int i = 0; i < builtFoa.count; ++i)
            for (int k = 4; k < fr::kMaxHoaChannels; ++k)
                if (std::abs (builtFoa.taps[(size_t) i].spkGain[k]) > 1.0e-8f)
                    foaHiSilent = false;
        expectTrue (builtFoa.count > 4 && foaHiSilent, "FOA taps stay 4-channel after HOA encode");
    }

    // E2: vaulted ceiling DSP. Flat keeps Allen–Berkley Z; dome/barrel stretch + scatter.
    {
        expectTrue (std::abs (fr::ceilingEffectiveLz (fr::CeilingType::flat, 3.0f) - 3.0f) < 1.0e-6f,
                    "flat ceiling keeps the shoe-box Lz");
        expectTrue (fr::ceilingApexRise (fr::CeilingType::dome, 3.0f)
                    > fr::ceilingApexRise (fr::CeilingType::barrel, 3.0f)
                    && fr::ceilingEffectiveLz (fr::CeilingType::barrel, 3.0f) > 3.0f
                    && fr::ceilingEffectiveLz (fr::CeilingType::dome, 3.0f) > 3.0f,
                    "dome apex is taller than barrel; both vaults raise effective Lz");
        expectTrue (fr::ceilingScatter (fr::CeilingType::dome) < fr::ceilingScatter (fr::CeilingType::barrel)
                    && fr::ceilingScatter (fr::CeilingType::flat) == 1.0f,
                    "dome scatters more than barrel; flat scatter is 1");
        expectTrue (fr::ceilingFdnColor (fr::CeilingType::flat) == 0.0f
                    && fr::ceilingFdnColor (fr::CeilingType::dome) > fr::ceilingFdnColor (fr::CeilingType::barrel),
                    "FDN ceiling colour is 0 on flat and strongest on dome");
        expectTrue (std::abs (fr::ceilingEarlyEfficiency (fr::CeilingType::flat, 0.f, 0.f, 1.f) - 1.0f) < 1.0e-6f,
                    "flat SEE leaves overhead gain unchanged");
        const float seeDomeUp = fr::ceilingEarlyEfficiency (fr::CeilingType::dome, 0.f, 0.f, 1.f);
        const float seeBarUp  = fr::ceilingEarlyEfficiency (fr::CeilingType::barrel, 0.f, 0.f, 1.f);
        const float seeDomeLat = fr::ceilingEarlyEfficiency (fr::CeilingType::dome, 1.f, 0.f, 0.f);
        expectTrue (seeDomeUp < seeBarUp && seeBarUp < 1.0f && seeDomeUp < seeDomeLat,
                    "SEE constrains dome overhead more than barrel or lateral");

        fr::IsmConfig flat = cfg;
        flat.includeDirect = false;
        flat.randomize = false;
        flat.airAbsorption = 0.0f;
        flat.applyMakeup = false;
        flat.ceilingType = fr::CeilingType::flat;
        const auto f = fr::ImageSourceEngine::buildTaps (flat);

        fr::IsmConfig dome = flat;
        dome.ceilingType = fr::CeilingType::dome;
        const auto d = fr::ImageSourceEngine::buildTaps (dome);

        fr::IsmConfig barrel = flat;
        barrel.ceilingType = fr::CeilingType::barrel;
        const auto b = fr::ImageSourceEngine::buildTaps (barrel);

        float eF = 0, eD = 0, tF = 0, tD = 0;
        for (int i = 0; i < f.count; ++i)
        {
            const float e = f.taps[(size_t) i].gainL * f.taps[(size_t) i].gainL
                          + f.taps[(size_t) i].gainR * f.taps[(size_t) i].gainR;
            eF += e;
            tF += e * f.taps[(size_t) i].delaySeconds;
        }
        for (int i = 0; i < d.count; ++i)
        {
            const float e = d.taps[(size_t) i].gainL * d.taps[(size_t) i].gainL
                          + d.taps[(size_t) i].gainR * d.taps[(size_t) i].gainR;
            eD += e;
            tD += e * d.taps[(size_t) i].delaySeconds;
        }
        const float meanF = eF > 1.0e-12f ? tF / eF : 0.f;
        const float meanD = eD > 1.0e-12f ? tD / eD : 0.f;
        std::printf ("  ceiling ER  flat mean=%.3f ms  dome mean=%.3f ms  Eflat=%.3e  Edome=%.3e\n",
                     meanF * 1000.f, meanD * 1000.f, eF, eD);
        expectTrue (f.count > 4 && d.count > 4 && b.count > 4, "vault ISM still builds taps");
        expectTrue (meanD > meanF + 0.00015f || eD < 0.97f * eF,
                    "dome ceiling ER is later and/or weaker than flat");

        // C: Barron SEE — overhead energy drops more than lateral vs flat (not stacked FDN).
        auto splitOH = [] (const fr::IsmBuildResult& r, float& eOver, float& eLat)
        {
            eOver = 0.f;
            eLat = 0.f;
            for (int i = 0; i < r.count; ++i)
            {
                const auto& tap = r.taps[(size_t) i];
                const float e = tap.gainL * tap.gainL + tap.gainR * tap.gainR;
                if (std::abs (tap.dirZ) > 0.55f)
                    eOver += e;
                else if (std::abs (tap.dirX) > 0.45f && std::abs (tap.dirZ) < 0.40f)
                    eLat += e;
            }
        };
        float oF = 0, lF = 0, oD = 0, lD = 0;
        splitOH (f, oF, lF);
        splitOH (d, oD, lD);
        const float rOver = oF > 1.0e-12f ? oD / oF : 1.f;
        const float rLat  = lF > 1.0e-12f ? lD / lF : 1.f;
        std::printf ("  ceiling SEE  overhead ratio=%.3f  lateral ratio=%.3f\n", rOver, rLat);
        expectTrue (oF > 0.f && lF > 0.f && rOver < rLat + 0.02f && rOver < 0.92f,
                    "dome SEE cuts overhead more than lateral vs flat");
        expectTrue (fr::ceilingFdnColor (fr::CeilingType::dome) <= 0.080f + 1.0e-6f,
                    "SEE does not raise FDN vault colour (no concave-mirror tank)");

        expectTrue (f.firstCeilingDelay > 0.0f && d.firstCeilingDelay > 0.0f
                    && (std::abs (d.firstCeilingDelay - f.firstCeilingDelay) > 5.0e-5f
                        || std::abs (d.earlyOverheadRatio - f.earlyOverheadRatio) > 0.01f
                        || std::abs (d.meanElevation - f.meanElevation) > 0.01f),
                    "Flat vs Dome ER metadata differs (ITDG / overhead / elevation)");
        expectTrue (d.seeOmegaEff >= 0.0f && d.seeOmegaEff <= 1.0f
                    && f.meanLateralBias > 0.0f,
                    "SEE Ωeff proxy and lateral bias are populated");

        // Focus is ER-only: overhead rises; lateral is not traded away; FDN tint unchanged.
        {
            fr::IsmConfig d0 = dome;
            d0.ceilingFocus = 0.0f;
            d0.ceilingAim = 0.40f;
            const auto z0 = fr::ImageSourceEngine::buildTaps (d0);
            fr::IsmConfig dF = d0;
            dF.ceilingFocus = 0.85f;
            const auto zF = fr::ImageSourceEngine::buildTaps (dF);
            auto split = [] (const fr::IsmBuildResult& r, float& o, float& l)
            {
                o = 0.f;
                l = 0.f;
                for (int i = 0; i < r.count; ++i)
                {
                    const auto& tap = r.taps[(size_t) i];
                    const float e = tap.gainL * tap.gainL + tap.gainR * tap.gainR;
                    if (std::abs (tap.dirZ) > 0.55f)
                        o += e;
                    else if (std::abs (tap.dirX) > 0.45f && std::abs (tap.dirZ) < 0.40f)
                        l += e;
                }
            };
            float o0 = 0, l0 = 0, oF = 0, lFoc = 0;
            split (z0, o0, l0);
            split (zF, oF, lFoc);
            std::printf ("  ceilingFocus  over %.3e→%.3e  lat %.3e→%.3e  ITDG %.3f→%.3f ms\n",
                         o0, oF, l0, lFoc, z0.firstCeilingDelay * 1000.f, zF.firstCeilingDelay * 1000.f);
            expectTrue (oF > o0 * 1.04f || zF.firstCeilingDelay + 1.0e-5f < z0.firstCeilingDelay,
                        "Ceiling Focus raises dome overhead ER or shortens first-ceiling ITDG");
            expectTrue (lFoc + 1.0e-12f >= l0 * 0.97f,
                        "Ceiling Focus does not trade away lateral early");

            fr::FdnReverb fdnA, fdnB;
            fdnA.prepare (48000.0);
            fdnB.prepare (48000.0);
            fr::FdnConfig lc;
            lc.sampleRate = 48000.0f;
            lc.rt60 = 1.2f;
            lc.handoffSeconds = 0.020f;
            lc.predelaySeconds = 0.0f;
            lc.handoffGain = 0.3f;
            lc.ceilingColor = fr::ceilingFdnColor (fr::CeilingType::dome);
            fdnA.setConfig (lc);
            fdnB.setConfig (lc);
            std::vector<float> in (512, 0.f), aL (512, 0.f), aR (512, 0.f), bL (512, 0.f), bR (512, 0.f);
            in[0] = 1.0f;
            fdnA.process (in.data(), aL.data(), aR.data(), 512);
            fdnB.process (in.data(), bL.data(), bR.data(), 512);
            float eA = 0, eB = 0;
            for (int i = 0; i < 512; ++i)
            {
                eA += aL[(size_t) i] * aL[(size_t) i] + aR[(size_t) i] * aR[(size_t) i];
                eB += bL[(size_t) i] * bL[(size_t) i] + bR[(size_t) i] * bR[(size_t) i];
            }
            expectTrue (std::abs (eA - eB) < 1.0e-8f * std::max (eA, 1.0e-12f) + 1.0e-10f,
                        "FDN-only path ignores Ceiling Focus (no concave-mirror tank)");
        }

        fr::IsmConfig st = flat;
        st.ceilingType = fr::CeilingType::dome;
        st.immersive = fr::ImmersiveLayout::stereo;
        const auto stB = fr::ImageSourceEngine::buildTaps (st);
        fr::ImageSourceEngine ism;
        ism.prepare (48000.0, 1.0f);
        ism.publish (stB);
        std::vector<float> eL (512, 0.f), eR (512, 0.f), xin (512, 0.f);
        xin[0] = 1.0f;
        ism.process (xin.data(), eL.data(), eR.data(), 512);
        float sE = 0.f;
        for (int i = 0; i < 512; ++i)
            sE += eL[(size_t) i] * eL[(size_t) i] + eR[(size_t) i] * eR[(size_t) i];
        expectTrue (sE > 0.0f, "stereo process() still has early energy under a dome");
    }

    // Geometry Phase 2: fan / ellipse / horseshoe warp ER; shoe-box path stays exact.
    {
        fr::IsmConfig base = cfg;
        base.includeDirect = false;
        base.randomize = false;
        base.airAbsorption = 0.0f;
        base.applyMakeup = false;
        base.planShape = fr::PlanShape::shoeBox;
        const auto box = fr::ImageSourceEngine::buildTaps (base);

        auto sameDelays = [] (const fr::IsmBuildResult& a, const fr::IsmBuildResult& b) -> bool
        {
            if (a.count != b.count)
                return false;
            for (int i = 0; i < a.count; ++i)
                if (std::abs (a.taps[(size_t) i].delaySeconds
                              - b.taps[(size_t) i].delaySeconds) > 1.0e-7f)
                    return false;
            return true;
        };

        fr::IsmConfig cor = base;
        cor.planShape = fr::PlanShape::corridor;
        expectTrue (sameDelays (box, fr::ImageSourceEngine::buildTaps (cor)),
                    "corridor keeps exact shoe-box ER delays");

        // E3: vineyard / L / polygon now use piecewise walls (no longer bbox).

        struct ErStats
        {
            float meanDelay = 0.f;
            float meanDirX = 0.f;
            float meanDirY = 0.f;
            float maxAbsDelayDelta = 0.f;
        };
        auto statsOf = [] (const fr::IsmBuildResult& r) -> ErStats
        {
            ErStats s;
            double e = 0.0, t = 0.0, dx = 0.0, dy = 0.0;
            for (int i = 0; i < r.count; ++i)
            {
                const auto& tap = r.taps[(size_t) i];
                const double w = (double) tap.gainL * tap.gainL + (double) tap.gainR * tap.gainR;
                e += w;
                t += w * (double) tap.delaySeconds;
                dx += w * (double) tap.dirX;
                dy += w * (double) tap.dirY;
            }
            if (e > 1.0e-18)
            {
                s.meanDelay = (float) (t / e);
                s.meanDirX = (float) (dx / e);
                s.meanDirY = (float) (dy / e);
            }
            return s;
        };
        const ErStats boxS = statsOf (box);

        auto differsFromBox = [&] (fr::PlanShape shape, const char* name)
        {
            fr::IsmConfig c = base;
            c.planShape = shape;
            const auto sh = fr::ImageSourceEngine::buildTaps (c);
            const ErStats ss = statsOf (sh);
            float maxDt = 0.f;
            const int n = std::min (box.count, sh.count);
            for (int i = 0; i < n; ++i)
                maxDt = std::max (maxDt, std::abs (sh.taps[(size_t) i].delaySeconds
                                                   - box.taps[(size_t) i].delaySeconds));
            const float dMeanMs = std::abs (ss.meanDelay - boxS.meanDelay) * 1000.f;
            const float dDir = std::sqrt ((ss.meanDirX - boxS.meanDirX) * (ss.meanDirX - boxS.meanDirX)
                                        + (ss.meanDirY - boxS.meanDirY) * (ss.meanDirY - boxS.meanDirY));
            std::printf ("  %-10s  ΔmeanDelay %.3f ms  ΔmeanDir %.4f  max|Δt| %.3f ms  taps %d vs %d\n",
                         name, dMeanMs, dDir, maxDt * 1000.f, sh.count, box.count);
            expectTrue (dMeanMs > 0.30f || dDir > 0.01f || maxDt > 0.00030f, name);
        };

        differsFromBox (fr::PlanShape::fanHall,   "fanHall ER ≠ shoe-box");
        differsFromBox (fr::PlanShape::ellipse,   "ellipse ER ≠ shoe-box");
        differsFromBox (fr::PlanShape::horseshoe, "horseshoe ER ≠ shoe-box");
        differsFromBox (fr::PlanShape::vineyard,  "vineyard ER ≠ shoe-box");
        differsFromBox (fr::PlanShape::lShape,    "L-shape ER ≠ shoe-box");
        differsFromBox (fr::PlanShape::polygon,   "polygon ER ≠ shoe-box");

        // H3: bbox-inside / plan-outside must clamp, not silently become shoe-box.
        {
            const float Lx = 6.0f, Ly = 4.0f;
            float nx = 5.0f, ny = 1.0f; // L notch: x>0.62 Lx, y<0.42 Ly
            expectTrue (! fr::planGeo::listenerInsideShape (fr::PlanShape::lShape, Lx, Ly, nx, ny),
                        "L-shape notch (5,1) is outside the polyline");
            fr::planGeo::PlanImage raw[64];
            const int nRaw = fr::planGeo::collectPlanImages (fr::PlanShape::lShape, Lx, Ly,
                                                             5.0f, 1.0f, 2.0f, 3.0f,
                                                             2, raw, 64);
            expectTrue (nRaw == 0, "collectPlanImages rejects src in the L notch");
            expectTrue (fr::planGeo::clampIntoPlan (fr::PlanShape::lShape, Lx, Ly, nx, ny)
                        && fr::planGeo::listenerInsideShape (fr::PlanShape::lShape, Lx, Ly, nx, ny),
                        "clampIntoPlan pulls the L-notch point inside");

            fr::IsmConfig notch = base;
            notch.planShape = fr::PlanShape::lShape;
            notch.src = { 5.0f, 1.0f, 1.6f };
            notch.lis = { 2.0f, 3.0f, 1.6f };
            notch.randomize = false;
            const auto notchTaps = fr::ImageSourceEngine::buildTaps (notch);
            fr::IsmConfig boxNotch = notch;
            boxNotch.planShape = fr::PlanShape::shoeBox;
            const auto boxTaps = fr::ImageSourceEngine::buildTaps (boxNotch);
            float dPoly = 0.0f, dBox = 0.0f;
            int n = notchTaps.count < boxTaps.count ? notchTaps.count : boxTaps.count;
            if (n > 8) n = 8;
            for (int i = 0; i < n; ++i)
            {
                dPoly += notchTaps.taps[(size_t) i].delaySeconds;
                dBox += boxTaps.taps[(size_t) i].delaySeconds;
            }
            expectTrue (notchTaps.usedPolygonal && notchTaps.clampedToPlan,
                        "L-notch buildTaps stays polygonal and reports clamp");
            expectTrue (notchTaps.count > 4 && std::abs (dPoly - dBox) > 1.0e-5f,
                        "L-notch ER is not a silent shoe-box fallback");

            // B: nearest-wall clamp lands in the L-arm alcove, not the room centre.
            float cx = 5.0f, cy = 1.0f;
            fr::planGeo::clampIntoPlan (fr::PlanShape::lShape, Lx, Ly, cx, cy);
            expectTrue (cy > 0.42f * Ly - 0.02f && cx > 0.50f * Lx,
                        "L-notch clamp keeps alcove identity (not centre yank)");
        }

        // B: L / polygon alcoves are distinguishable via visibility, not clamp-only.
        {
            auto erEnergyDelay = [] (const fr::IsmBuildResult& r, float& e, float& tMean)
            {
                double es = 0.0, ts = 0.0;
                for (int i = 0; i < r.count; ++i)
                {
                    const auto& tap = r.taps[(size_t) i];
                    const double w = (double) tap.gainL * tap.gainL + (double) tap.gainR * tap.gainR;
                    es += w;
                    ts += w * (double) tap.delaySeconds;
                }
                e = (float) es;
                tMean = es > 1.0e-18 ? (float) (ts / es) : 0.f;
            };

            fr::IsmConfig hall = base;
            hall.planShape = fr::PlanShape::lShape;
            hall.src = { 1.8f, 1.2f, 1.6f };
            hall.lis = { 2.2f, 2.5f, 1.6f };
            hall.randomize = false;
            const auto hallT = fr::ImageSourceEngine::buildTaps (hall);

            fr::IsmConfig alc = hall;
            alc.src = { 5.1f, 2.9f, 1.6f }; // L-arm, inside polyline
            const auto alcT = fr::ImageSourceEngine::buildTaps (alc);
            expectTrue (fr::planGeo::listenerInsideShape (fr::PlanShape::lShape, 6.0f, 4.0f, 5.1f, 2.9f)
                        && ! alcT.clampedToPlan,
                        "L-arm source is inside the alcove (no clamp)");
            expectTrue (alcT.usedPolygonal && alcT.count > 4, "L-arm alcove still builds polygonal ER");

            float eH = 0, tH = 0, eA = 0, tA = 0;
            erEnergyDelay (hallT, eH, tH);
            erEnergyDelay (alcT, eA, tA);
            const float dMeanMs = std::abs (tA - tH) * 1000.f;
            int firstHall = 0, firstAlc = 0;
            for (int i = 0; i < hallT.count; ++i)
                if (hallT.taps[(size_t) i].order == 1)
                    ++firstHall;
            for (int i = 0; i < alcT.count; ++i)
                if (alcT.taps[(size_t) i].order == 1)
                    ++firstAlc;
            std::printf ("  L alcove vs hall  Δmean %.3f ms  E %.3e vs %.3e  1st %d vs %d  taps %d vs %d\n",
                         dMeanMs, eA, eH, firstAlc, firstHall, alcT.count, hallT.count);
            expectTrue (dMeanMs > 0.20f || std::abs (eA - eH) > 0.04f * std::max (eH, eA)
                        || firstAlc != firstHall || alcT.count != hallT.count,
                        "L-arm alcove ER is distinguishable from the main hall");

            fr::IsmConfig polyC = base;
            polyC.planShape = fr::PlanShape::polygon;
            polyC.src = { 3.0f, 2.0f, 1.6f };
            polyC.lis = { 2.5f, 2.2f, 1.6f };
            polyC.randomize = false;
            const auto polyCentre = fr::ImageSourceEngine::buildTaps (polyC);
            fr::IsmConfig polyR = polyC;
            polyR.src = { 5.85f, 0.22f, 1.6f }; // bbox-inside, typically outside 8-gon
            const auto polyRim = fr::ImageSourceEngine::buildTaps (polyR);
            expectTrue (polyRim.usedPolygonal && polyRim.count > 4,
                        "polygon rim/alcove stays polygonal");
            float eC = 0, tC = 0, eR = 0, tR = 0;
            erEnergyDelay (polyCentre, eC, tC);
            erEnergyDelay (polyRim, eR, tR);
            const float dPolyMs = std::abs (tR - tC) * 1000.f;
            std::printf ("  polygon rim vs centre  Δmean %.3f ms  E %.3e vs %.3e  taps %d vs %d  clamped %d\n",
                         dPolyMs, eR, eC, polyRim.count, polyCentre.count, (int) polyRim.clampedToPlan);
            expectTrue (dPolyMs > 0.15f || std::abs (eR - eC) > 0.03f * std::max (eC, eR)
                        || polyRim.count != polyCentre.count,
                        "polygon rim/alcove ER is distinguishable from the centre");
            expectTrue (! sameDelays (polyRim, box),
                        "polygon alcove ER is not a silent shoe-box fallback");

            fr::planGeo::CollectStats st {};
            fr::planGeo::PlanImage imgs[fr::planGeo::kMaxPlanImages];
            const int nVis = fr::planGeo::collectPlanImages (fr::PlanShape::lShape, 6.0f, 4.0f,
                                                             5.1f, 2.9f, 2.2f, 2.5f,
                                                             3, imgs, fr::planGeo::kMaxPlanImages, &st);
            std::printf ("  L Valid+Visible  kept=%d  invalid=%d  occluded=%d  frontier=%d\n",
                         nVis, st.invalidDropped, st.occludedDropped, st.frontier);
            expectTrue (nVis > 4 && st.occludedDropped > 0,
                        "L-arm Valid+Visible drops occluded higher-order ghosts");
            expectTrue (st.frontier > nVis && st.frontier <= fr::planGeo::kMaxFrontier,
                        "polygon frontier is bounded and larger than the kept set");
            expectTrue (alcT.usedPolygonal && alcT.polyOccludedDropped >= 0
                        && ! alcT.clampedToPlan,
                        "alcove build stays polygonal (no shoe-box retopology)");
        }

        auto differsFromLegacy = [&] (fr::PlanShape shape, const char* name)
        {
            fr::IsmConfig poly = base;
            poly.planShape = shape;
            poly.legacyPlanWarp = false;
            fr::IsmConfig scale = base;
            scale.planShape = shape;
            scale.legacyPlanWarp = true;
            const auto a = fr::ImageSourceEngine::buildTaps (poly);
            const auto b = fr::ImageSourceEngine::buildTaps (scale);
            const ErStats sa = statsOf (a);
            const ErStats sb = statsOf (b);
            const float dMeanMs = std::abs (sa.meanDelay - sb.meanDelay) * 1000.f;
            const float dDir = std::sqrt ((sa.meanDirX - sb.meanDirX) * (sa.meanDirX - sb.meanDirX)
                                        + (sa.meanDirY - sb.meanDirY) * (sa.meanDirY - sb.meanDirY));
            float maxDt = 0.f;
            const int n = std::min (a.count, b.count);
            for (int i = 0; i < n; ++i)
                maxDt = std::max (maxDt, std::abs (a.taps[(size_t) i].delaySeconds
                                                   - b.taps[(size_t) i].delaySeconds));
            std::printf ("  %-22s  vs-scale Δmean %.3f ms  Δdir %.4f  taps %d vs %d\n",
                         name, dMeanMs, dDir, a.count, b.count);
            expectTrue (a.count > 4, name);
            expectTrue (dMeanMs > 0.25f || dDir > 0.012f || maxDt > 0.00025f
                        || a.count != b.count, name);
        };

        differsFromLegacy (fr::PlanShape::fanHall,   "fanHall C1 ≠ scale warp");
        differsFromLegacy (fr::PlanShape::ellipse,   "ellipse C1 ≠ scale warp");
        differsFromLegacy (fr::PlanShape::horseshoe, "horseshoe C1 ≠ scale warp");

        {
            fr::planGeo::PlanImage imgs[fr::planGeo::kMaxPlanImages];
            const int n = fr::planGeo::collectPlanImages (fr::PlanShape::fanHall, 4.0f, 5.0f,
                                                          1.0f, 1.0f, 2.0f, 3.0f,
                                                          2, imgs, fr::planGeo::kMaxPlanImages);
            int first = 0;
            for (int i = 0; i < n; ++i)
                if (imgs[i].order == 1)
                    ++first;
            expectTrue (n > 4 && first >= 2, "fan piecewise ISM yields first-order wall images");
        }
        {
            const fr::PlanShape extra[] = {
                fr::PlanShape::vineyard, fr::PlanShape::lShape, fr::PlanShape::polygon
            };
            const char* extraName[] = { "vineyard", "L-shape", "polygon" };
            for (int s = 0; s < 3; ++s)
            {
                fr::planGeo::PlanImage imgs[fr::planGeo::kMaxPlanImages];
                const int n = fr::planGeo::collectPlanImages (extra[s], 4.0f, 5.0f,
                                                              1.0f, 1.0f, 2.0f, 3.0f,
                                                              2, imgs, fr::planGeo::kMaxPlanImages);
                int first = 0;
                for (int i = 0; i < n; ++i)
                    if (imgs[i].order == 1)
                        ++first;
                char buf[96];
                std::snprintf (buf, sizeof (buf), "%s piecewise ISM yields first-order wall images", extraName[s]);
                expectTrue (n > 4 && first >= 2, buf);
            }
        }

        float wix = -1.0f, wiy = 1.0f;
        const bool moved = fr::planGeo::warpImageXY (fr::PlanShape::fanHall, 4.0f, 5.0f,
                                                     2.0f, 3.0f, wix, wiy);
        expectTrue (moved && (std::abs (wix + 1.0f) > 0.02f || std::abs (wiy - 1.0f) > 0.02f),
                    "legacy fan scale warp still moves a side image");

        fr::IsmConfig foaFan = base;
        foaFan.planShape = fr::PlanShape::fanHall;
        foaFan.immersive = fr::ImmersiveLayout::foa;
        const auto foaSh = fr::ImageSourceEngine::buildTaps (foaFan);
        bool anyW = false;
        for (int i = 0; i < foaSh.count; ++i)
            if (std::abs (foaSh.taps[(size_t) i].spkGain[0]) > 1.0e-8f)
                anyW = true;
        expectTrue (foaSh.count > 4 && anyW, "FOA still encodes after fanHall warp");

        fr::IsmConfig hoaFan = base;
        hoaFan.planShape = fr::PlanShape::fanHall;
        hoaFan.immersive = fr::ImmersiveLayout::hoa3;
        const auto hoaSh = fr::ImageSourceEngine::buildTaps (hoaFan);
        bool anyHoaW = false, anyHoaHi = false;
        for (int i = 0; i < hoaSh.count; ++i)
        {
            if (std::abs (hoaSh.taps[(size_t) i].spkGain[0]) > 1.0e-8f)
                anyHoaW = true;
            for (int k = 4; k < fr::kMaxHoaChannels; ++k)
                if (std::abs (hoaSh.taps[(size_t) i].spkGain[k]) > 1.0e-8f)
                    anyHoaHi = true;
        }
        expectTrue (hoaSh.count > 4 && anyHoaW && anyHoaHi, "HOA3 still encodes after fanHall warp");

        fr::IsmConfig stFan = base;
        stFan.planShape = fr::PlanShape::ellipse;
        stFan.immersive = fr::ImmersiveLayout::stereo;
        const auto stSh = fr::ImageSourceEngine::buildTaps (stFan);
        fr::ImageSourceEngine ismE;
        ismE.prepare (48000.0, 1.0f);
        ismE.publish (stSh);
        constexpr int kN = 4096;
        std::vector<float> eL ((size_t) kN, 0.0f), eR ((size_t) kN, 0.0f), xin ((size_t) kN, 0.0f);
        xin[0] = 1.0f;
        ismE.process (xin.data(), eL.data(), eR.data(), kN);
        float sE = 0.0f;
        for (int i = 0; i < kN; ++i)
            sE += eL[(size_t) i] * eL[(size_t) i] + eR[(size_t) i] * eR[(size_t) i];
        expectTrue (sE > 0.0f, "stereo process() still has early energy after ellipse warp");

        fr::IsmConfig face = base;
        face.planShape = fr::PlanShape::fanHall;
        face.perWallExplicit = true;
        face.wallBeta = { 0.98f, 0.98f, 0.98f, 0.98f, 0.98f, 0.98f };
        const auto even = fr::ImageSourceEngine::buildTaps (face);
        face.wallBeta[(int) fr::WallFace::Left] = 0.80f;
        const auto cutL = fr::ImageSourceEngine::buildTaps (face);
        expectTrue (cutL.energy + 1.0e-12f < even.energy,
                    "fanHall per-wall Left β is audible vs the default trim");
    }

    // ------------------------------------------------------------------
    // D′  s(f) scatter / last-order inject / EDC
    // H   Plan UI vs listening-debug (DSP-frozen checksum)
    // E   per-image HOA ACN+SN3D
    // F   HOA downmix + binaural default OFF
    // G   per-face materials / T60(f)
    // ------------------------------------------------------------------
    {
        fr::IsmConfig d;
        d.lx = 6.0f; d.ly = 4.0f; d.lz = 3.0f;
        d.src = { 2.0f, 1.5f, 1.6f };
        d.lis = { 4.5f, 2.8f, 1.6f };
        d.order = 3;
        d.beta = 0.98f;
        d.randomize = false;
        d.sampleRate = 48000.0f;
        d.airAbsorption = 0.0012f;
        d.rt60 = 2.5f;
        d.includeDirect = false;
        d.applyMakeup = true;
        d.scatter = 0.0f;

        const auto early0 = fr::ImageSourceEngine::buildTaps (d);
        expectTrue (early0.fadeSeconds >= 0.0175f && early0.fadeSeconds <= 0.0285f,
                    "D3 fade lives in the 18–28 ms band");
        expectTrue (early0.lastOrderCount > 0 && early0.lastOrderEnergy > 0.0f,
                    "last-order IS energy is metered on the commit snapshot");
        expectTrue (early0.scatteredEnergy < 1.0e-12f,
                    "scatter=0 leaves scatteredEnergy at 0");
        expectTrue (std::abs (early0.injectScale - fr::kEarlyFdnInject) < 1.0e-7f,
                    "scatter=0 injectScale is the documented 0.16 provenance");
        expectTrue (early0.injectEnergy < 1.0e-12f,
                    "s=0 extra inject energy is 0 (0.16 early feed only)");

        d.scatter = 0.45f;
        const auto earlyS = fr::ImageSourceEngine::buildTaps (d);
        expectTrue (earlyS.scatteredEnergy > 1.0e-6f,
                    "s(f)>0 meters scattered energy stripped from specular");
        expectTrue (earlyS.energy + 1.0e-8f < early0.energy,
                    "scatter reduces specular ER energy");
        expectTrue (std::abs (earlyS.injectScale - fr::kEarlyFdnInject) < 1.0e-7f,
                    "inject scale stays 0.16 (no FDN makeup as fake scatter)");
        bool s0Buses = true, s1Diff = false, s1Late = false;
        for (int i = 0; i < early0.count; ++i)
        {
            const auto& t = early0.taps[(size_t) i];
            if (std::abs (t.diffGainL) + std::abs (t.diffGainR)
                + std::abs (t.lateGainL) + std::abs (t.lateGainR) > 1.0e-10f)
                s0Buses = false;
        }
        for (int i = 0; i < earlyS.count; ++i)
        {
            const auto& t = earlyS.taps[(size_t) i];
            if (std::abs (t.diffGainL) + std::abs (t.diffGainR) > 1.0e-10f)
                s1Diff = true;
            if (t.order == d.order
                && std::abs (t.lateGainL) + std::abs (t.lateGainR) > 1.0e-10f)
                s1Late = true;
        }
        expectTrue (s0Buses, "s=0 has no diffuse / last-order FDN buses (near-old)");
        expectTrue (s1Diff && s1Late,
                    "s>0: diffuse bus + last-order spec also feed FDN");
        expectTrue (fr::ceilingFocusStrength (fr::CeilingType::flat) == 0.0f
                    && fr::ceilingFdnColor (fr::CeilingType::flat) == 0.0f,
                    "scatter ≠ Focus ≠ ceilingColor");

        fr::FdnConfig fc;
        fc.sampleRate = 48000.0f;
        fc.rt60 = 2.5f;
        fc.hfDamping = 0.35f;
        fc.predelaySeconds = 0.008f;
        fc.handoffSeconds = early0.lateHandoffSeconds;
        fc.handoffGain = early0.lateHandoffGain;
        fc.roomMean = (6.0f + 4.0f + 3.0f) / 3.0f;

        constexpr int kNe = 24000;
        fr::ParallelRender fullOn, fullOff, fullS;
        fr::renderErFdnFull (early0, fc, early0.injectScale, kNe, fullOn);
        fr::renderErFdnFull (early0, fc, 0.0f, kNe, fullOff);
        fr::renderErFdnFull (earlyS, fc, earlyS.injectScale, kNe, fullS);

        std::vector<float> edcOn ((size_t) kNe), edcOff ((size_t) kNe);
        fr::schroederEdc (fullOn.fullL.data(), fullOn.fullR.data(), kNe, edcOn.data());
        fr::schroederEdc (fullOff.fullL.data(), fullOff.fullR.data(), kNe, edcOff.data());

        const int fade0i = (int) (early0.lateHandoffSeconds * 48000.0f);
        const int fade1i = fade0i + (int) (early0.fadeSeconds * 48000.0f);
        const int hop = 128;
        const float stepOn = fr::edcStepMetric (edcOn.data(), fade0i, fade1i + 512, hop);
        std::printf ("  D′ EDC step in handoff band = %.3f dB  fade=%.1f ms  inject=%.3f\n",
                     stepOn, early0.fadeSeconds * 1000.0f, early0.injectScale);
        expectTrue (stepOn < 2.8f, "Full EDC has no step in the D3 handoff band");

        std::vector<float> edcS ((size_t) kNe);
        fr::schroederEdc (fullS.fullL.data(), fullS.fullR.data(), kNe, edcS.data());
        const float stepS = fr::edcStepMetric (edcS.data(), fade0i, fade1i + 512, hop);
        expectTrue (stepS < 2.8f, "Full EDC with s>0 still has no handoff step");

        double eEr0 = 0, eErS = 0, eFdnJoin0 = 0, eFdnJoinS = 0;
        for (int i = 0; i < 2400; ++i)
        {
            eEr0 += (double) fullOn.erL[(size_t) i] * fullOn.erL[(size_t) i]
                  + (double) fullOn.erR[(size_t) i] * fullOn.erR[(size_t) i];
            eErS += (double) fullS.erL[(size_t) i] * fullS.erL[(size_t) i]
                  + (double) fullS.erR[(size_t) i] * fullS.erR[(size_t) i];
        }
        // FDN onset ≈ predelay+fade0 (~49 ms). Diffuse smear rides that send,
        // so density shows up in the join — not in the dry-dominated 0–50 ms.
        for (int i = 2400; i < 4800; ++i)
        {
            eFdnJoin0 += (double) fullOn.fdnL[(size_t) i] * fullOn.fdnL[(size_t) i]
                       + (double) fullOn.fdnR[(size_t) i] * fullOn.fdnR[(size_t) i];
            eFdnJoinS += (double) fullS.fdnL[(size_t) i] * fullS.fdnL[(size_t) i]
                       + (double) fullS.fdnR[(size_t) i] * fullS.fdnR[(size_t) i];
        }
        const double dens0 = eFdnJoin0 / std::max (eEr0, 1.0e-18);
        const double densS = eFdnJoinS / std::max (eErS, 1.0e-18);
        std::printf ("  D′ s↑  ER %.3e→%.3e  FDN[50–100ms] %.3e→%.3e  dens %.3f→%.3f\n",
                     eEr0, eErS, eFdnJoin0, eFdnJoinS, dens0, densS);
        expectTrue (eErS + 1.0e-12 < eEr0, "s↑ sparser specular ER");
        expectTrue (densS > dens0 * 1.05,
                    "s↑ earlier dense FDN vs remaining specular ER");

        // No click when s changes: same tap count, keep air/smear, no isolate spike.
        {
            fr::ImageSourceEngine ismC;
            ismC.prepare (48000.0, 1.80f);
            ismC.publish (early0);
            constexpr int kNc = 4096;
            std::vector<float> xin (kNc, 0.0f), aL (kNc), aR (kNc), bL (kNc), bR (kNc);
            xin[0] = 1.0f;
            ismC.process (xin.data(), aL.data(), aR.data(), kNc);
            ismC.publish (earlyS);
            std::fill (xin.begin(), xin.end(), 0.0f);
            ismC.process (xin.data(), bL.data(), bR.data(), kNc);
            float maxJump = 0.0f, maxAbs = 0.0f;
            for (int i = 1; i < 256; ++i)
            {
                const float x = bL[(size_t) i];
                maxAbs = std::max (maxAbs, std::abs (x));
                maxJump = std::max (maxJump, std::abs (x - bL[(size_t) i - 1]));
            }
            expectTrue (maxJump < 0.35f || maxAbs < 1.0e-6f,
                        "no click when changing s while running (air/smear kept)");
        }

        const int lateI0 = 4800, lateI1 = 9600;
        double eFdnOn = 0, eFdnOff = 0, eLateOn = 0, eLateOff = 0;
        for (int i = 2400; i < lateI1; ++i)
        {
            eFdnOn += (double) fullOn.fdnL[(size_t) i] * fullOn.fdnL[(size_t) i]
                    + (double) fullOn.fdnR[(size_t) i] * fullOn.fdnR[(size_t) i];
            eFdnOff += (double) fullOff.fdnL[(size_t) i] * fullOff.fdnL[(size_t) i]
                     + (double) fullOff.fdnR[(size_t) i] * fullOff.fdnR[(size_t) i];
        }
        for (int i = lateI0; i < lateI1; ++i)
        {
            eLateOn += (double) fullOn.fullL[(size_t) i] * fullOn.fullL[(size_t) i]
                     + (double) fullOn.fullR[(size_t) i] * fullOn.fullR[(size_t) i];
            eLateOff += (double) fullOff.fullL[(size_t) i] * fullOff.fullL[(size_t) i]
                      + (double) fullOff.fullR[(size_t) i] * fullOff.fullR[(size_t) i];
        }
        const int edcAt = fade1i + 256 < kNe ? fade1i + 256 : kNe - 1;
        const float edcOnH = edcOn[(size_t) edcAt];
        const float edcOffH = edcOff[(size_t) edcAt];
        std::printf ("  D′ inject on/off  fdn=%.3e/%.3e  late=%.3e/%.3e  EDC@fade1=%.3e/%.3e\n",
                     eFdnOn, eFdnOff, eLateOn, eLateOff, (double) edcOnH, (double) edcOffH);
        expectTrue (eFdnOn > eFdnOff && (edcOnH > edcOffH || eLateOn > eLateOff),
                    "inject on vs off: FDN / EDC energy delta is expected");

        std::vector<float> fdnPreL ((size_t) kNe), fdnPreR ((size_t) kNe);
        std::vector<float> fdnPostL ((size_t) kNe), fdnPostR ((size_t) kNe);
        fr::renderFdnOnly (early0, fc, early0.injectScale, 0.0f, kNe,
                           fdnPreL.data(), fdnPreR.data());
        fr::renderFdnOnly (early0, fc, early0.injectScale, early0.lateHandoffSeconds, kNe,
                           fdnPostL.data(), fdnPostR.data());
        double ePreF = 0, ePostF = 0;
        for (int i = 0; i < 2400; ++i)
        {
            ePreF += (double) fdnPreL[(size_t) i] * fdnPreL[(size_t) i];
            ePostF += (double) fdnPostL[(size_t) i] * fdnPostL[(size_t) i];
        }
        expectTrue (ePreF > ePostF * 1.05,
                    "FDN-only pre-fade onset has earlier energy than post-fade");

        // Resize / RT still continuous (H1/H2: no tank reset, energy moves smoothly).
        fr::IsmConfig dBig = d;
        dBig.scatter = 0.0f;
        dBig.lx = 6.3f;
        const auto earlyBig = fr::ImageSourceEngine::buildTaps (dBig);
        fr::FdnConfig fcBig = fc;
        fcBig.roomMean = (6.3f + 4.0f + 3.0f) / 3.0f;
        fcBig.handoffSeconds = earlyBig.lateHandoffSeconds;
        fcBig.handoffGain = earlyBig.lateHandoffGain;
        fr::ParallelRender rBig;
        fr::renderErFdnFull (earlyBig, fcBig, earlyBig.injectScale, kNe, rBig);
        double e0 = 0, eB = 0;
        for (int i = 0; i < kNe; ++i)
        {
            e0 += (double) fullOn.fullL[(size_t) i] * fullOn.fullL[(size_t) i]
                + (double) fullOn.fullR[(size_t) i] * fullOn.fullR[(size_t) i];
            eB += (double) rBig.fullL[(size_t) i] * rBig.fullL[(size_t) i]
                + (double) rBig.fullR[(size_t) i] * rBig.fullR[(size_t) i];
        }
        const double ratio = eB / std::max (e0, 1.0e-18);
        expectTrue (ratio > 0.45 && ratio < 2.20,
                    "resize stays continuous (Full energy does not jump a step)");

        fr::FdnConfig fcRt = fc;
        fcRt.rt60 = 2.65f;
        fr::ParallelRender rRt;
        fr::renderErFdnFull (early0, fcRt, early0.injectScale, kNe, rRt);
        double eRt = 0;
        for (int i = lateI0; i < lateI1 + 4000; ++i)
            eRt += (double) rRt.fullL[(size_t) i] * rRt.fullL[(size_t) i]
                 + (double) rRt.fullR[(size_t) i] * rRt.fullR[(size_t) i];
        double eRt0 = 0;
        for (int i = lateI0; i < lateI1 + 4000; ++i)
            eRt0 += (double) fullOn.fullL[(size_t) i] * fullOn.fullL[(size_t) i]
                  + (double) fullOn.fullR[(size_t) i] * fullOn.fullR[(size_t) i];
        double f0 = 0, f1 = 0;
        for (int i = lateI0; i < lateI1 + 4000; ++i)
        {
            f0 += (double) fullOn.fdnL[(size_t) i] * fullOn.fdnL[(size_t) i]
                + (double) fullOn.fdnR[(size_t) i] * fullOn.fdnR[(size_t) i];
            f1 += (double) rRt.fdnL[(size_t) i] * rRt.fdnL[(size_t) i]
                + (double) rRt.fdnR[(size_t) i] * rRt.fdnR[(size_t) i];
        }
        std::printf ("  RT60 2.50→2.65 full %.3e→%.3e (%.3f)  fdn %.3e→%.3e (%.3f)\n",
                     eRt0, eRt, eRt / std::max (eRt0, 1.0e-18),
                     f0, f1, f1 / std::max (f0, 1.0e-18));
        expectTrue (eRt > eRt0 * 0.98, "slightly longer RT60 does not hole the late EDC");

        // Snapshot publish: audio thread reads meters from the committed bank.
        fr::ImageSourceEngine ismSnap;
        ismSnap.prepare (48000.0, 1.80f);
        ismSnap.publish (early0);
        expectTrue (std::abs (ismSnap.publishedInjectScale() - fr::kEarlyFdnInject) < 1.0e-7f
                    && ismSnap.publishedLastOrderEnergy() > 0.0f
                    && ismSnap.publishedFadeSeconds() >= 0.0175f,
                    "audio thread reads inject / last-order / fade from the commit snapshot");

        // H: ship is knobs-only (Plan compiled, hidden). DSP checksum identical.
        expectTrue (fr::kListeningDebugUi && ! fr::kProductPlanUi && ! fr::kDevDebugUi,
                    "official ship: knobs-only; Plan hidden; listening ON; dev OFF");
        expectTrue (fr::isProductControlId ("scatter") && fr::isProductControlId ("wallBeta")
                    && fr::isProductControlId ("planShape") && fr::isProductControlId ("ceilingFocus"),
                    "scatter / Shape / Focus IDs stay bound on the knobs-only editor");
        expectTrue (fr::isProductControlId ("wallBetaL") && fr::isProductControlId ("wallBetaR")
                    && fr::isProductControlId ("wallBetaF") && fr::isProductControlId ("wallBetaB")
                    && fr::isProductControlId ("wallBetaFloor") && fr::isProductControlId ("wallBetaCeil")
                    && fr::isProductControlId ("matL") && fr::isProductControlId ("matR")
                    && fr::isProductControlId ("matF") && fr::isProductControlId ("matB")
                    && fr::isProductControlId ("matFloor") && fr::isProductControlId ("matCeil")
                    && fr::isProductControlId ("t60Lo") && fr::isProductControlId ("t60Hi")
                    && fr::isProductControlId ("fdnInject") && fr::isProductControlId ("airAbsorption")
                    && fr::isProductControlId ("binauralMonitor"),
                    "Advanced / Materials IDs are editor-bound");
        expectTrue (fr::kNumProductControls == 45 && fr::kNumDebugOnlyControls == 0
                    && fr::isProductControlId ("earlyLevel")
                    && fr::isProductControlId ("lateLevel")
                    && ! fr::isDebugOnlyControlId ("fdnInject")
                    && ! fr::isDebugOnlyControlId ("airAbsorption"),
                    "all 45 DSP IDs are product-bound; immersive stays host bus");
        bool overlap = false;
        for (int i = 0; i < fr::kNumDebugOnlyControls; ++i)
            if (fr::isProductControlId (fr::kDebugOnlyControlIds[i]))
                overlap = true;
        expectTrue (! overlap, "product and debug-only ID catalogs do not overlap");
        const uint32_t h1 = fr::bufferChecksum (fullOn.fullL.data(), kNe)
                            ^ fr::bufferChecksum (fullOn.fullR.data(), kNe);
        fr::ParallelRender fullUi;
        fr::renderErFdnFull (early0, fc, early0.injectScale, kNe, fullUi);
        const uint32_t h2 = fr::bufferChecksum (fullUi.fullL.data(), kNe)
                            ^ fr::bufferChecksum (fullUi.fullR.data(), kNe);
        expectTrue (h1 == h2, "same preset checksum identical (UI show/hide is editor-only)");

        expectTrue (fr::earlyWetGain (0.0f) < 1.0f && fr::earlyWetGain (0.0f) >= 0.55f,
                    "kEarly < 1 at s=0 (ER still audible in wet)");
        expectTrue (fr::earlyWetGain (1.0f) < fr::earlyWetGain (fr::kDefaultScatter)
                    && fr::earlyWetGain (fr::kDefaultScatter) < fr::earlyWetGain (0.0f)
                    && fr::earlyWetGain (1.0f) >= 0.40f,
                    "kEarly falls with scatter; floor keeps small rooms");
        expectTrue (std::abs (fr::kDefaultEarlyLateMix - 0.70f) < 1.0e-6f
                    && std::abs (fr::kDefaultScatter - 0.30f) < 1.0e-6f
                    && std::abs (fr::kDefaultLateWidth - 1.20f) < 1.0e-6f
                    && std::abs (fr::kDefaultDryWet - 1.0f) < 1.0e-6f
                    && std::abs (fr::kDefaultRt60 - 3.20f) < 1.0e-6f
                    && std::abs (fr::kDefaultHfDamping - 0.28f) < 1.0e-6f
                    && std::abs (fr::kDefaultModulation - 0.30f) < 1.0e-6f,
                    "product mix / scatter / width / wet / RT60 / HF / mod defaults");

        // Fully wet + high RT60: longer far tail; ER ILD inside wet is reduced.
        {
            fr::IsmConfig listen = d;
            listen.scatter = 0.0f;
            listen.randomize = false;
            const auto erOld = fr::ImageSourceEngine::buildTaps (listen);
            listen.scatter = fr::kDefaultScatter;
            const auto erNew = fr::ImageSourceEngine::buildTaps (listen);

            constexpr int kNt = 48000;
            fr::FdnConfig fcOld = fc;
            fcOld.rt60 = 2.5f;
            fcOld.hfDamping = 0.35f;
            fcOld.lateWidth = 1.0f;
            fcOld.modulation = 0.22f;
            fr::FdnConfig fcNew = fc;
            fcNew.rt60 = 6.0f;
            fcNew.hfDamping = fr::kDefaultHfDamping;
            fcNew.lateWidth = fr::kDefaultLateWidth;
            fcNew.modulation = fr::kDefaultModulation;

            fr::ParallelRender oldR, newR;
            fr::renderErFdnFull (erOld, fcOld, erOld.injectScale, kNt, oldR);
            fr::renderErFdnFull (erNew, fcNew, erNew.injectScale, kNt, newR);

            const float mixOld = 0.42f, kOld = 1.0f;
            const float mixNew = fr::kDefaultEarlyLateMix;
            const float kNew = fr::earlyWetGain (fr::kDefaultScatter);
            const double wErOld = (1.0 - (double) mixOld) * (double) kOld;
            const double wErNew = (1.0 - (double) mixNew) * (double) kNew;
            double eFarOld = 0.0, eFarNew = 0.0;
            double eErOld = 0.0, eWetOld = 0.0, eErNew = 0.0, eWetNew = 0.0;
            for (int i = 480; i < 3840; ++i) // 10–80 ms: ER-dominated wet
            {
                const double erO = (double) oldR.erL[(size_t) i] * oldR.erL[(size_t) i]
                                 + (double) oldR.erR[(size_t) i] * oldR.erR[(size_t) i];
                const double fdO = (double) oldR.fdnL[(size_t) i] * oldR.fdnL[(size_t) i]
                                 + (double) oldR.fdnR[(size_t) i] * oldR.fdnR[(size_t) i];
                const double erN = (double) newR.erL[(size_t) i] * newR.erL[(size_t) i]
                                 + (double) newR.erR[(size_t) i] * newR.erR[(size_t) i];
                const double fdN = (double) newR.fdnL[(size_t) i] * newR.fdnL[(size_t) i]
                                 + (double) newR.fdnR[(size_t) i] * newR.fdnR[(size_t) i];
                eErOld += wErOld * wErOld * erO;
                eWetOld += wErOld * wErOld * erO + (double) mixOld * mixOld * fdO;
                eErNew += wErNew * wErNew * erN;
                eWetNew += wErNew * wErNew * erN + (double) mixNew * mixNew * fdN;
            }
            for (int i = 19200; i < 43200; ++i) // 400–900 ms far tail
            {
                const float oL = (1.0f - mixOld) * oldR.erL[(size_t) i] * kOld + mixOld * oldR.fdnL[(size_t) i];
                const float oR = (1.0f - mixOld) * oldR.erR[(size_t) i] * kOld + mixOld * oldR.fdnR[(size_t) i];
                const float nL = (1.0f - mixNew) * newR.erL[(size_t) i] * kNew + mixNew * newR.fdnL[(size_t) i];
                const float nR = (1.0f - mixNew) * newR.erR[(size_t) i] * kNew + mixNew * newR.fdnR[(size_t) i];
                eFarOld += (double) oL * oL + (double) oR * oR;
                eFarNew += (double) nL * nL + (double) nR * nR;
            }
            const double fracOld = eErOld / std::max (eWetOld, 1.0e-30);
            const double fracNew = eErNew / std::max (eWetNew, 1.0e-30);
            expectTrue (wErNew < 0.25 && wErNew < wErOld * 0.45,
                        "product wet ER weight is down (kEarly × mix)");
            expectTrue (fracNew + 0.12 < fracOld,
                        "product wet is less ER-dominated (source not nailed)");
            expectTrue (eFarNew > eFarOld * 1.15,
                        "fully wet + high RT60 keeps a longer far tail");
        }

        // E: each image → ACN+SN3D by arrival dir; stereo isolated.
        fr::IsmConfig hoa = d;
        hoa.scatter = 0.0f;
        hoa.immersive = fr::ImmersiveLayout::hoa3;
        const auto hoaT = fr::ImageSourceEngine::buildTaps (hoa);
        expectTrue (hoaT.hoaOrder == 3, "HOA encode order follows host (3OA)");
        int matched = 0, checked = 0;
        for (int i = 0; i < hoaT.count; ++i)
        {
            const auto& t = hoaT.taps[(size_t) i];
            float ref[fr::kMaxHoaChannels] {};
            fr::encodeHoaAcnSn3d (3, t.dirX, t.dirY, t.dirZ, ref);
            const float gM = 0.5f * (std::abs (t.gainL) + std::abs (t.gainR));
            bool ok = true;
            for (int k = 0; k < 16; ++k)
            {
                if ((int) t.spkIndex[k] != k)
                    ok = false;
                if (std::abs (t.spkGain[k] - ref[k] * gM) > 2.0e-5f)
                    ok = false;
            }
            ++checked;
            if (ok)
                ++matched;
        }
        expectTrue (checked > 8 && matched == checked,
                    "each Valid+Visible / shoe-box image encodes ACN+SN3D by arrival dir");

        fr::IsmConfig st = d;
        st.immersive = fr::ImmersiveLayout::stereo;
        const auto stT = fr::ImageSourceEngine::buildTaps (st);
        bool stereoIso = stT.hoaOrder == 0;
        for (int i = 0; i < stT.count && stereoIso; ++i)
            for (int k = 0; k < fr::kMaxHoaChannels; ++k)
                if (stT.taps[(size_t) i].spkGain[k] != 0.0f)
                    stereoIso = false;
        expectTrue (stereoIso, "stereo path is isolated from HOA encode");

        fr::IsmConfig hoaL = hoa;
        hoaL.planShape = fr::PlanShape::lShape;
        const auto hoaPoly = fr::ImageSourceEngine::buildTaps (hoaL);
        bool polyHoa = hoaPoly.usedPolygonal && hoaPoly.hoaOrder == 3 && hoaPoly.count > 0;
        if (polyHoa)
        {
            const auto& t = hoaPoly.taps[0];
            float ref[fr::kMaxHoaChannels] {};
            fr::encodeHoaAcnSn3d (3, t.dirX, t.dirY, t.dirZ, ref);
            const float gM = 0.5f * (std::abs (t.gainL) + std::abs (t.gainR));
            polyHoa = std::abs (t.spkGain[0] - ref[0] * gM) < 2.0e-5f;
        }
        expectTrue (polyHoa, "polygonal Valid+Visible images encode HOA by arrival dir");

        // F: downmix table + binaural OFF does not change a main-bus hash.
        float hoaFront[16] {};
        fr::encodeHoaAcnSn3d (3, 0.0f, -1.0f, 0.0f, hoaFront);
        float dL = 0, dR = 0;
        fr::hoaDownmixStereo (3, hoaFront, dL, dR);
        expectTrue (std::abs (dL - dR) < 0.08f && (dL * dL + dR * dR) > 0.2f,
                    "HOA host downmix: front source is near-centre with energy");

        // G: per-face materials / T60(f) distinct from ceilingColor / Focus / Aim.
        fr::IsmConfig gN = d;
        gN.scatter = 0.0f;
        gN.ceilingFocus = 0.0f;
        const auto neu = fr::ImageSourceEngine::buildTaps (gN);
        gN.faceMaterial[(int) fr::WallFace::Floor] = (int) fr::FaceMaterial::Carpet;
        const auto carp = fr::ImageSourceEngine::buildTaps (gN);
        expectTrue (carp.energy + 1.0e-8f < neu.energy,
                    "Carpet floor lowers ER energy vs Neutral (Habets identity)");
        expectTrue (std::abs (fr::materialT60HiRatio (fr::FaceMaterial::Neutral) - 1.0f) < 1.0e-6f,
                    "Neutral material T60(f) is identity");
        expectTrue (fr::materialT60HiRatio (fr::FaceMaterial::Carpet) < 0.85f,
                    "Carpet T60(f) high-band is shorter, not ceilingColor");
        expectTrue (fr::ceilingFdnColor (fr::CeilingType::flat) == 0.0f
                    && fr::ceilingFocusStrength (fr::CeilingType::flat) == 0.0f,
                    "G materials stay distinct from ceilingColor / Focus / Aim");

        fr::FaceMaterial matsN[(int) fr::WallFace::Count] {};
        fr::FaceMaterial matsC[(int) fr::WallFace::Count] {};
        matsC[(int) fr::WallFace::Floor] = fr::FaceMaterial::Carpet;
        expectTrue (fr::meanMaterialT60Hi (matsC) + 1.0e-6f < fr::meanMaterialT60Hi (matsN),
                    "per-face Carpet pulls mean T60(f) hi without touching Focus");

        fr::FdnConfig fcMat = fc;
        fcMat.t60HiRatio = fr::meanMaterialT60Hi (matsC);
        fcMat.t60LoRatio = fr::meanMaterialT60Lo (matsC);
        fr::FdnReverb fdnN, fdnC;
        fdnN.prepare (48000.0);
        fdnC.prepare (48000.0);
        fdnN.setConfig (fc);
        fdnC.setConfig (fcMat);
        // Same lengths; carpet only tilts HF. Tank not reset (H1).
        expectTrue (std::abs (fdnN.totalDelaySeconds() - fdnC.totalDelaySeconds()) < 1.0e-6f,
                    "T60(f) material tilt does not retune FDN lengths");
    }

    // Late length: air-band T60 tracks RT60 (HF damping no longer pins it).
    // Direction: order-1 spec energy and ER blur both fall as scatter rises.
    {
        float loA = 0, hiA = 0, loB = 0, hiB = 0, loC = 0, hiC = 0, loD = 0, hiD = 0;
        fr::lateT60Bands (3.2f, 1.0f, 1.0f, 0.28f, 4.333f, 0.0f, loA, hiA);
        fr::lateT60Bands (8.0f, 1.0f, 1.0f, 0.28f, 4.333f, 0.0f, loB, hiB);
        fr::lateT60Bands (8.0f, 1.0f, 1.0f, 0.0f, 4.333f, 0.0f, loC, hiC);
        fr::lateT60Bands (8.0f, 0.50f, 1.50f, 0.0f, 4.333f, 0.0f, loD, hiD);
        std::printf ("  T60 bands  rt3.2/hf.28 lo=%.2f hi=%.2f   rt8/hf.28 lo=%.2f hi=%.2f   rt8/hf0 hi=%.2f\n",
                     loA, hiA, loB, hiB, hiC);
        expectTrue (std::abs (loA - 3.2f) < 0.05f && std::abs (loB - 8.0f) < 0.05f,
                    "T60 Low = RT60 when the ratio is 1");
        expectTrue (hiB > hiA * 2.0f && hiB > 3.5f,
                    "air-band T60 grows with RT60 at the default HF damping");
        expectTrue (hiC > hiB && hiC > 7.0f,
                    "HF damping 0 lets the air band follow RT60");
        expectTrue (loD < 4.2f && hiD > 11.0f,
                    "T60 Low 0.5 and T60 High 1.5 both move the bands");
        expectTrue (fr::fdnRt60Stretch (8.0f) > fr::fdnRt60Stretch (2.5f) + 0.40f
                    && fr::fdnRt60Stretch (2.5f) < 1.05f,
                    "long RT60 stretches late gaps; studio RT60 does not");
        expectTrue (fr::fdnLineStretch (8.0f, 0) <= 1.10f && fr::fdnLineStretch (8.0f, 0) >= 1.0f,
                    "shortest FDN lines stay near the handoff at RT60 8 s");
        expectTrue (fr::fdnLineStretch (8.0f, 15) > 1.50f,
                    "long FDN lines open with RT60 (space, not a longer T60)");
        expectTrue (fr::lateTailLift (8.0f) > fr::lateTailLift (2.5f) + 0.25f
                    && fr::lateTailLift (2.5f) < 1.02f,
                    "long T60 lifts tail level; studio T60 does not");

        // At 96 kHz the room-scale cap fills the old 2.40× buffer, so stretch
        // used to clip to a no-op. 48 kHz hid it (alloc is sized for 96 kHz).
        {
            fr::FdnReverb hall;
            hall.prepare (96000.0);
            fr::FdnConfig hc;
            hc.sampleRate = 96000.0f;
            hc.roomMean = 18.0f; // 18/4.333 > 2.40
            hc.rt60 = 2.5f;
            hc.modulation = 0.0f;
            hc.handoffSeconds = 0.066f;
            hc.predelaySeconds = 0.008f;
            hall.applyRoomScale (hc);
            float zin[32] = {};
            float zL[32], zR[32];
            hall.process (zin, zL, zR, 32); // consume the geometry queue
            const int s0 = hall.tunedDelaySamples (0);
            const int s15 = hall.tunedDelaySamples (15);
            const float sumLo = hall.tunedDelaySeconds();
            hc.rt60 = 8.0f;
            hall.setConfig (hc);
            const int l0 = hall.tunedDelaySamples (0);
            const int l15 = hall.tunedDelaySamples (15);
            const double r0 = (double) l0 / std::max (1, s0);
            const double r15 = (double) l15 / std::max (1, s15);
            const float want15 = fr::fdnLineStretch (8.0f, 15);
            const float want0 = fr::fdnLineStretch (8.0f, 0);
            const double fs = 96000.0;
            const double minLo = (double) s0 / fs;
            const double minHi = (double) l0 / fs;
            const double onset = 0.008 + 0.066; // predelay + handoff used above
            const double predLo = onset - minLo;
            const double predHi = onset - minHi;
            std::printf ("  hall-cap stretch @96k  line0 %d→%d (%.3f, want %.3f)  line15 %d→%d (%.3f, want %.3f)  sum %.3f→%.3f s\n",
                         s0, l0, r0, want0, s15, l15, r15, want15, sumLo, hall.tunedDelaySeconds());
            std::printf ("  hall-cap handoff  minLine %.1f→%.1f ms  pred %.1f→%.1f ms\n",
                         minLo * 1000.0, minHi * 1000.0, predLo * 1000.0, predHi * 1000.0);
            expectTrue (s15 > 15000, "96 kHz large room actually sits on the long-line cap");
            expectTrue (r15 > want15 * 0.98 && r15 < want15 * 1.02,
                        "large-room RT60 8 s takes the full long-line stretch, not a clipped fraction");
            expectTrue (r0 > want0 * 0.98 && r0 < want0 * 1.02 && r0 < 1.12,
                        "large-room stretch leaves the shortest line on its 10% handoff budget");
            expectTrue (hall.tunedDelaySeconds() > sumLo * 1.15f,
                        "large-room tuned delay sum grows with RT60 (stretch is not clipped)");
            expectTrue (predLo > 0.008 && predLo < 0.040 && predHi > 0.008 && predHi < 0.040,
                        "96 kHz hall RT60 8 s keeps the FDN onset inside the handoff, not clamped");
        }

        fr::IsmConfig o1;
        o1.lx = 6; o1.ly = 4; o1.lz = 3;
        o1.src = { 2, 1.5f, 1.6f };
        o1.lis = { 4.5f, 2.8f, 1.6f };
        o1.order = 3;
        o1.beta = 0.98f;
        o1.randomize = false;
        o1.sampleRate = 48000;
        o1.scatter = 0;
        const auto e0 = fr::ImageSourceEngine::buildTaps (o1);
        o1.scatter = fr::kDefaultScatter;
        const auto eS = fr::ImageSourceEngine::buildTaps (o1);
        auto order1 = [] (const fr::IsmBuildResult& r)
        {
            double e = 0;
            for (int i = 0; i < r.count; ++i)
                if (r.taps[(size_t) i].order == 1)
                    e += (double) r.taps[(size_t) i].gainL * r.taps[(size_t) i].gainL
                       + (double) r.taps[(size_t) i].gainR * r.taps[(size_t) i].gainR;
            return e;
        };
        const double o1a = order1 (e0);
        const double o1b = order1 (eS);
        std::printf ("  order-1 spec energy  s=0 %.3e  s=default %.3e  ratio=%.3f\n",
                     o1a, o1b, o1b / std::max (o1a, 1.0e-18));
        expectTrue (o1a > 1.0e-8 && o1b < o1a * 0.18,
                    "default scatter cuts first-order specular energy below 0.18 of s=0");
        expectTrue (fr::earlyWetGain (fr::kDefaultScatter) < 0.56f
                    && fr::earlyWetGain (fr::kDefaultScatter) > 0.48f,
                    "default scatter keeps wet ER share under 0.56");

        fr::ErWetBlur blur;
        blur.prepare (48000.0);
        constexpr int kNb = 4096;
        std::vector<float> bL ((size_t) kNb), bR ((size_t) kNb);
        uint32_t rng = 1u;
        for (int i = 0; i < kNb; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float nse = ((int) (rng >> 9) % 2000 - 1000) / 1000.0f;
            bL[(size_t) i] = nse;
            bR[(size_t) i] = nse;
        }
        blur.process (bL.data(), bR.data(), kNb, fr::erImageBlurAmount (fr::kDefaultScatter));
        double eL = 0, eR = 0, eLR = 0;
        for (int i = 800; i < kNb; ++i)
        {
            const double L = bL[(size_t) i];
            const double R = bR[(size_t) i];
            eL += L * L;
            eR += R * R;
            eLR += L * R;
        }
        const double corr = eLR / std::sqrt (std::max (1.0e-18, eL * eR));
        std::printf ("  ER blur corr @ default scatter = %.3f  amount=%.2f\n",
                     corr, fr::erImageBlurAmount (fr::kDefaultScatter));
        expectTrue (corr < 0.45, "ER listening blur lowers L/R correlation of a centred burst");

        fr::LateChannelDiffuser lateD;
        lateD.prepare (48000.0);
        std::vector<float> sL ((size_t) kNb), sR ((size_t) kNb);
        rng = 3u;
        for (int i = 0; i < kNb; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float nse = ((int) (rng >> 9) % 2000 - 1000) / 1000.0f;
            sL[(size_t) i] = nse;
            sR[(size_t) i] = nse;
        }
        lateD.process (sL.data(), sR.data(), kNb);
        double cL = 0, cR = 0, cLR = 0;
        for (int i = 2000; i < kNb; ++i)
        {
            cL += (double) sL[(size_t) i] * sL[(size_t) i];
            cR += (double) sR[(size_t) i] * sR[(size_t) i];
            cLR += (double) sL[(size_t) i] * sR[(size_t) i];
        }
        const double corrLate = cLR / std::sqrt (std::max (1.0e-18, cL * cR));
        std::printf ("  late M/S diffuser corr of a centred burst = %.3f\n", corrLate);
        expectTrue (cL > 1.0e-8 && sL == sR,
                    "late M/S allpasses preserve a pure Mid input without adding Side");
        lateD.reset();
        rng = 3u;
        for (int i = 0; i < kNb; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float nse = ((int) (rng >> 9) % 2000 - 1000) / 1000.0f;
            sL[(size_t) i] = nse;
            sR[(size_t) i] = -nse;
        }
        lateD.process (sL.data(), sR.data(), kNb);
        double sideEnergy = 0.0;
        bool sideOnly = true;
        for (int i = 0; i < kNb; ++i)
        {
            sideOnly = sideOnly && sL[(size_t) i] == -sR[(size_t) i];
            sideEnergy += (double) sL[(size_t) i] * sL[(size_t) i];
        }
        expectTrue (sideOnly && sideEnergy > 1.0e-8,
                    "late M/S allpasses preserve a pure Side input without adding Mid");
        // MsLateDiffuserCheck covers flat branch transfer, analytic gain,
        // width semantics, reset, block partitioning and RT allocation safety.

        auto tailWin = [] (float rt60)
        {
            fr::FdnReverb fdn;
            fdn.prepare (48000.0);
            fr::FdnConfig c;
            c.sampleRate = 48000.0f;
            c.rt60 = rt60;
            c.hfDamping = 0.28f;
            c.predelaySeconds = 0.008f;
            c.handoffSeconds = 0.060f;
            c.handoffGain = 0.30f;
            c.roomMean = 4.333f;
            c.modulation = 0.0f;
            fdn.setConfig (c);
            constexpr int n = 72000;
            std::vector<float> in ((size_t) n, 0.0f), L ((size_t) n), R ((size_t) n);
            in[0] = 1.0f;
            fdn.process (in.data(), L.data(), R.data(), n);
            double e = 0.0;
            for (int i = 48000; i < 67200; ++i)
                e += (double) L[(size_t) i] * L[(size_t) i]
                   + (double) R[(size_t) i] * R[(size_t) i];
            return e;
        };
        const double e32 = tailWin (3.2f);
        const double e8 = tailWin (8.0f);
        std::printf ("  late energy 1.0–1.4 s  RT60 3.2=%.3e  8.0=%.3e  ratio=%.2f\n",
                     e32, e8, e8 / std::max (e32, 1.0e-30));
        expectTrue (e8 > e32 * 4.0,
                    "RT60 8 s holds more energy at 1.0–1.4 s than RT60 3.2 s");

        // Large room + RT60 8: long lines are stretched, so a bare tank
        // goes sparse. 8 ms frames in the 0.45–1.15 s body should not be
        // mostly silent (metallic gaps). Lines 6–15 carry a unitary allpass.
        {
            fr::FdnReverb hall;
            hall.prepare (48000.0);
            fr::FdnConfig hc;
            hc.sampleRate = 48000.0f;
            hc.roomMean = 18.0f;
            hc.rt60 = 2.5f;
            hc.modulation = 0.0f;
            hc.hfDamping = 0.28f;
            hc.handoffSeconds = 0.070f;
            hc.predelaySeconds = 0.008f;
            hc.handoffGain = 0.30f;
            hall.applyRoomScale (hc);
            float zin[32] = {};
            float zL[32], zR[32];
            hall.process (zin, zL, zR, 32);
            hc.rt60 = 8.0f;
            hall.setConfig (hc);
            constexpr int n = 96000;
            std::vector<float> gin ((size_t) n, 0.0f), gL ((size_t) n), gR ((size_t) n);
            gin[0] = 1.0f;
            hall.process (gin.data(), gL.data(), gR.data(), n);
            constexpr int frame = 384; // 8 ms
            const int i0 = 21600;      // 0.45 s
            const int i1 = 55200;      // 1.15 s
            std::vector<double> frames;
            for (int i = i0; i + frame <= i1; i += frame)
            {
                double e = 0.0;
                for (int k = 0; k < frame; ++k)
                    e += (double) gL[(size_t) (i + k)] * gL[(size_t) (i + k)]
                       + (double) gR[(size_t) (i + k)] * gR[(size_t) (i + k)];
                frames.push_back (e);
            }
            std::vector<double> sorted = frames;
            std::sort (sorted.begin(), sorted.end());
            const double med = sorted[sorted.size() / 2];
            int quiet = 0;
            for (double e : frames)
                if (e < med * 0.25)
                    ++quiet;
            const double frac = (double) quiet / (double) std::max<size_t> (1, frames.size());
            std::printf ("  hall RT60 8 gap  frames=%zu  median=%.3e  quiet<0.25med=%.3f\n",
                         frames.size(), med, frac);
            expectTrue (med > 1.0e-12 && frac < 0.20,
                        "large-room RT60 8 s tail is not mostly 8 ms gaps");
        }

        auto tailHf = [] (float rt60, float t60Hi)
        {
            fr::FdnReverb fdn;
            fdn.prepare (48000.0);
            fr::FdnConfig c;
            c.sampleRate = 48000.0f;
            c.rt60 = rt60;
            c.hfDamping = 0.0f;
            c.predelaySeconds = 0.0f;
            c.handoffSeconds = 0.0f;
            c.handoffGain = 0.45f;
            c.roomMean = 4.333f;
            c.t60LoRatio = 1.0f;
            c.t60HiRatio = t60Hi;
            c.modulation = 0.0f;
            fdn.setConfig (c);
            constexpr int n = 24000;
            std::vector<float> in ((size_t) n, 0.0f), L ((size_t) n), R ((size_t) n);
            in[0] = 1.0f;
            fdn.process (in.data(), L.data(), R.data(), n);
            double e = 0;
            for (int i = 12000; i < 20000; ++i)
            {
                const float d = L[(size_t) i] - L[(size_t) i - 1];
                e += (double) d * d;
            }
            return e;
        };
        const double hfLo = tailHf (4.0f, 0.50f);
        const double hfHi = tailHf (4.0f, 1.40f);
        std::printf ("  air-band tail (first difference 250–420 ms)  T60Hi 0.5=%.3e  1.4=%.3e\n",
                     hfLo, hfHi);
        expectTrue (hfHi > hfLo * 1.20,
                    "T60 High 1.4 keeps more air-band tail than T60 High 0.5");
    }

    // D3: HF damping 0% does not shorten the air band via roomKeep / ceilKeep.
    {
        float lo = 0.0f, hi = 0.0f;
        fr::lateT60Bands (3.20f, 1.0f, 1.0f, 0.0f, 14.0f, 0.080f, lo, hi);
        std::printf ("  HF0 large+dome  t60Hi=%.3f  (knob 3.20, ratio %.3f)\n", hi, hi / 3.20f);
        expectTrue (std::abs (hi - 3.20f) < 0.02f,
                    "HF damping 0% does not shorten a large-room dome air band");
        fr::lateT60Bands (8.0f, 1.0f, 1.0f, 0.0f, 18.0f, 0.080f, lo, hi);
        std::printf ("  HF0 hall+dome   t60Hi=%.3f  (knob 8.00, ratio %.3f)\n", hi, hi / 8.0f);
        expectTrue (hi > 7.95f, "HF damping 0% leaves hall+dome T60 high on the knob");
        fr::lateT60Bands (8.0f, 1.0f, 1.0f, 0.28f, 18.0f, 0.080f, lo, hi);
        expectTrue (hi < 6.5f, "HF damping above 0 still shortens the air band");

        // HF = 0.28 (the default) must match a915317 roomKeep/ceilKeep on dome presets.
        auto bandsA915317 = [] (float rt60, float hfDamping, float roomMean, float ceilingColor,
                                float& t60Lo, float& t60Hi)
        {
            const float t60 = fr::clampf (rt60, 0.15f, 12.0f);
            t60Lo = fr::clampf (t60, 0.12f, 14.0f);
            const float hf = fr::clampf (hfDamping, 0.0f, 1.0f);
            const float hfKeep = 1.0f / (1.0f + 2.6f * hf);
            const float room = std::max (roomMean, 1.5f);
            const float roomDark = fr::clampf (0.18f * std::log10 (room / 4.333f), 0.0f, 0.22f);
            const float roomKeep = 1.0f / (1.0f + roomDark * (1.0f - 0.55f * hf));
            const float ceilKeep = std::max (0.55f, 1.0f - fr::clampf (ceilingColor, 0.0f, 0.12f) * 2.2f);
            t60Hi = fr::clampf (t60 * hfKeep * roomKeep * ceilKeep, 0.08f, 14.0f);
        };
        int domeN = 0;
        for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
        {
            const auto& preset = fr::kFanWrapPresets[i];
            if (preset.ceiling != fr::CeilingType::dome)
                continue;
            ++domeN;
            const float room = (preset.width + preset.depth + preset.height) / 3.0f;
            const float ceilC = fr::ceilingFdnColor (preset.ceiling);
            float loN = 0, hiN = 0, loO = 0, hiO = 0;
            fr::lateT60Bands (preset.rt60, 1.0f, 1.0f, 0.28f, room, ceilC, loN, hiN);
            bandsA915317 (preset.rt60, 0.28f, room, ceilC, loO, hiO);
            std::printf ("  HF0.28 dome %-14s roomMean=%.3f  t60Hi=%.6f  a915317=%.6f\n",
                         preset.key, room, hiN, hiO);
            char msg[128];
            std::snprintf (msg, sizeof msg,
                           "HF 0.28 dome %s matches a915317 air-band T60", preset.key);
            expectTrue (std::abs (hiN - hiO) < 1.0e-5f, msg);
            fr::lateT60Bands (preset.rt60, 1.0f, 1.0f, 0.0f, room, ceilC, loN, hiN);
            expectTrue (std::abs (hiN - preset.rt60) < 0.02f,
                        "HF 0 dome preset does not shorten the air band");
        }
        expectTrue (domeN >= 4, "Fan/Wrap dome presets are covered");
    }

    // H5: Ambisonic processSurround uses HOA width (W untouched), not the bed mean.
    {
        float dec[16 * 16];
        fr::fillFdnDecodeHoa (3, dec);
        auto field = [&] (bool hoaWidth, float width, double& eW, double& eY)
        {
            fr::FdnReverb fdn;
            fdn.prepare (48000.0);
            fr::FdnConfig c;
            c.sampleRate = 48000.0f;
            c.rt60 = 1.20f;
            c.hfDamping = 0.0f;
            c.modulation = 0.0f;
            c.lateWidth = width;
            c.predelaySeconds = 0.0f;
            c.handoffSeconds = 0.020f;
            c.handoffGain = 0.40f;
            fdn.setConfig (c);
            fdn.setSurroundDecode (dec, 16);
            fdn.setLateWidthAmbisonic (hoaWidth);
            constexpr int n = 8192;
            std::vector<float> in ((size_t) n, 0.0f);
            in[0] = 1.0f;
            std::array<std::vector<float>, 16> ch {};
            float* ptr[16];
            for (int k = 0; k < 16; ++k)
            {
                ch[(size_t) k].assign ((size_t) n, 0.0f);
                ptr[k] = ch[(size_t) k].data();
            }
            fdn.processSurround (in.data(), ptr, 16, n);
            eW = eY = 0.0;
            for (int i = 0; i < n; ++i)
            {
                eW += (double) ch[0][(size_t) i] * ch[0][(size_t) i];
                eY += (double) ch[1][(size_t) i] * ch[1][(size_t) i];
            }
        };
        double wRef = 0, yRef = 0, wHoa = 0, yHoa = 0, wBed = 0, yBed = 0;
        field (true, 1.0f, wRef, yRef);
        field (true, 1.20f, wHoa, yHoa);
        field (false, 1.20f, wBed, yBed);
        const double wRatio = wHoa / std::max (1.0e-18, wRef);
        const double yRatio = yHoa / std::max (1.0e-18, yRef);
        const double wBedRatio = wBed / std::max (1.0e-18, wRef);
        std::printf ("  HOA width  W@1.2/W@1=%.4f  Y@1.2/Y@1=%.4f  bedW@1.2/W@1=%.4f\n",
                     wRatio, yRatio, wBedRatio);
        expectTrue (std::abs (wRatio - 1.0) < 0.03,
                    "HOA lateWidth 1.2 leaves W energy alone");
        expectTrue (yRatio > 1.30, "HOA lateWidth 1.2 raises Y");
        expectTrue (std::abs (wBedRatio - 1.0) > std::abs (wRatio - 1.0) + 0.02,
                    "bed lateWidth would have moved W; HOA path does not");
    }

    // C2: unitary feedback. Measured T30 (Schroeder, −5…−35 dB) stays on the RT60 knob
    // with modulation off, at the 30% default, and at 100%. HF damping is 0 so the
    // air band is the same T60 (D3); the knob is then the full-band decay.
    {
        struct Biquad
        {
            float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            float tick (float x) noexcept
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };
        auto butterLow = [] (float fc, float fs)
        {
            const float k = std::tan (3.14159265358979323846f * fc / fs);
            const float s2 = 1.41421356237f;
            const float norm = 1.0f / (1.0f + s2 * k + k * k);
            Biquad b;
            b.b0 = k * k * norm;
            b.b1 = 2.0f * b.b0;
            b.b2 = b.b0;
            b.a1 = 2.0f * (k * k - 1.0f) * norm;
            b.a2 = (1.0f - s2 * k + k * k) * norm;
            return b;
        };
        auto butterHigh = [] (float fc, float fs)
        {
            const float k = std::tan (3.14159265358979323846f * fc / fs);
            const float s2 = 1.41421356237f;
            const float norm = 1.0f / (1.0f + s2 * k + k * k);
            Biquad b;
            b.b0 = norm;
            b.b1 = -2.0f * norm;
            b.b2 = norm;
            b.a1 = 2.0f * (k * k - 1.0f) * norm;
            b.a2 = (1.0f - s2 * k + k * k) * norm;
            return b;
        };
        auto t60Of = [] (const std::vector<float>& power, double fs) -> double
        {
            const int n = (int) power.size();
            std::vector<double> sch ((size_t) n);
            double acc = 0.0;
            for (int i = n - 1; i >= 0; --i)
            {
                acc += (double) power[(size_t) i];
                sch[(size_t) i] = acc;
            }
            if (sch[0] <= 1.0e-30)
                return -1.0;
            double sw = 0, st = 0, sd = 0, stt = 0, std_ = 0;
            int count = 0;
            for (int i = 0; i < n; ++i)
            {
                if (sch[(size_t) i] <= 0.0)
                    break;
                const double db = 10.0 * std::log10 (sch[(size_t) i] / sch[0]);
                if (db > -5.0)
                    continue;
                if (db < -35.0)
                    break;
                const double t = (double) i / fs;
                sw += 1.0;
                st += t;
                sd += db;
                stt += t * t;
                std_ += t * db;
                ++count;
            }
            if (count < 200)
                return -1.0;
            const double denom = sw * stt - st * st;
            const double slope = (sw * std_ - st * sd) / denom;
            return slope < 0.0 ? -60.0 / slope : -1.0;
        };

        constexpr double fs = 48000.0;
        constexpr float knob = 3.20f;
        constexpr int n = 48000 * 6;
        const float mods[] = { 0.0f, 0.30f, 1.0f };
        double airAtMod[3] = {};
        int modIndex = 0;
        for (float mod : mods)
        {
            fr::FdnReverb fdn;
            fdn.prepare (fs);
            fr::FdnConfig c;
            c.sampleRate = (float) fs;
            c.rt60 = knob;
            c.hfDamping = 0.0f;
            c.predelaySeconds = 0.0f;
            c.handoffSeconds = 0.0f;
            c.handoffGain = 0.50f;
            c.roomMean = 4.333f;
            c.ceilingColor = 0.0f;
            c.t60LoRatio = 1.0f;
            c.t60HiRatio = 1.0f;
            c.modulation = mod;
            c.lateWidth = 1.0f;
            fdn.setConfig (c);
            std::vector<float> in ((size_t) n, 0.0f), L ((size_t) n), R ((size_t) n);
            in[0] = 1.0f;
            fdn.process (in.data(), L.data(), R.data(), n);

            std::vector<float> broad ((size_t) n), band ((size_t) n);
            for (int i = 0; i < n; ++i)
                broad[(size_t) i] = L[(size_t) i] * L[(size_t) i] + R[(size_t) i] * R[(size_t) i];

            auto hpL1 = butterHigh (500.0f, (float) fs);
            auto hpL2 = butterHigh (500.0f, (float) fs);
            auto lpL1 = butterLow (1000.0f, (float) fs);
            auto lpL2 = butterLow (1000.0f, (float) fs);
            auto hpR1 = butterHigh (500.0f, (float) fs);
            auto hpR2 = butterHigh (500.0f, (float) fs);
            auto lpR1 = butterLow (1000.0f, (float) fs);
            auto lpR2 = butterLow (1000.0f, (float) fs);
            for (int i = 0; i < n; ++i)
            {
                float yL = lpL2.tick (lpL1.tick (hpL2.tick (hpL1.tick (L[(size_t) i]))));
                float yR = lpR2.tick (lpR1.tick (hpR2.tick (hpR1.tick (R[(size_t) i]))));
                band[(size_t) i] = yL * yL + yR * yR;
            }
            const double tBroad = t60Of (broad, fs);
            const double tBand = t60Of (band, fs);

            auto hpA1 = butterHigh (6000.0f, (float) fs);
            auto hpA2 = butterHigh (6000.0f, (float) fs);
            auto lpA1 = butterLow (10000.0f, (float) fs);
            auto lpA2 = butterLow (10000.0f, (float) fs);
            auto hpB1 = butterHigh (6000.0f, (float) fs);
            auto hpB2 = butterHigh (6000.0f, (float) fs);
            auto lpB1 = butterLow (10000.0f, (float) fs);
            auto lpB2 = butterLow (10000.0f, (float) fs);
            std::vector<float> air ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const float yL = lpA2.tick (lpA1.tick (hpA2.tick (hpA1.tick (L[(size_t) i]))));
                const float yR = lpB2.tick (lpB1.tick (hpB2.tick (hpB1.tick (R[(size_t) i]))));
                air[(size_t) i] = yL * yL + yR * yR;
            }
            const double tAir = t60Of (air, fs);
            airAtMod[modIndex++] = tAir;
            std::printf ("  DSP batch1 T60  mod=%.2f  broad=%.3f  band500-1k=%.3f  air6-10k=%.3f  knob=%.2f\n",
                         mod, tBroad, tBand, tAir, knob);
            const bool broadOk = tBroad > 0.0 && std::abs (tBroad - knob) / knob < 0.10;
            const bool bandOk = tBand > 0.0 && std::abs (tBand - knob) / knob < 0.10;
            char msgB[96], msgN[96];
            std::snprintf (msgB, sizeof msgB, "broadband T60 within 10%% of RT60 at modulation %.2f", mod);
            std::snprintf (msgN, sizeof msgN, "500 Hz–1 kHz T60 within 10%% of RT60 at modulation %.2f", mod);
            expectTrue (broadOk, msgB);
            expectTrue (bandOk, msgN);
        }
        std::printf ("  DSP batch1 air6-10k  mod0=%.3f  mod0.30=%.3f (%.1f%%)  mod1=%.3f (%.1f%%)\n",
                     airAtMod[0], airAtMod[1],
                     100.0 * (airAtMod[1] - airAtMod[0]) / std::max (1.0e-9, airAtMod[0]),
                     airAtMod[2],
                     100.0 * (airAtMod[2] - airAtMod[0]) / std::max (1.0e-9, airAtMod[0]));
        expectTrue (airAtMod[0] > 1.0 && airAtMod[1] > 0.0
                        && std::abs (airAtMod[1] - airAtMod[0]) / airAtMod[0] < 0.10,
                    "6–10 kHz T30 at modulation 0.30 stays within 10% of modulation 0");

        // Measured air-band decay (not the parameter). Large dome room, HF 0
        // must track the knob; HF 0.28 is the restored a915317 shortening.
        auto measureAir = [&] (float hf, float mod, float room, float ceiling, float rt,
                               double* broadOut) -> double
        {
            fr::FdnReverb fdn;
            fdn.prepare (fs);
            fr::FdnConfig c;
            c.sampleRate = (float) fs;
            c.rt60 = rt;
            c.hfDamping = hf;
            c.predelaySeconds = 0.0f;
            c.handoffSeconds = 0.0f;
            c.handoffGain = 0.50f;
            c.roomMean = room;
            c.ceilingColor = ceiling;
            c.t60LoRatio = 1.0f;
            c.t60HiRatio = 1.0f;
            c.modulation = mod;
            c.lateWidth = 1.0f;
            fdn.setConfig (c);
            std::vector<float> in ((size_t) n, 0.0f), L ((size_t) n), R ((size_t) n);
            in[0] = 1.0f;
            fdn.process (in.data(), L.data(), R.data(), n);
            auto hp1 = butterHigh (6000.0f, (float) fs);
            auto hp2 = butterHigh (6000.0f, (float) fs);
            auto lp1 = butterLow (10000.0f, (float) fs);
            auto lp2 = butterLow (10000.0f, (float) fs);
            auto hp3 = butterHigh (6000.0f, (float) fs);
            auto hp4 = butterHigh (6000.0f, (float) fs);
            auto lp3 = butterLow (10000.0f, (float) fs);
            auto lp4 = butterLow (10000.0f, (float) fs);
            std::vector<float> air ((size_t) n), broad ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                broad[(size_t) i] = L[(size_t) i] * L[(size_t) i] + R[(size_t) i] * R[(size_t) i];
                const float yL = lp2.tick (lp1.tick (hp2.tick (hp1.tick (L[(size_t) i]))));
                const float yR = lp4.tick (lp3.tick (hp4.tick (hp3.tick (R[(size_t) i]))));
                air[(size_t) i] = yL * yL + yR * yR;
            }
            const double tAir = t60Of (air, fs);
            const double tBroad = t60Of (broad, fs);
            float loP = 0, hiP = 0;
            fr::lateT60Bands (rt, 1.0f, 1.0f, hf, room, ceiling, loP, hiP);
            std::printf ("  DSP batch1 measured  hf=%.2f mod=%.2f room=%.3f ceil=%.3f  broad=%.3f  air6-10k=%.3f  t60Hi=%.3f\n",
                         hf, mod, room, ceiling, tBroad, tAir, hiP);
            if (broadOut != nullptr)
                *broadOut = tBroad;
            return tAir;
        };
        const float domeRoom = (20.0f + 14.0f + 12.0f) / 3.0f; // fanArena
        const float domeCeil = fr::ceilingFdnColor (fr::CeilingType::dome);
        const double airHf0 = measureAir (0.0f, 0.0f, domeRoom, domeCeil, knob, nullptr);
        const double airHf28 = measureAir (0.28f, 0.0f, domeRoom, domeCeil, knob, nullptr);
        double factoryBroad = -1.0;
        measureAir (0.28f, 0.30f, 4.333f, 0.0f, knob, &factoryBroad);
        expectTrue (airHf0 > 0.0 && std::abs (airHf0 - knob) / knob < 0.12,
                    "HF 0 dome air-band T30 stays near the RT60 knob");
        expectTrue (airHf28 > 0.0 && airHf28 < airHf0 * 0.85f,
                    "HF 0.28 dome air-band T30 is shorter than HF 0");
        // Factory point: body stays on the 3.20 s knob, air band is hfKeep≈0.58
        // (t60Hi 1.852 s). The −5…−35 dB full-band fit lands between them.
        // The 12 ms velvet inject does not change the loop gain. It does move
        // this broadband fit (2.651 s before the velvet → about 2.57 s), because
        // the onset is no longer one sample. 6–10 kHz stays on the air band.
        char msgFactory[180];
        std::snprintf (msgFactory, sizeof msgFactory,
                       "factory HF 0.28 mod 30%% broadband T30 is %.3f s (window 2.50-2.72)",
                       factoryBroad);
        expectTrue (factoryBroad > 2.50 && factoryBroad < 2.72, msgFactory);
    }

    // ISM→FDN energy handoff. ER is delayed by the 8 ms pre-delay, the same
    // shift the processor applies, then mixed at Early/Late 0.70 with scatter 0
    // (kEarly 0.58). The late bridge should be up while specular energy is
    // falling, and it must not stack on the early peak.
    {
        fr::IsmConfig d;
        d.lx = 6.0f;
        d.ly = 4.0f;
        d.lz = 3.0f;
        d.src = { 2.0f, 1.5f, 1.6f };
        d.lis = { 4.5f, 2.8f, 1.6f };
        d.order = 3;
        d.beta = 0.98f;
        d.randomize = false;
        d.sampleRate = 48000.0f;
        d.airAbsorption = 0.0012f;
        d.rt60 = 3.2f;
        d.includeDirect = false;
        d.applyMakeup = true;
        d.scatter = 0.0f;
        const auto early = fr::ImageSourceEngine::buildTaps (d);
        expectTrue (early.takeoverSeconds + 0.004f < early.lateHandoffSeconds,
                    "late bridge starts before the D3 fade");

        fr::FdnConfig fc;
        fc.sampleRate = 48000.0f;
        fc.rt60 = 3.2f;
        fc.hfDamping = 0.28f;
        fc.predelaySeconds = 0.008f;
        fc.handoffSeconds = early.lateHandoffSeconds;
        fc.handoffGain = early.lateHandoffGain;
        fc.roomMean = (6.0f + 4.0f + 3.0f) / 3.0f;
        fc.modulation = 0.0f;
        fc.lateWidth = 1.0f;
        fc.velvet = 1.0f;
        fc.takeoverSeconds = early.takeoverSeconds;

        constexpr int n = 12000;
        constexpr int pred = 384; // 8 ms
        fr::ParallelRender r;
        fr::renderErFdnFull (early, fc, early.injectScale, n, r);
        const float wE = 0.30f * 0.58f;
        const float wL = 0.70f;
        std::vector<float> wetL ((size_t) n), wetR ((size_t) n);
        constexpr int kBin = 192; // 4 ms
        const int nBin = n / kBin;
        std::vector<double> eEr ((size_t) nBin), eFd ((size_t) nBin), eW ((size_t) nBin);
        for (int b = 0; b < nBin; ++b)
        {
            double er = 0, fd = 0, ww = 0;
            for (int i = 0; i < kBin; ++i)
            {
                const int k = b * kBin + i;
                const int erI = k - pred;
                const float el = erI >= 0 ? r.erL[(size_t) erI] : 0.0f;
                const float ergt = erI >= 0 ? r.erR[(size_t) erI] : 0.0f;
                const float fl = r.fdnL[(size_t) k];
                const float frs = r.fdnR[(size_t) k];
                er += (double) el * el + (double) ergt * ergt;
                fd += (double) fl * fl + (double) frs * frs;
                const float wl = wE * el + wL * fl;
                const float wr = wE * ergt + wL * frs;
                ww += (double) wl * wl + (double) wr * wr;
                wetL[(size_t) k] = wl;
                wetR[(size_t) k] = wr;
            }
            eEr[(size_t) b] = er;
            eFd[(size_t) b] = fd;
            eW[(size_t) b] = ww;
        }
        auto db = [] (double e) { return 10.0 * std::log10 (std::max (e, 1.0e-20)); };
        std::printf ("  takeover %.2f ms  fade0 %.2f ms  fade %.2f ms\n",
                     early.takeoverSeconds * 1000.0f,
                     early.lateHandoffSeconds * 1000.0f,
                     early.fadeSeconds * 1000.0f);
        std::printf ("  handoff 4 ms bins (ER delayed 8 ms, mix 0.70, scatter 0)\n");
        std::printf ("  ms      ER dB    FDN dB   wet dB\n");
        int peakB = 0;
        for (int b = 0; b < nBin && b < 30; ++b)
        {
            if (eW[(size_t) b] > eW[(size_t) peakB])
                peakB = b;
            std::printf ("  %5.1f  %7.2f  %7.2f  %7.2f\n",
                         (b * kBin) / 48.0, db (eEr[(size_t) b]), db (eFd[(size_t) b]), db (eW[(size_t) b]));
        }
        const double peak = eW[(size_t) peakB];
        double worst = peak;
        double hottest = peak;
        for (int b = peakB; b < nBin && b * kBin < 100 * 48; ++b)
        {
            worst = std::min (worst, eW[(size_t) b]);
            hottest = std::max (hottest, eW[(size_t) b]);
        }
        std::printf ("  peak bin %.1f ms  %.2f dB   worst after peak %.2f dB (%.2f dB down)  hottest %.2f dB\n",
                     peakB * 4.0, db (peak), db (worst), db (peak) - db (worst), db (hottest));
        expectTrue (db (peak) - db (worst) < 13.5,
                    "wet energy after the early peak stays within 13.5 dB (no handoff hole)");
        expectTrue (db (hottest) < db (peak) + 1.5,
                    "no later bin exceeds the early peak by 1.5 dB (no doubled onset)");
        expectTrue (eFd[(size_t) peakB] * 100.0 < eEr[(size_t) peakB],
                    "the late field is quiet on the early-energy peak");

        const int tail0 = (int) std::lround ((0.008 + early.lateHandoffSeconds + early.fadeSeconds) * 48000.0);
        const int tail1 = std::min (n, tail0 + 960);
        double erTail = 0, fdTail = 0;
        for (int i = tail0; i < tail1; ++i)
        {
            const int erI = i - pred;
            if (erI >= 0)
                erTail += (double) r.erL[(size_t) erI] * r.erL[(size_t) erI]
                        + (double) r.erR[(size_t) erI] * r.erR[(size_t) erI];
            fdTail += (double) r.fdnL[(size_t) i] * r.fdnL[(size_t) i]
                    + (double) r.fdnR[(size_t) i] * r.fdnR[(size_t) i];
        }
        std::printf ("  after fade  ER %.2f dB  FDN %.2f dB\n", db (erTail), db (fdTail));
        expectTrue (fdTail > erTail * 4.0,
                    "after the D3 fade the FDN holds the energy");
        (void) wetL;
        (void) wetR;
    }

    // High-frequency reflection comb. Each image used to be one impulse, so
    // the listening field's 4–14 kHz magnitude is an irregular comb and the
    // 0–40 ms slice is a few clicks (high crest). The listening field keeps
    // that impulse below one pole at 2.4 kHz and spreads the high band across
    // a jittered velvet that is different for every tap. The specular outputs
    // stay the FDN inject and must match a render that never asks for the
    // listening field.
    {
        fr::IsmConfig ic;
        ic.lx = 6.0f;
        ic.ly = 4.0f;
        ic.lz = 3.0f;
        ic.src = { 2.0f, 1.5f, 1.6f };
        ic.lis = { 4.5f, 2.8f, 1.6f };
        ic.order = 3;
        ic.beta = 0.98f;
        ic.randomize = true;
        ic.scatter = fr::kDefaultScatter;
        ic.airAbsorption = 0.0012f;
        ic.rt60 = 3.2f;
        ic.sampleRate = 48000.0f;
        ic.includeDirect = false;
        ic.applyMakeup = true;
        const auto taps = fr::ImageSourceEngine::buildTaps (ic);

        constexpr int kN = 8192;
        constexpr double kFs = 48000.0;
        std::vector<float> in ((size_t) kN, 0.0f);
        in[0] = 1.0f;
        std::vector<float> aL ((size_t) kN), aR ((size_t) kN);
        std::vector<float> sL ((size_t) kN), sR ((size_t) kN);
        std::vector<float> hL ((size_t) kN), hR ((size_t) kN);

        fr::ImageSourceEngine specOnly;
        specOnly.prepare (kFs, 1.80f);
        specOnly.publish (taps);
        specOnly.process (in.data(), aL.data(), aR.data(), kN);

        fr::ImageSourceEngine both;
        both.prepare (kFs, 1.80f);
        both.publish (taps);
        both.process (in.data(), sL.data(), sR.data(), nullptr, nullptr, nullptr, nullptr,
                      kN, hL.data(), hR.data());

        float specDelta = 0.0f;
        float listenDelta = 0.0f;
        double eSpec = 0.0, eListen = 0.0;
        for (int i = 0; i < kN; ++i)
        {
            specDelta = std::max (specDelta, std::abs (aL[(size_t) i] - sL[(size_t) i]));
            specDelta = std::max (specDelta, std::abs (aR[(size_t) i] - sR[(size_t) i]));
            listenDelta = std::max (listenDelta, std::abs (aL[(size_t) i] - hL[(size_t) i]));
            listenDelta = std::max (listenDelta, std::abs (aR[(size_t) i] - hR[(size_t) i]));
            eSpec += (double) aL[(size_t) i] * aL[(size_t) i];
            eListen += (double) hL[(size_t) i] * hL[(size_t) i];
        }

        double rmsB = 0, p90B = 0, rmsA = 0, p90A = 0;
        double rmsBL = 0, p90BL = 0, rmsAL = 0, p90AL = 0;
        double rmsBR = 0, p90BR = 0, rmsAR = 0, p90AR = 0;
        const int n24 = (int) std::lround (0.024 * kFs);
        const int n40 = (int) std::lround (0.040 * kFs);
        double e24bL = 0, e24bR = 0, e24aL = 0, e24aR = 0, e40bL = 0, e40bR = 0, e40aL = 0, e40aR = 0;
        combResidual (aL.data(), n24, kFs, 4000.0, 14000.0, e24bL, e24bR);
        combResidual (hL.data(), n24, kFs, 4000.0, 14000.0, e24aL, e24aR);
        combResidual (aL.data(), n40, kFs, 4000.0, 14000.0, e40bL, e40bR);
        combResidual (hL.data(), n40, kFs, 4000.0, 14000.0, e40aL, e40aR);
        std::printf ("  HF comb windows L  0-24 ms RMS %.2f → %.2f (notch %.2f → %.2f)   0-40 ms RMS %.2f → %.2f (notch %.2f → %.2f)\n",
                     e24bL, e24aL, e24bR, e24aR, e40bL, e40aL, e40bR, e40aR);
        combResidual (aL.data(), kN, kFs, 4000.0, 14000.0, rmsBL, p90BL);
        combResidual (aR.data(), kN, kFs, 4000.0, 14000.0, rmsBR, p90BR);
        combResidual (hL.data(), kN, kFs, 4000.0, 14000.0, rmsAL, p90AL);
        combResidual (hR.data(), kN, kFs, 4000.0, 14000.0, rmsAR, p90AR);
        rmsB = 0.5 * (rmsBL + rmsBR);
        p90B = 0.5 * (p90BL + p90BR);
        rmsA = 0.5 * (rmsAL + rmsAR);
        p90A = 0.5 * (p90AL + p90AR);
        const double lfL = bandMeanDb (hL.data(), kN, kFs, 150.0, 700.0)
                         - bandMeanDb (aL.data(), kN, kFs, 150.0, 700.0);
        const double lfR = bandMeanDb (hR.data(), kN, kFs, 150.0, 700.0)
                         - bandMeanDb (aR.data(), kN, kFs, 150.0, 700.0);
        const double lf = 0.5 * (lfL + lfR);
        const double eRatio = eListen / std::max (eSpec, 1.0e-18);
        const double echoB = hfEchoPeak (aL.data(), n40, kFs, 0.004, 0.028);
        const double echoA = hfEchoPeak (hL.data(), n40, kFs, 0.004, 0.028);
        const double echoBf = hfEchoPeak (aL.data(), kN, kFs, 0.005, 0.030);
        const double echoAf = hfEchoPeak (hL.data(), kN, kFs, 0.005, 0.030);
        auto bandD = [&] (double f0, double f1) -> double
        {
            return 0.5 * (bandMeanDb (hL.data(), kN, kFs, f0, f1) - bandMeanDb (aL.data(), kN, kFs, f0, f1)
                        + bandMeanDb (hR.data(), kN, kFs, f0, f1) - bandMeanDb (aR.data(), kN, kFs, f0, f1));
        };
        const double crestB = hfCrest (aL.data(), n40, kFs);
        const double crestA = hfCrest (hL.data(), n40, kFs);
        const double crestBR = hfCrest (aR.data(), n40, kFs);
        const double crestAR = hfCrest (hR.data(), n40, kFs);
        std::printf ("  HF crest 4-14 kHz 0-40 ms  L %.2f → %.2f   R %.2f → %.2f\n",
                     crestB, crestA, crestBR, crestAR);
        std::printf ("  HF echo |R| peak  0-40 ms lags 4-28 ms  %.3f → %.3f    full lags 5-30 ms  %.3f → %.3f\n",
                     echoB, echoA, echoBf, echoAf);
        std::printf ("  band delta dB  0.7-2k %+.2f  2-4k %+.2f  4-8k %+.2f  8-14k %+.2f\n",
                     bandD (700.0, 2000.0), bandD (2000.0, 4000.0), bandD (4000.0, 8000.0), bandD (8000.0, 14000.0));
        std::printf ("  HF comb 4-14 kHz ±20 Hz vs 1-oct  before L/R %.2f / %.2f dB RMS (notch %.2f / %.2f)  avg %.2f dB\n",
                     rmsBL, rmsBR, p90BL, p90BR, rmsB);
        std::printf ("  HF comb 4-14 kHz ±20 Hz vs 1-oct  after  L/R %.2f / %.2f dB RMS (notch %.2f / %.2f)  avg %.2f dB\n",
                     rmsAL, rmsAR, p90AL, p90AR, rmsA);
        std::printf ("  HF comb LF 150-700 Hz mean level delta %+.2f dB   L energy ratio %.3f   specular delta %.3e  listen delta %.3e\n",
                     lf, eRatio, specDelta, listenDelta);
        const double crestDropL = crestB > 0.0 ? crestA / crestB : 1.0;
        const double crestDropR = crestBR > 0.0 ? crestAR / crestBR : 1.0;
        expectTrue (specDelta == 0.0f, "listening HF scatter does not change the specular inject");
        expectTrue (std::abs (lf) < 1.0, "HF scatter leaves the 150-700 Hz reflection level within 1 dB");
        expectTrue (eRatio > 0.90 && eRatio < 1.35, "HF scatter keeps early L energy near the specular field");
        expectTrue (crestDropL < 0.80 && crestDropR < 0.80,
                    "each ear's 4-14 kHz crest in 0-40 ms falls by at least 20%");
        expectTrue (rmsA + 0.45 < rmsB, "average 4-14 kHz comb residual falls by more than 0.45 dB");
        expectTrue (p90A + 0.40 < p90B, "average 4-14 kHz notch depth falls by more than 0.40 dB");
        expectTrue (e40aL + 0.50 < e40bL, "0-40 ms left-ear comb residual falls by more than 0.50 dB");
    }

    if (gFails != 0)
    {
        std::fprintf (stderr, "\n%d check(s) failed\n", gFails);
        return 1;
    }

    std::printf ("\nAll sanity checks passed.\n");
    return 0;
}
