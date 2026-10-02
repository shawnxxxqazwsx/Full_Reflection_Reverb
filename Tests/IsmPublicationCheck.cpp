// Standalone regression for ISM publication. No JUCE or test framework required.
// Run this same source against the pre-fix engine with -fsanitize=thread to
// reproduce its metadata, pending-table, primed-state and bank-ownership races.
#include "ImageSourceEngine.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <thread>

namespace {
thread_local bool countRealtimeAllocations = false;
std::atomic<int> realtimeAllocations { 0 };
int failures = 0;
void expect (bool ok, const char* message)
{
    if (! ok) { std::fprintf (stderr, "FAIL: %s\n", message); ++failures; }
}
fr::IsmBuildResult snapshot (int tag, int count = 1)
{
    fr::IsmBuildResult b;
    b.count = count;
    b.lateHandoffSeconds = 0.04f + tag * 0.0001f;
    b.lateHandoffGain = tag * 0.001f;
    b.handoffBandEnergy = tag * 0.002f;
    b.injectScale = 0.1f + tag * 0.0001f;
    b.lastOrderEnergy = tag * 0.003f;
    b.scatteredEnergy = tag * 0.004f;
    b.injectEnergy = tag * 0.005f;
    b.fadeSeconds = 0.018f + tag * 0.00001f;
    b.takeoverSeconds = 0.012f + tag * 0.00001f;
    for (int i = 0; i < count; ++i)
    {
        auto& t = b.taps[(size_t) i];
        t.delayIntL = t.delayIntR = 1;
        t.hL[1] = t.hR[1] = 1.0f;
        t.gainL = t.gainR = (float) tag / (128.0f * (float) count);
        t.delaySeconds = (float) tag * 0.001f + (float) i * 0.000001f;
        t.diffGainL = t.diffGainR = t.gainL * 0.1f;
        t.lateGainL = t.lateGainR = t.gainL * 0.2f;
        t.spkIndex[0] = 0;
        t.spkIndex[1] = 1;
        t.spkGain[0] = t.spkGain[1] = t.gainL;
    }
    return b;
}
double stamp (const fr::IsmBuildResult& b)
{
    double s = (double) b.count * 1.0e6;
    for (int i = 0; i < std::min (b.count, 64); ++i)
    {
        const auto& t = b.taps[(size_t) i];
        s += (double) t.delaySeconds * 1.0e3;
        s += (double) t.gainL + (double) t.gainR;
    }
    return s;
}
struct Audio
{
    std::array<float, 1024> in {}, l {}, r {}, dl {}, dr {}, ll {}, lr {}, listenL {}, listenR {};
    std::array<float*, 2> out { l.data(), r.data() };
    std::array<float*, 2> spec { listenL.data(), listenR.data() };
    Audio() { in.fill (1.0f); }
    void render (fr::ImageSourceEngine& e, int n, bool speakers = false)
    {
        countRealtimeAllocations = true;
        if (speakers)
        {
            e.processSpeakers (in.data(), out.data(), 2, dl.data(), ll.data(), n, dr.data(), spec.data());
            // The optional speaker specOut is the coherent (unscattered) bus,
            // matching the stereo process outputs used by the analytic oracle.
            std::copy_n (listenL.data(), n, l.data());
            std::copy_n (listenR.data(), n, r.data());
        }
        else
            e.process (in.data(), l.data(), r.data(), dl.data(), dr.data(), ll.data(), lr.data(),
                       n, listenL.data(), listenR.data());
        countRealtimeAllocations = false;
    }
};
void deterministic (bool speakers)
{
    auto e = std::make_unique<fr::ImageSourceEngine>();
    e->prepare (48000.0, 0.25f);
    Audio io;
    const auto a = snapshot (16), b = snapshot (32), latest = snapshot (63, 67);
    e->publish (a);
    io.render (*e, 32, speakers);
    expect (std::abs (io.l[1] - 0.125f) < 1.0e-7f, "initial publication starts at full gain");
    const double aStamp = e->debugHeardBankStamp();
    for (int tag = 17; tag <= 32; ++tag) e->publish (snapshot (tag));
    expect (e->debugHeardBankStamp() == aStamp, "publisher leaves current bank unchanged between blocks");
    io.render (*e, 32, speakers);
    expect (e->debugHeardBankStamp() == stamp (b), "mailbox adopts newest complete geometry");
    // Publish repeatedly while both current/fading banks are held. Every sample
    // of the in-flight fade must still use the original two immutable tables.
    for (int tag = 33; tag < 63; ++tag) e->publish (snapshot (tag, 67));
    e->publish (latest);
    expect (e->publishedHandoffSeconds() == latest.lateHandoffSeconds,
            "metadata immediately reflects the latest publication");
    int pos = 32;
    float maxError = 0.0f;
    while (pos < 960)
    {
        const int n = std::min (17, 960 - pos);
        io.render (*e, n, speakers);
        for (int i = 0; i < n; ++i)
        {
            const float phase = (float) (pos + i) / 960.0f * 1.5707963f;
            const float wanted = std::cos (phase) * 0.125f + std::sin (phase) * 0.25f;
            maxError = std::max (maxError, std::abs (io.l[(size_t) i] - wanted));
        }
        pos += n;
    }
    expect (maxError < 2.0e-7f, "rapid publications preserve the full in-flight fade");
    // No new publication is needed to make the last retained update audible.
    for (int n = 0; n < 4; ++n) io.render (*e, 1024, speakers);
    expect (e->debugHeardBankStamp() == stamp (latest), "latest update eventually becomes the audible bank");
    expect (std::abs (io.l[1023] - 63.0f / 128.0f) < 2.0e-6f, "final output uses all taps of latest snapshot");
    e->reset();
    io.render (*e, 32, speakers);
    expect (e->debugHeardBankStamp() == stamp (latest), "reset preserves prepared geometry");
    expect (std::abs (io.l[31] - 63.0f / 128.0f) < 2.0e-6f, "reset clears history without losing geometry");
    // Repeat the stopped-audio/coalescing/fade cycle enough times to exercise
    // every bank returning from both mailbox replacement and fade retirement.
    for (int cycle = 0; cycle < 128; ++cycle)
    {
        for (int tag = 1; tag <= 7; ++tag) e->publish (snapshot (tag + cycle % 31, 8));
        const auto final = snapshot (64 + cycle % 32, 8);
        e->publish (final);
        for (int n = 0; n < 3; ++n) io.render (*e, 1024, speakers);
        expect (e->debugHeardBankStamp() == stamp (final), "bank ownership survives repeated reuse");
    }
    e->publish (snapshot (31, fr::IsmBuildResult::kMaxTaps));
    for (int n = 0; n < 3; ++n) io.render (*e, 1024, speakers);
    expect (std::abs (io.l[1023] - 31.0f / 128.0f) < 3.0e-6f, "maximum-size bank is complete");
    e->publish (snapshot (0, 0));
    for (int n = 0; n < 3; ++n) io.render (*e, 1024, speakers);
    expect (std::abs (io.l[1023]) < 1.0e-7f, "empty bank retires all previous taps");
    std::printf ("deterministic %s: max fade error %.9g\n", speakers ? "speakers" : "stereo", maxError);
}
void concurrent (bool speakers)
{
    auto e = std::make_unique<fr::ImageSourceEngine>();
    e->prepare (48000.0, 0.25f);
    // Start the audio consumer before ANY publication to exercise first-prime
    // ownership as well as steady-state metadata and full-table publication.
    const auto a = snapshot (17, 67), b = snapshot (61, 127), final = snapshot (99, 191);
    std::atomic<bool> go { false }, finished { false };
    std::atomic<int> publications { 0 };
    std::thread writer ([&]
    {
        while (! go.load (std::memory_order_acquire)) std::this_thread::yield();
        for (int i = 0; i < 6000; ++i)
        {
            e->publish ((i & 1) ? a : b);
            publications.store (i + 1, std::memory_order_release);
            if ((i & 7) == 0) std::this_thread::yield();
        }
        e->publish (final);
        finished.store (true, std::memory_order_release);
    });
    Audio io;
    go.store (true, std::memory_order_release);
    int blocks = 0;
    bool finite = true, validStamp = true;
#ifndef FRR_ISM_PUBLICATION_BASELINE
    bool coherent = true;
    fr::ImageSourceEngine::PublishedMetadata cached;
    auto matches = [] (const fr::ImageSourceEngine::PublishedMetadata& m, const fr::IsmBuildResult& b)
    {
        return m.count == b.count && m.lateHandoffSeconds == b.lateHandoffSeconds
            && m.lateHandoffGain == b.lateHandoffGain && m.handoffBandEnergy == b.handoffBandEnergy
            && m.injectScale == b.injectScale && m.lastOrderEnergy == b.lastOrderEnergy
            && m.scatteredEnergy == b.scatteredEnergy && m.injectEnergy == b.injectEnergy
            && m.fadeSeconds == b.fadeSeconds && m.takeoverSeconds == b.takeoverSeconds;
    };
    const fr::IsmBuildResult empty;
#endif
    while (! finished.load (std::memory_order_acquire) || blocks < 1024)
    {
        io.render (*e, 17 + blocks % 48, speakers);
        for (int i = 0; i < 17 + blocks % 48; ++i)
            finite = finite && std::isfinite (io.l[(size_t) i]) && std::isfinite (io.r[(size_t) i])
                     && std::abs (io.l[(size_t) i]) < 2.0f;
        // This hook used to read plain fields through an unpinned bank index.
        const double heard = e->debugHeardBankStamp();
        validStamp = validStamp && (heard == 0.0 || heard == stamp (a)
                                    || heard == stamp (b) || heard == stamp (final));
#ifndef FRR_ISM_PUBLICATION_BASELINE
        (void) e->readPublishedMetadata (cached);
        coherent = coherent && (matches (cached, empty) || matches (cached, a)
                                  || matches (cached, b) || matches (cached, final));
#endif
        const float meta[] = { e->publishedHandoffSeconds(), e->publishedHandoffGain(),
            e->publishedHandoffBandEnergy(), e->publishedInjectScale(), e->publishedLastOrderEnergy(),
            e->publishedScatteredEnergy(), e->publishedInjectEnergy(), e->publishedFadeSeconds(),
            e->publishedTakeoverSeconds() };
        for (float v : meta) finite = finite && std::isfinite (v);
        const int count = e->activeTapCount();
        finite = finite && (count == 0 || count == a.count || count == b.count || count == final.count);
        ++blocks;
    }
    writer.join();
    for (int n = 0; n < 4; ++n) io.render (*e, 1024, speakers);
    expect (finite, "concurrent render and metadata stay finite/in bounds");
    expect (validStamp, "every adopted snapshot is a complete published table");
#ifndef FRR_ISM_PUBLICATION_BASELINE
    expect (coherent, "multi-field metadata snapshot never mixes publications");
#endif
    expect (e->debugHeardBankStamp() == stamp (final), "last concurrent publication is eventually adopted");
    expect (std::abs (io.l[1023] - 99.0f / 128.0f) < 3.0e-6f, "last concurrent publication renders correctly");
    std::printf ("concurrent %s: %d publications, %d blocks\n", speakers ? "speakers" : "stereo",
                 publications.load(), blocks);
}
} // namespace

void* operator new (std::size_t size)
{
    if (countRealtimeAllocations) realtimeAllocations.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (size == 0 ? 1 : size)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size) { return ::operator new (size); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

int main()
{
    deterministic (false);
    deterministic (true);
    concurrent (false);
    concurrent (true);
    expect (realtimeAllocations.load() == 0, "audio publication/adoption allocates no memory");
    std::printf ("ISM publication: %d failures, %d realtime allocations\n", failures, realtimeAllocations.load());
    return failures == 0 ? 0 : 1;
}
