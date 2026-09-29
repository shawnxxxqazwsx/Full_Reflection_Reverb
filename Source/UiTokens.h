#pragma once

#include <juce_graphics/juce_graphics.h>

#include <FrrFonts.h>

// Single theme: concept v2-4. Every colour on the knobs console comes from
// this header. Call sites use the named roles below and do not embed hex.
namespace fr::ui
{
    namespace hex
    {
        inline constexpr juce::uint32 bg       = 0xffF2F4F4;
        inline constexpr juce::uint32 surface  = 0xffFFFFFF;
        inline constexpr juce::uint32 line     = 0xffD5DADC;
        inline constexpr juce::uint32 track    = 0xffDDE2E4;
        inline constexpr juce::uint32 discEdge = 0xffD0D6D9;
        inline constexpr juce::uint32 text     = 0xff141A1D;
        inline constexpr juce::uint32 text2    = 0xff5E676C;
        inline constexpr juce::uint32 text3    = 0xff8F989D;
        inline constexpr juce::uint32 accent   = 0xffC8177A;
        inline constexpr juce::uint32 deco     = 0xff8FA3B8;
        inline constexpr juce::uint32 decoText = 0xff7F93A8;
        inline constexpr juce::uint32 shadow   = 0x14000000; // black at 8%
    }

    inline juce::Colour bg()       { return juce::Colour (hex::bg); }
    inline juce::Colour surface()  { return juce::Colour (hex::surface); }
    inline juce::Colour line()     { return juce::Colour (hex::line); }
    inline juce::Colour track()    { return juce::Colour (hex::track); }
    inline juce::Colour discEdge() { return juce::Colour (hex::discEdge); }
    inline juce::Colour text()     { return juce::Colour (hex::text); }
    inline juce::Colour text2()    { return juce::Colour (hex::text2); }
    inline juce::Colour text3()    { return juce::Colour (hex::text3); }
    inline juce::Colour accent()   { return juce::Colour (hex::accent); }
    inline juce::Colour deco()     { return juce::Colour (hex::deco); }
    inline juce::Colour decoText() { return juce::Colour (hex::decoText); }
    inline juce::Colour knobShadow() { return juce::Colour (hex::shadow); }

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

    inline juce::Colour trackHot()  { return shade (track(), 0.92f); }
    inline juce::Colour accentWash(){ return tint (accent(), 0.88f); }

    // Blueprint decoration. Alphas are part of the v2-4 spec.
    inline juce::Colour gridFine()  { return deco().withAlpha (0.07f); }
    inline juce::Colour gridMajor() { return deco().withAlpha (0.13f); }
    inline juce::Colour rayColour() { return deco().withAlpha (0.22f); }
    inline juce::Colour tickMark()  { return deco().withAlpha (0.90f); }
    inline juce::Colour sheetLine() { return deco().withAlpha (0.55f); }

    // Layout: design units at 100 %. The console is drawn once at this size and
    // scaled with a single AffineTransform, so fonts and strokes scale together.
    inline constexpr int kDesignW = 1100;
    inline constexpr int kDesignH = 640;
    inline constexpr int kScaleSteps[] = { 75, 100, 125, 150 };
    inline constexpr int kDefaultScale = 100;
    inline constexpr float kMinFontPx = 10.0f;

    enum class Weight { regular, medium, semibold };

    inline juce::Typeface::Ptr typefaceFor (Weight w)
    {
        struct Faces
        {
            juce::Typeface::Ptr regular, medium, semibold;
            Faces()
            {
                regular  = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterRegular_ttf,
                                                                    (size_t) FrrFonts::InterRegular_ttfSize);
                medium   = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterMedium_ttf,
                                                                    (size_t) FrrFonts::InterMedium_ttfSize);
                semibold = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterSemiBold_ttf,
                                                                    (size_t) FrrFonts::InterSemiBold_ttfSize);
            }
        };
        static const Faces faces;
        switch (w)
        {
            case Weight::medium:   return faces.medium   != nullptr ? faces.medium   : faces.regular;
            case Weight::semibold: return faces.semibold != nullptr ? faces.semibold : faces.regular;
            case Weight::regular:  break;
        }
        return faces.regular;
    }

    /** Design-pixel font. Never smaller than 10 px at 100 % scale. */
    inline juce::Font font (float height, Weight weight = Weight::regular)
    {
        height = juce::jmax (kMinFontPx, height);
        if (auto tf = typefaceFor (weight))
            return juce::Font (juce::FontOptions{}.withTypeface (tf).withHeight (height));
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        return weight == Weight::regular ? f : f.boldened();
    }

    /** UTF-8 literal → juce::String (keeps · × — … intact on every compiler). */
    inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}
