#pragma once

#include "ElevationComponent.h"
#include "RoomPlanComponent.h"
#include "UiMode.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

/** Left Shape / Size / Ceiling + Plan; Elevation stacked under Plan at the same width. */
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
    void layoutWallBetaControls();
    float read (const char* id) const;
    int currentShapeIndex() const;
    int currentCeilingIndex() const;

    FullReflectionReverbProcessor& proc_;
    juce::ComboBox shapeBox_, sizeBox_, ceilBox_;
    RoomPlanComponent plan_;
    ElevationComponent elev_;
    juce::ToggleButton wallAdv_ { "Per-wall β" };
    juce::Slider wallL_, wallR_, wallF_, wallB_, wallFl_, wallC_;
    juce::Label wallLLab_, wallRLab_, wallFLab_, wallBLab_, wallFlLab_, wallCLab_;
    juce::Slider scatter_;
    juce::Label scatterLab_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> scatterAt_;
#if FRR_DEV_DEBUG_UI
    juce::Label devDebugLab_;
#endif
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> shapeAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ceilAt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> wallLAt_, wallRAt_,
        wallFAt_, wallBAt_, wallFlAt_, wallCAt_;
    juce::StringArray listened_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomPlanPanel)
};
