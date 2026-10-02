#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Advanced plan screen. Binds Src/Lis X and Y. Z stays on the height knobs.
    Screen metres follow the DSP plan: origin at the front-left corner, X across
    the width, Y along the depth toward the back, 5 cm box margin, then the
    polygonal clamp used by ImageSourceEngine. */
class PositionPad final : public juce::Component,
                          private juce::AudioProcessorValueTreeState::Listener,
                          private juce::Timer
{
public:
    explicit PositionPad (FullReflectionReverbProcessor&);
    ~PositionPad() override;

    void paint (juce::Graphics&) override;
    /** Clamped marker centre in this component, for tests and hit checks. */
    juce::Point<float> markerPosition (bool source) const;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum class Who { none, source, listener };

    struct Field
    {
        juce::Rectangle<float> room;
        float ppm = 50.0f;
        float width = 6.0f;
        float depth = 4.0f;
        fr::PlanShape shape = fr::PlanShape::shoeBox;
    };

    void timerCallback() override;
    juce::Point<float> currentPoint(Who) const;
    int pickSourceIndex(juce::Point<float>) const;
    void parameterChanged (const juce::String&, float) override;
    float read (const char* id) const;
    Field field() const;
    juce::Point<float> toScreen (const Field&, float x, float y) const;
    juce::Point<float> toMetres (const Field&, juce::Point<float>) const;
    juce::Point<float> clampXY (Who, float x, float y) const;
    Who pick (juce::Point<float>) const;
    void begin (Who);
    void writeXY (Who, float x, float y);
    void end();
    void resetPoint (Who);

    FullReflectionReverbProcessor& proc_;
    std::atomic<bool> dirty_ {true};
    bool lastSourceMode_ = false;
    int sourceIndex_ = 0;
    Who hot_ = Who::none;
    Who focus_ = Who::source;
    bool dragging_ = false;
    juce::Point<float> lastPos_;
    juce::StringArray begun_;
    juce::StringArray listened_;
};
