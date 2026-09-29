#pragma once

#include "ConsoleKnob.h"

namespace fr::ui
{
    /** Flat silk-screen console. Buttons read their role from the "role"
        property: "tab", "toggle", "header" (default). */
    /** C4h raised shoulder. Outer radius R, bevel max(2.2, 0.085R), flat disc #040405.
        Panel shadow is the light-from-above DropShadow. Knobs up to Ø80 keep that
        spread; RT60 and the meter ring clamp it to a tight bevel. */
    void paintRaisedBevel (juce::Graphics& g, juce::Point<float> centre, float outerR);

    class ConsoleLook final : public juce::LookAndFeel_V4
    {
    public:
        ConsoleLook();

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
        juce::Font getPopupMenuFont() override;

        juce::Font getLabelFont (juce::Label&) override;

    private:
        juce::SharedResourcePointer<FontLibrary> fonts_;
    };
}
