#include "ConsoleLook.h"

namespace fr::ui
{
namespace
{
    float textWidth (const juce::Font& f, const juce::String& s)
    {
        return juce::GlyphArrangement::getStringWidth (f, s);
    }

    void focusRing (juce::Graphics& g, juce::Rectangle<float> r, float radius)
    {
        g.setColour (accent());
        g.drawRoundedRectangle (r.reduced (1.5f), radius, 1.0f);
    }
}

ConsoleLook::ConsoleLook()
{
    setColour (juce::ResizableWindow::backgroundColourId, bg());
    setColour (juce::Label::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, surface());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::outlineColourId, line());
    setColour (juce::ComboBox::arrowColourId, text2());
    setColour (juce::ComboBox::focusedOutlineColourId, accent());
    setColour (juce::PopupMenu::backgroundColourId, surface());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::headerTextColourId, text2());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accentWash());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::TextButton::textColourOffId, text2());
    setColour (juce::TextButton::textColourOnId, text());
    setColour (juce::TooltipWindow::backgroundColourId, surface());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::TooltipWindow::outlineColourId, line());
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                    float pos, float a0, float a1, juce::Slider& s)
{
    auto* dial = dynamic_cast<Dial*> (&s);
    const Tier tier = dial != nullptr ? dial->tier : Tier::compact;
    const bool hero = tier == Tier::hero || tier == Tier::heroSmall;
    const bool hot = s.isMouseOverOrDragging();

    const auto box = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto c = box.getCentre();
    constexpr float kPad = 3.0f;
    const float arcR = juce::jmin (box.getWidth(), box.getHeight()) * 0.5f - kPad;
    const float angle = a0 + pos * (a1 - a0);

    const float faceScale = hero ? (91.0f / 112.0f) : (30.0f / 44.0f);
    const float faceR = arcR * faceScale;
    const float strokeW = tier == Tier::hero ? 3.0f : tier == Tier::heroSmall ? 2.6f : 2.55f;
    const float dotR = tier == Tier::hero ? 3.5f : tier == Tier::heroSmall ? 3.1f : 2.45f;

    {
        juce::Path disc;
        disc.addEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f);
        juce::DropShadow (knobShadow(), 5, { 0, 2 }).drawForPath (g, disc);
    }

    const juce::PathStrokeType ringStroke (strokeW, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded);
    auto arc = [&] (float from, float to, juce::Colour col)
    {
        if (to - from < 0.004f)
            return;
        juce::Path p;
        p.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, from, to, true);
        g.setColour (col);
        g.strokePath (p, ringStroke);
    };

    arc (a0, a1, hot ? trackHot() : track());
    arc (a0, angle, accent());

    g.setColour (surface());
    g.fillEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f);
    g.setColour (discEdge());
    g.drawEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f, 1.0f);

    const auto dot = juce::Point<float> (0.0f, -faceR * 0.64f)
                         .rotatedAboutOrigin (angle)
                         .translated (c.x, c.y);
    g.setColour (text());
    g.fillEllipse (dot.x - dotR, dot.y - dotR, dotR * 2.0f, dotR * 2.0f);

    if (s.hasKeyboardFocus (false))
    {
        g.setColour (accent());
        const float fr = arcR + strokeW * 0.5f + 2.0f;
        g.drawEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f, 1.25f);
    }
}

void ConsoleLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                        bool highlighted, bool down)
{
    const auto role = b.getProperties()["role"].toString();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    if (role == "tab")
    {
        if (on)
        {
            const auto f = font (13.0f, Weight::semibold);
            const float tw = textWidth (f, b.getButtonText());
            const float x = ((float) b.getWidth() - tw) * 0.5f;
            g.setColour (accent());
            g.fillRect (x, (float) b.getHeight() - 2.0f, tw, 2.0f);
        }
        if (b.hasKeyboardFocus (false))
            focusRing (g, b.getLocalBounds().toFloat(), 2.0f);
        return;
    }

    g.setColour (down ? accentWash() : surface());
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (highlighted ? accent() : line());
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    if (role == "header")
    {
        const float ax = r.getRight() - 12.0f;
        const float ay = r.getCentreY();
        juce::Path arrow;
        arrow.startNewSubPath (ax - 3.5f, ay - 1.5f);
        arrow.lineTo (ax, ay + 2.0f);
        arrow.lineTo (ax + 3.5f, ay - 1.5f);
        g.setColour (text2());
        g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    if (b.hasKeyboardFocus (false))
        focusRing (g, b.getLocalBounds().toFloat(), 4.0f);
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    const auto role = b.getProperties()["role"].toString();
    const bool tab = role == "tab";
    const bool on = tab && b.getToggleState();
    auto bounds = b.getLocalBounds().reduced (8, 0);
    if (role == "header")
        bounds.removeFromRight (14);

    g.setFont (font (tab ? 13.0f : 11.5f, on ? Weight::semibold : Weight::medium));
    g.setColour (on || highlighted ? text() : text2());
    g.drawFittedText (b.getButtonText(), bounds, juce::Justification::centred, 1, 1.0f);
}

void ConsoleLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto role = b.getProperties()["role"].toString();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const bool dim = role == "dim";
    const bool bypass = role == "bypass";

    if (bypass)
    {
        g.setColour (surface());
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on || highlighted ? accent() : line());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        const float cx = r.getX() + 16.0f;
        const float cy = r.getCentreY() + 0.5f;
        const float rad = 5.5f;
        g.setColour (on ? accent() : text2());
        juce::Path arc;
        arc.addCentredArc (cx, cy, rad, rad, 0.0f, 0.70f,
                           juce::MathConstants<float>::twoPi - 0.70f, true);
        g.strokePath (arc, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
        g.drawLine (cx, cy - rad - 2.0f, cx, cy - 0.5f, 1.4f);

        g.setFont (font (11.5f, Weight::medium));
        g.setColour (on ? text() : text2());
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (28).withTrimmedRight (6),
                          juce::Justification::centredLeft, 1, 1.0f);
        if (b.hasKeyboardFocus (false))
            focusRing (g, b.getLocalBounds().toFloat(), 4.0f);
        return;
    }

    if (! dim)
    {
        g.setColour (highlighted ? accentWash() : surface());
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? accent() : line());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    const float boxSide = dim ? 11.0f : 12.0f;
    auto box = juce::Rectangle<float> (r.getX() + (dim ? 2.0f : 8.0f),
                                       r.getCentreY() - boxSide * 0.5f,
                                       boxSide, boxSide);
    g.setColour (surface());
    g.fillRoundedRectangle (box, 2.0f);
    g.setColour (dim ? text3() : (on ? accent() : line()));
    g.drawRoundedRectangle (box, 2.0f, 1.0f);

    if (on)
    {
        juce::Path check;
        check.startNewSubPath (box.getX() + 2.0f, box.getCentreY());
        check.lineTo (box.getCentreX() - 0.2f, box.getBottom() - 2.5f);
        check.lineTo (box.getRight() - 2.0f, box.getY() + 2.5f);
        g.setColour (dim ? text2() : accent());
        g.strokePath (check, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    g.setFont (font (dim ? 11.0f : 12.0f, Weight::medium));
    g.setColour (dim ? text3() : (on || highlighted ? text() : text2()));
    g.drawFittedText (b.getButtonText(),
                      b.getLocalBounds().withTrimmedLeft ((int) (box.getRight() - r.getX()) + 8).withTrimmedRight (4),
                      juce::Justification::centredLeft, 1, 1.0f);

    if (b.hasKeyboardFocus (false))
        focusRing (g, b.getLocalBounds().toFloat(), dim ? 2.0f : 4.0f);
}

void ConsoleLook::drawComboBox (juce::Graphics& g, int w, int h, bool,
                                int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    const bool hot = box.isMouseOver (true);
    g.setColour (surface());
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (box.hasKeyboardFocus (true) ? accent() : (hot ? text2() : line()));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (ax - 3.5f, ay - 1.5f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 3.5f, ay - 1.5f);
    g.setColour (hot ? text() : text2());
    g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

juce::Font ConsoleLook::getComboBoxFont (juce::ComboBox&)
{
    return font (12.0f, Weight::medium);
}

void ConsoleLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, text());
}

void ConsoleLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (surface());
    g.setColour (line());
    g.drawRect (0, 0, w, h, 1);
}

juce::Font ConsoleLook::getPopupMenuFont()
{
    return font (12.0f, Weight::medium);
}

juce::Font ConsoleLook::getLabelFont (juce::Label&)
{
    return font (12.0f, Weight::medium);
}
}
