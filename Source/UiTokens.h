#pragma once

#include <juce_graphics/juce_graphics.h>

#include <FrrFonts.h>

// v4-2 D-Y1. Every colour on the knobs console comes from this header.
namespace fr::ui
{
    inline juce::Colour argb (juce::uint32 hex) { return juce::Colour (hex); }

    inline juce::Colour bg()         { return argb (0xffDCDDE1); }
    inline juce::Colour faceplate()  { return argb (0xffE2E3E6); }
    inline juce::Colour panelTop()   { return argb (0xffEEEFF1); }
    inline juce::Colour panelBot()   { return argb (0xffE2E3E6); }
    inline juce::Colour centreTop()  { return argb (0xffF6F7F8); }
    inline juce::Colour centreBot()  { return argb (0xffE8E9EC); }
    inline juce::Colour shadow()     { return argb (0xff6F7482); }
    inline juce::Colour neuDark()    { return argb (0xffA3A7B2); }
    inline juce::Colour text()       { return argb (0xff1E2027); }
    inline juce::Colour text2()      { return argb (0xff5A5E69); }
    // Spec §2.1 brand magenta. Logo, LED lamps, focus ring, Bypass icon.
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
    inline juce::Colour peakHold()   { return argb (0xffFFFBF4); }
    inline juce::Colour meterIO()    { return argb (0xffFEF3E0); }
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
            case Group::decay: return { argb (0xffF6DC2E), argb (0xffFCF4C0), argb (0xff615920), argb (0xff725F02) };
            case Group::space: return { argb (0xff40B5FC), argb (0xffC6E9FE), argb (0xff214B68), argb (0xff036799) };
            case Group::tone:  return { argb (0xffC78FEF), argb (0xffEEDDFA), argb (0xff513E63), argb (0xff79459B) };
            case Group::mix:   return { argb (0xff0DC79D), argb (0xffB6EEE2), argb (0xff105147), argb (0xff037258) };
        }
        return groupOf (Group::decay);
    }

    inline constexpr int kDesignW = 1100;
    inline constexpr int kDesignH = 640;
    inline constexpr int kScaleSteps[] = { 75, 100, 125, 150, 200 };
    inline constexpr int kDefaultScale = 100;
    inline constexpr float kMinFontPx = 10.0f;

    // Comfortaa is display (title, LED names, group titles). Figtree is everything else.
    // Figtree instances have tnum frozen into the cmap, so readouts are tabular.
    enum class Family { display, text };
    enum class Weight { light, semibold, medium, bold, extra, black };

    // Held by ConsoleLook for the editor's lifetime. A temporary
    // SharedResourcePointer in typefaceFor() shares that instance and drops
    // it at shutdown, so the typefaces are not function-local statics.
    struct FontLibrary
    {
        juce::Typeface::Ptr display300, display600, display700;
        juce::Typeface::Ptr text600, text650, text700, text750, text800;

        FontLibrary()
        {
            auto load = [] (const char* data, int size)
            {
                return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
            };
            display300 = load (FrrFonts::ComfortaaLight_ttf, FrrFonts::ComfortaaLight_ttfSize);
            display600 = load (FrrFonts::ComfortaaSemiBold_ttf, FrrFonts::ComfortaaSemiBold_ttfSize);
            display700 = load (FrrFonts::ComfortaaBold_ttf, FrrFonts::ComfortaaBold_ttfSize);
            text600 = load (FrrFonts::Figtree600_ttf, FrrFonts::Figtree600_ttfSize);
            text650 = load (FrrFonts::Figtree650_ttf, FrrFonts::Figtree650_ttfSize);
            text700 = load (FrrFonts::Figtree700_ttf, FrrFonts::Figtree700_ttfSize);
            text750 = load (FrrFonts::Figtree750_ttf, FrrFonts::Figtree750_ttfSize);
            text800 = load (FrrFonts::Figtree800_ttf, FrrFonts::Figtree800_ttfSize);
        }
    };

    inline juce::Typeface::Ptr typefaceFor (Family family, Weight w)
    {
        const juce::SharedResourcePointer<FontLibrary> faces;
        if (family == Family::display)
        {
            if (w == Weight::light) return faces->display300 != nullptr ? faces->display300 : faces->display600;
            if (w == Weight::semibold || w == Weight::medium) return faces->display600;
            return faces->display700 != nullptr ? faces->display700 : faces->display600;
        }
        switch (w)
        {
            case Weight::light:
            case Weight::semibold: return faces->text600;
            case Weight::medium:   return faces->text650;
            case Weight::bold:     return faces->text700;
            case Weight::extra:    return faces->text750;
            case Weight::black:    return faces->text800;
        }
        return faces->text600;
    }

    inline juce::Font font (float height, Weight weight = Weight::semibold, Family family = Family::text)
    {
        height = juce::jmax (kMinFontPx, height);
        if (auto tf = typefaceFor (family, weight))
            return juce::Font (juce::FontOptions{}.withTypeface (tf).withHeight (height));
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        return weight == Weight::light || weight == Weight::semibold ? f : f.boldened();
    }

    inline juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}
