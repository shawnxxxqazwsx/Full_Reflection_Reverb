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
    ceilBox_.setTooltip (fr::ceilingHonestyTooltip (fr::CeilingType::flat));

    scatterLab_.setText ("Scatter", juce::dontSendNotification);
    scatterLab_.setJustificationType (juce::Justification::centredLeft);
    scatterLab_.setMinimumHorizontalScale (0.7f);
    scatter_.setSliderStyle (juce::Slider::LinearHorizontal);
    scatter_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 14);
    scatter_.setNumDecimalPlacesToDisplay (2);
    scatter_.setName (IDs::scatter);
    scatter_.setTooltip ("s(f) specular/diffuse. 0 = old ER path. Not Ceiling Focus.");
    addAndMakeVisible (scatterLab_);
    addAndMakeVisible (scatter_);
    scatterAt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        proc_.apvts, IDs::scatter, scatter_);

    wallAdv_.setToggleState (true, juce::dontSendNotification);
    wallAdv_.setTooltip ("Face trims around 0.98. Global Beta still scales all six.");
    wallAdv_.onClick = [this] { layoutWallBetaControls(); };
    addAndMakeVisible (wallAdv_);

#if FRR_DEV_DEBUG_UI
    devDebugLab_.setText ("Dev: Focus / EDC dump stay host-only — not a product control.",
                          juce::dontSendNotification);
    devDebugLab_.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (devDebugLab_);
#endif

    auto setupFace = [this] (juce::Slider& s, juce::Label& lab, const char* id,
                             const juce::String& name,
                             std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& at)
    {
        lab.setText (name, juce::dontSendNotification);
        lab.setJustificationType (juce::Justification::centredLeft);
        lab.setMinimumHorizontalScale (0.7f);
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 14);
        s.setNumDecimalPlacesToDisplay (3);
        s.setName (id);
        s.setTooltip ("Face trim. Effective β = Beta × (this / 0.98). IDs stay wallBeta*.");
        addAndMakeVisible (lab);
        addAndMakeVisible (s);
        at = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            proc_.apvts, id, s);
    };
    setupFace (wallL_,  wallLLab_,  IDs::wallBetaL,     "β L",     wallLAt_);
    setupFace (wallR_,  wallRLab_,  IDs::wallBetaR,     "β R",     wallRAt_);
    setupFace (wallF_,  wallFLab_,  IDs::wallBetaF,     "β F",     wallFAt_);
    setupFace (wallB_,  wallBLab_,  IDs::wallBetaB,     "β B",     wallBAt_);
    setupFace (wallFl_, wallFlLab_, IDs::wallBetaFloor, "β Floor", wallFlAt_);
    setupFace (wallC_,  wallCLab_,  IDs::wallBetaCeil,  "β Ceil",  wallCAt_);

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
    layoutWallBetaControls();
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
    ceilBox_.setTooltip (fr::ceilingHonestyTooltip ((fr::CeilingType) currentCeilingIndex()));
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
    g.setFont (PlanLook::font (9.5f));
    g.drawFittedText ("Shape / Size / Ceiling  ·  Plan  ·  Elevation  ·  β  ·  scatter",
                      { 170, 10, 420, 16 }, juce::Justification::centredLeft, 1);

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
    g.drawFittedText ("Plan  •  Elevation under  •  same width",
                      { getWidth() / 2 - 130, getHeight() - 20, 260, 16 },
                      juce::Justification::centred, 1);
}

void RoomPlanPanel::layoutWallBetaControls()
{
    const bool on = wallAdv_.getToggleState();
    juce::Component* extra[] = {
        &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_,
        &wallLLab_, &wallRLab_, &wallFLab_, &wallBLab_, &wallFlLab_, &wallCLab_
    };
    for (auto* c : extra)
        c->setVisible (on);
    resized();
}

void RoomPlanPanel::resized()
{
    shapeBox_.setBounds (70, 34, 128, 22);
    sizeBox_.setBounds  (70, 64, 128, 22);
    ceilBox_.setBounds  (70, 94, 128, 22);
    scatterLab_.setBounds (14, 122, 52, 20);
    scatter_.setBounds (66, 122, 116, 20);
    wallAdv_.setBounds (14, 146, 168, 20);

    const bool on = wallAdv_.getToggleState();
    if (on)
    {
        const int xLab = 14, xS = 68, rowH = 22;
        int y = 170;
        auto row = [&] (juce::Label& lab, juce::Slider& s)
        {
            lab.setBounds (xLab, y, 52, rowH);
            s.setBounds (xS, y, 114, rowH);
            y += rowH;
        };
        row (wallLLab_, wallL_);
        row (wallRLab_, wallR_);
        row (wallFLab_, wallF_);
        row (wallBLab_, wallB_);
        row (wallFlLab_, wallFl_);
        row (wallCLab_, wallC_);
    }

#if FRR_DEV_DEBUG_UI
    devDebugLab_.setBounds (14, getHeight() - 40, 180, 16);
#endif

    auto body = getLocalBounds().reduced (8, 8);
    body.removeFromTop (28);
    body.removeFromBottom (22);
    body.removeFromLeft (196);
    // r3 reachability: Elevation under Plan, same width (not a 160 px right dock).
    constexpr int kElevH = 96;
    constexpr int kGap = 6;
    elev_.setBounds (body.removeFromBottom (kElevH));
    body.removeFromBottom (kGap);
    plan_.setBounds (body);
}
