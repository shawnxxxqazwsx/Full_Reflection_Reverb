// Headless regression for the processor's paired stereo ISM publication protocol.
// The two branches receive identical inputs so every coherent, listening, diffuse
// and late bus must match bit for bit. This does not claim ISM/FDN epoch identity:
// their independent transition lifetimes are outside this focused ISM check.
#include "ImageSourceEngine.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>

namespace {
int failures = 0;
constexpr int kMaxBlock = 2048;
constexpr int kBuses = 8;

void expect (bool ok, const char* message)
{
    if (! ok) { std::fprintf (stderr, "FAIL: %s\n", message); ++failures; }
}

fr::IsmBuildResult snapshot (int tag, int count, float sampleRate)
{
    fr::IsmBuildResult bank;
    bank.count = count;
    for (int i = 0; i < count; ++i)
    {
        auto& tap = bank.taps[(size_t) i];
        const float delay = 2.125f + float ((i * 13 + tag * 7) % 97);
        fr::packLagrange3 (delay, tap.delayIntL, tap.hL);
        fr::packLagrange3 (delay + 0.375f, tap.delayIntR, tap.hR);
        tap.delaySeconds = delay / sampleRate;
        tap.gainL = (0.25f + float (tag % 19) * 0.02f) / float (count);
        tap.gainR = tap.gainL * 0.875f;
        tap.diffGainL = tap.gainL * 0.21f;
        tap.diffGainR = tap.gainR * 0.31f;
        tap.lateGainL = tap.gainL * 0.12f;
        tap.lateGainR = tap.gainR * 0.17f;
        const auto air = fr::airFilterFromDistance (1.0f + float ((i + tag) % 29),
                                                   sampleRate, 0.0012f);
        tap.airPoleL = tap.airPoleR = air.pole;
        tap.airShelfL = tap.airShelfR = air.shelf;
        tap.order = 1 + i % 5;
    }
    return bank;
}

double stamp (const fr::IsmBuildResult& bank)
{
    double value = double (bank.count) * 1.0e6;
    for (int i = 0; i < std::min (bank.count, 64); ++i)
    {
        const auto& tap = bank.taps[(size_t) i];
        value += double (tap.delaySeconds) * 1.0e3;
        value += double (tap.gainL) + double (tap.gainR);
    }
    return value;
}

// Mirrors rebuildEarly()/adoptStereoGeometry(): only the producer may wait;
// the audio consumer tries the gate once and processes with adoption disabled.
// Using the public engine API keeps this test independent of JUCE and the UI.
struct Pair
{
    std::unique_ptr<fr::ImageSourceEngine> main { std::make_unique<fr::ImageSourceEngine>() };
    std::unique_ptr<fr::ImageSourceEngine> side { std::make_unique<fr::ImageSourceEngine>() };
    std::atomic_flag gate = ATOMIC_FLAG_INIT;

    explicit Pair (double sampleRate)
    {
        main->prepare (sampleRate, 0.25f);
        side->prepare (sampleRate, 0.25f);
    }

    void lockProducer()
    {
        while (gate.test_and_set (std::memory_order_acquire))
            std::this_thread::yield();
    }

    void unlockProducer() { gate.clear (std::memory_order_release); }

    void publish (const fr::IsmBuildResult& bank, bool yieldBetweenBranches = false)
    {
        lockProducer();
        main->publish (bank);
        if (yieldBetweenBranches) std::this_thread::yield();
        side->publish (bank);
        unlockProducer();
    }

    bool tryAdopt()
    {
        if (gate.test_and_set (std::memory_order_acquire)) return false;
        main->adoptPendingGeometry();
        side->adoptPendingGeometry();
        gate.clear (std::memory_order_release);
        return true;
    }
};

using Buses = std::array<std::array<float, kMaxBlock>, kBuses>;
struct Audio
{
    std::array<float, kMaxBlock> input {};
    Buses main {}, side {};
    uint32_t random = 0x941719u;
    int blocks = 0, unequalBlocks = 0, unequalStamps = 0;
    bool finite = true;
    float maxDifference = 0.0f;
    double energy = 0.0;

    void fill (int count)
    {
        for (int i = 0; i < count; ++i)
        {
            random = 1664525u * random + 1013904223u;
            input[(size_t) i] = 0.1f + (float (random >> 8) / 16777216.0f - 0.5f) * 0.25f;
        }
    }

    void render (fr::ImageSourceEngine& engine, Buses& buses, int count)
    {
        engine.process (input.data(), buses[0].data(), buses[1].data(),
                        buses[2].data(), buses[3].data(), buses[4].data(), buses[5].data(),
                        count, buses[6].data(), buses[7].data(), false);
    }

    void compare (const Pair& pair, int count)
    {
        bool identical = true;
        for (int bus = 0; bus < kBuses; ++bus)
        {
            identical = identical && std::memcmp (main[(size_t) bus].data(), side[(size_t) bus].data(),
                                                   size_t (count) * sizeof (float)) == 0;
            for (int i = 0; i < count; ++i)
            {
                const float a = main[(size_t) bus][(size_t) i];
                const float b = side[(size_t) bus][(size_t) i];
                finite = finite && std::isfinite (a) && std::isfinite (b)
                         && std::abs (a) < 4.0f && std::abs (b) < 4.0f;
                maxDifference = std::max (maxDifference, std::abs (a - b));
                energy += double (a) * double (a);
            }
        }
        ++blocks;
        if (! identical) ++unequalBlocks;
        if (pair.main->debugHeardBankStamp() != pair.side->debugHeardBankStamp()) ++unequalStamps;
    }

    void renderPair (Pair& pair, int count)
    {
        fill (count);
        render (*pair.main, main, count);
        render (*pair.side, side, count);
        compare (pair, count);
    }

    void verify (const char* label) const
    {
        expect (unequalBlocks == 0, "paired ISM buses must remain bit-identical");
        expect (unequalStamps == 0, "paired branches must retain identical adopted banks");
        expect (finite, "paired ISM buses must remain finite and bounded");
        expect (energy > 0.001, "paired comparison must exercise non-silent audio");
        std::printf ("%s: %d blocks, %d unequal audio blocks, %d unequal stamps, max error %.9g\n",
                     label, blocks, unequalBlocks, unequalStamps, maxDifference);
    }
};

void deterministic (float sampleRate)
{
    Pair pair (sampleRate);
    Audio audio;
    const auto a = snapshot (1, 7, sampleRate), b = snapshot (2, 31, sampleRate);
    const auto c = snapshot (3, 67, sampleRate), d = snapshot (4, 127, sampleRate);
    const int fadeLength = int (std::lround (0.020 * double (sampleRate)));
    pair.publish (a);
    expect (pair.tryAdopt(), "uncontended initial paired adoption succeeds");
    audio.renderPair (pair, 256);

    // Force the consumer to arrive while only the first branch is published.
    // This is deliberately synchronous: a spinning consumer would deadlock,
    // whereas the production try-once protocol returns immediately.
    pair.lockProducer();
    pair.main->publish (b);
    expect (! pair.tryAdopt(), "audio skips a partial publication without waiting");
    audio.renderPair (pair, 19);
    expect (pair.main->debugHeardBankStamp() == stamp (a)
            && pair.side->debugHeardBankStamp() == stamp (a),
            "a contended callback keeps the preceding geometry in both branches");
    pair.side->publish (b);
    pair.unlockProducer();
    expect (pair.tryAdopt(), "complete paired publication is adopted together");
    audio.renderPair (pair, fadeLength - 1);

    // C is pending when main completes A->B. D is then published between the
    // two branch process calls. Before the fix, fade completion adopted C in
    // main and D in side even though both process calls passed false.
    pair.publish (c);
    expect (pair.tryAdopt(), "an in-flight fade may defer a paired adoption");
    audio.fill (1);
    audio.render (*pair.main, audio.main, 1);
    expect (pair.main->debugHeardBankStamp() == stamp (b),
            "process(false) must not adopt a queued bank at main fade completion");
    pair.publish (d);
    audio.render (*pair.side, audio.side, 1);
    expect (pair.side->debugHeardBankStamp() == stamp (b),
            "process(false) must not adopt a queued bank at side fade completion");
    audio.compare (pair, 1);
    expect (pair.tryAdopt(), "next callback adopts the latest pair after fade completion");
    expect (pair.main->debugHeardBankStamp() == stamp (d)
            && pair.side->debugHeardBankStamp() == stamp (d),
            "rapid publications coalesce to the same newest bank in both branches");
    audio.renderPair (pair, 257);

    // Keep replacing the mailbox between branch process calls, including
    // callbacks which cross fade completion, using irregular block sizes.
    constexpr std::array<int, 7> blocks { 1, 17, 64, 257, 511, 3, 128 };
    for (int cycle = 0; cycle < 84; ++cycle)
    {
        (void) pair.tryAdopt();
        const int count = blocks[(size_t) cycle % blocks.size()];
        audio.fill (count);
        audio.render (*pair.main, audio.main, count);
        pair.publish ((cycle & 1) ? a : c);
        pair.publish ((cycle % 3) ? b : d);
        audio.render (*pair.side, audio.side, count);
        audio.compare (pair, count);
    }
    pair.publish (d);
    for (int i = 0; i < 4; ++i)
    {
        (void) pair.tryAdopt();
        audio.renderPair (pair, kMaxBlock);
    }
    expect (pair.main->debugHeardBankStamp() == stamp (d)
            && pair.side->debugHeardBankStamp() == stamp (d),
            "both branches eventually settle on the final publication");
    char label[64];
    std::snprintf (label, sizeof (label), "deterministic %.0f Hz", sampleRate);
    audio.verify (label);
}

void concurrent()
{
    constexpr float sampleRate = 48000.0f;
    constexpr int publicationCount = 6000;
    Pair pair (sampleRate);
    Audio audio;
    const auto a = snapshot (11, 7, sampleRate), b = snapshot (23, 67, sampleRate);
    const auto final = snapshot (37, 191, sampleRate);
    std::atomic<bool> go { false }, finished { false };
    std::atomic<int> publications { 0 }, renderedBlocks { 0 };
    std::thread producer ([&]
    {
        while (! go.load (std::memory_order_acquire)) std::this_thread::yield();
        for (int i = 0; i < publicationCount; ++i)
        {
            pair.publish (((i + i / 16) & 1) ? a : b, true);
            publications.store (i + 1, std::memory_order_release);
            // Regular gaps guarantee the consumer gets adoption opportunities
            // throughout the stress, rather than only after the writer exits.
            // This synchronization belongs to the test producer, never audio.
            if ((i & 15) == 15)
            {
                const int before = renderedBlocks.load (std::memory_order_acquire);
                while (renderedBlocks.load (std::memory_order_acquire) < before + 3)
                    std::this_thread::yield();
            }
        }
        pair.publish (final, true);
        finished.store (true, std::memory_order_release);
    });

    // Begin before the first publication to cover priming and publication
    // during render as well as bank reuse. No assertion relies on scheduling.
    int skipped = 0, changedBanks = 0;
    go.store (true, std::memory_order_release);
    while (! finished.load (std::memory_order_acquire) || audio.blocks < 1024)
    {
        const double before = pair.main->debugHeardBankStamp();
        if (! pair.tryAdopt()) ++skipped;
        if (pair.main->debugHeardBankStamp() != before) ++changedBanks;
        const int count = 1 + (audio.blocks * 47) % 257;
        audio.fill (count);
        audio.render (*pair.main, audio.main, count);
        std::this_thread::yield();
        audio.render (*pair.side, audio.side, count);
        audio.compare (pair, count);
        renderedBlocks.store (audio.blocks, std::memory_order_release);
    }
    producer.join();
    for (int i = 0; i < 4; ++i)
    {
        (void) pair.tryAdopt();
        audio.renderPair (pair, kMaxBlock);
    }
    expect (publications.load() == publicationCount, "stress producer completes every publication");
    expect (pair.main->debugHeardBankStamp() == stamp (final)
            && pair.side->debugHeardBankStamp() == stamp (final),
            "last concurrent publication is eventually adopted in both branches");
    audio.verify ("concurrent paired publication");
    std::printf ("producer: %d paired updates plus final, consumer: %d contended callbacks skipped, %d bank changes\n",
                 publications.load(), skipped, changedBanks);
}
} // namespace

int main (int argc, char** argv)
{
    const bool deterministicOnly = argc == 2 && std::strcmp (argv[1], "--deterministic-only") == 0;
    if (argc > 1 && ! deterministicOnly)
    {
        std::fprintf (stderr, "Usage: PairedGeometryCheck [--deterministic-only]\n");
        return 2;
    }
    for (float sampleRate : { 44100.0f, 48000.0f, 96000.0f }) deterministic (sampleRate);
    if (! deterministicOnly) concurrent();
    std::printf ("Paired ISM geometry: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
