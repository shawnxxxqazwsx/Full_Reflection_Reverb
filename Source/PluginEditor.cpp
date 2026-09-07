#include "PluginEditor.h"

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
        static juce::String face;
        static bool resolved = false;
        if (! resolved)
        {
            const juce::StringArray preferred {
                "PingFang SC", "Hiragino Sans GB", "Heiti SC",
                "Noto Sans CJK SC", "Noto Sans CJK JP", "Noto Sans CJK",
                "Noto Sans SC", "Source Han Sans SC", "WenQuanYi Micro Hei"
            };
            const juce::String probe (juce::CharPointer_UTF8 ("混响"));
            for (const auto& name : preferred)
            {
                const juce::Font trial { juce::FontOptions (name, 16.0f, 0) };
                if (trial.getStringWidthFloat (probe) > 18.0f)
                {
                    face = name;
                    break;
                }
            }
            resolved = true;
        }

        juce::FontOptions opt (height);
        if (face.isNotEmpty())
            opt = juce::FontOptions (face, height, 0);
        auto f = juce::Font (opt);
        if (bold)
            f = f.boldened();
        return f;
    }
}

FullReflectionReverbEditor::Look::Look()
{
    const auto probe = uiFont (16.0f);
    if (probe.getTypefaceName().isNotEmpty())
        setDefaultSansSerifTypefaceName (probe.getTypefaceName());

    setColour (juce::ResizableWindow::backgroundColourId, kBg);
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff12161d));
    setColour (juce::Slider::textBoxOutlineColourId, kLine);
    setColour (juce::Label::textColourId, kMuted);
    setColour (juce::ToggleButton::textColourId, kText);
    setColour (juce::ToggleButton::tickColourId, kGold);
    setColour (juce::ToggleButton::tickDisabledColourId, kMuted);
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
    title.setLookAndFeel (&lf);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, slider);
}

FullReflectionReverbEditor::FullReflectionReverbEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p)
{
    setLookAndFeel (&look_);
    setSize (900, 560);
    setResizable (false, false);

    auto add = [this] (Knob& k, const char* id, const juce::String& name, int decimals = 2)
    {
        k.setup (proc_, id, name, look_, decimals);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.title);
    };

    add (roomW_, IDs::roomWidth,  "宽 W", 2);
    add (roomD_, IDs::roomDepth,  "深 D", 2);
    add (roomH_, IDs::roomHeight, "高 H", 2);
    add (srcX_,  IDs::srcX, "声源 X", 2);
    add (srcY_,  IDs::srcY, "声源 Y", 2);
    add (srcZ_,  IDs::srcZ, "声源 Z", 2);
    add (lisX_,  IDs::lisX, "听者 X", 2);
    add (lisY_,  IDs::lisY, "听者 Y", 2);
    add (lisZ_,  IDs::lisZ, "听者 Z", 2);
    add (order_, IDs::ismOrder, "阶数 N", 0);
    add (beta_,  IDs::wallBeta, "β 反射", 3);
    add (rt60_,  IDs::rt60, "RT60", 2);
    add (mix_,   IDs::earlyLateMix, "早/后", 2);
    add (dryWet_, IDs::dryWet, "干/湿", 2);
    add (preDelay_, IDs::preDelay, "预延迟", 1);
    add (hfDamp_, IDs::hfDamping, "高频阻尼", 2);
    add (outGain_, IDs::outputGain, "输出", 1);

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
    g.setFont (uiFont (26.0f, true));
    g.drawText ("全反射混响", 22, 10, 360, 30, juce::Justification::centredLeft);

    g.setColour (kGold);
    g.setFont (uiFont (14.0f));
    g.drawText ("Full Reflection Reverb", 22, 38, 360, 22, juce::Justification::centredLeft);

    g.setColour (kMuted);
    g.setFont (uiFont (12.0f));
    g.drawFittedText ("Early Allen–Berkley ISM  +  Late Jot FDN\n"
                      "Near-specular shoe-box  ·  β → 1  ·  not optical TIR",
                      getWidth() - 430, 12, 410, 50, juce::Justification::centredRight, 2);

    auto panel = [] (juce::Graphics& gg, juce::Rectangle<int> r, const juce::String& title)
    {
        gg.setColour (kPanel);
        gg.fillRoundedRectangle (r.toFloat(), 10.0f);
        gg.setColour (kLine);
        gg.drawRoundedRectangle (r.toFloat(), 10.0f, 1.0f);
        gg.setColour (kGold);
        gg.setFont (uiFont (13.5f, true));
        gg.drawText (title, r.removeFromTop (28).reduced (14, 0), juce::Justification::centredLeft);
    };

    panel (g, { 16, 88, 280, 292 },  "房间 Room  ·  6×4×3 m default");
    panel (g, { 310, 88, 280, 292 }, "位置 Positions");
    panel (g, { 604, 88, 280, 292 }, "早期 / 后期  Early · Late");
    panel (g, { 16, 392, 868, 152 }, "混合 Mix  ·  输出 Output");
}

void FullReflectionReverbEditor::resized()
{
    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        auto t = cell.removeFromTop (18);
        k.title.setBounds (t);
        k.slider.setBounds (cell.reduced (2, 0));
    };

    // Room
    place (roomW_, { 28, 122, 80, 110 });
    place (roomD_, { 116, 122, 80, 110 });
    place (roomH_, { 204, 122, 80, 110 });

    // Positions — source / listener
    place (srcX_, { 322, 122, 80, 110 });
    place (srcY_, { 410, 122, 80, 110 });
    place (srcZ_, { 498, 122, 80, 110 });
    place (lisX_, { 322, 248, 80, 110 });
    place (lisY_, { 410, 248, 80, 110 });
    place (lisZ_, { 498, 248, 80, 110 });

    // Early / late
    place (order_, { 616, 122, 80, 110 });
    place (beta_,  { 704, 122, 80, 110 });
    place (rt60_,  { 792, 122, 80, 110 });
    randomize_.setBounds (624, 250, 244, 34);
    bypass_.setBounds (624, 296, 244, 34);

    // Mix strip
    place (mix_,      { 36,  424, 96, 108 });
    place (dryWet_,   { 148, 424, 96, 108 });
    place (preDelay_, { 260, 424, 96, 108 });
    place (hfDamp_,   { 372, 424, 96, 108 });
    place (outGain_,  { 484, 424, 96, 108 });
}

FullReflectionReverbEditor::~FullReflectionReverbEditor()
{
    setLookAndFeel (nullptr);
}
