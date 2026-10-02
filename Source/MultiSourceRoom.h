#pragma once

#include "ComplexFdn.h"
#include "ImageSourceEngine.h"
#include "ScatterSmear.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace fr {

struct MultiSourceDefinition
{
    uint32_t id = 0; // zero means an unused slot; IDs survive list reordering
    bool enabled = false;
    Vec3 position { 3.f, 1.f, 1.6f };
    float gain = .5f;
    float routeL = 1.f, routeR = 0.f;
};

struct MultiSourceScene
{
    static constexpr int kMaxSources = 4;
    std::array<MultiSourceDefinition, kMaxSources> sources {};
    static MultiSourceScene defaultStereo (Vec3 center, float separationMetres = 1.f) noexcept;
};

/** Four independently rendered point sources feed one shared complex room.
    prepare/reset require the producer and audio consumer to be stopped.
    buildScene/publish have one non-audio producer; all other DSP calls have
    one audio consumer. Output ER is raw listening ER: output diffusion,
    receiver shaping, user ER predelay and wet calibration belong to caller. */
class MultiSourceRoom
{
public:
    static constexpr int kMaxSources = MultiSourceScene::kMaxSources;
    static constexpr int kChunk = 256;
    struct BuiltSource
    {
        MultiSourceDefinition definition;
        IsmBuildResult taps;
        // Unit-norm third-order SN3D modes, subsequently embedded isometrically.
        std::array<float, 16> spatialModes {};
    };
    struct BuiltScene
    {
        MultiSourceScene scene;
        IsmConfig common;
        std::array<BuiltSource, kMaxSources> source;
        // Declared source-power prior, not signal-dependent coherent energy.
        double totalReflectedWeight = 0, weightedDirX2 = 0;
        int activeSources = 0;
    };
    struct SceneMetadata
    {
        uint32_t generation = 0;
        int activeSources = 0;
        double totalReflectedWeight = 0, weightedDirX2 = 0;
    };

    void prepare (double sampleRate);
    void reset() noexcept;
    /** Enter paired stereo mode: reset its tank and used source histories. */
    void resetStereoOnly() noexcept;
    /** Enter legacy stereo mode: its caller resets the legacy front ends. */
    void resetTankStereoOnly() noexcept;
    /** One staged stereo-reset component. The caller must suspend all audio
        processing/adoption until both tank coordinates and all source slots
        have been reset, then call clearSourceTransitionHold(). Scene/config
        publications remain owned by their existing producer and are retained. */
    void resetSourceHistory (int index) noexcept;
    void clearSourceTransitionHold() noexcept;
    /** Shared control/build-thread placement projection: finite coordinates,
        0.2 m box inset, and the acoustic plan polygon simultaneously. Valid
        positions are returned exactly, so repeating the projection is stable. */
    static Vec3 projectPosition (Vec3, const IsmConfig&) noexcept;
    static std::unique_ptr<BuiltScene> buildScene (const IsmConfig&, const MultiSourceScene&);
    uint32_t publish (const BuiltScene&, const FdnConfig& roomConfig) noexcept;
    void setConfig (const FdnConfig&, float fdnInject = 1.f) noexcept;
    bool adoptPendingScene() noexcept;
    void process (const float* inputL, const float* inputR, float* earlyL,
                  float* earlyR, float* lateL, float* lateR, int n,
                  bool adoptScene = true) noexcept;
    /** Audio-thread-only metadata for a receiver stage sharing scene epochs. */
    const SceneMetadata& audioMetadata() const noexcept { return audioMetadata_; }
    const FdnConfig& config() const noexcept { return tank_.config(); }
    FdnReverb& legacyRealTank() noexcept { return tank_.legacyRealTank(); }
    FdnReverb& legacyImagTank() noexcept { return tank_.legacyImagTank(); }
    std::size_t allocatedTankBytes() const noexcept { return tank_.allocatedTankBytes(); }
    /** Exact counted tank/input bytes plus a conservative ISM storage estimate. */
    std::size_t estimatedAllocatedBytes() const noexcept;
    static constexpr int feedbackTankCount() noexcept { return 1; }
    /** Audio-thread diagnostic: used to verify a scene commit against its tap banks. */
    double debugSourceBankStamp (uint32_t sourceId) const noexcept;

private:
    struct SourceRuntime
    {
        ImageSourceEngine ism;
        ScatterSmear smear;
        ComplexFdn::SourceState conditioner;
        MultiSourceDefinition definition;
        std::array<float, 16> steering {};
        float routeLSm = 0, routeRSm = 0, injectSm = 0;
        float injectTarget = 0, scatteredEnergy = 0;
        bool primed = false;
        std::array<float, kChunk> input {}, specL {}, specR {}, diffuseL {}, diffuseR {},
                                  lastL {}, lastR {}, earlyL {}, earlyR {};
        void reset() noexcept;
    };
    struct SourcePublication
    {
        MultiSourceDefinition definition;
        std::array<float, 16> steering {};
        float handoff = 0, handoffGain = 0, bandEnergy = 0, fade = .018f,
              takeover = -.1f, injectScale = 0, scatteredEnergy = 0;
    };
    struct ScenePublication
    {
        std::array<SourcePublication, kMaxSources> source;
        SceneMetadata metadata;
    };

    ComplexFdn tank_;
    std::array<std::unique_ptr<SourceRuntime>, kMaxSources> sources_;
    std::array<float, 16> reference_ {}, reflection_ {};
    float reflectionNorm_ = 0;
    double sampleRate_ = 48000;
    float smooth_ = 1, fdnInject_ = 1;
    int adoptionHold_ = 0;
    SceneMetadata audioMetadata_;
    ScenePublication mailbox_[3] {};
    int mailboxWrite_ = 2, mailboxRead_ = 0;
    std::atomic<int> mailboxMiddle_ { 1 };
    std::atomic_flag publicationGate_ = ATOMIC_FLAG_INIT;
    std::array<uint32_t, kMaxSources> producerSlotIds_ {};
    uint32_t producerGeneration_ = 0;
};
} // namespace fr
