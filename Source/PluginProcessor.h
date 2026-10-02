#pragma once

#include "FdnReverb.h"
#include "MultiSourceRoom.h"
#include "ReceiverField.h"
#include "ImageSourceEngine.h"
#include "Parameters.h"
#include "ScatterSmear.h"
#include "SpeakerLayout.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <juce_audio_processors/juce_audio_processors.h>

class FullReflectionReverbProcessor final : public juce::AudioProcessor,
                                            private juce::AudioProcessorValueTreeState::Listener,
                                            private juce::AsyncUpdater
{
public:
    FullReflectionReverbProcessor();
    ~FullReflectionReverbProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void numChannelsChanged() override;
    void processorLayoutsChanged() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Lumora Veil"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    /** Source-scene edits are control-thread operations; audio receives an immutable scene. */
    /** Effective positions projected into current room; this query never mutates state. */
    fr::MultiSourceScene sourceScene() const;
    /** Saved placement targets, retained when the room temporarily becomes smaller. */
    fr::MultiSourceScene requestedSourceScene() const;
    bool sourceSceneEnabled() const noexcept { return sourceModeRequested_.load (std::memory_order_acquire); }
    void setSourceScene (const fr::MultiSourceScene&, bool enabled, bool notifyHost = true);
    void createStereoSourcePair (float separationMetres = 1.0f);
    /** Audio-thread/stopped diagnostics, not concurrent UI getters. */
    bool sourceModeResetInProgress() const noexcept { return modeResetActive_ || modeResumeNextBlock_; }
    int sourceModeResetStep() const noexcept { return modeResetStep_; }
    bool sourceModeActive() const noexcept { return sourceModeAudio_; }
    std::uint64_t sourceReceiverGeneration() const noexcept { return receiver_ ? receiver_->audioGeometryGeneration() : 0; }
    int sourceSceneLatencySamples() const noexcept { return sourceLatency_; }
    const fr::MultiSourceRoom::SceneMetadata& sourceAudioMetadata() const noexcept { return multiRoom_.audioMetadata(); }

    /** Factory Size preset → room / positions / β (not RT60), plus shoe-box (or corridor) drawing. */
    void applyRoomSizePreset (int index);
    /** Fan / Wrap Size row → same float IDs plus planShape / ceilingType (both geometry-dirty). */
    void applyFanWrapPreset (int index);
    /** Header factory preset. Writes existing parameters only. */
    void applyFactoryPreset (int index);
    /** One action: every face material becomes `materialIndex`. Per-face controls stay. */
    void setAllFaceMaterials (int materialIndex);

private:
    void handleAsyncUpdate() override;
    void adoptSourceMode(int samples) noexcept;
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void requestGeometry() noexcept;
    void startGeometryWorker();
    void stopGeometryWorker() noexcept;
    void serviceGeometry();
    void geometryWorkerLoop();
    void rebuildEarly() noexcept;
    void adoptStereoGeometry() noexcept;
    void applyLateConfig() noexcept;
    void clampPositionsToRoom();
    fr::IsmConfig currentIsmConfig() const;
    fr::FdnConfig currentFdnConfig (float handoffSec, float handoffGain) const;
    float readParam (const char* id) const;
    void setFloatParam (const char* id, float value);
    void setChoiceIndex (const char* id, int index);
    void applyImmersiveRouting() noexcept;
    void processSurround (juce::AudioBuffer<float>&, int n, int nIn, int nOut);
    void processBypass (juce::AudioBuffer<float>&, int n, int nIn, int nOut);
    /** Same dry sample processSurround writes at dry/wet 0. */
    float dryAtHost (int host, int nIn, float in0, float in1, float passthrough) const noexcept;
    void pushPeaks (float inP, float outP, float erP, float lateP) noexcept;
    fr::WetTrimBus wetTrimBus() const noexcept;
    float wetSettingTarget() const noexcept;

public:
    float peakIn() const noexcept   { return peakIn_.load (std::memory_order_relaxed); }
    float peakOut() const noexcept  { return peakOut_.load (std::memory_order_relaxed); }
    float peakEr() const noexcept   { return peakEr_.load (std::memory_order_relaxed); }
    float peakLate() const noexcept { return peakLate_.load (std::memory_order_relaxed); }

    /** Tank config currently loaded (APVTS late knobs after prepare / process). */
    const fr::FdnConfig& lateFdnConfig() const noexcept { return fdn_.config(); }

private:

    // Legacy and multi-source modes share the SAME real/imag tank storage.
    fr::MultiSourceRoom multiRoom_;
    std::unique_ptr<fr::ReceiverField> receiver_;
    mutable std::mutex sourceSceneMutex_;
    fr::MultiSourceScene sourceScene_ = fr::MultiSourceScene::defaultStereo ({3.f,1.f,1.6f});
    std::atomic<bool> sourceModeRequested_ {false}, sourceModePublished_ {false};
    std::atomic<int> latencyToReport_ {0}, latencyReported_ {0};
    bool sourcePreparing_ = false;
    bool sourceModeAudio_ = false, modeFadingOut_ = false;
    bool modeResetActive_ = false, modeResetTarget_ = false, modeResumeNextBlock_ = false;
    int modeResetStep_ = 0, modeResetBudget_ = 0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeWetSm_, sourceDryDelayMix_;
    int sourceLatency_ = 0, sourceDryWrite_ = 0, sourceDryMask_ = 0;
    std::vector<float> sourceDryL_, sourceDryR_;
    std::array<float,4096> dryAlignedL_ {}, dryAlignedR_ {};
    double receiverBeta_ = 0.0;
    std::uint32_t receiverSceneGeneration_ = 0;

    fr::ImageSourceEngine ism_;
    fr::ImageSourceEngine::PublishedMetadata audioGeometryMetadata_ {};
    fr::FdnReverb& fdn_ = multiRoom_.legacyRealTank();
    fr::ScatterSmear smear_;
    fr::ErWetBlur erBlur_;
    fr::LateChannelDiffuser lateDiff_;
    fr::BedLateDiffuser bedDiff_;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> dryWetSm_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSm_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> earlySm_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> lateSm_;
    int program_ = 0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainSm_;
    /** Knob-derived wet loudness compensation. 30 ms, same as output gain. */
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> settingSm_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassSm_;
    float kEarlySm_ = 0.532f;
    float injSm_ = 0.16f;
    float audioSmooth_ = 1.0f;

    struct ErPredelay
    {
        void prepare (double sr) noexcept;
        void reset() noexcept;
        void process (float** ch, int nCh, int n, float delaySec) noexcept;
        std::vector<float> buf;
        int mask = 0;
        int write = 0;
        double sr = 48000.0;
        float fromS = 0.0f;
        float toS = 0.0f;
        float fromG = 1.0f;
        float auxS = 0.0f;
        float auxG = 0.0f;
        int fadeLeft = 0;
        int fadeLen = 1;
        bool primed = false;
    };
    ErPredelay erPredelay_;

    /** A second signal history through the same point-source geometry. Its
        mono readout carries source Side; it does not describe a second source. */
    struct StereoSideRuntime
    {
        explicit StereoSideRuntime (fr::FdnReverb& f) : fdn (f) {}
        fr::ImageSourceEngine ism;
        fr::FdnReverb& fdn;
        fr::ScatterSmear smear;
        fr::ErWetBlur blur;
        fr::LateChannelDiffuser lateDiff;
        fr::WetHighpass::State wetHp;
        ErPredelay predelay;
        std::array<float, 4096> input {}, earlyL {}, earlyR {}, specL {}, specR {};
        std::array<float, 4096> lateL {}, lateR {}, diffL {}, diffR {}, lastL {}, lastR {};
    };
    std::unique_ptr<StereoSideRuntime> stereoSide_;

    std::array<float, 4096> inScratch_ {};
    std::array<float, 4096> earlyL_ {};
    std::array<float, 4096> earlyR_ {};
    // Coherent image for the 0.16 FDN inject. earlyL_/earlyR_ are the
    // HF-scattered listening field.
    std::array<float, 4096> specL_ {};
    std::array<float, 4096> specR_ {};
    std::array<float, 4096> lateL_ {};
    std::array<float, 4096> lateR_ {};
    std::array<float, 4096> erMono_ {}; // pre-pan specular ER for speaker-bed FDN inject
    std::array<float, 4096> diffL_ {};
    std::array<float, 4096> diffR_ {};
    std::array<float, 4096> lastL_ {};
    std::array<float, 4096> lastR_ {};
    std::array<std::array<float, 4096>, fr::kMaxSpeakers> earlyN_ {};
    // Coherent immersive field for the tank inject. earlyN_ is the listening field.
    std::array<std::array<float, 4096>, fr::kMaxSpeakers> specN_ {};
    std::array<std::array<float, 4096>, fr::kMaxSpeakers> lateN_ {};
    std::array<std::array<float, 4096>, fr::kMaxHoaChannels> hoaIn_ {};
    std::array<int, fr::kMaxSpeakers> hostMap_ {};
    std::array<float, 64> inMixW_ {};
    std::array<float, fr::kMaxSpeakers> dryMono_ {};
    std::array<float, fr::kMaxSpeakers> dryL_ {};
    std::array<float, fr::kMaxSpeakers> dryR_ {};
    fr::WetHighpass wetHp_ {};
    std::array<fr::WetHighpass::State, fr::kMaxSpeakers> wetHpState_ {};
    bool dryEncoded_ = false;
    int layoutCount_ = 0;
    int lfeIndex_ = -1;
    bool hoaMimo_ = false;
    fr::ImmersiveLayout immersiveKind_ { fr::ImmersiveLayout::stereo };

    std::atomic<float> peakIn_ { 0.0f }, peakOut_ { 0.0f }, peakEr_ { 0.0f }, peakLate_ { 0.0f };
    // RT notification is only a lock-free generation increment. The worker
    // polls, so processBlock/parameterChanged never post OS messages or wake
    // a condition variable. Offline rendering services the same generation
    // synchronously; only that explicitly non-realtime path takes the mutex.
    static_assert (std::atomic<uint32_t>::is_always_lock_free,
                   "Geometry request generations must be lock-free");
    std::atomic<uint32_t> geometryRequested_ { 1 }, geometryCompleted_ { 0 };
    std::atomic<bool> geometryStop_ { true }, geometryOffline_ { false };
    std::atomic<fr::ImmersiveLayout> geometryLayout_ { fr::ImmersiveLayout::stereo };
    std::mutex geometryBuildMutex_;
    // Producer may wait off the audio thread. Audio tries once and keeps its
    // previous geometry on contention. Every paired publish/adopt uses this
    // gate; stereo processing suppresses subsequent automatic adoption.
    std::atomic_flag geometryPublicationGate_ = ATOMIC_FLAG_INIT;
    std::thread geometryWorker_;
    std::atomic<bool> lateDirty_ { true };
    // Both DSP config structures store float sample rates; the actual prepare
    // calls still receive the host's double directly.
    static_assert (std::atomic<float>::is_always_lock_free,
                   "DSP configuration atomics must be lock-free");
    std::atomic<float> sampleRate_ { 48000.0f };
    int maxBlock_ = 512;
    // Publisher-owned cache, protected by geometryBuildMutex_ while running.
    float geometryRoomMean_ = -1.0f;
    float geometryScaleFs_ = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullReflectionReverbProcessor)
};
