#include "PositionPad.h"
#include "PlanGeometry.h"
#include "UiTokens.h"

namespace
{
    constexpr float kMargin = 0.05f; // ImageSourceEngine::clampInside
    constexpr float kHit = 14.0f;
    bool physicalSources(const FullReflectionReverbProcessor& processor)
    { return processor.sourceSceneEnabled() && processor.getTotalNumOutputChannels()==2; }


    juce::RangedAudioParameter* ranged (juce::AudioProcessorValueTreeState& apvts, const char* id)
    {
        return dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
    }
}

PositionPad::PositionPad (FullReflectionReverbProcessor& p)
    : proc_ (p)
{
    setTitle ("Plan");
    setDescription ("Top-down source and listener. Drag moves X and Y. Shift drags finer. Double-click resets that point.");
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::NormalCursor);
    listened_.addArray ({
        IDs::roomWidth, IDs::roomDepth, IDs::planShape,
        IDs::srcX, IDs::srcY, IDs::lisX, IDs::lisY
    });
    for (const auto& id : listened_)
        proc_.apvts.addParameterListener (id, this);
    startTimerHz(30);
}

PositionPad::~PositionPad()
{
    stopTimer();
    for (const auto& id : listened_)
        proc_.apvts.removeParameterListener (id, this);
}

void PositionPad::parameterChanged (const juce::String&, float)
{
    // Parameter callbacks may run on audio. Message-thread timer owns repaint.
    dirty_.store(true,std::memory_order_relaxed);
}
void PositionPad::timerCallback()
{
    const bool requested=proc_.sourceSceneEnabled();
    if(dirty_.exchange(false,std::memory_order_relaxed)||requested||requested!=lastSourceMode_)repaint();
    lastSourceMode_=requested;
}
juce::Point<float> PositionPad::currentPoint(Who who) const
{
    if(who==Who::source && physicalSources(proc_))
    {
        const auto scene=proc_.sourceScene();const auto& x=scene.sources[(size_t)juce::jlimit(0,3,sourceIndex_)];
        return {x.position.x,x.position.y};
    }
    return {read(who==Who::source?IDs::srcX:IDs::lisX),read(who==Who::source?IDs::srcY:IDs::lisY)};
}
int PositionPad::pickSourceIndex(juce::Point<float> p) const
{
    const auto f=field();const auto scene=proc_.sourceScene();int found=-1;float best=kHit;
    for(int i=0;i<4;++i)if(scene.sources[(size_t)i].enabled)
    {
        const auto& x=scene.sources[(size_t)i];const float d=p.getDistanceFrom(toScreen(f,x.position.x,x.position.y));
        if(d<=best){best=d;found=i;}
    }
    return found;
}

float PositionPad::read (const char* id) const
{
    if (auto* p = proc_.apvts.getRawParameterValue (id))
        return p->load();
    return 0.0f;
}

PositionPad::Field PositionPad::field() const
{
    Field f;
    f.width = juce::jmax (0.5f, read (IDs::roomWidth));
    f.depth = juce::jmax (0.5f, read (IDs::roomDepth));
    f.shape = (fr::PlanShape) juce::jlimit (0, fr::kNumPlanShapes - 1,
                                            juce::roundToInt (read (IDs::planShape)));

    auto inner = getLocalBounds().toFloat().reduced (1.6f);
    inner.removeFromTop (36.0f);
    inner.removeFromBottom (30.0f);
    inner = inner.reduced (12.0f, 0.0f);
    f.ppm = juce::jmin (inner.getWidth() / f.width, inner.getHeight() / f.depth);
    const float rw = f.width * f.ppm;
    const float rh = f.depth * f.ppm;
    f.room = juce::Rectangle<float> (rw, rh).withCentre (inner.getCentre());
    return f;
}

juce::Point<float> PositionPad::toScreen (const Field& f, float x, float y) const
{
    return { f.room.getX() + (x / juce::jmax (0.01f, f.width)) * f.room.getWidth(),
             f.room.getBottom() - (y / juce::jmax (0.01f, f.depth)) * f.room.getHeight() };
}

juce::Point<float> PositionPad::toMetres (const Field& f, juce::Point<float> p) const
{
    return { (p.x - f.room.getX()) / juce::jmax (1.0f, f.room.getWidth()) * f.width,
             (f.room.getBottom() - p.y) / juce::jmax (1.0f, f.room.getHeight()) * f.depth };
}

juce::Point<float> PositionPad::clampXY (Who who, float x, float y) const
{
    const float roomW = juce::jmax (0.5f, read (IDs::roomWidth));
    const float roomD = juce::jmax (0.5f, read (IDs::roomDepth));
    const char* xid = who == Who::source ? IDs::srcX : IDs::lisX;
    const char* yid = who == Who::source ? IDs::srcY : IDs::lisY;
    auto limit = [&] (const char* id, float v, float room)
    {
        if(physicalSources(proc_))return juce::jlimit(.2f,juce::jmax(.2f,room-.2f),v);
        if (auto* p = ranged (proc_.apvts, id))
        {
            const auto range = p->getNormalisableRange();
            const float lo = juce::jmax (range.start, kMargin);
            const float hi = juce::jmin (range.end, room - kMargin);
            return juce::jlimit (lo, juce::jmax (lo, hi), v);
        }
        return juce::jlimit (kMargin, juce::jmax (kMargin, room - kMargin), v);
    };
    if(physicalSources(proc_))
    {
        fr::IsmConfig config;config.lx=roomW;config.ly=roomD;config.lz=read(IDs::roomHeight);
        config.planShape=(fr::PlanShape)juce::jlimit(0,fr::kNumPlanShapes-1,juce::roundToInt(read(IDs::planShape)));
        const auto point=fr::MultiSourceRoom::projectPosition({x,y,1.f},config);
        return {point.x,point.y};
    }
    x = limit (xid, x, roomW);
    y = limit (yid, y, roomD);

    const auto shape = (fr::PlanShape) juce::jlimit (0, fr::kNumPlanShapes - 1,
                                                     juce::roundToInt (read (IDs::planShape)));
    fr::planGeo::clampIntoPlan (shape, roomW, roomD, x, y);
    return { x, y };
}

PositionPad::Who PositionPad::pick (juce::Point<float> p) const
{
    const auto f = field();
    const auto src = currentPoint(Who::source);
    const auto lis = clampXY (Who::listener, read (IDs::lisX), read (IDs::lisY));
    auto sp = toScreen (f, src.x, src.y);
    const auto lp = toScreen (f, lis.x, lis.y);
    const int selected=physicalSources(proc_)?pickSourceIndex(p):-1;
    if(physicalSources(proc_))
    {
        if(selected<0)return p.getDistanceFrom(lp)<=kHit?Who::listener:Who::none;
        const auto scene=proc_.sourceScene();const auto& x=scene.sources[(size_t)selected];sp=toScreen(f,x.position.x,x.position.y);
    }
    const bool onS = p.getDistanceFrom (sp) <= kHit;
    const bool onL = p.getDistanceFrom (lp) <= kHit;
    if (onS && onL)
        return p.getDistanceFrom (sp) <= p.getDistanceFrom (lp) ? Who::source : Who::listener;
    if (onS) return Who::source;
    if (onL) return Who::listener;
    return Who::none;
}

void PositionPad::begin (Who who)
{
    if(who==Who::source&&physicalSources(proc_))return;
    const char* ids[] = {
        who == Who::source ? IDs::srcX : IDs::lisX,
        who == Who::source ? IDs::srcY : IDs::lisY
    };
    for (auto* id : ids)
        if (auto* p = ranged (proc_.apvts, id))
        {
            p->beginChangeGesture();
            begun_.add (id);
        }
}

void PositionPad::writeXY (Who who, float x, float y)
{
    const auto c = clampXY (who, x, y);
    if(who==Who::source&&physicalSources(proc_))
    {
        const auto previous=currentPoint(Who::source);
        auto scene=proc_.requestedSourceScene();auto& src=scene.sources[(size_t)juce::jlimit(0,3,sourceIndex_)];
        if(std::abs(x-previous.x)>1.e-5f)src.position.x=c.x;
        if(std::abs(y-previous.y)>1.e-5f)src.position.y=c.y;
        proc_.setSourceScene(scene,true);repaint();return;
    }
    const char* xid = who == Who::source ? IDs::srcX : IDs::lisX;
    const char* yid = who == Who::source ? IDs::srcY : IDs::lisY;
    if (auto* p = ranged (proc_.apvts, xid))
        p->setValueNotifyingHost (p->convertTo0to1 (c.x));
    if (auto* p = ranged (proc_.apvts, yid))
        p->setValueNotifyingHost (p->convertTo0to1 (c.y));
}

void PositionPad::end()
{
    for (const auto& id : begun_)
        if (auto* p = ranged (proc_.apvts, id.toRawUTF8()))
            p->endChangeGesture();
    begun_.clear();
    dragging_ = false;
}

void PositionPad::resetPoint (Who who)
{
    if(who==Who::source&&physicalSources(proc_))
    {
        auto scene=proc_.requestedSourceScene();auto& x=scene.sources[(size_t)juce::jlimit(0,3,sourceIndex_)];
        x.position={read(IDs::srcX),read(IDs::srcY),read(IDs::srcZ)};proc_.setSourceScene(scene,true);repaint();return;
    }
    const char* ids[] = {
        who == Who::source ? IDs::srcX : IDs::lisX,
        who == Who::source ? IDs::srcY : IDs::lisY,
        who == Who::source ? IDs::srcZ : IDs::lisZ
    };
    for (auto* id : ids)
        if (auto* p = ranged (proc_.apvts, id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
    focus_ = who;
    repaint();
}

void PositionPad::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (pick (e.position) == Who::none ? juce::MouseCursor::NormalCursor
                                                   : juce::MouseCursor::PointingHandCursor);
}

void PositionPad::mouseDown (const juce::MouseEvent& e)
{
    const auto who = pick (e.position);
    if (who == Who::none)
        return;
    focus_ = who;
    if(who==Who::source&&physicalSources(proc_))sourceIndex_=juce::jmax(0,pickSourceIndex(e.position));
    grabKeyboardFocus();
    if (e.getNumberOfClicks() >= 2)
    {
        resetPoint (who);
        return;
    }
    begin (who);
    dragging_ = true;
    hot_ = who;
    lastPos_ = e.position;
    repaint();
}

void PositionPad::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging_ || hot_ == Who::none)
        return;
    const auto f = field();
    const float ppm = juce::jmax (1.0f, f.ppm);
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const auto d = e.position - lastPos_;
    lastPos_ = e.position;
    const auto point=currentPoint(hot_);
    writeXY (hot_, point.x + d.x / ppm * fine, point.y - d.y / ppm * fine);
}

void PositionPad::mouseUp (const juce::MouseEvent&)
{
    if (dragging_)
        end();
    hot_ = Who::none;
    repaint();
}

bool PositionPad::keyPressed (const juce::KeyPress& key)
{
    const int code = key.getKeyCode();
    if (code == juce::KeyPress::tabKey)
    {
        focus_ = focus_ == Who::source ? Who::listener : Who::source;
        repaint();
        return true;
    }
    const float step = key.getModifiers().isShiftDown() ? 0.01f : 0.05f;
    float dx = 0.0f, dy = 0.0f;
    if (code == juce::KeyPress::leftKey)       dx = -step;
    else if (code == juce::KeyPress::rightKey) dx = step;
    else if (code == juce::KeyPress::upKey)    dy = step;
    else if (code == juce::KeyPress::downKey)  dy = -step;
    else                                       return false;

    Who who = focus_ == Who::listener ? Who::listener : Who::source;
    begin (who);
    const auto point=currentPoint(who);
    writeXY (who, point.x + dx, point.y + dy);
    end();
    return true;
}

juce::Point<float> PositionPad::markerPosition (bool source) const
{
    const auto f = field();
    const auto who = source ? Who::source : Who::listener;
    const auto point=currentPoint(who);
    const auto m = clampXY(who,point.x,point.y);
    return toScreen (f, m.x, m.y);
}

void PositionPad::paint (juce::Graphics& g)
{
    using namespace fr::ui;
    auto bounds = getLocalBounds().toFloat();
    const auto f = field();

    g.setColour (juce::Colour (0xff8A8E98).withAlpha (0.28f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 5.0f), 22.0f);

    juce::ColourGradient lip (juce::Colour (0xffFBFBFC), bounds.getX(), bounds.getY(),
                              juce::Colour (0xffC4C7CE), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill (lip);
    g.fillRoundedRectangle (bounds, 22.0f);

    auto inner = bounds.reduced (1.6f);
    g.setColour (juce::Colour (0xff030304));
    g.fillRoundedRectangle (inner, 20.4f);

    juce::Path room;
    fr::planGeo::Vec2 pts[fr::planGeo::kMaxWalls];
    bool closed = true;
    const int n = fr::planGeo::buildPlanLoop (f.shape, f.width, f.depth, pts, fr::planGeo::kMaxWalls, closed);
    if (n >= 3)
    {
        room.startNewSubPath (toScreen (f, pts[0].x, pts[0].y));
        for (int i = 1; i < n; ++i)
            room.lineTo (toScreen (f, pts[i].x, pts[i].y));
        if (closed)
            room.closeSubPath();
    }
    else
        room.addRectangle (f.room);

    float stepM = 0.5f;
    if (0.5f * f.ppm < 20.0f)
        stepM = 1.0f;
    if (stepM * f.ppm < 20.0f)
        stepM = 2.0f;

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (room);
        g.setColour (groupOf (Group::space).lit.withAlpha (0.50f));
        const float cell = stepM * f.ppm;
        const float tile = juce::jmax (2.0f, cell - 3.0f);
        for (float y = 0.0f; y < f.depth - 1.0e-3f; y += stepM)
            for (float x = 0.0f; x < f.width - 1.0e-3f; x += stepM)
            {
                const float cxm = juce::jmin (x + stepM * 0.5f, f.width);
                const float cym = juce::jmin (y + stepM * 0.5f, f.depth);
                if (n >= 3 && ! fr::planGeo::pointInsidePlan (f.shape, f.width, f.depth, cxm, cym))
                    continue;
                const auto c = toScreen (f, x + stepM * 0.5f, y + stepM * 0.5f);
                g.drawRoundedRectangle (juce::Rectangle<float> (tile, tile).withCentre (c), 4.0f, 1.15f);
            }
    }

    auto chip = [&] (juce::Rectangle<float> r, const juce::String& text)
    {
        g.setColour (juce::Colour (0xff15171D));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (meterIO());
        g.setFont (font (10.0f, Weight::medium));
        g.drawFittedText (text, r.toNearestInt(), juce::Justification::centred, 1, 1.0f);
    };
    const auto dot = juce::String::fromUTF8 (" · ");
    const auto point=currentPoint(Who::source);
    const auto src = juce::String(point.x,2)+dot+juce::String(point.y,2)+" m";
    const auto lis = juce::String (read (IDs::lisX), 2) + dot + juce::String (read (IDs::lisY), 2) + " m";
    chip ({ 14.0f, 16.0f, 108.0f, 18.0f }, src);
    chip ({ bounds.getWidth() - 122.0f, 16.0f, 108.0f, 18.0f }, lis);

    g.setColour (mScale());
    g.setFont (font (10.0f, Weight::semibold));
    g.drawText ("PLAN", bounds.withHeight (28.0f).toNearestInt(), juce::Justification::centred, false);
    g.drawText ("Front", juce::Rectangle<float> (f.room.getX(), f.room.getBottom() + 4.0f,
                                                f.room.getWidth(), 14.0f).toNearestInt(),
                juce::Justification::centred, false);

    auto marker = [&] (Who who, juce::Point<float> p, bool selected = true)
    {
        const bool drag = dragging_ && hot_ == who && selected;
        const bool on = drag || (selected && hasKeyboardFocus (true) && focus_ == who);
        if (who == Who::source)
        {
            const float d = 6.8f;
            const float cr = 2.1f;
            const juce::Point<float> v[4] = {
                { p.x, p.y - d }, { p.x + d, p.y }, { p.x, p.y + d }, { p.x - d, p.y }
            };
            juce::Path diamond;
            for (int i = 0; i < 4; ++i)
            {
                const auto b = v[i];
                const auto prev = v[(i + 3) & 3] - b;
                const auto next = v[(i + 1) & 3] - b;
                const auto pIn = b + prev * (cr / juce::jmax (0.01f, prev.getDistanceFromOrigin()));
                const auto pOut = b + next * (cr / juce::jmax (0.01f, next.getDistanceFromOrigin()));
                if (i == 0)
                    diamond.startNewSubPath (pIn);
                else
                    diamond.lineTo (pIn);
                diamond.quadraticTo (b, pOut);
            }
            diamond.closeSubPath();
            g.setColour (juce::Colour (0xffFFFFFF));
            g.fillPath (diamond);
            {
                juce::Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (juce::Rectangle<int> ((int) std::floor (p.x),
                                                         (int) std::floor (p.y - d - 2.0f),
                                                         (int) std::ceil (d + 3.0f),
                                                         (int) std::ceil (d * 2.0f + 6.0f)));
                g.setColour (juce::Colour (0xffF0F1F7));
                g.fillPath (diamond);
            }
            if (drag)
            {
                g.setColour (juce::Colour (0xffF0F1F7));
                g.strokePath (diamond, juce::PathStrokeType (1.3f));
            }
        }
        else
        {
            g.setColour (juce::Colour (0xffE3C4F4));
            g.fillEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
            if (drag)
            {
                g.setColour (juce::Colour (0xffE3C4F4));
                g.drawEllipse (p.x - 8.0f, p.y - 8.0f, 16.0f, 16.0f, 1.3f);
            }
        }
        g.setColour (juce::Colours::black);
        g.fillEllipse (p.x - 0.6f, p.y - 0.6f, 1.2f, 1.2f);
        g.setColour (juce::Colour (0xff040405));
        g.setFont (font (10.0f, Weight::black));
        g.drawText (who == Who::source ? "S" : "L",
                    juce::Rectangle<float> (p.x - 8.0f, p.y - 7.0f, 16.0f, 14.0f).toNearestInt(),
                    juce::Justification::centred, false);
        if (on && ! drag)
        {
            g.setColour (accent().withAlpha (0.60f));
            g.drawEllipse (p.x - 11.0f, p.y - 11.0f, 22.0f, 22.0f, 1.5f);
        }
        if (drag)
        {
            g.setColour (mLabel().withAlpha (0.45f));
            g.drawLine (f.room.getX(), p.y, f.room.getRight(), p.y, 1.0f);
            g.drawLine (p.x, f.room.getY(), p.x, f.room.getBottom(), 1.0f);
        }
    };

    const auto srcM = clampXY (Who::source, read (IDs::srcX), read (IDs::srcY));
    const auto lisM = clampXY (Who::listener, read (IDs::lisX), read (IDs::lisY));
    marker (Who::listener, toScreen (f, lisM.x, lisM.y));
    if(physicalSources(proc_))
    {
        const auto scene=proc_.sourceScene();
        for(int i=0;i<4;++i)if(scene.sources[(size_t)i].enabled)
        {
            const auto& x=scene.sources[(size_t)i];const auto pos=toScreen(f,x.position.x,x.position.y);marker(Who::source,pos,i==sourceIndex_);
            g.setColour(juce::Colours::white);g.setFont(font(10.f,Weight::semibold));g.drawText("S"+juce::String(i+1),(int)pos.x+8,(int)pos.y-7,28,14,juce::Justification::centredLeft);
        }
    }
    else marker (Who::source, toScreen (f, srcM.x, srcM.y));
}
