#include "PluginEditor.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanTypes.h"
#include "RoomSizePresets.h"

#include <vector>

using namespace fr::ui;

namespace
{
    constexpr int kHeaderLine = 68;
    constexpr int kHeroTop = 68;
    constexpr int kHeroBot = 298;
    constexpr int kTabY = 306;
    constexpr int kTabH = 30;
    constexpr int kTabLine = kTabY + kTabH;
    constexpr int kNoteY = 344;
    const juce::Rectangle<int> kPageBody { 20, 366, 1060, 196 };
    constexpr int kFooterLine = 598;
    const juce::Rectangle<int> kFooter { 0, 604, kDesignW, 32 };
    constexpr int kTagY = 576;

    const char* const kTabNames[] = { "Master", "Character", "Low", "Advanced", "Reflections" };

    const char* const kTabNotes[] = {
        "Tail shaping and output. There is no separate Late level: Early/Late sets the late share of the wet signal.",
        "Room geometry in metres and ceiling behaviour. Size loads room, positions and Wall Beta; it never writes RT60.",
        "Late T60 split at about 4 kHz. No separate bass EQ or bass-decay crossover exists in this engine.",
        "Image-source order, room depth, the early-to-late feed, and source / listener position in metres.",
        "Global Wall Beta, six face trims (effective beta = Wall Beta x trim / 0.98), face materials, early air absorption.",
    };

    const char* kHint1 = "Hover a control for its value and what it does.";
    const char* kHint2 = "Drag vertically \xc2\xb7 Shift-drag fine \xc2\xb7 Mouse wheel \xc2\xb7 Double-click resets to default.";

    int lastScalePercent = kDefaultScale;

    int snapScale (int p)
    {
        int best = kDefaultScale;
        for (int s : kScaleSteps)
            if (std::abs (s - p) < std::abs (best - p))
                best = s;
        return best;
    }

    float textWidth (const juce::Font& f, const juce::String& s)
    {
        return juce::GlyphArrangement::getStringWidth (f, s);
    }

    void divider (juce::Graphics& g, int x, int y0, int y1)
    {
        g.setColour (hairline());
        g.fillRect (x, y0, 1, y1 - y0);
    }

    void caption (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r,
                  juce::Justification j = juce::Justification::centredLeft)
    {
        g.setFont (font (11.0f, Weight::medium));
        g.setColour (secondary());
        g.drawFittedText (s, r, j, 1, 1.0f);
    }

    void slash (juce::Graphics& g, float x, float y)
    {
        g.setColour (deco().withAlpha (alpha::ticks));
        g.drawLine (x - 4.0f, y + 4.0f, x + 4.0f, y - 4.0f, 1.0f);
    }

void cornerTick (juce::Graphics& g, float x, float y, float sx, float sy)
{
    // Short arms, parked in the outer margin so they never sit on the footer sentence.
    g.setColour (deco().withAlpha (alpha::cornerTick));
    g.drawLine (x, y, x + sx * 6.0f, y, 1.0f);
    g.drawLine (x, y, x, y + sy * 6.0f, 1.0f);
}

    struct V { float x, y; };

    std::vector<V> bounce (float x, float y, float angDeg, juce::Rectangle<float> box, float length)
    {
        const float rad = juce::degreesToRadians (angDeg);
        float dx = std::cos (rad), dy = std::sin (rad);
        std::vector<V> pts;
        pts.push_back ({ x, y });
        float left = length;
        for (int n = 0; n < 48 && left > 0.5f; ++n)
        {
            float best = left;
            int axis = -1;
            auto consider = [&] (float t, int ax)
            {
                if (t > 0.08f && t < best)
                {
                    best = t;
                    axis = ax;
                }
            };
            if (dx > 0.0f) consider ((box.getRight() - x) / dx, 0);
            if (dx < 0.0f) consider ((box.getX() - x) / dx, 0);
            if (dy > 0.0f) consider ((box.getBottom() - y) / dy, 1);
            if (dy < 0.0f) consider ((box.getY() - y) / dy, 1);
            if (axis < 0)
            {
                pts.push_back ({ x + dx * left, y + dy * left });
                break;
            }
            x += dx * best;
            y += dy * best;
            pts.push_back ({ x, y });
            left -= best;
            if (axis == 0) dx = -dx;
            else           dy = -dy;
        }
        return pts;
    }

    void strokeRay (juce::Graphics& g, float x, float y, float ang, juce::Rectangle<float> box, float length)
    {
        const auto pts = bounce (x, y, ang, box, length);
        if (pts.size() < 2)
            return;
        juce::Path p;
        p.startNewSubPath (pts.front().x, pts.front().y);
        for (size_t i = 1; i < pts.size(); ++i)
            p.lineTo (pts[i].x, pts[i].y);
        g.setColour (deco().withAlpha (alpha::rays));
        g.strokePath (p, juce::PathStrokeType (0.75f));
    }

    void paintTag (juce::Graphics& g, float x, float y, const juce::String& s)
    {
        const auto f = font (10.5f, Weight::medium);
        const float w = textWidth (f, s);
        g.setColour (deco().withAlpha (alpha::titleFrame));
        g.fillEllipse (x - 1.6f, y - 1.6f, 3.2f, 3.2f);
        g.drawLine (x, y, x + 14.0f, y, 0.75f);
        g.setColour (deco());
        g.setFont (f);
        g.drawText (s, juce::Rectangle<float> (x + 18.0f, y - 8.0f, w + 4.0f, 16.0f),
                    juce::Justification::centredLeft);
    }

    juce::String faceTag (const char* face, const juce::String& material)
    {
        const auto name = material.isNotEmpty() ? material : juce::String ("Neutral");
        return juce::String (face) + u8 (" \xc2\xb7 ") + name.toUpperCase();
    }

    const char* builtFormats()
    {
#if JUCE_MAC
        return "VST3 \xc2\xb7 AU \xc2\xb7 STANDALONE";
#else
        return "VST3 \xc2\xb7 STANDALONE";
#endif
    }
}

FullReflectionReverbEditor::FullReflectionReverbEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p)
{
    setLookAndFeel (&look_);
    setResizable (false, false);
    setTitle ("Full Reflection Reverb");
    setOpaque (true);

    console_.setOpaque (true);
    console_.setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);
    addAndMakeVisible (console_);

    setupHeader();
    setupHeroes();
    setupPages();

    layoutConsole();
    showTab (0);
    setUiTheme (sessionTheme());
    setUiScalePercent (lastScalePercent);

    lastTickMs_ = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

FullReflectionReverbEditor::~FullReflectionReverbEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// ---------------------------------------------------------------------------
// Setup

void FullReflectionReverbEditor::addHelp (juce::Component& c, const juce::String& name,
                                          const juce::String& sentence,
                                          std::function<juce::String()> value, bool dim)
{
    help_.push_back ({ &c, name, sentence, std::move (value), dim });
    if (c.getHelpText().isEmpty())
        c.setHelpText (sentence);
    if (c.getTitle().isEmpty())
        c.setTitle (name);
}

void FullReflectionReverbEditor::setupKnob (Knob& k, Page& page, const char* id,
                                            Knob::Readout readout, const juce::String& help)
{
    k.attach (proc_.apvts, id, std::move (readout), help);
    page.addAndMakeVisible (k);
    addHelp (k, k.title(), help, [&k] { return k.valueText(); });
}

void FullReflectionReverbEditor::setupCombo (juce::ComboBox& box, Page& page, const char* id,
                                             const juce::StringArray& items,
                                             std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& at)
{
    box.clear (juce::dontSendNotification);
    for (int i = 0; i < items.size(); ++i)
        box.addItem (items[i], i + 1);
    box.setJustificationType (juce::Justification::centredLeft);
    page.addAndMakeVisible (box);
    at = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc_.apvts, id, box);
}

void FullReflectionReverbEditor::setupToggle (juce::ToggleButton& b, juce::Component& parent, const char* id,
                                              std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& at)
{
    b.getProperties().set ("role", "toggle");
    parent.addAndMakeVisible (b);
    at = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc_.apvts, id, b);
}

void FullReflectionReverbEditor::setupHeader()
{
    auto themeBtn = [this] (juce::TextButton& b, const juce::String& label, Theme theme)
    {
        b.setButtonText (label);
        b.getProperties().set ("role", "theme");
        b.setRadioGroupId (0x7ab6);
        b.setClickingTogglesState (true);
        b.onClick = [this, &b, theme]
        {
            if (b.getToggleState())
                setUiTheme (theme);
        };
        console_.addAndMakeVisible (b);
        addHelp (b, label + " theme",
                 "Editor art theme for this session. It is not a preset parameter and is not written into the plug-in state.",
                 [label] { return label; });
    };
    themeBtn (themeMinimal_, "Minimal", Theme::minimal);
    themeBtn (themeBlueprint_, "Blueprint", Theme::blueprint);

    setupToggle (bypass_, console_, IDs::bypass, bypassAt_);
    bypass_.getProperties().set ("role", "bypass");
    addHelp (bypass_, "Bypass", "Passes the input through untouched. The meters show BYPASSED.",
             [this] { return juce::String (bypass_.getToggleState() ? "On" : "Off"); });

    scaleBtn_.getProperties().set ("role", "header");
    scaleBtn_.onClick = [this] { showScaleMenu(); };
    console_.addAndMakeVisible (scaleBtn_);
    addHelp (scaleBtn_, "UI Size", "Editor size in fixed steps: 75, 100, 125 or 150 %.",
             [this] { return juce::String (scalePercent_) + " %"; });
}

void FullReflectionReverbEditor::setupHeroes()
{
    auto hero = [this] (Knob& k, const char* id, Knob::Readout r, const juce::String& help)
    {
        k.attach (proc_.apvts, id, std::move (r), help);
        console_.addAndMakeVisible (k);
        addHelp (k, k.title(), help, [&k] { return k.valueText(); });
    };

    hero (rt60_, IDs::rt60, fmt::seconds(),
          "Late decay time of the body band. Size presets never change it.");
    hero (earlyLate_, IDs::earlyLateMix, fmt::earlyLate(),
          "Wet balance: E = early reflections (image sources), L = late tail (FDN).");
    hero (scatter_, IDs::scatter, fmt::percent(),
          "Scatter s: early reflections keep (1 - s) of their energy and the late tank takes s.");
    hero (dryWet_, IDs::dryWet, fmt::percent(),
          "Dry input versus reverb. 0 % is dry only, 100 % is wet only.");

    console_.addAndMakeVisible (meters_);
    addHelp (meters_, "Meters",
             "Sample peak in dBFS with 1.5 s hold. ER and LATE are the early and late buses before the Early/Late and Dry/Wet mix.",
             nullptr);
}

void FullReflectionReverbEditor::setupPages()
{
    for (int i = 0; i < 5; ++i)
    {
        auto& t = tabs_[i];
        t.setButtonText (kTabNames[i]);
        t.getProperties().set ("role", "tab");
        t.setRadioGroupId (0x7ab5);
        t.onClick = [this, i] { showTab (i); };
        console_.addAndMakeVisible (t);
        addHelp (t, juce::String (kTabNames[i]) + " page", kTabNotes[i], nullptr);
        console_.addChildComponent (pages_[i]);
    }

    auto& master = pages_[0];
    setupKnob (preDelay_,    master, IDs::preDelay,   fmt::ms(),
               "Wet pre-delay, added before the early/late handoff.");
    setupKnob (hfDamp_,      master, IDs::hfDamping,  fmt::percent(),
               "Shortens the late air band (above about 4 kHz). 0 % lets the air band follow RT60.");
    setupKnob (output_,      master, IDs::outputGain, fmt::dB(),
               "Output gain on the whole output, dry and wet.");
    setupKnob (modulation_,  master, IDs::modulation, fmt::percent(),
               "Slow delay-line modulation in the late tank. 0 % keeps the lines static.");
    setupKnob (stereoWidth_, master, IDs::lateWidth,  fmt::ratioPercent(),
               "Stereo width of the late field (Side, speaker bed, HOA Y). Not the room width.");

    auto& character = pages_[1];
    setupKnob (roomW_, character, IDs::roomWidth,    fmt::metres(), "Room width in metres.");
    setupKnob (roomH_, character, IDs::roomHeight,   fmt::metres(), "Room height in metres.");
    setupKnob (focus_, character, IDs::ceilingFocus, fmt::percent(),
               "Concave ceiling focus (dome stronger than barrel). Early reflections only.");
    setupKnob (aim_,   character, IDs::ceilingAim,   fmt::percent(),
               "Ceiling reflections from lateral (0 %) to overhead (100 %). Early reflections only.");

    sizeBox_.setTextWhenNothingSelected (u8 ("Load a size preset\xe2\x80\xa6"));
    sizeBox_.setJustificationType (juce::Justification::centredLeft);
    for (int i = 0; i < fr::kNumRoomSizePresets; ++i)
        sizeBox_.addItem (u8 (fr::kRoomSizePresets[i].displayName), i + 1);
    sizeBox_.addSeparator();
    for (int i = 0; i < fr::kNumFanWrapPresets; ++i)
        sizeBox_.addItem (u8 (fr::kFanWrapPresets[i].displayName), fr::kNumRoomSizePresets + i + 1);
    sizeBox_.onChange = [this] { applySizeMenu (sizeBox_.getSelectedId()); };
    character.addAndMakeVisible (sizeBox_);
    addHelp (sizeBox_, "Size",
             "Loads room size, source / listener and Wall Beta, and resets face trims. Never writes RT60.",
             [this] { return sizeBox_.getText(); });

    juce::StringArray shapes, ceilings;
    for (int i = 0; i < fr::kNumPlanShapes; ++i)
        shapes.add (u8 (fr::kPlanShapeLabels[i]));
    for (int i = 0; i < fr::kNumCeilingTypes; ++i)
        ceilings.add (u8 (fr::kCeilingTypeLabels[i]));
    setupCombo (shapeBox_, character, IDs::planShape, shapes, shapeAt_);
    setupCombo (ceilBox_, character, IDs::ceilingType, ceilings, ceilAt_);
    addHelp (shapeBox_, "Shape", "Plan shape used by the early-reflection geometry.",
             [this] { return shapeBox_.getText(); });
    help_.push_back ({ &ceilBox_, "Ceiling", {}, [this] { return ceilBox_.getText(); }, false });

    auto& low = pages_[2];
    setupKnob (t60Lo_, low, IDs::t60Lo, fmt::times(),
               u8 ("Multiplies RT60 for the body band, below the ~4 kHz split. \xc3\x97" "1.00 = RT60."));
    setupKnob (t60Hi_, low, IDs::t60Hi, fmt::times(),
               u8 ("Multiplies RT60 for the air band above ~4 kHz, before HF Damping. \xc3\x97" "1.00 = RT60."));

    auto& adv = pages_[3];
    setupKnob (order_,  adv, IDs::ismOrder,  fmt::integer(), "Highest image-source reflection order (2 to 5) for the early field.");
    setupKnob (roomD_,  adv, IDs::roomDepth, fmt::metres(),  "Room depth in metres.");
    setupKnob (inject_, adv, IDs::fdnInject, fmt::times(),
               u8 ("Scales the early-to-late feed into the FDN. \xc3\x97" "1.00 is the documented 0.16 inject."));
    const char* posHelpSrc = "Source position in metres (X across the width, Y along the depth, Z height).";
    const char* posHelpLis = "Listener position in metres (X across the width, Y along the depth, Z height).";
    setupKnob (srcX_, adv, IDs::srcX, fmt::metres(), posHelpSrc);
    setupKnob (srcY_, adv, IDs::srcY, fmt::metres(), posHelpSrc);
    setupKnob (srcZ_, adv, IDs::srcZ, fmt::metres(), posHelpSrc);
    setupKnob (lisX_, adv, IDs::lisX, fmt::metres(), posHelpLis);
    setupKnob (lisY_, adv, IDs::lisY, fmt::metres(), posHelpLis);
    setupKnob (lisZ_, adv, IDs::lisZ, fmt::metres(), posHelpLis);
    setupToggle (randomize_, adv, IDs::randomizeIsm, randomizeAt_);
    setupToggle (binaural_,  adv, IDs::binauralMonitor, binauralAt_);
    addHelp (randomize_, "Randomize ISM", "Small jitter of image-source positions to break up sweeping echoes. Not Scatter.",
             [this] { return juce::String (randomize_.getToggleState() ? "On" : "Off"); });
    addHelp (binaural_, "Binaural (unused)", "Stored with the session only. The audio path in this build does not read it.",
             [this] { return juce::String (binaural_.getToggleState() ? "On" : "Off"); }, true);

    auto& refl = pages_[4];
    setupKnob (wallBeta_, refl, IDs::wallBeta, fmt::beta(),
               "Global wall reflection coefficient. Closer to 1 is more reflective; scales all six faces.");
    setupKnob (air_, refl, IDs::airAbsorption, fmt::perMetre(),
               "Per-metre air absorption on early reflection paths. 0 bypasses it.");

    struct Face { Knob* k; const char* id; juce::ComboBox* m; const char* matId;
                  std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>* at; const char* name; };
    Face faces[] = {
        { &wallL_,  IDs::wallBetaL,     &matL_,  IDs::matL,     &matLAt_,  "Left" },
        { &wallR_,  IDs::wallBetaR,     &matR_,  IDs::matR,     &matRAt_,  "Right" },
        { &wallF_,  IDs::wallBetaF,     &matF_,  IDs::matF,     &matFAt_,  "Front" },
        { &wallB_,  IDs::wallBetaB,     &matB_,  IDs::matB,     &matBAt_,  "Back" },
        { &wallFl_, IDs::wallBetaFloor, &matFl_, IDs::matFloor, &matFlAt_, "Floor" },
        { &wallC_,  IDs::wallBetaCeil,  &matC_,  IDs::matCeil,  &matCAt_,  "Ceiling" },
    };
    juce::StringArray mats;
    for (int i = 0; i < fr::kNumFaceMaterials; ++i)
        mats.add (fr::kFaceMaterialLabels[i]);
    for (auto& f : faces)
    {
        const juce::String face (f.name);
        setupKnob (*f.k, refl, f.id, fmt::beta(),
                   face + " face trim. Effective beta = Wall Beta x (trim / 0.98).");
        setupCombo (*f.m, refl, f.matId, mats, *f.at);
        auto* box = f.m;
        addHelp (*box, face + " Material",
                 "Scales this face's reflection and tilts the late T60 split (averaged over the six faces).",
                 [box] { return box->getText(); });
    }

    character.painter = [this] (juce::Graphics& g)
    {
        divider (g, 616, 8, 188);
        caption (g, "Size",    { 636, 18, 64, 22 });
        caption (g, "Shape",   { 636, 92, 64, 22 });
        caption (g, "Ceiling", { 636, 130, 64, 22 });
        g.setFont (font (11.5f, Weight::regular));
        g.setColour (secondary());
        g.drawFittedText (sizeHint(), { 704, 48, 340, 18 }, juce::Justification::centredLeft, 1, 1.0f);
    };
    low.painter = [] (juce::Graphics& g)
    {
        divider (g, 400, 8, 188);
        const juce::String lines[] = {
            u8 ("T60 Low multiplies RT60 for the body band (below the ~4 kHz split)."),
            u8 ("T60 High multiplies RT60 for the air band; HF Damping then shortens it further."),
            u8 ("\xc3\x97" "1.00 on both leaves the tail at the RT60 knob. Face materials add a small tilt."),
            "There is no dedicated bass control, so none is shown.",
        };
        g.setFont (font (12.0f, Weight::regular));
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (i == 3 ? secondary() : primary());
            g.drawFittedText (lines[i], { 424, 36 + i * 28, 610, 22 }, juce::Justification::centredLeft, 1, 1.0f);
        }
    };
    adv.painter = [] (juce::Graphics& g)
    {
        divider (g, 440, 4, 190);
        g.setColour (hairline());
        g.fillRect (0, 96, 1060, 1);
    };
    refl.painter = [] (juce::Graphics& g)
    {
        divider (g, 166, 4, 190);
        caption (g, "FACE TRIMS", { 182, 0, 300, 16 });
        for (int i = 0; i < 6; ++i)
            caption (g, "Material", { 182 + i * 145, 108, 145, 16 }, juce::Justification::centred);
    };
}

// ---------------------------------------------------------------------------
// Behaviour

void FullReflectionReverbEditor::applySizeMenu (int comboId)
{
    if (comboId < 1)
        return;
    if (comboId <= fr::kNumRoomSizePresets)
        proc_.applyRoomSizePreset (comboId - 1);
    else
        proc_.applyFanWrapPreset (comboId - fr::kNumRoomSizePresets - 1);
    sizeChoice_ = comboId;
    pages_[1].repaint();
}

juce::String FullReflectionReverbEditor::sizeHint() const
{
    float suggested = -1.0f;
    if (sizeChoice_ >= 1 && sizeChoice_ <= fr::kNumRoomSizePresets)
        suggested = fr::kRoomSizePresets[sizeChoice_ - 1].rt60;
    else if (sizeChoice_ > fr::kNumRoomSizePresets
             && sizeChoice_ <= fr::kNumRoomSizePresets + fr::kNumFanWrapPresets)
        suggested = fr::kFanWrapPresets[sizeChoice_ - fr::kNumRoomSizePresets - 1].rt60;

    if (suggested < 0.0f)
        return "Size never writes RT60.";
    return u8 ("Row suggests RT60 ") + juce::String (suggested, 2) + u8 (" s \xe2\x80\x94 not applied.");
}

void FullReflectionReverbEditor::showTab (int index)
{
    tab_ = juce::jlimit (0, 4, index);
    for (int i = 0; i < 5; ++i)
    {
        tabs_[i].setToggleState (i == tab_, juce::dontSendNotification);
        pages_[i].setVisible (i == tab_);
    }
    console_.repaint();
}

void FullReflectionReverbEditor::showScaleMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("UI Size");
    for (int s : kScaleSteps)
        m.addItem (s, juce::String (s) + " %", true, s == scalePercent_);
    juce::Component::SafePointer<FullReflectionReverbEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&scaleBtn_),
                     [safe] (int r) { if (safe != nullptr && r > 0) safe->setUiScalePercent (r); });
}

void FullReflectionReverbEditor::setUiScalePercent (int percent)
{
    scalePercent_ = snapScale (percent);
    lastScalePercent = scalePercent_;
    const float s = (float) scalePercent_ / 100.0f;
    console_.setTransform (juce::AffineTransform::scale (s));
    scaleBtn_.setButtonText ("UI " + juce::String (scalePercent_) + " %");
    setSize (juce::roundToInt ((float) kDesignW * s), juce::roundToInt ((float) kDesignH * s));
}

void FullReflectionReverbEditor::setUiTheme (Theme t)
{
    theme_ = t;
    setSessionTheme (t);
    look_.applyTheme();
    themeMinimal_.setToggleState (t == Theme::minimal, juce::dontSendNotification);
    themeBlueprint_.setToggleState (t == Theme::blueprint, juce::dontSendNotification);
    repaint();
}

void FullReflectionReverbEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.0, 0.2, (now - lastTickMs_) * 0.001);
    lastTickMs_ = now;

    const bool bypassed = proc_.apvts.getRawParameterValue (IDs::bypass)->load() >= 0.5f;
    meters_.tick ({ proc_.peakIn(), proc_.peakOut(), proc_.peakEr(), proc_.peakLate() }, bypassed, dt);

    if (decorate())
    {
        const auto tags = matL_.getText() + "|" + matR_.getText();
        if (tags != shownTags_)
        {
            shownTags_ = tags;
            console_.repaint();
        }
    }

    auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    const Help* h = helpFor (under);
    if (h == nullptr)
        h = helpFor (juce::Component::getCurrentlyFocusedComponent());

    juce::String key;
    if (h != nullptr)
        key = h->name + "|" + (h->value ? h->value() : juce::String()) + "|" + h->sentence;
    if (h != shownHelp_ || key != shownFooter_)
    {
        shownHelp_ = h;
        shownFooter_ = key;
        console_.repaint (kFooter);
    }
}

const FullReflectionReverbEditor::Help* FullReflectionReverbEditor::helpFor (juce::Component* c) const
{
    for (; c != nullptr && c != &console_; c = c->getParentComponent())
        for (auto& h : help_)
            if (h.target == c)
                return &h;
    return nullptr;
}

// ---------------------------------------------------------------------------
// Layout

void FullReflectionReverbEditor::resized()
{
    console_.setBounds (0, 0, kDesignW, kDesignH);
}

void FullReflectionReverbEditor::layoutConsole()
{
    const auto hf = font (11.5f, Weight::medium);
    auto widthOf = [&] (const juce::String& s, int pad)
    {
        return (int) std::ceil (textWidth (hf, s)) + pad;
    };

    const int btnH = 24, btnY = 22, right = kDesignW - kMargin;
    const int bypassW = juce::jmax (100, widthOf ("Bypass", 40));
    const int scaleW = juce::jmax (102, widthOf ("UI 150 %", 30));
    const int bpW = widthOf ("Blueprint", 10);
    const int minW = widthOf ("Minimal", 10);
    const int themeW = widthOf ("Theme", 4);

    int x = right;
    x -= bypassW; bypass_.setBounds (x, btnY, bypassW, btnH); x -= 8;
    x -= scaleW;  scaleBtn_.setBounds (x, btnY, scaleW, btnH); x -= 16;
    x -= bpW;     themeBlueprint_.setBounds (x, btnY, bpW, btnH);
    themePipeX_ = x - 12;
    x -= 14;
    x -= minW;    themeMinimal_.setBounds (x, btnY, minW, btnH);
    themeCaption_ = { x - 8 - themeW, btnY, themeW, btnH };

    const int cellH = Knob::cellHeight (Tier::hero);
    const int y = kHeroTop + (kHeroBot - kHeroTop - cellH) / 2;
    constexpr int heroW = 168, smallW = 152, gap = 10;
    int hx = kMargin;
    rt60_.setBounds (hx, y, heroW, cellH);       hx += heroW + gap;
    earlyLate_.setBounds (hx, y, smallW, cellH); hx += smallW + gap;
    const int meterX = hx;
    const int dryX = kDesignW - kMargin - heroW;
    const int scatX = dryX - gap - smallW;
    meters_.setBounds (meterX, kHeroTop + 4, scatX - gap - meterX, kHeroBot - kHeroTop - 8);
    scatter_.setBounds (scatX, y, smallW, cellH);
    dryWet_.setBounds (dryX, y, heroW, cellH);

    const auto tabFont = font (13.0f, Weight::semibold);
    float tx = (float) kMargin;
    for (int i = 0; i < 5; ++i)
    {
        const float tw = textWidth (tabFont, kTabNames[i]);
        const int w = (int) std::ceil (tw) + 6;
        tabs_[i].setBounds ((int) tx, kTabY, w, kTabH);
        tx += (float) w + 28.0f;
        pages_[i].setBounds (kPageBody);
    }

    layoutPages();
}

void FullReflectionReverbEditor::layoutPages()
{
    const int W = kPageBody.getWidth();
    const int H = kPageBody.getHeight();

    auto row = [] (std::initializer_list<Knob*> knobs, int x0, int cellW, int y, Tier t)
    {
        int x = x0;
        for (auto* k : knobs)
        {
            k->setBounds (x, y, cellW, Knob::cellHeight (t));
            x += cellW;
        }
    };

    {
        const int cellW = W / 5;
        const int cellH = Knob::cellHeight (Tier::primary);
        // Dial centre lands on the concept's master row (y ≈ 468).
        const int dialCentre = 18 + 3 + (Knob::dialSize (Tier::primary) + 8) / 2;
        const int masterY = 468 - kPageBody.getY() - dialCentre;
        row ({ &preDelay_, &hfDamp_, &output_, &modulation_, &stereoWidth_ },
             0, cellW, juce::jlimit (0, H - cellH, masterY), Tier::primary);
    }

    {
        const int cellH = Knob::cellHeight (Tier::primary);
        row ({ &roomW_, &roomH_, &focus_, &aim_ }, 0, 150,
             juce::jmax (0, (H - cellH) / 2 - 4), Tier::primary);
        sizeBox_.setBounds (704, 18, 320, 26);
        shapeBox_.setBounds (704, 92, 320, 26);
        ceilBox_.setBounds (704, 130, 320, 26);
    }

    {
        const int cellH = Knob::cellHeight (Tier::primary);
        row ({ &t60Lo_, &t60Hi_ }, 16, 180, juce::jmax (0, (H - cellH) / 2 - 4), Tier::primary);
    }

    {
        const int cellW = 140;
        const int r1 = 0, r2 = 102;
        row ({ &order_, &roomD_, &inject_ }, 0, cellW, r1, Tier::compact);
        randomize_.setBounds (470, r1 + 16, 200, 28);
        binaural_.setBounds (470, r1 + 52, 220, 28);
        row ({ &srcX_, &srcY_, &srcZ_ }, 0, cellW, r2, Tier::compact);
        row ({ &lisX_, &lisY_, &lisZ_ }, 456, cellW, r2, Tier::compact);
    }

    {
        wallBeta_.setBounds (0, 2, 156, Knob::cellHeight (Tier::compact));
        air_.setBounds (0, 102, 156, Knob::cellHeight (Tier::compact));
        Knob* faces[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
        juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
        for (int i = 0; i < 6; ++i)
        {
            const int fx = 182 + i * 145;
            faces[i]->setBounds (fx, 8, 145, Knob::cellHeight (Tier::compact));
            mats[i]->setBounds (fx + 10, 128, 124, 24);
        }
    }
}

// ---------------------------------------------------------------------------
// Paint

void FullReflectionReverbEditor::paintBlueprint (juce::Graphics& g)
{
    const float left = (float) kMargin;
    const float right = (float) (kDesignW - kMargin);

    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> (kMargin, kHeroTop, kDesignW - 2 * kMargin, kHeroBot - kHeroTop));
    g.setColour (deco().withAlpha (alpha::gridMinor));
    for (int x = kMargin; x <= kDesignW - kMargin; x += 12)
        g.drawLine ((float) x, (float) kHeroTop + 1.0f, (float) x, (float) kHeroBot - 1.0f, 0.6f);
    for (int y = kHeroTop + 8; y < kHeroBot; y += 12)
        g.drawLine (left, (float) y, right, (float) y, 0.6f);
    g.setColour (deco().withAlpha (alpha::gridMajor));
    for (int x = kMargin; x <= kDesignW - kMargin; x += 60)
        g.drawLine ((float) x, (float) kHeroTop + 1.0f, (float) x, (float) kHeroBot - 1.0f, 0.6f);
    for (int y = kHeroTop + 8; y < kHeroBot; y += 60)
        g.drawLine (left, (float) y, right, (float) y, 0.6f);
    g.restoreState();

    cornerTick (g, 8.0f, 8.0f, 1.0f, 1.0f);
    cornerTick (g, (float) kDesignW - 8.0f, 8.0f, -1.0f, 1.0f);
    cornerTick (g, 8.0f, (float) kDesignH - 5.0f, 1.0f, -1.0f);
    cornerTick (g, (float) kDesignW - 8.0f, (float) kDesignH - 5.0f, -1.0f, -1.0f);

    // Rays live in the meter column only, and the meter clears its own
    // scale, bars and readouts so the lines stay out of the figures.
    const auto mb = meters_.getBounds().toFloat();
    const float ox = mb.getCentreX();
    const float oy = 36.0f;
    const auto box = juce::Rectangle<float> (mb.getX() + 8.0f, 12.0f, mb.getWidth() - 16.0f, (float) kHeroBot - 16.0f);
    g.saveState();
    for (auto clear : meters_.clearRects())
        g.excludeClipRegion (clear.translated (meters_.getX(), meters_.getY()));
    strokeRay (g, ox, oy, 36.0f, box, 820.0f);
    strokeRay (g, ox, oy, 144.0f, box, 820.0f);
    strokeRay (g, ox, oy, 66.0f, box, 560.0f);
    g.restoreState();
    g.setColour (deco().withAlpha (alpha::rayOrigin));
    g.fillEllipse (ox - 2.0f, oy - 2.0f, 4.0f, 4.0f);

    const auto leftTag = faceTag ("LEFT", matL_.getText());
    const auto rightTag = faceTag ("RIGHT", matR_.getText());
    paintTag (g, (float) kMargin + 2.0f, (float) kTagY, leftTag);
    const auto tagFont = font (10.5f, Weight::medium);
    const float rightW = 18.0f + textWidth (tagFont, rightTag);
    paintTag (g, (float) kDesignW - kMargin - rightW, (float) kTagY, rightTag);

    const auto nameFont = font (10.5f, Weight::semibold);
    const auto metaFont = font (10.5f, Weight::medium);
    const juce::String name ("FULL REFLECTION REVERB");
    const juce::String meta { juce::CharPointer_UTF8 (builtFormats()) };
    const float w1 = textWidth (nameFont, name) + 18.0f;
    const float w2 = textWidth (metaFont, meta) + 18.0f;
    const float x1 = (float) kDesignW - kMargin;
    const float xm = x1 - w2;
    const float x0 = xm - w1;
    const float y0 = 606.0f, y1 = 630.0f;
    titleBlockLeft_ = x0;
    g.setColour (deco().withAlpha (alpha::titleFrame));
    g.drawRect (x0, y0, x1 - x0, y1 - y0, 0.75f);
    g.drawLine (xm, y0, xm, y1, 0.75f);
    g.setColour (deco());
    g.setFont (nameFont);
    g.drawText (name, juce::Rectangle<float> (x0 + 8.0f, y0, w1 - 16.0f, y1 - y0),
                juce::Justification::centredLeft);
    g.setFont (metaFont);
    g.drawText (meta, juce::Rectangle<float> (xm, y0, w2, y1 - y0), juce::Justification::centred);
}

void FullReflectionReverbEditor::paintConsole (juce::Graphics& g)
{
    g.fillAll (background());
    titleBlockLeft_ = (float) kDesignW;

    if (decorate())
        paintBlueprint (g);

    g.setColour (primary());
    g.setFont (font (20.0f, Weight::semibold));
    g.drawText ("Full Reflection Reverb", kMargin, 12, 460, 26, juce::Justification::centredLeft);
    g.setColour (secondary());
    g.setFont (font (11.5f, Weight::regular));
    g.drawText (u8 ("ISM Early \xc2\xb7 Jot FDN Late"), kMargin, 38, 460, 16, juce::Justification::centredLeft);

    g.setFont (font (11.5f, Weight::medium));
    g.setColour (secondary());
    g.drawFittedText ("Theme", themeCaption_, juce::Justification::centredRight, 1, 1.0f);
    g.setColour (tertiary());
    g.drawText ("|", themePipeX_, 22, 12, 24, juce::Justification::centred);

    auto rule = [&] (int y, bool ticks)
    {
        g.setColour (hairline());
        g.drawLine ((float) kMargin, (float) y, (float) (kDesignW - kMargin), (float) y, 1.0f);
        if (ticks && decorate())
        {
            slash (g, (float) kMargin, (float) y);
            slash (g, (float) (kDesignW - kMargin), (float) y);
        }
    };
    rule (kHeaderLine, true);
    rule (kHeroBot, false);
    rule (kTabLine, true);

    g.setFont (font (11.5f, Weight::regular));
    g.setColour (secondary());
    g.drawFittedText (kTabNotes[tab_], { kMargin, kNoteY, kDesignW - 2 * kMargin, 18 },
                      juce::Justification::centredLeft, 1, 1.0f);

    rule (kFooterLine, false);
    paintFooter (g, kFooter);
}

void FullReflectionReverbEditor::paintFooter (juce::Graphics& g, juce::Rectangle<int> r)
{
    const float limit = decorate() ? titleBlockLeft_ - 12.0f : (float) (kDesignW - kMargin);
    auto line = juce::Rectangle<float> ((float) kMargin, (float) r.getY(),
                                        juce::jmax (0.0f, limit - (float) kMargin), (float) r.getHeight());

    const auto* h = shownHelp_;
    if (h == nullptr)
    {
        const auto f = font (11.0f, Weight::regular);
        const juce::String a (kHint1);
        const juce::String b { juce::CharPointer_UTF8 (kHint2) };
        g.setFont (f);
        g.setColour (secondary());
        const float w1 = textWidth (f, a);
        g.drawText (a, line.removeFromLeft (w1), juce::Justification::centredLeft);
        line.removeFromLeft (14.0f);
        g.setColour (tertiary());
        g.drawText (b, line, juce::Justification::centredLeft);
        return;
    }

    const auto nameFont = font (12.5f, Weight::semibold);
    g.setFont (nameFont);
    g.setColour (h->dim ? tertiary() : accent());
    const float nw = textWidth (nameFont, h->name) + 10.0f;
    g.drawText (h->name, line.removeFromLeft (nw), juce::Justification::centredLeft);

    const juce::String value = h->value ? h->value() : juce::String();
    if (value.isNotEmpty())
    {
        const auto vf = font (12.5f, Weight::medium);
        g.setFont (vf);
        g.setColour (primary());
        const float vw = textWidth (vf, value) + 14.0f;
        g.drawText (value, line.removeFromLeft (vw), juce::Justification::centredLeft);
    }

    juce::String sentence = h->sentence;
    if (h->target == &ceilBox_)
        sentence = u8 (fr::ceilingHonestyTooltip ((fr::CeilingType) juce::jmax (0, ceilBox_.getSelectedItemIndex())));
    g.setFont (font (11.5f, Weight::regular));
    g.setColour (secondary());
    g.drawFittedText (sentence, line.toNearestInt(), juce::Justification::centredLeft, 1, 1.0f);
}
