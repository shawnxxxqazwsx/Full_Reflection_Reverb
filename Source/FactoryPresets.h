#pragma once

#include <cstddef>

namespace fr {

/** Header factory list. Every row only writes parameters the engine already has.
    Names are plain English and do not contain "Hall" or "Room".
    `sizeKey` / `fanKey` reuse the existing geometry tables. Suggested RT60 on a
    Size row is still not written by the Size menu; a factory preset may write it. */
struct FactoryPreset
{
    const char* name;
    const char* sizeKey;     // RoomSizePresets key, or nullptr
    const char* fanKey;      // FanWrapPresets key, or nullptr
    bool        resetDefaults;
    float       rt60;
    float       hfDamping;
    float       scatter;
    float       modulation;
    float       lateWidth;
    float       preDelayMs;
    float       earlyDb;
    float       lateDb;
    int         material;    // FaceMaterial index, or -1 to leave the six faces
};

inline constexpr float kPresetSkip = -1000.0f;

inline constexpr FactoryPreset kFactoryPresets[] = {
    { "Default",        nullptr,          nullptr,         true,  kPresetSkip, kPresetSkip, kPresetSkip, kPresetSkip, kPresetSkip, kPresetSkip, kPresetSkip, kPresetSkip, -1 },
    { "Vocal Booth",    "vocalBooth",     nullptr,         false, 0.35f, 0.45f, 0.20f, 0.10f, 1.00f,  4.0f,  0.0f,   0.0f, 0 },
    { "Iso Booth",      "isoBooth",       nullptr,         false, 0.45f, 0.40f, 0.20f, 0.10f, 1.00f,  4.0f,  0.0f,   0.0f, 0 },
    { "Control Desk",   "controlRoom",    nullptr,         false, 0.55f, 0.35f, 0.25f, 0.15f, 1.10f,  6.0f,  0.0f,   0.0f, 0 },
    { "Studio Live",    "studioLive",     nullptr,         false, 2.50f, 0.28f, 0.30f, 0.30f, 1.20f,  8.0f,  0.0f,   0.0f, 0 },
    { "Tracking",       "trackingRoom",   nullptr,         false, 1.80f, 0.32f, 0.28f, 0.25f, 1.15f,  8.0f,  0.0f,   0.0f, 0 },
    { "Scoring Stage",  "scoringStage",   nullptr,         false, 2.20f, 0.26f, 0.32f, 0.35f, 1.30f, 12.0f,  0.0f,   0.0f, 0 },
    { "Concert",        "concertHall",    nullptr,         false, 2.80f, 0.24f, 0.35f, 0.30f, 1.35f, 16.0f,  0.0f,   0.0f, 0 },
    { "Cathedral",      "cathedralIsh",   nullptr,         false, 4.50f, 0.22f, 0.40f, 0.20f, 1.40f, 20.0f,  0.0f,   0.0f, 0 },
    { "Corridor",       "corridor",       nullptr,         false, 1.20f, 0.30f, 0.15f, 0.10f, 0.80f,  6.0f,  0.0f,   0.0f, 0 },
    { "Bath",           "bathroomIsh",    nullptr,         false, 1.10f, 0.18f, 0.10f, 0.05f, 1.00f,  4.0f,  0.0f,   0.0f, 3 },
    { "Garage",         "garage",         nullptr,         false, 0.90f, 0.20f, 0.15f, 0.10f, 1.05f,  6.0f,  0.0f,   0.0f, 5 },
    { "Chamber",        "chamber",        nullptr,         false, 1.60f, 0.30f, 0.25f, 0.20f, 1.10f,  8.0f,  0.0f,   0.0f, 2 },
    { "Fan Intimate",   nullptr,          "fanIntimate",   false, 2.00f, 0.28f, 0.30f, 0.30f, 1.25f, 10.0f,  0.0f,   0.0f, 0 },
    { "Fan Lyric",      nullptr,          "fanLyric",      false, 2.50f, 0.26f, 0.32f, 0.30f, 1.30f, 12.0f,  0.0f,   0.0f, 0 },
    { "Symphony Wrap",  nullptr,          "symphonyWrap",  false, 2.80f, 0.24f, 0.35f, 0.28f, 1.40f, 16.0f,  0.0f,   0.0f, 0 },
    { "Ellipse Court",  nullptr,          "ellipseCourt",  false, 2.30f, 0.26f, 0.30f, 0.25f, 1.25f, 12.0f,  0.0f,   0.0f, 0 },
    { "Warm Wood",      "trackingRoom",   nullptr,         false, 1.80f, 0.42f, 0.28f, 0.22f, 1.15f,  8.0f,  0.0f,   0.0f, 2 },
    { "Soft Carpet",    "chamber",        nullptr,         false, 0.70f, 0.60f, 0.45f, 0.15f, 1.05f,  6.0f,  0.0f,  -3.0f, 4 },
    { "Bright Glass",   "chamber",        nullptr,         false, 1.60f, 0.08f, 0.18f, 0.12f, 1.10f,  8.0f,  0.0f,   0.0f, 3 },
    { "Hard Plaster",   "scoringStage",   nullptr,         false, 2.20f, 0.22f, 0.30f, 0.25f, 1.25f, 12.0f,  0.0f,   0.0f, 1 },
    { "Early Detail",   "studioLive",     nullptr,         false, 2.00f, 0.20f, 0.10f, 0.15f, 1.10f,  0.0f,  0.0f, -18.0f, 0 },
    { "Late Bloom",     "cathedralIsh",   nullptr,         false, 4.00f, 0.26f, 0.35f, 0.22f, 1.35f, 24.0f,-12.0f,   0.0f, 0 },
    { "Wide Tail",      "studioLive",     nullptr,         false, 3.20f, 0.28f, 0.30f, 0.35f, 1.55f, 10.0f, -6.0f,   0.0f, 0 },
    { "Narrow Tail",    "studioLive",     nullptr,         false, 2.50f, 0.30f, 0.25f, 0.20f, 0.65f,  8.0f, -3.0f,   0.0f, 0 },
    { "Still Lines",    "studioLive",     nullptr,         false, 3.20f, 0.28f, 0.20f, 0.00f, 1.15f,  8.0f,  0.0f,   0.0f, 0 },
};

inline constexpr int kNumFactoryPresets =
    (int) (sizeof (kFactoryPresets) / sizeof (kFactoryPresets[0]));

} // namespace fr
