#pragma once

#include "UiTokens.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace fr::ui
{
    /** Four continuous concentric arcs, IN / OUT / ER / LATE, −60…+6 dBFS.
        Ballistics run on the UI timer. Levels come from the processor's existing
        peakIn / peakOut / peakEr / peakLate atomics. */
    class MeterBridge final : public juce::Component
    {
    public:
        enum Channel { in, out, er, late, numChannels };

        MeterBridge();

        void tick (const std::array<float, numChannels>& linearPeaks, bool bypassed, float dtSeconds);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        struct Ballistics
        {
            float levelDb = -120.0f;
            float holdDb = -120.0f;
            float holdLeft = 0.0f;
        };

        std::array<Ballistics, numChannels> ch_ {};
        bool bypassed_ = false;
        std::array<juce::Rectangle<float>, numChannels> badges_ {};

        static float angleForDb (float db) noexcept;
    };
}
