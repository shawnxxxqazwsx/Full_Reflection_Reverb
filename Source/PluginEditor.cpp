#include "PluginEditor.h"
#include "SourceScenePanel.h"
#include "FactoryPresets.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanTypes.h"
#include "RoomSizePresets.h"

using namespace fr::ui;

namespace
{
    constexpr int kTabCount = 4;
    const char* const kTabNames[] = { "Master", "Character", "Advanced", "Reflections" };
    constexpr int kLedX[] = { 62, 146, 236, 320 };

    const char* const kTabNotes[] = {
        "Tail shaping and the two decay bands. Early and Late are level trims in dB. T60 Low/High multiply RT60 below and above about 4 kHz. No bass EQ.",
        "Room width, height and depth in metres, and ceiling behaviour. Size loads room, positions and Wall Beta; it never writes RT60.",
        "Image-source order, the early-to-late feed, and source / listener position. Drag the plan for X and Y; the height knobs set Z.",
        "Six face trims (effective beta = Wall Beta x trim / 0.98), per-face materials, one control that sets every face, global Wall Beta and early air absorption.",
    };

    const juce::Rectangle<int> kFooter { 0, 608, kDesignW, 32 };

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

    void groupRule (juce::Graphics& g, float x0, float x1, float y, const juce::String& title = {})
    {
        g.setColour (text().withAlpha (0.55f));
        if (title.isEmpty())
        {
            g.drawLine (x0, y, x1, y, 1.2f);
            return;
        }
        auto f = font (11.0f, Weight::bold, Family::display).withExtraKerningFactor (2.2f / 11.0f);
        const float tw = textWidth (f, title);
        const float mid = (x0 + x1) * 0.5f;
        const float gap = tw * 0.5f + 12.0f;
        g.drawLine (x0, y, mid - gap, y, 1.2f);
        g.drawLine (mid + gap, y, x1, y, 1.2f);
        g.setFont (f);
        g.setColour (text());
        g.drawText (title, juce::Rectangle<float> (mid - gap, y - 8.0f, gap * 2.0f, 16.0f),
                    juce::Justification::centred, false);
    }

    void brandMark (juce::Graphics& g)
    {
        constexpr float cx = 24.0f, cy = 17.0f;
        g.setColour (accent());
        g.fillEllipse (cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
        // Arcs open to the right: math −52°..+52° from east → JUCE 38°..142°.
        const float a0 = juce::degreesToRadians (38.0f);
        const float a1 = juce::degreesToRadians (142.0f);
        juce::Path arcs;
        arcs.addCentredArc (cx, cy, 12.5f, 12.5f, 0.0f, a0, a1, true);
        arcs.addCentredArc (cx, cy, 17.0f, 17.0f, 0.0f, a0, a1, true);
        g.strokePath (arcs, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }
}

FullReflectionReverbEditor::FullReflectionReverbEditor (FullReflectionReverbProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p), plan_ (p)
{
    setLookAndFeel (&look_);
    setResizable (false, false);
    setTitle ("Lumora Veil");

    console_.setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);
    addAndMakeVisible (console_);

    setupHeader();
    setupFixed();
    setupPages();
    for (auto& page : pages_)
        page.toBack();

    layoutConsole();
    showTab (0);
    setUiScalePercent (lastScalePercent);

    lastTickMs_ = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

FullReflectionReverbEditor::~FullReflectionReverbEditor()
{
    stopTimer();
    sourcesWindow_.reset();
    for (auto& t : tabs_)
        t.removeKeyListener (this);
    setLookAndFeel (nullptr);
}

// ---------------------------------------------------------------------------
// Setup

void FullReflectionReverbEditor::addHelp (juce::Component& c, const juce::String& name,
                                          const juce::String& sentence,
                                          std::function<juce::String()> value)
{
    help_.push_back ({ &c, name, sentence, std::move (value) });
    if (c.getHelpText().isEmpty())
        c.setHelpText (sentence);
    if (c.getTitle().isEmpty())
        c.setTitle (name);
}

void FullReflectionReverbEditor::setupKnob (Knob& k, juce::Component& parent, const char* id,
                                            Knob::Readout readout, const juce::String& help)
{
    k.attach (proc_.apvts, id, std::move (readout), help);
    parent.addAndMakeVisible (k);
    addHelp (k, k.title(), help, [&k] { return k.valueText(); });
}

void FullReflectionReverbEditor::setupCombo (juce::ComboBox& box, juce::Component& parent, const char* id,
                                             const juce::StringArray& items,
                                             std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& at)
{
    box.clear (juce::dontSendNotification);
    for (int i = 0; i < items.size(); ++i)
        box.addItem (items[i], i + 1);
    box.setJustificationType (juce::Justification::centredLeft);
    parent.addAndMakeVisible (box);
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
    bypass_.getProperties().set ("role", "bypass");
    addHelp (bypass_, "Bypass", "Passes the input through untouched.",
             [this] { return juce::String (bypass_.getToggleState() ? "On" : "Off"); });

    scaleBtn_.getProperties().set ("role", "header");
    scaleBtn_.onClick = [this] { showScaleMenu(); };
    presetBox_.setTextWhenNothingSelected ("Preset");
    presetBox_.setJustificationType (juce::Justification::centredLeft);
    for (int i = 0; i < fr::kNumFactoryPresets; ++i)
        presetBox_.addItem (fr::kFactoryPresets[i].name, i + 1);
    presetBox_.setSelectedId (proc_.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox_.onChange = [this]
    {
        const int id = presetBox_.getSelectedId();
        if (id > 0)
            proc_.setCurrentProgram (id - 1);
    };
    console_.addAndMakeVisible (presetBox_);
    addHelp (presetBox_, "Preset",
             "Factory preset. Loads geometry and the knobs the engine already has. It does not add a new reverb type.",
             [this] { return presetBox_.getText(); });

    sourcesBtn_.setButtonText("Sources");console_.addAndMakeVisible(sourcesBtn_);
    sourcesBtn_.onClick=[this]{if(!sourcesWindow_)sourcesWindow_=std::make_unique<SourceSceneWindow>(proc_);else{sourcesWindow_->setVisible(true);sourcesWindow_->toFront(true);}};
    addHelp(sourcesBtn_,"Sources","Add independently routed physical point sources. Old sessions retain legacy input until this mode is enabled.",nullptr);
    console_.addAndMakeVisible (scaleBtn_);
    addHelp (scaleBtn_, "UI Size", "Editor size in fixed steps: 75, 100, 125, 150 or 200 %.",
             [this] { return juce::String (scalePercent_) + " %"; });
}

void FullReflectionReverbEditor::setupFixed()
{
    auto fixed = [this] (Knob& k, const char* id, Knob::Readout r, const juce::String& help)
    {
        k.attach (proc_.apvts, id, std::move (r), help);
        console_.addAndMakeVisible (k);
        addHelp (k, k.title(), help, [&k] { return k.valueText(); });
    };

    fixed (rt60_, IDs::rt60, fmt::seconds(),
           "Late decay time of the body band. Size presets never change it.");
    fixed (early_, IDs::earlyLevel, fmt::dB(),
           "Early reflection level. 0 dB is unity on that bus, after the stored Early/Late balance.");
    fixed (late_, IDs::lateLevel, fmt::dB(),
           "Late tail level. 0 dB is unity on that bus, after the stored Early/Late balance.");
    fixed (scatter_, IDs::scatter, fmt::percent(),
           "Scatter s: early reflections keep (1 - s) of their energy and the late tank takes s.");
    fixed (dryWet_, IDs::dryWet, fmt::percent(),
           "Dry input versus reverb. 0 % is dry only, 100 % is wet only.");
    fixed (output_, IDs::outputGain, fmt::dB(),
           "Output gain on the whole output, dry and wet. Bipolar around 0 dB.");

    console_.addAndMakeVisible (meters_);
    addHelp (meters_, "Meters",
             "Sample peak in dBFS. Attack 5 ms, release 300 ms, peak hold 1.5 s. ER and LATE are the early and late buses before the Early/Late and Dry/Wet mix.",
             nullptr);
}

void FullReflectionReverbEditor::setupPages()
{
    for (int i = 0; i < kTabCount; ++i)
    {
        auto& page = pages_[i];
        page.setInterceptsMouseClicks (false, true);
        console_.addChildComponent (page);

        auto& t = tabs_[i];
        t.setButtonText (kTabNames[i]);
        t.getProperties().set ("role", "tab");
        t.setRadioGroupId (0x7ab5);
        t.setClickingTogglesState (true);
        t.setWantsKeyboardFocus (true);
        t.addKeyListener (this);
        t.onClick = [this, i] { showTab (i); };
        console_.addAndMakeVisible (t);
        addHelp (t, juce::String (kTabNames[i]) + " page", kTabNotes[i], nullptr);
    }

    auto& master = pages_[0];
    setupKnob (preDelay_,    master, IDs::preDelay,   fmt::ms(),
               "Wet pre-delay, added before the early/late handoff.");
    setupKnob (hfDamp_,      master, IDs::hfDamping,  fmt::percent(),
               "Shortens the late air band (above about 4 kHz). 0 % lets the air band follow RT60.");
    setupKnob (modulation_,  master, IDs::modulation, fmt::percent(),
               "Slow delay-line modulation in the late tank. 0 % keeps the lines static.");
    setupKnob (stereoWidth_, master, IDs::lateWidth,  fmt::ratioPercent(),
               "Stereo width of the late field (Side, speaker bed, HOA Y). Not the room width.");
    setupKnob (t60Lo_, master, IDs::t60Lo, fmt::times(),
               u8 ("Multiplies RT60 for the body band, below the ~4 kHz split. \xc3\x97" "1.00 leaves that band at RT60. No dedicated bass EQ."));
    setupKnob (t60Hi_, master, IDs::t60Hi, fmt::times(),
               u8 ("Multiplies RT60 for the air band above ~4 kHz, before HF Damping. \xc3\x97" "1.00 leaves that band at RT60. No dedicated bass EQ."));

    auto& character = pages_[1];
    setupKnob (roomW_, character, IDs::roomWidth,    fmt::metres(), "Room width in metres.");
    setupKnob (roomH_, character, IDs::roomHeight,   fmt::metres(), "Room height in metres.");
    setupKnob (roomD_, character, IDs::roomDepth,    fmt::metres(), "Room depth in metres.");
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
    help_.push_back ({ &ceilBox_, "Ceiling", {}, [this] { return ceilBox_.getText(); } });
    if (ceilBox_.getHelpText().isEmpty())
        ceilBox_.setHelpText ("Ceiling type used by the early-reflection geometry.");

    auto& adv = pages_[2];
    setupKnob (order_,  adv, IDs::ismOrder,  fmt::integer(), "Highest image-source reflection order (2 to 5) for the early field.");
    setupKnob (inject_, adv, IDs::fdnInject, fmt::times(),
               u8 ("Scales the early-to-late feed into the FDN. \xc3\x97" "1.00 is the documented 0.16 inject."));
    adv.addAndMakeVisible (plan_);
    addHelp (plan_, "Plan",
             "Top-down source and listener. Drag moves X and Y. Shift drags at 1/5. Double-click resets that point. Arrows nudge; Tab switches source and listener.",
             [this]
             {
                 auto n = [this] (const char* id)
                 {
                     return juce::String (proc_.apvts.getRawParameterValue (id)->load(), 2);
                 };
                 return "Src " + n (IDs::srcX) + " " + n (IDs::srcY)
                      + "  Lis " + n (IDs::lisX) + " " + n (IDs::lisY);
             });
    setupKnob (srcZ_, adv, IDs::srcZ, fmt::metres(), "Source height in metres (Src Z).");
    setupKnob (lisZ_, adv, IDs::lisZ, fmt::metres(), "Listener height in metres (Lis Z).");
    setupToggle (randomize_, adv, IDs::randomizeIsm, randomizeAt_);
    addHelp (randomize_, "Randomize ISM",
             "Small jitter of image-source positions to break up sweeping echoes. Not Scatter.",
             [this] { return juce::String (randomize_.getToggleState() ? "On" : "Off"); });

    auto& refl = pages_[3];
    setupKnob (wallBeta_, refl, IDs::wallBeta, fmt::beta(),
               "Global wall reflection coefficient. Closer to 1 is more reflective; scales all six faces.");
    setupKnob (air_, refl, IDs::airAbsorption, fmt::perMetre(),
               "Per-metre air absorption on early reflection paths. 0 bypasses it.");

    struct Face
    {
        Knob* k;
        const char* id;
        juce::ComboBox* m;
        const char* matId;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>* at;
        const char* name;
    };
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

    allWalls_.setTextWhenNothingSelected ("Set all walls");
    allWalls_.setJustificationType (juce::Justification::centredLeft);
    for (int i = 0; i < mats.size(); ++i)
        allWalls_.addItem (mats[i], i + 1);
    allWalls_.onChange = [this]
    {
        const int id = allWalls_.getSelectedId();
        if (id < 1)
            return;
        proc_.setAllFaceMaterials (id - 1);
        allWalls_.setSelectedId (0, juce::dontSendNotification);
    };
    refl.addAndMakeVisible (allWalls_);
    addHelp (allWalls_, "All Walls",
             "Sets every face material at once. The six face menus stay and can still differ.",
             [this] { return allWalls_.getText(); });

    master.painter = [] (juce::Graphics& g)
    {
        groupRule (g, 36.0f, 352.0f, 348.0f, "TAIL");
        groupRule (g, 36.0f, 352.0f, 590.0f);
        groupRule (g, 404.0f, 696.0f, 402.0f, "T60");
    };
    character.painter = [] (juce::Graphics& g)
    {
        groupRule (g, 36.0f, 352.0f, 266.0f, "ROOM");
        groupRule (g, 36.0f, 352.0f, 428.0f, "CEILING");
        groupRule (g, 404.0f, 696.0f, 402.0f, "MODEL");
        g.setFont (font (11.0f, Weight::medium));
        g.setColour (text2());
        const char* labels[] = { "Size", "Shape", "Ceiling" };
        const int ys[] = { 438, 490, 542 };
        for (int i = 0; i < 3; ++i)
            g.drawText (labels[i], 404, ys[i], 58, 24, juce::Justification::centredLeft, false);
    };
    adv.painter = [] (juce::Graphics& g)
    {
        groupRule (g, 404.0f, 696.0f, 402.0f, "ENGINE");
    };
    refl.painter = [] (juce::Graphics& g)
    {
        groupRule (g, 36.0f, 352.0f, 266.0f, "FACES");
        groupRule (g, 404.0f, 696.0f, 402.0f, "WALL");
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
}

void FullReflectionReverbEditor::showTab (int index)
{
    tab_ = juce::jlimit (0, kTabCount - 1, index);
    for (int i = 0; i < kTabCount; ++i)
    {
        tabs_[i].setToggleState (i == tab_, juce::dontSendNotification);
        pages_[i].setVisible (i == tab_);
    }
    placeSharedKnobs();
    console_.repaint();
}

bool FullReflectionReverbEditor::keyPressed (const juce::KeyPress& key, juce::Component* origin)
{
    int index = -1;
    for (int i = 0; i < kTabCount; ++i)
        if (origin == &tabs_[i])
            index = i;
    if (index < 0)
        return false;

    int next = index;
    if (key == juce::KeyPress::leftKey)       next = juce::jmax (0, index - 1);
    else if (key == juce::KeyPress::rightKey) next = juce::jmin (kTabCount - 1, index + 1);
    else if (key == juce::KeyPress::homeKey)  next = 0;
    else if (key == juce::KeyPress::endKey)   next = kTabCount - 1;
    else                                      return false;

    showTab (next);
    tabs_[next].grabKeyboardFocus();
    return true;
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

    const bool physicalSources = proc_.sourceSceneEnabled() && proc_.getTotalNumOutputChannels()==2;
    srcZ_.setEnabled (! physicalSources);
    const juce::String sourceHeightHelp = physicalSources
        ? "Edit each source height in Sources. This legacy single-source control is inactive."
        : "Source height in metres (Src Z).";
    srcZ_.setHelpText (sourceHeightHelp);
    for (auto& item : help_) if (item.target == &srcZ_) item.sentence = sourceHeightHelp;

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
    sourcesBtn_.setBounds(504,6,104,22);
    presetBox_.setBounds (620, 6, 236, 22);
    scaleBtn_.setBounds (868, 6, 94, 22);
    bypass_.setBounds (972, 6, 104, 22);

    placeSharedKnobs();
    rt60_.place (550, 226);
    dryWet_.place (846, 516);
    output_.place (966, 516);
    meters_.setBounds (736, 58, 340, 372);

    for (int i = 0; i < kTabCount; ++i)
    {
        tabs_[i].setBounds (kLedX[i] - 40, 58, 80, 52);
        pages_[i].setBounds (0, 0, kDesignW, kDesignH);
    }

    preDelay_.place (264, 204);
    hfDamp_.place (114, 450);
    modulation_.place (264, 396);
    stereoWidth_.place (264, 504);
    t60Lo_.place (482, 488);
    t60Hi_.place (618, 488);

    roomW_.place (82, 328);
    roomH_.place (194, 328);
    roomD_.place (306, 328);
    focus_.place (130, 490);
    aim_.place (258, 490);
    sizeBox_.setBounds (466, 438, 228, 24);
    shapeBox_.setBounds (466, 490, 228, 24);
    ceilBox_.setBounds (466, 542, 228, 24);

    plan_.setBounds (30, 124, 328, 322);
    srcZ_.place (118, 510);
    lisZ_.place (270, 510);
    order_.place (487, 462, 502);
    inject_.place (613, 462, 502);
    randomize_.setBounds (430, 554, 240, 28);

    const int faceX[] = { 81, 194, 307 };
    const int faceY[] = { 322, 322, 322, 476, 476, 476 };
    Knob* faces[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
    juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
    for (int i = 0; i < 6; ++i)
    {
        const int col = i % 3;
        faces[i]->place (faceX[col], faceY[i]);
        mats[i]->setBounds (faceX[col] - 48, faceY[i] == 322 ? 394 : 548, 96, 24);
    }
    allWalls_.setBounds (36, 576, 316, 24);

    wallBeta_.place (482, 488);
    air_.place (618, 488);
}

void FullReflectionReverbEditor::placeSharedKnobs()
{
    const bool advanced = tab_ == 2;
    early_.setVisible (! advanced);
    late_.setVisible (! advanced);
    scatter_.setVisible (! advanced);
    if (tab_ == 0)
    {
        scatter_.place (114, 150);
        early_.place (56, 258);
        late_.place (168, 258);
    }
    else
    {
        early_.place (70, 162);
        late_.place (182, 162);
        scatter_.place (300, 162);
    }
}

// ---------------------------------------------------------------------------
// Paint

void FullReflectionReverbEditor::paintConsole (juce::Graphics& g)
{
    g.fillAll (faceplate());
    g.setColour (hdr());
    g.fillRect (0, 0, kDesignW, 34);

    g.setColour (text2().withAlpha (0.20f));
    g.drawLine (378.0f, 66.0f, 378.0f, 612.0f, 1.0f);
    g.drawLine (722.0f, 66.0f, 722.0f, 612.0f, 1.0f);

    brandMark (g);

    {
        auto f = font (21.0f, Weight::light, Family::display).withExtraKerningFactor (2.6f / 21.0f);
        g.setFont (f);
        g.setColour (text());
        g.drawText ("Lumora Veil", 430, 63, 240, 22, juce::Justification::centred, false);
        g.setColour (text2().withAlpha (0.45f));
        g.drawLine (470.0f, 94.0f, 630.0f, 94.0f, 1.0f);
    }

    groupRule (g, 748.0f, 1064.0f, 456.0f, "MIX");
    paintFooter (g, kFooter);
}

void FullReflectionReverbEditor::paintFooter (juce::Graphics& g, juce::Rectangle<int> r)
{
    const auto* h = shownHelp_;
    if (h == nullptr)
        return;

    g.setColour (hdr().withAlpha (0.94f));
    g.fillRect (r);

    auto row = r.reduced (16, 6);
    const auto nameFont = font (11.0f, Weight::medium);
    g.setFont (nameFont);
    g.setColour (hdrText());
    const int nw = (int) std::ceil (textWidth (nameFont, h->name)) + 10;
    g.drawFittedText (h->name, row.removeFromLeft (juce::jmin (nw, row.getWidth())),
                      juce::Justification::centredLeft, 1, 1.0f);

    const juce::String value = h->value ? h->value() : juce::String();
    if (value.isNotEmpty())
    {
        const auto vf = font (11.0f, Weight::semibold);
        g.setFont (vf);
        g.setColour (hdrText());
        const int vw = (int) std::ceil (textWidth (vf, value)) + 12;
        g.drawFittedText (value, row.removeFromLeft (juce::jmin (vw, row.getWidth())),
                          juce::Justification::centredLeft, 1, 1.0f);
    }

    juce::String sentence = h->sentence;
    if (h->target == &ceilBox_)
        sentence = u8 (fr::ceilingHonestyTooltip ((fr::CeilingType) juce::jmax (0, ceilBox_.getSelectedItemIndex())));
    g.setFont (font (11.0f, Weight::semibold));
    g.setColour (hdrText2());
    g.drawFittedText (sentence, row, juce::Justification::centredLeft, 1, 1.0f);
}
