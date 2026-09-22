#pragma once

#include <cstddef>
#include <cstring>

namespace fr {

/** Factory shoe-box rooms. All 12 are non-cubic. Fan / Ellipse / Horseshoe ER is Phase 2. */
struct RoomSizePreset
{
    const char* key;
    const char* displayName; // ASCII menu label; ★ marks the near-specular set
    float width;
    float depth;
    float height;
    float srcX, srcY, srcZ;
    float lisX, lisY, lisZ;
    float beta;
    float rt60;
    bool  nearSpecular;
};

inline constexpr RoomSizePreset kRoomSizePresets[] = {
    { "vocalBooth",    "Vocal Booth",        2.4f,  2.0f,  2.3f, 1.0f, 0.9f, 1.50f,  1.6f, 1.3f, 1.50f, 0.880f, 0.35f, false },
    { "isoBooth",      "Iso Booth",          2.6f,  2.1f,  2.4f, 1.1f, 0.9f, 1.55f,  1.9f, 1.4f, 1.55f, 0.900f, 0.45f, false },
    { "controlRoom",   "Control Room",       5.5f,  4.2f,  2.8f, 2.2f, 1.8f, 1.20f,  3.8f, 2.6f, 1.20f, 0.920f, 0.55f, false },
    { "studioLive",    "Studio Live ★",      6.0f,  4.0f,  3.0f, 2.0f, 1.5f, 1.60f,  4.5f, 2.8f, 1.60f, 0.980f, 2.50f, true  },
    { "trackingRoom",  "Tracking Room ★",    8.0f,  6.5f,  3.5f, 2.5f, 2.0f, 1.70f,  5.5f, 4.0f, 1.70f, 0.970f, 1.80f, true  },
    { "scoringStage",  "Scoring Stage ★",   14.0f, 11.0f,  8.0f, 4.0f, 3.5f, 2.00f,  9.0f, 7.0f, 2.00f, 0.960f, 2.20f, true  },
    { "concertHall",   "Concert Hall ★",    18.0f, 12.0f, 10.0f, 5.0f, 4.0f, 2.50f, 12.0f, 8.0f, 2.50f, 0.950f, 2.80f, true  },
    { "cathedralIsh",  "Cathedral-ish ★",   20.0f, 14.0f, 12.0f, 6.0f, 5.0f, 3.00f, 14.0f, 9.0f, 3.00f, 0.985f, 4.50f, true  },
    { "corridor",      "Corridor",          12.0f,  2.4f,  2.6f, 2.0f, 1.2f, 1.60f,  8.0f, 1.2f, 1.60f, 0.940f, 1.20f, false },
    { "bathroomIsh",   "Bathroom-ish ★",     3.2f,  2.2f,  2.5f, 1.2f, 0.9f, 1.50f,  2.2f, 1.5f, 1.50f, 0.990f, 1.10f, true  },
    { "garage",        "Garage",             7.0f,  5.0f,  2.5f, 2.0f, 1.5f, 1.40f,  5.0f, 3.2f, 1.40f, 0.930f, 0.90f, false },
    { "chamber",       "Chamber ★",          4.5f,  3.2f,  3.8f, 1.5f, 1.2f, 1.80f,  3.2f, 2.2f, 1.80f, 0.975f, 1.60f, true  },
};

inline constexpr int kNumRoomSizePresets = (int) (sizeof (kRoomSizePresets) / sizeof (kRoomSizePresets[0]));

inline int indexOfRoomSizePreset (const char* key) noexcept
{
    if (key == nullptr)
        return -1;
    for (int i = 0; i < kNumRoomSizePresets; ++i)
        if (std::strcmp (kRoomSizePresets[i].key, key) == 0)
            return i;
    return -1;
}

/** Writes room W/D/H, src/lis XYZ, wallBeta.
    Does NOT write rt60. `RoomSizePreset::rt60` is the suggested decay
    (shown in the editor, documented in the README) so a Size pick cannot
    wipe a listening-test RT60. Leaves ismOrder, randomizeIsm, mix,
    dry/wet, predelay, HF, output, bypass. */
template <typename Fn>
void applyRoomSizePreset (int index, Fn&& setFloat)
{
    if (index < 0 || index >= kNumRoomSizePresets)
        return;

    const auto& p = kRoomSizePresets[index];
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
