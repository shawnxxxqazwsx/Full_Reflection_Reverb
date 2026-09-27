#include "ConsoleLook.h"

namespace fr::ui
{
ConsoleLook::ConsoleLook()
{
    setColour (juce::ResizableWindow::backgroundColourId, bg());
    setColour (juce::Label::textColourId, muted());
    setColour (juce::ComboBox::backgroundColourId, panel2());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::outlineColourId, hair());
    setColour (juce::ComboBox::arrowColourId, muted());
    setColour (juce::ComboBox::focusedOutlineColourId, text());
    setColour (juce::PopupMenu::backgroundColourId, panel());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::headerTextColourId, gold());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, shade (gold(), 0.36f));
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::TextButton::textColourOffId, muted());
    setColour (juce::TextButton::textColourOnId, text());
    setColour (juce::TooltipWindow::backgroundColourId, panel2());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::TooltipWindow::outlineColourId, hair());
}

void ConsoleLook::drawHeroTicks (juce::Graphics& g, juce::Point<float> c, float r, float a0, float a1)
{
    constexpr int kTicks = 31;
    for (int i = 0; i < kTicks; ++i)
    {
        const bool major = i % 5 == 0;
        const float a = a0 + (a1 - a0) * (float) i / (float) (kTicks - 1);
        const float len = major ? 8.0f : 4.0f;
        const float w = major ? 1.4f : 1.0f;
        juce::Path tick;
        tick.addRectangle (-w * 0.5f, -r, w, len);
        g.setColour (major ? muted() : hair());
        g.fillPath (tick, juce::AffineTransform::rotation (a).translated (c.x, c.y));
    }
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                    float pos, float a0, float a1, juce::Slider& s)
{
    auto* dial = dynamic_cast<Dial*> (&s);
    const Tier tier = dial != nullptr ? dial->tier : Tier::primary;
    const Accent accentKind = dial != nullptr ? dial->accent : Accent::gold;
    const auto accent = accentColour (accentKind);
    const bool hero = tier == Tier::hero || tier == Tier::heroSmall;
    const bool hot = s.isMouseOverOrDragging();

    const auto box = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto c = box.getCentre();
    const float R = juce::jmin (box.getWidth(), box.getHeight()) * 0.5f - 4.0f;
    const float angle = a0 + pos * (a1 - a0);

    float ringR, faceR, stroke;
    if (hero)
    {
        drawHeroTicks (g, c, R, a0, a1);
        ringR = R - 13.0f;
        faceR = R - 21.0f;
        stroke = 2.0f;
    }
    else
    {
        ringR = R - 2.0f;
        faceR = R - (tier == Tier::compact ? 7.0f : 8.0f);
        stroke = tier == Tier::compact ? 1.5f : 1.75f;
    }

    const juce::PathStrokeType ringStroke (stroke, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::butt);
    auto arc = [&] (float from, float to, juce::Colour col)
    {
        if (to - from < 0.001f)
            return;
        juce::Path p;
        p.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, from, to, true);
        g.setColour (col);
        g.strokePath (p, ringStroke);
    };

    if (accentKind == Accent::split)
    {
        // Signature: gold (Early) up to the pointer, teal (Late) after it.
        const float gap = 0.035f;
        arc (a0, angle - gap, gold());
        arc (angle + gap, a1, teal());
    }
    else
    {
        arc (a0, a1, hot ? trackHover (accent) : track (accent));
        arc (a0, angle, accent);
    }

    g.setColour (panel2());
    g.fillEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f);
    g.setColour (hot ? muted() : hair());
    g.drawEllipse (c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f, 1.0f);

    juce::Path pointer;
    const float pw = hero ? 1.8f : 1.5f;
    const float inner = faceR * (hero ? 0.28f : 0.18f);
    pointer.addRoundedRectangle (-pw * 0.5f, -(faceR - (hero ? 6.0f : 3.0f)), pw,
                                 faceR - (hero ? 6.0f : 3.0f) - inner, pw * 0.5f);
    g.setColour (text());
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));

    if (s.hasKeyboardFocus (false))
    {
        g.setColour (text());
        g.drawEllipse (c.x - R - 3.0f, c.y - R - 3.0f, (R + 3.0f) * 2.0f, (R + 3.0f) * 2.0f, 1.0f);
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
        g.setColour (on ? panel2() : (highlighted ? panel2() : panel()));
        g.fillRect (r);
        g.setColour (on ? gold() : (highlighted ? muted() : hair()));
        g.drawRect (r, 1.0f);
        if (on)
            g.fillRect (r.getX() + 1.0f, r.getBottom() - 3.0f, r.getWidth() - 2.0f, 2.0f);
    }
    else
    {
        g.setColour (down ? panel2() : (highlighted ? panel2() : panel()));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (highlighted ? muted() : hair());
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }

    if (b.hasKeyboardFocus (false))
    {
        g.setColour (text());
        g.drawRect (b.getLocalBounds().toFloat().reduced (2.5f), 1.0f);
    }
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    const bool tab = b.getProperties()["role"].toString() == "tab";
    const bool on = tab && b.getToggleState();
    g.setFont (font (tab ? 13.0f : 12.0f, on));
    g.setColour (on || highlighted ? text() : muted());
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0),
                      juce::Justification::centred, 1, 0.85f);
}

void ConsoleLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    g.setColour (highlighted ? panel2() : panel());
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (on ? gold() : (highlighted ? muted() : hair()));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    // Indicator square: filled when on, so state never relies on colour alone.
    auto lamp = juce::Rectangle<float> (r.getX() + 9.0f, r.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setColour (on ? gold() : well());
    g.fillRect (lamp);
    g.setColour (on ? gold() : muted());
    g.drawRect (lamp, 1.0f);

    g.setFont (font (12.0f, on));
    g.setColour (on || highlighted ? text() : muted());
    g.drawFittedText (b.getButtonText(),
                      b.getLocalBounds().withTrimmedLeft (26).withTrimmedRight (6),
                      juce::Justification::centredLeft, 1, 0.85f);

    if (b.hasKeyboardFocus (false))
    {
        g.setColour (text());
        g.drawRoundedRectangle (r.reduced (2.0f), 2.0f, 1.0f);
    }
}

void ConsoleLook::drawComboBox (juce::Graphics& g, int w, int h, bool,
                                int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    const bool hot = box.isMouseOver (true);
    g.setColour (panel2());
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (box.hasKeyboardFocus (true) ? text() : (hot ? muted() : hair()));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.5f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (hot ? text() : muted());
    g.strokePath (arrow, juce::PathStrokeType (1.3f));
}

juce::Font ConsoleLook::getComboBoxFont (juce::ComboBox&)
{
    return font (12.0f);
}

void ConsoleLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void ConsoleLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (panel());
    g.setColour (hair());
    g.drawRect (0, 0, w, h, 1);
}

juce::Font ConsoleLook::getPopupMenuFont()
{
    return font (13.0f);
}

juce::Font ConsoleLook::getLabelFont (juce::Label&)
{
    return font (12.0f);
}
}
