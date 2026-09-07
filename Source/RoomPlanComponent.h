#pragma once

#include "PlanLook.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** Top-down room plan. S/L and W/D handles write existing APVTS IDs in bounding-box metres. */
class RoomPlanComponent final : public juce::Component,
                                public juce::SettableTooltipClient,
                                private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit RoomPlanComponent (FullReflectionReverbProcessor&);
    ~RoomPlanComponent() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    juce::String getTooltip() override;

private:
    enum class Hit
    {
        none,
        source,
        listener,
        widthL,
        widthR,
        depthT,
        depthB,
        cornerTL,
        cornerTR,
        cornerBL,
        cornerBR
    };

    struct Map
    {
        juce::Rectangle<float> box;
        float lx = 6.0f;
        float ly = 4.0f;

        juce::Point<float> toScreen (float x, float y) const
        {
            const float w = juce::jmax (1.0f, box.getWidth());
            const float h = juce::jmax (1.0f, box.getHeight());
            return { box.getX() + (x / juce::jmax (0.01f, lx)) * w,
                     box.getBottom() - (y / juce::jmax (0.01f, ly)) * h };
        }

        juce::Point<float> toMetres (juce::Point<float> p) const
        {
            const float w = juce::jmax (1.0f, box.getWidth());
            const float h = juce::jmax (1.0f, box.getHeight());
            return { (p.x - box.getX()) / w * lx,
                     (box.getBottom() - p.y) / h * ly };
        }
    };

    void parameterChanged (const juce::String&, float) override;
    Map currentMap() const;
    float read (const char* id) const;
    void beginWrite (const char* id);
    void writeMetres (const char* id, float metres);
    void endWrites();
    Hit hitTest (juce::Point<float> p) const;
    void applyCursor (Hit);

    FullReflectionReverbProcessor& proc_;
    Hit hit_ { Hit::none };
    float startW_ = 6.0f, startD_ = 4.0f;
    float startPxPerM_ = 20.0f;
    juce::Point<float> startMouse_;
    juce::StringArray begun_;
    juce::StringArray listened_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomPlanComponent)
};
