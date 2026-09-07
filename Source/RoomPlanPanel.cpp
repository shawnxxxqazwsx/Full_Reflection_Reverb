#include "RoomPlanPanel.h"
#include "FanWrapPresets.h"
#include "RoomSizePresets.h"

RoomPlanPanel::RoomPlanPanel (FullReflectionReverbProcessor& p)
    : proc_ (p), plan_ (p), elev_ (p)
{
    auto styleBox = [this] (juce::ComboBox& b)
    {
        b.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (b);
    };

    for (int i = 0; i < fr::kNumPlanShapes; ++i)
        shapeBox_.addItem (fr::kPlanShapeLabels[i], i + 1);
    styleBox (shapeBox_);

    sizeBox_.setTextWhenNothingSelected ("Size");
    for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
        sizeBox_.addItem (fr::kRoomSizePresets[i].displayName, i + 1);
    sizeBox_.addSeparator();
    for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
        sizeBox_.addItem (fr::kFanWrapPresets[i].displayName, fr::kNumRoomSizePresets + i + 1);
    styleBox (sizeBox_);
    sizeBox_.onChange = [this] { applySizeMenu (sizeBox_.getSelectedId()); };

    for (int i = 0; i < fr::kNumCeilingTypes; ++i)
        ceilBox_.addItem (fr::kCeilingTypeLabels[i], i + 1);
    styleBox (ceilBox_);
    ceilBox_.setTooltip (fr::kCeilingHonestyTooltip);

    addAndMakeVisible (plan_);
    addAndMakeVisible (elev_);

    shapeAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc_.apvts, IDs::planShape, shapeBox_);
    ceilAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc_.apvts, IDs::ceilingType, ceilBox_);

    listened_.addArray ({
        IDs::roomWidth, IDs::roomDepth, IDs::roomHeight,
        IDs::srcX, IDs::srcY, IDs::srcZ, IDs::lisX, IDs::lisY, IDs::lisZ,
        IDs::wallBeta, IDs::rt60, IDs::planShape, IDs::ceilingType
    });
    for (const auto& id : listened_)
        proc_.apvts.addParameterListener (id, this);

    const int studio = fr::indexOfRoomSizePreset ("studioLive");
    sizeBox_.setSelectedId (studio >= 0 ? studio + 1 : 4, juce::dontSendNotification);
    refreshHonestyTooltips();
}

RoomPlanPanel::~RoomPlanPanel()
{
    for (const auto& id : listened_)
        proc_.apvts.removeParameterListener (id, this);
}

float RoomPlanPanel::read (const char* id) const
{
    if (auto* p = proc_.apvts.getRawParameterValue (id))
        return p->load();
    return 0.0f;
}

int RoomPlanPanel::currentShapeIndex() const
{
    return juce::jlimit (0, fr::kNumPlanShapes - 1, juce::roundToInt (read (IDs::planShape)));
}

int RoomPlanPanel::currentCeilingIndex() const
{
    return juce::jlimit (0, fr::kNumCeilingTypes - 1, juce::roundToInt (read (IDs::ceilingType)));
}

void RoomPlanPanel::refreshHonestyTooltips()
{
    shapeBox_.setTooltip (fr::planHonestyTooltip ((fr::PlanShape) currentShapeIndex()));
    ceilBox_.setTooltip (fr::kCeilingHonestyTooltip);
}

void RoomPlanPanel::applySizeMenu (int comboId)
{
    if (comboId < 1)
        return;
    if (comboId <= fr::kNumRoomSizePresets)
        proc_.applyRoomSizePreset (comboId - 1);
    else
        proc_.applyFanWrapPreset (comboId - fr::kNumRoomSizePresets - 1);
}

void RoomPlanPanel::syncSizeBoxFromParams()
{
    const float w = read (IDs::roomWidth);
    const float d = read (IDs::roomDepth);
    const float h = read (IDs::roomHeight);
    const float sx = read (IDs::srcX), sy = read (IDs::srcY), sz = read (IDs::srcZ);
    const float lx = read (IDs::lisX), ly = read (IDs::lisY), lz = read (IDs::lisZ);
    const float beta = read (IDs::wallBeta);
    const float rt = read (IDs::rt60);
    const int shape = currentShapeIndex();
    const int ceil = currentCeilingIndex();

    auto close = [] (float a, float b) { return std::abs (a - b) < 0.051f; };

    int match = 0;
    for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
    {
        const auto& p = fr::kRoomSizePresets[i];
        const int want = (int) fr::shapeForRoomSizeKey (p.key);
        if (shape == want && ceil == (int) fr::CeilingType::flat
            && close (w, p.width) && close (d, p.depth) && close (h, p.height)
            && close (sx, p.srcX) && close (sy, p.srcY) && close (sz, p.srcZ)
            && close (lx, p.lisX) && close (ly, p.lisY) && close (lz, p.lisZ)
            && close (beta, p.beta) && close (rt, p.rt60))
        {
            match = i + 1;
            break;
        }
    }
    if (match == 0)
    {
        for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
        {
            const auto& p = fr::kFanWrapPresets[i];
            if (shape == (int) p.shape && ceil == (int) p.ceiling
                && close (w, p.width) && close (d, p.depth) && close (h, p.height)
                && close (sx, p.srcX) && close (sy, p.srcY) && close (sz, p.srcZ)
                && close (lx, p.lisX) && close (ly, p.lisY) && close (lz, p.lisZ)
                && close (beta, p.beta) && close (rt, p.rt60))
            {
                match = fr::kNumRoomSizePresets + i + 1;
                break;
            }
        }
    }

    if (sizeBox_.getSelectedId() != match)
        sizeBox_.setSelectedId (match, juce::dontSendNotification);
}

void RoomPlanPanel::parameterChanged (const juce::String&, float)
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RoomPlanPanel> (this)]
    {
        if (safe != nullptr)
        {
            safe->refreshHonestyTooltips();
            safe->syncSizeBoxFromParams();
        }
    });
}

void RoomPlanPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (PlanLook::panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (PlanLook::gold.withMultipliedAlpha (0.55f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

    g.setColour (PlanLook::gold);
    g.setFont (PlanLook::font (13.0f, true));
    g.drawFittedText ("ROOM PLAN", { 14, 8, 160, 20 }, juce::Justification::centredLeft, 1);

    g.setColour (PlanLook::muted);
    g.setFont (PlanLook::font (10.5f));
    const int labelX = 14;
    g.drawFittedText ("Shape",   { labelX, 34, 52, 22 }, juce::Justification::centredLeft, 1);
    g.drawFittedText ("Size",    { labelX, 64, 52, 22 }, juce::Justification::centredLeft, 1);
    g.drawFittedText ("Ceiling", { labelX, 94, 52, 22 }, juce::Justification::centredLeft, 1);

    g.setColour (juce::Colour (0xff323a48));
    g.fillRect (12, getHeight() - 22, getWidth() - 24, 1);
    g.setColour (PlanLook::muted);
    g.setFont (PlanLook::font (10.0f));
    g.drawFittedText ("All dimensions in meters",
                      { 14, getHeight() - 20, 220, 16 }, juce::Justification::centredLeft, 1);
    g.drawFittedText ("Plan view  •  Top down",
                      { getWidth() / 2 - 90, getHeight() - 20, 180, 16 },
                      juce::Justification::centred, 1);
}

void RoomPlanPanel::resized()
{
    shapeBox_.setBounds (70, 34, 128, 22);
    sizeBox_.setBounds  (70, 64, 128, 22);
    ceilBox_.setBounds  (70, 94, 128, 22);

    auto body = getLocalBounds().reduced (8, 8);
    body.removeFromTop (28);
    body.removeFromBottom (22);
    body.removeFromLeft (196);
    elev_.setBounds (body.removeFromRight (160));
    body.removeFromRight (8);
    plan_.setBounds (body);
}
