#pragma once

#include "ConsoleKnob.h"
#include "ConsoleLook.h"
#include "MeterBridge.h"
#include "PluginProcessor.h"

#include <functional>
#include <vector>

/** Knobs-only console (FRR_LISTENING_DEBUG_UI ON). Top row, left to right:
    RT60 · Early/Late · meter bridge · Scatter · Dry/Wet. Five tabs below.
    Laid out once at 1100 × 640 design units; the whole console is scaled by
    a single transform in fixed steps (75 / 100 / 125 / 150 %). */
class FullReflectionReverbEditor final : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit FullReflectionReverbEditor (FullReflectionReverbProcessor&);
    ~FullReflectionReverbEditor() override;

    void resized() override;

    void setUiScalePercent (int percent);
    int getUiScalePercent() const noexcept { return scalePercent_; }

    void setUiTheme (fr::ui::Theme);
    fr::ui::Theme getUiTheme() const noexcept { return theme_; }

    void showTab (int index);

private:
    using Knob = fr::ui::ConsoleKnob;
    using Tier = fr::ui::Tier;
    using Accent = fr::ui::Accent;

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
        bool dim = false;
    };

    void timerCallback() override;
    void paintConsole (juce::Graphics&);
    void paintBlueprint (juce::Graphics&);
    void paintFooter (juce::Graphics&, juce::Rectangle<int>);

    void setupHeader();
    void setupHeroes();
    void setupPages();
    void setupKnob (Knob&, Page&, const char* id, Knob::Readout, const juce::String& help);
    void setupCombo (juce::ComboBox&, Page&, const char* id, const juce::StringArray& items,
                     std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>&);
    void setupToggle (juce::ToggleButton&, juce::Component& parent, const char* id,
                      std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>&);
    void addHelp (juce::Component&, const juce::String& name, const juce::String& sentence,
                  std::function<juce::String()> value, bool dim = false);
    const Help* helpFor (juce::Component*) const;

    void layoutConsole();
    void layoutPages();
    void applySizeMenu (int comboId);
    juce::String sizeHint() const;
    void showScaleMenu();

    FullReflectionReverbProcessor& proc_;
    fr::ui::ConsoleLook look_;
    Console console_ { *this };

    // Top row heroes (always visible).
    Knob rt60_      { "RT60",       Tier::hero,      Accent::teal };
    Knob earlyLate_ { "Early/Late", Tier::heroSmall, Accent::split };
    Knob scatter_   { "Scatter",    Tier::heroSmall, Accent::gold };
    Knob dryWet_    { "Dry/Wet",    Tier::hero,      Accent::teal };
    fr::ui::MeterBridge meters_;

    Page pages_[5];
    juce::TextButton tabs_[5];
    int tab_ = 0;

    // Master
    Knob preDelay_    { "Pre-Delay",    Tier::primary, Accent::teal };
    Knob hfDamp_      { "HF Damping",   Tier::primary, Accent::teal };
    Knob output_      { "Output",       Tier::primary, Accent::teal };
    Knob modulation_  { "Modulation",   Tier::primary, Accent::teal };
    Knob stereoWidth_ { "Stereo Width", Tier::primary, Accent::teal };

    // Character
    Knob roomW_ { "Width",         Tier::primary, Accent::gold };
    Knob roomH_ { "Height",        Tier::primary, Accent::gold };
    Knob focus_ { "Ceiling Focus", Tier::primary, Accent::gold };
    Knob aim_   { "Ceiling Aim",   Tier::primary, Accent::gold };
    juce::ComboBox sizeBox_, shapeBox_, ceilBox_;
    int sizeChoice_ = 0;

    // Low
    Knob t60Lo_ { "T60 Low",  Tier::primary, Accent::teal };
    Knob t60Hi_ { "T60 High", Tier::primary, Accent::teal };

    // Advanced
    Knob order_  { "ISM Order",  Tier::compact, Accent::gold };
    Knob roomD_  { "Depth",      Tier::compact, Accent::gold };
    Knob inject_ { "FDN Inject", Tier::compact, Accent::teal };
    Knob srcX_ { "Src X", Tier::compact, Accent::gold };
    Knob srcY_ { "Src Y", Tier::compact, Accent::gold };
    Knob srcZ_ { "Src Z", Tier::compact, Accent::gold };
    Knob lisX_ { "Lis X", Tier::compact, Accent::gold };
    Knob lisY_ { "Lis Y", Tier::compact, Accent::gold };
    Knob lisZ_ { "Lis Z", Tier::compact, Accent::gold };
    juce::ToggleButton randomize_ { "Randomize ISM" };
    juce::ToggleButton binaural_  { "Binaural (unused)" };

    // Reflections
    Knob wallBeta_ { "Wall Beta",      Tier::compact, Accent::gold };
    Knob air_      { "Air Absorption", Tier::compact, Accent::gold };
    Knob wallL_  { "Left",    Tier::compact, Accent::gold };
    Knob wallR_  { "Right",   Tier::compact, Accent::gold };
    Knob wallF_  { "Front",   Tier::compact, Accent::gold };
    Knob wallB_  { "Back",    Tier::compact, Accent::gold };
    Knob wallFl_ { "Floor",   Tier::compact, Accent::gold };
    Knob wallC_  { "Ceiling", Tier::compact, Accent::gold };
    juce::ComboBox matL_, matR_, matF_, matB_, matFl_, matC_;

    juce::TextButton scaleBtn_;
    juce::TextButton themeMinimal_, themeBlueprint_;
    juce::ToggleButton bypass_ { "Bypass" };
    fr::ui::Theme theme_ = fr::ui::Theme::minimal;
    juce::Rectangle<int> themeCaption_;
    int themePipeX_ = 0;
    float titleBlockLeft_ = (float) fr::ui::kDesignW;
    juce::String shownTags_;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> randomizeAt_, binauralAt_, bypassAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAt_, ceilAt_,
        matLAt_, matRAt_, matFAt_, matBAt_, matFlAt_, matCAt_;

    std::vector<Help> help_;
    const Help* shownHelp_ = nullptr;
    juce::String shownFooter_;
    int scalePercent_ = fr::ui::kDefaultScale;
    double lastTickMs_ = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FullReflectionReverbEditor)
};
