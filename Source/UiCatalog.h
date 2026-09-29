#pragma once

#include "UiMode.h"

// H: product vs listening/dev-debug control catalog.
// DSP never reads these lists. IDs must stay stable (no rename for layout).
//
// Knobs-only ship wiring (FRR_LISTENING_DEBUG_UI ON; no Plan/Elevation):
//   aligned (main): room W/D/H, src/lis XYZ, ismOrder, wallBeta, scatter,
//                   ceilingFocus/Aim, rt60, earlyLateMix, dryWet, preDelay,
//                   hfDamping, outputGain, lateWidth, modulation,
//                   randomizeIsm, bypass, planShape, ceilingType
//   aligned (Advanced / Materials): wallBetaL…Ceil, matL…Ceil, t60Lo/Hi,
//                   fdnInject, airAbsorption, binauralMonitor
//   aligned preset: Size combo (no ID; writes room/pos/wallBeta, NOT rt60)
//   host bus only: immersive layout (no fake knob)
//   has control / no param: none
//   Plan/Elevation: compiled, setVisible(false)

namespace fr {

/** Ship knobs-only (FRR_LISTENING_DEBUG_UI ON). Plan IDs stay listed so
    -DFRR_LISTENING_DEBUG_UI=OFF can restore the canvas without renaming. */
inline constexpr const char* kProductControlIds[] = {
    "roomWidth", "roomDepth", "roomHeight",
    "srcX", "srcY", "srcZ", "lisX", "lisY", "lisZ",
    "ismOrder", "wallBeta",
    "wallBetaL", "wallBetaR", "wallBetaF", "wallBetaB",
    "wallBetaFloor", "wallBetaCeil",
    "rt60", "earlyLateMix", "earlyLevel", "lateLevel", "dryWet", "preDelay",
    "hfDamping", "modulation", "lateWidth",
    "randomizeIsm", "bypass", "outputGain",
    "planShape", "ceilingType",
    "scatter", "ceilingFocus", "ceilingAim",
    "fdnInject", "binauralMonitor",
    "t60Lo", "t60Hi",
    "matL", "matR", "matF", "matB", "matFloor", "matCeil",
    "airAbsorption"
};

/** Empty: every DSP ID is editor-bound. Immersive layout is the host bus. */
inline constexpr const char* kDebugOnlyControlIds[] = { "" };
inline constexpr int kNumProductControls =
    (int) (sizeof (kProductControlIds) / sizeof (kProductControlIds[0]));
inline constexpr int kNumDebugOnlyControls = 0;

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
