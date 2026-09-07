#include "PluginEditor.h"
#include "RoomSizePresets.h"

namespace
{
    const juce::Colour kBg      { 0xff141820 };
    const juce::Colour kPanel   { 0xff1e2530 };
    const juce::Colour kPanel2  { 0xff252d3a };
    const juce::Colour kGold    { 0xffd4b07a };
    const juce::Colour kTeal    { 0xff7aa8a4 };
    const juce::Colour kText    { 0xffece6da };
    const juce::Colour kMuted   { 0xff8b93a4 };
    const juce::Colour kLine    { 0xff323a48 };

    juce::Font uiFont (float height, bool bold = false)
    {
        auto f = juce::Font (juce::FontOptions{}.withHeight (height));
        if (bold)
            f = f.boldened();
        return f;
    }
}

FullReflectionReverbEditor::Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, kBg);
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff12161d));
    setColour (juce::Slider::textBoxOutlineColourId, kLine);
    setColour (juce::Label::textColourId, kMuted);
    setColour (juce::ToggleButton::textColourId, kText);
    setColour (juce::ToggleButton::tickColourId, kGold);
    setColour (juce::ToggleButton::tickDisabledColourId, kMuted);
    setColour (juce::ComboBox::backgroundColourId, kPanel2);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::outlineColourId, kLine);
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
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = a0 + sliderPos * (a1 - a0);
    const bool late = s.getName().containsIgnoreCase ("rt60")
                      || s.getName().containsIgnoreCase ("hfDamp")
                      || s.getName().containsIgnoreCase ("earlyLate")
                      || s.getName().containsIgnoreCase ("dryWet")
                      || s.getName().containsIgnoreCase ("preDelay");
    const auto accent = late ? kTeal : kGold;

    g.setColour (juce::Colour (0xff0d1016));
    g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);

    juce::Path arc;
    arc.addCentredArc (c.x, c.y, radius - 3.0f, radius - 3.0f, 0.0f, a0, a1, true);
    g.setColour (kLine);
    g.strokePath (arc, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path val;
    val.addCentredArc (c.x, c.y, radius - 3.0f, radius - 3.0f, 0.0f, a0, angle, true);
    g.setColour (accent);
    g.strokePath (val, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path needle;
    needle.addRectangle (-0.8f, -radius + 8.0f, 1.6f, radius * 0.42f);
    g.setColour (kText.withMultipliedAlpha (0.9f));
    g.fillPath (needle, juce::AffineTransform::rotation (angle).translated (c.x, c.y));

    g.setColour (accent.withMultipliedAlpha (0.85f));
    g.fillEllipse (c.x - 3.2f, c.y - 3.2f, 6.4f, 6.4f);
}

void FullReflectionReverbEditor::Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b,
                                                         bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? kGold.withMultipliedAlpha (highlighted ? 0.28f : 0.18f)
                    : kPanel2.withMultipliedAlpha (highlighted ? 1.0f : 0.85f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? kGold : kLine);
    g.drawRoundedRectangle (r, 6.0f, 1.2f);
    g.setColour (on ? kText : kMuted);
    g.setFont (uiFont (13.0f, true));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0),
                      juce::Justification::centred, 1);
}

juce::Font FullReflectionReverbEditor::Look::getTextButtonFont (juce::TextButton&, int)
{
    return uiFont (13.0f);
}

juce::Font FullReflectionReverbEditor::Look::getLabelFont (juce::Label&)
{
    return uiFont (11.5f);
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
    title.setLookAndFeel (&lf);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, slider);
}

FullReflectionReverbEditor::FullReflectionReverbEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p)
{
    setLookAndFeel (&look_);
    setSize (920, 572);
    setResizable (false, false);

    auto add = [this] (Knob& k, const char* id, const juce::String& name, int decimals = 2)
    {
        k.setup (proc_, id, name, look_, decimals);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.title);
    };

    add (roomW_, IDs::roomWidth,  "Width", 2);
    add (roomD_, IDs::roomDepth,  "Depth", 2);
    add (roomH_, IDs::roomHeight, "Height", 2);
    add (srcX_,  IDs::srcX, "Src X", 2);
    add (srcY_,  IDs::srcY, "Src Y", 2);
    add (srcZ_,  IDs::srcZ, "Src Z", 2);
    add (lisX_,  IDs::lisX, "Lis X", 2);
    add (lisY_,  IDs::lisY, "Lis Y", 2);
    add (lisZ_,  IDs::lisZ, "Lis Z", 2);
    add (order_, IDs::ismOrder, "Order", 0);
    add (beta_,  IDs::wallBeta, "Beta", 3);
    add (rt60_,  IDs::rt60, "RT60", 2);
    add (mix_,   IDs::earlyLateMix, "Early/Late", 2);
    add (dryWet_, IDs::dryWet, "Dry/Wet", 2);
    add (preDelay_, IDs::preDelay, "Predelay", 1);
    add (hfDamp_, IDs::hfDamping, "HF Damp", 2);
    add (outGain_, IDs::outputGain, "Output", 1);

    sizeLabel_.setText ("Size", juce::dontSendNotification);
    sizeLabel_.setJustificationType (juce::Justification::centredLeft);
    sizeLabel_.setMinimumHorizontalScale (0.80f);
    sizeLabel_.setLookAndFeel (&look_);
    addAndMakeVisible (sizeLabel_);

    sizeBox_.setLookAndFeel (&look_);
    sizeBox_.setTextWhenNothingSelected ("Size");
    for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
        sizeBox_.addItem (fr::kRoomSizePresets[i].displayName, i + 1);
    const int studio = fr::indexOfRoomSizePreset ("studioLive");
    sizeBox_.setSelectedId (studio >= 0 ? studio + 1 : 4, juce::dontSendNotification);
    sizeBox_.onChange = [this]
    {
        const int id = sizeBox_.getSelectedId();
        if (id >= 1 && id <= fr::kNumRoomSizePresets)
            proc_.applyRoomSizePreset (id - 1);
    };
    addAndMakeVisible (sizeBox_);

    randomize_.setLookAndFeel (&look_);
    bypass_.setLookAndFeel (&look_);
    addAndMakeVisible (randomize_);
    addAndMakeVisible (bypass_);
    randomizeAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        proc_.apvts, IDs::randomizeIsm, randomize_);
    bypassAt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        proc_.apvts, IDs::bypass, bypass_);
}

void FullReflectionReverbEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    auto header = getLocalBounds().removeFromTop (72);
    g.setColour (kPanel);
    g.fillRect (header);

    g.setColour (kGold);
    g.fillRect (0, 72, getWidth(), 2);

    g.setColour (kText);
    g.setFont (uiFont (24.0f, true));
    g.drawFittedText ("Full Reflection Reverb",
                      { 20, 10, 480, 32 }, juce::Justification::centredLeft, 1);

    g.setColour (kGold);
    g.setFont (uiFont (13.0f));
    g.drawFittedText ("Early Allen-Berkley ISM  +  Late Jot FDN",
                      { 20, 40, 480, 22 }, juce::Justification::centredLeft, 1);

    g.setColour (kMuted);
    g.setFont (uiFont (12.0f));
    g.drawFittedText ("Near-specular shoe-box  ·  beta -> 1  ·  not optical TIR",
                      getWidth() - 430, 22, 410, 32, juce::Justification::centredRight, 1);

    auto panel = [] (juce::Graphics& gg, juce::Rectangle<int> r, const juce::String& title)
    {
        gg.setColour (kPanel);
        gg.fillRoundedRectangle (r.toFloat(), 10.0f);
        gg.setColour (kLine);
        gg.drawRoundedRectangle (r.toFloat(), 10.0f, 1.0f);
        gg.setColour (kGold);
        gg.setFont (uiFont (13.0f, true));
        gg.drawFittedText (title, r.removeFromTop (28).reduced (12, 0),
                           juce::Justification::centredLeft, 1);
    };

    panel (g, { 16, 88, 288, 296 },  "Room");
    panel (g, { 316, 88, 288, 296 }, "Positions");
    panel (g, { 616, 88, 288, 296 }, "Early / Late");
    panel (g, { 16, 396, 888, 160 }, "Mix / Output");
}

void FullReflectionReverbEditor::resized()
{
    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        auto t = cell.removeFromTop (22);
        k.title.setBounds (t);
        k.slider.setBounds (cell.reduced (2, 0));
    };

    // Room panel header: painted "Room" on the left, Size combo on the right.
    sizeLabel_.setBounds (70, 94, 32, 22);
    sizeBox_.setBounds (102, 94, 190, 22);

    place (roomW_, { 28, 122, 86, 118 });
    place (roomD_, { 118, 122, 86, 118 });
    place (roomH_, { 208, 122, 86, 118 });

    place (srcX_, { 328, 122, 86, 118 });
    place (srcY_, { 418, 122, 86, 118 });
    place (srcZ_, { 508, 122, 86, 118 });
    place (lisX_, { 328, 252, 86, 118 });
    place (lisY_, { 418, 252, 86, 118 });
    place (lisZ_, { 508, 252, 86, 118 });

    place (order_, { 628, 122, 86, 118 });
    place (beta_,  { 718, 122, 86, 118 });
    place (rt60_,  { 808, 122, 86, 118 });
    randomize_.setBounds (636, 256, 248, 36);
    bypass_.setBounds (636, 302, 248, 36);

    place (mix_,      { 36,  428, 108, 116 });
    place (dryWet_,   { 152, 428, 108, 116 });
    place (preDelay_, { 268, 428, 108, 116 });
    place (hfDamp_,   { 384, 428, 108, 116 });
    place (outGain_,  { 500, 428, 108, 116 });
}

FullReflectionReverbEditor::~FullReflectionReverbEditor()
{
    setLookAndFeel (nullptr);
}
