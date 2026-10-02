#include "ImageSourceEngine.h"
#include "MultiSourceRoom.h"
#include <pthread.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <vector>

namespace {
struct Context { std::vector<float> values; bool ok = true; };
void collect (Context& context)
{
    for (int plan = 0; plan < fr::kNumPlanShapes; ++plan)
        for (int order : { 1, 5 })
        {
            fr::IsmConfig cfg;
            cfg.planShape = static_cast<fr::PlanShape> (plan);
            cfg.order = order;
            cfg.sampleRate = order == 1 ? 44100.f : 96000.f;
            cfg.src = { 3.f, 1.f, 1.6f }; cfg.lis = { 3.f, 3.f, 1.6f };
            const auto taps = fr::ImageSourceEngine::buildTapsOnHeap (cfg);
            context.ok = context.ok && taps->count > 0 && std::isfinite (taps->energy);
            context.values.push_back (taps->energy);
            context.values.push_back (taps->lateHandoffGain);
            auto scene = fr::MultiSourceScene::defaultStereo (cfg.src, 1.f);
            scene.sources[2] = { 3, true, { 1.f, 2.f, 1.f }, .25f, .3f, .7f };
            scene.sources[3] = { 4, true, { 4.f, 2.f, 2.f }, .25f, .7f, .3f };
            const auto built = fr::MultiSourceRoom::buildScene (cfg, scene);
            context.ok = context.ok && built->activeSources == 4;
            for (const auto& source : built->source)
            {
                context.values.push_back (source.taps.energy);
                context.values.push_back (source.taps.lateHandoffGain);
                for (int i = 0; i < source.taps.count; ++i)
                {
                    const auto& tap = source.taps.taps[static_cast<size_t> (i)];
                    context.values.insert (context.values.end(),
                        { tap.delaySeconds, tap.gainL, tap.gainR, tap.diffGainL, tap.diffGainR });
                }
            }
        }
}
void* run (void* p) noexcept
{
    auto& context = *static_cast<Context*> (p);
    try { collect (context); } catch (const std::exception&) { context.ok = false; }
    return nullptr;
}
}
int main()
{
    // Half the observed Mac std::thread default. No larger-stack workaround.
    constexpr size_t stackBytes = 256 * 1024;
    Context reference, small;
    collect (reference);
    pthread_attr_t attributes;
    if (pthread_attr_init (&attributes) != 0) return 2;
    if (pthread_attr_setstacksize (&attributes, stackBytes) != 0) return 2;
    pthread_t thread;
    const int started = pthread_create (&thread, &attributes, run, &small);
    pthread_attr_destroy (&attributes);
    if (started != 0 || pthread_join (thread, nullptr) != 0) return 2;
    const bool equal = reference.values.size() == small.values.size()
        && std::memcmp (reference.values.data(), small.values.data(),
                        reference.values.size() * sizeof (float)) == 0;
    const bool ok = reference.ok && small.ok && equal;
    std::printf ("%s %zu-byte worker: eight plans, orders 1/5, 44.1/96 kHz, four sources; %zu floats match exactly\n",
                 ok ? "PASS" : "FAIL", stackBytes, reference.values.size());
    return ok ? 0 : 1;
}
