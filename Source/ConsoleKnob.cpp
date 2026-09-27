#include "ConsoleKnob.h"

namespace fr::ui
{
juce::Colour accentColour (Accent a)
{
    switch (a)
    {
        case Accent::gold:  return gold();
        case Accent::teal:  return teal();
        case Accent::split: break;
    }
    return text();
}

// ---------------------------------------------------------------------------

Dial::Dial (Tier t, Accent a) : tier (t), accent (a)
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                         juce::MathConstants<float>::pi * 2.75f, true);
    setScrollWheelEnabled (true);
    setWantsKeyboardFocus (true);
    setRepaintsOnMouseActivity (true);
    setPopupMenuEnabled (false);
}

float Dial::dragExtent (Tier t, bool fine) noexcept
{
    float px = 240.0f;
    switch (t)
    {
        case Tier::hero:      px = 320.0f; break;
        case Tier::heroSmall: px = 300.0f; break;
        case Tier::primary:   px = 240.0f; break;
        case Tier::compact:   px = 200.0f; break;
    }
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

// ---------------------------------------------------------------------------

ConsoleKnob::ConsoleKnob (const juce::String& title, Tier tier, Accent accent)
    : title_ (title), dial_ (tier, accent)
{
    addAndMakeVisible (dial_);
    dial_.setTitle (title);
    dial_.setName (title);
    dial_.onValueChange = [this] { repaint (readoutBox()); };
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
        dial_.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));

    help_ = helpSentence;
    dial_.setHelpText (helpSentence);
    dial_.setComponentID (paramId);
    repaint();
}

ConsoleKnob::Metrics ConsoleKnob::metrics (Tier t) noexcept
{
    switch (t)
    {
        case Tier::hero:
        case Tier::heroSmall: return { 15.0f, 16.0f, 20, 24, 124, 6 };
        case Tier::primary:   return { 12.5f, 12.5f, 18, 20, 96, 4 };
        case Tier::compact:   return { 11.5f, 11.5f, 16, 18, 82, 3 };
    }
    return { 12.5f, 12.5f, 18, 20, 96, 4 };
}

int ConsoleKnob::dialSize (Tier t) noexcept
{
    switch (t)
    {
        case Tier::hero:      return 152;
        case Tier::heroSmall: return 132;   // 152 / 1.15
        case Tier::primary:   return 76;
        case Tier::compact:   return 44;
    }
    return 68;
}

// Dial bounds carry a 4-unit margin on every side for the focus ring.
int ConsoleKnob::cellHeight (Tier t) noexcept
{
    const auto m = metrics (t);
    const int dial = dialSize (t == Tier::heroSmall ? Tier::hero : t) + 8;
    return m.titleH + m.gap + dial + m.gap + m.readoutH;
}

int ConsoleKnob::minCellWidth (Tier t) noexcept
{
    return juce::jmax (metrics (t).readoutW, dialSize (t) + 8);
}

juce::Rectangle<int> ConsoleKnob::titleBox() const
{
    return getLocalBounds().removeFromTop (metrics (dial_.tier).titleH);
}

juce::Rectangle<int> ConsoleKnob::readoutBox() const
{
    const auto m = metrics (dial_.tier);
    return getLocalBounds().removeFromBottom (m.readoutH)
                           .withSizeKeepingCentre (juce::jmin (m.readoutW, getWidth()), m.readoutH);
}

void ConsoleKnob::resized()
{
    const auto m = metrics (dial_.tier);
    auto r = getLocalBounds();
    r.removeFromTop (m.titleH + m.gap);
    r.removeFromBottom (m.readoutH + m.gap);
    const int d = dialSize (dial_.tier) + 8;
    dial_.setBounds (r.withSizeKeepingCentre (d, d));
}

void ConsoleKnob::paint (juce::Graphics& g)
{
    const auto m = metrics (dial_.tier);
    const bool hero = dial_.tier == Tier::hero || dial_.tier == Tier::heroSmall;
    const bool hot = dial_.isMouseOverOrDragging() || isMouseOver (true);
    const auto accent = accentColour (dial_.accent);

    g.setFont (font (m.titlePx, true));
    g.setColour (hero ? accent : (hot ? text() : muted()));
    g.drawFittedText (title_, titleBox(), juce::Justification::centred, 1, 0.8f);

    const auto cell = readoutBox().toFloat();
    g.setColour (well());
    g.fillRoundedRectangle (cell, 3.0f);
    g.setColour (hot ? trackHover (accent) : hair());
    g.drawRoundedRectangle (cell.reduced (0.5f), 3.0f, 1.0f);

    g.setColour (text());
    g.setFont (font (m.readoutPx, hero));
    g.drawFittedText (valueText(), cell.toNearestInt().reduced (4, 0),
                      juce::Justification::centred, 1, 0.8f);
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
    return { [] (double v)
             {
                 const auto t = fixed (v, 1);
                 return (v > 0.049 ? "+" + t : t) + " dB";
             },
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
