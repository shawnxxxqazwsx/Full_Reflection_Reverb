#pragma once

#include "UiTokens.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace fr::ui
{
    /** IN / OUT / ER / LATE sample-peak bridge, -60…+6 dBFS.
        Reads plain floats handed in by the editor timer; never touches the audio thread. */
    class MeterBridge final : public juce::Component
    {
    public:
        enum Channel { in, out, er, late, numChannels };

        MeterBridge();

        /** Called at the editor timer rate with linear peaks. */
        void tick (const std::array<float, numChannels>& linearPeaks, bool bypassed, float dtSeconds);

        void paint (juce::Graphics&) override;

        /** Local rectangles the blueprint rays stay out of: title, scale, bars, readouts. */
        juce::Array<juce::Rectangle<int>> clearRects() const;

        static constexpr float kFloorDb = -60.0f;
        static constexpr float kCeilDb  = 6.0f;
        static constexpr float kReleaseDbPerSec = 35.0f;   // 60 dB in ~1.7 s
        static constexpr float kHoldSeconds = 1.5f;

    private:
        struct Ballistics
        {
            float levelDb = -120.0f;
            float holdDb = -120.0f;
            float holdLeft = 0.0f;
        };

        std::array<Ballistics, numChannels> ch_ {};
        bool bypassed_ = false;

        juce::Rectangle<float> barArea() const;
        float yForDb (float db, juce::Rectangle<float> bar) const noexcept;
    };
}
