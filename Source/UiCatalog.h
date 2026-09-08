#pragma once

#include "UiMode.h"

// H: product vs listening/dev-debug control catalog.
// DSP never reads these lists. IDs must stay stable (no rename for layout).

namespace fr {

/** Official editor (FRR_LISTENING_DEBUG_UI=OFF): Plan / Elevation / wall-β / scatter. */
inline constexpr const char* kProductControlIds[] = {
    "roomWidth", "roomDepth", "roomHeight",
    "srcX", "srcY", "srcZ", "lisX", "lisY", "lisZ",
    "ismOrder", "wallBeta",
    "wallBetaL", "wallBetaR", "wallBetaF", "wallBetaB",
    "wallBetaFloor", "wallBetaCeil",
    "rt60", "earlyLateMix", "dryWet", "preDelay",
    "hfDamping", "modulation", "lateWidth",
    "randomizeIsm", "bypass", "outputGain",
    "planShape", "ceilingType",
    "scatter"
};

/** Host / compile-flag debug — not default product chrome. */
inline constexpr const char* kDebugOnlyControlIds[] = {
    "ceilingFocus", "ceilingAim",
    "fdnInject", "binauralMonitor",
    "t60Lo", "t60Hi",
    "matL", "matR", "matF", "matB", "matFloor", "matCeil",
    "airAbsorption"
};

inline constexpr int kNumProductControls =
    (int) (sizeof (kProductControlIds) / sizeof (kProductControlIds[0]));
inline constexpr int kNumDebugOnlyControls =
    (int) (sizeof (kDebugOnlyControlIds) / sizeof (kDebugOnlyControlIds[0]));

inline bool isProductControlId (const char* id) noexcept
{
    if (id == nullptr)
        return false;
    for (int i = 0; i < kNumProductControls; ++i)
    {
        const char* a = kProductControlIds[i];
        const char* b = id;
        while (*a != 0 && *a == *b)
        {
            ++a;
            ++b;
        }
        if (*a == 0 && *b == 0)
            return true;
    }
    return false;
}

inline bool isDebugOnlyControlId (const char* id) noexcept
{
    if (id == nullptr)
        return false;
    for (int i = 0; i < kNumDebugOnlyControls; ++i)
    {
        const char* a = kDebugOnlyControlIds[i];
        const char* b = id;
        while (*a != 0 && *a == *b)
        {
            ++a;
            ++b;
        }
        if (*a == 0 && *b == 0)
            return true;
    }
    return false;
}

} // namespace fr
