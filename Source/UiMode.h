#pragma once

// Temporary listening-debug editor: knobs instead of the v7e Plan canvas.
// Plan / Elevation / Shape-glyph sources are kept; this only hides them.
//
// Re-enable v7e Plan:
//   cmake ... -DFRR_LISTENING_DEBUG_UI=OFF
// or #define FRR_LISTENING_DEBUG_UI 0 before this header.

#ifndef FRR_LISTENING_DEBUG_UI
#define FRR_LISTENING_DEBUG_UI 1
#endif
