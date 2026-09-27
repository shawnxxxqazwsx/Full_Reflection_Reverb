#include "PlanEditor.h"
#include "Materials.h"

namespace
{
    const juce::Colour kBg      { 0xff121820 };
    const juce::Colour kPanel   { 0xff1c222a };
    const juce::Colour kPanel2  { 0xff242a32 };
    const juce::Colour kGold    { 0xffc8a874 };
    const juce::Colour kTeal    { 0xff78a8a4 };
    const juce::Colour kText    { 0xffecf0f2 };
    const juce::Colour kMuted   { 0xff8c949c };
    const juce::Colour kLine    { 0xff2a323c };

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

PlanEditor::Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, kBg);
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff12161d));
    setColour (juce::Slider::textBoxOutlineColourId, kLine);
    setColour (juce::Label::textColourId, kMuted);
    setColour (juce::ToggleButton::textColourId, kText);
    setColour (juce::ComboBox::backgroundColourId, kPanel2);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff5a6270));
    setColour (juce::ComboBox::arrowColourId, kGold);
    setColour (juce::PopupMenu::backgroundColourId, kPanel);
    setColour (juce::PopupMenu::textColourId, kText);
}

void PlanEditor::Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                         float sliderPos, float a0, float a1, juce::Slider& s)
{
    const auto id = s.getName();
    const bool late = id == "dryWet" || id == "earlyLateMix"
                      || id.containsIgnoreCase ("t60") || id.containsIgnoreCase ("hfDamp")
                      || id.containsIgnoreCase ("preDelay") || id.containsIgnoreCase ("outputGain")
                      || id.containsIgnoreCase ("modulation") || id.containsIgnoreCase ("lateWidth")
                      || id.containsIgnoreCase ("fdnInject");
    const auto accent = (id == "rt60") ? kGold : (late ? kTeal : kGold);

    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = a0 + sliderPos * (a1 - a0);
    const float arcR = radius - 8.0f;

    g.setColour (juce::Colour (0xff0c1016));
    g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
    g.setColour (accent.withMultipliedAlpha (0.45f));
    g.drawEllipse (c.x - radius + 1.0f, c.y - radius + 1.0f,
                   radius * 2.0f - 2.0f, radius * 2.0f - 2.0f, 1.0f);

    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (kLine);
    g.strokePath (track, juce::PathStrokeType (1.0f));

    juce::Path val;
    val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, angle, true);
    g.setColour (accent);
    g.strokePath (val, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    juce::Path pointer;
    pointer.addRoundedRectangle (-0.75f, -radius + 13.0f, 1.5f, radius * 0.40f, 0.6f);
    g.setColour (kText);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void PlanEditor::Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h,
                                         float pos, float, float, juce::Slider::SliderStyle,
                                         juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f, 6.0f);
    const auto accent = s.getName().containsIgnoreCase ("lisZ") ? kTeal : kGold;
    g.setColour (kPanel2);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (kLine);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    auto fill = r.withWidth (juce::jmax (2.0f, (pos - (float) x))).getIntersection (r);
    g.setColour (accent.withMultipliedAlpha (0.85f));
    g.fillRoundedRectangle (fill, 3.0f);
}

void PlanEditor::Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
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

juce::Font PlanEditor::Look::getLabelFont (juce::Label&)
{
    return uiFont (11.0f);
}

void PlanEditor::Knob::setup (FullReflectionReverbProcessor& proc, const juce::String& id,
                              const juce::String& name, Look& lf, int decimals)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
    slider.setNumDecimalPlacesToDisplay (decimals);
    slider.setName (id);
    slider.setLookAndFeel (&lf);
    title.setText (name, juce::dontSendNotification);
    title.setJustificationType (juce::Justification::centred);
    title.setFont (uiFont (11.0f, true));
    title.setColour (juce::Label::textColourId, kText);
    title.setLookAndFeel (&lf);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, slider);
}

void PlanEditor::Meter::setup (FullReflectionReverbProcessor& proc, const juce::String& id,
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

PlanEditor::PlanEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p), planPanel_ (p)
{
    setLookAndFeel (&look_);
    setResizable (false, false);

    auto add = [this] (Knob& k, const char* id, const juce::String& name, int decimals = 2)
    {
        k.setup (proc_, id, name, look_, decimals);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.title);
    };

    add (order_,      IDs::ismOrder,     "ISM Order", 0);
    add (beta_,       IDs::wallBeta,     "Wall Beta", 3);
    add (roomH_,      IDs::roomHeight,   "Height", 2);
    add (preDelay_,   IDs::preDelay,     "Pre-Delay", 1);
    add (hfDamp_,     IDs::hfDamping,    "HF Damping", 2);
    add (outGain_,    IDs::outputGain,   "Output", 1);
    add (dryWet_,     IDs::dryWet,       "Dry/Wet", 2);
    add (rt60_,       IDs::rt60,         "RT60", 2);
    add (mix_,        IDs::earlyLateMix, "Early/Late", 2);
    add (lateWidth_,  IDs::lateWidth,    "Stereo Width", 2);
    add (modulation_, IDs::modulation,   "Modulation", 2);
    roomH_.slider.setTooltip ("Room Height, linked to Elevation H.");
    rt60_.slider.setTooltip ("Late T60 of the body band. Size does not write this knob.");

    srcZ_.setup (proc_, IDs::srcZ, "Src Z", look_, 2);
    lisZ_.setup (proc_, IDs::lisZ, "Lis Z", look_, 2);
    addAndMakeVisible (srcZ_.slider);
    addAndMakeVisible (srcZ_.title);
    addAndMakeVisible (lisZ_.slider);
    addAndMakeVisible (lisZ_.title);

    addAndMakeVisible (planPanel_);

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

PlanEditor::~PlanEditor()
{
    setLookAndFeel (nullptr);
}

void PlanEditor::setupAdvanced()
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
    knob (wallL_,     IDs::wallBetaL,     "Left", 3);
    knob (wallR_,     IDs::wallBetaR,     "Right", 3);
    knob (wallF_,     IDs::wallBetaF,     "Front", 3);
    knob (wallB_,     IDs::wallBetaB,     "Back", 3);
    knob (wallFl_,    IDs::wallBetaFloor, "Floor", 3);
    knob (wallC_,     IDs::wallBetaCeil,  "Ceiling", 3);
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
        b.clear (juce::dontSendNotification);
        for (int i = 0; i < fr::kNumFaceMaterials; ++i)
            b.addItem (fr::kFaceMaterialLabels[i], i + 1);
        addAndMakeVisible (lab);
        addAndMakeVisible (b);
        at = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc_.apvts, id, b);
    };
    mat (matL_,  matLLab_,  IDs::matL,     "Left",    matLAt_);
    mat (matR_,  matRLab_,  IDs::matR,     "Right",   matRAt_);
    mat (matF_,  matFLab_,  IDs::matF,     "Front",   matFAt_);
    mat (matB_,  matBLab_,  IDs::matB,     "Back",    matBAt_);
    mat (matFl_, matFlLab_, IDs::matFloor, "Floor",   matFlAt_);
    mat (matC_,  matCLab_,  IDs::matCeil,  "Ceiling", matCAt_);

    binaural_.setTooltip ("Stored with the session. The audio path does not read it.");
    applyAdvancedVisibility();
}

void PlanEditor::applyAdvancedVisibility()
{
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

void PlanEditor::layoutAdvanced()
{
    advanced_.setBounds (getWidth() - 360, 10, 228, 28);
    if (! advanced_.getToggleState())
        return;

    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        k.title.setBounds (cell.removeFromTop (16));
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

void PlanEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kPanel);
    g.fillRect (getLocalBounds().removeFromTop (48));
    g.setColour (kGold.withMultipliedAlpha (0.70f));
    g.fillRect (0, 48, getWidth(), 1);

    g.setColour (kText);
    g.setFont (uiFont (18.0f, true));
    g.drawFittedText ("Full Reflection Reverb", { 18, 6, 460, 22 }, juce::Justification::centredLeft, 1);
    g.setColour (kGold);
    g.setFont (uiFont (11.0f));
    g.drawFittedText (juce::String (juce::CharPointer_UTF8 ("ISM Early \xc2\xb7 Jot FDN Late")),
                      { 18, 28, 360, 14 }, juce::Justification::centredLeft, 1);

    paintRegion (g, { 16,  56, 176, 400 }, "EARLY");
    paintRegion (g, { 924, 56, 160, 400 }, "LATE");
    paintRegion (g, { 16, 468, 1068, 168 }, "MIX");
    if (advanced_.getToggleState())
        paintRegion (g, { 16, 660, 1068, 304 }, "ADVANCED / MATERIALS");
}

void PlanEditor::resized()
{
    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        k.title.setBounds (cell.removeFromTop (18));
        k.slider.setBounds (cell.reduced (2, 0));
    };

    bypass_.setBounds (getWidth() - 116, 10, 100, 28);
    place (order_, { 30,  86, 148, 100 });
    place (beta_,  { 30, 186, 148, 100 });
    place (roomH_, { 30, 286, 148, 100 });
    randomize_.setBounds (30, 394, 148, 28);

    planPanel_.setBounds (200, 56, 716, 400);
    srcZ_.title.setBounds  (32, 500, 52, 18);
    srcZ_.slider.setBounds (86, 498, 200, 22);
    lisZ_.title.setBounds  (32, 528, 52, 18);
    lisZ_.slider.setBounds (86, 526, 200, 22);

    place (preDelay_,   { 934, 86,  140, 100 });
    place (hfDamp_,     { 934, 186, 140, 100 });
    place (outGain_,    { 934, 286, 140, 100 });
    place (dryWet_,     { 300, 496, 128, 128 });
    place (rt60_,       { 438, 496, 128, 128 });
    place (mix_,        { 576, 496, 128, 128 });
    place (lateWidth_,  { 714, 496, 128, 128 });
    place (modulation_, { 852, 496, 128, 128 });
    layoutAdvanced();
}
