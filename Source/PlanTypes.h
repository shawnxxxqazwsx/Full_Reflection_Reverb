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

/** Honest English tooltip — never claims curved-wall ISM. */
inline const char* planHonestyTooltip (PlanShape s) noexcept
{
    switch (s)
    {
        case PlanShape::shoeBox:
            return "Shoe-box — early reflections use these bounds.";
        case PlanShape::corridor:
            return "Corridor — rectangular plan; early reflections use these shoe-box bounds.";
        case PlanShape::fanHall:
            return "Fan Hall — curved side-wall drawing; early reflections still shoe-box until curved DSP.";
        case PlanShape::vineyard:
            return "Vineyard Wrap — seating-ring drawing; early reflections still shoe-box until curved DSP.";
        case PlanShape::ellipse:
            return "Ellipse — curved plan drawing; early reflections still shoe-box until curved DSP.";
        case PlanShape::lShape:
            return "L-Shape — plan preview only; early reflections use shoe-box bounds until Phase 2.";
        case PlanShape::polygon:
            return "Polygon — plan preview only; early reflections use shoe-box bounds until Phase 2.";
        case PlanShape::horseshoe:
            return "Horseshoe — plan preview only; early reflections use shoe-box bounds until Phase 2.";
        case PlanShape::count:
            break;
    }
    return "Plan preview — early reflections use shoe-box bounds until Phase 2.";
}

inline constexpr const char* kCeilingHonestyTooltip =
    "Ceiling profile is visual only; early reflections still shoe-box until DSP Phase 2.";

} // namespace fr
