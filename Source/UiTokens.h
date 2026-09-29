#pragma once

#include <juce_graphics/juce_graphics.h>

#include <FrrFonts.h>

// v4-2 D-Y1. Every colour on the knobs console comes from this header.
namespace fr::ui
{
    inline juce::Colour argb (juce::uint32 hex) { return juce::Colour (hex); }

    inline juce::Colour bg()         { return argb (0xffDCDDE1); }
    inline juce::Colour panelTop()   { return argb (0xffEEEFF1); }
    inline juce::Colour panelBot()   { return argb (0xffE2E3E6); }
    inline juce::Colour centreTop()  { return argb (0xffF6F7F8); }
    inline juce::Colour centreBot()  { return argb (0xffE8E9EC); }
    inline juce::Colour shadow()     { return argb (0xff6F7482); }
    inline juce::Colour neuDark()    { return argb (0xffA3A7B2); }
    inline juce::Colour text()       { return argb (0xff1E2027); }
    inline juce::Colour text2()      { return argb (0xff5A5E69); }
    inline juce::Colour accent()     { return argb (0xffC8177A); }
    inline juce::Colour accentLight(){ return argb (0xffFF8CC6); }
    inline juce::Colour brandInk()   { return argb (0xffB5146D); }
    inline juce::Colour hdr()        { return argb (0xff191A21); }
    inline juce::Colour hdrBtn()     { return argb (0xff262831); }
    inline juce::Colour hdrEdge()    { return argb (0xffffffff).withAlpha (0.10f); }
    inline juce::Colour hdrText()    { return argb (0xffE9EAF0); }
    inline juce::Colour hdrText2()   { return argb (0xff9A9DAB); }
    inline juce::Colour dispTop()    { return argb (0xff121319); }
    inline juce::Colour dispBot()    { return argb (0xff08090D); }
    inline juce::Colour glow()       { return argb (0xffFF3FA3); }
    inline juce::Colour meterGlow()  { return argb (0xff8A8FA0); }
    inline juce::Colour bezTop()     { return argb (0xffF3F4F6); }
    inline juce::Colour bezBot()     { return argb (0xffD3D5DA); }
    inline juce::Colour discTop()    { return argb (0xff1C1D24); }
    inline juce::Colour discBot()    { return argb (0xff0A0B0F); }
    inline juce::Colour trackArc()   { return argb (0xff34363F); }
    inline juce::Colour trackTick()  { return argb (0xff5A5D68); }
    inline juce::Colour meterTrack() { return argb (0xff1E2029); }
    inline juce::Colour mScale()     { return argb (0xff8A8FA0); }
    inline juce::Colour mLabel()     { return argb (0xffC3C6D2); }
    inline juce::Colour peakHold()   { return argb (0xffFEF7EA); }
    inline juce::Colour meterIO()    { return argb (0xffFDECCE); }
    inline juce::Colour meterIOEdge(){ return argb (0xffC4B08A); }
    inline juce::Colour over()       { return argb (0xffFF4D6D); }
    inline juce::Colour ledOffTop()  { return argb (0xff3A3C46); }
    inline juce::Colour ledOffBot()  { return argb (0xff2A2B33); }
    inline juce::Colour ledSeatTop() { return argb (0xffF4F5F7); }
    inline juce::Colour ledSeatBot() { return argb (0xffD5D7DC); }
    inline juce::Colour chip()       { return argb (0xffE1E2E6); }
    inline juce::Colour white()      { return argb (0xffffffff); }
    inline juce::Colour black()      { return argb (0xff000000); }

    enum class Group { decay, space, tone, mix };

    struct GroupCol
    {
        juce::Colour lit, hot, dim, ink;
    };

    inline GroupCol groupOf (Group g) noexcept
    {
        switch (g)
        {
            case Group::decay: return { argb (0xffFFE40D), argb (0xffFFF7B6), argb (0xff645C14), argb (0xff736000) };
            case Group::space: return { argb (0xff47C8FF), argb (0xffC8EEFF), argb (0xff245269), argb (0xff0066A6) };
            case Group::tone:  return { argb (0xffC95CFF), argb (0xffEFCEFF), argb (0xff512C69), argb (0xff8D40B2) };
            case Group::mix:   return { argb (0xff00C24A), argb (0xffB2EDC9), argb (0xff0B502A), argb (0xff00742C) };
        }
        return groupOf (Group::decay);
    }

    inline constexpr int kDesignW = 1100;
    inline constexpr int kDesignH = 640;
    inline constexpr int kScaleSteps[] = { 75, 100, 125, 150, 200 };
    inline constexpr int kDefaultScale = 100;
    inline constexpr float kMinFontPx = 10.0f;

    // ExtraBold (800) is not bundled; 750/780 fall back to Bold (700).
    enum class Weight { regular, medium, semibold, bold };

    inline juce::Typeface::Ptr typefaceFor (Weight w)
    {
        struct Faces
        {
            juce::Typeface::Ptr regular, medium, semibold, bold;
            Faces()
            {
                regular  = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterRegular_ttf,
                                                                    (size_t) FrrFonts::InterRegular_ttfSize);
                medium   = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterMedium_ttf,
                                                                    (size_t) FrrFonts::InterMedium_ttfSize);
                semibold = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterSemiBold_ttf,
                                                                    (size_t) FrrFonts::InterSemiBold_ttfSize);
                bold     = juce::Typeface::createSystemTypefaceFor (FrrFonts::InterBold_ttf,
                                                                    (size_t) FrrFonts::InterBold_ttfSize);
            }
        };
        static const Faces faces;
        switch (w)
        {
            case Weight::medium:   return faces.medium   != nullptr ? faces.medium   : faces.regular;
            case Weight::semibold: return faces.semibold != nullptr ? faces.semibold : faces.regular;
            case Weight::bold:     return faces.bold     != nullptr ? faces.bold     : faces.semibold;
            case Weight::regular:  break;
        }
        return faces.regular;
    }

    inline juce::Font font (float height, Weight weight = Weight::regular)
    {
        height = juce::jmax (kMinFontPx, height);
        if (auto tf = typefaceFor (weight))
            return juce::Font (juce::FontOptions{}.withTypeface (tf).withHeight (height));
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        return weight == Weight::regular ? f : f.boldened();
    }

    inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}
