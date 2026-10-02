#include "MultiSourceRoom.h"
#include "PlanGeometry.h"
#include <cmath>
#include <cstdio>
#include <limits>

namespace {
int failures = 0;
void check (bool ok, const char* label, double value = 0)
{ std::printf ("%s %s %.12g\n", ok ? "PASS" : "FAIL", label, value); if (! ok) ++failures; }
bool same (fr::Vec3 a, fr::Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool valid (fr::Vec3 p, const fr::IsmConfig& c)
{
    return std::isfinite (p.x) && std::isfinite (p.y) && std::isfinite (p.z)
        && p.x >= .2f && p.x <= c.lx - .2f && p.y >= .2f && p.y <= c.ly - .2f
        && p.z >= .2f && p.z <= c.lz - .2f
        && fr::planGeo::listenerInsideShape (c.planShape, c.lx, c.ly, p.x, p.y);
}
}
int main()
{
    fr::IsmConfig c; c.lx = c.ly = c.lz = 2; c.planShape = fr::PlanShape::lShape; c.order = 0;
    float oldX = 1.72f, oldY = .36f;
    fr::planGeo::clampIntoPlan (c.planShape, c.lx, c.ly, oldX, oldY);
    check (oldX > 1.8f, "baseline reproduces L-shape polygon projection outside UI bounds", oldX);
    const auto repaired = fr::MultiSourceRoom::projectPosition ({ 1.72f, .36f, 1.f }, c);
    check (valid (repaired, c), "L-shape result satisfies inset and polygon simultaneously");
    check (same (repaired, fr::MultiSourceRoom::projectPosition (repaired, c)), "L-shape projection is exactly idempotent");
    unsigned cases = 0, invalid = 0, drift = 0, interiorMoved = 0;
    for (float width : { 1.5f, 2.f, 6.f, 24.f, 30.f })
    for (float depth : { 1.5f, 2.f, 4.f, 24.f, 30.f })
    for (int shape = 0; shape < fr::kNumPlanShapes; ++shape)
    for (int ix = -2; ix <= 42; ++ix)
    for (int iy = -2; iy <= 42; ++iy)
    {
        c.lx = width; c.ly = depth; c.planShape = fr::PlanShape (shape);
        const fr::Vec3 raw { .2f + (width - .4f) * ix / 40.f,
                            .2f + (depth - .4f) * iy / 40.f, (ix + iy) * .1f };
        const auto projected = fr::MultiSourceRoom::projectPosition (raw, c);
        ++cases; invalid += ! valid (projected, c);
        drift += ! same (projected, fr::MultiSourceRoom::projectPosition (projected, c));
        interiorMoved += valid (raw, c) && ! same (raw, projected);
    }
    check (invalid == 0, "all grid results satisfy finite inset and acoustic polygon", invalid);
    check (drift == 0, "repeated projection has zero coordinate drift", drift);
    check (interiorMoved == 0, "valid interior coordinates are unchanged", interiorMoved);
    std::printf ("GRID_CASES %u\n", cases);
    c.lx = 6; c.ly = 4; c.lz = 3;
    for (int shape = 0; shape < fr::kNumPlanShapes; ++shape)
    {
        c.planShape = fr::PlanShape (shape);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        check (valid (fr::MultiSourceRoom::projectPosition ({ nan, inf, -inf }, c), c),
               "nonfinite positions produce finite valid coordinates", shape);
        c.lis = { -3, 8, 7 };
        fr::MultiSourceScene scene; scene.sources[0] = { 17, true, { 5.9f, .1f, -.5f }, .5f, 1.f, 0.f };
        const auto built = fr::MultiSourceRoom::buildScene (c, scene);
        check (same (built->common.lis, fr::MultiSourceRoom::projectPosition (c.lis, c))
               && same (built->scene.sources[0].position,
                        fr::MultiSourceRoom::projectPosition (scene.sources[0].position, c)),
               "buildScene source and listener use the public projection", shape);
    }
    c.planShape = fr::PlanShape::shoeBox;
    for (fr::Vec3 p : { fr::Vec3 { 2.5f, 1, 1.6f }, { 3.5f, 1, 1.6f }, { 3, 1, 1.6f }, { 3, 3, 1.6f } })
        check (same (p, fr::MultiSourceRoom::projectPosition (p, c)), "frozen NOS source/listener coordinates remain exact");
    std::printf ("failures=%d\n", failures); return failures ? 1 : 0;
}
