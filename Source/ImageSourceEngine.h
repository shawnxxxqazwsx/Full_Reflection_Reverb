#pragma once

#include "DspCommon.h"
#include "PlanTypes.h"
#include "SpeakerLayout.h"

#include <array>
#include <atomic>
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
    float lateHandoffSeconds = 0.0f; // tMix, 50–80 ms (FDN target onset)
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

    void prepare (double sampleRate, float maxDelaySeconds);
    void reset() noexcept;
    void publish (const IsmBuildResult& built) noexcept;
    void process (const float* in, float* outL, float* outR, int numSamples) noexcept;
    /** Specular ER plus optional D′ buses (diff → smear, late = last-order spec).
        Null buses are skipped. Stereo process() is the isolated nOut==2 path. */
    void process (const float* in, float* outL, float* outR,
                  float* diffL, float* diffR, float* lateL, float* lateR,
                  int numSamples) noexcept;
    /** Immersive speaker bed or HOA (ACN/SN3D, up to 3rd order) baked into the taps.
        Does not replace stereo process(). */
    void processSpeakers (const float* in, float* const* out, int nCh, int numSamples) noexcept;
    /** `erMono`, when non-null, receives the pre-pan specular sum
        0.5·(xL·gL + xR·gR) — the same ER term stereo injects. Speaker
        outputs stay amplitude-panned. Null skips that bus. */
    void processSpeakers (const float* in, float* const* out, int nCh,
                          float* diffMono, float* lateMono, int numSamples,
                          float* erMono = nullptr) noexcept;

    [[nodiscard]] int activeTapCount() const noexcept;
    [[nodiscard]] float publishedHandoffSeconds() const noexcept;
    [[nodiscard]] float publishedHandoffGain() const noexcept;
    [[nodiscard]] float publishedHandoffBandEnergy() const noexcept;
    [[nodiscard]] float publishedInjectScale() const noexcept;
    [[nodiscard]] float publishedLastOrderEnergy() const noexcept;
    [[nodiscard]] float publishedScatteredEnergy() const noexcept;
    [[nodiscard]] float publishedInjectEnergy() const noexcept;
    [[nodiscard]] float publishedFadeSeconds() const noexcept;

private:
    static constexpr int kBanks = 3;

    void startFadeLocked (int newIndex) noexcept;
    void finishFadeIfNeeded() noexcept;

    std::vector<float> delay_;
    int delayMask_ = 0;
    int writePos_ = 0;
    float sampleRate_ = 48000.0f;

    std::vector<IsmBuildResult> banks_;
    std::array<float, IsmBuildResult::kMaxTaps> airStateL_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airStateR_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airFadeL_ {};
    std::array<float, IsmBuildResult::kMaxTaps> airFadeR_ {};
    std::atomic<int> publishedIndex_ { 0 };
    std::atomic<uint32_t> publishedGen_ { 0 };
    std::atomic<uint32_t> audioGen_ { 0 };
    std::atomic<int> audioBusy_ { 0 };
    uint32_t lastAirGen_ = 0;
    int lastAirCount_ = -1;
    int spare_ = 1;
    int fadeFrom_ = -1;
    int queued_ = -1;
    int fadePos_ = 0;
    int fadeLen_ = 1;
    bool primed_ = false;
};

} // namespace fr
