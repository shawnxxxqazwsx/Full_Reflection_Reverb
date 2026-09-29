#include "ConsoleKnob.h"

namespace fr::ui
{
Dial::Dial (Tier t) : tier (t)
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    // 12 o'clock = 0, clockwise positive: −135° .. +135°.
    setRotaryParameters (-0.75f * juce::MathConstants<float>::pi,
                          0.75f * juce::MathConstants<float>::pi, true);
    setScrollWheelEnabled (true);
    setWantsKeyboardFocus (true);
    setRepaintsOnMouseActivity (true);
    setPopupMenuEnabled (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

float Dial::dragExtent (Tier t, bool fine) noexcept
{
    const float px = t == Tier::hero ? 320.0f : 260.0f;
    return fine ? px * 5.0f : px;
}

void Dial::mouseDown (const juce::MouseEvent& e)
{
    dragging_ = ! e.mods.isPopupMenu() && ! e.mods.isAltDown();
    dragProp_ = valueToProportionOfLength (getValue());
    lastY_ = e.position.y;
    juce::Slider::mouseDown (e);
}

void Dial::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || ! dragging_)
        return;

    const bool fine = e.mods.isShiftDown() || e.mods.isCommandDown() || e.mods.isCtrlDown();
    const float dy = lastY_ - e.position.y;
    lastY_ = e.position.y;
    dragProp_ = juce::jlimit (0.0, 1.0, dragProp_ + (double) (dy / dragExtent (tier, fine)));
    setValue (proportionOfLengthToValue (dragProp_), juce::sendNotificationSync);
}

void Dial::mouseEnter (const juce::MouseEvent& e)
{
    juce::Slider::mouseEnter (e);
    if (auto* p = getParentComponent())
        p->repaint();
}

void Dial::mouseExit (const juce::MouseEvent& e)
{
    juce::Slider::mouseExit (e);
    if (auto* p = getParentComponent())
        p->repaint();
}

void Dial::focusGained (FocusChangeType t)
{
    juce::Slider::focusGained (t);
    repaint();
}

void Dial::focusLost (FocusChangeType t)
{
    juce::Slider::focusLost (t);
    repaint();
}

bool Dial::hitTest (int x, int y)
{
    const auto c = getLocalBounds().getCentre().toFloat();
    float R = 0.5f * (float) juce::jmin (getWidth(), getHeight());
    if (getProperties().contains ("frrRadius"))
        R = (float) (double) getProperties()["frrRadius"];
    return juce::Point<float> ((float) x, (float) y).getDistanceFrom (c) <= R + 4.0f;
}

// ---------------------------------------------------------------------------

ConsoleKnob::ConsoleKnob (const juce::String& title, int diameter, Group group,
                          bool bipolar, LabelStyle labels)
    : title_ (title), group_ (group), labels_ (labels), diameter_ (diameter),
      dial_ (diameter >= 160 ? Tier::hero : Tier::compact)
{
    addAndMakeVisible (dial_);
    dial_.setTitle (title);
    dial_.setName (title);
    dial_.getProperties().set ("frrGroup", (int) group);
    dial_.getProperties().set ("frrBipolar", bipolar ? 1 : 0);
    dial_.getProperties().set ("frrNeutral", 0.5);
    dial_.onValueChange = [this] { repaint(); };
}

ConsoleKnob::~ConsoleKnob()
{
    attachment_.reset();
}

void ConsoleKnob::attach (juce::AudioProcessorValueTreeState& state, const char* paramId,
                          Readout readout, const juce::String& helpSentence)
{
    attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, dial_);

    // The attachment installs the parameter's own text functions; replace them after it.
    dial_.textFromValueFunction = std::move (readout.toText);
    dial_.valueFromTextFunction = std::move (readout.fromText);

    if (auto* p = state.getParameter (paramId))
    {
        dial_.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        dial_.getProperties().set ("frrNeutral", (double) p->getDefaultValue());
    }

    help_ = helpSentence;
    dial_.setHelpText (helpSentence);
    dial_.setComponentID (paramId);
    repaint();
}

void ConsoleKnob::place (int centreX, int centreY, int nameCenterY)
{
    const bool hero = labels_ == LabelStyle::hero;
    const bool page = labels_ == LabelStyle::page;
    const int nameDy = nameCenterY >= 0 ? (nameCenterY - centreY) : (hero ? 124 : 50);
    nameCenterDy_ = nameDy;
    // Ø64 and up: value sits 17 px under the name; smaller knobs use 16.
    const int valueGap = diameter_ >= 64 ? 17 : 16;
    const float namePx = page ? 11.0f : 12.5f;
    const int nameY = centreY + nameDy;
    const int valueY = nameY + valueGap;
    // Bounds stay put. The contact shadow is a fixed handful of pixels and fits.
    const int shadowPad = juce::jmax (8, (int) std::ceil (0.55f * 0.5f * (float) diameter_));
    const int dialBox = diameter_ + shadowPad * 2;
    const int top = centreY - dialBox / 2;
    const int bottom = juce::jmax (valueY + (int) std::ceil (namePx) + 4, top + dialBox);
    const int halfW = juce::jmax (dialBox / 2, page ? 56 : 78);
    setBounds (centreX - halfW, top, halfW * 2, bottom - top);
    const int localCy = centreY - top;
    // Hit disc is R+4. The drawn radius stays `diameter_/2` via frrRadius.
    dial_.getProperties().set ("frrRadius", (double) diameter_ * 0.5);
    dial_.setBounds (halfW - dialBox / 2, localCy - dialBox / 2, dialBox, dialBox);
}

bool ConsoleKnob::hitTest (int x, int y)
{
    return dial_.getBounds().contains (x, y)
        && dial_.hitTest (x - dial_.getX(), y - dial_.getY());
}

void ConsoleKnob::paint (juce::Graphics& g)
{
    const bool page = labels_ == LabelStyle::page;
    const float namePx = page ? 11.0f : 12.5f;
    const float valuePx = namePx;
    const int nameH = (int) std::ceil (namePx) + 2;
    const auto ink = groupOf (group_).ink;

    const int nameY = dial_.getBounds().getCentreY() + nameCenterDy_ - nameH / 2;
    const int valueY = nameY + (diameter_ >= 64 ? 17 : 16);

    auto nameBox = juce::Rectangle<int> (0, nameY, getWidth(), nameH);
    auto valueBox = juce::Rectangle<int> (0, valueY, getWidth(), nameH);

    g.setFont (font (namePx, page ? Weight::bold : Weight::extra)
                   .withExtraKerningFactor (page ? 0.2f / 11.0f : 0.3f / 12.5f));
    g.setColour (text());
    g.drawFittedText (title_, nameBox, juce::Justification::centred, 1, 1.0f);

    g.setColour (ink);
    g.setFont (font (valuePx, page ? Weight::semibold : Weight::medium));
    g.drawFittedText (valueText(), valueBox, juce::Justification::centred, 1, 1.0f);
}

// ---------------------------------------------------------------------------

namespace
{
    double number (const juce::String& s)
    {
        return s.retainCharacters ("0123456789.-+").getDoubleValue();
    }

    juce::String fixed (double v, int decimals)
    {
        // Avoid "-0.0".
        if (std::abs (v) < 0.5 * std::pow (10.0, -decimals))
            v = 0.0;
        return juce::String (v, decimals);
    }
}

namespace fmt
{
ConsoleKnob::Readout seconds()
{
    return { [] (double v) { return fixed (v, 2) + " s"; },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout ms()
{
    return { [] (double v) { return fixed (v, 1) + " ms"; },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout percent()
{
    return { [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; },
             [] (const juce::String& s) { return number (s) / 100.0; } };
}

ConsoleKnob::Readout ratioPercent()
{
    return percent();
}

ConsoleKnob::Readout dB()
{
    return { [] (double v) { return fixed (v, 1) + " dB"; },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout metres()
{
    return { [] (double v) { return fixed (v, 2) + " m"; },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout times()
{
    return { [] (double v) { return u8 ("\xc3\x97") + fixed (v, 2); },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout integer()
{
    return { [] (double v) { return juce::String (juce::roundToInt (v)); },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout beta()
{
    return { [] (double v) { return fixed (v, 3); },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout perMetre()
{
    return { [] (double v) { return fixed (v, 4) + " /m"; },
             [] (const juce::String& s) { return number (s); } };
}

ConsoleKnob::Readout earlyLate()
{
    return { [] (double v)
             {
                 const int late = juce::jlimit (0, 100, juce::roundToInt (v * 100.0));
                 return "E " + juce::String (100 - late) + u8 (" \xc2\xb7 ") + juce::String (late) + " L";
             },
             [] (const juce::String& s)
             {
                 // "E 30 · 70 L" or a bare late percentage.
                 const auto tail = s.fromLastOccurrenceOf (u8 ("\xc2\xb7"), false, false);
                 return number (tail.isNotEmpty() ? tail : s) / 100.0;
             } };
}
} // namespace fmt
} // namespace fr::ui
