#pragma once

#include "PlanLook.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Side-view roof glyph. Height brace writes `roomHeight`; ceiling type is drawing only.
    HOLD: not docked in the editor until UI delivers `v2.3-with-elevation` art. */
class ElevationComponent final : public juce::Component,
                                 public juce::SettableTooltipClient,
                                 private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit ElevationComponent (FullReflectionReverbProcessor&);
    ~ElevationComponent() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    juce::String getTooltip() override;

private:
    void parameterChanged (const juce::String&, float) override;
    float read (const char* id) const;
    juce::Rectangle<float> hallRect() const;
    bool overHeightGrip (juce::Point<float> p) const;

    FullReflectionReverbProcessor& proc_;
    bool dragging_ = false;
    float startH_ = 3.0f;
    float startMouseY_ = 0.0f;
    float startPxPerM_ = 20.0f;
    juce::StringArray listened_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ElevationComponent)
};
