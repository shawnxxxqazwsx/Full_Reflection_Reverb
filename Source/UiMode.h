#pragma once

// Temporary ship: knobs-only listening editor (FRR_LISTENING_DEBUG_UI ON).
// Plan / Elevation stays compiled (RoomPlanPanel always constructed) and
// returns when the flag is OFF. Flag meaning is unchanged from H5:
//   ON  = knobs, Plan hidden
//   OFF = Plan / Elevation / per-wall β
// Dev debug (path counts, EDC dump) is a separate flag, still OFF.
// DSP never reads either flag — same preset checksum must match
// with Plan shown or hidden.
//   cmake ... -DFRR_LISTENING_DEBUG_UI=OFF   # bring Plan back
//   cmake ... -DFRR_DEV_DEBUG_UI=ON

#ifndef FRR_LISTENING_DEBUG_UI
#define FRR_LISTENING_DEBUG_UI 1
#endif

#ifndef FRR_DEV_DEBUG_UI
#define FRR_DEV_DEBUG_UI 0
#endif

namespace fr {

inline constexpr bool kListeningDebugUi = (FRR_LISTENING_DEBUG_UI != 0);
inline constexpr bool kDevDebugUi = (FRR_DEV_DEBUG_UI != 0);
inline constexpr bool kProductPlanUi = ! kListeningDebugUi;

} // namespace fr
