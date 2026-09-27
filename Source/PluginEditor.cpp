#include "PluginEditor.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanTypes.h"
#include "RoomSizePresets.h"

using namespace fr::ui;

namespace
{
    // Design units (100 %). Everything below is scaled by one transform.
    const juce::Rectangle<int> kHeader    { 12, 10, 1076, 44 };
    const juce::Rectangle<int> kHeroRow   { 12, 62, 1076, 236 };
    const juce::Rectangle<int> kTabPanel  { 12, 306, 1076, 286 };
    const juce::Rectangle<int> kFooter    { 12, 600, 1076, 30 };
    const juce::Rectangle<int> kPageBody  { 24, 374, 1052, 208 };
    constexpr int kTabY = 316, kTabH = 28, kTabW = 128, kTabGap = 8;
    constexpr int kNoteY = 350;

    constexpr int kHeroW = 200, kHeroSmallW = 176, kHeroGap = 12;

    const char* const kTabNames[] = { "Master", "Character", "Low", "Advanced", "Reflections" };

    // Page notes: one honest line each.
    const char* const kTabNotes[] = {
        "Tail shaping and output. There is no separate Late level: Early/Late sets the late share of the wet signal.",
        "Room geometry in metres and ceiling behaviour. Size loads room, positions and Wall Beta; it never writes RT60.",
        "Late T60 split at about 4 kHz. No separate bass EQ or bass-decay crossover exists in this engine.",
        "Image-source order, room depth, the early-to-late feed, and source / listener position in metres.",
        "Global Wall Beta, six face trims (effective beta = Wall Beta x trim / 0.98), face materials, early air absorption.",
    };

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
        g.setColour (hair());
        g.fillRect (x, y0, 1, y1 - y0);
    }

    void caption (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r,
                  juce::Justification j = juce::Justification::centredLeft)
    {
        g.setFont (font (11.0f, true));
        g.setColour (muted());
        g.drawFittedText (s, r, j, 1, 0.85f);
    }
}

FullReflectionReverbEditor::FullReflectionReverbEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p)
{
    setLookAndFeel (&look_);
    setResizable (false, false);
    setTitle ("Full Reflection Reverb");

    console_.setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);
    addAndMakeVisible (console_);

    setupHeader();
    setupHeroes();
    setupPages();

    layoutConsole();
    showTab (0);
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
                                          std::function<juce::String()> value, juce::Colour col)
{
    help_.push_back ({ &c, name, sentence, std::move (value), col });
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
    addHelp (k, k.title(), help, [&k] { return k.valueText(); }, accentColour (k.accent()));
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
    setupToggle (bypass_, console_, IDs::bypass, bypassAt_);
    addHelp (bypass_, "Bypass", "Passes the input through untouched. The meters show BYPASSED.",
             [this] { return juce::String (bypass_.getToggleState() ? "On" : "Off"); }, text());

    scaleBtn_.getProperties().set ("role", "header");
    scaleBtn_.onClick = [this] { showScaleMenu(); };
    console_.addAndMakeVisible (scaleBtn_);
    addHelp (scaleBtn_, "UI Size", "Editor size in fixed steps: 75, 100, 125 or 150 %.",
             [this] { return juce::String (scalePercent_) + " %"; }, text());
}

void FullReflectionReverbEditor::setupHeroes()
{
    auto hero = [this] (Knob& k, const char* id, Knob::Readout r, const juce::String& help)
    {
        k.attach (proc_.apvts, id, std::move (r), help);
        console_.addAndMakeVisible (k);
        addHelp (k, k.title(), help, [&k] { return k.valueText(); },
                 k.accent() == Accent::split ? text() : accentColour (k.accent()));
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
             nullptr, gold());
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
        addHelp (t, juce::String (kTabNames[i]) + " page", kTabNotes[i], nullptr, gold());
        console_.addChildComponent (pages_[i]);
    }

    // Master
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

    // Character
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
             [this] { return sizeBox_.getText(); }, gold());

    juce::StringArray shapes, ceilings;
    for (int i = 0; i < fr::kNumPlanShapes; ++i)
        shapes.add (u8 (fr::kPlanShapeLabels[i]));
    for (int i = 0; i < fr::kNumCeilingTypes; ++i)
        ceilings.add (u8 (fr::kCeilingTypeLabels[i]));
    setupCombo (shapeBox_, character, IDs::planShape, shapes, shapeAt_);
    setupCombo (ceilBox_, character, IDs::ceilingType, ceilings, ceilAt_);
    addHelp (shapeBox_, "Shape", "Plan shape used by the early-reflection geometry.",
             [this] { return shapeBox_.getText(); }, gold());
    help_.push_back ({ &ceilBox_, "Ceiling", {}, [this] { return ceilBox_.getText(); }, gold() });

    // Low
    auto& low = pages_[2];
    setupKnob (t60Lo_, low, IDs::t60Lo, fmt::times(),
               u8 ("Multiplies RT60 for the body band, below the ~4 kHz split. \xc3\x97" "1.00 = RT60."));
    setupKnob (t60Hi_, low, IDs::t60Hi, fmt::times(),
               u8 ("Multiplies RT60 for the air band above ~4 kHz, before HF Damping. \xc3\x97" "1.00 = RT60."));

    // Advanced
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
             [this] { return juce::String (randomize_.getToggleState() ? "On" : "Off"); }, gold());
    addHelp (binaural_, "Binaural (unused)", "Stored with the session only. The audio path in this build does not read it.",
             [this] { return juce::String (binaural_.getToggleState() ? "On" : "Off"); }, muted());

    // Reflections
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
                 [box] { return box->getText(); }, gold());
    }

    // Page decorations (captions, dividers). Local page coordinates.
    character.painter = [this] (juce::Graphics& g)
    {
        divider (g, 616, 12, 196);
        caption (g, "Size",    { 636, 30, 64, 26 });
        caption (g, "Shape",   { 636, 104, 64, 26 });
        caption (g, "Ceiling", { 636, 142, 64, 26 });
        g.setFont (font (11.5f));
        g.setColour (muted());
        g.drawFittedText (sizeHint(), { 704, 60, 348, 18 }, juce::Justification::centredLeft, 1, 0.85f);
    };
    low.painter = [] (juce::Graphics& g)
    {
        divider (g, 400, 12, 196);
        const juce::String lines[] = {
            u8 ("T60 Low multiplies RT60 for the body band (below the ~4 kHz split)."),
            u8 ("T60 High multiplies RT60 for the air band; HF Damping then shortens it further."),
            u8 ("\xc3\x97" "1.00 on both leaves the tail at the RT60 knob. Face materials add a small tilt."),
            "There is no dedicated bass control, so none is shown.",
        };
        g.setFont (font (12.0f));
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (i == 3 ? muted() : text());
            g.drawFittedText (lines[i], { 424, 52 + i * 26, 620, 20 }, juce::Justification::centredLeft, 1, 0.85f);
        }
    };
    adv.painter = [] (juce::Graphics& g)
    {
        divider (g, 440, 8, 204);
        g.setColour (hair());
        g.fillRect (0, 108, 1052, 1);
    };
    refl.painter = [] (juce::Graphics& g)
    {
        divider (g, 166, 8, 200);
        caption (g, "FACE TRIMS", { 182, 0, 300, 14 });
        for (int i = 0; i < 6; ++i)
            caption (g, "Material", { 182 + i * 145, 120, 145, 14 }, juce::Justification::centred);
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

void FullReflectionReverbEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = (float) juce::jlimit (0.0, 0.2, (now - lastTickMs_) * 0.001);
    lastTickMs_ = now;

    const bool bypassed = proc_.apvts.getRawParameterValue (IDs::bypass)->load() >= 0.5f;
    meters_.tick ({ proc_.peakIn(), proc_.peakOut(), proc_.peakEr(), proc_.peakLate() }, bypassed, dt);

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
    scaleBtn_.setBounds (kHeader.getRight() - 222, kHeader.getY() + 9, 96, 26);
    bypass_.setBounds (kHeader.getRight() - 114, kHeader.getY() + 9, 102, 26);

    // Top row: RT60 · Early/Late · meters · Scatter · Dry/Wet.
    const int cellH = Knob::cellHeight (Tier::hero);
    const int y = kHeroRow.getY() + (kHeroRow.getHeight() - cellH) / 2;
    int x = kHeroRow.getX() + 4;
    rt60_.setBounds (x, y, kHeroW, cellH);           x += kHeroW + kHeroGap;
    earlyLate_.setBounds (x, y, kHeroSmallW, cellH); x += kHeroSmallW + kHeroGap;
    const int meterRight = kHeroRow.getRight() - 4 - kHeroW - kHeroGap - kHeroSmallW - kHeroGap;
    meters_.setBounds (x, kHeroRow.getY() + 4, meterRight - x, kHeroRow.getHeight() - 8);
    x = meterRight + kHeroGap;
    scatter_.setBounds (x, y, kHeroSmallW, cellH);   x += kHeroSmallW + kHeroGap;
    dryWet_.setBounds (x, y, kHeroW, cellH);

    for (int i = 0; i < 5; ++i)
    {
        tabs_[i].setBounds (kTabPanel.getX() + 12 + i * (kTabW + kTabGap), kTabY, kTabW, kTabH);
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

    // Master: five primaries across the full width.
    {
        const int cellW = W / 5;
        row ({ &preDelay_, &hfDamp_, &output_, &modulation_, &stereoWidth_ },
             0, cellW, (H - Knob::cellHeight (Tier::primary)) / 2, Tier::primary);
    }

    // Character: four primaries left, preset / shape / ceiling menus right.
    {
        row ({ &roomW_, &roomH_, &focus_, &aim_ }, 0, 150,
             (H - Knob::cellHeight (Tier::primary)) / 2, Tier::primary);
        sizeBox_.setBounds (704, 30, 300, 26);
        shapeBox_.setBounds (704, 104, 300, 26);
        ceilBox_.setBounds (704, 142, 300, 26);
    }

    // Low: two primaries, explanation to the right.
    row ({ &t60Lo_, &t60Hi_ }, 20, 180, (H - Knob::cellHeight (Tier::primary)) / 2, Tier::primary);

    // Advanced: two rows of compacts.
    {
        const int cellW = 140;
        const int r1 = 10, r2 = 114;
        row ({ &order_, &roomD_, &inject_ }, 0, cellW, r1, Tier::compact);
        randomize_.setBounds (470, r1 + 20, 180, 28);
        binaural_.setBounds (470, r1 + 56, 180, 28);
        row ({ &srcX_, &srcY_, &srcZ_ }, 0, cellW, r2, Tier::compact);
        row ({ &lisX_, &lisY_, &lisZ_ }, 456, cellW, r2, Tier::compact);
    }

    // Reflections: global pair on the left, six faces with materials on the right.
    {
        wallBeta_.setBounds (0, 8, 150, Knob::cellHeight (Tier::compact));
        air_.setBounds (0, 112, 150, Knob::cellHeight (Tier::compact));
        Knob* faces[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
        juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
        for (int i = 0; i < 6; ++i)
        {
            const int x = 182 + i * 145;
            faces[i]->setBounds (x, 18, 145, Knob::cellHeight (Tier::compact));
            mats[i]->setBounds (x + 14, 136, 117, 24);
        }
    }
}

// ---------------------------------------------------------------------------
// Paint

void FullReflectionReverbEditor::paintConsole (juce::Graphics& g)
{
    const auto all = juce::Rectangle<int> (0, 0, kDesignW, kDesignH);
    g.fillAll (bg());
    g.setColour (bezel());
    g.drawRect (all.toFloat().reduced (3.5f), 1.0f);

    // Header plate.
    g.setColour (panel());
    g.fillRect (kHeader);
    g.setColour (hair());
    g.drawRect (kHeader, 1);
    g.setColour (text());
    g.setFont (font (20.0f, true));
    g.drawText ("Full Reflection Reverb", kHeader.getX() + 16, kHeader.getY() + 4, 420, 24,
                juce::Justification::centredLeft);
    g.setColour (gold());
    g.setFont (font (11.5f));
    g.drawText (u8 ("ISM Early \xc2\xb7 Jot FDN Late"), kHeader.getX() + 16, kHeader.getY() + 27, 420, 14,
                juce::Justification::centredLeft);

    // Tab panel.
    g.setColour (panel());
    g.fillRect (kTabPanel);
    g.setColour (hair());
    g.drawRect (kTabPanel, 1);
    g.fillRect (kTabPanel.getX() + 12, kTabY + kTabH, kTabPanel.getWidth() - 24, 1);
    g.setFont (font (12.0f));
    g.setColour (muted());
    g.drawFittedText (kTabNotes[tab_], { kTabPanel.getX() + 12, kNoteY, kTabPanel.getWidth() - 24, 18 },
                      juce::Justification::centredLeft, 1, 0.85f);

    paintFooter (g, kFooter);
}

void FullReflectionReverbEditor::paintFooter (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (panel());
    g.fillRect (r);
    g.setColour (hair());
    g.drawRect (r, 1);

    auto line = r.reduced (12, 0).toFloat();
    const auto* h = shownHelp_;
    if (h == nullptr)
    {
        g.setFont (font (12.0f));
        g.setColour (muted());
        g.drawText (u8 ("Hover a control for its value and what it does.  Drag vertically \xc2\xb7 Shift-drag fine "
                        "\xc2\xb7 Mouse wheel \xc2\xb7 Double-click resets to default."),
                    line, juce::Justification::centredLeft);
        return;
    }

    const auto nameFont = font (12.5f, true);
    g.setFont (nameFont);
    g.setColour (h->colour);
    const float nw = textWidth (nameFont, h->name) + 10.0f;
    g.drawText (h->name, line.removeFromLeft (nw), juce::Justification::centredLeft);

    const juce::String value = h->value ? h->value() : juce::String();
    if (value.isNotEmpty())
    {
        const auto vf = font (12.5f);
        g.setFont (vf);
        g.setColour (text());
        const float vw = textWidth (vf, value) + 14.0f;
        g.drawText (value, line.removeFromLeft (vw), juce::Justification::centredLeft);
    }

    juce::String sentence = h->sentence;
    if (h->target == &ceilBox_)
        sentence = u8 (fr::ceilingHonestyTooltip ((fr::CeilingType) juce::jmax (0, ceilBox_.getSelectedItemIndex())));
    g.setFont (font (12.0f));
    g.setColour (muted());
    g.drawFittedText (sentence, line.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
}
