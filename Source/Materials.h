#pragma once

#include "DspCommon.h"
#include "ImageSourceEngine.h"

namespace fr {

/** Per-face finish. Distinct from ceilingColor / Ceiling Focus / Aim.
    Neutral is identity (Habets / default T60(f) unchanged). */
enum class FaceMaterial : int
{
    Neutral = 0,
    Plaster,
    Wood,
    Glass,
    Carpet,
    Concrete,
    count
};

inline constexpr const char* kFaceMaterialLabels[] = {
    "Neutral", "Plaster", "Wood", "Glass", "Carpet", "Concrete"
};

inline constexpr int kNumFaceMaterials = (int) FaceMaterial::count;

inline const char* faceMaterialLabel (FaceMaterial m) noexcept
{
    const int i = (int) m;
    if (i < 0 || i >= kNumFaceMaterials)
        return kFaceMaterialLabels[0];
    return kFaceMaterialLabels[i];
}

inline FaceMaterial clampFaceMaterial (int i) noexcept
{
    return (FaceMaterial) clampi (i, 0, kNumFaceMaterials - 1);
}

/** Extra broadband β scale. Neutral = 1 (no Habets change). */
inline float materialBetaScale (FaceMaterial m) noexcept
{
    switch (m)
    {
        case FaceMaterial::Plaster:  return 0.99f;
        case FaceMaterial::Wood:     return 0.96f;
        case FaceMaterial::Glass:    return 1.00f;
        case FaceMaterial::Carpet:   return 0.88f;
        case FaceMaterial::Concrete: return 0.97f;
        case FaceMaterial::Neutral:
        case FaceMaterial::count:
        default:                     return 1.00f;
    }
}

/** T60(f) high-band ratio vs the user RT60. Neutral = 1. Not ceilingColor. */
inline float materialT60HiRatio (FaceMaterial m) noexcept
{
    switch (m)
    {
        case FaceMaterial::Plaster:  return 0.98f;
        case FaceMaterial::Wood:     return 0.90f;
        case FaceMaterial::Glass:    return 1.06f;
        case FaceMaterial::Carpet:   return 0.70f;
        case FaceMaterial::Concrete: return 0.94f;
        case FaceMaterial::Neutral:
        case FaceMaterial::count:
        default:                     return 1.00f;
    }
}

inline float materialT60LoRatio (FaceMaterial m) noexcept
{
    switch (m)
    {
        case FaceMaterial::Carpet:   return 0.92f;
        case FaceMaterial::Wood:     return 0.97f;
        case FaceMaterial::Glass:    return 1.02f;
        default:                     return 1.00f;
    }
}

inline float meanMaterialT60Hi (const FaceMaterial mats[(int) WallFace::Count]) noexcept
{
    float acc = 0.0f;
    for (int i = 0; i < (int) WallFace::Count; ++i)
        acc += materialT60HiRatio (mats[i]);
    return acc / (float) (int) WallFace::Count;
}

inline float meanMaterialT60Lo (const FaceMaterial mats[(int) WallFace::Count]) noexcept
{
    float acc = 0.0f;
    for (int i = 0; i < (int) WallFace::Count; ++i)
        acc += materialT60LoRatio (mats[i]);
    return acc / (float) (int) WallFace::Count;
}

} // namespace fr
