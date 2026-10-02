#pragma once

#include "FdnReverb.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace fr {

/** One complex 16-line room: two real audio coordinates, one paired feedback
    operation. The mono entry point retains the recovered experimental02 law.
    SourceState contains input conditioning only, never feedback delay lines. */
class ComplexFdn
{
public:
    static constexpr int kLines = FdnReverb::kLines;
    static constexpr float gamma = .168f / .25f;

    struct SourceState
    {
        void reset() noexcept;
    private:
        friend class ComplexFdn;
        std::vector<float> pred, velvet;
        int predWrite = 0, velvetWrite = 0;
        float from = 0, to = 0, fromGain = 1, auxiliary = 0, auxiliaryGain = 0;
        int fadeLeft = 0, fadeLength = 1;
        bool primed = false, heard = false;
        bool steeringPrimed = false;
        std::array<float, kLines> steering {};
        float scale = 0, scaleTarget = 0;
        float handoff = .065f, bandEnergy = 0, handoffGain = .2f;
        float fadeSeconds = .018f, takeover = -.1f;
    };

    struct SourceInput
    {
        const float* samples = nullptr;
        SourceState* state = nullptr;
        const float* steering = nullptr; // 16 real weights; squared norm 16
    };

    void prepare (double sampleRate);
    void reset() noexcept;
    /** Stereo mode switch only. Leaves inactive HOA input arrays untouched;
        a bus-layout change must use the normal prepare/full reset path. */
    void resetStereoOnly() noexcept;
    void setConfig (const FdnConfig&) noexcept;
    void applyRoomScale (const FdnConfig&) noexcept;
    void queueConfig (const FdnConfig&) noexcept;
    /** Audio thread: consume room publication at the coherent scene boundary. */
    void adoptPendingGeometry() noexcept;
    void process (const float* in, float* outL, float* outR, int n) noexcept;
    void processComplex (const float* inR, const float* inI,
                         float* outL, float* outR, int n) noexcept;

    /** Prepare while stopped; no tank copy is created for a source. */
    void prepareSource (SourceState&) const;
    void setSourceHandoff (SourceState&, float handoff, float bandEnergy,
                          float handoffGain, float fade, float takeover) const noexcept;
    /** Process all independently conditioned inputs, then advance the shared
        tank once. adoptGeometry=false is used with coherent scene adoption. */
    void processSources (const SourceInput*, int sourceCount, float* outL,
                         float* outR, int n, bool adoptGeometry = true) noexcept;
    void referenceInjection (float* weights) const noexcept;
    [[nodiscard]] const FdnConfig& config() const noexcept { return real_.config(); }
    /** Mutually exclusive compatibility rendering. Never process these aliases
        while the paired entry point is active; prepare only through this owner. */
    FdnReverb& legacyRealTank() noexcept { return real_; }
    FdnReverb& legacyImagTank() noexcept { return imag_; }
    [[nodiscard]] std::size_t allocatedTankBytes() const noexcept;
    [[nodiscard]] std::size_t allocatedSourceBytes (const SourceState&) const noexcept;

private:
    FdnReverb real_, imag_;
    static constexpr float rotationCos_ = .7071067811865475f;
    static constexpr float rotationSin_ = .7071067811865475f;
    using GeometryUpdate = FdnReverb::QueuedUpdate;
    GeometryUpdate geometry_[3] {};
    int geometryWrite_ = 2, geometryRead_ = 0;
    static constexpr int kGeometryDirty = 4;
    std::atomic<int> geometryMiddle_ { 1 };

    void publishGeometry (const FdnConfig&, bool retune) noexcept;
    const GeometryUpdate* consumeGeometry() noexcept;
    void begin (int n, bool adoptGeometry) noexcept;
    void tickTank (const float* driveR, const float* driveI, float bridgeR,
                   float bridgeI, float& outL, float& outR) noexcept;
    void armSourcePredelay (SourceState&, float target) const noexcept;
    float readSourcePredelay (const SourceState&) const noexcept;
    float conditionSource (SourceState&, float input, float& bridge) const noexcept;
};

} // namespace fr
