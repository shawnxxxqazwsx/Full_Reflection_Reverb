#pragma once

namespace fr {

/** Plan silhouette. Shoe-box / corridor keep the exact Allen–Berkley lattice.
    Fan / ellipse / horseshoe / vineyard / L / polygon use piecewise-linear
    wall images (approx). Not a full 3D mesh. */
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

/** Roof profile. Flat keeps the exact shoe-box Z lattice; vaults stretch
    ceiling images and scatter. Not a curved mesh. */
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
    "Plan preview — unknown shape falls back to shoe-box bounds.";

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
            return "Vineyard Wrap — early reflections use a wrapping wall image (approx, not a terrace mesh).";
        case PlanShape::lShape:
            return "L-Shape — early reflections use the L polyline with visibility/occlusion (approx). Alcoves are not clamp-only; the notch is not a shoe-box.";
        case PlanShape::polygon:
            return "Polygon — early reflections use an 8-segment hall outline with visibility/occlusion (approx, not a CAD mesh).";
        default:
            return kPlanPreviewTooltip;
    }
}

inline constexpr const char* kCeilingHonestyTooltip =
    "Ceiling profile changes ceiling-image path length and scatter (approx vault, not a mesh).";

/** Apex rise in metres. Flat = 0. Capped so a booth vault cannot exceed the box. */
inline float ceilingApexRise (CeilingType t, float lz) noexcept
{
    const float h = lz > 0.5f ? lz : 0.5f;
    switch (t)
    {
        case CeilingType::barrel:     return 0.14f * h;
        case CeilingType::wideBarrel: return 0.08f * h;
        case CeilingType::dome:       return 0.20f * h;
        case CeilingType::flat:
        case CeilingType::count:
        default:                      return 0.0f;
    }
}

/** Mean vault height used as the Z lattice period. Flat returns lz unchanged. */
inline float ceilingEffectiveLz (CeilingType t, float lz) noexcept
{
    const float rise = ceilingApexRise (t, lz);
    if (rise <= 1.0e-6f)
        return lz;
    constexpr float kMeanSin = 2.0f / 3.14159265358979323846f; // mean of sin(πu) on [0,1]
    switch (t)
    {
        case CeilingType::barrel:
        case CeilingType::wideBarrel: return lz + rise * kMeanSin;
        case CeilingType::dome:       return lz + rise * kMeanSin * kMeanSin;
        default:                      return lz;
    }
}

/** Extra geometric loss per ceiling hit. Does not change wallBetaCeil or airAbsorption. */
inline float ceilingScatter (CeilingType t) noexcept
{
    switch (t)
    {
        case CeilingType::barrel:     return 0.92f;
        case CeilingType::wideBarrel: return 0.95f;
        case CeilingType::dome:       return 0.86f;
        default:                      return 1.0f;
    }
}

/** Mild FDN HF add (0–0.08). Combined with D4 so user HF / large rooms do not double-muffle. */
inline float ceilingFdnColor (CeilingType t) noexcept
{
    switch (t)
    {
        case CeilingType::barrel:     return 0.045f;
        case CeilingType::wideBarrel: return 0.030f;
        case CeilingType::dome:       return 0.080f;
        default:                      return 0.0f;
    }
}

inline const char* ceilingHonestyTooltip (CeilingType t) noexcept
{
    switch (t)
    {
        case CeilingType::barrel:
            return "Barrel vault — ceiling images use a taller Z lattice + light scatter (approx).";
        case CeilingType::wideBarrel:
            return "Wide barrel — shallower vault than Barrel; ceiling images stretch less.";
        case CeilingType::dome:
            return "Dome — tallest vault + most ceiling scatter (approx, not a spherical mesh).";
        case CeilingType::flat:
        default:
            return "Flat — exact shoe-box ceiling / floor image lattice.";
    }
}

} // namespace fr
