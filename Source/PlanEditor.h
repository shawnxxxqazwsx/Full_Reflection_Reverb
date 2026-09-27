#pragma once

#include "PluginProcessor.h"
#include "RoomPlanPanel.h"

// Archived v7e Plan / Elevation editor. Built only so -DFRR_LISTENING_DEBUG_UI=OFF
// can restore it; the shipped knobs console is FullReflectionReverbEditor.
class PlanEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PlanEditor (FullReflectionReverbProcessor&);
    ~PlanEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Look : public juce::LookAndFeel_V4
    {
    public:
        Look();
        void drawRotarySlider (juce::Graphics&, int, int, int, int,
                               float, float, float, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int, int, int, int,
                               float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                               bool, bool) override;
        juce::Font getLabelFont (juce::Label&) override;
    };

    struct Knob
    {
        juce::Slider slider;
        juce::Label  title;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;

        void setup (FullReflectionReverbProcessor& proc, const juce::String& id,
                    const juce::String& name, Look& lf, int decimals = 2);
    };

    struct Meter
    {
        juce::Slider slider;
        juce::Label  title;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;

        void setup (FullReflectionReverbProcessor& proc, const juce::String& id,
                    const juce::String& name, Look& lf, int decimals = 2);
    };

    FullReflectionReverbProcessor& proc_;
    Look look_;

    Knob order_, beta_, roomH_;
    Knob preDelay_, hfDamp_, outGain_;
    Knob dryWet_, rt60_, mix_, lateWidth_, modulation_;
    Meter srcZ_, lisZ_;

    RoomPlanPanel planPanel_;
    juce::TooltipWindow tips_ { this, 450 };

    juce::ToggleButton randomize_ { "Randomize ISM" };
    juce::ToggleButton bypass_ { "Bypass" };

    juce::ToggleButton advanced_ { "Advanced / Materials" };
    juce::ToggleButton binaural_ { "Binaural (unused)" };
    Knob wallL_, wallR_, wallF_, wallB_, wallFl_, wallC_;
    Knob t60Lo_, t60Hi_, fdnInject_, air_;
    juce::ComboBox matL_, matR_, matF_, matB_, matFl_, matC_;
    juce::Label matLLab_, matRLab_, matFLab_, matBLab_, matFlLab_, matCLab_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> randomizeAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> binauralAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> matLAt_, matRAt_,
        matFAt_, matBAt_, matFlAt_, matCAt_;

    void setupAdvanced();
    void applyAdvancedVisibility();
    void layoutAdvanced();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlanEditor)
};
