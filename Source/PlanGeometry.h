#pragma once

#include "PlanTypes.h"
#include <cmath>
#include <algorithm>
#include <vector>

// Plan-boundary helpers for Geometry Phase 2 / C1 early reflections.
// Message-thread only (called from ImageSourceEngine::buildTaps). Bounded scratch.
//
// C1 / E3 / B: piecewise-linear wall image sources (Borish-style 2D sequences +
// first-hit occlusion + shoe-box floor/ceiling). Fan / ellipse / horseshoe /
// vineyard / L / polygon. Alcoves keep local identity (nearest-wall clamp);
// they do not rely on yanking src/lis to the room centre. The a2622b2
// listener→image XY scale (`warpImageXY`) is kept for tests only.
// Not optical-grade TIR and not a full 3D mesh.

namespace fr
{
namespace planGeo
{

inline constexpr float kEps        = 1.0e-5f;
inline constexpr float kScaleMin   = 0.38f;
inline constexpr float kScaleMax   = 1.62f;
inline constexpr float kHorseshoeOpenScale = 1.22f;
inline constexpr int   kMaxWalls      = 20;
inline constexpr int   kMaxPlanImages = 1024;  // keep-best pool after Valid+Visible
inline constexpr int   kMaxFrontier   = 65536; // hard candidate-visit budget, not cumulative queue storage
inline constexpr int   kMaxBeam       = 4096;  // retained candidates per depth; bounded off-thread memory
inline constexpr int   kMaxIsmOrder   = 5;
inline constexpr float kBoundTol      = 2.0e-3f; // Valid: reflection may sit on the edge

inline bool usesPolygonalIsm (PlanShape shape) noexcept;

struct Vec2
{
    float x = 0.f, y = 0.f;
};

struct Wall
{
    Vec2 a {}, b {};
    int  face = 0; // 0 Left, 1 Right, 2 Front, 3 Back (matches WallFace)
    // A second wall with the same outward cardinal (L-notch, vineyard step)
    // does not reuse that face's β. It takes the global β instead.
    bool sharedBeta = false;
};

struct PlanImage
{
    float x = 0.f, y = 0.f;
    int   order = 0;
    int   hits[4] {}; // L R F B — unique cardinal walls only
    int   hitsShared = 0; // duplicate cardinals, global β
    float score = 0.f; // 1/r · β^hits proxy for frontier prune
};

struct CollectStats
{
    int kept = 0;
    int invalidDropped = 0;
    int occludedDropped = 0;
    int frontier = 0; // evaluated candidates (always <= requested budget)
    int beamPruned = 0;
    int deepestOrder = 0;
    bool truncated = false; // budget, beam, or output capacity prevented completeness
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

inline bool raySegFull (float ox, float oy, float dx, float dy,
                        float ax, float ay, float bx, float by,
                        float& tHit, float& uHit) noexcept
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
    if (t <= kEps)
        return false;

    tHit = t;
    uHit = u;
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
    const float half0 = 0.20f * Lx;
    const float half1 = 0.37f * Lx;
    const float half2 = 0.50f * Lx;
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
    const float tFwd = t1 > t2 ? t1 : t2;
    if (tFwd <= kEps)
        return false;
    tHit = tFwd;
    return true;
}

// --- C1 piecewise-linear walls ------------------------------------------------

inline int faceFromOutward (float ox, float oy) noexcept
{
    if (std::abs (ox) >= std::abs (oy))
        return ox < 0.f ? 0 : 1;
    return oy < 0.f ? 2 : 3;
}

inline void addWall (Wall* walls, int& n, int maxN, Vec2 a, Vec2 b) noexcept
{
    if (n >= maxN)
        return;
    const float ex = b.x - a.x;
    const float ey = b.y - a.y;
    if (ex * ex + ey * ey < 1.0e-8f)
        return;
    walls[n++] = { a, b, faceFromOutward (ey, -ex) };
}

/** Closed or open plan loop. Y-up metres, stage at y=0. */
inline int buildPlanLoop (PlanShape shape, float Lx, float Ly,
                          Vec2* pts, int maxPts, bool& closed) noexcept
{
    closed = true;
    const float cx = 0.5f * Lx;

    switch (shape)
    {
        case PlanShape::fanHall:
        {
            if (maxPts < 10)
                return 0;
            const float h0 = 0.20f * Lx;
            const float h1 = 0.35f * Lx;
            const float h2 = 0.50f * Lx;
            const float y1 = 0.30f * Ly;
            const float y2 = 0.68f * Ly;
            pts[0] = { cx - h0, 0.f };
            pts[1] = { cx + h0, 0.f };
            pts[2] = { cx + h1, y1 };
            pts[3] = { cx + h2, y2 };
            pts[4] = { cx + 0.48f * Lx, Ly };
            pts[5] = { cx,              Ly };
            pts[6] = { cx - 0.48f * Lx, Ly };
            pts[7] = { cx - h2, y2 };
            pts[8] = { cx - h1, y1 };
            pts[9] = { cx - h0, 0.f };
            closed = true;
            return 10;
        }
        case PlanShape::ellipse:
        {
            constexpr int kN = 16;
            if (maxPts < kN)
                return 0;
            const float rx = 0.5f * Lx;
            const float ry = 0.5f * Ly;
            const float cy = 0.5f * Ly;
            constexpr float kPi = 3.14159265358979323846f;
            for (int i = 0; i < kN; ++i)
            {
                const float th = -0.5f * kPi + (2.f * kPi) * (float) i / (float) kN;
                pts[i] = { cx + rx * std::cos (th), cy + ry * std::sin (th) };
            }
            closed = true;
            return kN;
        }
        case PlanShape::horseshoe:
        {
            if (maxPts < 12)
                return 0;
            const float openH = 0.26f * Lx;
            pts[0]  = { cx - openH,     0.f };
            pts[1]  = { 0.12f * Lx,     0.12f * Ly };
            pts[2]  = { 0.10f * Lx,     0.40f * Ly };
            pts[3]  = { 0.10f * Lx,     0.62f * Ly };
            pts[4]  = { 0.18f * Lx,     0.88f * Ly };
            pts[5]  = { 0.36f * Lx,     Ly };
            pts[6]  = { 0.64f * Lx,     Ly };
            pts[7]  = { 0.82f * Lx,     0.88f * Ly };
            pts[8]  = { 0.90f * Lx,     0.62f * Ly };
            pts[9]  = { 0.90f * Lx,     0.40f * Ly };
            pts[10] = { 0.88f * Lx,     0.12f * Ly };
            pts[11] = { cx + openH,     0.f };
            closed = false; // open proscenium — no front-wall segment
            return 12;
        }
        case PlanShape::vineyard:
        {
            if (maxPts < 8)
                return 0;
            // Wrapping hall: narrow stage, sides step out, wide back.
            pts[0] = { 0.22f * Lx, 0.f };
            pts[1] = { 0.78f * Lx, 0.f };
            pts[2] = { 0.96f * Lx, 0.26f * Ly };
            pts[3] = { Lx,         0.62f * Ly };
            pts[4] = { 0.84f * Lx, Ly };
            pts[5] = { 0.16f * Lx, Ly };
            pts[6] = { 0.f,        0.62f * Ly };
            pts[7] = { 0.04f * Lx, 0.26f * Ly };
            closed = true;
            return 8;
        }
        case PlanShape::lShape:
        {
            if (maxPts < 6)
                return 0;
            pts[0] = { 0.f,          0.f };
            pts[1] = { 0.62f * Lx,   0.f };
            pts[2] = { 0.62f * Lx,   0.42f * Ly };
            pts[3] = { Lx,           0.42f * Ly };
            pts[4] = { Lx,           Ly };
            pts[5] = { 0.f,          Ly };
            closed = true;
            return 6;
        }
        case PlanShape::polygon:
        {
            if (maxPts < 8)
                return 0;
            pts[0] = { 0.10f * Lx, 0.04f * Ly };
            pts[1] = { 0.86f * Lx, 0.08f * Ly };
            pts[2] = { Lx,         0.38f * Ly };
            pts[3] = { 0.90f * Lx, 0.90f * Ly };
            pts[4] = { 0.50f * Lx, Ly };
            pts[5] = { 0.08f * Lx, 0.86f * Ly };
            pts[6] = { 0.f,        0.46f * Ly };
            pts[7] = { 0.06f * Lx, 0.16f * Ly };
            closed = true;
            return 8;
        }
        default:
            return 0;
    }
}

inline int buildPlanWalls (PlanShape shape, float Lx, float Ly,
                           Wall* walls, int maxWalls) noexcept
{
    Vec2 pts[kMaxWalls];
    bool closed = true;
    const int n = buildPlanLoop (shape, Lx, Ly, pts, kMaxWalls, closed);
    if (n < 3)
        return 0;
    int w = 0;
    const int segs = closed ? n : (n - 1);
    for (int i = 0; i < segs; ++i)
    {
        const Vec2 a = pts[i];
        const Vec2 b = pts[closed ? ((i + 1) % n) : (i + 1)];
        addWall (walls, w, maxWalls, a, b);
    }
    int best[4] = { -1, -1, -1, -1 };
    float bestLen[4] = {};
    for (int i = 0; i < w; ++i)
    {
        const float ex = walls[i].b.x - walls[i].a.x;
        const float ey = walls[i].b.y - walls[i].a.y;
        const float len = std::sqrt (ex * ex + ey * ey);
        const int f = walls[i].face;
        if (f < 0 || f > 3)
            continue;
        if (best[f] < 0 || len > bestLen[f])
        {
            best[f] = i;
            bestLen[f] = len;
        }
    }
    // Only an offset, parallel copy of the longest wall of that cardinal
    // uses the global β. That is the L inner step, which faceFromOutward
    // bins onto the same face as the outer wall. Fan and ellipse segments
    // are not parallel, so they keep the face trim.
    for (int i = 0; i < w; ++i)
        walls[i].sharedBeta = false;
    for (int f = 0; f < 4; ++f)
    {
        const int b = best[f];
        if (b < 0)
            continue;
        const float bx = walls[b].b.x - walls[b].a.x;
        const float by = walls[b].b.y - walls[b].a.y;
        const float bl = std::sqrt (bx * bx + by * by);
        if (bl < 1.0e-6f)
            continue;
        const float ux = bx / bl;
        const float uy = by / bl;
        for (int i = 0; i < w; ++i)
        {
            if (i == b || walls[i].face != f)
                continue;
            const float ex = walls[i].b.x - walls[i].a.x;
            const float ey = walls[i].b.y - walls[i].a.y;
            const float el = std::sqrt (ex * ex + ey * ey);
            if (el < 1.0e-6f)
                continue;
            const float dot = std::abs ((ex * ux + ey * uy) / el);
            const float mx = 0.5f * (walls[i].a.x + walls[i].b.x);
            const float my = 0.5f * (walls[i].a.y + walls[i].b.y);
            const float vx = mx - walls[b].a.x;
            const float vy = my - walls[b].a.y;
            const float dist = std::abs (vx * uy - vy * ux);
            // Fan side-walls sit ~8 cm off the longest segment's line.
            // The L inner step is more than a metre off. 0.25 m keeps the
            // fan on the face trim and the inner corner on the global β.
            if (dot > 0.985f && dist > 0.25f)
                walls[i].sharedBeta = true;
        }
    }
    return w;
}

inline bool pointInsidePlan (PlanShape shape, float Lx, float Ly,
                             float x, float y) noexcept
{
    Vec2 pts[kMaxWalls];
    bool closed = true;
    const int n = buildPlanLoop (shape, Lx, Ly, pts, kMaxWalls, closed);
    if (n < 3)
        return true;
    if (! closed)
    {
        if (n + 1 > kMaxWalls)
            return false;
        pts[n] = pts[0];
        return pointInPolygon (x, y, pts, n + 1);
    }
    return pointInPolygon (x, y, pts, n);
}

inline bool listenerInsideShape (PlanShape shape, float Lx, float Ly,
                                 float lx, float ly) noexcept
{
    switch (shape)
    {
        // The acoustic domain is the same segmented wall loop used by ISM.
        // Testing the smooth ellipse admits points outside its inscribed walls.
        case PlanShape::ellipse:
        case PlanShape::fanHall:
        case PlanShape::horseshoe:
        case PlanShape::vineyard:
        case PlanShape::lShape:
        case PlanShape::polygon:
            return pointInsidePlan (shape, Lx, Ly, lx, ly);
        default:
            return true;
    }
}

inline bool planInteriorSeed (PlanShape shape, float Lx, float Ly,
                              float& sx, float& sy) noexcept
{
    const float cands[][2] = {
        { 0.50f * Lx, 0.50f * Ly },
        { 0.80f * Lx, 0.70f * Ly }, // L-arm / right pocket
        { 0.30f * Lx, 0.70f * Ly },
        { 0.30f * Lx, 0.25f * Ly },
        { 0.55f * Lx, 0.75f * Ly },
        { 0.72f * Lx, 0.28f * Ly }
    };
    for (const auto& c : cands)
    {
        if (listenerInsideShape (shape, Lx, Ly, c[0], c[1]))
        {
            sx = c[0];
            sy = c[1];
            return true;
        }
    }
    return false;
}

/** Pull (x,y) into the plan. Returns true if the point was moved.
    Prefers the nearest wall + inward nudge so a notch lands in the local
    alcove, not the room centre. Binary-search toward an interior seed is
    the fallback. */
inline bool clampIntoPlan (PlanShape shape, float Lx, float Ly,
                           float& x, float& y) noexcept
{
    if (! usesPolygonalIsm (shape))
        return false;
    if (listenerInsideShape (shape, Lx, Ly, x, y))
        return false;

    Wall walls[kMaxWalls];
    const int nWalls = buildPlanWalls (shape, Lx, Ly, walls, kMaxWalls);
    float bestD = 1.0e9f;
    float bestX = x, bestY = y;
    bool found = false;
    const float nudge = 0.06f;
    for (int i = 0; i < nWalls; ++i)
    {
        const float ax = walls[i].a.x, ay = walls[i].a.y;
        const float bx = walls[i].b.x, by = walls[i].b.y;
        const float ex = bx - ax, ey = by - ay;
        const float el2 = ex * ex + ey * ey;
        if (el2 < 1.0e-10f)
            continue;
        float t = ((x - ax) * ex + (y - ay) * ey) / el2;
        t = clampf (t, 0.f, 1.f);
        const float qx = ax + t * ex;
        const float qy = ay + t * ey;
        const float inv = 1.f / std::sqrt (el2);
        // CCW loop: inward is left of a→b = (-ey, ex).
        const float ix = qx - ey * inv * nudge;
        const float iy = qy + ex * inv * nudge;
        if (! listenerInsideShape (shape, Lx, Ly, ix, iy))
            continue;
        const float dx = x - ix, dy = y - iy;
        const float d = dx * dx + dy * dy;
        if (d < bestD)
        {
            bestD = d;
            bestX = ix;
            bestY = iy;
            found = true;
        }
    }
    if (found)
    {
        x = bestX;
        y = bestY;
        return true;
    }

    const float seeds[][2] = {
        { 0.50f * Lx, 0.50f * Ly },
        { 0.80f * Lx, 0.70f * Ly },
        { 0.30f * Lx, 0.70f * Ly },
        { 0.30f * Lx, 0.25f * Ly }
    };
    const float x0 = x, y0 = y;
    bool pulled = false;
    float pullX = x, pullY = y, pullD = 1.0e9f;
    for (const auto& s : seeds)
    {
        if (! listenerInsideShape (shape, Lx, Ly, s[0], s[1]))
            continue;
        float tLo = 0.f, tHi = 1.f;
        for (int i = 0; i < 28; ++i)
        {
            const float t = 0.5f * (tLo + tHi);
            const float xt = x0 + t * (s[0] - x0);
            const float yt = y0 + t * (s[1] - y0);
            if (listenerInsideShape (shape, Lx, Ly, xt, yt))
                tHi = t;
            else
                tLo = t;
        }
        float t = tHi + 0.04f;
        if (t > 1.f)
            t = 1.f;
        float xt = x0 + t * (s[0] - x0);
        float yt = y0 + t * (s[1] - y0);
        if (! listenerInsideShape (shape, Lx, Ly, xt, yt))
        {
            xt = s[0];
            yt = s[1];
        }
        const float dx = x0 - xt, dy = y0 - yt;
        const float d = dx * dx + dy * dy;
        if (d < pullD)
        {
            pullD = d;
            pullX = xt;
            pullY = yt;
            pulled = true;
        }
    }
    if (! pulled)
        return false;
    x = pullX;
    y = pullY;
    return true;
}

inline Vec2 reflectPoint (Vec2 p, Vec2 a, Vec2 b) noexcept
{
    const float ex = b.x - a.x;
    const float ey = b.y - a.y;
    const float el2 = ex * ex + ey * ey;
    if (el2 < 1.0e-10f)
        return p;
    const float t = ((p.x - a.x) * ex + (p.y - a.y) * ey) / el2;
    const float qx = a.x + t * ex;
    const float qy = a.y + t * ey;
    return { 2.f * qx - p.x, 2.f * qy - p.y };
}

struct CollectCtx
{
    const Wall* walls = nullptr;
    int nWalls = 0;
    int maxOrder = 1;
    Vec2 lis {};
    PlanImage* out = nullptr;
    int maxOut = 0;
    int count = 0;
    Vec2 images[kMaxIsmOrder + 1] {};
    int  seq[kMaxIsmOrder] {};
    int  hits[4] {};
    int  hitsShared = 0;
    int  frontier = 0;
    int  frontierCap = kMaxFrontier;
    int  droppedInvalid = 0;
    int  droppedOccluded = 0;
    int beamPruned = 0;
    int deepestOrder = 0;
    bool truncated = false;
};

/** Gate 1 — Valid (Borish): each backtracked hit lies on that wall segment. */
inline bool validReflection (const CollectCtx& ctx, int depth, Vec2* hits) noexcept
{
    if (hits == nullptr || depth < 1)
        return false;
    hits[0] = ctx.lis;
    Vec2 p = ctx.lis;
    for (int j = depth; j >= 1; --j)
    {
        const Wall& w = ctx.walls[ctx.seq[j - 1]];
        const float dx = ctx.images[j].x - p.x;
        const float dy = ctx.images[j].y - p.y;
        float t = 0.f, u = 0.f;
        if (! raySegFull (p.x, p.y, dx, dy, w.a.x, w.a.y, w.b.x, w.b.y, t, u))
            return false;
        if (t > 1.f + kBoundTol)
            return false;
        if (u < -kBoundTol || u > 1.f + kBoundTol)
            return false;
        p.x += dx * t;
        p.y += dy * t;
        hits[depth - j + 1] = p;
    }
    hits[depth + 1] = ctx.images[0];
    return true;
}

/** Gate 2 — Visible: each physical segment hits no face except its endpoints. */
inline bool visibleSegments (const CollectCtx& ctx, const Vec2* hits, int nPts) noexcept
{
    if (hits == nullptr || nPts < 2)
        return false;
    for (int i = 0; i < nPts - 1; ++i)
    {
        const float ox = hits[i].x, oy = hits[i].y;
        const float dx = hits[i + 1].x - ox;
        const float dy = hits[i + 1].y - oy;
        if (dx * dx + dy * dy < 1.0e-12f)
            continue;
        for (int w = 0; w < ctx.nWalls; ++w)
        {
            float t = 0.f, u = 0.f;
            if (! raySegFull (ox, oy, dx, dy,
                              ctx.walls[w].a.x, ctx.walls[w].a.y,
                              ctx.walls[w].b.x, ctx.walls[w].b.y, t, u))
                continue;
            if (t > kBoundTol && t < 1.f - kBoundTol
                && u >= -kBoundTol && u <= 1.f + kBoundTol)
                return false;
        }
    }
    return true;
}

/** Straight XY segment hits no plan wall in (0,1). Shoe-box / corridor = open. */
inline bool planSegmentClear (PlanShape shape, float Lx, float Ly,
                              float x0, float y0, float x1, float y1) noexcept
{
    if (! usesPolygonalIsm (shape))
        return true;
    Wall walls[kMaxWalls];
    const int nWalls = buildPlanWalls (shape, Lx, Ly, walls, kMaxWalls);
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    if (dx * dx + dy * dy < 1.0e-12f)
        return true;
    for (int w = 0; w < nWalls; ++w)
    {
        float t = 0.f, u = 0.f;
        if (! raySegFull (x0, y0, dx, dy,
                          walls[w].a.x, walls[w].a.y, walls[w].b.x, walls[w].b.y, t, u))
            continue;
        if (t > kBoundTol && t < 1.f - kBoundTol
            && u >= -kBoundTol && u <= 1.f + kBoundTol)
            return false;
    }
    return true;
}

inline float imageScore (const CollectCtx& ctx, int depth) noexcept
{
    const float dx = ctx.images[depth].x - ctx.lis.x;
    const float dy = ctx.images[depth].y - ctx.lis.y;
    const float r = std::sqrt (dx * dx + dy * dy);
    const int h = ctx.hits[0] + ctx.hits[1] + ctx.hits[2] + ctx.hits[3] + ctx.hitsShared;
    return std::pow (0.98f, (float) h) / std::max (0.05f, r);
}

inline void keepImage (CollectCtx& ctx, int depth) noexcept
{
    PlanImage im;
    im.x = ctx.images[depth].x;
    im.y = ctx.images[depth].y;
    im.order = depth;
    im.hits[0] = ctx.hits[0];
    im.hits[1] = ctx.hits[1];
    im.hits[2] = ctx.hits[2];
    im.hits[3] = ctx.hits[3];
    im.hitsShared = ctx.hitsShared;
    im.score = imageScore (ctx, depth);
    if (ctx.count < ctx.maxOut)
    {
        ctx.out[ctx.count++] = im;
        return;
    }
    ctx.truncated = true; // keep-best output capacity is exhausted
    int weak = 0;
    for (int i = 1; i < ctx.count; ++i)
        if (ctx.out[i].score < ctx.out[weak].score)
            weak = i;
    if (im.score > ctx.out[weak].score)
        ctx.out[weak] = im;
}

inline void collectDfs (CollectCtx& ctx, int depth, int lastWall) noexcept
{
    if (ctx.frontier >= ctx.frontierCap)
        return;
    ++ctx.frontier;

    if (depth == 0)
    {
        keepImage (ctx, depth);
    }
    else
    {
        Vec2 hits[kMaxIsmOrder + 2] {};
        if (! validReflection (ctx, depth, hits))
            ++ctx.droppedInvalid;
        else if (! visibleSegments (ctx, hits, depth + 2))
            ++ctx.droppedOccluded;
        else
            keepImage (ctx, depth);
    }

    if (depth >= ctx.maxOrder || ctx.frontier >= ctx.frontierCap)
        return;

    for (int w = 0; w < ctx.nWalls; ++w)
    {
        if (w == lastWall)
            continue;
        ctx.images[depth + 1] = reflectPoint (ctx.images[depth],
                                              ctx.walls[w].a, ctx.walls[w].b);
        ctx.seq[depth] = w;
        const bool shared = ctx.walls[w].sharedBeta;
        if (shared)
            ctx.hitsShared += 1;
        else
            ctx.hits[ctx.walls[w].face] += 1;
        collectDfs (ctx, depth + 1, w);
        if (shared)
            ctx.hitsShared -= 1;
        else
            ctx.hits[ctx.walls[w].face] -= 1;
    }
}

inline int compactPlanImages (PlanImage* imgs, int n) noexcept
{
    int w = 0;
    for (int i = 0; i < n; ++i)
    {
        bool dup = false;
        for (int j = 0; j < w; ++j)
        {
            const float dx = imgs[i].x - imgs[j].x;
            const float dy = imgs[i].y - imgs[j].y;
            if (dx * dx + dy * dy < 9.0e-4f) // 3 cm
            {
                if (imgs[i].order < imgs[j].order
                    || (imgs[i].order == imgs[j].order && imgs[i].score > imgs[j].score))
                    imgs[j] = imgs[i];
                dup = true;
                break;
            }
        }
        if (! dup)
            imgs[w++] = imgs[i];
    }
    return w;
}

/** Layered bounded image search. Each candidate is checked before its future
    expansion is pruned. Complete shallow layers are therefore preserved.
    The beam favours valid visible paths, then stronger image-distance scores,
    while retaining invalid prefixes too (they may lead to valid higher orders).
    Both work and memory have hard independent limits. Truncation is explicit;
    this is not a claim of complete high-order ISM or inaudible-only pruning. */
inline void collectBfs (CollectCtx& ctx) noexcept
{
    struct Node
    {
        Vec2 images[kMaxIsmOrder + 1] {};
        int seq[kMaxIsmOrder] {};
        int hits[4] {};
        int hitsShared = 0;
        int lastWall = -1;
        float score = 0.f;
        bool valid = false;
    };
    // Message-thread scratch, reclaimed at thread exit; never an audio allocation.
    static thread_local std::vector<Node> current, next;
    current.clear();
    next.clear();
    current.reserve (kMaxBeam);
    next.reserve (kMaxBeam);
    Node root;
    root.images[0] = ctx.images[0];
    root.valid = true;
    root.score = 1.f;
    current.push_back (root);
    keepImage (ctx, 0);
    ctx.frontier = 1;
    const auto better = [] (const Node& a, const Node& b)
    {
        if (a.valid != b.valid)
            return a.valid;
        return a.score > b.score;
    };
    for (int depth = 1; depth <= ctx.maxOrder; ++depth)
    {
        next.clear();
        // Strong/valid parents are visited first if the final work budget bites.
        std::stable_sort (current.begin(), current.end(), better);
        for (const auto& parent : current)
        {
            for (int w = 0; w < ctx.nWalls; ++w)
            {
                if (w == parent.lastWall)
                    continue;
                if (ctx.frontier >= ctx.frontierCap)
                {
                    ctx.truncated = true;
                    return;
                }
                Node child = parent;
                child.lastWall = w;
                child.seq[depth - 1] = w;
                child.images[depth] = reflectPoint (parent.images[depth - 1],
                                                       ctx.walls[w].a, ctx.walls[w].b);
                if (ctx.walls[w].sharedBeta)
                    ++child.hitsShared;
                else
                    ++child.hits[ctx.walls[w].face];
                std::copy (child.images, child.images + depth + 1, ctx.images);
                std::copy (child.seq, child.seq + depth, ctx.seq);
                std::copy (child.hits, child.hits + 4, ctx.hits);
                ctx.hitsShared = child.hitsShared;
                child.score = imageScore (ctx, depth);
                ++ctx.frontier;
                ctx.deepestOrder = depth;
                Vec2 hits[kMaxIsmOrder + 2] {};
                child.valid = false;
                if (! validReflection (ctx, depth, hits))
                    ++ctx.droppedInvalid;
                else if (! visibleSegments (ctx, hits, depth + 2))
                    ++ctx.droppedOccluded;
                else
                {
                    child.valid = true;
                    keepImage (ctx, depth);
                }
                if (depth == ctx.maxOrder)
                    continue;
                if ((int) next.size() < kMaxBeam)
                {
                    next.push_back (child);
                    std::push_heap (next.begin(), next.end(), better);
                }
                else
                {
                    ++ctx.beamPruned;
                    ctx.truncated = true;
                    if (better (child, next.front()))
                    {
                        std::pop_heap (next.begin(), next.end(), better);
                        next.back() = child;
                        std::push_heap (next.begin(), next.end(), better);
                    }
                }
            }
        }
        current.swap (next);
        if (current.empty())
            break;
    }
}

/** 2D piecewise-linear images, including the order-0 source. Returns 0 if
    unusable (src/lis outside). Polygon mode always runs Valid+Visible;
    invalid/occluded images are dropped — never a shoe-box retopology.
    Product path is BFS. `dfs == true` keeps the old truncated walk for tests. */
inline int collectPlanImagesWalk (PlanShape shape, float Lx, float Ly,
                                  float srcX, float srcY, float lisX, float lisY,
                                  int maxOrder, PlanImage* out, int maxOut,
                                  bool dfs, int frontierCap,
                                  CollectStats* stats = nullptr) noexcept
{
    if (stats != nullptr)
        *stats = {};
    if (out == nullptr || maxOut <= 0)
        return 0;
    if (! usesPolygonalIsm (shape))
        return 0;
    if (! listenerInsideShape (shape, Lx, Ly, lisX, lisY)
        || ! listenerInsideShape (shape, Lx, Ly, srcX, srcY))
        return 0;

    Wall walls[kMaxWalls];
    const int nWalls = buildPlanWalls (shape, Lx, Ly, walls, kMaxWalls);
    if (nWalls < 3)
        return 0;

    CollectCtx ctx;
    ctx.walls = walls;
    ctx.nWalls = nWalls;
    ctx.maxOrder = maxOrder < 1 ? 1 : (maxOrder > kMaxIsmOrder ? kMaxIsmOrder : maxOrder);
    ctx.lis = { lisX, lisY };
    ctx.out = out;
    ctx.maxOut = maxOut < kMaxPlanImages ? maxOut : kMaxPlanImages;
    ctx.images[0] = { srcX, srcY };
    ctx.frontierCap = frontierCap < 1 ? 1 : (frontierCap > kMaxFrontier ? kMaxFrontier : frontierCap);
    if (dfs)
        collectDfs (ctx, 0, -1);
    else
        collectBfs (ctx);
    const int kept = compactPlanImages (out, ctx.count);
    if (stats != nullptr)
    {
        stats->kept = kept;
        stats->invalidDropped = ctx.droppedInvalid;
        stats->occludedDropped = ctx.droppedOccluded;
        stats->frontier = ctx.frontier;
        stats->beamPruned = ctx.beamPruned;
        stats->deepestOrder = ctx.deepestOrder;
        stats->truncated = ctx.truncated || (dfs && ctx.frontier >= ctx.frontierCap);
    }
    return kept;
}

inline int collectPlanImages (PlanShape shape, float Lx, float Ly,
                              float srcX, float srcY, float lisX, float lisY,
                              int maxOrder, PlanImage* out, int maxOut,
                              CollectStats* stats = nullptr) noexcept
{
    return collectPlanImagesWalk (shape, Lx, Ly, srcX, srcY, lisX, lisY,
                                  maxOrder, out, maxOut, false, kMaxFrontier, stats);
}

inline int collectPlanImagesDfs (PlanShape shape, float Lx, float Ly,
                                 float srcX, float srcY, float lisX, float lisY,
                                 int maxOrder, PlanImage* out, int maxOut,
                                 int frontierCap, CollectStats* stats = nullptr) noexcept
{
    return collectPlanImagesWalk (shape, Lx, Ly, srcX, srcY, lisX, lisY,
                                  maxOrder, out, maxOut, true, frontierCap, stats);
}

inline int collectPlanImagesBfs (PlanShape shape, float Lx, float Ly,
                                 float srcX, float srcY, float lisX, float lisY,
                                 int maxOrder, PlanImage* out, int maxOut,
                                 int frontierCap, CollectStats* stats = nullptr) noexcept
{
    return collectPlanImagesWalk (shape, Lx, Ly, srcX, srcY, lisX, lisY,
                                  maxOrder, out, maxOut, false, frontierCap, stats);
}

inline bool usesPolygonalIsm (PlanShape shape) noexcept
{
    return shape == PlanShape::fanHall
        || shape == PlanShape::ellipse
        || shape == PlanShape::horseshoe
        || shape == PlanShape::vineyard
        || shape == PlanShape::lShape
        || shape == PlanShape::polygon;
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
            tShape = tBox * kHorseshoeOpenScale;
            return tBox > kEps;
        }
        default:
            return false;
    }
}

// Legacy a2622b2 silhouette scale. Tests compare C1 against this.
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
    return usesPolygonalIsm (shape);
}

} // namespace planGeo
} // namespace fr
