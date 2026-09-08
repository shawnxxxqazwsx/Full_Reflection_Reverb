#pragma once

// Product Plan / Elevation / wall-β is the official editor (this flag OFF).
// Listening-debug knobs replace the Plan canvas when ON. DSP never reads this
// flag — same preset render checksum must match with Plan shown or hidden.
// Official / macos-build default is OFF (Plan visible).
// Enable knobs: cmake ... -DFRR_LISTENING_DEBUG_UI=ON

#ifndef FRR_LISTENING_DEBUG_UI
#define FRR_LISTENING_DEBUG_UI 0
#endif

namespace fr {

inline constexpr bool kListeningDebugUi = (FRR_LISTENING_DEBUG_UI != 0);
inline constexpr bool kProductPlanUi = ! kListeningDebugUi;

} // namespace fr
