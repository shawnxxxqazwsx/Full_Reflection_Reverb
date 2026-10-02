// Prepared regression, not yet compiled or run. Compile once against the
// unchanged stage3 source (expected failure), then unchanged against candidate.
// It uses the actual ImageSourceEngine; no replacement DSP path is linked.
#include "ImageSourceEngine.h"
#include "ScatterSmear.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
int failures = 0;
void check (bool ok, const char* label, int order, float scatter, float rate)
{
    if (! ok)
    {
        ++failures;
        std::fprintf (stderr, "FAIL order=%d scatter=%.9g rate=%.0f %s\n",
                      order, scatter, rate, label);
    }
}

// Independent closed-form oracle, not the implementation's helper.
// .69775 = .45*(.35+.65*.15) + .55*(.35+.65*.85).
double arrivalFraction (double scatter, double z)
{
    const double wall = .69775 * scatter;
    const double vertical = .69775 * std::min (1., 1.20 * scatter);
    return wall + (vertical - wall) * z * z;
}
double onsetGate (double scatter)
{
    if (scatter <= 0.) return 0.;
    if (scatter >= .30) return 1.;
    const double x = scatter / .30;
    return x * x * (3. - 2. * x);
}
double firstOrderFraction (double scatter, double z)
{
    const double arrival = arrivalFraction (scatter, z);
    const double push = (.78 + .14 * scatter) * onsetGate (scatter);
    return std::min (.93, arrival + push * (1. - arrival));
}
double power (float l, float r) { return double(l) * l + double(r) * r; }
bool sameGeometry (const fr::IsmTap& a, const fr::IsmTap& b)
{
    // Deliberately do not compare padding or scatter-dependent amplitudes.
    return a.order == b.order && a.delayIntL == b.delayIntL
        && a.delayIntR == b.delayIntR && a.delaySeconds == b.delaySeconds
        && a.dirX == b.dirX && a.dirY == b.dirY && a.dirZ == b.dirZ
        && a.betaProd == b.betaProd
        && std::equal (a.hL, a.hL + 4, b.hL)
        && std::equal (a.hR, a.hR + 4, b.hR);
}
const fr::IsmTap* findGeometry (const fr::IsmBuildResult& b, const fr::IsmTap& ref)
{
    for (int i = 0; i < b.count; ++i)
        if (sameGeometry (b.taps[i], ref)) return &b.taps[i];
    return nullptr;
}
}

int main (int argc, char** argv)
{
    // Optional until the isolated metadata fix is explicitly included.
    const bool meterContinuity = argc > 1 && std::strcmp (argv[1], "--require-meter-continuity") == 0;
    const float inf = std::numeric_limits<float>::infinity();
    const std::vector<float> points {
        0.f, std::nextafter (1e-8f, 0.f), 1e-8f,
        std::nextafter (1e-8f, inf), 1e-7f, 1e-6f, .0001f, .001f,
        .01f, .10f, std::nextafter (.30f, 0.f), .30f,
        std::nextafter (.30f, inf), .31f, .60f, 1.f
    };
    std::puts ("rate,order,source_x,randomize,scatter,first_er,first_diff,first_late,er_ratio,diff_ratio,inject_energy");
    for (float rate : {44100.f, 48000.f, 96000.f})
    for (int order : {1, 2, 3})
    for (float sourceX : {2.5f, 3.5f})
    for (bool randomize : {false, true})
    {
        fr::IsmConfig cfg;
        cfg.lx = 6.f; cfg.ly = 4.f; cfg.lz = 3.f;
        cfg.src = {sourceX, 1.f, 1.6f}; cfg.lis = {3.f, 3.f, 1.6f};
        cfg.sampleRate = rate; cfg.order = order; cfg.randomize = randomize;
        cfg.airAbsorption = 0.f; cfg.applyMakeup = false;
        cfg.ceilingType = fr::CeilingType::flat;
        cfg.ceilingFocus = .50f; cfg.ceilingAim = .40f;
        cfg.earSeparation = .175f; cfg.beta = .98f; cfg.rt60 = 3.20f;
        cfg.scatter = 0.f;
        auto zero = std::make_unique<fr::IsmBuildResult> (fr::ImageSourceEngine::buildTaps (cfg));
        double zeroFirst = 0.;
        for (int i = 0; i < zero->count; ++i)
        {
            const auto& t = zero->taps[i];
            check (t.diffGainL == 0.f && t.diffGainR == 0.f
                   && t.lateGainL == 0.f && t.lateGainR == 0.f,
                   "zero has exact silent scatter buses", order, 0.f, rate);
            if (t.order == 1) zeroFirst += power (t.gainL, t.gainR);
        }
        check (zeroFirst > 1e-10, "fixture has positive first-order reference", order, 0.f, rate);
        double previousEr = zeroFirst;
        for (float s : points)
        {
            cfg.scatter = s;
            auto current = std::make_unique<fr::IsmBuildResult> (fr::ImageSourceEngine::buildTaps (cfg));
            double er = 0., diffuse = 0., late = 0.;
            int matched = 0;
            for (int i = 0; i < zero->count; ++i)
            {
                const auto& ref = zero->taps[i];
                if (ref.order != 1) continue;
                const auto* t = findGeometry (*current, ref);
                check (t != nullptr, "first-order geometry preserved", order, s, rate);
                if (t == nullptr) continue;
                ++matched;
                check (t->delaySeconds < current->lateHandoffSeconds
                       && ref.delaySeconds < zero->lateHandoffSeconds,
                       "first-order fixture precedes D3 fade", order, s, rate);
                const double e0 = power (ref.gainL, ref.gainR);
                const double es = power (t->gainL, t->gainR);
                const double ed = power (t->diffGainL, t->diffGainR);
                const double el = power (t->lateGainL, t->lateGainR);
                const double f = firstOrderFraction (s, ref.dirZ);
                const double keep = 1. - f;
                const double expectedSpec = order == 1 ? keep * keep * keep : keep;
                const double expectedLate = order == 1 ? keep * f * f : 0.;
                check (std::isfinite (es + ed + el), "finite bus powers", order, s, rate);
                check (std::abs (es / e0 - expectedSpec) < 3e-6,
                       "ER follows continuous first-order law", order, s, rate);
                check (std::abs (ed / e0 - f) < 3e-6,
                       "diffuse follows continuous first-order law", order, s, rate);
                check (std::abs (el / e0 - expectedLate) < 3e-6,
                       "order-1 last-order split remains accounted for", order, s, rate);
                er += es; diffuse += ed; late += el;
            }
            check (matched == 6, "six first-order rectangular images remain", order, s, rate);
            check (er <= previousEr + 3e-6 * zeroFirst,
                   "isolated ER power does not rise with scatter", order, s, rate);
            previousEr = er;
            if (s <= 1e-6f)
            {
                check (std::abs (er / zeroFirst - 1.) < 1e-4,
                       "tiny scatter approaches zero-scatter ER", order, s, rate);
                check (diffuse / zeroFirst < 1e-5,
                       "tiny scatter has no diffuse power step", order, s, rate);
                if (meterContinuity)
                    check (current->injectEnergy / zero->energy < 1e-5,
                           "diagnostic inject meter has no leak step", order, s, rate);
            }
            check (current->injectScale == fr::kEarlyFdnInject,
                   "scatter never changes fixed inject scale", order, s, rate);
            std::printf ("%.0f,%d,%.1f,%d,%.9g,%.12g,%.12g,%.12g,%.12g,%.12g,%.12g\n",
                         rate, order, sourceX, int(randomize), s, er, diffuse, late,
                         er / zeroFirst, diffuse / zeroFirst, current->injectEnergy);
        }
    }
    std::fprintf (stderr, "ScatterOnsetRegression failures=%d\n", failures);
    return failures ? 1 : 0;
}
