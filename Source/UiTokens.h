#pragma once

#include <juce_graphics/juce_graphics.h>

// Both console themes live here. Every colour the knobs UI paints is one of
// these tokens (or that token with a named alpha from alpha::). No other
// translation unit should embed a hex colour for the console.
//
// Theme choice is a process-session editor preference, same idea as the UI
// scale step: a function-local static, not an APVTS parameter and not part of
// the plugin state blob. Default is Minimal. A new editor in the same process
// picks up the last choice; reloading the plug-in starts on Minimal again.
namespace fr::ui
{
    enum class Theme { minimal, blueprint };

    struct Palette
    {
        juce::uint32 background;
        juce::uint32 surface;
        juce::uint32 line;
        juce::uint32 track;
        juce::uint32 discEdge;
        juce::uint32 text;
        juce::uint32 text2;
        juce::uint32 text3;
        juce::uint32 accent;
        juce::uint32 peak;
        juce::uint32 deco;
        bool decorate;
    };

    // Concept A — warm paper, one orange-red accent, no decoration.
    inline constexpr Palette kMinimal {
        0xffF3F1EC, 0xffFFFFFF, 0xffDCD8D0, 0xffE5E1D9, 0xffD9D4CB,
        0xff1C1B1A, 0xff716D66, 0xffA19C94, 0xffFF4A1C, 0xff1C1B1A,
        0xffF3F1EC, false
    };

    // Concept C — cool paper, one cobalt accent, blueprint decoration in deco.
    inline constexpr Palette kBlueprint {
        0xffF4F4F1, 0xffFFFFFF, 0xffD8DADD, 0xffE3E5E8, 0xffD5D8DC,
        0xff171A21, 0xff646A76, 0xff9CA1AB, 0xff2350F5, 0xff171A21,
        0xff8FA3C7, true
    };

    // Named opacities. Ray alpha is below the concept's 0.24 so the meter
    // scale stays readable; the rays are also clipped out of the bar columns.
    namespace alpha
    {
        inline constexpr float gridMinor  = 0.07f;
        inline constexpr float gridMajor  = 0.13f;
        inline constexpr float rays       = 0.10f;
        inline constexpr float rayOrigin  = 0.28f;
        inline constexpr float ticks      = 0.90f;
        inline constexpr float underline  = 0.70f;
        inline constexpr float titleFrame = 0.80f;
        inline constexpr float shadow     = 0.08f;
        inline constexpr float accentWash = 0.14f;
        inline constexpr float powerFill  = 0.16f;
        inline constexpr float cornerTick = 0.55f;
    }

    Theme sessionTheme() noexcept;
    void setSessionTheme (Theme) noexcept;

    const Palette& palette() noexcept;

    inline juce::Colour argb (juce::uint32 hex) { return juce::Colour (hex); }

    inline juce::Colour background() { return argb (palette().background); }
    inline juce::Colour surface()    { return argb (palette().surface); }
    inline juce::Colour hairline()   { return argb (palette().line); }
    inline juce::Colour track()      { return argb (palette().track); }
    inline juce::Colour discEdge()   { return argb (palette().discEdge); }
    inline juce::Colour primary()    { return argb (palette().text); }
    inline juce::Colour secondary()  { return argb (palette().text2); }
    inline juce::Colour tertiary()   { return argb (palette().text3); }
    inline juce::Colour accent()     { return argb (palette().accent); }
    inline juce::Colour peak()       { return argb (palette().peak); }
    inline juce::Colour deco()       { return argb (palette().deco); }
    inline bool decorate()           { return palette().decorate; }

    inline juce::Colour accentWash() { return accent().withAlpha (alpha::accentWash); }
    inline juce::Colour knobShadow() { return juce::Colours::black.withAlpha (alpha::shadow); }

    // Design units at 100 %. The console is drawn once at this size and scaled
    // with one AffineTransform, so strokes and type scale together.
    inline constexpr int kDesignW = 1100;
    inline constexpr int kDesignH = 640;
    inline constexpr int kMargin  = 28;
    inline constexpr int kScaleSteps[] = { 75, 100, 125, 150 };
    inline constexpr int kDefaultScale = 100;

    // Static OFL cuts. The concept's variable axis (420/450/550/650) maps to
    // the nearest face: Regular 400, Medium 500, SemiBold 600.
    enum class Weight { regular, medium, semibold };

    juce::Font font (float height, Weight weight = Weight::regular);

    /** UTF-8 literal → juce::String (keeps · × β — intact on every compiler). */
    inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}
