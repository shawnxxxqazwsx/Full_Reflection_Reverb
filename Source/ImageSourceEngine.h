#pragma once

#include "DspCommon.h"
#include "PlanTypes.h"
#include "SpeakerLayout.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace fr {

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

/** Shoe-box faces: X=0 Left, X=Lx Right, Y=0 Front, Y=Ly Back, Z=0 Floor, Z=Lz Ceiling. */
enum class WallFace : int
{
    Left = 0,
    Right,
    Front,
    Back,
    Floor,
    Ceiling,
    Count
};

struct IsmConfig
{
    float lx = 6.0f;
    float ly = 4.0f;
    float lz = 3.0f;
    Vec3  src { 2.0f, 1.5f, 1.6f };
    Vec3  lis { 4.5f, 2.8f, 1.6f };
    int   order = 3;
    float beta = 0.98f; // global fallback; copied onto all faces unless perWallExplicit
    std::array<float, (int) WallFace::Count> wallBeta {{ 0.98f, 0.98f, 0.98f, 0.98f, 0.98f, 0.98f }};
    bool  perWallExplicit = false;
    bool  randomize = true;
    uint32_t seed = 0xA341B0u;
    float earSeparation = 0.175f;
    float speedOfSound = kSpeedOfSound;
    float airAbsorption = 0.0012f;
    float rt60 = 2.5f; // used only for EDR handoff gain
    float sampleRate = 48000.0f;
    bool  includeDirect = false;
    bool  applyMakeup = true; // plugin level; tests can disable for Habets gain check
    ImmersiveLayout immersive = ImmersiveLayout::stereo; // stereo process ignores this
    PlanShape planShape = PlanShape::shoeBox; // shoeBox/corridor exact; others piecewise walls
    CeilingType ceilingType = CeilingType::flat; // flat = exact Z lattice; vaults stretch + scatter
    float ceilingFocus = 0.0f; // 0 none … 1 full type focus (ER only; dome > barrel)
    float ceilingAim = 0.40f;  // 0 lateral/Barron … 1 overhead; does not feed FDN
    float scatter = 0.0f;      // s(f) 0 = all specular (Habets); HF scatters more
    std::array<int, (int) WallFace::Count> faceMaterial {{ 0, 0, 0, 0, 0, 0 }}; // FaceMaterial
    bool legacyPlanWarp = false; // tests only: a2622b2 XY scale instead of C1 walls
};

struct IsmTap
{
    int   delayIntL = 1;
    int   delayIntR = 1;
    float hL[4] {};
    float hR[4] {};
    float delaySeconds = 0.0f; // mean L/R, for tests / handoff
    float gainL = 0.0f;      // ER specular (D3 faded). Energy (1−s)·E
    float gainR = 0.0f;
    float diffGainL = 0.0f;  // s·E → allpass smear → FDN
    float diffGainR = 0.0f;
    float lateGainL = 0.0f;  // last-order remaining spec → FDN (no smear)
    float lateGainR = 0.0f;
    float airPoleL = 0.0f; // 0 = bypass (unity DC)
    float airPoleR = 0.0f;
    AirShelfCoeffs airShelfL {}; // identity until a path needs the HF shelf
    AirShelfCoeffs airShelfR {};
    int   order = 0;
    float betaProd = 1.0f; // Habets per-wall product, for tests
    float dirX = 0.0f;     // listener → image, room axes (stereo unused)
    float dirY = 1.0f;
    float dirZ = 0.0f;
    uint8_t spkIndex[kMaxHoaChannels] {};
    float   spkGain[kMaxHoaChannels] {};
};

struct IsmBuildResult
{
    static constexpr int kMaxTaps = 2048;

    std::array<IsmTap, kMaxTaps> taps {};
    int   count = 0;
    float maxDelaySeconds = 0.0f;
    float energy = 0.0f;
    float lateHandoffSeconds = 0.0f; // fade0, FDN target onset (50–80 ms window)
    float takeoverSeconds = 0.020f;  // ER time when specular energy has fallen; late bridge may start
    float lateHandoffGain = 0.0f;
    float handoffBandEnergy = 0.0f; // pre-fade ISM energy in the crossover window
    float fadeSeconds = 0.018f;     // D3 18–28 ms equal-power cosine
    float lastOrderEnergy = 0.0f;   // pre-fade pressure² of order==N taps
    float scatteredEnergy = 0.0f;   // s(f) energy stripped from specular
    float injectEnergy = 0.0f;      // lastOrder*kLastOrderLeak + scattered
    float injectScale = kEarlyFdnInject; // snapshot send (scatter boost; inject=1)
    int   lastOrderCount = 0;
    int   hoaOrder = 0;             // 0 stereo-isolated; 1–3 follows host
    bool  usedPolygonal = false;
    bool  clampedToPlan = false;
    int   polyInvalidDropped = 0;
    int   polyOccludedDropped = 0;
    int   polySearchVisited = 0;
    int   polyBeamPruned = 0;
    int   polyDeepestOrder = 0;
    bool  polySearchTruncated = false;
    // C / SEE-Barron ER metadata (geometry commit). Hidden from the official editor.
    float firstCeilingDelay = 0.0f;   // first |dirZ|>0.45 tap; 0 if none
    float meanElevation = 0.0f;       // energy-weighted |dirZ|
    float meanLateralBias = 0.0f;     // energy-weighted |dirX|
    float earlyOverheadRatio = 0.0f;  // overhead / total early
    float seeOmegaEff = 0.0f;         // overhead share in the first 15 ms (Ωeff proxy)
};

/** Allen–Berkley image source engine (early reflections only).
    Shoe-box / corridor stay on the exact lattice. Fan / ellipse / horseshoe
    use piecewise-linear wall images in XY + shoe-box floor/ceiling (approx). */
class ImageSourceEngine
{
public:
    static IsmBuildResult buildTaps (const IsmConfig& cfg);
    /** Control/offline thread only. The large result is owned on the heap,
        avoiding a by-value return temporary on small native worker stacks. */
    static std::unique_ptr<IsmBuildResult> buildTapsOnHeap (const IsmConfig& cfg);

    /** prepare/reset require the publisher and audio thread to be stopped. */
    void prepare (double sampleRate, float maxDelaySeconds);
    void reset() noexcept;
    /** One producer may publish concurrently with one audio consumer. The latest
        unconsumed update replaces older updates; adoption never interrupts a fade. */
    void publish (const IsmBuildResult& built) noexcept;
    void process (const float* in, float* outL, float* outR, int numSamples) noexcept;
    /** Specular ER plus optional D′ buses (diff → smear, late = last-order spec).
        Null buses are skipped. Stereo process() is the isolated nOut==2 path.
        `outL`/`outR` stay the coherent image (FDN inject). When `listenL` /
        `listenR` are set they receive the same image with per-tap HF scatter,
        which is the reflection the wet bus plays. */
    void process (const float* in, float* outL, float* outR,
                  float* diffL, float* diffR, float* lateL, float* lateR,
                  int numSamples,
                  float* listenL = nullptr, float* listenR = nullptr,
                  bool adoptGeometry = true) noexcept;
    /** Audio-thread-only paired publication hook. The caller excludes the
        producer while adopting both engines; no tap table is copied here. */
    void adoptPendingGeometry() noexcept { adoptPosted(); }
    /** Immersive speaker bed or HOA (ACN/SN3D, up to 3rd order) baked into the taps.
        Does not replace stereo process(). */
    void processSpeakers (const float* in, float* const* out, int nCh, int numSamples) noexcept;
    /** `erMono`, when non-null, receives the pre-pan specular sum
        0.5·(xL·gL + xR·gR) — the same ER term stereo injects. Speaker
        outputs stay amplitude-panned. Null skips that bus.
        When `specOut` is set, `out` is the HF-scattered listening field and
        `specOut` is the coherent field the tank injects. A null `specOut`
        leaves `out` specular, which is what the tests render. */
    void processSpeakers (const float* in, float* const* out, int nCh,
                          float* diffMono, float* lateMono, int numSamples,
                          float* erMono = nullptr,
                          float* const* specOut = nullptr) noexcept;

    struct PublishedMetadata
    {
        int count = 0;
        float lateHandoffSeconds = 0.0f;
        float lateHandoffGain = 0.0f;
        float handoffBandEnergy = 0.0f;
        float injectScale = kEarlyFdnInject;
        float lastOrderEnergy = 0.0f;
        float scatteredEnergy = 0.0f;
        float injectEnergy = 0.0f;
        float fadeSeconds = 0.018f;
        float takeoverSeconds = 0.020f;
    };
    /** Bounded coherent snapshot. On contention returns false and leaves the
        caller's previous snapshot untouched; every shared payload is atomic. */
    [[nodiscard]] bool readPublishedMetadata (PublishedMetadata& result) const noexcept;

    [[nodiscard]] int activeTapCount() const noexcept;
    [[nodiscard]] float publishedHandoffSeconds() const noexcept;
    [[nodiscard]] float publishedHandoffGain() const noexcept;
    [[nodiscard]] float publishedHandoffBandEnergy() const noexcept;
    [[nodiscard]] float publishedInjectScale() const noexcept;
    [[nodiscard]] float publishedLastOrderEnergy() const noexcept;
    [[nodiscard]] float publishedScatteredEnergy() const noexcept;
    [[nodiscard]] float publishedInjectEnergy() const noexcept;
    [[nodiscard]] float publishedFadeSeconds() const noexcept;
    [[nodiscard]] float publishedTakeoverSeconds() const noexcept;

    /** Compatibility test hook: publication always leaves audio-owned banks
        untouched, including when the audio thread is paused between blocks. */
    void debugSetAudioBusy (bool busy) noexcept;
    /** Atomic stamp of the most recently adopted bank (safe on any thread). */
    [[nodiscard]] double debugHeardBankStamp() const noexcept;

private:
    // At most two audio-owned banks (current/fading), one posted bank, and
    // one producer-owned bank. No tap table is ever copied by the audio thread.
    static constexpr int kBanks = 4;
    static_assert (std::atomic<int>::is_always_lock_free
                   && std::atomic<bool>::is_always_lock_free
                   && std::atomic<float>::is_always_lock_free
                   && std::atomic<double>::is_always_lock_free,
                   "ISM publication requires lock-free scalar atomics");

    // Each public meter accessor returns one atomic value. Separate accessor
    // calls are not a transaction and can straddle a publication.
    struct CommitMeta
    {
        std::atomic<int> count { 0 };
        std::atomic<float> lateHandoffSeconds { 0.0f };
        std::atomic<float> lateHandoffGain { 0.0f };
        std::atomic<float> handoffBandEnergy { 0.0f };
        std::atomic<float> injectScale { kEarlyFdnInject };
        std::atomic<float> lastOrderEnergy { 0.0f };
        std::atomic<float> scatteredEnergy { 0.0f };
        std::atomic<float> injectEnergy { 0.0f };
        std::atomic<float> fadeSeconds { 0.018f };
        std::atomic<float> takeoverSeconds { 0.020f };
    };

    void publishMeta (const IsmBuildResult& built) noexcept;
    template <typename T>
    T readMeta (std::atomic<T> CommitMeta::* member, T fallback) const noexcept;
    void beginFadeAudio (int newIndex) noexcept;
    void adoptPosted() noexcept;
    void finishFadeIfNeeded (bool adoptGeometry = true) noexcept;
    void clearHfScatter() noexcept;
    void moveHfScatterToFade (int oldCount, int newCount) noexcept;
    struct HfSplit2
    {
        float z1 = 0.0f;
        float airPole = 0.0f, airShelf1 = 0.0f, airShelf2 = 0.0f;
    };
    float splitLow (HfSplit2& st, float x) const noexcept;
    void buildHfPattern (const IsmBuildResult& b, int ear, int maxD,
                         int16_t* off, float* sgn) const noexcept;
    /** High band of one specular read, redistributed onto a short cluster
        whose offsets depend on this tap. Low band stays on the image. */
    float scatterReflectionHf (float xSpec, float airPole, const AirShelfCoeffs& airShelf, HfSplit2& st,
                               const int16_t* off, const float* sgn,
                               const float* hfBuf, int mask, int writePos,
                               int delayBase) const noexcept;

    std::vector<float> delay_;
    int delayMask_ = 0;
    int writePos_ = 0;
    float sampleRate_ = 48000.0f;

    std::vector<IsmBuildResult> banks_;
    std::array<float, IsmBuildResult::kMaxTaps> airStateL_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airStateR_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airFadeL_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airFadeR_ {};
    // Second stage (high shelf) state. Same lifetime as the one-pole state:
    // prepared once, copied onto the fade bank, never allocated in process().
    std::array<float, IsmBuildResult::kMaxTaps> airShelfL1_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfL2_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfR1_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfR2_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfFadeL1_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfFadeL2_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfFadeR1_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airShelfFadeR2_ {};
    // Per-tap HF scatter. One real pole keeps the image on the specular
    // sample. The complementary high band is a short decay, spread across a
    // jittered velvet whose offsets depend on the tap. Fade bank mirrors the
    // air-state handoff. Unused when the caller does not ask for a listening
    // field, so the specular inject stays the coherent image.
    float hfG_ = 0.27f;
    HfSplit2 hfIn_ {};
    std::vector<float> hfDelay_;
    std::array<HfSplit2, IsmBuildResult::kMaxTaps> hfL_ {};
    std::array<HfSplit2, IsmBuildResult::kMaxTaps> hfR_ {};
    std::array<HfSplit2, IsmBuildResult::kMaxTaps> hfFadeL_ {};
    std::array<HfSplit2, IsmBuildResult::kMaxTaps> hfFadeR_ {};
    struct HfPatternBank
    {
        // Effective offsets from the clamped tap delay, already constrained
        // to the prepared ring's read bounds at publication.
        std::vector<int16_t> offL, offR;
        // Pre-scaled signed grain weights: same product, moved off the callback.
        std::vector<float> sgnL, sgnR;
    };
    // Prepared storage follows the exact same ownership as banks_. Publication
    // fills both ear patterns before posting; the audio thread only reads them.
    std::array<HfPatternBank, kBanks> hfPatterns_;
    std::atomic<int> publishedIndex_ { 0 };
    std::atomic<uint32_t> publishedGen_ { 0 };
    std::atomic<uint32_t> audioGen_ { 0 };
    // A successful free->owned CAS gives the producer exclusive write access.
    // Returning a bank uses release; claiming it uses acquire. posted_.exchange
    // transfers exclusive ownership to the consumer (or back to the producer
    // when it replaces an unread update). All audio state below is audio-only.
    std::array<std::atomic<bool>, kBanks> bankFree_ {};
    std::atomic<int> posted_ { -1 };
    std::atomic<double> heardStamp_ { 0.0 };
    std::atomic<uint32_t> metaSequence_ { 0 };
    CommitMeta meta_ {};
    uint32_t lastAirGen_ = 0;
    int lastAirCount_ = -1;
    int fadeFrom_ = -1;
    int fadePos_ = 0;
    int fadeLen_ = 1;
    bool primed_ = false;
};

} // namespace fr
