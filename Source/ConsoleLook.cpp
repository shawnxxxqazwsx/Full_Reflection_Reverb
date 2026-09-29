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

    // Fixed pixels. Do not scale these by radius.
    constexpr float kContactStroke = 8.0f;
    constexpr int kContactBlur = 7;
    constexpr int kContactOffsetY = 2;
    constexpr float kContactAlpha = 0.40f;
    constexpr float kBevelStroke = 1.75f;
    constexpr int kInnerBlur = 2;
    constexpr int kInnerOffsetY = 1;

    // Full soft contact shadow under the whole cap. Strongest under the bottom,
    // still visible along the sides. Blur and offset are consistent and not scaled
    // by knob radius.
    const juce::Image& contactShadow (float radius)
    {
        const int key = juce::roundToInt (radius * 4.0f);
        static std::map<int, juce::Image> cache;
        if (const auto found = cache.find (key); found != cache.end())
            return found->second;

        const float R = (float) key / 4.0f;
        const int blur = juce::roundToInt (juce::jlimit (5.0f, 9.0f, 5.0f + R * 0.025f));
        const int offsetY = juce::roundToInt (juce::jlimit (2.0f, 5.0f, 2.0f + R * 0.018f));
        const int offsetX = juce::roundToInt (juce::jlimit (0.0f, 2.0f, 0.4f + R * 0.008f));
        const int pad = blur * 2 + offsetY + 8;
        const int dim = juce::roundToInt (R * 2.0f) + pad * 2;
        juce::Image img (juce::Image::ARGB, juce::jmax (1, dim), juce::jmax (1, dim), true);
        juce::Graphics ig (img);
        const float cx = img.getWidth() * 0.5f;
        const float cy = img.getHeight() * 0.5f;

        juce::Path disc;
        disc.addEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);

        // Soft ambient contact shadow visible around the entire cap (including sides and upper rim)
        juce::DropShadow (shadow().withAlpha (0.28f), blur, { 0, 1 })
            .drawForPath (ig, disc);

        // Directional soft contact shadow strongest under the bottom, spreading along the sides
        juce::DropShadow (shadow().withAlpha (0.50f), blur + 2, { offsetX, offsetY })
            .drawForPath (ig, disc);

        return cache.emplace (key, std::move (img)).first->second;
    }

    // Baby Audio fine-grain texture for the near-black knob disc:
    // A very fine, sparse, low-contrast speckle simulating matte injection-molded plastic.
    // Cached per face radius to avoid re-generating on every repaint.
    const juce::Image& knobDiscTexture (float faceRadius)
    {
        const int key = juce::roundToInt (faceRadius * 4.0f);
        static std::map<int, juce::Image> cache;
        if (const auto found = cache.find (key); found != cache.end())
            return found->second;

        const float face = (float) key / 4.0f;
        const int dim = juce::jmax (1, (int) std::ceil (face * 2.0f));
        juce::Image img (juce::Image::ARGB, dim, dim, true);

        const float cx = (float) dim * 0.5f;
        const float cy = (float) dim * 0.5f;
        const float rLimitSq = (face - 0.5f) * (face - 0.5f);

        // Deterministic PRNG using PCG-like integer hash
        auto hash2d = [] (uint32_t x, uint32_t y) -> uint32_t
        {
            uint32_t h = x * 374761393u + y * 668265263u + 0x9E3779B9u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return h ^ (h >> 16);
        };

        juce::Image::BitmapData bdata (img, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < dim; ++y)
        {
            const float dy = (float) y + 0.5f - cy;
            for (int x = 0; x < dim; ++x)
            {
                const float dx = (float) x + 0.5f - cx;
                if (dx * dx + dy * dy >= rLimitSq)
                    continue;

                uint32_t h = hash2d ((uint32_t) x, (uint32_t) y);
                // Sparse speckle: ~14% probability of a speckle
                const uint32_t prob = h % 1000;
                if (prob < 140)
                {
                    // Extremely subtle, low-contrast matte speckle:
                    // mostly slight lift/light speckles (alpha 0.04 ~ 0.09, warm light grey)
                    // or subtle dark speckles (alpha 0.04 ~ 0.08, black)
                    if (prob < 105)
                    {
                        // Light speckle: very fine, low-contrast
                        const float alpha = 0.040f + 0.050f * ((float) (h >> 16 & 0xFF) / 255.0f);
                        const uint8_t a = (uint8_t) juce::roundToInt (alpha * 255.0f);
                        const uint8_t lum = (uint8_t) (190 + (h >> 24 & 0x3F)); // 190..253
                        bdata.setPixelColour (x, y, juce::Colour (lum, lum, lum, a));
                    }
                    else
                    {
                        // Dark micro-speckle
                        const float alpha = 0.040f + 0.040f * ((float) (h >> 16 & 0xFF) / 255.0f);
                        const uint8_t a = (uint8_t) juce::roundToInt (alpha * 255.0f);
                        bdata.setPixelColour (x, y, juce::Colour ((uint8_t) 0, (uint8_t) 0, (uint8_t) 0, a));
                    }
                }
            }
        }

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
    // Proportional shoulder thickness matching photographic reference close-up:
    // knobs have a substantial raised rim (~14.5% of radius), and meter ring stays at 12px.
    const float rimThickness = (R >= 120.0f) ? 12.0f : juce::jlimit (3.4f, 13.0f, R * 0.145f);
    const float face = juce::jmax (1.0f, R - rimThickness);
    const auto& shade = contactShadow (R);
    g.drawImage (shade,
                 c.x - shade.getWidth() * 0.5f, c.y - shade.getHeight() * 0.5f,
                 (float) shade.getWidth(), (float) shade.getHeight(),
                 0, 0, shade.getWidth(), shade.getHeight());

    // Continuous light-grey raised rim wrapping the FULL circle.
    // Highlight on upper-left, slightly darker on lower-right.
    const float angleHighlight = -0.75f * juce::MathConstants<float>::pi; // 135 deg / upper-left (-X, -Y)
    const float gradRadius = R * 1.10f;
    const auto dir = juce::Point<float> (std::cos (angleHighlight), std::sin (angleHighlight));
    const auto pHighlight = c + dir * gradRadius;
    const auto pShadow = c - dir * gradRadius;

    // Rim base fill: linear gradient from bright light-grey on upper-left to neutral grey on lower-right
    juce::ColourGradient rimGrad (juce::Colour (0xffECEEF1), pHighlight.x, pHighlight.y,
                                  juce::Colour (0xffB8BAC4), pShadow.x, pShadow.y, false);
    g.setGradientFill (rimGrad);
    g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);

    // Subtle crisp outer edge highlight on upper-left, soft shaded edge on lower-right
    juce::ColourGradient outerEdgeGrad (juce::Colour (0xffFFFFFF).withAlpha (0.95f), pHighlight.x, pHighlight.y,
                                        juce::Colour (0xff8E919B).withAlpha (0.50f), pShadow.x, pShadow.y, false);
    g.setGradientFill (outerEdgeGrad);
    g.drawEllipse (c.x - R + 0.5f, c.y - R + 0.5f, (R - 0.5f) * 2.0f, (R - 0.5f) * 2.0f, 1.0f);

    // Subtle cylindrical rim crown highlight along the upper-left crest
    const float midR = (R + face) * 0.5f;
    juce::ColourGradient crestGrad (juce::Colour (0xffFFFFFF).withAlpha (0.55f), pHighlight.x, pHighlight.y,
                                    juce::Colour (0xffB0B3BD).withAlpha (0.10f), pShadow.x, pShadow.y, false);
    g.setGradientFill (crestGrad);
    g.drawEllipse (c.x - midR, c.y - midR, midR * 2.0f, midR * 2.0f, 1.0f);

    // Near-black knob face
    g.setColour (juce::Colour (0xff101114));
    g.fillEllipse (c.x - face, c.y - face, face * 2.0f, face * 2.0f);

    // Inner bevel transition between face and raised rim:
    // Upper-left inner wall is in shadow (dark recess),
    // lower-right inner wall catches the light coming across the face!
    juce::ColourGradient innerEdgeGrad (juce::Colour (0xff000000).withAlpha (0.85f), pHighlight.x, pHighlight.y,
                                        juce::Colour (0xffE2E5EB).withAlpha (0.70f), pShadow.x, pShadow.y, false);
    g.setGradientFill (innerEdgeGrad);
    g.drawEllipse (c.x - face, c.y - face, face * 2.0f, face * 2.0f, 1.0f);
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

    // Baby Audio fine-grain texture applied ONLY inside the near-black knob disc,
    // UNDER the colored arc, tick, and pointer so those stay crisp.
    {
        const float rimThickness = (R >= 120.0f) ? 12.0f : juce::jlimit (3.4f, 13.0f, R * 0.145f);
        const float face = juce::jmax (1.0f, R - rimThickness);
        const auto& tex = knobDiscTexture (face);
        g.drawImage (tex,
                     c.x - (float) tex.getWidth() * 0.5f,
                     c.y - (float) tex.getHeight() * 0.5f,
                     (float) tex.getWidth(), (float) tex.getHeight(),
                     0, 0, tex.getWidth(), tex.getHeight());
    }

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
        // Flat circular seat matching the meter badges (flat chip fill, thin outline, no 3D bevel/shadow/cap)
        const auto seat = juce::Rectangle<float> (b.getWidth() * 0.5f - 10.0f, 7.0f, 20.0f, 20.0f);
        g.setColour (down ? chip().darker (0.04f) : (highlighted ? chip().brighter (0.02f) : chip()));
        g.fillEllipse (seat);
        g.setColour (on ? accent().withAlpha (0.65f) : neuDark().withAlpha (down ? 0.55f : 0.35f));
        g.drawEllipse (seat, 1.0f);

        // Flat indicator dot (6x6 circle matching the meter badges)
        auto dot = juce::Rectangle<float> (seat.getCentreX() - 3.0f, seat.getCentreY() - 3.0f, 6.0f, 6.0f);
        if (on)
        {
            g.setColour (accent());
            g.fillEllipse (dot);
        }
        else
        {
            g.setColour (neuDark().withAlpha (0.60f));
            g.fillEllipse (dot);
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
        return;
    }

    // Default button style (flat pill matching the meter readout badges)
    const float pillRadius = juce::jmin (12.0f, r.getHeight() * 0.5f);
    g.setColour (down ? chip().darker (0.04f) : (highlighted ? chip().brighter (0.02f) : chip()));
    g.fillRoundedRectangle (r, pillRadius);
    g.setColour (neuDark().withAlpha (down ? 0.55f : 0.35f));
    g.drawRoundedRectangle (r, pillRadius, 1.0f);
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
    {
        bounds.removeFromRight (12);
        g.setFont (font (11.5f, Weight::medium));
        g.setColour (hdrText());
        g.drawFittedText (b.getButtonText(), bounds, juce::Justification::centred, 1, 1.0f);
        return;
    }

    g.setFont (font (11.0f, Weight::semibold));
    g.setColour (text());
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

    // Flat pill matching the IN / OUT / ER / LATE meter readout pills:
    // flat chip() fill, thin neuDark() 0.35f outline, corner radius 12.0f.
    // When down/pressed or highlighted, slightly adjust opacity/tint.
    // Active/selected action highlighted with brand magenta accent.
    const float radius = juce::jmin (12.0f, r.getHeight() * 0.5f);
    g.setColour (down ? chip().darker (0.04f) : (highlighted ? chip().brighter (0.02f) : chip()));
    g.fillRoundedRectangle (r, radius);

    g.setColour (on ? accent().withAlpha (0.65f) : neuDark().withAlpha (down ? 0.55f : 0.35f));
    g.drawRoundedRectangle (r, radius, 1.0f);

    // Indicator dot: 6x6 circle at (r.getX() + 10.0f, r.getCentreY() - 3.0f), matching meter badges
    auto dot = juce::Rectangle<float> (r.getX() + 10.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    if (on)
    {
        g.setColour (accent());
        g.fillEllipse (dot);
    }
    else
    {
        g.setColour (neuDark().withAlpha (0.60f));
        g.fillEllipse (dot);
    }

    g.setFont (font (11.0f, on ? Weight::bold : Weight::medium));
    g.setColour (on ? text() : text2());
    g.drawFittedText (b.getButtonText(),
                      b.getLocalBounds().withTrimmedLeft (24).withTrimmedRight (8),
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
    // Flat pill matching the IN / OUT / ER / LATE meter readout pills:
    // flat chip() fill, thin neuDark() 0.35f outline.
    g.setColour (chip());
    g.fillRoundedRectangle (r, radius);
    g.setColour (box.hasKeyboardFocus (true) ? accent().withAlpha (0.70f) : neuDark().withAlpha (0.35f));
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
