#include "ConsoleLook.h"

#include <map>

namespace fr::ui
{
namespace
{
    juce::Point<float> onCircle (juce::Point<float> c, float radius, float angle)
    {
        return { c.x + std::sin (angle) * radius, c.y - std::cos (angle) * radius };
    }

    // Fixed pixels. The blur is not scaled by radius, so RT60 and the meter
    // do not turn into a wide mask. Light comes from the upper left.
    constexpr float kShadeStroke = 4.0f;
    constexpr int kShadeBlur = 8;
    constexpr int kShadeOX = 2;
    constexpr int kShadeOY = 3;
    constexpr float kShadeAlpha = 0.55f;

    const juce::Image& contactShadow (float radius)
    {
        const int key = juce::roundToInt (radius * 4.0f);
        static std::map<int, juce::Image> cache;
        if (const auto found = cache.find (key); found != cache.end())
            return found->second;

        const float R = (float) key / 4.0f;
        const int pad = (int) std::ceil (kShadeStroke * 0.5f) + kShadeBlur
                      + juce::jmax (kShadeOX, kShadeOY) + 2;
        const int dim = juce::roundToInt (R * 2.0f) + pad * 2;
        juce::Image img (juce::Image::ARGB, juce::jmax (1, dim), juce::jmax (1, dim), true);
        juce::Graphics ig (img);
        const float cx = img.getWidth() * 0.5f;
        const float cy = img.getHeight() * 0.5f;

        // Full circle, only the rim. DropShadow of a filled disc is what
        // became the wide grey mask.
        juce::Path circle;
        circle.addEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);
        juce::Path rim;
        juce::PathStrokeType (kShadeStroke, juce::PathStrokeType::curved,
                              juce::PathStrokeType::butt)
            .createStrokedPath (rim, circle);

        juce::DropShadow (shadow().withAlpha (kShadeAlpha), kShadeBlur, { kShadeOX, kShadeOY })
            .drawForPath (ig, rim);

        return cache.emplace (key, std::move (img)).first->second;
    }
}

ConsoleLook::ConsoleLook()
{
    setColour (juce::Slider::rotarySliderFillColourId, text());
    setColour (juce::ComboBox::backgroundColourId, white());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::outlineColourId, neuDark().withAlpha (0.45f));
    setColour (juce::ComboBox::arrowColourId, text2());
    setColour (juce::PopupMenu::backgroundColourId, white());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, panelTop());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::Label::textColourId, text());
}

void paintRaisedBevel (juce::Graphics& g, juce::Point<float> c, float R)
{
    const float rim = raisedRimPx (R);
    const float face = juce::jmax (1.0f, R - rim);
    const auto& shade = contactShadow (R);
    g.drawImage (shade,
                 c.x - shade.getWidth() * 0.5f, c.y - shade.getHeight() * 0.5f,
                 (float) shade.getWidth(), (float) shade.getHeight(),
                 0, 0, shade.getWidth(), shade.getHeight());

    // Continuous light-grey cap. Highlight upper-left, slightly darker
    // lower-right. The gradient is clipped to the rim, not painted across
    // the black face.
    juce::Path ring;
    ring.addEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);
    ring.addEllipse (c.x - face, c.y - face, face * 2.0f, face * 2.0f);
    ring.setUsingNonZeroWinding (false);
    juce::ColourGradient metal (bezTop(), c.x - R * 0.7f, c.y - R * 0.7f,
                                bezBot(), c.x + R * 0.7f, c.y + R * 0.7f, false);
    g.setGradientFill (metal);
    g.fillPath (ring);

    g.setColour (juce::Colour (0xff040405));
    g.fillEllipse (c.x - face, c.y - face, face * 2.0f, face * 2.0f);
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                    float pos, float a0, float a1, juce::Slider& s)
{
    float R = 0.5f * (float) juce::jmin (w, h);
    if (s.getProperties().contains ("frrRadius"))
        R = (float) (double) s.getProperties()["frrRadius"];
    const juce::Point<float> c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
    const bool hot = s.isMouseOverOrDragging();
    const auto props = s.getProperties();
    const auto group = groupOf ((Group) (int) props.getWithDefault ("frrGroup", 0));
    const bool bipolar = (int) props.getWithDefault ("frrBipolar", 0) != 0;
    const float neutral = (float) (double) props.getWithDefault ("frrNeutral", 0.5);

    const float arcW = R >= 60.0f ? 3.5f : R >= 30.0f ? 2.25f : 2.0f;
    const float trackW = R >= 60.0f ? 2.0f : R >= 30.0f ? 1.25f : 1.1f;
    const float dotR = juce::jmin (3.2f, juce::jmax (1.8f, 0.065f * R));
    const float arcR = R * 0.64f;
    paintRaisedBevel (g, c, R);

    auto angleOf = [&] (float v)
    {
        return a0 + juce::jlimit (0.0f, 1.0f, v) * (a1 - a0);
    };

    const juce::PathStrokeType trackStroke (trackW, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded);
    const juce::PathStrokeType valueStroke (arcW, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (hot ? group.dim : trackArc());
    g.strokePath (track, trackStroke);

    const float from = bipolar ? angleOf (neutral) : a0;
    const float to = angleOf (pos);

    if (bipolar)
    {
        const float len = trackW + 3.0f;
        const auto dir = onCircle ({ 0.0f, 0.0f }, 1.0f, from);
        const auto p0 = c + dir * (arcR - len * 0.5f);
        const auto p1 = c + dir * (arcR + len * 0.5f);
        juce::Path tick;
        tick.startNewSubPath (p0);
        tick.lineTo (p1);
        g.setColour (trackTick());
        g.strokePath (tick, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::butt));
    }

    g.setColour (group.lit);
    if (std::abs (to - from) < 1.0e-4f)
    {
        const auto p = onCircle (c, arcR, from);
        g.fillEllipse (juce::Rectangle<float> (arcW, arcW).withCentre (p));
    }
    else
    {
        juce::Path value;
        value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f,
                             juce::jmin (from, to), juce::jmax (from, to), true);
        g.strokePath (value, valueStroke);
    }

    const auto dot = onCircle (c, R * 0.40f, to);
    g.setColour (group.hot);
    g.fillEllipse (juce::Rectangle<float> (dotR * 2.0f, dotR * 2.0f).withCentre (dot));

    if (s.hasKeyboardFocus (false))
    {
        g.setColour (accent().withAlpha (0.60f));
        g.drawEllipse (c.x - R - 3.0f, c.y - R - 3.0f, (R + 3.0f) * 2.0f, (R + 3.0f) * 2.0f, 1.5f);
    }
}

void ConsoleLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                        bool highlighted, bool down)
{
    const auto role = b.getProperties()["role"].toString();
    if (role == "tab")
    {
        const bool on = b.getToggleState();
        const auto seat = juce::Rectangle<float> (b.getWidth() * 0.5f - 10.5f, 6.0f, 21.0f, 21.0f);
        g.setColour (white().withAlpha (0.90f));
        g.fillEllipse (seat.translated (-1.0f, -1.0f));
        g.setColour (neuDark().withAlpha (0.60f));
        g.fillEllipse (seat.translated (1.2f, 1.6f).reduced (1.0f));
        juce::ColourGradient seatFill (ledSeatTop(), seat.getX(), seat.getY(),
                                       ledSeatBot(), seat.getX(), seat.getBottom(), false);
        g.setGradientFill (seatFill);
        g.fillEllipse (seat);

        auto lamp = seat.reduced (3.0f);
        if (on)
        {
            g.setColour (glow().withAlpha (0.55f));
            g.fillEllipse (lamp.expanded (4.0f));
            juce::ColourGradient lit (accentLight(), lamp.getX(), lamp.getY(),
                                      accent(), lamp.getX(), lamp.getBottom(), false);
            g.setGradientFill (lit);
            g.fillEllipse (lamp);
            g.setColour (white().withAlpha (0.55f));
            g.fillEllipse (lamp.getX() + 2.0f, lamp.getY() + 1.5f, lamp.getWidth() * 0.45f, lamp.getHeight() * 0.35f);
        }
        else
        {
            juce::ColourGradient off (ledOffTop(), lamp.getX(), lamp.getY(),
                                      ledOffBot(), lamp.getX(), lamp.getBottom(), false);
            g.setGradientFill (off);
            g.fillEllipse (lamp);
            if (highlighted)
            {
                g.setColour (accent().withAlpha (0.25f));
                g.fillEllipse (lamp);
            }
        }
        if (down)
        {
            g.setColour (black().withAlpha (0.18f));
            g.fillEllipse (seat.reduced (2.0f));
        }
        if (b.hasKeyboardFocus (false))
        {
            g.setColour (accent().withAlpha (0.60f));
            g.drawEllipse (seat.expanded (3.0f), 1.5f);
        }
        return;
    }

    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float radius = r.getHeight() * 0.5f;
    g.setColour (hdrBtn());
    g.fillRoundedRectangle (r, radius);
    g.setColour (highlighted || down ? hdrText2() : hdrEdge());
    g.drawRoundedRectangle (r, radius, 1.0f);

    if (role == "header")
    {
        const float ax = r.getRight() - 12.0f;
        const float ay = r.getCentreY();
        juce::Path arrow;
        arrow.startNewSubPath (ax - 3.0f, ay - 1.2f);
        arrow.lineTo (ax, ay + 1.8f);
        arrow.lineTo (ax + 3.0f, ay - 1.2f);
        g.setColour (hdrText2());
        g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    const auto role = b.getProperties()["role"].toString();
    if (role == "tab")
    {
        const bool on = b.getToggleState();
        g.setFont (font (11.0f, on ? Weight::bold : Weight::semibold, Family::display));
        g.setColour (on ? brandInk() : highlighted ? text() : text2());
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedTop (28),
                          juce::Justification::centred, 1, 1.0f);
        return;
    }

    auto bounds = b.getLocalBounds().reduced (10, 0);
    if (role == "header")
        bounds.removeFromRight (12);
    g.setFont (font (11.5f, Weight::medium));
    g.setColour (hdrText());
    g.drawFittedText (b.getButtonText(), bounds, juce::Justification::centred, 1, 1.0f);
}

void ConsoleLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    const auto role = b.getProperties()["role"].toString();
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);

    if (role == "bypass")
    {
        const float radius = r.getHeight() * 0.5f;
        g.setColour (hdrBtn());
        g.fillRoundedRectangle (r, radius);
        g.setColour (on || highlighted ? accent() : hdrEdge());
        g.drawRoundedRectangle (r, radius, 1.0f);

        const float cx = r.getX() + 16.0f;
        const float cy = r.getCentreY() + 0.5f;
        g.setColour (accent());
        juce::Path arc;
        arc.addCentredArc (cx, cy, 5.2f, 5.2f, 0.0f, 0.70f,
                           juce::MathConstants<float>::twoPi - 0.70f, true);
        g.strokePath (arc, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
        g.drawLine (cx, cy - 7.2f, cx, cy - 0.4f, 1.4f);

        g.setFont (font (11.5f, Weight::medium));
        g.setColour (hdrText());
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (28).reduced (4, 0),
                          juce::Justification::centredLeft, 1, 1.0f);
        return;
    }

    const float radius = r.getHeight() * 0.5f;
    juce::ColourGradient fill (ledSeatTop(), r.getX(), r.getY(),
                               chip(), r.getX(), r.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (neuDark().withAlpha (down ? 0.7f : 0.35f));
    g.drawRoundedRectangle (r, radius, 1.0f);

    auto lamp = juce::Rectangle<float> (r.getX() + 10.0f, r.getCentreY() - 5.0f, 10.0f, 10.0f);
    if (on)
    {
        g.setColour (glow().withAlpha (0.45f));
        g.fillEllipse (lamp.expanded (3.0f));
        g.setColour (accent());
        g.fillEllipse (lamp);
    }
    else
    {
        g.setColour (ledOffBot());
        g.fillEllipse (lamp);
    }

    g.setFont (font (11.0f, Weight::medium));
    g.setColour (text());
    g.drawFittedText (b.getButtonText(),
                      b.getLocalBounds().withTrimmedLeft (28).withTrimmedRight (8),
                      juce::Justification::centredLeft, 1, 1.0f);

    if (b.hasKeyboardFocus (false))
    {
        g.setColour (accent().withAlpha (0.60f));
        g.drawRoundedRectangle (r.expanded (2.0f), radius + 2.0f, 1.5f);
    }
}

void ConsoleLook::drawComboBox (juce::Graphics& g, int w, int h, bool,
                                int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    const float radius = juce::jmin (12.0f, r.getHeight() * 0.5f);
    juce::ColourGradient fill (white(), r.getX(), r.getY(), centreBot(), r.getX(), r.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (box.hasKeyboardFocus (true) ? accent().withAlpha (0.70f) : neuDark().withAlpha (0.55f));
    g.drawRoundedRectangle (r, radius, 1.0f);

    const float ax = (float) w - 14.0f;
    const float ay = (float) h * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath (ax - 3.2f, ay - 1.4f);
    arrow.lineTo (ax, ay + 1.8f);
    arrow.lineTo (ax + 3.2f, ay - 1.4f);
    g.setColour (text2());
    g.strokePath (arrow, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

juce::Font ConsoleLook::getComboBoxFont (juce::ComboBox&)
{
    return font (11.0f, Weight::semibold);
}

void ConsoleLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (10, 0, box.getWidth() - 28, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, text());
}

void ConsoleLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.setColour (white());
    g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 8.0f);
    g.setColour (neuDark().withAlpha (0.45f));
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 8.0f, 1.0f);
}

juce::Font ConsoleLook::getPopupMenuFont()
{
    return font (11.0f, Weight::semibold);
}

juce::Font ConsoleLook::getLabelFont (juce::Label&)
{
    return font (11.0f, Weight::semibold);
}
}
