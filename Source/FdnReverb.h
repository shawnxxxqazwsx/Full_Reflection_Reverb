#pragma once

#include "DspCommon.h"

#include <array>
#include <atomic>
#include <vector>

namespace fr {

class ComplexFdn;

struct FdnConfig
{
    float sampleRate = 48000.0f;
    float rt60 = 2.5f;
    float hfDamping = 0.35f;     // 0 bright … 1 dark
    float predelaySeconds = 0.008f;
    float handoffSeconds = 0.065f; // desired FDN onset before user predelay (ISM tMix)
    float handoffGain = 0.2f;
    // Geometry measurement, not a gain derived from a possibly stale RT60.
    // Negative energy preserves explicit handoffGain for low-level callers.
    float handoffBandEnergy = -1.0f;
    float handoffFadeSeconds = 0.018f;
    float roomMean = (6.0f + 4.0f + 3.0f) / 3.0f;
    float modulation = 0.0f;     // 0 off (integer taps) … 1 ≈ 0.25 ms peak, ramped ~32 ms
    float lateWidth = 1.0f;      // 1 = decode as prepared; >1 more Side / bed spread / HOA Y
    float ceilingColor = 0.0f;   // 0 flat … ~0.08 dome; fades out if HF already dark
    float t60HiRatio = 1.0f;     // G: T60(f) high-band vs RT60. 1 = identity. Not ceilingColor.
    float t60LoRatio = 1.0f;     // Host tilt; material factors are separate geometry-owned data.
    float materialT60HiRatio = 1.0f;
    float materialT60LoRatio = 1.0f;
    /** ER time (same clock as handoffSeconds) where specular energy has fallen.
        The late bridge may start here. < 0 leaves the bridge off (FDN-only tests). */
    float takeoverSeconds = -1.0f;
    /** 1 = velvet-noise diffusion on the inject. 0 = plain impulse (density "before").
        Not an APVTS parameter. */
    float velvet = 1.0f;
};

/** Jot FDN late reverb: 16 delay lines + unitary Hadamard feedback. */
class FdnReverb
{
public:
    static constexpr int kLines = 16;

    void prepare (double sampleRate);
    void reset() noexcept;
    /** Stereo algorithm switches only: preserve unused HOA predelay sample
        storage while resetting all stereo/tank state. An immersive bus switch
        requires prepare(), which clears every history through normal reset(). */
    void resetStereoOnly() noexcept;
    /** Immediate. Call from the audio thread (or from tests before process). */
    void setConfig (const FdnConfig& cfg) noexcept;
    /** Geometry producer: queue a roomMean length retune. Applied at the next process()
        block start. Does not clear the tank and does not write length_[] here. */
    void applyRoomScale (const FdnConfig& cfg) noexcept;
    /** Same single geometry producer: queue handoff / ceiling / material data.
        Every publication carries lengths so metadata cannot erase a pending retune. */
    void queueConfig (const FdnConfig& cfg) noexcept;
    void process (const float* in, float* outL, float* outR, int numSamples,
                  bool adoptGeometry = true) noexcept;
    /** Independent Side-input tank: decode its Mid as a swap-odd output,
        applying the same per-sample Late Width envelope exactly once. */
    void processMidToSide (const float* in, float* outL, float* outR, int numSamples,
                          bool adoptGeometry = true) noexcept;
    /** Audio-thread-only paired publication hook. Does not advance DSP time.
        The caller excludes the geometry producer while adopting both tanks. */
    void adoptPendingGeometry() noexcept { consumeQueuedUpdate(); }
    /** Late energy per speaker. nOut ≤ 16. Pass the layout's LFE index for a
        speaker bed; its channel is excluded from the fixed width matrix. */
    void setSurroundDecode (const float* weights /* nOut * kLines */, int nOut, int lfeIndex = -1) noexcept;
    /** Mono/stereo into an Ambisonic bus still calls processSurround (not MIMO).
        Late Width must use the HOA Y/X law, never the speaker-bed mean spread. */
    void setLateWidthAmbisonic (bool hoa) noexcept { lateWidthHoa_ = hoa; }
    [[nodiscard]] bool lateWidthAmbisonic() const noexcept { return lateWidthHoa_; }
    /** Scheme I MIMO input: HOA ACN → lines. weights[ch * kLines + line], nIn ≤ 16. */
    void setSurroundEncode (const float* weights /* nIn * kLines */, int nIn) noexcept;
    void processSurround (const float* in, float* const* out, int nOut, int numSamples) noexcept;
    /** Scheme I: HOA-in → 16-line Hadamard FDN → HOA-out (ACN/SN3D).
        Shared D3 handoff predelay on every ACN; H1/H2 queue applies at block start.
        Stereo process() and speaker-bed processSurround() are unchanged. */
    void processSurroundMimo (const float* const* in, int nIn,
                              float* const* out, int nOut, int numSamples) noexcept;

    [[nodiscard]] float currentRt60() const noexcept { return cfg_.rt60; }
    /** Live tank config (after setConfig / the geometry queue). For offline tests. */
    [[nodiscard]] const FdnConfig& config() const noexcept { return cfg_; }
    /** Per-line loop attenuation after setConfig. `t60` is the low shelf
        between the two T60 knobs. `hf` is HF damping (plus room/ceiling
        keep) and is unity when that shortening is off. */
    struct LineAttenuation
    {
        FdnShelfCoeffs t60 {};
        FdnShelfCoeffs hf {};
    };
    [[nodiscard]] LineAttenuation lineAttenuation (int line) const noexcept;
    /** Sum of length_[] (room scale only). Stretch lives in delayNow_. */
    [[nodiscard]] float totalDelaySeconds() const noexcept;
    /** Sum of the delays the tank is actually reading (room scale × RT60 stretch). */
    [[nodiscard]] float tunedDelaySeconds() const noexcept;
    [[nodiscard]] int tunedDelaySamples (int line) const noexcept;
    /** Sum of the mono inject. Zero means it is orthogonal to the all-ones mode. */
    [[nodiscard]] float inputDcSum() const noexcept;

private:
    friend class ComplexFdn;

    void resetImpl (bool clearImmersive) noexcept;
    void processStereo (const float* in, float* outL, float* outR, int numSamples,
                        bool midToSide, bool adoptGeometry) noexcept;
    void updateGains() noexcept;
    void rebuildLoopShelves() noexcept;
    void updateDelayTargets() noexcept;
    void beginBlock (int numSamples, bool adoptGeometry = true) noexcept;
    void advanceModulation() noexcept;
    float readDelay (int i, float delay, bool modulate, float invFs,
                     float* state = nullptr, bool advanceLfo = true, bool initialise = false) noexcept;
    /** Fixed-length crossfade when Size / RT60 moves the read. Not a doppler slew. */
    float readLine (int i, bool modulate, float invFs) noexcept;
    void writeDelay (int i, float sample) noexcept;
    float absorb (int i, float s) noexcept;
    void noteDelayRetune() noexcept;
    void tickSmoothers() noexcept;
    void updateInputTiming() noexcept;
    void armPredelay (float targetSamples) noexcept;
    void advancePredelayFade() noexcept;
    float readPredelay (const float* pred, int pw) noexcept;
    /** Schroeder diffuser on lines 6–15 only. Its internal delayed path
        carries the same per-second T60 / HF loss as the main delay;
        an unattenuated AP delay would extend frequency-dependent decay.
        Lines 0–5 stay bare so the 18–28 ms join does not move. */
    float diffuseLong (int i, float x) noexcept;
    void buildVelvet() noexcept;
    /** Sparse ±1 FIR on the mono inject. Channel 0 is stereo/surround.
        Energy of the FIR is 1 (amplitude 1/sqrt(N)). Tap 0 is the current sample. */
    float diffuseInject (int channel, float raw) noexcept;
    /** Velvet burst that ends as the shortest FDN line begins, so the late
        field is already up when early reflections have thinned. 0 if the
        bridge is off or the gap is under 4 ms. */
    float bridgeDrive (const float* pred, int pw, float predDelaySamples, float minLineSamples) noexcept;
    void applyDelayLengths() noexcept;
    void updateModOscillators() noexcept;
    void computeDelayLengths (const FdnConfig& cfg, int* out) const noexcept;
    void queueUpdate (const FdnConfig& cfg, bool retuneLengths) noexcept;
    void consumeQueuedUpdate() noexcept;

    struct QueuedUpdate
    {
        FdnConfig cfg {};
        int length[kLines] {};
        bool retune = false;
    };

    // Paired wrappers select one immutable geometry snapshot for both tanks.
    // This overload never consumes this tank's independent geometry queue.
    void beginBlock (int numSamples, const QueuedUpdate* pairedUpdate) noexcept;
    void adoptQueuedUpdate (const QueuedUpdate& update) noexcept;

    FdnConfig cfg_ {};
    std::array<std::vector<float>, kLines> lines_ {};
    std::array<int, kLines> allocated_ {};
    std::array<int, kLines> length_ {};
    std::array<int, kLines> write_ {};
    std::array<float, kLines> gain_ {};      // smoothed shelf DC gain (T60 Low)
    std::array<float, kLines> gainHi_ {};   // smoothed shelf Nyquist gain (T60 High knob)
    std::array<float, kLines> gainHf_ {};   // smoothed HF-shelf Nyquist gain (DC is 1)
    std::array<float, kLines> delayNow_ {};
    std::array<float, kLines> delayTarget_ {};
    std::array<float, kLines> delayFadeFrom_ {};
    int delayFadeLeft_ = 0;
    int delayFadeLen_ = 1;
    bool delayRetunePending_ = false;
    bool heardAudio_ = false;
    std::array<float, kLines> gainTarget_ {};
    std::array<float, kLines> gainHiTarget_ {};
    std::array<float, kLines> gainHfTarget_ {};
    std::array<FdnShelfCoeffs, kLines> t60Shelf_ {};
    std::array<FdnShelfCoeffs, kLines> hfShelf_ {};
    std::array<float, kLines> shelfZ_ {};
    std::array<float, kLines> hfZ_ {};
    float bridgeBlend_ = 0.6f; // one-pole weight kept for the velvet bridge only
    float gainSmoothCoeff_ = 1.0f;
    std::array<float, kLines> dcX_ {};
    std::array<float, kLines> dcY_ {};
    float dcBlockR_ = 0.999f;
    float widthSm_ = 1.0f;
    float widthStep_ = 1.0f;
    float inputScaleTarget_ = 0.28f;
    // Rebuilt only after config/reset or an active delay destination changes.
    // A queued retune can be promoted inside a callback, so this is not block state.
    bool inputTimingDirty_ = true;
    float minLineSamples_ = 1.0f;
    int shortLine_ = 0;
    float predFromS_ = 0.0f;
    float predToS_ = 0.0f;
    float predFromG_ = 1.0f;
    float predAuxS_ = 0.0f;
    float predAuxG_ = 0.0f;
    int predFadeLeft_ = 0;
    int predFadeLen_ = 1;
    bool predPrimed_ = false;
    static constexpr int kApMax = 1024;
    std::array<std::array<float, kApMax>, kLines> apBuf_ {};
    std::array<int, kLines> apW_ {};
    std::array<int, kLines> apD_ {};
    std::array<float, kLines> apG_ {};
    // Short-delay gains sit close to 1. Float smoothing can stall before
    // reaching the requested decay (or HF unity), especially at high fs.
    std::array<double, kLines> apGain_ {}, apGainHi_ {}, apGainHf_ {};
    std::array<float, kLines> apGainTarget_ {}, apGainHiTarget_ {}, apGainHfTarget_ {};
    std::array<FdnShelfCoeffs, kLines> apT60Shelf_ {}, apHfShelf_ {};
    std::array<float, kLines> apShelfZ_ {}, apHfZ_ {};
    std::array<std::array<float, 3>, kLines> apShelfGainCache_ {};
    float apShelfSampleRate_ = 0.0f;
    std::array<float, kLines> inMix_ {};    // mono inject, energy-matched, not all-ones
    std::array<float, kLines> outL_ {};
    std::array<float, kLines> outR_ {};
    std::array<float, kLines> modPhase_ {};
    std::array<float, kLines> modSin_ {};
    std::array<float, kLines> modCos_ {};
    std::array<float, kLines> modRotS_ {};
    std::array<float, kLines> modRotC_ {};
    std::array<float, kLines> thiranY_ {}; // active/destination modulated-read state
    std::array<float, kLines> thiranFromY_ {}; // preserved old branch during retune
    std::array<bool, kLines> thiranPrimeNew_ {};
    float modDepthSm_ = 0.0f;             // ramped toward cfg_.modulation
    float modDepthNow_ = 0.0f;
    float modSmoothStep_ = 1.0f / (48000.0f * 0.032f);
    bool lateWidthHoa_ = false;
    std::array<float, kLines * 16> surroundW_ {};
    std::array<float, kLines * 16> surroundInW_ {};
    int surroundCh_ = 0;
    int surroundLfeIndex_ = -1;
    int surroundInCh_ = 0;

    std::vector<float> predelay_;
    std::array<std::vector<float>, 16> hoaPred_;
    int predMask_ = 0;
    int predWrite_ = 0;

    float inputScale_ = 0.28f;

    static constexpr int kVelvetMax = 80;
    static constexpr float kVelvetTdSec = 0.00050f; // 2000 impulses/s
    static constexpr float kTankVelvetSec = 0.012f;
    std::array<int, kVelvetMax> velvetAt_ {};
    std::array<float, kVelvetMax> velvetSign_ {};
    int velvetTankN_ = 1;
    int velvetTd_ = 24;
    // 16 channels × history. Stereo and surround use channel 0.
    std::vector<float> velvetHist_;
    int velvetHistLen_ = 0;
    int velvetW_[16] {};

    // Single producer (geometry worker), single consumer (audio thread).
    // Each owns one slot. The atomic middle-slot exchange transfers ownership;
    // the producer can never overwrite the slot being copied by the consumer.
    QueuedUpdate queue_[3] {};
    int queueWrite_ = 2; // producer-owned
    int queueRead_ = 0;  // consumer-owned
    static constexpr int kQueueDirty = 4;
    std::atomic<int> queueMiddle_ { 1 };
    std::atomic<float> totalDelaySecondsSnapshot_ { 0.0f };
};

} // namespace fr
