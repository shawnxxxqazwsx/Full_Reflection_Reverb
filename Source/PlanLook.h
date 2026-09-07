#pragma once

#include "PlanTypes.h"

#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>

/** Shared Fan Hall sketch tokens. Every PlanShape uses this craft; only the path changes.
    Two-color grammar (r3 / STRICT-ORIGINAL):
      gold  = walls, Stage, S, handles / bbox
      teal  = guide lines + L marker */
namespace PlanLook
{
    const juce::Colour field    { 0xff12181f };
    const juce::Colour panel    { 0xff151c24 };
    const juce::Colour combo    { 0xff262c38 };
    const juce::Colour gold     { 0xffc5a467 };
    const juce::Colour goldDim  { 0x99c5a467 };
    const juce::Colour teal     { 0xff5cb1b1 };
    const juce::Colour guide    { 0xff5cb1b1 }; // alias: teal guides + L
    const juce::Colour text     { 0xffd1d5db };
    const juce::Colour muted    { 0xff9aa3b2 };
    const juce::Colour ink      { 0xff12181f };

    constexpr float hairline   = 1.15f;
    constexpr float boundary   = 1.40f;
    constexpr float dashStroke = 1.05f;
    constexpr float handle     = 6.0f;
    constexpr float markerR    = 8.0f;
    constexpr float focusR     = 16.5f;

    inline juce::Font font (float height, bool bold = false)
    {
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        return bold ? f.boldened() : f;
    }

    inline void dashedStroke (juce::Graphics& g, const juce::Path& path,
                              juce::Colour colour, float weight = dashStroke)
    {
        const float dashes[] = { 4.0f, 3.2f };
        juce::Path dashed;
        juce::PathStrokeType (weight).createDashedStroke (dashed, path, dashes, 2);
        g.setColour (colour);
        g.strokePath (dashed, juce::PathStrokeType (weight));
    }

    inline juce::Point<float> unitToward (juce::Point<float> from, juce::Point<float> to)
    {
        const auto d = to - from;
        const float n = d.getDistanceFromOrigin();
        return n > 1.0e-5f ? juce::Point<float> (d.x / n, d.y / n) : juce::Point<float> {};
    }

    /** Closed polygon with Fan-Hall-weight corner easing — not a stick polyline. */
    inline void addFilletedClosed (juce::Path& p, const juce::Point<float>* v, int n, float fillet)
    {
        if (n < 3)
            return;
        for (int i = 0; i < n; ++i)
        {
            const auto prev = v[(i + n - 1) % n];
            const auto cur  = v[i];
            const auto next = v[(i + 1) % n];
            const float f0 = juce::jmin (fillet, 0.42f * cur.getDistanceFrom (prev));
            const float f1 = juce::jmin (fillet, 0.42f * cur.getDistanceFrom (next));
            const auto a = cur + unitToward (cur, prev) * f0;
            const auto b = cur + unitToward (cur, next) * f1;
            if (i == 0)
                p.startNewSubPath (a);
            else
                p.lineTo (a);
            p.quadraticTo (cur.x, cur.y, b.x, b.y);
        }
        p.closeSubPath();
    }

    /** Front / stage is the BOTTOM edge of `box` (top-down, Y-up in metres).
        Every shape is Fan Hall craft (cubics / fillets / double-wall). Only the
        silhouette changes — not a simpler stick diagram. */
    inline juce::Path boundaryPath (fr::PlanShape shape, juce::Rectangle<float> box)
    {
        juce::Path p;
        const float l = box.getX();
        const float r = box.getRight();
        const float t = box.getY();
        const float b = box.getBottom();
        const float w = box.getWidth();
        const float h = box.getHeight();
        const float cx = box.getCentreX();
        const float fillet = juce::jmin (4.5f, juce::jmin (w, h) * 0.045f);

        switch (shape)
        {
            case fr::PlanShape::shoeBox:
            case fr::PlanShape::corridor:
            {
                const juce::Point<float> v[] = {
                    { l, b }, { r, b }, { r, t }, { l, t }
                };
                addFilletedClosed (p, v, 4, fillet);
                break;
            }

            case fr::PlanShape::fanHall:
            {
                // Narrow stage at bottom, flaring laterals, slightly bowed back wall.
                const float frontW = w * 0.40f;
                const float bl = cx - frontW * 0.5f;
                const float br = cx + frontW * 0.5f;
                p.startNewSubPath (bl, b);
                p.lineTo (br, b);
                p.cubicTo (br + (r - br) * 0.16f, b - h * 0.22f,
                           r, t + h * 0.42f,
                           r - w * 0.02f, t + h * 0.10f);
                p.quadraticTo (cx, t - h * 0.02f, l + w * 0.02f, t + h * 0.10f);
                p.cubicTo (l, t + h * 0.42f,
                           bl - (bl - l) * 0.16f, b - h * 0.22f,
                           bl, b);
                p.closeSubPath();
                break;
            }

            case fr::PlanShape::vineyard:
            {
                // Wrap bowl + stage disc (STRICT-ORIGINAL), not a stadium stick.
                const float sr = juce::jmin (w, h) * 0.12f;
                const float scy = b - sr * 1.15f;
                p.startNewSubPath (cx - sr, scy);
                p.cubicTo (l + w * 0.02f, scy - h * 0.10f,
                           l, t + h * 0.36f,
                           l + w * 0.12f, t + h * 0.10f);
                p.quadraticTo (cx, t - h * 0.015f, r - w * 0.12f, t + h * 0.10f);
                p.cubicTo (r, t + h * 0.36f,
                           r - w * 0.02f, scy - h * 0.10f,
                           cx + sr, scy);
                p.addCentredArc (cx, scy, sr, sr, 0.0f, 0.0f,
                                 juce::MathConstants<float>::pi, false);
                p.closeSubPath();
                break;
            }

            case fr::PlanShape::ellipse:
                p.addEllipse (box);
                break;

            case fr::PlanShape::lShape:
            {
                const float x1 = r - w * 0.46f;
                const float y1 = t + h * 0.38f;
                const juce::Point<float> v[] = {
                    { l, t }, { r, t }, { r, b }, { x1, b }, { x1, y1 }, { l, y1 }
                };
                addFilletedClosed (p, v, 6, juce::jmax (fillet, juce::jmin (w, h) * 0.055f));
                break;
            }

            case fr::PlanShape::polygon:
            {
                const juce::Point<float> v[] = {
                    { l + w * 0.16f, b },
                    { r - w * 0.16f, b },
                    { r, t + h * 0.40f },
                    { cx, t },
                    { l, t + h * 0.40f }
                };
                addFilletedClosed (p, v, 5, juce::jmax (fillet, juce::jmin (w, h) * 0.05f));
                break;
            }

            case fr::PlanShape::horseshoe:
            {
                // v7e: deep U + flat proscenium (parallel sides, bowl at the back).
                const float open = w * 0.44f;
                const float side = w * 0.12f;
                const float lip = h * 0.08f;
                const float bowl = t + h * 0.40f;
                p.startNewSubPath (cx - open * 0.5f, b);
                p.lineTo (l + side, b - lip);
                p.lineTo (l + side, bowl);
                p.cubicTo (l + side * 0.85f, t + h * 0.10f,
                           cx - w * 0.36f, t + h * 0.01f,
                           cx, t);
                p.cubicTo (cx + w * 0.36f, t + h * 0.01f,
                           r - side * 0.85f, t + h * 0.10f,
                           r - side, bowl);
                p.lineTo (r - side, b - lip);
                p.lineTo (cx + open * 0.5f, b);
                p.closeSubPath();
                break;
            }

            case fr::PlanShape::count:
                p.addRectangle (box);
                break;
        }

        return p;
    }

    inline float wallInset (juce::Rectangle<float> box)
    {
        return juce::jlimit (2.2f, 3.6f, juce::jmin (box.getWidth(), box.getHeight()) * 0.055f);
    }

    inline juce::Rectangle<float> stageRect (juce::Rectangle<float> box)
    {
        const float w = box.getWidth() * 0.28f;
        const float h = juce::jmax (13.0f, box.getHeight() * 0.10f);
        return { box.getCentreX() - w * 0.5f, box.getBottom() - h - 1.5f, w, h };
    }

    inline void paintGrid (juce::Graphics& g, juce::Rectangle<float> box, int divs = 3)
    {
        g.setColour (guide.withMultipliedAlpha (0.16f));
        const int n = juce::jmax (2, divs);
        for (int i = 1; i < n; ++i)
        {
            const float x = box.getX() + box.getWidth() * (float) i / (float) n;
            const float y = box.getY() + box.getHeight() * (float) i / (float) n;
            g.drawLine (x, box.getY(), x, box.getBottom(), 0.65f);
            g.drawLine (box.getX(), y, box.getRight(), y, 0.65f);
        }
    }

    inline void paintCentreAxes (juce::Graphics& g, juce::Rectangle<float> box)
    {
        juce::Path v, h;
        v.startNewSubPath (box.getCentreX(), box.getBottom() - 2.0f);
        v.lineTo (box.getCentreX(), box.getY() + 2.0f);
        h.startNewSubPath (box.getX() + 2.0f, box.getCentreY());
        h.lineTo (box.getRight() - 2.0f, box.getCentreY());
        dashedStroke (g, v, guide.withMultipliedAlpha (0.85f), dashStroke);
        dashedStroke (g, h, guide.withMultipliedAlpha (0.85f), dashStroke);
    }

    /** Fan seating stack + rays. Do not call for shoe-box / corridor / L / ellipse / polygon. */
    inline void paintFanArcGuides (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const float ox = box.getCentreX();
        const float oy = box.getBottom() + box.getHeight() * 0.04f;
        const float a0 = juce::degreesToRadians (198.0f);
        const float a1 = juce::degreesToRadians (342.0f);
        for (int i = 0; i < 5; ++i)
        {
            juce::Path arc;
            arc.addCentredArc (ox, oy,
                               box.getWidth() * (0.16f + (float) i * 0.09f),
                               box.getHeight() * (0.28f + (float) i * 0.11f),
                               0.0f, a0, a1, true);
            dashedStroke (g, arc, guide.withMultipliedAlpha (0.80f), dashStroke);
        }
        for (int i = -2; i <= 2; ++i)
        {
            juce::Path ray;
            const float spread = juce::degreesToRadians ((float) i * 14.0f);
            ray.startNewSubPath (ox, box.getBottom() - 3.0f);
            ray.lineTo (ox + std::sin (spread) * box.getWidth() * 0.48f,
                        box.getBottom() - std::cos (spread) * box.getHeight() * 0.88f);
            dashedStroke (g, ray, guide.withMultipliedAlpha (0.50f), dashStroke);
        }
    }

    /** Wrap-bowl arcs around the stage disc — not a Fan hall stack. */
    inline void paintVineyardArcGuides (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const float ox = box.getCentreX();
        const float oy = box.getBottom() - juce::jmin (box.getWidth(), box.getHeight()) * 0.13f;
        const float a0 = juce::degreesToRadians (200.0f);
        const float a1 = juce::degreesToRadians (340.0f);
        for (int i = 0; i < 4; ++i)
        {
            juce::Path arc;
            arc.addCentredArc (ox, oy,
                               box.getWidth() * (0.20f + (float) i * 0.10f),
                               box.getHeight() * (0.22f + (float) i * 0.12f),
                               0.0f, a0, a1, true);
            dashedStroke (g, arc, guide.withMultipliedAlpha (0.80f), dashStroke);
        }
        for (int i = 0; i < 2; ++i)
        {
            juce::Path oval;
            oval.addEllipse (box.reduced (box.getWidth() * (0.22f + 0.10f * (float) i),
                                          box.getHeight() * (0.28f + 0.08f * (float) i)));
            dashedStroke (g, oval, guide.withMultipliedAlpha (0.55f), dashStroke);
        }
    }

    /** U-bowl arcs from the back of the horseshoe — not Fan seating layers. */
    inline void paintHorseshoeArcGuides (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const float ox = box.getCentreX();
        const float oy = box.getY() + box.getHeight() * 0.38f;
        for (int i = 0; i < 3; ++i)
        {
            juce::Path u;
            u.addCentredArc (ox, oy,
                             box.getWidth() * (0.16f + (float) i * 0.10f),
                             box.getHeight() * (0.16f + (float) i * 0.10f),
                             0.0f,
                             juce::MathConstants<float>::pi,
                             juce::MathConstants<float>::twoPi, true);
            dashedStroke (g, u, guide.withMultipliedAlpha (0.82f), dashStroke);
        }
    }

    /** v7e ellipse: axes + two inner dashed ellipses. No Fan seating stack. */
    inline void paintEllipseGuides (juce::Graphics& g, juce::Rectangle<float> box)
    {
        paintCentreAxes (g, box);
        for (int i = 1; i <= 2; ++i)
        {
            const float insetX = box.getWidth()  * (0.13f * (float) i);
            const float insetY = box.getHeight() * (0.13f * (float) i);
            juce::Path e;
            e.addEllipse (box.reduced (insetX, insetY));
            dashedStroke (g, e, guide.withMultipliedAlpha (0.82f), dashStroke);
        }
    }

    /** Guide glyphs only (teal). Fan concentric stacks never leave Fan Hall. */
    inline void paintGuides (juce::Graphics& g, fr::PlanShape shape, juce::Rectangle<float> box)
    {
        switch (shape)
        {
            case fr::PlanShape::fanHall:
                paintFanArcGuides (g, box);
                return;
            case fr::PlanShape::vineyard:
                paintVineyardArcGuides (g, box);
                return;
            case fr::PlanShape::horseshoe:
                paintHorseshoeArcGuides (g, box);
                return;
            case fr::PlanShape::corridor:
            {
                paintGrid (g, box, 3);
                paintCentreAxes (g, box);
                return;
            }
            case fr::PlanShape::shoeBox:
                paintGrid (g, box, 3);
                paintCentreAxes (g, box);
                {
                    const float y0 = box.getY() + box.getHeight() * 0.22f;
                    const float y1 = box.getY() + box.getHeight() * 0.62f;
                    for (int i = 0; i < 3; ++i)
                    {
                        juce::Path row;
                        const float y = y0 + (y1 - y0) * (float) i / 2.0f;
                        row.startNewSubPath (box.getX() + box.getWidth() * 0.10f, y);
                        row.lineTo (box.getRight() - box.getWidth() * 0.10f, y);
                        dashedStroke (g, row, guide.withMultipliedAlpha (0.65f), dashStroke);
                    }
                }
                return;
            case fr::PlanShape::ellipse:
                paintEllipseGuides (g, box);
                return;
            case fr::PlanShape::lShape:
            case fr::PlanShape::polygon:
                paintGrid (g, box, 3);
                paintCentreAxes (g, box);
                dashedStroke (g, boundaryPath (shape, box.reduced (wallInset (box) * 2.4f)),
                              guide.withMultipliedAlpha (0.70f), dashStroke);
                return;
            case fr::PlanShape::count:
                paintCentreAxes (g, box);
                return;
        }
    }

    inline void paintStage (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const auto st = stageRect (box);
        g.setColour (gold.withMultipliedAlpha (0.28f));
        g.fillRect (st);
        g.setColour (gold);
        g.drawRect (st, hairline);
        g.setFont (font (9.5f));
        g.drawFittedText ("Stage",
                          juce::Rectangle<int> ((int) st.getX() - 8, (int) st.getBottom() + 1,
                                                (int) st.getWidth() + 16, 12),
                          juce::Justification::centred, 1);
    }

    inline void paintMarkerS (juce::Graphics& g, juce::Point<float> c)
    {
        g.setColour (gold);
        g.fillEllipse (c.x - markerR, c.y - markerR, markerR * 2.0f, markerR * 2.0f);
        g.setColour (ink);
        g.setFont (font (10.5f, true));
        g.drawText ("S", juce::Rectangle<float> (c.x - markerR, c.y - markerR, markerR * 2.0f, markerR * 2.0f),
                    juce::Justification::centred, false);
    }

    inline void paintMarkerL (juce::Graphics& g, juce::Point<float> c)
    {
        g.setColour (guide.withMultipliedAlpha (0.18f));
        g.fillEllipse (c.x - focusR, c.y - focusR, focusR * 2.0f, focusR * 2.0f);
        g.setColour (guide);
        g.drawEllipse (c.x - focusR, c.y - focusR, focusR * 2.0f, focusR * 2.0f, hairline);
        g.drawEllipse (c.x - markerR, c.y - markerR, markerR * 2.0f, markerR * 2.0f, 1.35f);
        g.setFont (font (10.5f, true));
        g.drawText ("L", juce::Rectangle<float> (c.x - markerR, c.y - markerR, markerR * 2.0f, markerR * 2.0f),
                    juce::Justification::centred, false);
    }

    inline void paintLegend (juce::Graphics& g, juce::Rectangle<float> canvas)
    {
        const float x = canvas.getX() + 2.0f;
        const float y = canvas.getBottom() - 8.0f;
        g.setColour (gold);
        g.fillRect (x, y - 2.0f, 10.0f, 5.0f);
        g.fillEllipse (x + 16.0f, y - 4.0f, 8.0f, 8.0f);
        g.setColour (ink);
        g.setFont (font (8.0f, true));
        g.drawText ("S", juce::Rectangle<float> (x + 16.0f, y - 4.0f, 8.0f, 8.0f),
                    juce::Justification::centred, false);
        g.setColour (guide);
        g.drawEllipse (x + 40.0f, y - 4.0f, 8.0f, 8.0f, 1.1f);
        g.setFont (font (8.0f, true));
        g.drawText ("L", juce::Rectangle<float> (x + 40.0f, y - 4.0f, 8.0f, 8.0f),
                    juce::Justification::centred, false);
        juce::Path tick;
        tick.startNewSubPath (x + 56.0f, y);
        tick.lineTo (x + 70.0f, y);
        dashedStroke (g, tick, guide.withMultipliedAlpha (0.85f), 1.0f);
        g.setColour (gold);
        g.fillRect (x + 76.0f, y - 3.0f, 6.0f, 6.0f);
        g.setColour (muted);
        g.setFont (font (8.5f));
        g.drawFittedText ("Stage  S  L  guide  handle",
                          (int) x + 86, (int) y - 6, 140, 12,
                          juce::Justification::centredLeft, 1);
    }

    inline void paintHandle (juce::Graphics& g, juce::Point<float> c)
    {
        const float s = handle;
        g.setColour (gold);
        g.drawRect (c.x - s * 0.5f, c.y - s * 0.5f, s, s, 1.15f);
    }

    inline void paintBoundingBox (juce::Graphics& g, juce::Rectangle<float> box)
    {
        g.setColour (gold);
        g.drawRect (box, hairline);
        paintHandle (g, box.getTopLeft());
        paintHandle (g, box.getTopRight());
        paintHandle (g, box.getBottomLeft());
        paintHandle (g, box.getBottomRight());
        paintHandle (g, { box.getCentreX(), box.getY() });
        paintHandle (g, { box.getCentreX(), box.getBottom() });
        paintHandle (g, { box.getX(), box.getCentreY() });
        paintHandle (g, { box.getRight(), box.getCentreY() });
    }

    inline void paintDimArrows (juce::Graphics& g, juce::Rectangle<float> box)
    {
        g.setColour (gold);
        const float y = box.getBottom() + 11.0f;
        g.drawLine (box.getX(), y, box.getRight(), y, hairline);
        g.drawLine (box.getX(), y - 3.5f, box.getX(), y + 3.5f, hairline);
        g.drawLine (box.getRight(), y - 3.5f, box.getRight(), y + 3.5f, hairline);
        g.setFont (font (10.0f));
        g.setColour (muted);
        g.drawFittedText ("Width",
                          (int) box.getX(), (int) y + 2, (int) box.getWidth(), 12,
                          juce::Justification::centred, 1);

        const float x = box.getCentreX();
        const float top = box.getY() - 12.0f;
        g.setColour (gold);
        g.drawLine (x, top, x, box.getY(), hairline);
        g.drawLine (x - 3.5f, top, x + 3.5f, top, hairline);
        g.drawLine (x - 3.5f, box.getY(), x + 3.5f, box.getY(), hairline);
        g.setColour (muted);
        g.drawFittedText ("Depth",
                          (int) x - 28, (int) top - 13, 56, 12,
                          juce::Justification::centred, 1);
    }

    inline juce::Path ceilingPath (fr::CeilingType type, juce::Rectangle<float> hall,
                                   float& wallTopY)
    {
        juce::Path p;
        const float l = hall.getX();
        const float r = hall.getRight();
        const float floor = hall.getBottom();
        const float peak = hall.getY();
        const float span = hall.getWidth();
        const float cx = hall.getCentreX();
        const float h = hall.getHeight();

        switch (type)
        {
            case fr::CeilingType::flat:
                wallTopY = peak;
                p.startNewSubPath (l, peak);
                p.lineTo (r, peak);
                break;

            case fr::CeilingType::barrel:
            {
                wallTopY = floor - h * 0.60f;
                p.startNewSubPath (l, wallTopY);
                p.cubicTo (l + span * 0.28f, peak, r - span * 0.28f, peak, r, wallTopY);
                break;
            }

            case fr::CeilingType::dome:
            {
                wallTopY = floor - h * 0.36f;
                const float ry = juce::jmax (8.0f, wallTopY - peak);
                p.addCentredArc (cx, wallTopY, span * 0.5f, ry, 0.0f,
                                 juce::MathConstants<float>::pi,
                                 juce::MathConstants<float>::twoPi, true);
                break;
            }

            case fr::CeilingType::wideBarrel:
            {
                wallTopY = floor - h * 0.76f;
                p.startNewSubPath (l, wallTopY);
                p.cubicTo (l + span * 0.32f, peak + h * 0.04f,
                           r - span * 0.32f, peak + h * 0.04f,
                           r, wallTopY);
                break;
            }

            case fr::CeilingType::count:
                wallTopY = peak;
                p.startNewSubPath (l, peak);
                p.lineTo (r, peak);
                break;
        }

        return p;
    }
}
