#pragma once

#include "PlanTypes.h"
#include <cmath>

// Plan-boundary helpers for Geometry Phase 2 early-reflection warps.
// Message-thread only (called from ImageSourceEngine::buildTaps). No heap.
//
// Model: keep the Allen–Berkley lattice, then scale the listener→image XY
// vector by tShape / tBbox so image sources sit on a fan / ellipse / horseshoe
// silhouette instead of the axis-aligned box. Z is unchanged. Not optical-grade
// TIR and not a polygon mesh — a stable, clearly non-box first-order approx.

namespace fr
{
namespace planGeo
{

inline constexpr float kEps        = 1.0e-5f;
inline constexpr float kScaleMin   = 0.38f;
inline constexpr float kScaleMax   = 1.62f;
inline constexpr float kHorseshoeOpenScale = 1.22f; // rays that escape the proscenium

struct Vec2
{
    float x = 0.f, y = 0.f;
};

inline float clampf (float v, float lo, float hi) noexcept
{
    return v < lo ? lo : (v > hi ? hi : v);
}

inline bool rayAabbExit (float ox, float oy, float dx, float dy,
                         float minX, float minY, float maxX, float maxY,
                         float& tHit) noexcept
{
    float tMin = 0.f;
    float tMax = 1.0e6f;

    if (std::abs (dx) < kEps)
    {
        if (ox <= minX + kEps || ox >= maxX - kEps)
            return false;
    }
    else
    {
        float inv = 1.f / dx;
        float t1 = (minX - ox) * inv;
        float t2 = (maxX - ox) * inv;
        if (t1 > t2) { const float tmp = t1; t1 = t2; t2 = tmp; }
        tMin = t1 > tMin ? t1 : tMin;
        tMax = t2 < tMax ? t2 : tMax;
    }

    if (std::abs (dy) < kEps)
    {
        if (oy <= minY + kEps || oy >= maxY - kEps)
            return false;
    }
    else
    {
        float inv = 1.f / dy;
        float t1 = (minY - oy) * inv;
        float t2 = (maxY - oy) * inv;
        if (t1 > t2) { const float tmp = t1; t1 = t2; t2 = tmp; }
        tMin = t1 > tMin ? t1 : tMin;
        tMax = t2 < tMax ? t2 : tMax;
    }

    if (tMax < tMin + kEps)
        return false;

    // Origin is inside the box → take the forward EXIT (tMax).
    tHit = tMax;
    return tHit > kEps;
}

inline bool raySeg (float ox, float oy, float dx, float dy,
                    float ax, float ay, float bx, float by,
                    float& tHit) noexcept
{
    const float ex = bx - ax;
    const float ey = by - ay;
    const float det = dx * ey - dy * ex;
    if (std::abs (det) < kEps)
        return false;

    const float inv = 1.f / det;
    const float rx = ax - ox;
    const float ry = ay - oy;
    const float t = (rx * ey - ry * ex) * inv;
    const float u = (rx * dy - ry * dx) * inv;
    if (t <= kEps || u < -kEps || u > 1.f + kEps)
        return false;

    tHit = t;
    return true;
}

inline bool rayPolyline (float ox, float oy, float dx, float dy,
                         const Vec2* pts, int n, bool closed,
                         float& tHit) noexcept
{
    float best = 1.0e9f;
    bool hit = false;
    const int segs = closed ? n : (n - 1);
    for (int i = 0; i < segs; ++i)
    {
        const Vec2 a = pts[i];
        const Vec2 b = pts[closed ? ((i + 1) % n) : (i + 1)];
        float t = 0.f;
        if (raySeg (ox, oy, dx, dy, a.x, a.y, b.x, b.y, t) && t < best)
        {
            best = t;
            hit = true;
        }
    }
    if (! hit)
        return false;
    tHit = best;
    return true;
}

inline bool pointInPolygon (float x, float y, const Vec2* pts, int n) noexcept
{
    bool inside = false;
    for (int i = 0, j = n - 1; i < n; j = i++)
    {
        const float xi = pts[i].x, yi = pts[i].y;
        const float xj = pts[j].x, yj = pts[j].y;
        const bool inter = ((yi > y) != (yj > y))
                        && (x < (xj - xi) * (y - yi) / ((yj - yi) + 1.0e-12f) + xi);
        if (inter)
            inside = ! inside;
    }
    return inside;
}

inline void fanPolygon (float Lx, float Ly, Vec2* pts /*[6]*/) noexcept
{
    const float cx = 0.5f * Lx;
    const float y1 = 0.42f * Ly;
    const float half0 = 0.20f * Lx; // stage
    const float half1 = 0.37f * Lx; // bowed flare
    const float half2 = 0.50f * Lx; // rear
    pts[0] = { cx - half0, 0.f };
    pts[1] = { cx - half1, y1 };
    pts[2] = { cx - half2, Ly };
    pts[3] = { cx + half2, Ly };
    pts[4] = { cx + half1, y1 };
    pts[5] = { cx + half0, 0.f };
}

inline void horseshoePolyline (float Lx, float Ly, Vec2* pts /*[7]*/) noexcept
{
    const float cx = 0.5f * Lx;
    const float openH = 0.26f * Lx;
    const float side  = 0.10f * Lx;
    const float yBowl = 0.40f * Ly;
    const float yBack = 0.96f * Ly;
    pts[0] = { cx - openH,            0.f };
    pts[1] = { cx - 0.5f * Lx + side, yBowl };
    pts[2] = { cx - 0.5f * Lx + 0.04f * Lx, yBack };
    pts[3] = { cx,                    yBack + 0.02f * Ly };
    pts[4] = { cx + 0.5f * Lx - 0.04f * Lx, yBack };
    pts[5] = { cx + 0.5f * Lx - side, yBowl };
    pts[6] = { cx + openH,            0.f };
}

inline bool rayEllipseExit (float ox, float oy, float dx, float dy,
                            float cx, float cy, float rx, float ry,
                            float& tHit) noexcept
{
    if (rx < 1.0e-3f || ry < 1.0e-3f)
        return false;

    const float px = ox - cx;
    const float py = oy - cy;
    const float invRx2 = 1.f / (rx * rx);
    const float invRy2 = 1.f / (ry * ry);
    const float A = dx * dx * invRx2 + dy * dy * invRy2;
    const float B = 2.f * (px * dx * invRx2 + py * dy * invRy2);
    const float C = px * px * invRx2 + py * py * invRy2 - 1.f;
    if (A < kEps)
        return false;

    const float disc = B * B - 4.f * A * C;
    if (disc < 0.f)
        return false;

    const float s = std::sqrt (disc);
    const float inv2A = 0.5f / A;
    const float t1 = (-B - s) * inv2A;
    const float t2 = (-B + s) * inv2A;
    const float tFwd = t1 > t2 ? t1 : t2; // exit when origin is inside
    if (tFwd <= kEps)
        return false;
    tHit = tFwd;
    return true;
}

inline bool listenerInsideShape (PlanShape shape, float Lx, float Ly,
                                 float lx, float ly) noexcept
{
    switch (shape)
    {
        case PlanShape::ellipse:
        {
            const float cx = 0.5f * Lx, cy = 0.5f * Ly;
            const float rx = 0.5f * Lx, ry = 0.5f * Ly;
            const float nx = (lx - cx) / rx;
            const float ny = (ly - cy) / ry;
            return (nx * nx + ny * ny) < 0.98f;
        }
        case PlanShape::fanHall:
        {
            Vec2 pts[6];
            fanPolygon (Lx, Ly, pts);
            return pointInPolygon (lx, ly, pts, 6);
        }
        case PlanShape::horseshoe:
        {
            // Closed U for inside-test: add the proscenium chord.
            Vec2 pts[8];
            horseshoePolyline (Lx, Ly, pts);
            pts[7] = pts[0];
            return pointInPolygon (lx, ly, pts, 7);
        }
        default:
            return true;
    }
}

inline bool shapeExitT (PlanShape shape, float Lx, float Ly,
                        float ox, float oy, float dx, float dy,
                        float tBox, float& tShape) noexcept
{
    switch (shape)
    {
        case PlanShape::fanHall:
        {
            Vec2 pts[6];
            fanPolygon (Lx, Ly, pts);
            return rayPolyline (ox, oy, dx, dy, pts, 6, true, tShape);
        }
        case PlanShape::ellipse:
        {
            return rayEllipseExit (ox, oy, dx, dy,
                                   0.5f * Lx, 0.5f * Ly,
                                   0.5f * Lx, 0.5f * Ly,
                                   tShape);
        }
        case PlanShape::horseshoe:
        {
            Vec2 pts[7];
            horseshoePolyline (Lx, Ly, pts);
            if (rayPolyline (ox, oy, dx, dy, pts, 7, false, tShape))
                return true;
            // Escaped through the open proscenium — recede the image slightly
            // so front-stage reflections are weaker / later than a closed box.
            tShape = tBox * kHorseshoeOpenScale;
            return tBox > kEps;
        }
        default:
            return false;
    }
}

// Warp one image (ix,iy) in-place. Returns true if the tap was moved.
inline bool warpImageXY (PlanShape shape, float Lx, float Ly,
                         float lisX, float lisY,
                         float& ix, float& iy) noexcept
{
    if (shape != PlanShape::fanHall
        && shape != PlanShape::ellipse
        && shape != PlanShape::horseshoe)
        return false;

    if (! listenerInsideShape (shape, Lx, Ly, lisX, lisY))
        return false;

    const float dx = ix - lisX;
    const float dy = iy - lisY;
    const float len2 = dx * dx + dy * dy;
    if (len2 < 1.0e-8f)
        return false;

    float tBox = 0.f;
    if (! rayAabbExit (lisX, lisY, dx, dy, 0.f, 0.f, Lx, Ly, tBox))
        return false;

    float tShape = 0.f;
    if (! shapeExitT (shape, Lx, Ly, lisX, lisY, dx, dy, tBox, tShape))
        return false;
    if (tShape <= kEps || tBox <= kEps)
        return false;

    const float scale = clampf (tShape / tBox, kScaleMin, kScaleMax);
    if (std::abs (scale - 1.f) < 1.0e-4f)
        return false;

    ix = lisX + dx * scale;
    iy = lisY + dy * scale;
    return true;
}

inline bool usesShapeWarp (PlanShape shape) noexcept
{
    return shape == PlanShape::fanHall
        || shape == PlanShape::ellipse
        || shape == PlanShape::horseshoe;
}

} // namespace planGeo
} // namespace fr
