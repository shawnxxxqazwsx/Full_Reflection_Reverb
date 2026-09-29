#include "ConsoleLook.h"

namespace fr::ui
{
ConsoleLook::ConsoleLook()
{
    applyTheme();
}

void ConsoleLook::applyTheme()
{
    setColour (juce::ResizableWindow::backgroundColourId, background());
    setColour (juce::Label::textColourId, primary());
    setColour (juce::ComboBox::backgroundColourId, surface());
    setColour (juce::ComboBox::textColourId, primary());
    setColour (juce::ComboBox::outlineColourId, hairline());
    setColour (juce::ComboBox::arrowColourId, secondary());
    setColour (juce::ComboBox::focusedOutlineColourId, accent());
    setColour (juce::PopupMenu::backgroundColourId, surface());
    setColour (juce::PopupMenu::textColourId, primary());
    setColour (juce::PopupMenu::headerTextColourId, secondary());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accentWash());
    setColour (juce::PopupMenu::highlightedTextColourId, primary());
    setColour (juce::TextButton::textColourOffId, secondary());
    setColour (juce::TextButton::textColourOnId, primary());
    setColour (juce::TooltipWindow::backgroundColourId, surface());
    setColour (juce::TooltipWindow::textColourId, primary());
    setColour (juce::TooltipWindow::outlineColourId, hairline());
}

void ConsoleLook::paintFocus (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    g.setColour (accent());
    if (radius > 0.0f)
        g.drawRoundedRectangle (r, radius, 1.0f);
    else
        g.drawRect (r, 1.0f);
}

void ConsoleLook::paintPowerIcon (juce::Graphics& g, juce::Point<float> c, juce::Colour colour, bool on)
{
    if (on)
    {
        g.setColour (accent().withAlpha (alpha::powerFill));
        g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
    }
    g.setColour (colour);
    juce::Path arc;
    // Gap at 12 o'clock; angles are clockwise from 12, same as the rotary arc.
    arc.addCentredArc (c.x, c.y, 4.4f, 4.4f, 0.0f,
                       juce::MathConstants<float>::pi * 0.22f,
                       juce::MathConstants<float>::pi * 1.78f, true);
    g.strokePath (arc, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
    g.drawLine (c.x, c.y - 6.2f, c.x, c.y - 0.4f, 1.4f);
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                    float pos, float a0, float a1, juce::Slider& s)
{
    auto* dial = dynamic_cast<Dial*> (&s);
    const Tier tier = dial != nullptr ? dial->tier : Tier::primary;
    const bool hero = tier == Tier::hero || tier == Tier::heroSmall;
    const bool hot = s.isMouseOverOrDragging();

    const auto box = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto c = box.getCentre();
    const float stroke = hero ? 3.0f : 2.5f;
    const float R = juce::jmin (box.getWidth(), box.getHeight()) * 0.5f - stroke * 0.5f - 3.0f;
    const float discR = R - (hero ? 10.0f : 8.0f);
    const float angle = a0 + pos * (a1 - a0);

    juce::Path disc;
    disc.addEllipse (c.x - discR, c.y - discR, discR * 2.0f, discR * 2.0f);
    juce::DropShadow (knobShadow(), 5, { 0, 2 }).drawForPath (g, disc);

    const juce::PathStrokeType ring (stroke, juce::PathStrokeType::curved,
                                    juce::PathStrokeType::rounded);
    auto arc = [&] (float from, float to, juce::Colour col)
    {
        if (to - from < 0.004f)
            return;
        juce::Path p;
        p.addCentredArc (c.x, c.y, R, R, 0.0f, from, to, true);
        g.setColour (col);
        g.strokePath (p, ring);
    };

    // Single accent on every knob, including Early/Late. The retired gold/teal
    // split is not part of either theme.
    arc (a0, a1, hot ? discEdge() : track());
    arc (a0, angle, accent());

    g.setColour (surface());
    g.fillPath (disc);
    g.setColour (discEdge());
    g.strokePath (disc, juce::PathStrokeType (1.0f));

    const float pw = hero ? 2.4f : 2.0f;
    juce::Path pointer;
    pointer.startNewSubPath (0.0f, -discR * 0.86f);
    pointer.lineTo (0.0f, -discR * 0.42f);
    g.setColour (primary());
    g.strokePath (pointer, juce::PathStrokeType (pw, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded),
                  juce::AffineTransform::rotation (angle).translated (c.x, c.y));

    if (s.hasKeyboardFocus (false))
    {
        const float fr = R + stroke * 0.5f + 1.5f;
        g.setColour (accent());
        g.drawEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f, 1.0f);
    }
}

void ConsoleLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                        bool highlighted, bool down)
{
    const auto role = b.getProperties()["role"].toString();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    if (role == "tab" || role == "theme")
    {
        // Text only. The selected tab underline is drawn with the text so it
        // matches the glyph width.
    }
    else
    {
        g.setColour (down ? track() : surface());
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (highlighted ? secondary() : hairline());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    if (b.hasKeyboardFocus (false))
        paintFocus (g, b.getLocalBounds().toFloat().reduced (1.5f), role == "tab" || role == "theme" ? 0.0f : 3.0f);

    juce::ignoreUnused (on);
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    const auto role = b.getProperties()["role"].toString();
    const bool on = b.getToggleState();

    if (role == "tab")
    {
        g.setFont (font (13.0f, on ? Weight::semibold : Weight::medium));
        g.setColour (on || highlighted ? primary() : secondary());
        auto area = b.getLocalBounds();
        g.drawFittedText (b.getButtonText(), area.withTrimmedBottom (3),
                          juce::Justification::centred, 1, 1.0f);
        if (on)
        {
            const auto f = font (13.0f, Weight::semibold);
            const float tw = juce::GlyphArrangement::getStringWidth (f, b.getButtonText());
            const float x = ((float) area.getWidth() - tw) * 0.5f;
            g.setColour (accent());
            g.fillRect (x, (float) area.getBottom() - 2.0f, tw, 2.0f);
        }
        return;
    }

    if (role == "theme")
    {
        g.setFont (font (11.5f, on ? Weight::semibold : Weight::medium));
        g.setColour (on ? accent() : (highlighted ? primary() : secondary()));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, 1, 1.0f);
        return;
    }

    g.setFont (font (11.5f, Weight::medium));
    g.setColour (primary());
    auto text = b.getLocalBounds().reduced (10, 0);
    if (role == "header")
        text.removeFromRight (12); // room for the chevron drawn below
    g.drawFittedText (b.getButtonText(), text, juce::Justification::centredLeft, 1, 1.0f);

    if (role == "header")
    {
        const float ax = (float) b.getWidth() - 16.0f;
        const float ay = (float) b.getHeight() * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath (ax - 4.0f, ay - 1.5f);
        arrow.lineTo (ax, ay + 2.5f);
        arrow.lineTo (ax + 4.0f, ay - 1.5f);
        g.setColour (secondary());
        g.strokePath (arrow, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }
}

void ConsoleLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const bool bypass = b.getProperties()["role"].toString() == "bypass";

    g.setColour (surface());
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? accent() : (highlighted ? secondary() : hairline()));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    if (bypass)
    {
        paintPowerIcon (g, { r.getX() + 16.0f, r.getCentreY() },
                        on ? accent() : tertiary(), on);
        g.setFont (font (11.5f, on ? Weight::semibold : Weight::medium));
        g.setColour (on ? accent() : primary());
        g.drawFittedText (b.getButtonText(),
                          b.getLocalBounds().withTrimmedLeft (28).withTrimmedRight (8),
                          juce::Justification::centredLeft, 1, 1.0f);
    }
    else
    {
        auto lamp = juce::Rectangle<float> (r.getX() + 9.0f, r.getCentreY() - 5.0f, 10.0f, 10.0f);
        g.setColour (on ? accent() : surface());
        g.fillRect (lamp);
        g.setColour (on ? accent() : secondary());
        g.drawRect (lamp, 1.0f);
        g.setFont (font (12.0f, on ? Weight::semibold : Weight::medium));
        g.setColour (on ? primary() : secondary());
        g.drawFittedText (b.getButtonText(),
                          b.getLocalBounds().withTrimmedLeft (26).withTrimmedRight (6),
                          juce::Justification::centredLeft, 1, 1.0f);
    }

    if (b.hasKeyboardFocus (false))
        paintFocus (g, r.reduced (2.0f), 3.0f);
}

void ConsoleLook::drawComboBox (juce::Graphics& g, int w, int h, bool,
                                int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    const bool hot = box.isMouseOver (true);
    g.setColour (surface());
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (box.hasKeyboardFocus (true) ? accent() : (hot ? secondary() : hairline()));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (ax - 3.5f, ay - 1.5f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 3.5f, ay - 1.5f);
    g.setColour (hot ? primary() : secondary());
    g.strokePath (arrow, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved,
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
    label.setColour (juce::Label::textColourId, primary());
}

void ConsoleLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (surface());
    g.setColour (hairline());
    g.drawRect (0, 0, w, h, 1);
}

void ConsoleLook::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                     bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                     bool hasSubMenu, const juce::String& text, const juce::String& shortcut,
                                     const juce::Drawable*, const juce::Colour*)
{
    if (isSeparator)
    {
        g.setColour (hairline());
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    auto r = area.reduced (4, 1);
    if (isHighlighted && isActive)
    {
        g.setColour (accentWash());
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }

    g.setColour (isActive ? primary() : tertiary());
    g.setFont (font (13.0f, isTicked ? Weight::semibold : Weight::regular));
    auto textArea = r.withTrimmedLeft (isTicked ? 22 : 10).withTrimmedRight (8);
    if (isTicked)
    {
        g.setColour (accent());
        g.fillEllipse ((float) r.getX() + 8.0f, (float) r.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setColour (isActive ? primary() : tertiary());
    }
    g.drawFittedText (text, textArea, juce::Justification::centredLeft, 1, 1.0f);

    if (shortcut.isNotEmpty())
    {
        g.setFont (font (12.0f, Weight::regular));
        g.setColour (secondary());
        g.drawText (shortcut, textArea, juce::Justification::centredRight, true);
    }
    juce::ignoreUnused (hasSubMenu);
}

juce::Font ConsoleLook::getPopupMenuFont()
{
    return font (13.0f, Weight::regular);
}

juce::Font ConsoleLook::getLabelFont (juce::Label&)
{
    return font (12.0f, Weight::medium);
}
}
