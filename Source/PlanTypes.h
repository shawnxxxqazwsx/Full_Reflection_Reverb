#pragma once

namespace fr {

/** Plan silhouette. Shoe-box / corridor keep the exact Allen–Berkley lattice.
    Fan / ellipse / horseshoe use piecewise-linear wall images (approx).
    Vineyard / L / polygon stay bbox. */
enum class PlanShape : int
{
    shoeBox = 0,
    fanHall,
    vineyard,
    ellipse,
    corridor,
    lShape,
    polygon,
    horseshoe,
    count
};

/** Roof glyph only. Not wired to ISM / FDN. */
enum class CeilingType : int
{
    flat = 0,
    barrel,
    dome,
    wideBarrel,
    count
};

inline constexpr const char* kPlanShapeLabels[] = {
    "Shoe-box",
    "Fan Hall",
    "Vineyard Wrap",
    "Ellipse",
    "Corridor",
    "L-Shape",
    "Polygon",
    "Horseshoe"
};

inline constexpr const char* kCeilingTypeLabels[] = {
    "Flat",
    "Barrel Vault",
    "Dome",
    "Wide Barrel"
};

inline constexpr int kNumPlanShapes   = (int) PlanShape::count;
inline constexpr int kNumCeilingTypes = (int) CeilingType::count;

inline const char* planShapeLabel (PlanShape s) noexcept
{
    const int i = (int) s;
    if (i < 0 || i >= kNumPlanShapes)
        return kPlanShapeLabels[0];
    return kPlanShapeLabels[i];
}

inline const char* ceilingTypeLabel (CeilingType c) noexcept
{
    const int i = (int) c;
    if (i < 0 || i >= kNumCeilingTypes)
        return kCeilingTypeLabels[0];
    return kCeilingTypeLabels[i];
}

inline constexpr const char* kPlanPreviewTooltip =
    "Plan preview — early reflections still use shoe-box (bbox) bounds.";

/** Honest English tooltip — approximations are named; never optical-grade TIR. */
inline const char* planHonestyTooltip (PlanShape s) noexcept
{
    switch (s)
    {
        case PlanShape::shoeBox:
            return "Shoe-box — early reflections use these bounds.";
        case PlanShape::corridor:
            return "Corridor — rectangular bounds; early reflections use the exact shoe-box lattice.";
        case PlanShape::fanHall:
            return "Fan Hall — early reflections use piecewise-linear wall images (approx, not optical-grade).";
        case PlanShape::ellipse:
            return "Ellipse — early reflections use a 16-segment wall image (approx, not optical-grade).";
        case PlanShape::horseshoe:
            return "Horseshoe — early reflections use a U-wall image + open proscenium (approx, not optical-grade).";
        case PlanShape::vineyard:
        case PlanShape::lShape:
        case PlanShape::polygon:
        default:
            return kPlanPreviewTooltip;
    }
}

inline constexpr const char* kCeilingHonestyTooltip =
    "Ceiling profile is visual only; early reflections ignore the roof curve.";

} // namespace fr
