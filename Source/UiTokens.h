#pragma once

#include <juce_graphics/juce_graphics.h>

// Every colour on the knobs console comes from here. Hue-bearing tokens are
// bg / gold / teal; anything else is a neutral grey from the STRICT brief.
// Derived colours are shade() (toward black) or tint() (toward white) of one
// token, so hue and saturation never drift. No alpha blends across hues.
namespace fr::ui
{
    namespace hex
    {
        inline constexpr juce::uint32 bg     = 0xff121820;
        inline constexpr juce::uint32 panel  = 0xff1c222a;
        inline constexpr juce::uint32 panel2 = 0xff242a32;
        inline constexpr juce::uint32 gold   = 0xffc8a874;
        inline constexpr juce::uint32 teal   = 0xff78a8a4;
        inline constexpr juce::uint32 muted  = 0xff8c949c;
        inline constexpr juce::uint32 text   = 0xffecf0f2;
        inline constexpr juce::uint32 hair   = 0xff464e56;
    }

    inline juce::Colour bg()     { return juce::Colour (hex::bg); }
    inline juce::Colour panel()  { return juce::Colour (hex::panel); }
    inline juce::Colour panel2() { return juce::Colour (hex::panel2); }
    inline juce::Colour gold()   { return juce::Colour (hex::gold); }
    inline juce::Colour teal()   { return juce::Colour (hex::teal); }
    inline juce::Colour muted()  { return juce::Colour (hex::muted); }
    inline juce::Colour text()   { return juce::Colour (hex::text); }
    inline juce::Colour hair()   { return juce::Colour (hex::hair); }

    /** Same hue and saturation, brightness × k (0..1). */
    inline juce::Colour shade (juce::Colour c, float k)
    {
        return c.withMultipliedBrightness (juce::jlimit (0.0f, 1.0f, k));
    }

    /** Same hue, moved toward white by t (0..1). */
    inline juce::Colour tint (juce::Colour c, float t)
    {
        return c.withSaturation (c.getSaturation() * (1.0f - t))
                .withBrightness (c.getBrightness() + (1.0f - c.getBrightness()) * t);
    }

    // Named roles, so call sites never pick an arbitrary shade.
    inline juce::Colour well()        { return shade (bg(), 0.72f); }    // dial faces, meter wells, readout cells
    inline juce::Colour track (juce::Colour accent) { return shade (accent, 0.34f); }
    inline juce::Colour trackHover (juce::Colour accent) { return shade (accent, 0.48f); }
    inline juce::Colour unlit (juce::Colour accent) { return shade (accent, 0.26f); }
    inline juce::Colour over (juce::Colour accent) { return tint (accent, 0.55f); }
    inline juce::Colour bezel()       { return shade (gold(), 0.62f); }  // outer hairline frame

    // Layout: design units at 100 %. The console is drawn once at this size and
    // scaled with a single AffineTransform, so fonts and strokes scale together.
    inline constexpr int kDesignW = 1100;
    inline constexpr int kDesignH = 640;
    inline constexpr int kScaleSteps[] = { 75, 100, 125, 150 };
    inline constexpr int kDefaultScale = 100;

    inline juce::Font font (float height, bool bold = false)
    {
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        return bold ? f.boldened() : f;
    }

    /** UTF-8 literal → juce::String (keeps · × β ← → intact on every compiler). */
    inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}
