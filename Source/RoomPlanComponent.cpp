#include "RoomPlanComponent.h"

namespace
{
    constexpr float kHit = 11.0f;
    constexpr float kHandleHit = 9.0f;

    bool nearPoint (juce::Point<float> a, juce::Point<float> b, float r)
    {
        return a.getDistanceFrom (b) <= r;
    }
}

RoomPlanComponent::RoomPlanComponent (FullReflectionReverbProcessor& p)
    : proc_ (p)
{
    setRepaintsOnMouseActivity (true);
    listened_.addArray ({
        IDs::roomWidth, IDs::roomDepth,
        IDs::srcX, IDs::srcY, IDs::lisX, IDs::lisY,
        IDs::planShape
    });
    for (const auto& id : listened_)
        proc_.apvts.addParameterListener (id, this);
}

RoomPlanComponent::~RoomPlanComponent()
{
    for (const auto& id : listened_)
        proc_.apvts.removeParameterListener (id, this);
}

float RoomPlanComponent::read (const char* id) const
{
    if (auto* p = proc_.apvts.getRawParameterValue (id))
        return p->load();
    return 0.0f;
}

void RoomPlanComponent::parameterChanged (const juce::String&, float)
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RoomPlanComponent> (this)]
    {
        if (safe != nullptr)
            safe->repaint();
    });
}

RoomPlanComponent::Map RoomPlanComponent::currentMap() const
{
    Map m;
    m.lx = juce::jmax (0.5f, read (IDs::roomWidth));
    m.ly = juce::jmax (0.5f, read (IDs::roomDepth));

    auto inner = getLocalBounds().toFloat().reduced (28.0f, 26.0f);
    inner.removeFromBottom (8.0f);
    const float aspect = m.lx / m.ly;
    float w = inner.getWidth();
    float h = w / aspect;
    if (h > inner.getHeight())
    {
        h = inner.getHeight();
        w = h * aspect;
    }
    m.box = juce::Rectangle<float> (w, h).withCentre (inner.getCentre());
    return m;
}

void RoomPlanComponent::paint (juce::Graphics& g)
{
    g.fillAll (PlanLook::field);

    const auto map = currentMap();
    const auto shape = (fr::PlanShape) juce::jlimit (0, fr::kNumPlanShapes - 1,
                                                     juce::roundToInt (read (IDs::planShape)));
    auto bound = PlanLook::boundaryPath (shape, map.box);

    g.setColour (PlanLook::gold.withMultipliedAlpha (0.070f));
    g.fillPath (bound);

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (bound);
        PlanLook::paintGuides (g, shape, map.box);
    }

    g.setColour (PlanLook::gold);
    g.strokePath (bound, juce::PathStrokeType (PlanLook::boundary,
                                               juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
    const float inset = PlanLook::wallInset (map.box);
    if (map.box.getWidth() > inset * 4.0f && map.box.getHeight() > inset * 4.0f)
    {
        auto inner = PlanLook::boundaryPath (shape, map.box.reduced (inset));
        g.setColour (PlanLook::gold.withMultipliedAlpha (0.78f));
        g.strokePath (inner, juce::PathStrokeType (PlanLook::hairline,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    PlanLook::paintStage (g, map.box);
    PlanLook::paintBoundingBox (g, map.box);
    PlanLook::paintDimArrows (g, map.box);
    PlanLook::paintMarkerS (g, map.toScreen (read (IDs::srcX), read (IDs::srcY)));
    PlanLook::paintMarkerL (g, map.toScreen (read (IDs::lisX), read (IDs::lisY)));
    PlanLook::paintLegend (g, getLocalBounds().toFloat().reduced (6.0f, 4.0f));
}

juce::String RoomPlanComponent::getTooltip()
{
    const auto shape = (fr::PlanShape) juce::jlimit (0, fr::kNumPlanShapes - 1,
                                                     juce::roundToInt (read (IDs::planShape)));
    return fr::planHonestyTooltip (shape);
}

RoomPlanComponent::Hit RoomPlanComponent::hitTest (juce::Point<float> p) const
{
    const auto map = currentMap();
    if (nearPoint (p, map.toScreen (read (IDs::srcX), read (IDs::srcY)), kHit))
        return Hit::source;
    if (nearPoint (p, map.toScreen (read (IDs::lisX), read (IDs::lisY)), kHit + 2.0f))
        return Hit::listener;

    const auto b = map.box;
    if (nearPoint (p, b.getTopLeft(), kHandleHit))     return Hit::cornerTL;
    if (nearPoint (p, b.getTopRight(), kHandleHit))    return Hit::cornerTR;
    if (nearPoint (p, b.getBottomLeft(), kHandleHit))  return Hit::cornerBL;
    if (nearPoint (p, b.getBottomRight(), kHandleHit)) return Hit::cornerBR;
    if (nearPoint (p, { b.getCentreX(), b.getY() }, kHandleHit))        return Hit::depthT;
    if (nearPoint (p, { b.getCentreX(), b.getBottom() }, kHandleHit))   return Hit::depthB;
    if (nearPoint (p, { b.getX(), b.getCentreY() }, kHandleHit))        return Hit::widthL;
    if (nearPoint (p, { b.getRight(), b.getCentreY() }, kHandleHit))    return Hit::widthR;

    const float yW = b.getBottom() + 11.0f;
    if (std::abs (p.y - yW) < 8.0f && p.x >= b.getX() - 6.0f && p.x <= b.getRight() + 6.0f)
        return (p.x < b.getCentreX()) ? Hit::widthL : Hit::widthR;

    return Hit::none;
}

void RoomPlanComponent::applyCursor (Hit h)
{
    switch (h)
    {
        case Hit::source:
        case Hit::listener:
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            break;
        case Hit::widthL:
        case Hit::widthR:
            setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
            break;
        case Hit::depthT:
        case Hit::depthB:
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            break;
        case Hit::cornerTL:
            setMouseCursor (juce::MouseCursor::TopLeftCornerResizeCursor);
            break;
        case Hit::cornerTR:
            setMouseCursor (juce::MouseCursor::TopRightCornerResizeCursor);
            break;
        case Hit::cornerBL:
            setMouseCursor (juce::MouseCursor::BottomLeftCornerResizeCursor);
            break;
        case Hit::cornerBR:
            setMouseCursor (juce::MouseCursor::BottomRightCornerResizeCursor);
            break;
        case Hit::none:
            setMouseCursor (juce::MouseCursor::NormalCursor);
            break;
    }
}

void RoomPlanComponent::beginWrite (const char* id)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc_.apvts.getParameter (id)))
    {
        p->beginChangeGesture();
        begun_.addIfNotAlreadyThere (id);
    }
}

void RoomPlanComponent::writeMetres (const char* id, float metres)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc_.apvts.getParameter (id));
    if (p == nullptr)
        return;
    const auto r = p->getNormalisableRange();
    const float v = juce::jlimit (r.start, r.end, metres);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void RoomPlanComponent::endWrites()
{
    for (const auto& id : begun_)
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc_.apvts.getParameter (id)))
            p->endChangeGesture();
    begun_.clear();
}

void RoomPlanComponent::mouseDown (const juce::MouseEvent& e)
{
    hit_ = hitTest (e.position);
    startMouse_ = e.position;
    startW_ = read (IDs::roomWidth);
    startD_ = read (IDs::roomDepth);
    const auto map = currentMap();
    startPxPerM_ = map.box.getWidth() / juce::jmax (0.01f, map.lx);

    switch (hit_)
    {
        case Hit::source:   beginWrite (IDs::srcX); beginWrite (IDs::srcY); break;
        case Hit::listener: beginWrite (IDs::lisX); beginWrite (IDs::lisY); break;
        case Hit::widthL:
        case Hit::widthR:   beginWrite (IDs::roomWidth); break;
        case Hit::depthT:
        case Hit::depthB:   beginWrite (IDs::roomDepth); break;
        case Hit::cornerTL:
        case Hit::cornerTR:
        case Hit::cornerBL:
        case Hit::cornerBR:
            beginWrite (IDs::roomWidth);
            beginWrite (IDs::roomDepth);
            break;
        case Hit::none: break;
    }
}

void RoomPlanComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (hit_ == Hit::none)
        return;

    const auto map = currentMap();
    const float margin = 0.05f;

    if (hit_ == Hit::source || hit_ == Hit::listener)
    {
        auto m = map.toMetres (e.position);
        m.x = juce::jlimit (margin, startW_ - margin, m.x);
        m.y = juce::jlimit (margin, startD_ - margin, m.y);
        if (hit_ == Hit::source)
        {
            writeMetres (IDs::srcX, m.x);
            writeMetres (IDs::srcY, m.y);
        }
        else
        {
            writeMetres (IDs::lisX, m.x);
            writeMetres (IDs::lisY, m.y);
        }
        return;
    }

    const float dx = (e.position.x - startMouse_.x) / juce::jmax (1.0e-3f, startPxPerM_);
    const float dy = (startMouse_.y - e.position.y) / juce::jmax (1.0e-3f, startPxPerM_);

    float w = startW_;
    float d = startD_;

    switch (hit_)
    {
        case Hit::widthR:
        case Hit::cornerTR:
        case Hit::cornerBR: w = startW_ + dx; break;
        case Hit::widthL:
        case Hit::cornerTL:
        case Hit::cornerBL: w = startW_ - dx; break;
        default: break;
    }

    switch (hit_)
    {
        case Hit::depthT:
        case Hit::cornerTL:
        case Hit::cornerTR: d = startD_ + dy; break;
        case Hit::depthB:
        case Hit::cornerBL:
        case Hit::cornerBR: d = startD_ - dy; break;
        default: break;
    }

    if (hit_ == Hit::widthL || hit_ == Hit::widthR
        || hit_ == Hit::cornerTL || hit_ == Hit::cornerTR
        || hit_ == Hit::cornerBL || hit_ == Hit::cornerBR)
        writeMetres (IDs::roomWidth, w);
    if (hit_ == Hit::depthT || hit_ == Hit::depthB
        || hit_ == Hit::cornerTL || hit_ == Hit::cornerTR
        || hit_ == Hit::cornerBL || hit_ == Hit::cornerBR)
        writeMetres (IDs::roomDepth, d);
}

void RoomPlanComponent::mouseUp (const juce::MouseEvent&)
{
    if (hit_ != Hit::none)
        endWrites();
    hit_ = Hit::none;
}

void RoomPlanComponent::mouseMove (const juce::MouseEvent& e)
{
    applyCursor (hitTest (e.position));
}
