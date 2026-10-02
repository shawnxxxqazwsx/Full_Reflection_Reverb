#include "MultiSourceRoom.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>

namespace { thread_local bool watch = false; std::atomic<unsigned> allocations { 0 }; }
void* operator new (std::size_t n)
{ if (void* p = std::malloc (n)) { if (watch) ++allocations; return p; } throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return ::operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

namespace {
int failures = 0;
void check (bool pass, const char* description, double value = 0)
{ std::printf ("%s %s %.12g\n", pass ? "PASS" : "FAIL", description, value); if (! pass) ++failures; }
struct Audio
{
    static constexpr int n = 64;
    std::array<float, n> left {}, right {}, earlyL {}, earlyR {}, lateL {}, lateR {};
    void process (fr::MultiSourceRoom& room)
    { room.process (left.data(), right.data(), earlyL.data(), earlyR.data(), lateL.data(), lateR.data(), n); }
};
bool equal (const Audio& a, const Audio& b)
{ return a.earlyL == b.earlyL && a.earlyR == b.earlyR && a.lateL == b.lateL && a.lateR == b.lateR; }
double energy (const Audio& a)
{
    double total = 0;
    for (const auto* channel : { &a.earlyL, &a.earlyR, &a.lateL, &a.lateR })
        for (float value : *channel) total += double (value) * value;
    return total;
}
void run (int fs, int scenario)
{
    std::printf ("CASE fs=%d scenario=%d\n", fs, scenario);
    auto whole = std::make_unique<fr::MultiSourceRoom>();
    auto staged = std::make_unique<fr::MultiSourceRoom>();
    whole->prepare (fs); staged->prepare (fs);
    fr::FdnConfig config; config.sampleRate = float (fs); config.rt60 = .8f;
    config.modulation = .3f; config.predelaySeconds = .008f;
    fr::IsmConfig geometry; geometry.sampleRate = float (fs); geometry.order = 2;
    geometry.lx = 6; geometry.ly = 4; geometry.lz = 3;
    geometry.lis = { 3, 3, 1.6f }; geometry.src = { 3, 1, 1.6f };
    geometry.rt60 = .8f; geometry.scatter = .3f;
    auto scene = fr::MultiSourceScene::defaultStereo (geometry.src);
    if (scenario >= 1)
    {
        scene.sources[2] = { 3, true, { 1, 1.4f, 1.2f }, .2f, .3f, -.7f };
        scene.sources[3] = { 4, true, { 5, 1.8f, 2.1f }, .3f, -.5f, .5f };
    }
    auto initial = fr::MultiSourceRoom::buildScene (geometry, scene);
    for (auto* room : { whole.get(), staged.get() })
    { room->setConfig (config); room->publish (*initial, config); }
    Audio a, b;
    bool identical = true;
    for (int block = 0; block < 128; ++block)
    {
        for (int i = 0; i < Audio::n; ++i)
        {
            const float t = float (block * Audio::n + i);
            a.left[size_t (i)] = b.left[size_t (i)] = .07f * std::sin (.073f * t);
            a.right[size_t (i)] = b.right[size_t (i)] = .05f * std::cos (.091f * t);
        }
        a.process (*whole); b.process (*staged); identical = identical && equal (a, b);
    }
    check (identical, "identical pre-reset history");
    std::unique_ptr<fr::MultiSourceRoom::BuiltScene> latest;
    uint32_t expectedGeneration = 1;
    if (scenario != 0)
    {
        scene.sources[0].position.x = 1.7f;
        if (scenario == 2) { scene.sources[2] = {}; scene.sources[3] = {}; }
        auto fading = fr::MultiSourceRoom::buildScene (geometry, scene);
        for (auto* room : { whole.get(), staged.get() }) room->publish (*fading, config);
        a.process (*whole); b.process (*staged);
        check (equal (a, b), "identical active geometry fade before reset");
        scene.sources[1].position.x = 4.7f; config.predelaySeconds = .043f;
        latest = fr::MultiSourceRoom::buildScene (geometry, scene);
        for (auto* room : { whole.get(), staged.get() })
        { room->setConfig (config, .7f); expectedGeneration = room->publish (*latest, config); }
        check (! whole->adoptPendingScene() && ! staged->adoptPendingScene(),
               "active source fade holds pending scene before reset");
    }

    allocations = 0; watch = true;
    whole->resetStereoOnly();
    staged->legacyRealTank().resetStereoOnly();
    staged->legacyImagTank().resetStereoOnly();
    // Between components the caller produces only its separate dry/muted
    // transition output. Neither room advances or adopts partly reset state.
    for (int index = 0; index < fr::MultiSourceRoom::kMaxSources; ++index)
        staged->resetSourceHistory (index);
    staged->resetSourceHistory (-1); staged->resetSourceHistory (fr::MultiSourceRoom::kMaxSources);
    staged->clearSourceTransitionHold();
    watch = false;
    check (allocations == 0, "one-shot and staged resets allocate nothing", allocations);
    if (scenario != 0)
    {
        check (whole->adoptPendingScene() && staged->adoptPendingScene(),
               "staged hold release retains and adopts pending scene");
        check (whole->audioMetadata().generation == expectedGeneration
               && staged->audioMetadata().generation == expectedGeneration,
               "staged reset preserves newest scene epoch", expectedGeneration);
    }
    a.left.fill (0); a.right.fill (0); b.left.fill (0); b.right.fill (0);
    double silence = 0, signal = 0; identical = true;
    watch = true;
    for (int block = 0; block < 128; ++block)
    {
        a.process (*whole); b.process (*staged);
        identical = identical && equal (a, b); silence += energy (b);
    }
    // Future audio exercises retained geometry, room queues, source handoff,
    // steering, routing and the shared feedback state after the partial steps.
    for (int block = 0; block < 256; ++block)
    {
        a.left.fill (0); a.right.fill (0); b.left.fill (0); b.right.fill (0);
        if (block == 0) { a.left[0] = b.left[0] = .2f; a.right[0] = b.right[0] = -.13f; }
        a.process (*whole); b.process (*staged);
        identical = identical && equal (a, b); signal += energy (b);
    }
    watch = false;
    check (silence == 0, "neither reset resurrects old source or tank history", silence);
    check (identical, "staged and one-shot future ER and late audio are byte-identical");
    check (std::isfinite (signal) && signal > 1.e-8, "equivalence includes nonzero finite future output", signal);
    check (allocations == 0, "staged reset, adoption and future audio allocate nothing", allocations);
}
}
int main()
{
    std::setvbuf (stdout, nullptr, _IOLBF, 0);
    for (int fs : { 44100, 48000, 96000 }) for (int scenario = 0; scenario < 3; ++scenario) run (fs, scenario);
    std::printf ("failures=%d\n", failures); return failures ? 1 : 0;
}
