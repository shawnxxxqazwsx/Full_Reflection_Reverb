#pragma once

#include "ConsoleKnob.h"
#include "ConsoleLook.h"
#include "MeterBridge.h"
#include "PluginProcessor.h"
#include "PositionPad.h"

#include <functional>
#include <vector>

/** v4-2 D-Y1 knobs console on one faceplate. Header, RT60, meter and Mix stay
    put. Early, Late and Scatter sit on Master, Character and Reflections;
    Advanced replaces that column with the plan. Laid out at 1100 × 640 and
    scaled by one transform (75 / 100 / 125 / 150 / 200 %). */
class FullReflectionReverbEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer,
                                         private juce::KeyListener
{
public:
    explicit FullReflectionReverbEditor (FullReflectionReverbProcessor&);
    ~FullReflectionReverbEditor() override;

    void resized() override;

    void setUiScalePercent (int percent);
    int getUiScalePercent() const noexcept { return scalePercent_; }

    void showTab (int index);

private:
    using Knob = fr::ui::ConsoleKnob;

    struct Console final : juce::Component
    {
        explicit Console (FullReflectionReverbEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintConsole (g); }
        FullReflectionReverbEditor& owner;
    };

    struct Page final : juce::Component
    {
        std::function<void (juce::Graphics&)> painter;
        void paint (juce::Graphics& g) override { if (painter) painter (g); }
    };

    struct Help
    {
        juce::Component* target;
        juce::String name;
        juce::String sentence;
        std::function<juce::String()> value;
    };

    void timerCallback() override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    void paintConsole (juce::Graphics&);
    void paintFooter (juce::Graphics&, juce::Rectangle<int>);

    void setupHeader();
    void setupFixed();
    void setupPages();
    void setupKnob (Knob&, juce::Component& parent, const char* id, Knob::Readout, const juce::String& help);
    void setupCombo (juce::ComboBox&, juce::Component& parent, const char* id, const juce::StringArray& items,
                     std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>&);
    void setupToggle (juce::ToggleButton&, juce::Component& parent, const char* id,
                      std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>&);
    void addHelp (juce::Component&, const juce::String& name, const juce::String& sentence,
                  std::function<juce::String()> value);
    const Help* helpFor (juce::Component*) const;

    void layoutConsole();
    void placeSharedKnobs();
    void applySizeMenu (int comboId);
    void showScaleMenu();

    FullReflectionReverbProcessor& proc_;
    fr::ui::ConsoleLook look_;
    Console console_ { *this };

    Knob rt60_      { "RT60",       168, fr::ui::Group::decay, false, fr::ui::LabelStyle::hero };
    Knob early_ { "Early", 64, fr::ui::Group::space, true, fr::ui::LabelStyle::page };
    Knob late_  { "Late",  64, fr::ui::Group::space, true, fr::ui::LabelStyle::page };
    Knob scatter_   { "Scatter",     64, fr::ui::Group::space, false, fr::ui::LabelStyle::fixed };
    Knob dryWet_    { "Dry/Wet",     64, fr::ui::Group::mix,   false, fr::ui::LabelStyle::fixed };
    Knob output_    { "Output",      64, fr::ui::Group::mix,   true,  fr::ui::LabelStyle::fixed };
    fr::ui::MeterBridge meters_;

    Page pages_[4];
    juce::TextButton tabs_[4];
    int tab_ = 0;

    // Master — Scatter (114, 150). Early and Late share the old Early/Late row.
    //          Pre-Delay (264, 204). Lower group is unchanged.
    //          Lower: HF Damping (left), Modulation + Stereo Width stacked (right).
    Knob preDelay_    { "Pre-Delay",    80, fr::ui::Group::decay, false, fr::ui::LabelStyle::page };
    Knob hfDamp_      { "HF Damping",   80, fr::ui::Group::tone,  false, fr::ui::LabelStyle::page };
    Knob modulation_  { "Modulation",   64, fr::ui::Group::tone,  false, fr::ui::LabelStyle::page };
    Knob stereoWidth_ { "Stereo Width", 64, fr::ui::Group::tone,  false, fr::ui::LabelStyle::page };
    Knob t60Lo_       { "T60 Low",      64, fr::ui::Group::decay, true,  fr::ui::LabelStyle::page };
    Knob t60Hi_       { "T60 High",     64, fr::ui::Group::decay, true,  fr::ui::LabelStyle::page };

    // Character — ROOM + CEILING (left), MODEL (centre).
    Knob roomW_ { "Width",         60, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob roomH_ { "Height",        60, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob roomD_ { "Depth",         60, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob focus_ { "Ceiling Focus", 60, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob aim_   { "Ceiling Aim",   60, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    juce::ComboBox sizeBox_, shapeBox_, ceilBox_;

    // Advanced — plan (left, X/Y) + height knobs (Src Z / Lis Z) + ENGINE.
    Knob order_  { "ISM Order",  48, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob inject_ { "FDN Inject", 48, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob srcZ_ { "Src Height", 64, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    Knob lisZ_ { "Lis Height", 64, fr::ui::Group::space, false, fr::ui::LabelStyle::page };
    PositionPad plan_;
    juce::ToggleButton randomize_ { "Randomize ISM" };

    // Reflections — FACES (left) + WALL (centre).
    Knob wallBeta_ { "Wall Beta",      64, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob air_      { "Air Absorption", 64, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob wallL_  { "Left",    52, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob wallR_  { "Right",   52, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob wallF_  { "Front",   52, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob wallB_  { "Back",    52, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob wallFl_ { "Floor",   52, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    Knob wallC_  { "Ceiling", 52, fr::ui::Group::tone, false, fr::ui::LabelStyle::page };
    juce::ComboBox matL_, matR_, matF_, matB_, matFl_, matC_;
    juce::ComboBox allWalls_;
    juce::ComboBox presetBox_;

    juce::TextButton scaleBtn_, sourcesBtn_;
    std::unique_ptr<juce::DialogWindow> sourcesWindow_;
    juce::ToggleButton bypass_ { "Bypass" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> randomizeAt_, bypassAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAt_, ceilAt_,
        matLAt_, matRAt_, matFAt_, matBAt_, matFlAt_, matCAt_;

    std::vector<Help> help_;
    const Help* shownHelp_ = nullptr;
    juce::String shownFooter_;
    int scalePercent_ = fr::ui::kDefaultScale;
    double lastTickMs_ = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullReflectionReverbEditor)
};
