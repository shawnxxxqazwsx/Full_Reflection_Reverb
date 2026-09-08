#include "ElevationComponent.h"

ElevationComponent::ElevationComponent (FullReflectionReverbProcessor& p)
    : proc_ (p)
{
    setRepaintsOnMouseActivity (true);
    setTooltip (fr::ceilingHonestyTooltip (fr::CeilingType::flat));
    listened_.addArray ({
        IDs::roomWidth, IDs::roomHeight, IDs::ceilingType,
        IDs::srcX, IDs::srcZ, IDs::lisX, IDs::lisZ
    });
    for (const auto& id : listened_)
        proc_.apvts.addParameterListener (id, this);
}

ElevationComponent::~ElevationComponent()
{
    for (const auto& id : listened_)
        proc_.apvts.removeParameterListener (id, this);
}

float ElevationComponent::read (const char* id) const
{
    if (auto* p = proc_.apvts.getRawParameterValue (id))
        return p->load();
    return 0.0f;
}

void ElevationComponent::parameterChanged (const juce::String&, float)
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ElevationComponent> (this)]
    {
        if (safe != nullptr)
            safe->repaint();
    });
}

juce::Rectangle<float> ElevationComponent::hallRect() const
{
    auto r = getLocalBounds().toFloat();
    // Wide strip (under Plan) keeps the H brace reachable; tall dock is fallback.
    if (r.getWidth() >= r.getHeight() * 1.35f)
    {
        r.reduce (10.0f, 3.0f);
        r.removeFromTop (17.0f);
        r.removeFromLeft (40.0f);
        r.removeFromRight (8.0f);
        r.removeFromBottom (13.0f);
        return r;
    }
    r.reduce (8.0f, 26.0f);
    r.removeFromLeft (30.0f);
    r.removeFromRight (6.0f);
    r.removeFromBottom (16.0f);
    return r;
}

bool ElevationComponent::overHeightGrip (juce::Point<float> p) const
{
    const auto hall = hallRect();
    const float hx = hall.getX() - 16.0f;
    return std::abs (p.x - hx) <= 10.0f
        && p.y >= hall.getY() - 6.0f
        && p.y <= hall.getBottom() + 6.0f;
}

void ElevationComponent::paint (juce::Graphics& g)
{
    g.fillAll (PlanLook::field);

    const float W = juce::jmax (0.5f, read (IDs::roomWidth));
    const float H = juce::jmax (0.5f, read (IDs::roomHeight));
    const auto ceil = (fr::CeilingType) juce::jlimit (0, fr::kNumCeilingTypes - 1,
                                                      juce::roundToInt (read (IDs::ceilingType)));

    g.setColour (PlanLook::gold);
    g.setFont (PlanLook::font (10.5f, true));
    g.drawFittedText ("ELEVATION", { 8, 2, 88, 16 },
                      juce::Justification::centredLeft, 1);
    g.setColour (PlanLook::muted);
    g.setFont (PlanLook::font (9.5f));
    g.drawFittedText (fr::ceilingTypeLabel (ceil),
                      { 96, 2, getWidth() - 104, 16 }, juce::Justification::centredRight, 1);

    const auto hall = hallRect();
    const float floorY = hall.getBottom();
    const float left = hall.getX();
    const float right = hall.getRight();

    float wallTop = hall.getY();
    auto roof = PlanLook::ceilingPath (ceil, hall, wallTop);

    const float thick = 2.4f;
    g.setColour (PlanLook::gold);
    g.drawLine (left, floorY, right, floorY, PlanLook::boundary);
    g.drawLine (left, floorY, left, wallTop, PlanLook::boundary);
    g.drawLine (right, floorY, right, wallTop, PlanLook::boundary);
    g.drawLine (left + thick, floorY - 0.5f, left + thick, wallTop, PlanLook::hairline);
    g.drawLine (right - thick, floorY - 0.5f, right - thick, wallTop, PlanLook::hairline);
    g.strokePath (roof, juce::PathStrokeType (PlanLook::boundary,
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    if (ceil == fr::CeilingType::dome)
    {
        const float cx = hall.getCentreX();
        const float ry = juce::jmax (6.0f, wallTop - hall.getY());
        const float span = hall.getWidth();
        juce::Path inner;
        inner.addCentredArc (cx, wallTop, span * 0.32f, ry * 0.55f, 0.0f,
                             juce::MathConstants<float>::pi,
                             juce::MathConstants<float>::twoPi, true);
        PlanLook::dashedStroke (g, inner, PlanLook::goldDim, PlanLook::dashStroke);

        juce::Path crown;
        const float peakY = hall.getY();
        crown.addTriangle (cx - 4.0f, peakY + 1.0f, cx + 4.0f, peakY + 1.0f, cx, peakY - 5.0f);
        g.setColour (PlanLook::gold);
        g.fillPath (crown);
    }

    const float hx = left - 16.0f;
    juce::Path brace;
    brace.startNewSubPath (hx, hall.getY());
    brace.lineTo (hx, floorY);
    PlanLook::dashedStroke (g, brace, PlanLook::gold, PlanLook::hairline);
    g.setColour (PlanLook::gold);
    g.drawLine (hx - 3.5f, hall.getY(), hx + 3.5f, hall.getY(), PlanLook::hairline);
    g.drawLine (hx - 3.5f, floorY, hx + 3.5f, floorY, PlanLook::hairline);
    g.setColour (PlanLook::gold);
    g.setFont (PlanLook::font (10.0f, true));
    g.drawFittedText ("H", (int) hx - 14, (int) hall.getCentreY() - 16, 16, 14,
                      juce::Justification::centred, 1);
    g.drawFittedText (juce::String (H, 1) + " m",
                      (int) hx - 18, (int) hall.getCentreY() - 2, 36, 14,
                      juce::Justification::centred, 1);

    const float wy = floorY + 10.0f;
    g.setColour (PlanLook::gold);
    g.drawLine (left, wy, right, wy, PlanLook::hairline);
    g.drawLine (left, wy - 3.0f, left, wy + 3.0f, PlanLook::hairline);
    g.drawLine (right, wy - 3.0f, right, wy + 3.0f, PlanLook::hairline);
    g.setColour (PlanLook::muted);
    g.setFont (PlanLook::font (8.5f));
    g.drawFittedText ("Width", (int) left, (int) wy + 2, (int) hall.getWidth(), 12,
                      juce::Justification::centred, 1);

    auto xOf = [&] (float x) { return left + (x / W) * hall.getWidth(); };
    auto yOf = [&] (float z) { return floorY - (z / H) * hall.getHeight(); };

    const auto s = juce::Point<float> (xOf (read (IDs::srcX)), yOf (read (IDs::srcZ)));
    const auto l = juce::Point<float> (xOf (read (IDs::lisX)), yOf (read (IDs::lisZ)));
    g.setColour (PlanLook::gold);
    g.fillEllipse (s.x - 3.2f, s.y - 3.2f, 6.4f, 6.4f);
    g.setColour (PlanLook::teal);
    g.drawEllipse (l.x - 3.6f, l.y - 3.6f, 7.2f, 7.2f, 1.2f);
}

juce::String ElevationComponent::getTooltip()
{
    return fr::ceilingHonestyTooltip ((fr::CeilingType) juce::jlimit (
        0, fr::kNumCeilingTypes - 1, juce::roundToInt (read (IDs::ceilingType))));
}

void ElevationComponent::mouseDown (const juce::MouseEvent& e)
{
    dragging_ = overHeightGrip (e.position);
    if (! dragging_)
        return;
    startH_ = read (IDs::roomHeight);
    startMouseY_ = e.position.y;
    startPxPerM_ = hallRect().getHeight() / juce::jmax (0.01f, startH_);
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc_.apvts.getParameter (IDs::roomHeight)))
        p->beginChangeGesture();
}

void ElevationComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging_)
        return;
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc_.apvts.getParameter (IDs::roomHeight));
    if (p == nullptr)
        return;
    const float dy = (startMouseY_ - e.position.y) / juce::jmax (1.0e-3f, startPxPerM_);
    const auto r = p->getNormalisableRange();
    const float h = juce::jlimit (r.start, r.end, startH_ + dy);
    p->setValueNotifyingHost (p->convertTo0to1 (h));
}

void ElevationComponent::mouseUp (const juce::MouseEvent&)
{
    if (dragging_)
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc_.apvts.getParameter (IDs::roomHeight)))
            p->endChangeGesture();
    dragging_ = false;
}

void ElevationComponent::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (overHeightGrip (e.position) ? juce::MouseCursor::UpDownResizeCursor
                                                : juce::MouseCursor::NormalCursor);
}
