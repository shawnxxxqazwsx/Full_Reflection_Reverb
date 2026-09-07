#pragma once

namespace fr {

/** Plan silhouette only. DSP stays shoe-box Allen–Berkley ISM for every shape. */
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
    "Plan preview only — early reflections use shoe-box bounds until Phase 2.";

/** Honest English tooltip — never claims curved-wall ISM. */
inline const char* planHonestyTooltip (PlanShape s) noexcept
{
    if (s == PlanShape::shoeBox)
        return "Shoe-box — early reflections use these bounds.";
    return kPlanPreviewTooltip;
}

inline constexpr const char* kCeilingHonestyTooltip =
    "Ceiling profile is visual only; early reflections still shoe-box until DSP Phase 2.";

} // namespace fr
