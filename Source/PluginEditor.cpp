#include "PluginEditor.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanLook.h"
#include "RoomSizePresets.h"
#include "UiMode.h"

namespace
{
    const juce::Colour kBg      { 0xff121820 };
    const juce::Colour kPanel   { 0xff1c222a };
    const juce::Colour kPanel2  { 0xff242a32 };
    const juce::Colour kGold    { 0xffc8a874 };
    const juce::Colour kTeal    { 0xff78a8a4 };
    const juce::Colour kText    { 0xffecf0f2 };
    const juce::Colour kMuted   { 0xff8c949c };
    const juce::Colour kHair    { 0xff464e56 };
    const juce::Colour kLine    { 0xff2a323c };

    // HD Cart console, scaled to four always-visible heroes.
    // Left column: RT60 over Early/Late. Right: Dry/Wet over Scatter.
    // Centre: vertical peak bridge, then the five tabs.
    constexpr int kEditorW   = 1180;
    constexpr int kEditorH   = 740;
    constexpr int kHeaderH   = 48;
    constexpr int kMargin    = 12;
    constexpr int kSideW     = 214;
    constexpr int kTopY      = 58;
    constexpr int kTopH      = 292;
    constexpr int kLowerY    = 360;
    constexpr int kCenterX   = kMargin + kSideW + 8;
    constexpr int kRightX    = kEditorW - kMargin - kSideW;
    constexpr int kCenterW   = kRightX - 8 - kCenterX;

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
    const bool earlyLate = id == "earlyLateMix";
    const bool late = id == "dryWet"
                      || id == "scatter"
                      || id.containsIgnoreCase ("t60")
                      || id.containsIgnoreCase ("hfDamp")
                      || id.containsIgnoreCase ("preDelay")
                      || id.containsIgnoreCase ("outputGain")
                      || id.containsIgnoreCase ("modulation")
                      || id.containsIgnoreCase ("lateWidth")
                      || id.containsIgnoreCase ("fdnInject");
    const auto accent = (id == "rt60") ? kGold : (late || earlyLate ? kTeal : kGold);

    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = a0 + sliderPos * (a1 - a0);
    const bool hero = radius >= 68.0f;
    const bool primary = radius >= 46.0f;
    const float arcR = radius - (hero ? 14.0f : (primary ? 11.0f : 8.0f));
    const float stroke = hero ? 3.3f : (primary ? 2.3f : 1.7f);

    g.setColour (juce::Colour (0xff0c1016));
    g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
    g.setColour (accent.withMultipliedAlpha (hero ? 0.85f : 0.45f));
    g.drawEllipse (c.x - radius + 1.0f, c.y - radius + 1.0f,
                   radius * 2.0f - 2.0f, radius * 2.0f - 2.0f, hero ? 1.6f : 1.0f);

    const int ticks = hero ? 13 : (primary ? 9 : 7);
    for (int i = 0; i < ticks; ++i)
    {
        const float t = (float) i / (float) (ticks - 1);
        const float a = a0 + t * (a1 - a0);
        const bool end = i == 0 || i + 1 == ticks;
        const bool major = end || (hero && i % 3 == 0);
        juce::Path tick;
        const float inner = radius - (hero ? 10.0f : 7.0f);
        const float len = major ? (hero ? 7.0f : 5.0f) : (hero ? 3.5f : 2.6f);
        tick.addRectangle (-0.55f, -inner, 1.1f, len);
        g.setColour (major ? kText.withMultipliedAlpha (0.92f) : kMuted);
        g.fillPath (tick, juce::AffineTransform::rotation (a).translated (c.x, c.y));
    }

    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (kLine);
    g.strokePath (track, juce::PathStrokeType (stroke * 0.45f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    if (angle > a0 + 0.001f)
    {
        const juce::PathStrokeType strokeType (stroke, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded);
        if (earlyLate)
        {
            const int steps = 18;
            const float span = angle - a0;
            const float travel = juce::jmax (0.001f, a1 - a0);
            for (int i = 0; i < steps; ++i)
            {
                const float u0 = (float) i / (float) steps;
                const float u1 = (float) (i + 1) / (float) steps;
                juce::Path seg;
                seg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0 + span * u0, a0 + span * u1, true);
                const float along = juce::jlimit (0.0f, 1.0f, ((a0 + span * (u0 + u1) * 0.5f) - a0) / travel);
                g.setColour (kGold.interpolatedWith (kTeal, along));
                g.strokePath (seg, strokeType);
            }
        }
        else
        {
            juce::Path val;
            val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, angle, true);
            g.setColour (accent);
            g.strokePath (val, strokeType);
        }
    }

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
    const auto id = s.getName();
    const bool heroReadout = id == "rt60" || id == "dryWet" || id == "earlyLateMix" || id == "scatter";
    box->setFont (uiFont (heroReadout ? 15.0f : 11.0f));
    box->setColour (juce::Label::textColourId, kText);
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
    setSize (kEditorW, kEditorH);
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
    add (roomW_,    IDs::roomWidth,    "Width", 2);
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
    add (outGain_,  IDs::outputGain,   "Output", 1);
    add (dryWet_,      IDs::dryWet,       "Dry/Wet", 2);
    add (rt60_,        IDs::rt60,         "RT60", 2);
    add (mix_,         IDs::earlyLateMix, "Early/Late", 2);
    add (lateWidth_,   IDs::lateWidth,    "Stereo Width", 2);
    add (modulation_,  IDs::modulation,   "Modulation", 2);

    order_.slider.setTooltip ("ISM image order (2–5). Shoe-box early field.");
    beta_.slider.setTooltip ("Global wall reflection — scales all six face trims.");
    scatter_.slider.setTooltip ("Power-complementary scatter s(f): ER keeps (1-s), the FDN takes s. 0 = old specular peaks. Not Randomize ISM.");
    focus_.slider.setTooltip ("ER-only concave focus (dome > barrel). Never enters the FDN.");
    aim_.slider.setTooltip ("Ceiling Aim: lateral ↔ overhead. ER only.");
    rt60_.slider.setTooltip ("Late T60 of the body band. HF Damping and T60 High shorten only the air band. Size does not write this knob.");
    mix_.slider.setTooltip ("0 = early reflections, 1 = FDN tail.");
    roomW_.slider.setTooltip ("Room width in metres.");
    lateWidth_.slider.setTooltip ("Stereo width of the late field (Side, speaker bed, HOA Y). Not room width in metres.");
    hfDamp_.slider.setTooltip ("Shortens the late air band (above ~4 kHz). 0 = air follows RT60.");
    preDelay_.slider.setTooltip ("Wet pre-delay, added before the early/late handoff.");
    dryWet_.slider.setTooltip ("Dry/wet mix. Rotary — not a fader.");
    dryWet_.slider.textFromValueFunction = [] (double v)
    {
        return juce::String (juce::roundToInt (v * 100.0)) + " %";
    };
    dryWet_.slider.valueFromTextFunction = [] (const juce::String& text)
    {
        const double n = text.trim().upToFirstOccurrenceOf ("%", false, false).trim().getDoubleValue();
        return n > 1.0 ? n / 100.0 : n;
    };
    rt60_.slider.textFromValueFunction = [] (double v)
    {
        return juce::String (v, 2) + " s";
    };
    rt60_.slider.valueFromTextFunction = [] (const juce::String& text)
    {
        return text.trim().upToFirstOccurrenceOf ("s", false, false).trim().getDoubleValue();
    };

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
        tabs_[i].setColour (juce::TextButton::buttonColourId, kPanel);
        tabs_[i].setColour (juce::TextButton::buttonOnColourId, kGold.withMultipliedAlpha (0.22f));
        tabs_[i].setColour (juce::TextButton::textColourOffId, kMuted);
        tabs_[i].setColour (juce::TextButton::textColourOnId, kText);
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
    knob (wallL_,  IDs::wallBetaL,     "Left", 3);
    knob (wallR_,  IDs::wallBetaR,     "Right", 3);
    knob (wallF_,  IDs::wallBetaF,     "Front", 3);
    knob (wallB_,  IDs::wallBetaB,     "Back", 3);
    knob (wallFl_, IDs::wallBetaFloor, "Floor", 3);
    knob (wallC_,  IDs::wallBetaCeil,  "Ceiling", 3);
    knob (t60Lo_,     IDs::t60Lo,         "T60 Low");
    knob (t60Hi_,     IDs::t60Hi,         "T60 High");
    knob (fdnInject_, IDs::fdnInject,     "FDN Inject");
    knob (air_,       IDs::airAbsorption, "Air Absorption", 4);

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
    mat (matL_,  matLLab_,  IDs::matL,     "Left",     matLAt_);
    mat (matR_,  matRLab_,  IDs::matR,     "Right",    matRAt_);
    mat (matF_,  matFLab_,  IDs::matF,     "Front",    matFAt_);
    mat (matB_,  matBLab_,  IDs::matB,     "Back",     matBAt_);
    mat (matFl_, matFlLab_, IDs::matFloor, "Floor",    matFlAt_);
    mat (matC_,  matCLab_,  IDs::matCeil,  "Ceiling",  matCAt_);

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
                                             const juce::String& name, float peak,
                                             juce::Colour fill) const
{
    auto label = r.removeFromTop (18);
    g.setColour (kMuted);
    g.setFont (uiFont (12.0f, true));
    g.drawFittedText (name, label, juce::Justification::centred, 1);

    auto bar = r.withSizeKeepingCentre (28, r.getHeight()).reduced (0, 2);
    g.setColour (juce::Colour (0xff0c1016));
    g.fillRect (bar);
    g.setColour (kHair);
    g.drawRect (bar, 1);
    for (int i = 1; i < 4; ++i)
    {
        const int y = bar.getY() + (bar.getHeight() * i) / 4;
        g.setColour (kHair.withMultipliedAlpha (0.7f));
        g.drawHorizontalLine (y, (float) bar.getX() + 2.0f, (float) bar.getRight() - 2.0f);
    }

    const float db = juce::Decibels::gainToDecibels (std::max (peak, 1.0e-6f), -60.0f);
    const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    auto lit = bar.toFloat().reduced (2.0f, 2.0f);
    const float h = lit.getHeight() * norm;
    lit = lit.withTop (lit.getBottom() - h);
    if (h > 0.5f)
    {
        g.setColour (norm > 0.92f ? juce::Colour (0xffc45a4a) : fill);
        g.fillRect (lit);
        g.setColour (kText.withMultipliedAlpha (0.9f));
        g.fillRect (lit.getX(), lit.getY(), lit.getWidth(), 1.5f);
    }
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

    // Heroes stay up on every page: RT60, Dry/Wet, Early/Late, Scatter.
    visKnob (rt60_, true);
    visKnob (dryWet_, true);
    visKnob (mix_, true);
    visKnob (scatter_, true);

    visKnob (preDelay_, master);
    visKnob (hfDamp_, master);
    visKnob (outGain_, master);
    visKnob (modulation_, master);
    visKnob (lateWidth_, master);

    visKnob (roomW_, character);
    visKnob (roomH_, character);
    visKnob (focus_, character);
    visKnob (aim_, character);
    shapeLab_.setVisible (character);
    shapeBox_.setVisible (character);
    sizeLab_.setVisible (character);
    sizeBox_.setVisible (character);
    ceilLab_.setVisible (character);
    ceilBox_.setVisible (character);
    sizeHint_.setVisible (character);

    visKnob (t60Lo_, low);
    visKnob (t60Hi_, low);

    visKnob (order_, advanced);
    visKnob (roomD_, advanced);
    visKnob (fdnInject_, advanced);
    visKnob (srcX_, advanced);
    visKnob (srcY_, advanced);
    visKnob (srcZKnob_, advanced);
    visKnob (lisX_, advanced);
    visKnob (lisY_, advanced);
    visKnob (lisZKnob_, advanced);
    randomize_.setVisible (advanced);
    binaural_.setVisible (advanced);

    visKnob (beta_, reflections);
    visKnob (air_, reflections);
    visKnob (wallL_, reflections);
    visKnob (wallR_, reflections);
    visKnob (wallF_, reflections);
    visKnob (wallB_, reflections);
    visKnob (wallFl_, reflections);
    visKnob (wallC_, reflections);
    matL_.setVisible (reflections);
    matR_.setVisible (reflections);
    matF_.setVisible (reflections);
    matB_.setVisible (reflections);
    matFl_.setVisible (reflections);
    matC_.setVisible (reflections);
    matLLab_.setVisible (reflections);
    matRLab_.setVisible (reflections);
    matFLab_.setVisible (reflections);
    matBLab_.setVisible (reflections);
    matFlLab_.setVisible (reflections);
    matCLab_.setVisible (reflections);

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
        setSize (kEditorW, kEditorH);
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

    g.setColour (kGold.withMultipliedAlpha (0.55f));
    g.drawRect (0, 0, getWidth(), getHeight(), 1);

    g.setColour (kText);
    g.setFont (uiFont (18.0f, true));
    g.drawFittedText ("Full Reflection Reverb",
                      { 18, 6, 460, 22 }, juce::Justification::centredLeft, 1);
    g.setColour (kGold);
    g.setFont (uiFont (11.0f));
    g.drawFittedText ("ISM Early  ·  Jot FDN Late",
                      { 18, 28, 360, 14 }, juce::Justification::centredLeft, 1);

#if FRR_LISTENING_DEBUG_UI
    auto panel = [] (juce::Graphics& gr, juce::Rectangle<int> r)
    {
        gr.setColour (kPanel);
        gr.fillRect (r);
        gr.setColour (kHair);
        gr.drawRect (r, 1);
        gr.setColour (juce::Colours::white.withAlpha (0.04f));
        gr.drawHorizontalLine (r.getY() + 1, (float) r.getX() + 1.0f, (float) r.getRight() - 1.0f);
    };

    const int sideH = kEditorH - kTopY - kMargin;
    panel (g, { kMargin, kTopY, kSideW, sideH });
    panel (g, { kRightX, kTopY, kSideW, sideH });
    panel (g, { kCenterX, kTopY, kCenterW, kTopH });
    panel (g, { kCenterX, kLowerY, kCenterW, kEditorH - kLowerY - kMargin });

    g.setColour (kGold);
    g.setFont (uiFont (11.0f, true));
    g.drawFittedText ("METERS", { kCenterX + 14, kTopY + 8, 120, 16 },
                      juce::Justification::centredLeft, 1);
    g.setColour (kMuted);
    g.setFont (uiFont (10.0f));
    g.drawFittedText ("sample peak",
                      { kCenterX, kTopY + kTopH - 18, kCenterW, 14 },
                      juce::Justification::centred, 1);

    auto bridge = juce::Rectangle<int> (kCenterX + 24, kTopY + 28, kCenterW - 48, kTopH - 52);
    const int colW = bridge.getWidth() / 4;
    const juce::Colour inFill = kGold.interpolatedWith (kMuted, 0.28f);
    paintMeter (g, bridge.removeFromLeft (colW), "In", meterIn_, inFill);
    paintMeter (g, bridge.removeFromLeft (colW), "Out", meterOut_, kTeal);
    paintMeter (g, bridge.removeFromLeft (colW), "ER", meterEr_, kGold);
    paintMeter (g, bridge, "Late", meterLate_, kTeal);

    const char* note = "Stereo Width is the late Side. There is no separate late level.";
    if (tab_ == 1) note = "Width and Height are metres. Size does not write RT60.";
    else if (tab_ == 2) note = "T60 Low multiplies the body. T60 High multiplies the air band.";
    else if (tab_ == 3) note = "ISM order, depth, and source / listener position.";
    else if (tab_ == 4) note = "Wall beta, six faces, and early air absorption.";
    g.setColour (kMuted);
    g.setFont (uiFont (11.0f));
    g.drawFittedText (note, { kCenterX + 12, kLowerY + 32, kCenterW - 24, 16 },
                      juce::Justification::centredLeft, 1);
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
        auto t = cell.removeFromTop (16);
        k.title.setFont (uiFont (12.0f, true));
        k.title.setColour (juce::Label::textColourId, kText);
        k.title.setBounds (t);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 16);
        k.slider.setBounds (cell.reduced (2, 0));
    };

    auto placeHero = [] (Knob& k, juce::Rectangle<int> cell, int dialH, float titlePx, juce::Colour legend)
    {
        const int titleH = (int) titlePx + 6;
        auto knob = juce::Rectangle<int> (cell.getX(), cell.getY() + 6, cell.getWidth(),
                                          juce::jmin (dialH, cell.getHeight() - 8));
        auto title = knob.removeFromBottom (titleH);
        k.title.setFont (uiFont (titlePx, true));
        k.title.setColour (juce::Label::textColourId, legend);
        k.title.setBounds (title);
        const int boxH = titlePx >= 15.0f ? 22 : 18;
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, titlePx >= 15.0f ? 120 : 96, boxH);
        k.slider.setBounds (knob.reduced (titlePx >= 15.0f ? 8 : 20, 0));
    };

    placeHero (rt60_,    { kMargin, kTopY, kSideW, kTopH }, kTopH - 8, 16.0f, kGold);
    placeHero (dryWet_,  { kRightX, kTopY, kSideW, kTopH }, kTopH - 8, 16.0f, kTeal);
    const int lowerH = kEditorH - kLowerY - kMargin;
    placeHero (mix_,     { kMargin, kLowerY, kSideW, lowerH }, 214, 13.0f, kText);
    placeHero (scatter_, { kRightX, kLowerY, kSideW, lowerH }, 214, 13.0f, kTeal);

    const int tabGap = 6;
    const int tabW = (kCenterW - 4 * tabGap) / 5;
    for (int i = 0; i < 5; ++i)
        tabs_[i].setBounds (kCenterX + i * (tabW + tabGap), kLowerY + 4, tabW, 26);

    const int bodyY = kLowerY + 54;
    const int bodyBottom = kEditorH - kMargin - 8;

    if (tab_ == 0)
    {
        const int gap = 10;
        const int n = 5;
        const int cellW = (kCenterW - (n - 1) * gap) / n;
        const int cellH = juce::jmin (176, bodyBottom - bodyY);
        place (preDelay_,   { kCenterX + 0 * (cellW + gap), bodyY, cellW, cellH });
        place (hfDamp_,     { kCenterX + 1 * (cellW + gap), bodyY, cellW, cellH });
        place (outGain_,    { kCenterX + 2 * (cellW + gap), bodyY, cellW, cellH });
        place (modulation_, { kCenterX + 3 * (cellW + gap), bodyY, cellW, cellH });
        place (lateWidth_,  { kCenterX + 4 * (cellW + gap), bodyY, cellW, cellH });
    }
    else if (tab_ == 1)
    {
        const int gap = 12;
        const int n = 4;
        const int cellW = (kCenterW - (n - 1) * gap) / n;
        const int cellH = 168;
        place (roomW_, { kCenterX + 0 * (cellW + gap), bodyY, cellW, cellH });
        place (roomH_, { kCenterX + 1 * (cellW + gap), bodyY, cellW, cellH });
        place (focus_, { kCenterX + 2 * (cellW + gap), bodyY, cellW, cellH });
        place (aim_,   { kCenterX + 3 * (cellW + gap), bodyY, cellW, cellH });
        const int row = bodyY + cellH + 8;
        shapeLab_.setBounds (kCenterX, row, 52, 22);
        shapeBox_.setBounds (kCenterX + 52, row, 130, 22);
        sizeLab_.setBounds (kCenterX + 194, row, 40, 22);
        sizeBox_.setBounds (kCenterX + 234, row, 190, 22);
        ceilLab_.setBounds (kCenterX + 436, row, 64, 22);
        ceilBox_.setBounds (kCenterX + 500, row, juce::jmin (180, kCenterX + kCenterW - (kCenterX + 500) - 4), 22);
        sizeHint_.setBounds (kCenterX, row + 28, kCenterW, 18);
    }
    else if (tab_ == 2)
    {
        const int cellW = 176;
        const int cellH = 180;
        place (t60Lo_, { kCenterX, bodyY, cellW, cellH });
        place (t60Hi_, { kCenterX + cellW + 16, bodyY, cellW, cellH });
    }
    else if (tab_ == 3)
    {
        const int gap = 8;
        const int topW = 148;
        const int topH = 132;
        place (order_,     { kCenterX + 0 * (topW + gap), bodyY, topW, topH });
        place (roomD_,     { kCenterX + 1 * (topW + gap), bodyY, topW, topH });
        place (fdnInject_, { kCenterX + 2 * (topW + gap), bodyY, topW, topH });
        randomize_.setBounds (kCenterX + 3 * (topW + gap), bodyY + 28, 168, 26);
        binaural_.setBounds (kCenterX + 3 * (topW + gap), bodyY + 62, 190, 26);

        const int row = bodyY + topH + 6;
        const int n = 6;
        const int cellW = (kCenterW - (n - 1) * gap) / n;
        const int cellH = juce::jmin (124, bodyBottom - row);
        Knob* xyz[] = { &srcX_, &srcY_, &srcZKnob_, &lisX_, &lisY_, &lisZKnob_ };
        for (int i = 0; i < 6; ++i)
            place (*xyz[i], { kCenterX + i * (cellW + gap), row, cellW, cellH });
    }
    else
    {
        const int gap = 8;
        const int topH = 124;
        place (beta_, { kCenterX, bodyY, 168, topH });
        place (air_,  { kCenterX + 180, bodyY, 188, topH });

        const int row = bodyY + topH + 4;
        const int n = 6;
        const int cellW = (kCenterW - (n - 1) * gap) / n;
        const int cellH = 108;
        Knob* faces[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
        for (int i = 0; i < 6; ++i)
            place (*faces[i], { kCenterX + i * (cellW + gap), row, cellW, cellH });

        const int matY = row + cellH + 2;
        juce::Label* labs[] = { &matLLab_, &matRLab_, &matFLab_, &matBLab_, &matFlLab_, &matCLab_ };
        juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
        for (int i = 0; i < 6; ++i)
        {
            const int cx = kCenterX + i * (cellW + gap);
            labs[i]->setBounds (cx, matY, cellW, 14);
            mats[i]->setBounds (cx, matY + 14, cellW, 20);
        }
    }
}

FullReflectionReverbEditor::~FullReflectionReverbEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}
