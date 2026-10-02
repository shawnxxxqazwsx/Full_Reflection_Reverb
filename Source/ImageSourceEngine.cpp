#include "ImageSourceEngine.h"
#include "Materials.h"
#include "PlanGeometry.h"
#include "ScatterSmear.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>

// Exact-output coverage currently includes GCC/x86-64 without hardware FMA.
// Other targets, including Apple Silicon, compile the original scalar process
// body until their compiler's contraction choices are independently validated.
#if defined(__GNUC__) && !defined(__clang__) && defined(__x86_64__) \
    && defined(__SSE2_MATH__) && !defined(__FMA__) && !defined(__FMA4__) \
    && !defined(__AVX512F__) && !defined(__FAST_MATH__)
 #define FRR_ISM_TIME_LANES4 1
#else
 #define FRR_ISM_TIME_LANES4 0
#endif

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

void pushTap (std::array<IsmTap, IsmBuildResult::kMaxTaps>& scratch, int& nTaps,
              IsmTap tap) noexcept
{
    if (std::abs (tap.gainL) + std::abs (tap.gainR) < 1.0e-6f)
        return;

    if (nTaps < IsmBuildResult::kMaxTaps)
    {
        scratch[(size_t) nTaps] = tap;
        ++nTaps;
        return;
    }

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

void fillTapFromImage (IsmTap& tap, const IsmConfig& cfg,
                       float ix, float iy, float iz,
                       float earLx, float earRx,
                       int order, float betaProd,
                       float c, float fs, float inv4pi) noexcept
{
    const float rL = std::max (0.05f, dist3 (ix, iy, iz, earLx, cfg.lis.y, cfg.lis.z));
    const float rR = std::max (0.05f, dist3 (ix, iy, iz, earRx, cfg.lis.y, cfg.lis.z));
    const AirFilter airL = airFilterFromDistance (rL, fs, cfg.airAbsorption);
    const AirFilter airR = airFilterFromDistance (rR, fs, cfg.airAbsorption);
    tap.order = order;
    tap.betaProd = betaProd;
    tap.delaySeconds = 0.5f * (rL + rR) / c;
    packLagrange3 (std::max (1.0f, (rL / c) * fs), tap.delayIntL, tap.hL);
    packLagrange3 (std::max (1.0f, (rR / c) * fs), tap.delayIntR, tap.hR);
    tap.airPoleL = airL.pole;
    tap.airPoleR = airR.pole;
    tap.airShelfL = airL.shelf;
    tap.airShelfR = airR.shelf;
    tap.gainL = betaProd * airL.gain * inv4pi / rL;
    tap.gainR = betaProd * airR.gain * inv4pi / rR;
    const float dx = ix - cfg.lis.x;
    const float dy = iy - cfg.lis.y;
    const float dz = iz - cfg.lis.z;
    const float dn = std::sqrt (dx * dx + dy * dy + dz * dz);
    if (dn > 1.0e-8f)
    {
        tap.dirX = dx / dn;
        tap.dirY = dy / dn;
        tap.dirZ = dz / dn;
    }
    const float er = ceilingErScale (cfg.ceilingType, cfg.ceilingFocus, cfg.ceilingAim,
                                    tap.dirX, tap.dirY, tap.dirZ);
    tap.gainL *= er;
    tap.gainR *= er;
    const float shrink = ceilingFocusDelayShrink (cfg.ceilingType, cfg.ceilingFocus, tap.dirZ);
    if (shrink > 1.0e-6f)
    {
        const float keep = 1.0f - shrink;
        tap.delaySeconds *= keep;
        packLagrange3 (std::max (1.0f, (rL / c) * fs * keep), tap.delayIntL, tap.hL);
        packLagrange3 (std::max (1.0f, (rR / c) * fs * keep), tap.delayIntR, tap.hR);
    }
}

void fillCeilingMeta (IsmBuildResult& out, const IsmTap* taps, int n) noexcept
{
    double eTot = 0, eOver = 0, eLat = 0, eW = 0, eEl = 0, e15 = 0, e15o = 0;
    float firstCeil = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto& t = taps[i];
        const double e = (double) t.gainL * t.gainL + (double) t.gainR * t.gainR;
        eTot += e;
        const float az = std::abs (t.dirZ);
        const float ax = std::abs (t.dirX);
        eW += e * (double) az;
        eEl += e * (double) ax;
        if (az > 0.45f)
        {
            eOver += e;
            if (firstCeil <= 0.0f || t.delaySeconds < firstCeil)
                firstCeil = t.delaySeconds;
        }
        else if (ax > 0.45f)
            eLat += e;
        if (t.delaySeconds <= 0.015f)
        {
            e15 += e;
            if (az > 0.45f)
                e15o += e;
        }
    }
    out.firstCeilingDelay = firstCeil;
    out.meanElevation = eTot > 1.0e-18 ? (float) (eW / eTot) : 0.0f;
    out.meanLateralBias = eTot > 1.0e-18 ? (float) (eEl / eTot) : 0.0f;
    out.earlyOverheadRatio = eTot > 1.0e-18 ? (float) (eOver / eTot) : 0.0f;
    out.seeOmegaEff = e15 > 1.0e-18 ? (float) (e15o / e15) : 0.0f;
    (void) eLat;
}

/** HF energy taken off the specular sample and shared by a jittered velvet.
    a0² + N·as² = 1. One real pole keeps the grain short; a second pole or a
    Butterworth pair lengthens it and puts ripple back into the high band.
    The grid is jittered inside each Td so the velvet itself is not a second comb. */
constexpr float kHfA0 = 0.22f;
constexpr int kHfN = 32;
constexpr float kHfAs = 0.17245f; // sqrt((1 - kHfA0²) / kHfN)
static_assert (kHfN == 32, "HF velvet length is the value baked into kHfAs");
static_assert (kHfA0 * kHfA0 + (float) kHfN * kHfAs * kHfAs > 0.995f
               && kHfA0 * kHfA0 + (float) kHfN * kHfAs * kHfAs < 1.005f,
               "HF cluster keeps high-band power");
constexpr float kHfSplitHz = 2400.0f;
constexpr float kHfGapSec = 0.00040f;

#if FRR_ISM_TIME_LANES4
/** Four consecutive times, never four grains: every lane retains the scalar
    32-term sum order. The usual contiguous read lets the compiler use one
    vector multiply/add, while the short wrap path reads the same ring cells. */
void readHfGrains4 (const float* hfBuf, int mask, int writePos,
                    int delayBase, const int16_t* off,
                    const float* sgn, float (&grain)[4]) noexcept
{
#if defined(__clang__) || defined(__GNUC__)
    // Compiler vectors use the target's normal floating-point contraction
    // policy, just like the scalar expression, without a horizontal reduce.
    using FourSamples = float __attribute__ ((vector_size (16)));
    FourSamples sum {};
#else
    float sum[4] {};
#endif
    for (int k = 0; k < kHfN; ++k)
    {
        const int d = delayBase + (int) off[k];
        const int idx = (writePos - d) & mask;
        const float weight = sgn[k];
#if defined(__clang__) || defined(__GNUC__)
        FourSamples samples;
        if (idx <= mask - 3)
            std::memcpy (&samples, hfBuf + idx, sizeof (samples));
        else
            samples = FourSamples { hfBuf[idx], hfBuf[(idx + 1) & mask],
                                    hfBuf[(idx + 2) & mask], hfBuf[(idx + 3) & mask] };
        sum += weight * samples;
#else
        for (int lane = 0; lane < 4; ++lane)
            sum[lane] += weight * hfBuf[(idx + lane) & mask];
#endif
    }
    std::memcpy (grain, &sum, sizeof (sum));
}

#endif

void flushDenorm (float& s) noexcept
{
    if (std::abs (s) < 1.0e-20f)
        s = 0.0f;
}

} // namespace

IsmBuildResult ImageSourceEngine::buildTaps (const IsmConfig& raw)
{
    return *buildTapsOnHeap (raw);
}

std::unique_ptr<IsmBuildResult> ImageSourceEngine::buildTapsOnHeap (const IsmConfig& raw)
{
    auto owned = std::make_unique<IsmBuildResult>();
    auto& out = *owned;
    IsmConfig cfg = raw;

    cfg.lx = clampf (cfg.lx, 1.5f, 30.0f);
    cfg.ly = clampf (cfg.ly, 1.5f, 30.0f);
    cfg.lz = clampf (cfg.lz, 1.5f, 20.0f);
    cfg.order = clampi (cfg.order, 1, 5);
    cfg.beta = clampf (cfg.beta, 0.50f, 0.999f);
    cfg.speedOfSound = clampf (cfg.speedOfSound, 300.0f, 400.0f);
    cfg.sampleRate = clampf (cfg.sampleRate, 22050.0f, 192000.0f);
    cfg.airAbsorption = clampf (cfg.airAbsorption, 0.0f, 0.02f);
    cfg.ceilingFocus = clampf (cfg.ceilingFocus, 0.0f, 1.0f);
    cfg.ceilingAim = clampf (cfg.ceilingAim, 0.0f, 1.0f);
    cfg.scatter = clampf (cfg.scatter, 0.0f, 1.0f);
    cfg.rt60 = clampf (cfg.rt60, 0.15f, 12.0f);
    for (auto& m : cfg.faceMaterial)
        m = clampi (m, 0, kNumFaceMaterials - 1);

    if (! cfg.perWallExplicit)
    {
        for (auto& b : cfg.wallBeta)
            b = cfg.beta;
    }
    for (auto& b : cfg.wallBeta)
        b = clampf (b, 0.50f, 0.999f);

    const float margin = 0.05f;
    cfg.src = clampInside (cfg.src, cfg.lx, cfg.ly, cfg.lz, margin);
    cfg.lis = clampInside (cfg.lis, cfg.lx, cfg.ly, cfg.lz, margin);

    const bool tryPoly = planGeo::usesPolygonalIsm (cfg.planShape) && ! cfg.legacyPlanWarp;
    if (tryPoly)
    {
        out.clampedToPlan = planGeo::clampIntoPlan (cfg.planShape, cfg.lx, cfg.ly,
                                                    cfg.src.x, cfg.src.y)
                         | planGeo::clampIntoPlan (cfg.planShape, cfg.lx, cfg.ly,
                                                    cfg.lis.x, cfg.lis.y);
    }

    const float lzUse = ceilingEffectiveLz (cfg.ceilingType, cfg.lz);
    const float ceilScat = ceilingScatter (cfg.ceilingType);

    const float halfEar = 0.5f * clampf (cfg.earSeparation, 0.0f, 0.40f);
    float earLx = clampf (cfg.lis.x - halfEar, margin, cfg.lx - margin);
    float earRx = clampf (cfg.lis.x + halfEar, margin, cfg.lx - margin);

    const int N = cfg.order;
    const float c = cfg.speedOfSound;
    const float fs = cfg.sampleRate;
    const float inv4pi = 1.0f / (4.0f * kPi);
    // De Sena Randomized Image Method: ~8 cm positional jitter (once per geometry).
    const float jitterM = cfg.randomize ? 0.08f : 0.0f;

    // Same zero-initialized tap storage and evaluation order. Build directly
    // into the heap-owned result instead of a second 442 KiB stack array.
    auto& scratch = out.taps;
    int nTaps = 0;

    bool usedPoly = false;

    if (tryPoly)
    {
        const auto imageStorage = std::make_unique<planGeo::PlanImage[]> (planGeo::kMaxPlanImages);
        auto* imgs = imageStorage.get();
        planGeo::CollectStats st;
        int n2d = planGeo::collectPlanImages (cfg.planShape, cfg.lx, cfg.ly,
                                             cfg.src.x, cfg.src.y,
                                             cfg.lis.x, cfg.lis.y,
                                             N, imgs, planGeo::kMaxPlanImages, &st);
        out.polyInvalidDropped = st.invalidDropped;
        out.polyOccludedDropped = st.occludedDropped;
        out.polySearchVisited = st.frontier;
        out.polyBeamPruned = st.beamPruned;
        out.polyDeepestOrder = st.deepestOrder;
        out.polySearchTruncated = st.truncated;
        // Never fall back to the shoe-box lattice for polygonal plans.
        if (n2d <= 0)
        {
            imgs[0] = {};
            imgs[0].x = cfg.src.x;
            imgs[0].y = cfg.src.y;
            n2d = 1;
        }
        usedPoly = true;
        out.usedPolygonal = true;
        for (int i = 0; i < n2d; ++i)
            {
                const auto& im = imgs[i];
                for (int n = -N; n <= N; ++n)
                {
                    for (int r = 0; r <= 1; ++r)
                    {
                        const int hitsZ0 = std::abs (n - r);
                        const int hitsZH = std::abs (n);
                        const int order = im.order + hitsZ0 + hitsZH;
                        if (order > N)
                            continue;
                        if (order == 0 && ! cfg.includeDirect)
                            continue;
                        if (im.order == 0 && (hitsZH > 0 || hitsZ0 > 0)
                            && ! planGeo::planSegmentClear (cfg.planShape, cfg.lx, cfg.ly,
                                                            cfg.lis.x, cfg.lis.y,
                                                            cfg.src.x, cfg.src.y))
                            continue;

                        float ix = im.x;
                        float iy = im.y;
                        float iz = (1 - 2 * r) * cfg.src.z + 2.0f * (float) n * lzUse;
                        if (cfg.randomize)
                        {
                            const uint32_t h = hash6 (im.order, im.hits[0], im.hits[1],
                                                      n, r, i, cfg.seed);
                            ix += hashToSigned (h) * jitterM;
                            iy += hashToSigned (hashU32 (h ^ 0x9e3779b9u)) * jitterM;
                            iz += hashToSigned (hashU32 (h ^ 0x85ebca6bu)) * jitterM;
                        }

                        const float betaProd =
                            std::pow (cfg.wallBeta[(int) WallFace::Left]
                                      * materialBetaScale ((FaceMaterial) cfg.faceMaterial[0]), (float) im.hits[0])
                          * std::pow (cfg.wallBeta[(int) WallFace::Right]
                                      * materialBetaScale ((FaceMaterial) cfg.faceMaterial[1]), (float) im.hits[1])
                          * std::pow (cfg.wallBeta[(int) WallFace::Front]
                                      * materialBetaScale ((FaceMaterial) cfg.faceMaterial[2]), (float) im.hits[2])
                          * std::pow (cfg.wallBeta[(int) WallFace::Back]
                                      * materialBetaScale ((FaceMaterial) cfg.faceMaterial[3]), (float) im.hits[3])
                          * std::pow (cfg.beta, (float) im.hitsShared)
                          * std::pow (cfg.wallBeta[(int) WallFace::Floor]
                                      * materialBetaScale ((FaceMaterial) cfg.faceMaterial[4]), (float) hitsZ0)
                          * std::pow (cfg.wallBeta[(int) WallFace::Ceiling]
                                      * materialBetaScale ((FaceMaterial) cfg.faceMaterial[5]), (float) hitsZH)
                          * std::pow (ceilScat, (float) hitsZH);

                        IsmTap tap;
                        fillTapFromImage (tap, cfg, ix, iy, iz, earLx, earRx,
                                          order, betaProd, c, fs, inv4pi);
                        pushTap (scratch, nTaps, tap);
                    }
                }
            }
    }

    if (! usedPoly)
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
                            float iz = (1 - 2 * r) * cfg.src.z + 2.0f * (float) n * lzUse;

                            // De Sena RIM: jitter image *position* by ~0.08 m once per geometry.
                            if (cfg.randomize)
                            {
                                const uint32_t h = hash6 (l, m, n, p, q, r, cfg.seed);
                                ix += hashToSigned (h) * jitterM;
                                iy += hashToSigned (hashU32 (h ^ 0x9e3779b9u)) * jitterM;
                                iz += hashToSigned (hashU32 (h ^ 0x85ebca6bu)) * jitterM;
                            }

                            // Tests only: a2622b2 silhouette scale. Plugin uses C1 walls.
                            if (cfg.legacyPlanWarp && planGeo::usesShapeWarp (cfg.planShape))
                                planGeo::warpImageXY (cfg.planShape, cfg.lx, cfg.ly,
                                                      cfg.lis.x, cfg.lis.y, ix, iy);

                            const float betaProd = std::pow (cfg.wallBeta[(int) WallFace::Left]
                                                             * materialBetaScale ((FaceMaterial) cfg.faceMaterial[0]), (float) hitsX0)
                                                 * std::pow (cfg.wallBeta[(int) WallFace::Right]
                                                             * materialBetaScale ((FaceMaterial) cfg.faceMaterial[1]), (float) hitsXL)
                                                 * std::pow (cfg.wallBeta[(int) WallFace::Front]
                                                             * materialBetaScale ((FaceMaterial) cfg.faceMaterial[2]), (float) hitsY0)
                                                 * std::pow (cfg.wallBeta[(int) WallFace::Back]
                                                             * materialBetaScale ((FaceMaterial) cfg.faceMaterial[3]), (float) hitsYW)
                                                 * std::pow (cfg.wallBeta[(int) WallFace::Floor]
                                                             * materialBetaScale ((FaceMaterial) cfg.faceMaterial[4]), (float) hitsZ0)
                                                 * std::pow (cfg.wallBeta[(int) WallFace::Ceiling]
                                                             * materialBetaScale ((FaceMaterial) cfg.faceMaterial[5]), (float) hitsZH)
                                                 * std::pow (ceilScat, (float) hitsZH);

                            IsmTap tap;
                            fillTapFromImage (tap, cfg, ix, iy, iz, earLx, earRx,
                                              order, betaProd, c, fs, inv4pi);
                            pushTap (scratch, nTaps, tap);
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

    // D′ RAZR/Ewert: E_spec=(1−s)·E on ER; E_diff=s·E → smear → FDN.
    // Last-order remaining spec also feeds FDN (not ER-only) when s>0.
    // s=0 is identity (diff/late gains stay 0). Two-tier: ceiling arrivals scatter more.
    const float ePreScatter = energy;
    float lastOrderE = 0.0f;
    float scatteredE = 0.0f;
    int lastOrderN = 0;
    float specEnergy = 0.0f;
    for (int i = 0; i < nTaps; ++i)
    {
        auto& t = scratch[(size_t) i];
        const float e = t.gainL * t.gainL + t.gainR * t.gainR;
        float sTap = scatterForArrival (cfg.scatter, t.dirZ);
        if (t.order == 1 && cfg.scatter > 0.0f)
        {
            // First-order images own the wet azimuth (precedence). Push more
            // of that energy onto the diffuse bus. Still power-complementary.
            // Fade only this extra push below the selected .30 reference.
            // Smoothstep has zero endpoint slopes, so the push starts at zero
            // and meets the unchanged legacy value AND slope at .30.
            // Keep the original expression at/above .30 for exact compatibility.
            float push = 0.78f + 0.14f * cfg.scatter;
            if (cfg.scatter < 0.30f)
            {
                const float x = cfg.scatter / 0.30f;
                push *= x * x * (3.0f - 2.0f * x);
            }
            sTap = clampf (sTap + push * (1.0f - sTap), 0.0f, 0.93f);
        }
        const float specA = ampFromEnergyFrac (1.0f - sTap);
        const float diffA = ampFromEnergyFrac (sTap);
        if (t.order == N)
        {
            lastOrderE += e;
            ++lastOrderN;
        }
        scatteredE += e * sTap;
        t.diffGainL = t.gainL * diffA;
        t.diffGainR = t.gainR * diffA;
        t.lateGainL = 0.0f;
        t.lateGainR = 0.0f;
        if (t.order == N && sTap > 0.0f)
        {
            // Last-order is not ER-only: remaining spec splits to FDN.
            t.lateGainL = t.gainL * specA * sTap;
            t.lateGainR = t.gainR * specA * sTap;
            t.gainL *= specA * (1.0f - sTap);
            t.gainR *= specA * (1.0f - sTap);
        }
        else
        {
            t.gainL *= specA;
            t.gainR *= specA;
        }
        specEnergy += t.gainL * t.gainL + t.gainR * t.gainR;
    }
    energy = specEnergy;
    (void) ePreScatter;

    // Early→late split stays in 50–80 ms. Pick tMix from discrete EDR
    // (remaining tap energy), then apply a D3 18–28 ms equal-power fade.
    constexpr float kBin = 0.004f;
    constexpr int kBins = 32; // 0–128 ms
    float binE[kBins] {};
    for (int i = 0; i < nTaps; ++i)
    {
        const auto& t = scratch[(size_t) i];
        const int b = clampi ((int) (t.delaySeconds / kBin), 0, kBins - 1);
        binE[b] += t.gainL * t.gainL + t.gainR * t.gainR;
    }

    float remaining[kBins + 1] {};
    for (int b = kBins - 1; b >= 0; --b)
        remaining[b] = remaining[b + 1] + binE[b];

    const float eTot = remaining[0] + 1.0e-12f;
    const int bLo = (int) (0.050f / kBin);
    const int bHi = (int) (0.080f / kBin);
    float tMix = 0.080f;
    for (int b = bLo; b <= bHi; ++b)
    {
        if (remaining[b] / eTot <= 0.45f)
        {
            tMix = (float) b * kBin;
            break;
        }
    }
    tMix = clampf (tMix, 0.050f, 0.080f);

    // Late bridge starts where the specular bins have fallen ~6 dB from the
    // peak, at least 8 ms after that peak, and never after the D3 fade opens.
    float peakE = 0.0f;
    int peakB = 0;
    for (int b = 0; b < kBins; ++b)
    {
        if (binE[b] > peakE)
        {
            peakE = binE[b];
            peakB = b;
        }
    }
    int takeB = std::min (kBins - 1, peakB + 2);
    if (peakE > 1.0e-12f)
    {
        for (int b = peakB + 2; b < kBins; ++b)
        {
            if (binE[b] <= 0.25f * peakE)
            {
                takeB = b;
                break;
            }
        }
    }

    const float fade = fadeSecondsFromRoom (cfg.lx, cfg.ly, cfg.lz);
    const float fade0 = tMix - 0.5f * fade;
    const float fade1 = tMix + 0.5f * fade;
    float bandEnergy = 0.0f;

    int kept = 0;
    for (int i = 0; i < nTaps; ++i)
    {
        auto tap = scratch[(size_t) i];
        if (tap.delaySeconds >= fade0 && tap.delaySeconds <= fade1)
            bandEnergy += tap.gainL * tap.gainL + tap.gainR * tap.gainR;

        const float x = clampf ((tap.delaySeconds - fade0) / fade, 0.0f, 1.0f);
        const float w = std::cos (x * kPi * 0.5f);
        tap.gainL *= w;
        tap.gainR *= w;
        // Diffuse / last-order FDN buses are not D3-faded — they densify the
        // tank earlier when s↑. Keep the taps even if specular has faded out.
        const bool keepDiff = std::abs (tap.diffGainL) + std::abs (tap.diffGainR)
                            + std::abs (tap.lateGainL) + std::abs (tap.lateGainR) > 1.0e-8f;
        if (w < 0.02f && ! keepDiff)
            continue;
        if (const int hoaOrder = hoaOrderOf (cfg.immersive); hoaOrder >= 1)
        {
            // E: each Valid+Visible (or shoe-box) image → ACN+SN3D by arrival dir.
            // Stereo stays isolated (hoaOrder==0, spkGain remain 0).
            float hoa[kMaxHoaChannels] {};
            encodeHoaAcnSn3d (hoaOrder, tap.dirX, tap.dirY, tap.dirZ, hoa);
            const int nHoa = hoaChannelCount (cfg.immersive);
            const float gM = 0.5f * (std::abs (tap.gainL) + std::abs (tap.gainR));
            for (int k = 0; k < nHoa; ++k)
            {
                tap.spkIndex[k] = (uint8_t) k; // ACN / SN3D
                tap.spkGain[k] = hoa[k] * gM;
            }
        }
        else if (cfg.immersive != ImmersiveLayout::stereo)
        {
            const auto layout = layoutFor (cfg.immersive);
            uint8_t idx[4] {};
            float ww[4] {};
            panToSpeakers (layout, tap.dirX, tap.dirY, tap.dirZ, idx, ww);
            const float gM = 0.5f * (std::abs (tap.gainL) + std::abs (tap.gainR));
            for (int k = 0; k < 4; ++k)
            {
                tap.spkIndex[k] = idx[k];
                tap.spkGain[k] = ww[k] * gM;
            }
        }
        scratch[(size_t) kept] = tap;
        ++kept;
    }
    nTaps = kept;

    out.count = nTaps;
    out.maxDelaySeconds = tMax;
    out.energy = energy;
    // FDN target onset is fade0; with the default 8 ms predelay this lands near tMix
    // so the tank overlaps the ISM fade instead of starting after it.
    out.lateHandoffSeconds = fade0;
    out.takeoverSeconds = clampf ((float) takeB * kBin, 0.012f,
                                  std::max (0.012f, fade0 - 0.004f));
    out.handoffBandEnergy = bandEnergy;
    out.lateHandoffGain = handoffGainFromEdr (tMix, bandEnergy, cfg.rt60);
    out.fadeSeconds = fade;
    out.lastOrderEnergy = lastOrderE;
    out.scatteredEnergy = scatteredE;
    out.injectEnergy = scatteredE;
    if (cfg.scatter > 1.0e-8f)
        out.injectEnergy += lastOrderE * kLastOrderLeak;
    out.injectScale = injectScaleFromMeters (cfg.scatter, lastOrderE, scatteredE, ePreScatter);
    out.lastOrderCount = lastOrderN;
    out.hoaOrder = hoaOrderOf (cfg.immersive);
    fillCeilingMeta (out, scratch.data(), nTaps);
    return owned;
}

void ImageSourceEngine::prepare (double sampleRate, float maxDelaySeconds)
{
    sampleRate_ = (float) sampleRate;
    hfG_ = 1.0f - std::exp (-kTwoPi * kHfSplitHz / std::max (1.0f, sampleRate_));
    const int patN = IsmBuildResult::kMaxTaps * kHfN;
    for (auto& pattern : hfPatterns_)
    {
        pattern.offL.assign ((size_t) patN, 0);
        pattern.offR.assign ((size_t) patN, 0);
        pattern.sgnL.assign ((size_t) patN, 1);
        pattern.sgnR.assign ((size_t) patN, 1);
    }
    const int need = nextPowerOfTwo ((int) std::ceil (std::max (0.25f, maxDelaySeconds) * sampleRate_) + 8);
    delay_.assign ((size_t) need, 0.0f);
    hfDelay_.assign ((size_t) need, 0.0f);
    delayMask_ = need - 1;
    writePos_ = 0;
    banks_.assign (kBanks, {});
    for (int i = 0; i < kBanks; ++i)
        bankFree_[(size_t) i].store (i != 0, std::memory_order_relaxed);
    publishedIndex_.store (0, std::memory_order_relaxed);
    publishedGen_.store (0, std::memory_order_relaxed);
    audioGen_.store (0, std::memory_order_relaxed);
    posted_.store (-1, std::memory_order_relaxed);
    heardStamp_.store (0.0, std::memory_order_relaxed);
    metaSequence_.store (0, std::memory_order_relaxed);
    publishMeta (banks_[0]);
    lastAirGen_ = 0;
    lastAirCount_ = -1;
    airStateL_.fill (0.0f);
    airStateR_.fill (0.0f);
    airFadeL_.fill (0.0f);
    airFadeR_.fill (0.0f);
    airShelfL1_.fill (0.0f);
    airShelfL2_.fill (0.0f);
    airShelfR1_.fill (0.0f);
    airShelfR2_.fill (0.0f);
    airShelfFadeL1_.fill (0.0f);
    airShelfFadeL2_.fill (0.0f);
    airShelfFadeR1_.fill (0.0f);
    airShelfFadeR2_.fill (0.0f);
    clearHfScatter();
    fadeFrom_ = -1;
    fadePos_ = 0;
    primed_ = false;
}

void ImageSourceEngine::reset() noexcept
{
    std::fill (delay_.begin(), delay_.end(), 0.0f);
    writePos_ = 0;
    airStateL_.fill (0.0f);
    airStateR_.fill (0.0f);
    airFadeL_.fill (0.0f);
    airFadeR_.fill (0.0f);
    airShelfL1_.fill (0.0f);
    airShelfL2_.fill (0.0f);
    airShelfR1_.fill (0.0f);
    airShelfR2_.fill (0.0f);
    airShelfFadeL1_.fill (0.0f);
    airShelfFadeL2_.fill (0.0f);
    airShelfFadeR1_.fill (0.0f);
    airShelfFadeR2_.fill (0.0f);
    clearHfScatter();
    // reset clears DSP history, not the committed geometry or mailbox.
    // Release only the former fade bank; the current bank remains audio-owned.
    if (fadeFrom_ >= 0)
        bankFree_[(size_t) fadeFrom_].store (true, std::memory_order_release);
    fadeFrom_ = -1;
    fadePos_ = 0;
}

void ImageSourceEngine::publishMeta (const IsmBuildResult& built) noexcept
{
    metaSequence_.fetch_add (1, std::memory_order_acq_rel);
    meta_.count.store (built.count, std::memory_order_release);
    meta_.lateHandoffSeconds.store (built.lateHandoffSeconds, std::memory_order_release);
    meta_.lateHandoffGain.store (built.lateHandoffGain, std::memory_order_release);
    meta_.handoffBandEnergy.store (built.handoffBandEnergy, std::memory_order_release);
    meta_.injectScale.store (built.injectScale > 1.0e-8f ? built.injectScale : kEarlyFdnInject,
                             std::memory_order_release);
    meta_.lastOrderEnergy.store (built.lastOrderEnergy, std::memory_order_release);
    meta_.scatteredEnergy.store (built.scatteredEnergy, std::memory_order_release);
    meta_.injectEnergy.store (built.injectEnergy, std::memory_order_release);
    meta_.fadeSeconds.store (built.fadeSeconds > 1.0e-6f ? built.fadeSeconds : 0.018f,
                             std::memory_order_release);
    meta_.takeoverSeconds.store (built.takeoverSeconds, std::memory_order_release);
    metaSequence_.fetch_add (1, std::memory_order_release);
}

bool ImageSourceEngine::readPublishedMetadata (PublishedMetadata& result) const noexcept
{
    // Unlike a plain-field seqlock, these payload reads are all atomic.
    // Per-field release/acquire is intentional: seeing any newer payload
    // establishes happens-before from that writer's initial sequence bump
    // to our final sequence read, which must then reject the mixed snapshot.
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const uint32_t before = metaSequence_.load (std::memory_order_acquire);
        if ((before & 1u) != 0)
            continue;
        PublishedMetadata next;
        next.count = meta_.count.load (std::memory_order_acquire);
        next.lateHandoffSeconds = meta_.lateHandoffSeconds.load (std::memory_order_acquire);
        next.lateHandoffGain = meta_.lateHandoffGain.load (std::memory_order_acquire);
        next.handoffBandEnergy = meta_.handoffBandEnergy.load (std::memory_order_acquire);
        next.injectScale = meta_.injectScale.load (std::memory_order_acquire);
        next.lastOrderEnergy = meta_.lastOrderEnergy.load (std::memory_order_acquire);
        next.scatteredEnergy = meta_.scatteredEnergy.load (std::memory_order_acquire);
        next.injectEnergy = meta_.injectEnergy.load (std::memory_order_acquire);
        next.fadeSeconds = meta_.fadeSeconds.load (std::memory_order_acquire);
        next.takeoverSeconds = meta_.takeoverSeconds.load (std::memory_order_acquire);
        if (metaSequence_.load (std::memory_order_acquire) == before)
        {
            result = next;
            return true;
        }
    }
    return false;
}

template <typename T>
T ImageSourceEngine::readMeta (std::atomic<T> CommitMeta::* member, T) const noexcept
{
    return (meta_.*member).load (std::memory_order_acquire);
}

void ImageSourceEngine::beginFadeAudio (int newIndex) noexcept
{
    // The mailbox has transferred this bank exclusively to the audio thread.
    // No adoption occurs while a fade is in progress.
    const int heard = publishedIndex_.load (std::memory_order_relaxed);
    const auto& bank = banks_[(size_t) newIndex];
    double stamp = (double) bank.count * 1.0e6;
    for (int i = 0; i < std::min (bank.count, 64); ++i)
    {
        const auto& tap = bank.taps[(size_t) i];
        stamp += (double) tap.delaySeconds * 1.0e3;
        stamp += (double) tap.gainL + (double) tap.gainR;
    }
    heardStamp_.store (stamp, std::memory_order_release);
    if (! primed_)
    {
        // First geometry starts at full gain, exactly as before. Only the
        // audio thread primes the engine; publish never modifies live state.
        publishedIndex_.store (newIndex, std::memory_order_release);
        bankFree_[(size_t) heard].store (true, std::memory_order_release);
        primed_ = true;
        publishedGen_.fetch_add (1, std::memory_order_release);
        return;
    }
    // Only the outgoing bank's prefix can be read while it fades. Every
    // incoming prefix is cleared before its first read, including a growth
    // after an empty/smaller bank, so unused suffixes need no callback work.
    const int oldCount = clampi (banks_[(size_t) heard].count, 0, IsmBuildResult::kMaxTaps);
    const int newCount = clampi (bank.count, 0, IsmBuildResult::kMaxTaps);
    std::copy_n (airStateL_.begin(), oldCount, airFadeL_.begin());
    std::copy_n (airStateR_.begin(), oldCount, airFadeR_.begin());
    std::copy_n (airShelfL1_.begin(), oldCount, airShelfFadeL1_.begin());
    std::copy_n (airShelfL2_.begin(), oldCount, airShelfFadeL2_.begin());
    std::copy_n (airShelfR1_.begin(), oldCount, airShelfFadeR1_.begin());
    std::copy_n (airShelfR2_.begin(), oldCount, airShelfFadeR2_.begin());
    moveHfScatterToFade (oldCount, newCount);
    std::fill_n (airStateL_.begin(), newCount, 0.0f);
    std::fill_n (airStateR_.begin(), newCount, 0.0f);
    std::fill_n (airShelfL1_.begin(), newCount, 0.0f);
    std::fill_n (airShelfL2_.begin(), newCount, 0.0f);
    std::fill_n (airShelfR1_.begin(), newCount, 0.0f);
    std::fill_n (airShelfR2_.begin(), newCount, 0.0f);
    fadeFrom_ = heard;
    publishedIndex_.store (newIndex, std::memory_order_release);
    fadeLen_ = std::max (1, (int) std::lround (0.020 * (double) sampleRate_));
    fadePos_ = 0;
    publishedGen_.fetch_add (1, std::memory_order_release);
}

void ImageSourceEngine::adoptPosted() noexcept
{
    if (fadeFrom_ >= 0)
        return;
    const int next = posted_.exchange (-1, std::memory_order_acq_rel);
    if (next >= 0)
        beginFadeAudio (next);
}

void ImageSourceEngine::finishFadeIfNeeded (bool adoptGeometry) noexcept
{
    if (fadeFrom_ < 0 || fadePos_ < fadeLen_)
        return;
    const int oldFrom = fadeFrom_;
    fadeFrom_ = -1;
    // The retired fade state is unreadable until beginFadeAudio overwrites
    // the entire next outgoing prefix. Clearing it here is redundant.
    bankFree_[(size_t) oldFrom].store (true, std::memory_order_release);
    // The current block has finished reading both banks. Start the newest
    // pending fade now, so rapid updates remain bounded and eventually settle.
    if (adoptGeometry)
        adoptPosted();
}

void ImageSourceEngine::publish (const IsmBuildResult& built) noexcept
{
    if (banks_.empty())
        return;
    // Single producer. A fixed scan claims a FREE bank before touching its
    // ordinary fields. The audio thread owns at most two of the four banks;
    // one unread mailbox bank may be replaced, so a writer slot is available.
    int slot = -1;
    for (int i = 0; i < kBanks; ++i)
    {
        bool free = true;
        if (bankFree_[(size_t) i].compare_exchange_strong (free, false,
                std::memory_order_acquire, std::memory_order_relaxed))
        {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return; // bounded even if the single-producer contract is violated

    banks_[(size_t) slot] = built;
    auto& pattern = hfPatterns_[(size_t) slot];
    const int maxD = delayMask_ - 4;
    buildHfPattern (built, 0, maxD, pattern.offL.data(), pattern.sgnL.data());
    buildHfPattern (built, 1, maxD, pattern.offR.data(), pattern.sgnR.data());
    publishMeta (built);
    const int replaced = posted_.exchange (slot, std::memory_order_acq_rel);
    if (replaced >= 0)
        bankFree_[(size_t) replaced].store (true, std::memory_order_release);
}

void ImageSourceEngine::clearHfScatter() noexcept
{
    hfIn_ = {};
    std::fill (hfDelay_.begin(), hfDelay_.end(), 0.0f);
    hfL_.fill ({});
    hfR_.fill ({});
    hfFadeL_.fill ({});
    hfFadeR_.fill ({});
}

void ImageSourceEngine::moveHfScatterToFade (int oldCount, int newCount) noexcept
{
    std::copy_n (hfL_.begin(), oldCount, hfFadeL_.begin());
    std::copy_n (hfR_.begin(), oldCount, hfFadeR_.begin());
    std::fill_n (hfL_.begin(), newCount, HfSplit2 {});
    std::fill_n (hfR_.begin(), newCount, HfSplit2 {});
}

float ImageSourceEngine::splitLow (HfSplit2& st, float x) const noexcept
{
    // One real pole. A second pole lengthens the grain and puts the ripple
    // back into the 4–14 kHz residual.
    st.z1 += hfG_ * (x - st.z1);
    flushDenorm (st.z1);
    return st.z1;
}

void ImageSourceEngine::buildHfPattern (const IsmBuildResult& b, int ear, int maxD,
                                        int16_t* off, float* sgn) const noexcept
{
    if (off == nullptr || sgn == nullptr)
        return;
    const int td = std::max (4, (int) std::lround (kHfGapSec * (double) sampleRate_));
    // Match the audio path's float conversion even for very large rings.
    // Keep maxD below for the original pattern generation; only the stored
    // read offsets absorb the per-grain clamp. prepare() excludes publication
    // and replaces every bank, so this bound stays valid for the bank's life.
    const int readRoom = std::max (1, (int) ((float) delayMask_ - 4.0f) - 2);
    const int n = std::min (b.count, IsmBuildResult::kMaxTaps);
    for (int t = 0; t < n; ++t)
    {
        const auto& tap = b.taps[(size_t) t];
        const int delayInt = ear == 0 ? tap.delayIntL : tap.delayIntR;
        const int delayBase = clampi (delayInt, 1, std::max (1, maxD - 2));
        const int readBase = clampi (delayInt, 1, readRoom);
        const int maxExtra = std::max (8, maxD - delayBase - 4);
        const int lim = std::min (32767, std::max (td * 2, maxExtra));
        uint32_t s = (uint32_t) std::max (0, delayInt) * 2246822519u
                   ^ (uint32_t) (tap.order + 1) * 3266489917u
                   ^ (ear == 0 ? 0xA341B0u : 0x51F1E7u);
        int16_t* oRow = off + t * kHfN;
        float* sRow = sgn + t * kHfN;
        for (int i = 0; i < kHfN; ++i)
        {
            s = s * 1664525u + 1013904223u;
            const int jitter = (int) (s % (uint32_t) td);
            int o = (i + 1) * td + jitter - td / 2;
            if (o < td / 2)
                o = td / 2;
            if (o > lim)
                o = lim;
            // Clamping moves the offset toward zero, preserving int16 range.
            oRow[i] = (int16_t) (clampi (readBase + o, 1, readRoom) - readBase);
            s = s * 1664525u + 1013904223u;
            sRow[i] = ((s & 1u) ? 1.0f : -1.0f) * kHfAs;
        }
    }
}

float ImageSourceEngine::scatterReflectionHf (float xSpec, float airPole, const AirShelfCoeffs& airShelf, HfSplit2& st,
                                              const int16_t* off, const float* sgn,
                                              const float* hfBuf, int mask, int writePos,
                                              int delayBase) const noexcept
{
    // Complementary split: lp + hp = xSpec, so the lows of this image stay
    // on the specular sample. One real pole, so the coherent residue is
    // already small at 4 kHz and the high band is a short decay. hfBuf is
    // that same high band of the input. Each tap's offsets differ, which
    // stops the sum factoring into one comb.
    const float lp0 = splitLow (st, xSpec);
    const float hp0 = xSpec - lp0;
    float y = lp0 + kHfA0 * hp0;
    if (hfBuf == nullptr || off == nullptr || sgn == nullptr)
        return y;
    float grain = 0.0f;
    for (int k = 0; k < kHfN; ++k)
    {
        const int d = delayBase + (int) off[k];
        const int idx = (writePos - d) & mask;
        grain += sgn[k] * hfBuf[idx];
    }
    // Linear filtering commutes with the fixed delay cluster: apply the full
    // path pole+shelf once to its sum, rather than a flat 8 kHz approximation.
    y += applyAirSample (grain, airPole, airShelf, st.airPole, st.airShelf1, st.airShelf2);
    return y;
}

void ImageSourceEngine::process (const float* in, float* outL, float* outR, int numSamples) noexcept
{
    process (in, outL, outR, nullptr, nullptr, nullptr, nullptr, numSamples);
}

void ImageSourceEngine::process (const float* in, float* outL, float* outR,
                                 float* diffL, float* diffR, float* lateL, float* lateR,
                                 int numSamples, float* listenL, float* listenR,
                                 bool adoptGeometry) noexcept
{
    if (delay_.empty() || in == nullptr || outL == nullptr || outR == nullptr)
        return;

    if (adoptGeometry)
        adoptPosted();
    const int idx = publishedIndex_.load (std::memory_order_acquire);
    const auto& bank = banks_[idx];
    const int fromIdx = fadeFrom_;
    const bool fading = fromIdx >= 0 && fromIdx < kBanks && fromIdx != idx;
    const auto& pattern = hfPatterns_[(size_t) idx];
    const auto& fadePattern = hfPatterns_[(size_t) (fading ? fromIdx : idx)];
    const uint32_t gen = publishedGen_.load (std::memory_order_acquire);
    audioGen_.store (gen, std::memory_order_release);
    lastAirCount_ = bank.count;
    lastAirGen_ = gen;

    float* buf = delay_.data();
    const int mask = delayMask_;
    int w = writePos_;
    const float maxDelay = (float) mask - 4.0f;
    const bool wantListen = listenL != nullptr || listenR != nullptr;
    const int maxD = (int) maxDelay;

    const float* hfBuf = hfDelay_.empty() ? nullptr : hfDelay_.data();
    auto accum = [&] (const IsmBuildResult& b, float* airL, float* airR,
                      float* shL1, float* shL2, float* shR1, float* shR2,
                      HfSplit2* stL, HfSplit2* stR,
                      const int16_t* offL, const float* sgnL,
                      const int16_t* offR, const float* sgnR,
                      float& accL, float& accR, float& accDL, float& accDR,
                      float& accLL, float& accLR, float& lisL, float& lisR)
    {
        for (int t = 0; t < b.count; ++t)
        {
            const auto& tap = b.taps[(size_t) t];
            const int dL = clampi (tap.delayIntL, 1, maxD - 2);
            const int dR = clampi (tap.delayIntR, 1, maxD - 2);
            float xL = applyLagrange3 (buf, mask, w, dL, tap.hL);
            float xR = applyLagrange3 (buf, mask, w, dR, tap.hR);
            xL = applyAirSample (xL, tap.airPoleL, tap.airShelfL, airL[t], shL1[t], shL2[t]);
            xR = applyAirSample (xR, tap.airPoleR, tap.airShelfR, airR[t], shR1[t], shR2[t]);
            accL += xL * tap.gainL;
            accR += xR * tap.gainR;
            if (diffL != nullptr)
            {
                accDL += xL * tap.diffGainL;
                accDR += xR * tap.diffGainR;
            }
            if (lateL != nullptr)
            {
                accLL += xL * tap.lateGainL;
                accLR += xR * tap.lateGainR;
            }
            if (wantListen)
            {
                const float yL = scatterReflectionHf (xL, tap.airPoleL, tap.airShelfL, stL[t],
                                                      offL + t * kHfN, sgnL + t * kHfN,
                                                      hfBuf, mask, w, dL);
                const float yR = scatterReflectionHf (xR, tap.airPoleR, tap.airShelfR, stR[t],
                                                      offR + t * kHfN, sgnR + t * kHfN,
                                                      hfBuf, mask, w, dR);
                lisL += yL * tap.gainL;
                lisR += yR * tap.gainR;
            }
        }
    };

#if FRR_ISM_TIME_LANES4
    // Prefilling four samples is safe even at the longest legal tap. With
    // a ring of mask + 1 cells, the oldest Lagrange read has lag mask - 4
    // (five cells before the next overwrite), and the oldest grain has lag
    // mask - 6. Neither can alias one of the three future writes. The most
    // recent Lagrange read has lag zero, so it still sees this lane's input.
    // Shifted input/output overlap can change future input in the scalar
    // API; preserve that behavior with the existing single-sample path.
    auto shiftedInputOverlap = [in, numSamples] (const float* output) noexcept
    {
        if (output == nullptr || output == in || numSamples <= 0)
            return false;
        const auto a = reinterpret_cast<uintptr_t> (in);
        const auto b = reinterpret_cast<uintptr_t> (output);
        const auto bytes = (uintptr_t) numSamples * sizeof (float);
        return (a < b ? b - a : a - b) < bytes;
    };
    const bool batchInput = ! shiftedInputOverlap (outL) && ! shiftedInputOverlap (outR)
                        && ! shiftedInputOverlap (diffL) && ! shiftedInputOverlap (diffR)
                        && ! shiftedInputOverlap (lateL) && ! shiftedInputOverlap (lateR)
                        && ! shiftedInputOverlap (listenL) && ! shiftedInputOverlap (listenR);

    // The scalar loop remains the path for short callbacks and the final
    // zero to three samples. Only independent times are batched; all air and
    // split recurrences below still run in chronological order for each tap.
    int n = 0;
    if (batchInput && wantListen)
    {
        struct Accum4
        {
            float left[4] {}, right[4] {}, diffLeft[4] {}, diffRight[4] {};
            float lateLeft[4] {}, lateRight[4] {}, listenLeft[4] {}, listenRight[4] {};
        };
        auto accum4 = [&] (const IsmBuildResult& b, float* airL, float* airR,
                           float* shL1, float* shL2, float* shR1, float* shR2,
                           HfSplit2* stL, HfSplit2* stR,
                           const int16_t* offL, const float* sgnL,
                           const int16_t* offR, const float* sgnR, Accum4& a)
        {
            for (int t = 0; t < b.count; ++t)
            {
                const auto& tap = b.taps[(size_t) t];
                const int dL = clampi (tap.delayIntL, 1, maxD - 2);
                const int dR = clampi (tap.delayIntR, 1, maxD - 2);
                float grainL[4] {}, grainR[4] {};
                if (hfBuf != nullptr)
                {
                    readHfGrains4 (hfBuf, mask, w, dL,
                                   offL + t * kHfN, sgnL + t * kHfN, grainL);
                    readHfGrains4 (hfBuf, mask, w, dR,
                                   offR + t * kHfN, sgnR + t * kHfN, grainR);
                }
                for (int lane = 0; lane < 4; ++lane)
                {
                    float xL = applyLagrange3 (buf, mask, w + lane, dL, tap.hL);
                    float xR = applyLagrange3 (buf, mask, w + lane, dR, tap.hR);
                    xL = applyAirSample (xL, tap.airPoleL, tap.airShelfL, airL[t], shL1[t], shL2[t]);
                    xR = applyAirSample (xR, tap.airPoleR, tap.airShelfR, airR[t], shR1[t], shR2[t]);
                    a.left[lane] += xL * tap.gainL;
                    a.right[lane] += xR * tap.gainR;
                    if (diffL != nullptr)
                    {
                        a.diffLeft[lane] += xL * tap.diffGainL;
                        a.diffRight[lane] += xR * tap.diffGainR;
                    }
                    if (lateL != nullptr)
                    {
                        a.lateLeft[lane] += xL * tap.lateGainL;
                        a.lateRight[lane] += xR * tap.lateGainR;
                    }
                    const float lpL = splitLow (stL[t], xL);
                    const float lpR = splitLow (stR[t], xR);
                    float yL = lpL + kHfA0 * (xL - lpL);
                    float yR = lpR + kHfA0 * (xR - lpR);
                    if (hfBuf != nullptr)
                    {
                        yL += applyAirSample (grainL[lane], tap.airPoleL, tap.airShelfL,
                                              stL[t].airPole, stL[t].airShelf1, stL[t].airShelf2);
                        yR += applyAirSample (grainR[lane], tap.airPoleR, tap.airShelfR,
                                              stR[t].airPole, stR[t].airShelf1, stR[t].airShelf2);
                    }
                    a.listenLeft[lane] += yL * tap.gainL;
                    a.listenRight[lane] += yR * tap.gainR;
                }
            }
        };
        for (; n + 3 < numSamples; n += 4)
        {
            for (int lane = 0; lane < 4; ++lane)
            {
                const int at = (w + lane) & mask;
                buf[at] = in[n + lane];
                if (hfBuf != nullptr)
                    hfDelay_[(size_t) at] = in[n + lane] - splitLow (hfIn_, in[n + lane]);
            }
            Accum4 a;
            accum4 (bank, airStateL_.data(), airStateR_.data(),
                    airShelfL1_.data(), airShelfL2_.data(), airShelfR1_.data(), airShelfR2_.data(),
                    hfL_.data(), hfR_.data(),
                    pattern.offL.data(), pattern.sgnL.data(), pattern.offR.data(), pattern.sgnR.data(), a);
            Accum4 b;
            if (fading)
                accum4 (banks_[(size_t) fromIdx], airFadeL_.data(), airFadeR_.data(),
                        airShelfFadeL1_.data(), airShelfFadeL2_.data(),
                        airShelfFadeR1_.data(), airShelfFadeR2_.data(), hfFadeL_.data(), hfFadeR_.data(),
                        fadePattern.offL.data(), fadePattern.sgnL.data(),
                        fadePattern.offR.data(), fadePattern.sgnR.data(), b);
            for (int lane = 0; lane < 4; ++lane)
            {
                if (fading)
                {
                    const float t = (float) fadePos_ / (float) std::max (1, fadeLen_);
                    const float gFrom = std::cos (t * 1.5707963f);
                    const float gTo = std::sin (t * 1.5707963f);
                    a.left[lane] = gFrom * b.left[lane] + gTo * a.left[lane];
                    a.right[lane] = gFrom * b.right[lane] + gTo * a.right[lane];
                    a.diffLeft[lane] = gFrom * b.diffLeft[lane] + gTo * a.diffLeft[lane];
                    a.diffRight[lane] = gFrom * b.diffRight[lane] + gTo * a.diffRight[lane];
                    a.lateLeft[lane] = gFrom * b.lateLeft[lane] + gTo * a.lateLeft[lane];
                    a.lateRight[lane] = gFrom * b.lateRight[lane] + gTo * a.lateRight[lane];
                    a.listenLeft[lane] = gFrom * b.listenLeft[lane] + gTo * a.listenLeft[lane];
                    a.listenRight[lane] = gFrom * b.listenRight[lane] + gTo * a.listenRight[lane];
                    if (fadePos_ < fadeLen_)
                        ++fadePos_;
                }
                outL[n + lane] = a.left[lane];
                outR[n + lane] = a.right[lane];
                if (listenL != nullptr)
                    listenL[n + lane] = a.listenLeft[lane];
                if (listenR != nullptr)
                    listenR[n + lane] = a.listenRight[lane];
                if (diffL != nullptr)
                    diffL[n + lane] = a.diffLeft[lane];
                if (diffR != nullptr)
                    diffR[n + lane] = a.diffRight[lane];
                if (lateL != nullptr)
                    lateL[n + lane] = a.lateLeft[lane];
                if (lateR != nullptr)
                    lateR[n + lane] = a.lateRight[lane];
            }
            w = (w + 4) & mask;
        }
    }

    for (; n < numSamples; ++n)
#else
    for (int n = 0; n < numSamples; ++n)
#endif
    {
        buf[w] = in[n];
        if (wantListen && hfBuf != nullptr)
            hfDelay_[(size_t) w] = in[n] - splitLow (hfIn_, in[n]);
        float accL = 0.0f, accR = 0.0f, accDL = 0.0f, accDR = 0.0f, accLL = 0.0f, accLR = 0.0f;
        float lisL = 0.0f, lisR = 0.0f;
        accum (bank, airStateL_.data(), airStateR_.data(),
               airShelfL1_.data(), airShelfL2_.data(), airShelfR1_.data(), airShelfR2_.data(),
               hfL_.data(), hfR_.data(),
               pattern.offL.data(), pattern.sgnL.data(), pattern.offR.data(), pattern.sgnR.data(),
               accL, accR, accDL, accDR, accLL, accLR, lisL, lisR);
        if (fading)
        {
            float bL = 0.0f, bR = 0.0f, bDL = 0.0f, bDR = 0.0f, bLL = 0.0f, bLR = 0.0f;
            float blL = 0.0f, blR = 0.0f;
            accum (banks_[(size_t) fromIdx], airFadeL_.data(), airFadeR_.data(),
                   airShelfFadeL1_.data(), airShelfFadeL2_.data(),
                   airShelfFadeR1_.data(), airShelfFadeR2_.data(),
                   hfFadeL_.data(), hfFadeR_.data(),
                   fadePattern.offL.data(), fadePattern.sgnL.data(), fadePattern.offR.data(), fadePattern.sgnR.data(),
                   bL, bR, bDL, bDR, bLL, bLR, blL, blR);
            const float t = (float) fadePos_ / (float) std::max (1, fadeLen_);
            const float gFrom = std::cos (t * 1.5707963f);
            const float gTo = std::sin (t * 1.5707963f);
            accL = gFrom * bL + gTo * accL;
            accR = gFrom * bR + gTo * accR;
            accDL = gFrom * bDL + gTo * accDL;
            accDR = gFrom * bDR + gTo * accDR;
            accLL = gFrom * bLL + gTo * accLL;
            accLR = gFrom * bLR + gTo * accLR;
            lisL = gFrom * blL + gTo * lisL;
            lisR = gFrom * blR + gTo * lisR;
            if (fadePos_ < fadeLen_)
                ++fadePos_;
        }
        outL[n] = accL;
        outR[n] = accR;
        if (listenL != nullptr)
            listenL[n] = lisL;
        if (listenR != nullptr)
            listenR[n] = lisR;
        if (diffL != nullptr)
            diffL[n] = accDL;
        if (diffR != nullptr)
            diffR[n] = accDR;
        if (lateL != nullptr)
            lateL[n] = accLL;
        if (lateR != nullptr)
            lateR[n] = accLR;
        w = (w + 1) & mask;
    }

    writePos_ = w;
    finishFadeIfNeeded (adoptGeometry);
}

void ImageSourceEngine::processSpeakers (const float* in, float* const* out, int nCh, int numSamples) noexcept
{
    processSpeakers (in, out, nCh, nullptr, nullptr, numSamples, nullptr);
}

void ImageSourceEngine::processSpeakers (const float* in, float* const* out, int nCh,
                                         float* diffMono, float* lateMono, int numSamples,
                                         float* erMono, float* const* specOut) noexcept
{
    if (delay_.empty() || in == nullptr || out == nullptr || nCh <= 0)
        return;

    adoptPosted();
    const int idx = publishedIndex_.load (std::memory_order_acquire);
    const auto& bank = banks_[idx];
    const int fromIdx = fadeFrom_;
    const bool fading = fromIdx >= 0 && fromIdx < kBanks && fromIdx != idx;
    const auto& pattern = hfPatterns_[(size_t) idx];
    const auto& fadePattern = hfPatterns_[(size_t) (fading ? fromIdx : idx)];
    const uint32_t gen = publishedGen_.load (std::memory_order_acquire);
    audioGen_.store (gen, std::memory_order_release);
    lastAirCount_ = bank.count;
    lastAirGen_ = gen;

    float* buf = delay_.data();
    const int mask = delayMask_;
    int w = writePos_;
    const float maxDelay = (float) mask - 4.0f;
    const int chUse = nCh < kMaxSpeakers ? nCh : kMaxSpeakers;
    const int maxD = (int) maxDelay;
    const bool cluster = specOut != nullptr;

    const float* hfBuf = hfDelay_.empty() ? nullptr : hfDelay_.data();
    auto accum = [&] (const IsmBuildResult& b, float* airL, float* airR,
                      float* shL1, float* shL2, float* shR1, float* shR2,
                      HfSplit2* stL,
                      const int16_t* offL, const float* sgnL,
                      float* acc, float* specAcc, float& accD, float& accLate, float& accEr)
    {
        for (int t = 0; t < b.count; ++t)
        {
            const auto& tap = b.taps[(size_t) t];
            const int d = clampi (tap.delayIntL, 1, maxD - 2);
            float x = applyLagrange3 (buf, mask, w, d, tap.hL);
            x = applyAirSample (x, tap.airPoleL, tap.airShelfL, airL[t], shL1[t], shL2[t]);
            const float y = cluster
                ? scatterReflectionHf (x, tap.airPoleL, tap.airShelfL, stL[t],
                                       offL + t * kHfN, sgnL + t * kHfN,
                                       hfBuf, mask, w, d)
                : x;
            for (int k = 0; k < kMaxHoaChannels; ++k)
            {
                const int c = (int) tap.spkIndex[k];
                if (c >= 0 && c < chUse && tap.spkGain[k] != 0.0f)
                {
                    acc[c] += y * tap.spkGain[k];
                    if (specAcc != nullptr)
                        specAcc[c] += x * tap.spkGain[k];
                }
            }
            if (diffMono != nullptr)
                accD += x * 0.5f * (tap.diffGainL + tap.diffGainR);
            if (lateMono != nullptr)
                accLate += x * 0.5f * (tap.lateGainL + tap.lateGainR);
            if (erMono != nullptr)
            {
                const int dR = clampi (tap.delayIntR, 1, maxD - 2);
                float xR = applyLagrange3 (buf, mask, w, dR, tap.hR);
                xR = applyAirSample (xR, tap.airPoleR, tap.airShelfR, airR[t], shR1[t], shR2[t]);
                accEr += 0.5f * (x * tap.gainL + xR * tap.gainR);
            }
        }
    };

    for (int n = 0; n < numSamples; ++n)
    {
        buf[w] = in[n];
        if (cluster && hfBuf != nullptr)
            hfDelay_[(size_t) w] = in[n] - splitLow (hfIn_, in[n]);
        float acc[kMaxSpeakers] {};
        float specAcc[kMaxSpeakers] {};
        float accD = 0.0f, accLate = 0.0f, accEr = 0.0f;
        accum (bank, airStateL_.data(), airStateR_.data(),
               airShelfL1_.data(), airShelfL2_.data(), airShelfR1_.data(), airShelfR2_.data(),
               hfL_.data(), pattern.offL.data(), pattern.sgnL.data(),
               acc, cluster ? specAcc : nullptr, accD, accLate, accEr);
        if (fading)
        {
            float bAcc[kMaxSpeakers] {};
            float bSpec[kMaxSpeakers] {};
            float bD = 0.0f, bLate = 0.0f, bEr = 0.0f;
            accum (banks_[(size_t) fromIdx], airFadeL_.data(), airFadeR_.data(),
                   airShelfFadeL1_.data(), airShelfFadeL2_.data(),
                   airShelfFadeR1_.data(), airShelfFadeR2_.data(),
                   hfFadeL_.data(), fadePattern.offL.data(), fadePattern.sgnL.data(),
                   bAcc, cluster ? bSpec : nullptr, bD, bLate, bEr);
            const float t = (float) fadePos_ / (float) std::max (1, fadeLen_);
            const float gFrom = std::cos (t * 1.5707963f);
            const float gTo = std::sin (t * 1.5707963f);
            for (int c = 0; c < chUse; ++c)
            {
                acc[c] = gFrom * bAcc[c] + gTo * acc[c];
                specAcc[c] = gFrom * bSpec[c] + gTo * specAcc[c];
            }
            accD = gFrom * bD + gTo * accD;
            accLate = gFrom * bLate + gTo * accLate;
            accEr = gFrom * bEr + gTo * accEr;
            if (fadePos_ < fadeLen_)
                ++fadePos_;
        }
        for (int c = 0; c < chUse; ++c)
        {
            if (out[c] != nullptr)
                out[c][n] = acc[c];
            if (specOut != nullptr && specOut[c] != nullptr)
                specOut[c][n] = specAcc[c];
        }
        if (diffMono != nullptr)
            diffMono[n] = accD;
        if (lateMono != nullptr)
            lateMono[n] = accLate;
        if (erMono != nullptr)
            erMono[n] = accEr;
        w = (w + 1) & mask;
    }

    writePos_ = w;
    finishFadeIfNeeded();
}

int ImageSourceEngine::activeTapCount() const noexcept
{
    return readMeta (&CommitMeta::count, 0);
}

float ImageSourceEngine::publishedHandoffSeconds() const noexcept
{
    return readMeta (&CommitMeta::lateHandoffSeconds, 0.0f);
}

float ImageSourceEngine::publishedHandoffGain() const noexcept
{
    return readMeta (&CommitMeta::lateHandoffGain, 0.0f);
}

float ImageSourceEngine::publishedHandoffBandEnergy() const noexcept
{
    return readMeta (&CommitMeta::handoffBandEnergy, 0.0f);
}

float ImageSourceEngine::publishedInjectScale() const noexcept
{
    return readMeta (&CommitMeta::injectScale, kEarlyFdnInject);
}

float ImageSourceEngine::publishedLastOrderEnergy() const noexcept
{
    return readMeta (&CommitMeta::lastOrderEnergy, 0.0f);
}

float ImageSourceEngine::publishedScatteredEnergy() const noexcept
{
    return readMeta (&CommitMeta::scatteredEnergy, 0.0f);
}

float ImageSourceEngine::publishedInjectEnergy() const noexcept
{
    return readMeta (&CommitMeta::injectEnergy, 0.0f);
}

float ImageSourceEngine::publishedFadeSeconds() const noexcept
{
    return readMeta (&CommitMeta::fadeSeconds, 0.018f);
}

float ImageSourceEngine::publishedTakeoverSeconds() const noexcept
{
    return readMeta (&CommitMeta::takeoverSeconds, 0.020f);
}

void ImageSourceEngine::debugSetAudioBusy (bool) noexcept
{
    // Retained for older test clients. Publication never writes a live bank.
}

double ImageSourceEngine::debugHeardBankStamp() const noexcept
{
    return heardStamp_.load (std::memory_order_acquire);
}

} // namespace fr
