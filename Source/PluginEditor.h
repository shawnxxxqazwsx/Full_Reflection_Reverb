#pragma once

#include "PluginProcessor.h"

class FullReflectionReverbEditor final : public juce::AudioProcessorEditor
{
public:
    explicit FullReflectionReverbEditor (FullReflectionReverbProcessor&);
    ~FullReflectionReverbEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Look : public juce::LookAndFeel_V4
    {
    public:
        Look();
        void drawRotarySlider (juce::Graphics&, int, int, int, int,
                               float, float, float, juce::Slider&) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                               bool, bool) override;
        juce::Font getTextButtonFont (juce::TextButton&, int) override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Label* createSliderTextBox (juce::Slider&) override;
    };

    struct Knob
    {
        juce::Slider slider;
        juce::Label  title;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;

        void setup (FullReflectionReverbProcessor& proc, const juce::String& id,
                    const juce::String& name, Look& lf, int decimals = 2);
    };

    FullReflectionReverbProcessor& proc_;
    Look look_;

    Knob roomW_, roomD_, roomH_;
    Knob srcX_, srcY_, srcZ_;
    Knob lisX_, lisY_, lisZ_;
    Knob order_, beta_, rt60_;
    Knob mix_, dryWet_, preDelay_, hfDamp_, outGain_;

    juce::Label sizeLabel_;
    juce::ComboBox sizeBox_;

    juce::ToggleButton randomize_ { "Randomize ISM" };
    juce::ToggleButton bypass_ { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> randomizeAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAt_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullReflectionReverbEditor)
};
