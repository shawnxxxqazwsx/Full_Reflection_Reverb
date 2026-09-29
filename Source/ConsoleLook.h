#pragma once

#include "ConsoleKnob.h"

namespace fr::ui
{
    /** Flat silk-screen console. Buttons read their role from the "role"
        property: "tab", "toggle", "header" (default). */
    /** Shoulder thickness in pixels. Same on a Ø48 knob, RT60, and the meter ring. */
    inline constexpr float kRaisedShoulderPx = 3.0f;

    /** Raised shoulder. Outer radius R, black face inset by kRaisedShoulderPx.
        Contact shadow is a cached bottom arc, not a blurred disc. */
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
