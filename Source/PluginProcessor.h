#pragma once

#include "FdnReverb.h"
#include "ImageSourceEngine.h"
#include "Parameters.h"
#include "ScatterSmear.h"
#include "SpeakerLayout.h"

#include <array>
#include <atomic>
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

    /** Factory Size preset → room / positions / β (not RT60), plus shoe-box (or corridor) drawing. */
    void applyRoomSizePreset (int index);
    /** Fan / Wrap Size row → same float IDs plus planShape / ceilingType (both geometry-dirty). */
    void applyFanWrapPreset (int index);
    /** Header factory preset. Writes existing parameters only. */
    void applyFactoryPreset (int index);
    /** One action: every face material becomes `materialIndex`. Per-face controls stay. */
    void setAllFaceMaterials (int materialIndex);

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void rebuildEarly() noexcept;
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

    fr::ImageSourceEngine ism_;
    fr::FdnReverb fdn_;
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
    std::atomic<bool> geometryDirty_ { true };
    std::atomic<bool> lateDirty_ { true };
    double sampleRate_ = 48000.0;
    int maxBlock_ = 512;
    float fdnRoomMean_ = -1.0f;
    float fdnScaleFs_ = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullReflectionReverbProcessor)
};
