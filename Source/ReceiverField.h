#pragma once

#include <array>
#include <atomic>
#include <complex>
#include <cstdint>
#include <limits>

namespace fr {

/** The preferred02 receiver, shared after summing physical source contributions.

    Early: one identical allpass transfer function for L/R, with separate state,
    followed by the same fixed latency as the late FIR. Late: independent Mid
    and Side FIRs, AFTER LateChannelDiffuser. It does not apply predelay, wet HP,
    source gains, or the tank's Late Width gain a second time.

    prepare/buildCoefficients/publish are control-thread work. There must be one
    publisher and one audio reader; prepare requires both to be stopped. All
    processing, reset, and publication storage is fixed and preallocated.

    Static coefficient/ER equations reproduce preferred02. The double-precision
    partitioned convolution has the same FIR response and no extra block delay,
    but its summation order is not bit-identical to the experimental direct FIR.
    Dynamic changes are new behavior: complete-history, 20 ms smoothstep output
    crossfades, with at most two kernels and one latest pending target.
*/
class ReceiverField
{
public:
    static constexpr double kMinSampleRate = 8000.0;
    static constexpr double kMaxSampleRate = 192000.0;
    static constexpr int kMaxDelay = 2176;
    static constexpr int kMaxTaps = 2 * kMaxDelay + 1;
    static constexpr int kPartition = 128;
    static constexpr int kFftSize = 2 * kPartition;
    static constexpr int kMaxTailPartitions = (kMaxTaps - kPartition + kPartition - 1) / kPartition;
    static constexpr int kCoefficientSlots = 4;

    struct Coefficients
    {
        bool valid = false;
        double sampleRate = 0.0;
        double spacingMetres = 0.175;
        double speedOfSound = 343.0;
        double q = 0.672;
        double beta = 0.0;
        int delay = 0;
        int taps = 0;
        int tailPartitions = 0;
        std::uint64_t geometryGeneration = 0;
        std::array<double, kMaxTaps> mid {};
        std::array<double, kMaxTaps> side {};
        std::array<std::array<std::complex<double>, kFftSize>, kMaxTailPartitions> midTail {};
        std::array<std::array<std::complex<double>, kFftSize>, kMaxTailPartitions> sideTail {};
    };

    /** Expensive coefficient design and partition FFTs. Never call on audio.
        q is 0.672 * Late Width; beta is the reflected-field angular coefficient.
        Returns valid=false for unsupported/nonfinite inputs. */
    static Coefficients buildCoefficients (double sampleRate,
                                          double spacingMetres = 0.175,
                                          double speedOfSound = 343.0,
                                          double q = 0.672,
                                          double beta = 0.0);
    static double betaFromAngularMoment (double mu) noexcept;
    static double coherence (double frequencyHz, double spacingMetres,
                             double speedOfSound, double beta) noexcept;

    bool prepare (double sampleRate, const Coefficients& initial) noexcept;
    bool prepare (double sampleRate);
    /** Clears audio history without allocation. Retains the latest target and
        finishes any current crossfade; call only on the audio thread/stopped. */
    void reset() noexcept;

    /** Copies an already designed target into a free immutable slot, replacing
        any pending target. Never blocks; false means invalid/incompatible input
        or no slot. One producer only. No shared_ptr destruction on audio. */
    bool publish (const Coefficients& target) noexcept;

    /** Audio-thread epoch fence. Future geometry targets wait until the matching
        room scene has been adopted. Width-only changes reuse that scene epoch.
        Standalone receivers default to accepting all epochs. */
    void setMaximumGeometryGeneration (std::uint64_t generation) noexcept
    { maximumGeometryGeneration_ = generation; }

    /** Audio thread. amount is erImageBlurAmount(scatter), not raw scatter. */
    void processEarly (float* left, float* right, int samples, float amount) noexcept;
    /** Audio thread. Inputs have already passed the distinct Mid/Side diffuser. */
    void processLate (float* left, float* right, int samples) noexcept;

    int latencySamples() const noexcept { return delay_; }
    bool isPrepared() const noexcept { return prepared_; }
    /** Audio-thread diagnostic: target at the far end of the current fade. */
    std::uint64_t audioGeometryGeneration() const noexcept;
    bool audioTransitioning() const noexcept { return next_ >= 0; }

private:
    using Spectrum = std::array<std::complex<double>, kFftSize>;
    struct Slot
    {
        std::atomic<bool> occupied { false };
        Coefficients coefficients;
    };
    struct TailOutput
    {
        std::array<double, kPartition> mid {};
        std::array<double, kPartition> side {};
    };

    void transform (Spectrum& data, bool inverse) const noexcept;
    void makeInputSpectrum() noexcept;
    void computeTail (const Coefficients&, TailOutput&) noexcept;
    void beginPartition() noexcept;
    void headOutput (const Coefficients&, double& mid, double& side) const noexcept;
    bool compatible (const Coefficients&) const noexcept;
    void clearHistory() noexcept;

    std::array<Slot, kCoefficientSlots> slots_;
    std::atomic<int> pending_ { -1 };
    int active_ = -1, next_ = -1, waiting_ = -1;
    std::uint64_t maximumGeometryGeneration_ = std::numeric_limits<std::uint64_t>::max();
    int fadePosition_ = 0, fadeSamples_ = 1;
    double sampleRate_ = 0.0;
    int delay_ = 0;
    bool prepared_ = false;

    std::array<double, 4096> erLeft_ {}, erRight_ {};
    std::array<float, kMaxDelay + 1> earlyDelayLeft_ {}, earlyDelayRight_ {};
    int erWrite_ = 0, earlyWrite_ = 0;
    double erAmount_ = 0.0, erMeanSamples_ = 0.0;

    std::array<double, kFftSize> midInput_ {}, sideInput_ {};
    int inputWrite_ = 0, partitionPosition_ = 0, historyWrite_ = -1;
    std::array<Spectrum, kMaxTailPartitions> midHistory_ {}, sideHistory_ {};
    std::array<std::complex<double>, kPartition> twiddles_ {};
    std::array<unsigned, kFftSize> bitReverse_ {};
    Spectrum scratchMid_ {}, scratchSide_ {};
    TailOutput activeTail_, nextTail_;
};

} // namespace fr
