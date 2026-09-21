#pragma once

#include "PluginProcessor.h"
#include "RoomPlanPanel.h"
#include "UiMode.h"

class FullReflectionReverbEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit FullReflectionReverbEditor (FullReflectionReverbProcessor&);
    ~FullReflectionReverbEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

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
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                                   bool highlighted, bool down) override;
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

    Knob order_, beta_, scatter_, focus_, aim_;
    Knob roomW_, roomD_, roomH_;
    Knob srcX_, srcY_, srcZKnob_;
    Knob lisX_, lisY_, lisZKnob_;
    Knob preDelay_, hfDamp_, outGain_;
    Knob dryWet_, rt60_, mix_, lateWidth_, modulation_;
    Meter srcZ_, lisZ_;

    // v7e Plan / Elevation always constructed so the path stays compiled.
    // Ship (FRR_LISTENING_DEBUG_UI ON): hidden. OFF restores the canvas.
    // DSP does not read this flag — UI show/hide cannot change a render checksum.
    RoomPlanPanel planPanel_;
    juce::ComboBox shapeBox_, sizeBox_, ceilBox_;
    juce::Label shapeLab_, sizeLab_, ceilLab_;
    juce::TooltipWindow tips_ { this, 450 };

    juce::ToggleButton randomize_ { "Randomize ISM" };
    juce::ToggleButton bypass_ { "Bypass" };
    juce::TextButton tabs_[5];
    int tab_ = 0;
    float meterIn_ = 0.0f, meterOut_ = 0.0f, meterEr_ = 0.0f, meterLate_ = 0.0f;

    juce::ToggleButton advanced_ { "Advanced / Materials" };
    juce::ToggleButton binaural_ { "Binaural Monitor" };
    juce::Label sizeHint_;
    Knob wallL_, wallR_, wallF_, wallB_, wallFl_, wallC_;
    Knob t60Lo_, t60Hi_, fdnInject_, air_;
    juce::ComboBox matL_, matR_, matF_, matB_, matFl_, matC_;
    juce::Label matLLab_, matRLab_, matFLab_, matBLab_, matFlLab_, matCLab_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> randomizeAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> binauralAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ceilAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> matLAt_, matRAt_,
        matFAt_, matBAt_, matFlAt_, matCAt_;

    void setupSizeMenu();
    void applySizeMenu (int comboId);
    void updateSizeHint (int comboId);
    void setupAdvanced();
    void applyAdvancedVisibility();
    void layoutAdvanced();
    void showTab (int index);
    void layoutListening();
    void paintMeter (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& name,
                     float peak, juce::Colour fill) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullReflectionReverbEditor)
};
