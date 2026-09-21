#include "PluginEditor.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanLook.h"
#include "RoomSizePresets.h"
#include "UiMode.h"

namespace
{
    const juce::Colour kBg      { 0xff121820 };
    const juce::Colour kPanel   { 0xff1a222c };
    const juce::Colour kPanel2  { 0xff262c38 };
    const juce::Colour kGold    { 0xffc8a874 };
    const juce::Colour kTeal    { 0xff78a8a4 };
    const juce::Colour kText    { 0xffd1d5db };
    const juce::Colour kMuted   { 0xff9aa3b2 };
    const juce::Colour kLine    { 0xff323a48 };

    juce::Font uiFont (float height, bool bold = false)
    {
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        return bold ? f.boldened() : f;
    }

    void paintRegion (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (kGold.withMultipliedAlpha (0.35f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (kGold.withMultipliedAlpha (0.55f));
        g.fillRect (r.getX() + 12, r.getY() + 22, r.getWidth() - 24, 1);
        g.setColour (kGold);
        g.setFont (uiFont (11.0f, true));
        g.drawFittedText (title, r.removeFromTop (20).reduced (12, 0),
                          juce::Justification::centredLeft, 1);
    }
}

FullReflectionReverbEditor::Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, kBg);
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff12161d));
    setColour (juce::Slider::textBoxOutlineColourId, kLine);
    setColour (juce::Slider::trackColourId, kGold);
    setColour (juce::Slider::thumbColourId, kGold);
    setColour (juce::Slider::backgroundColourId, kPanel2);
    setColour (juce::Label::textColourId, kMuted);
    setColour (juce::ToggleButton::textColourId, kText);
    setColour (juce::ToggleButton::tickColourId, kGold);
    setColour (juce::ToggleButton::tickDisabledColourId, kMuted);
    setColour (juce::ComboBox::backgroundColourId, kPanel2);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff5a6270));
    setColour (juce::ComboBox::arrowColourId, kGold);
    setColour (juce::ComboBox::focusedOutlineColourId, kGold);
    setColour (juce::PopupMenu::backgroundColourId, kPanel);
    setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kGold.withMultipliedAlpha (0.28f));
    setColour (juce::PopupMenu::highlightedTextColourId, kText);
}

void FullReflectionReverbEditor::Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                                          float sliderPos, float a0, float a1, juce::Slider& s)
{
    const auto id = s.getName();
    const bool timeMix = id == "rt60" || id == "dryWet";
    const bool late = id.containsIgnoreCase ("t60")
                      || id.containsIgnoreCase ("hfDamp")
                      || id.containsIgnoreCase ("earlyLate")
                      || id.containsIgnoreCase ("preDelay")
                      || id.containsIgnoreCase ("outputGain")
                      || id.containsIgnoreCase ("modulation")
                      || id.containsIgnoreCase ("lateWidth")
                      || id.containsIgnoreCase ("scatter")
                      || id.containsIgnoreCase ("fdnInject");
    const auto accent = timeMix ? kGold : (late ? kTeal : kGold);

    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = a0 + sliderPos * (a1 - a0);
    const bool hero = radius >= 48.0f;
    const float arcR = radius - (hero ? 16.0f : 11.0f);
    const float stroke = hero ? 3.4f : 2.1f;

    g.setColour (juce::Colour (0xff0c1016));
    g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
    g.setColour (accent.withMultipliedAlpha (hero ? 0.85f : 0.45f));
    g.drawEllipse (c.x - radius + 1.0f, c.y - radius + 1.0f,
                   radius * 2.0f - 2.0f, radius * 2.0f - 2.0f, hero ? 1.6f : 1.0f);

    const int ticks = hero ? 11 : 7;
    for (int i = 0; i < ticks; ++i)
    {
        const float t = (float) i / (float) (ticks - 1);
        const float a = a0 + t * (a1 - a0);
        const bool end = i == 0 || i + 1 == ticks;
        juce::Path tick;
        const float inner = radius - (hero ? 11.0f : 8.0f);
        const float len = end ? (hero ? 7.0f : 5.0f) : (hero ? 4.0f : 3.0f);
        tick.addRectangle (-0.6f, -inner, 1.2f, len);
        g.setColour (end ? kText : kMuted);
        g.fillPath (tick, juce::AffineTransform::rotation (a).translated (c.x, c.y));
    }

    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (kLine);
    g.strokePath (track, juce::PathStrokeType (stroke * 0.45f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    juce::Path val;
    val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, angle, true);
    g.setColour (accent);
    g.strokePath (val, juce::PathStrokeType (stroke, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    juce::Path pointer;
    pointer.addRoundedRectangle (-(hero ? 1.15f : 0.75f), -radius + (hero ? 18.0f : 13.0f),
                                 hero ? 2.3f : 1.5f, radius * 0.40f, 0.6f);
    g.setColour (kText);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));

    const float cap = hero ? 5.5f : 3.2f;
    g.setColour (accent);
    g.fillEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
}

void FullReflectionReverbEditor::Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h,
                                                         float pos, float, float, juce::Slider::SliderStyle,
                                                         juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f, 6.0f);
    const bool teal = s.getName().containsIgnoreCase ("lisZ");
    const auto accent = teal ? kTeal : kGold;
    g.setColour (kPanel2);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (kLine);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    auto fill = r.withWidth (juce::jmax (2.0f, (pos - (float) x)));
    fill = fill.getIntersection (r);
    g.setColour (accent.withMultipliedAlpha (0.85f));
    g.fillRoundedRectangle (fill, 3.0f);
}

void FullReflectionReverbEditor::Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b,
                                                         bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? kGold.withMultipliedAlpha (highlighted ? 0.28f : 0.16f)
                    : kPanel2.withMultipliedAlpha (highlighted ? 1.0f : 0.85f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? kGold : kLine);
    g.drawRoundedRectangle (r, 5.0f, 1.15f);
    g.setColour (on ? kText : kMuted);
    g.setFont (uiFont (12.0f, true));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0),
                      juce::Justification::centred, 1);
}

void FullReflectionReverbEditor::Look::drawButtonBackground (juce::Graphics& g, juce::Button& b,
                                                            const juce::Colour&, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? kGold.withMultipliedAlpha (0.16f)
                    : (highlighted ? kPanel2 : juce::Colour (0xff141b24)));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (on ? kGold : kLine);
    g.drawRoundedRectangle (r, 3.0f, on ? 1.35f : 1.0f);
    if (on)
    {
        g.setColour (kGold);
        g.fillRect (r.getX() + 10.0f, r.getBottom() - 2.5f, r.getWidth() - 20.0f, 2.0f);
    }
}

juce::Font FullReflectionReverbEditor::Look::getTextButtonFont (juce::TextButton&, int)
{
    return uiFont (13.0f);
}

juce::Font FullReflectionReverbEditor::Look::getLabelFont (juce::Label&)
{
    return uiFont (11.0f);
}

juce::Label* FullReflectionReverbEditor::Look::createSliderTextBox (juce::Slider& s)
{
    auto* box = juce::LookAndFeel_V4::createSliderTextBox (s);
    box->setFont (uiFont (11.0f));
    return box;
}

void FullReflectionReverbEditor::Knob::setup (FullReflectionReverbProcessor& proc, const juce::String& id,
                                              const juce::String& name, Look& lf, int decimals)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
    slider.setNumDecimalPlacesToDisplay (decimals);
    slider.setName (id);
    slider.setLookAndFeel (&lf);
    title.setText (name, juce::dontSendNotification);
    title.setJustificationType (juce::Justification::centred);
    title.setMinimumHorizontalScale (0.72f);
    title.setFont (uiFont (11.0f, true));
    title.setColour (juce::Label::textColourId, kText);
    title.setLookAndFeel (&lf);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, slider);
}

void FullReflectionReverbEditor::Meter::setup (FullReflectionReverbProcessor& proc, const juce::String& id,
                                               const juce::String& name, Look& lf, int decimals)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 16);
    slider.setNumDecimalPlacesToDisplay (decimals);
    slider.setName (id);
    slider.setLookAndFeel (&lf);
    title.setText (name, juce::dontSendNotification);
    title.setJustificationType (juce::Justification::centredLeft);
    title.setFont (uiFont (10.5f, true));
    title.setLookAndFeel (&lf);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, slider);
}

FullReflectionReverbEditor::FullReflectionReverbEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p), planPanel_ (p)
{
    setLookAndFeel (&look_);
    setSize (1200, 800);
    startTimerHz (30);
    setResizable (false, false);

    auto add = [this] (Knob& k, const char* id, const juce::String& name, int decimals = 2)
    {
        k.setup (proc_, id, name, look_, decimals);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.title);
    };

    add (order_,    IDs::ismOrder,     "ISM Order", 0);
    add (beta_,     IDs::wallBeta,     "Wall Beta", 3);
    add (scatter_,  IDs::scatter,      "Scatter", 2);
    add (focus_,    IDs::ceilingFocus, "Ceiling Focus", 2);
    add (aim_,      IDs::ceilingAim,   "Ceiling Aim", 2);
    add (roomW_,    IDs::roomWidth,    "Room Width", 2);
    add (roomD_,    IDs::roomDepth,    "Depth", 2);
    add (roomH_,    IDs::roomHeight,   "Height", 2);
    add (srcX_,     IDs::srcX,         "Src X", 2);
    add (srcY_,     IDs::srcY,         "Src Y", 2);
    add (srcZKnob_, IDs::srcZ,         "Src Z", 2);
    add (lisX_,     IDs::lisX,         "Lis X", 2);
    add (lisY_,     IDs::lisY,         "Lis Y", 2);
    add (lisZKnob_, IDs::lisZ,         "Lis Z", 2);
    add (preDelay_, IDs::preDelay,     "Pre-Delay", 1);
    add (hfDamp_,   IDs::hfDamping,    "HF Damping", 2);
    add (outGain_,  IDs::outputGain,   "Output Gain", 1);
    add (dryWet_,      IDs::dryWet,       "Dry/Wet", 2);
    add (rt60_,        IDs::rt60,         "RT60", 2);
    add (mix_,         IDs::earlyLateMix, "Early/Late", 2);
    add (lateWidth_,   IDs::lateWidth,    "Late Width", 2);
    add (modulation_,  IDs::modulation,   "Modulation", 2);

    order_.slider.setTooltip ("ISM image order (2–5). Shoe-box early field.");
    beta_.slider.setTooltip ("Global wall reflection — scales all six face trims.");
    scatter_.slider.setTooltip ("Moves ER energy off the specular image into the FDN. 0 = old specular peaks. Not Ceiling Focus.");
    focus_.slider.setTooltip ("ER-only concave focus (dome > barrel). Never enters the FDN.");
    aim_.slider.setTooltip ("Ceiling Aim: lateral ↔ overhead. ER only.");
    rt60_.slider.setTooltip ("Late T60 of the body band. HF Damping and T60 High shorten only the air band. Size does not write this knob.");
    mix_.slider.setTooltip ("0 = early reflections, 1 = FDN tail.");
    roomW_.slider.setTooltip ("Room width in metres. Not Late Width.");
    lateWidth_.slider.setTooltip ("Stereo late Side, bed spread, and HOA Y. Not room width.");
    hfDamp_.slider.setTooltip ("Shortens the late air band (above ~4 kHz). 0 = air follows RT60.");
    preDelay_.slider.setTooltip ("Wet pre-delay, added before the early/late handoff.");
    dryWet_.slider.setTooltip ("Dry/wet mix. Rotary — not a fader.");

    addAndMakeVisible (planPanel_);
    planPanel_.setVisible (fr::kProductPlanUi);

#if FRR_LISTENING_DEBUG_UI
    srcZ_.slider.setVisible (false);
    srcZ_.title.setVisible (false);
    lisZ_.slider.setVisible (false);
    lisZ_.title.setVisible (false);

    shapeLab_.setText ("Shape", juce::dontSendNotification);
    sizeLab_.setText ("Size", juce::dontSendNotification);
    ceilLab_.setText ("Ceiling", juce::dontSendNotification);
    shapeLab_.setJustificationType (juce::Justification::centredLeft);
    sizeLab_.setJustificationType (juce::Justification::centredLeft);
    ceilLab_.setJustificationType (juce::Justification::centredLeft);
    shapeLab_.setLookAndFeel (&look_);
    sizeLab_.setLookAndFeel (&look_);
    ceilLab_.setLookAndFeel (&look_);
    addAndMakeVisible (shapeLab_);
    addAndMakeVisible (sizeLab_);
    addAndMakeVisible (ceilLab_);
    addAndMakeVisible (shapeBox_);
    addAndMakeVisible (sizeBox_);
    addAndMakeVisible (ceilBox_);
    setupSizeMenu();
#else
    scatter_.slider.setVisible (false);
    scatter_.title.setVisible (false);
    focus_.slider.setVisible (false);
    focus_.title.setVisible (false);
    aim_.slider.setVisible (false);
    aim_.title.setVisible (false);
    srcZ_.setup (proc_, IDs::srcZ, "Src Z", look_, 2);
    lisZ_.setup (proc_, IDs::lisZ, "Lis Z", look_, 2);
    roomW_.slider.setVisible (false);
    roomW_.title.setVisible (false);
    roomD_.slider.setVisible (false);
    roomD_.title.setVisible (false);
    srcX_.slider.setVisible (false);
    srcX_.title.setVisible (false);
    srcY_.slider.setVisible (false);
    srcY_.title.setVisible (false);
    srcZKnob_.slider.setVisible (false);
    srcZKnob_.title.setVisible (false);
    lisX_.slider.setVisible (false);
    lisX_.title.setVisible (false);
    lisY_.slider.setVisible (false);
    lisY_.title.setVisible (false);
    lisZKnob_.slider.setVisible (false);
    lisZKnob_.title.setVisible (false);
    shapeBox_.setVisible (false);
    sizeBox_.setVisible (false);
    ceilBox_.setVisible (false);
    shapeLab_.setVisible (false);
    sizeLab_.setVisible (false);
    ceilLab_.setVisible (false);
    addAndMakeVisible (srcZ_.slider);
    addAndMakeVisible (srcZ_.title);
    addAndMakeVisible (lisZ_.slider);
    addAndMakeVisible (lisZ_.title);
    roomH_.slider.setTooltip ("Room Height — linked to Elevation H.");
#endif

    randomize_.setLookAndFeel (&look_);
    bypass_.setLookAndFeel (&look_);
    addAndMakeVisible (randomize_);
    addAndMakeVisible (bypass_);
    randomizeAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        proc_.apvts, IDs::randomizeIsm, randomize_);
    bypassAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        proc_.apvts, IDs::bypass, bypass_);

    setupAdvanced();
}

void FullReflectionReverbEditor::setupSizeMenu()
{
    shapeBox_.setLookAndFeel (&look_);
    sizeBox_.setLookAndFeel (&look_);
    shapeBox_.setJustificationType (juce::Justification::centredLeft);
    sizeBox_.setJustificationType (juce::Justification::centredLeft);
    shapeBox_.clear (juce::dontSendNotification);
    for (int i = 0; i < fr::kNumPlanShapes; ++i)
        shapeBox_.addItem (fr::kPlanShapeLabels[i], i + 1);
    shapeAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc_.apvts, IDs::planShape, shapeBox_);

    ceilBox_.setLookAndFeel (&look_);
    ceilBox_.setJustificationType (juce::Justification::centredLeft);
    ceilBox_.clear (juce::dontSendNotification);
    for (int i = 0; i < fr::kNumCeilingTypes; ++i)
        ceilBox_.addItem (fr::kCeilingTypeLabels[i], i + 1);
    ceilAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc_.apvts, IDs::ceilingType, ceilBox_);
    ceilBox_.setTooltip (fr::ceilingHonestyTooltip (fr::CeilingType::flat));

    sizeBox_.clear (juce::dontSendNotification);
    sizeBox_.setTextWhenNothingSelected ("Size");
    for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
        sizeBox_.addItem (fr::kRoomSizePresets[i].displayName, i + 1);
    sizeBox_.addSeparator();
    for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
        sizeBox_.addItem (fr::kFanWrapPresets[i].displayName, fr::kNumRoomSizePresets + i + 1);
    sizeBox_.onChange = [this] { applySizeMenu (sizeBox_.getSelectedId()); };
    sizeBox_.setTooltip ("Writes room size, source/listener, and Wall Beta. Does not write RT60. The row's RT60 figure is a suggestion only.");
    const int studio = fr::indexOfRoomSizePreset ("studioLive");
    sizeBox_.setSelectedId (studio >= 0 ? studio + 1 : 4, juce::dontSendNotification);

    const char* tabNames[] = { "Master", "Character", "Low", "Advanced", "Reflections" };
    for (int i = 0; i < 5; ++i)
    {
        tabs_[i].setButtonText (tabNames[i]);
        tabs_[i].setLookAndFeel (&look_);
        tabs_[i].setClickingTogglesState (true);
        tabs_[i].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1a222c));
        tabs_[i].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffc8a874).withMultipliedAlpha (0.35f));
        tabs_[i].setColour (juce::TextButton::textColourOffId, juce::Colour (0xff9aa3b2));
        tabs_[i].setColour (juce::TextButton::textColourOnId, juce::Colour (0xffd1d5db));
        tabs_[i].onClick = [this, i] { showTab (i); };
        addAndMakeVisible (tabs_[i]);
    }

    sizeHint_.setJustificationType (juce::Justification::centredLeft);
    sizeHint_.setMinimumHorizontalScale (0.7f);
    sizeHint_.setLookAndFeel (&look_);
    sizeHint_.setFont (uiFont (11.0f));
    addAndMakeVisible (sizeHint_);
    updateSizeHint (sizeBox_.getSelectedId());
}

void FullReflectionReverbEditor::updateSizeHint (int comboId)
{
    float suggested = -1.0f;
    if (comboId >= 1 && comboId <= fr::kNumRoomSizePresets)
        suggested = fr::kRoomSizePresets[comboId - 1].rt60;
    else if (comboId > fr::kNumRoomSizePresets
             && comboId <= fr::kNumRoomSizePresets + fr::kNumFanWrapPresets)
        suggested = fr::kFanWrapPresets[comboId - fr::kNumRoomSizePresets - 1].rt60;

    if (suggested < 0.0f)
        sizeHint_.setText ("Size does not write RT60", juce::dontSendNotification);
    else
        sizeHint_.setText ("Suggests RT60 " + juce::String (suggested, 2) + " s — not applied",
                           juce::dontSendNotification);
    sizeHint_.setTooltip ("Factory rows used to overwrite RT60. They no longer do. Set the RT60 knob yourself.");
}

void FullReflectionReverbEditor::applySizeMenu (int comboId)
{
    if (comboId < 1)
        return;
    if (comboId <= fr::kNumRoomSizePresets)
        proc_.applyRoomSizePreset (comboId - 1);
    else
        proc_.applyFanWrapPreset (comboId - fr::kNumRoomSizePresets - 1);
    updateSizeHint (comboId);
}

void FullReflectionReverbEditor::setupAdvanced()
{
    advanced_.setLookAndFeel (&look_);
    advanced_.setToggleState (false, juce::dontSendNotification);
    advanced_.onClick = [this] { applyAdvancedVisibility(); };
    binaural_.setLookAndFeel (&look_);
    addAndMakeVisible (advanced_);
    addAndMakeVisible (binaural_);
    binauralAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        proc_.apvts, IDs::binauralMonitor, binaural_);

    auto knob = [this] (Knob& k, const char* id, const juce::String& name, int decimals = 2)
    {
        k.setup (proc_, id, name, look_, decimals);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.title);
    };
    knob (wallL_,  IDs::wallBetaL,     "Beta L", 3);
    knob (wallR_,  IDs::wallBetaR,     "Beta R", 3);
    knob (wallF_,  IDs::wallBetaF,     "Beta F", 3);
    knob (wallB_,  IDs::wallBetaB,     "Beta B", 3);
    knob (wallFl_, IDs::wallBetaFloor, "Beta Floor", 3);
    knob (wallC_,  IDs::wallBetaCeil,  "Beta Ceil", 3);
    knob (t60Lo_,     IDs::t60Lo,         "T60 Lo");
    knob (t60Hi_,     IDs::t60Hi,         "T60 Hi");
    knob (fdnInject_, IDs::fdnInject,     "FDN Inject");
    knob (air_,       IDs::airAbsorption, "Air", 4);

    auto mat = [this] (juce::ComboBox& b, juce::Label& lab, const char* id,
                       const juce::String& name,
                       std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& at)
    {
        lab.setText (name, juce::dontSendNotification);
        lab.setJustificationType (juce::Justification::centredLeft);
        lab.setLookAndFeel (&look_);
        b.setLookAndFeel (&look_);
        b.setJustificationType (juce::Justification::centredLeft);
        b.clear (juce::dontSendNotification);
        for (int i = 0; i < fr::kNumFaceMaterials; ++i)
            b.addItem (fr::kFaceMaterialLabels[i], i + 1);
        addAndMakeVisible (lab);
        addAndMakeVisible (b);
        at = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            proc_.apvts, id, b);
    };
    mat (matL_,  matLLab_,  IDs::matL,     "Mat L",     matLAt_);
    mat (matR_,  matRLab_,  IDs::matR,     "Mat R",     matRAt_);
    mat (matF_,  matFLab_,  IDs::matF,     "Mat F",     matFAt_);
    mat (matB_,  matBLab_,  IDs::matB,     "Mat B",     matBAt_);
    mat (matFl_, matFlLab_, IDs::matFloor, "Mat Floor", matFlAt_);
    mat (matC_,  matCLab_,  IDs::matCeil,  "Mat Ceil", matCAt_);

    wallL_.slider.setTooltip ("Face trim. Effective β = Wall Beta × (this / 0.98).");
    wallR_.slider.setTooltip ("Face trim. Effective β = Wall Beta × (this / 0.98).");
    wallF_.slider.setTooltip ("Face trim. Effective β = Wall Beta × (this / 0.98).");
    wallB_.slider.setTooltip ("Face trim. Effective β = Wall Beta × (this / 0.98).");
    wallFl_.slider.setTooltip ("Face trim. Effective β = Wall Beta × (this / 0.98).");
    wallC_.slider.setTooltip ("Face trim. Effective β = Wall Beta × (this / 0.98).");
    t60Lo_.slider.setTooltip ("Multiplies late body T60. 1 = RT60. Not a compressed trim.");
    t60Hi_.slider.setTooltip ("Multiplies the late air-band T60, then HF Damping. 1 = follows RT60 before damping.");
    fdnInject_.slider.setTooltip ("Scales the 0.16 early→FDN feed. 1 = documented inject.");
    air_.slider.setTooltip ("Per-path air absorption on early reflections. 0 bypasses the one-poles.");
    binaural_.setTooltip ("Helper decode. Default OFF. Does not write the main bus.");
    applyAdvancedVisibility();
}

void FullReflectionReverbEditor::timerCallback()
{
    meterIn_ = proc_.peakIn();
    meterOut_ = proc_.peakOut();
    meterEr_ = proc_.peakEr();
    meterLate_ = proc_.peakLate();
    repaint();
}

void FullReflectionReverbEditor::paintMeter (juce::Graphics& g, juce::Rectangle<int> r,
                                             const juce::String& name, float peak) const
{
    auto label = r.removeFromTop (14);
    g.setColour (kGold);
    g.setFont (uiFont (10.0f, true));
    g.drawFittedText (name, label, juce::Justification::centredLeft, 1);

    g.setColour (juce::Colour (0xff0c1016));
    g.fillRoundedRectangle (r.toFloat(), 2.0f);
    g.setColour (kLine);
    g.drawRoundedRectangle (r.toFloat(), 2.0f, 1.0f);
    for (int i = 1; i < 4; ++i)
    {
        const int x = r.getX() + (r.getWidth() * i) / 4;
        g.setColour (kLine.withMultipliedAlpha (0.8f));
        g.drawVerticalLine (x, (float) r.getY() + 2.0f, (float) r.getBottom() - 2.0f);
    }

    const float db = juce::Decibels::gainToDecibels (std::max (peak, 1.0e-6f), -60.0f);
    const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    auto fill = r.toFloat().reduced (1.0f, 1.0f);
    fill = fill.withWidth (fill.getWidth() * norm);
    g.setColour (norm > 0.92f ? juce::Colour (0xffc45a4a) : kTeal);
    g.fillRect (fill);
}

void FullReflectionReverbEditor::showTab (int index)
{
    tab_ = juce::jlimit (0, 4, index);
    if (! fr::kListeningDebugUi)
        return;

    auto visKnob = [] (Knob& k, bool on)
    {
        k.slider.setVisible (on);
        k.title.setVisible (on);
    };
    const bool master = tab_ == 0;
    const bool character = tab_ == 1;
    const bool low = tab_ == 2;
    const bool advanced = tab_ == 3;
    const bool reflections = tab_ == 4;

    visKnob (preDelay_, master);
    visKnob (hfDamp_, master);
    visKnob (outGain_, master);
    visKnob (modulation_, master);
    visKnob (lateWidth_, master);
    shapeLab_.setVisible (master);
    shapeBox_.setVisible (master);
    sizeLab_.setVisible (master);
    sizeBox_.setVisible (master);
    ceilLab_.setVisible (master);
    ceilBox_.setVisible (master);
    sizeHint_.setVisible (master);

    visKnob (order_, character);
    visKnob (beta_, character);
    visKnob (focus_, character);
    visKnob (aim_, character);
    randomize_.setVisible (character);

    visKnob (t60Lo_, low);
    visKnob (t60Hi_, low);
    visKnob (air_, low);

    visKnob (wallL_, advanced);
    visKnob (wallR_, advanced);
    visKnob (wallF_, advanced);
    visKnob (wallB_, advanced);
    visKnob (wallFl_, advanced);
    visKnob (wallC_, advanced);
    visKnob (fdnInject_, advanced);
    matL_.setVisible (advanced);
    matR_.setVisible (advanced);
    matF_.setVisible (advanced);
    matB_.setVisible (advanced);
    matFl_.setVisible (advanced);
    matC_.setVisible (advanced);
    matLLab_.setVisible (advanced);
    matRLab_.setVisible (advanced);
    matFLab_.setVisible (advanced);
    matBLab_.setVisible (advanced);
    matFlLab_.setVisible (advanced);
    matCLab_.setVisible (advanced);
    binaural_.setVisible (advanced);

    visKnob (roomW_, reflections);
    visKnob (roomD_, reflections);
    visKnob (roomH_, reflections);
    visKnob (srcX_, reflections);
    visKnob (srcY_, reflections);
    visKnob (srcZKnob_, reflections);
    visKnob (lisX_, reflections);
    visKnob (lisY_, reflections);
    visKnob (lisZKnob_, reflections);

    for (int i = 0; i < 5; ++i)
        tabs_[i].setToggleState (i == tab_, juce::dontSendNotification);
    resized();
}

void FullReflectionReverbEditor::applyAdvancedVisibility()
{
    const bool ship = fr::kListeningDebugUi;
    if (ship)
    {
        advanced_.setVisible (false);
        setSize (1200, 800);
        showTab (tab_);
        return;
    }
    advanced_.setVisible (true);
    const bool open = advanced_.getToggleState();
    juce::Component* extra[] = {
        &wallL_.slider, &wallL_.title, &wallR_.slider, &wallR_.title,
        &wallF_.slider, &wallF_.title, &wallB_.slider, &wallB_.title,
        &wallFl_.slider, &wallFl_.title, &wallC_.slider, &wallC_.title,
        &t60Lo_.slider, &t60Lo_.title, &t60Hi_.slider, &t60Hi_.title,
        &fdnInject_.slider, &fdnInject_.title, &air_.slider, &air_.title,
        &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_,
        &matLLab_, &matRLab_, &matFLab_, &matBLab_, &matFlLab_, &matCLab_,
        &binaural_
    };
    for (auto* c : extra)
        c->setVisible (open);
    setSize (1100, open ? 980 : 668);
}

void FullReflectionReverbEditor::layoutAdvanced()
{
    if (! advanced_.isVisible())
        return;
    advanced_.setBounds (getWidth() - 360, 10, 228, 28);
    if (! advanced_.getToggleState())
        return;

    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        auto t = cell.removeFromTop (16);
        k.title.setBounds (t);
        k.slider.setBounds (cell.reduced (2, 0));
    };

    const int x = 20;
    const int cellW = 174;
    const int gap = 6;
    const int knobH = 108;
    int y = 672;
    Knob* betas[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
    for (int i = 0; i < 6; ++i)
        place (*betas[i], { x + i * (cellW + gap), y, cellW, knobH });

    y += knobH + 6;
    juce::Label* labs[] = { &matLLab_, &matRLab_, &matFLab_, &matBLab_, &matFlLab_, &matCLab_ };
    juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
    for (int i = 0; i < 6; ++i)
    {
        const int cx = x + i * (cellW + gap);
        labs[i]->setBounds (cx, y, 64, 22);
        mats[i]->setBounds (cx + 64, y, cellW - 64, 22);
    }

    y += 32;
    Knob* extras[] = { &t60Lo_, &t60Hi_, &fdnInject_, &air_ };
    for (int i = 0; i < 4; ++i)
        place (*extras[i], { x + i * (cellW + gap), y, cellW, knobH });
    binaural_.setBounds (x + 4 * (cellW + gap), y + 36, 200, 28);
}

void FullReflectionReverbEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    auto header = getLocalBounds().removeFromTop (48);
    g.setColour (kPanel);
    g.fillRect (header);
    g.setColour (kGold.withMultipliedAlpha (0.70f));
    g.fillRect (0, 48, getWidth(), 1);

    g.setColour (kText);
    g.setFont (uiFont (18.0f, true));
    g.drawFittedText ("FULL REFLECTION REVERB",
                      { 18, 8, 460, 22 }, juce::Justification::centredLeft, 1);
    g.setColour (kMuted);
    g.setFont (uiFont (11.0f));
    g.drawFittedText ("ISM early  ·  FDN late",
                      { 18, 28, 320, 14 }, juce::Justification::centredLeft, 1);

#if FRR_LISTENING_DEBUG_UI
    paintRegion (g, { 16, 54, getWidth() - 32, 52 }, "SAMPLE PEAK  ·  NOT LOUDNESS");
    const int mw = 270, mx = 32, my = 74, mg = 16;
    paintMeter (g, { mx + 0 * (mw + mg), my, mw, 26 }, "IN PEAK", meterIn_);
    paintMeter (g, { mx + 1 * (mw + mg), my, mw, 26 }, "OUT PEAK", meterOut_);
    paintMeter (g, { mx + 2 * (mw + mg), my, mw, 26 }, "ER PEAK", meterEr_);
    paintMeter (g, { mx + 3 * (mw + mg), my, mw, 26 }, "LATE PEAK", meterLate_);
    paintRegion (g, { 16, 114, getWidth() - 32, 220 }, "RT60   ·   EARLY / LATE   ·   SCATTER   ·   DRY / WET");
    const char* body = "MASTER";
    if (tab_ == 1) body = "CHARACTER";
    else if (tab_ == 2) body = "LOW  ·  T60 BANDS";
    else if (tab_ == 3) body = "ADVANCED  ·  MATERIALS";
    else if (tab_ == 4) body = "REFLECTIONS  ·  ROOM";
    paintRegion (g, { 16, 370, getWidth() - 32, getHeight() - 386 }, body);
#else
    paintRegion (g, { 16,  56, 176, 400 }, "EARLY");
    g.setColour (kMuted);
    g.setFont (uiFont (10.0f));
    g.drawFittedText ("H  ↔  Elevation",
                      { 26, 402, 156, 16 }, juce::Justification::centred, 1);
    paintRegion (g, { 924, 56, 160, 400 }, "LATE");
    paintRegion (g, { 16, 468, 1068, 168 }, "MIX");
    if (advanced_.isVisible() && advanced_.getToggleState())
        paintRegion (g, { 16, 660, 1068, 304 }, "ADVANCED / MATERIALS");
#endif
}

void FullReflectionReverbEditor::resized()
{
    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        auto t = cell.removeFromTop (18);
        k.title.setBounds (t);
        k.slider.setBounds (cell.reduced (2, 0));
    };

    bypass_.setBounds (getWidth() - 116, 10, 100, 28);

    place (order_,  { 30,  86, 148, 100 });
    place (beta_,   { 30, 186, 148, 100 });
#if FRR_LISTENING_DEBUG_UI
    randomize_.setBounds (30, 300, 148, 28);
#else
    randomize_.setBounds (30, 394, 148, 28);
#endif

#if FRR_LISTENING_DEBUG_UI
    layoutListening();
#else
    place (roomH_, { 30, 286, 148, 100 });
    planPanel_.setBounds (200, 56, 716, 400);
    srcZ_.title.setBounds  (32, 500, 52, 18);
    srcZ_.slider.setBounds (86, 498, 200, 22);
    lisZ_.title.setBounds  (32, 528, 52, 18);
    lisZ_.slider.setBounds (86, 526, 200, 22);

    place (preDelay_, { 934, 86,  140, 100 });
    place (hfDamp_,   { 934, 186, 140, 100 });
    place (outGain_,  { 934, 286, 140, 100 });
    place (dryWet_,     { 300, 496, 128, 128 });
    place (rt60_,       { 438, 496, 128, 128 });
    place (mix_,        { 576, 496, 128, 128 });
    place (lateWidth_,  { 714, 496, 128, 128 });
    place (modulation_, { 852, 496, 128, 128 });
#endif
    layoutAdvanced();
}

void FullReflectionReverbEditor::layoutListening()
{
    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        auto t = cell.removeFromTop (18);
        k.title.setBounds (t);
        k.slider.setBounds (cell.reduced (4, 0));
    };

    auto legend = [] (Knob& k, juce::Colour c)
    {
        k.title.setFont (uiFont (14.0f, true));
        k.title.setColour (juce::Label::textColourId, c);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 88, 18);
    };
    legend (rt60_, kGold);
    legend (dryWet_, kGold);
    legend (mix_, kTeal);
    legend (scatter_, kTeal);

    const int heroY = 136;
    const int heroH = 186;
    const int heroW = 270;
    const int heroX = 36;
    const int heroG = 16;
    place (rt60_,    { heroX + 0 * (heroW + heroG), heroY, heroW, heroH });
    place (mix_,     { heroX + 1 * (heroW + heroG), heroY, heroW, heroH });
    place (scatter_, { heroX + 2 * (heroW + heroG), heroY, heroW, heroH });
    place (dryWet_,  { heroX + 3 * (heroW + heroG), heroY, heroW, heroH });

    const int tabY = 338;
    const int tabW = 150;
    for (int i = 0; i < 5; ++i)
        tabs_[i].setBounds (20 + i * (tabW + 6), tabY, tabW, 28);

    const int bodyY = 398;
    const int cellW = 180;
    const int cellH = 150;
    const int gap = 12;
    const int x0 = 36;

    if (tab_ == 0)
    {
        place (preDelay_,   { x0 + 0 * (cellW + gap), bodyY, cellW, cellH });
        place (hfDamp_,     { x0 + 1 * (cellW + gap), bodyY, cellW, cellH });
        place (outGain_,    { x0 + 2 * (cellW + gap), bodyY, cellW, cellH });
        place (modulation_, { x0 + 3 * (cellW + gap), bodyY, cellW, cellH });
        place (lateWidth_,  { x0 + 4 * (cellW + gap), bodyY, cellW, cellH });
        const int row = bodyY + cellH + 16;
        shapeLab_.setBounds (x0, row, 52, 22);
        shapeBox_.setBounds (x0 + 54, row, 160, 22);
        sizeLab_.setBounds (x0 + 230, row, 40, 22);
        sizeBox_.setBounds (x0 + 272, row, 200, 22);
        ceilLab_.setBounds (x0 + 490, row, 64, 22);
        ceilBox_.setBounds (x0 + 556, row, 180, 22);
        sizeHint_.setBounds (x0, row + 32, 760, 20);
    }
    else if (tab_ == 1)
    {
        place (order_, { x0 + 0 * (cellW + gap), bodyY, cellW, cellH });
        place (beta_,  { x0 + 1 * (cellW + gap), bodyY, cellW, cellH });
        place (focus_, { x0 + 2 * (cellW + gap), bodyY, cellW, cellH });
        place (aim_,   { x0 + 3 * (cellW + gap), bodyY, cellW, cellH });
        randomize_.setBounds (x0, bodyY + cellH + 16, 200, 28);
    }
    else if (tab_ == 2)
    {
        place (t60Lo_, { x0 + 0 * (cellW + gap), bodyY, cellW, cellH });
        place (t60Hi_, { x0 + 1 * (cellW + gap), bodyY, cellW, cellH });
        place (air_,   { x0 + 2 * (cellW + gap), bodyY, cellW, cellH });
    }
    else if (tab_ == 3)
    {
        const int bW = 150;
        Knob* betas[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
        for (int i = 0; i < 6; ++i)
            place (*betas[i], { x0 + i * (bW + 8), bodyY, bW, 130 });
        const int row = bodyY + 140;
        juce::Label* labs[] = { &matLLab_, &matRLab_, &matFLab_, &matBLab_, &matFlLab_, &matCLab_ };
        juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
        for (int i = 0; i < 6; ++i)
        {
            const int cx = x0 + i * (bW + 8);
            labs[i]->setBounds (cx, row, bW, 16);
            mats[i]->setBounds (cx, row + 18, bW, 22);
        }
        place (fdnInject_, { x0, row + 52, 180, 130 });
        binaural_.setBounds (x0 + 200, row + 90, 220, 28);
    }
    else
    {
        place (roomW_,    { x0 + 0 * (cellW + gap), bodyY, cellW, cellH });
        place (roomD_,    { x0 + 1 * (cellW + gap), bodyY, cellW, cellH });
        place (roomH_,    { x0 + 2 * (cellW + gap), bodyY, cellW, cellH });
        place (srcX_,     { x0 + 0 * (cellW + gap), bodyY + cellH + 8, cellW, cellH });
        place (srcY_,     { x0 + 1 * (cellW + gap), bodyY + cellH + 8, cellW, cellH });
        place (srcZKnob_, { x0 + 2 * (cellW + gap), bodyY + cellH + 8, cellW, cellH });
        place (lisX_,     { x0 + 3 * (cellW + gap), bodyY, cellW, cellH });
        place (lisY_,     { x0 + 4 * (cellW + gap), bodyY, cellW, cellH });
        place (lisZKnob_, { x0 + 3 * (cellW + gap), bodyY + cellH + 8, cellW, cellH });
    }
}

FullReflectionReverbEditor::~FullReflectionReverbEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}
