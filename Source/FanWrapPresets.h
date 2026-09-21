#pragma once

#include "PlanTypes.h"

#include <cstddef>
#include <cstring>

namespace fr {

/** Size rows for Fan / Wrap. Fan / Ellipse / Horseshoe / Vineyard use wall-image ER. */
struct FanWrapPreset
{
    const char* key;
    const char* displayName;
    PlanShape   shape;
    CeilingType ceiling;
    float width, depth, height;
    float srcX, srcY, srcZ;
    float lisX, lisY, lisZ;
    float beta;
    float rt60;
    bool  nearSpecular;
};

inline constexpr FanWrapPreset kFanWrapPresets[] = {
    { "fanIntimate",     "Fan Intimate ★",     PlanShape::fanHall,  CeilingType::dome,       9.0f,  7.0f,  6.0f, 3.5f, 2.2f, 1.7f,  6.0f,  4.5f, 1.7f, 0.970f, 2.00f, true  },
    { "fanLyric",        "Fan Lyric ★",        PlanShape::fanHall,  CeilingType::barrel,    12.0f,  9.0f,  8.0f, 4.0f, 3.0f, 1.8f,  8.0f,  6.0f, 1.8f, 0.980f, 2.50f, true  },
    { "symphonyWrap",    "Symphony Wrap ★",    PlanShape::vineyard, CeilingType::dome,      16.0f, 12.0f, 10.0f, 7.0f, 5.5f, 2.0f, 11.0f,  8.0f, 2.0f, 0.960f, 2.80f, true  },
    { "symphonyMain",    "Symphony Main ★",    PlanShape::vineyard, CeilingType::wideBarrel,18.0f, 13.0f, 11.0f, 8.0f, 6.0f, 2.2f, 12.5f,  9.0f, 2.2f, 0.970f, 3.20f, true  },
    { "fanArena",        "Fan Arena ★",        PlanShape::fanHall,  CeilingType::dome,      20.0f, 14.0f, 12.0f, 8.0f, 5.0f, 2.5f, 14.0f,  9.0f, 2.5f, 0.985f, 4.00f, true  },
    { "fanChamber",      "Fan Chamber",        PlanShape::fanHall,  CeilingType::flat,       7.0f,  5.5f,  4.5f, 2.8f, 2.0f, 1.6f,  4.8f,  3.5f, 1.6f, 0.940f, 1.40f, false },
    { "ellipseCourt",    "Ellipse Court ★",    PlanShape::ellipse,  CeilingType::dome,      11.0f,  8.0f,  7.0f, 4.0f, 3.0f, 1.8f,  7.0f,  5.5f, 1.8f, 0.975f, 2.30f, true  },
    { "vineyardStudio",  "Vineyard Studio ★",  PlanShape::vineyard, CeilingType::barrel,    10.0f,  8.0f,  5.5f, 4.5f, 3.5f, 1.7f,  7.0f,  5.5f, 1.7f, 0.950f, 1.80f, true  },
};

inline constexpr int kNumFanWrapPresets = (int) (sizeof (kFanWrapPresets) / sizeof (kFanWrapPresets[0]));

inline int indexOfFanWrapPreset (const char* key) noexcept
{
    if (key == nullptr)
        return -1;
    for (int i = 0; i < kNumFanWrapPresets; ++i)
        if (std::strcmp (kFanWrapPresets[i].key, key) == 0)
            return i;
    return -1;
}

inline PlanShape shapeForRoomSizeKey (const char* key) noexcept
{
    if (key != nullptr && std::strcmp (key, "corridor") == 0)
        return PlanShape::corridor;
    return PlanShape::shoeBox;
}

/** Same geometry IDs as shoe-box Size. Does NOT write rt60
    (`FanWrapPreset::rt60` is a suggestion only). Shape / ceiling are set by the caller. */
template <typename Fn>
void applyFanWrapPreset (int index, Fn&& setFloat)
{
    if (index < 0 || index >= kNumFanWrapPresets)
        return;

    const auto& p = kFanWrapPresets[index];
    setFloat ("roomWidth",  p.width);
    setFloat ("roomDepth",  p.depth);
    setFloat ("roomHeight", p.height);
    setFloat ("srcX", p.srcX);
    setFloat ("srcY", p.srcY);
    setFloat ("srcZ", p.srcZ);
    setFloat ("lisX", p.lisX);
    setFloat ("lisY", p.lisY);
    setFloat ("lisZ", p.lisZ);
    setFloat ("wallBeta", p.beta);
}

} // namespace fr
