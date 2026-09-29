#pragma once

#include "ConsoleKnob.h"

namespace fr::ui
{
    /** Flat paper console. Buttons read their role from the "role" property:
        "tab", "theme", "header", "bypass" (toggle), "toggle". */
    class ConsoleLook final : public juce::LookAndFeel_V4
    {
    public:
        ConsoleLook();

        void applyTheme();

        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                               float pos, float a0, float a1, juce::Slider&) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                                   bool highlighted, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

        void drawComboBox (juce::Graphics&, int w, int h, bool down,
                           int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
        void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area,
                                bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                const juce::Drawable* icon, const juce::Colour* textColour) override;
        juce::Font getPopupMenuFont() override;

        juce::Font getLabelFont (juce::Label&) override;

    private:
        static void paintFocus (juce::Graphics&, juce::Rectangle<float> r, float radius);
        static void paintPowerIcon (juce::Graphics&, juce::Point<float> c, juce::Colour colour, bool on);
    };
}
