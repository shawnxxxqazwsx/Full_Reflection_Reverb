#pragma once

#include "ElevationComponent.h"
#include "RoomPlanComponent.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

/** Left Shape / Size / Ceiling + plan canvas + right Elevation dock (~160 px). */
class RoomPlanPanel final : public juce::Component,
                            private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit RoomPlanPanel (FullReflectionReverbProcessor&);
    ~RoomPlanPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void parameterChanged (const juce::String&, float) override;
    void applySizeMenu (int comboId);
    void syncSizeBoxFromParams();
    void refreshHonestyTooltips();
    float read (const char* id) const;
    int currentShapeIndex() const;
    int currentCeilingIndex() const;

    FullReflectionReverbProcessor& proc_;
    juce::ComboBox shapeBox_, sizeBox_, ceilBox_;
    RoomPlanComponent plan_;
    ElevationComponent elev_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ceilAt_;
    juce::StringArray listened_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomPlanPanel)
};
