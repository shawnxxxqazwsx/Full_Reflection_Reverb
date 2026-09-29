#pragma once

#include "UiTokens.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace fr::ui
{
    enum class Tier   { hero, heroSmall, primary, compact };
    enum class Accent { gold, teal, split };

    juce::Colour accentColour (Accent a) noexcept;

    /** Rotary with incremental vertical drag, so Shift (fine) can be pressed or
        released mid-drag without the value jumping. Wheel, arrow keys, and
        double-click-to-default come from juce::Slider. */
    class Dial final : public juce::Slider
    {
    public:
        Dial (Tier t, Accent a);

        Tier tier;
        Accent accent;

        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void focusGained (FocusChangeType) override;
        void focusLost (FocusChangeType) override;

        /** Pixels of vertical travel for the full range (normal, fine). */
        static float dragExtent (Tier t, bool fine) noexcept;

    private:
        double dragProp_ = 0.0;
        float lastY_ = 0.0f;
        bool dragging_ = false;
    };

    /** Title above, dial, fixed-width readout cell with units below. */
    class ConsoleKnob final : public juce::Component
    {
    public:
        struct Readout
        {
            std::function<juce::String (double)> toText;
            std::function<double (const juce::String&)> fromText;
        };

        ConsoleKnob (const juce::String& title, Tier tier, Accent accent);
        ~ConsoleKnob() override;

        void attach (juce::AudioProcessorValueTreeState& state, const char* paramId,
                     Readout readout, const juce::String& helpSentence);

        Dial& dial() noexcept { return dial_; }
        const juce::String& title() const noexcept { return title_; }
        const juce::String& help() const noexcept { return help_; }
        juce::String valueText() const { return const_cast<Dial&> (dial_).getTextFromValue (dial_.getValue()); }
        Accent accent() const noexcept { return dial_.accent; }

        void paint (juce::Graphics&) override;
        void resized() override;

        static int dialSize (Tier) noexcept;
        static int cellHeight (Tier) noexcept;
        static int minCellWidth (Tier) noexcept;

    private:
        struct Metrics { float titlePx, readoutPx; int titleH, readoutH, readoutW, gap; };
        static Metrics metrics (Tier) noexcept;

        juce::Rectangle<int> titleBox() const;
        juce::Rectangle<int> readoutBox() const;

        juce::String title_, help_;
        Dial dial_;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConsoleKnob)
    };

    // Readout formatters. Units always shown.
    namespace fmt
    {
        ConsoleKnob::Readout seconds();
        ConsoleKnob::Readout ms();
        ConsoleKnob::Readout percent();                 // 0..1 → 0..100 %
        ConsoleKnob::Readout ratioPercent();            // 1.20 → 120 %
        ConsoleKnob::Readout dB();
        ConsoleKnob::Readout metres();
        ConsoleKnob::Readout times();                   // ×1.00
        ConsoleKnob::Readout integer();
        ConsoleKnob::Readout beta();
        ConsoleKnob::Readout perMetre();
        ConsoleKnob::Readout earlyLate();               // E 30 · 70 L
    }
}
