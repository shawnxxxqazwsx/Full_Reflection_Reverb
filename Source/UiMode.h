#pragma once

// Product Plan / Elevation / wall-β / scatter is the official editor
// (FRR_LISTENING_DEBUG_UI OFF). Listening-debug knobs replace the Plan canvas
// when ON. Dev debug (path counts, EDC dump, Focus metadata) is a separate
// compile flag. DSP never reads either flag — same preset checksum must match
// with Plan shown or hidden.
// Official / macos-build default: both OFF (H5).
//   cmake ... -DFRR_LISTENING_DEBUG_UI=ON
//   cmake ... -DFRR_DEV_DEBUG_UI=ON

#ifndef FRR_LISTENING_DEBUG_UI
#define FRR_LISTENING_DEBUG_UI 0
#endif

#ifndef FRR_DEV_DEBUG_UI
#define FRR_DEV_DEBUG_UI 0
#endif

namespace fr {

inline constexpr bool kListeningDebugUi = (FRR_LISTENING_DEBUG_UI != 0);
inline constexpr bool kDevDebugUi = (FRR_DEV_DEBUG_UI != 0);
inline constexpr bool kProductPlanUi = ! kListeningDebugUi;

} // namespace fr
