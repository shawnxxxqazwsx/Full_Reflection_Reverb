// Targeted regressions from the ISM geometry/air audit. No JUCE required.
#include "ImageSourceEngine.h"
#include "PlanGeometry.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <complex>
#include <memory>
#include <vector>

namespace {
int failures = 0;
void check (bool yes, const char* message)
{
    if (! yes) { std::fprintf (stderr, "FAIL: %s\n", message); ++failures; }
}
bool contains (const fr::planGeo::PlanImage* images, int n, const fr::planGeo::PlanImage& wanted)
{
    for (int i = 0; i < n; ++i)
    {
        const float dx = images[i].x - wanted.x, dy = images[i].y - wanted.y;
        if (images[i].order == wanted.order && dx * dx + dy * dy < 1.e-7f)
            return true;
    }
    return false;
}
std::vector<float> isolatedReflection (float fs, float distance, bool air, int block)
{
    auto bank = std::make_unique<fr::IsmBuildResult>();
    bank->count = 1;
    auto& tap = bank->taps[0];
    tap.order = 1;
    fr::packLagrange3 (80.25f, tap.delayIntL, tap.hL);
    fr::packLagrange3 (83.75f, tap.delayIntR, tap.hR);
    auto filter = fr::airFilterFromDistance (distance, fs, air ? .0012f : 0.f);
    tap.gainL = tap.gainR = filter.gain;
    tap.airPoleL = tap.airPoleR = filter.pole;
    tap.airShelfL = tap.airShelfR = filter.shelf;
    auto engine = std::make_unique<fr::ImageSourceEngine>();
    engine->prepare (fs, 1.8f);
    engine->publish (*bank);
    constexpr int count = 16384;
    std::vector<float> in (count), specL (count), specR (count), listenL (count), listenR (count);
    in[0] = 1.f;
    for (int at = 0; at < count; at += block)
    {
        const int n = std::min (block, count - at);
        engine->process (in.data() + at, specL.data() + at, specR.data() + at,
                         nullptr, nullptr, nullptr, nullptr, n,
                         listenL.data() + at, listenR.data() + at);
    }
    return listenL;
}
double magnitude (const std::vector<float>& signal, double hz, double fs)
{
    std::complex<double> sum {};
    for (size_t i = 0; i < signal.size(); ++i)
        sum += (double) signal[i] * std::polar (1., -2. * std::acos (-1.) * hz * i / fs);
    return std::abs (sum);
}
}
int main()
{
    using namespace fr;
    using namespace fr::planGeo;
    // Smooth ellipse locations between vertices can lie outside the actual wall.
    for (float width : {2.f, 6.f, 24.f})
    {
        const float depth = width * 2.f / 3.f;
        for (int segment = 0; segment < 16; ++segment)
        {
            const float theta = -kPi / 2.f + (segment + .5f) * 2.f * kPi / 16.f;
            float x = width * .5f + width * .5f * .985f * std::cos (theta);
            float y = depth * .5f + depth * .5f * .985f * std::sin (theta);
            check (! pointInsidePlan (PlanShape::ellipse, width, depth, x, y), "fixture outside segmented ellipse");
            check (clampIntoPlan (PlanShape::ellipse, width, depth, x, y), "ellipse edge must clamp");
            check (pointInsidePlan (PlanShape::ellipse, width, depth, x, y), "clamped point is inside actual walls");
        }
    }
    for (float rate : {44100.f, 48000.f, 96000.f})
    {
        IsmConfig cfg;
        cfg.planShape = PlanShape::ellipse;
        cfg.src = {3.5764916f, .0678529f, 1.6f};
        cfg.sampleRate = rate;
        cfg.order = 3;
        cfg.randomize = false;
        cfg.airAbsorption = cfg.scatter = 0.f;
        auto result = ImageSourceEngine::buildTaps (cfg);
        check (result.clampedToPlan && result.count > 4, "boundary ER no longer disappears");
        for (int i = 0; i < result.count; ++i)
            check (std::isfinite (result.taps[i].gainL) && result.taps[i].delayIntL > 0, "finite causal edge taps");
    }
    // Exhaustive existing DFS uses identical validity/visibility gates. Depth 4
    // ellipse fits the fixed 65,536 visit budget but did not fit the old queue.
    Wall walls[kMaxWalls];
    std::array<PlanImage, kMaxPlanImages> oracle {}, actual {};
    CollectCtx ctx;
    ctx.nWalls = buildPlanWalls (PlanShape::ellipse, 6.f, 4.f, walls, kMaxWalls);
    ctx.walls = walls;
    ctx.maxOrder = 4;
    ctx.lis = {4.5f, 2.8f};
    ctx.images[0] = {2.f, 1.5f};
    ctx.out = oracle.data();
    ctx.maxOut = kMaxPlanImages;
    ctx.frontierCap = 100000;
    collectDfs (ctx, 0, -1);
    const int nOracle = compactPlanImages (oracle.data(), ctx.count);
    CollectStats stats;
    const int nActual = collectPlanImages (PlanShape::ellipse, 6, 4, 2, 1.5f, 4.5f, 2.8f,
                                           4, actual.data(), kMaxPlanImages, &stats);
    int fourth = 0;
    for (int i = 0; i < nOracle; ++i)
    {
        fourth += oracle[i].order == 4;
        check (contains (actual.data(), nActual, oracle[i]), "bounded order-4 includes exhaustive oracle image");
    }
    check (fourth > 0 && nActual == nOracle, "genuine fourth-order coverage, no duplicates");
    check (! stats.truncated && stats.frontier <= kMaxFrontier, "complete order-4 advertises no truncation");
    std::printf ("ellipse order4 oracle=%d actual=%d fourth=%d visited=%d\n", nOracle, nActual, fourth, stats.frontier);
    collectPlanImages (PlanShape::ellipse, 6, 4, 2, 1.5f, 4.5f, 2.8f,
                       5, actual.data(), kMaxPlanImages, &stats);
    check (stats.truncated && stats.deepestOrder == 5 && stats.frontier <= kMaxFrontier,
           "order-5 budget exhaustion is visible and reaches requested order");
    for (auto shape : {PlanShape::fanHall, PlanShape::horseshoe, PlanShape::lShape, PlanShape::polygon})
    {
        collectPlanImages (shape, 6, 4, 2, 1.5f, 4.5f, 2.8f, 5,
                           actual.data(), kMaxPlanImages, &stats);
        check (stats.frontier <= kMaxFrontier && stats.deepestOrder == 5,
               "every multi-wall shape reaches order-5 within fixed work budget");
    }
    collectPlanImagesBfs (PlanShape::ellipse, 6, 4, 2, 1.5f, 4.5f, 2.8f,
                          5, actual.data(), kMaxPlanImages, 128, &stats);
    check (stats.truncated && stats.frontier == 128, "small explicit budget is honored and observable");
    // The complete listening cluster must inherit each path's air response,
    // not a flat 8 kHz proxy. Ratios cancel the unchanged grain pattern/ITD.
    for (float rate : {44100.f, 48000.f, 96000.f})
    {
        const auto reference = isolatedReflection (rate, 0.f, false, 64);
        for (float distance : {10.f, 40.f, 80.f})
        {
            const auto filtered = isolatedReflection (rate, distance, true, 64);
            const auto partitioned = isolatedReflection (rate, distance, true, 257);
            check (filtered == partitioned, "HF air path is block-partition invariant");
            const auto air = airFilterFromDistance (distance, rate, .0012f);
            for (float hz : {1000.f, 4000.f, 8000.f, 12000.f, 16000.f})
            {
                const double actual = magnitude (filtered, hz, rate) / magnitude (reference, hz, rate);
                const double wanted = airFilterMag (air, hz, rate);
                const double error = 20. * std::log10 (actual / wanted);
                if (std::abs (error) >= .03)
                    std::printf ("air ratio rate=%.0f distance=%.0f hz=%.0f error=%+.6fdB\n", rate, distance, hz, error);
                check (std::abs (error) < .03, "listening HF grains retain full path air-filter shape");
            }
        }
    }
    std::printf ("%d failures\n", failures);
    return failures != 0;
}
