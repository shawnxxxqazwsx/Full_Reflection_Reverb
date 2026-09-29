#include "PluginEditor.h"
#include "FanWrapPresets.h"
#include "Materials.h"
#include "PlanTypes.h"
#include "RoomSizePresets.h"

using namespace fr::ui;

namespace
{
    // Design units (100 %). Everything below is scaled by one transform.
    constexpr int kHeaderRule = 64;
    constexpr int kHeroTop    = 68;
    constexpr int kHeroBot    = 292;
    constexpr int kTabY       = 300;
    constexpr int kTabH       = 28;
    constexpr int kNoteY      = 336;
    constexpr int kNoteH      = 18;
    constexpr int kPageX      = 24;
    constexpr int kPageY      = 358;
    constexpr int kPageW      = 1052;
    constexpr int kPageH      = 224;
    constexpr int kFooterY    = 586;
    constexpr int kFooterH    = 54;

    const juce::Rectangle<int> kFooter { 0, kFooterY, kDesignW, kFooterH };

    constexpr int kTabCount = 4;
    const char* const kTabNames[] = { "Master", "Character", "Advanced", "Reflections" };

    // One honest caption per page. T60 band notes live on Master (the Low tab is gone).
    const char* const kTabNotes[] = {
        "Tail shaping, decay bands and output. T60 Low/High multiply RT60 below and above about 4 kHz. No separate Late level or bass EQ.",
        "Room width, height and depth in metres, and ceiling behaviour. Size loads room, positions and Wall Beta; it never writes RT60.",
        "Image-source order, the early-to-late feed, and source / listener position in metres.",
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

    int knobH()
    {
        return ConsoleKnob::cellHeight (Tier::compact);
    }

    // Two bands fill the page: heading, then a row of Ø56 knobs, then the same again.
    struct Bands { int head1, row1, head2, row2; };
    Bands bands()
    {
        const int kh = knobH();
        Bands b;
        b.head1 = 0;
        b.row1 = 16;
        b.head2 = b.row1 + kh + 2;
        b.row2 = b.head2 + 16;
        return b;
    }

    float textWidth (const juce::Font& f, const juce::String& s)
    {
        return juce::GlyphArrangement::getStringWidth (f, s);
    }

    void sectionHeading (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title)
    {
        auto f = font (10.0f, Weight::semibold).withExtraKerningFactor (0.09f);
        g.setFont (f);
        g.setColour (text2());
        const int tw = juce::jmin (area.getWidth(), (int) std::ceil (textWidth (f, title)) + 1);
        g.drawText (title, area.getX(), area.getY(), juce::jmax (tw, 1), area.getHeight(),
                    juce::Justification::centredLeft, false);

        const float x0 = (float) area.getX() + (float) tw + 8.0f;
        const float x1 = (float) area.getRight() - 6.0f;
        const float y = (float) area.getCentreY();
        if (x1 - x0 < 10.0f)
            return;
        g.setColour (line());
        g.drawLine (x0, y, x1, y, 1.0f);
        g.setColour (tickMark());
        g.drawLine (x1, y, x1 + 5.0f, y - 5.0f, 1.0f);
    }

    void dimensionRule (juce::Graphics& g, float x0, float x1, float y)
    {
        g.setColour (line());
        g.drawLine (x0, y, x1, y, 1.0f);
        g.setColour (tickMark());
        g.drawLine (x0, y, x0 - 5.0f, y - 5.0f, 1.0f);
        g.drawLine (x1, y, x1 + 5.0f, y - 5.0f, 1.0f);
    }

    void vRule (juce::Graphics& g, float x, float y0, float y1)
    {
        g.setColour (line());
        g.drawLine (x, y0, x, y1, 1.0f);
    }

    void regTick (juce::Graphics& g, float x, float y, float sx, float sy)
    {
        g.setColour (tickMark());
        g.drawLine (x, y, x + 8.0f * sx, y, 1.0f);
        g.drawLine (x, y, x, y + 8.0f * sy, 1.0f);
    }

    struct MasterG { int head1, row1, head2, row2, tailW, decayW, outX, outW, ruleX; };
    MasterG masterGeom()
    {
        const auto b = bands();
        MasterG m;
        m.head1 = b.head1;
        m.row1 = b.row1;
        m.head2 = b.head2;
        m.row2 = b.row2;
        m.tailW = kPageW / 4;
        m.ruleX = (kPageW * 2) / 3;
        m.decayW = m.ruleX / 2;
        m.outX = m.ruleX + 18;
        m.outW = kPageW - m.outX;
        return m;
    }

    struct CharG
    {
        int head1, row1, head2, row2, geoW, ceilW, ruleX;
        int labX, labW, boxX, boxW, boxH, boxDy, hintY;
    };
    CharG charGeom()
    {
        const auto b = bands();
        CharG c;
        c.head1 = b.head1;
        c.row1 = b.row1;
        c.head2 = b.head2;
        c.row2 = b.row2;
        c.geoW = kPageW / 3;
        c.ruleX = (kPageW * 5) / 9;
        c.ceilW = c.ruleX / 2;
        c.labX = c.ruleX + 18;
        c.labW = 72;
        c.boxX = c.labX + c.labW;
        c.boxW = kPageW - c.boxX;
        c.boxH = 24;
        c.boxDy = 26;
        c.hintY = c.row2 + c.boxDy * 3;
        return c;
    }

    struct AdvG
    {
        int head1, row1, head2, row2, engW, toggleX, toggleY, toggleW;
        int mid, srcW, lisX, lisW, binX, binY, binW, binH;
    };
    AdvG advGeom()
    {
        const auto b = bands();
        const int kh = knobH();
        AdvG a;
        a.head1 = b.head1;
        a.row1 = b.row1;
        a.head2 = b.head2;
        a.row2 = b.row2;
        a.engW = kPageW / 3;
        a.toggleX = a.engW * 2 + 8;
        a.toggleW = kPageW - a.toggleX;
        a.toggleY = a.row1 + (kh - 34) / 2;
        a.mid = 500;
        a.binW = 156;
        a.binH = 22;
        a.binX = kPageW - a.binW;
        a.binY = a.row2 + kh - a.binH;
        a.lisX = a.mid + 14;
        a.lisW = (a.binX - 12 - a.lisX) / 3;
        a.srcW = (a.mid - 8) / 3;
        return a;
    }

    struct ReflG { int wallW, rule, faceX, faceW, row1, row2, matY, matH; };
    ReflG reflGeom()
    {
        const int kh = knobH();
        ReflG r;
        r.wallW = 176;
        r.rule = 186;
        r.faceX = 200;
        r.faceW = (kPageW - r.faceX) / 6;
        r.row1 = 16;
        r.row2 = r.row1 + kh + 6;
        r.matH = 28;
        r.matY = r.row2 + 22;
        return r;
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
    addHelp (k, k.title(), help, [&k] { return k.valueText(); }, accent());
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
    bypass_.getProperties().set ("role", "bypass");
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
        addHelp (k, k.title(), help, [&k] { return k.valueText(); }, accent());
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
             nullptr, accent());
}

void FullReflectionReverbEditor::setupPages()
{
    for (int i = 0; i < kTabCount; ++i)
    {
        auto& t = tabs_[i];
        t.setButtonText (kTabNames[i]);
        t.getProperties().set ("role", "tab");
        t.setRadioGroupId (0x7ab5);
        t.onClick = [this, i] { showTab (i); };
        console_.addAndMakeVisible (t);
        addHelp (t, juce::String (kTabNames[i]) + " page", kTabNotes[i], nullptr, accent());
        console_.addChildComponent (pages_[i]);
    }

    // Master — TAIL + DECAY BANDS + OUTPUT.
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
    setupKnob (t60Lo_, master, IDs::t60Lo, fmt::times(),
               u8 ("Multiplies RT60 for the body band, below the ~4 kHz split. \xc3\x97" "1.00 leaves that band at RT60. No dedicated bass EQ."));
    setupKnob (t60Hi_, master, IDs::t60Hi, fmt::times(),
               u8 ("Multiplies RT60 for the air band above ~4 kHz, before HF Damping. \xc3\x97" "1.00 leaves that band at RT60. No dedicated bass EQ."));

    // Character — GEOMETRY (width, height, depth) + CEILING menus.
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
             [this] { return sizeBox_.getText(); }, accent());

    juce::StringArray shapes, ceilings;
    for (int i = 0; i < fr::kNumPlanShapes; ++i)
        shapes.add (u8 (fr::kPlanShapeLabels[i]));
    for (int i = 0; i < fr::kNumCeilingTypes; ++i)
        ceilings.add (u8 (fr::kCeilingTypeLabels[i]));
    setupCombo (shapeBox_, character, IDs::planShape, shapes, shapeAt_);
    setupCombo (ceilBox_, character, IDs::ceilingType, ceilings, ceilAt_);
    addHelp (shapeBox_, "Shape", "Plan shape used by the early-reflection geometry.",
             [this] { return shapeBox_.getText(); }, accent());
    help_.push_back ({ &ceilBox_, "Ceiling", {}, [this] { return ceilBox_.getText(); }, accent() });

    // Advanced — ENGINE / SOURCE / LISTENER. Depth is on Character. Binaural stays dimmed, bottom-right.
    auto& adv = pages_[2];
    setupKnob (order_,  adv, IDs::ismOrder,  fmt::integer(), "Highest image-source reflection order (2 to 5) for the early field.");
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
    binaural_.getProperties().set ("role", "dim");
    addHelp (randomize_, "Randomize ISM", "Small jitter of image-source positions to break up sweeping echoes. Not Scatter.",
             [this] { return juce::String (randomize_.getToggleState() ? "On" : "Off"); }, accent());
    addHelp (binaural_, "Binaural (unused)", "Stored with the session only. The audio path in this build does not read it.",
             [this] { return juce::String (binaural_.getToggleState() ? "On" : "Off"); }, text3());

    // Reflections — WALL / FACE TRIMS / FACE MATERIAL (v2-5 arrangement, v2-4 colour).
    auto& refl = pages_[3];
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
                 [box] { return box->getText(); }, accent());
    }

    master.painter = [] (juce::Graphics& g)
    {
        const auto m = masterGeom();
        sectionHeading (g, { 0, m.head1, kPageW, 14 }, "TAIL");
        sectionHeading (g, { 0, m.head2, m.ruleX - 10, 14 }, "DECAY BANDS");
        sectionHeading (g, { m.outX, m.head2, m.outW, 14 }, "OUTPUT");
        vRule (g, (float) m.ruleX, (float) m.row2 + 6.0f, (float) (m.row2 + knobH() - 8));
    };

    character.painter = [this] (juce::Graphics& g)
    {
        const auto c = charGeom();
        sectionHeading (g, { 0, c.head1, kPageW, 14 }, "GEOMETRY");
        sectionHeading (g, { 0, c.head2, c.ruleX - 10, 14 }, "CEILING");
        vRule (g, (float) c.ruleX, (float) c.row2 + 4.0f, (float) (c.row2 + knobH() - 6));
        const char* labels[] = { "Size", "Shape", "Ceiling" };
        g.setFont (font (11.0f, Weight::medium));
        g.setColour (text2());
        for (int i = 0; i < 3; ++i)
            g.drawText (labels[i], c.labX, c.row2 + i * c.boxDy, c.labW, c.boxH,
                        juce::Justification::centredLeft);
        g.setFont (font (11.0f, Weight::regular));
        g.setColour (text3());
        g.drawFittedText (sizeHint(), { c.labX, c.hintY, kPageW - c.labX, 16 },
                          juce::Justification::centredLeft, 1, 1.0f);
    };

    adv.painter = [] (juce::Graphics& g)
    {
        const auto a = advGeom();
        sectionHeading (g, { 0, a.head1, kPageW, 14 }, "ENGINE");
        sectionHeading (g, { 0, a.head2, a.mid - 10, 14 }, "SOURCE");
        sectionHeading (g, { a.lisX, a.head2, a.binX - a.lisX - 8, 14 }, "LISTENER");
        vRule (g, (float) a.mid, (float) a.head2, (float) (a.row2 + knobH() - 4));
    };

    refl.painter = [] (juce::Graphics& g)
    {
        const auto r = reflGeom();
        sectionHeading (g, { 0, 0, r.wallW - 8, 14 }, "WALL");
        sectionHeading (g, { r.faceX, 0, kPageW - r.faceX, 14 }, "FACE TRIMS");
        sectionHeading (g, { r.faceX, r.row2 - 2, kPageW - r.faceX, 14 }, "FACE MATERIAL");
        vRule (g, (float) r.rule, 8.0f, (float) kPageH - 12.0f);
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
    tab_ = juce::jlimit (0, kTabCount - 1, index);
    for (int i = 0; i < kTabCount; ++i)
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
    bypass_.setBounds (kDesignW - 28 - 118, 18, 118, 28);
    scaleBtn_.setBounds (kDesignW - 28 - 118 - 8 - 112, 18, 112, 28);

    const int cellH = Knob::cellHeight (Tier::hero);
    const int y = kHeroTop + (kHeroBot - kHeroTop - cellH) / 2;
    constexpr int largeW = 180;
    constexpr int smallW = 170;
    constexpr int edge = 14;
    constexpr int gap = 2;
    rt60_.setBounds (edge, y, largeW, cellH);
    earlyLate_.setBounds (edge + largeW, y, smallW, cellH);
    const int meterX = edge + largeW + smallW + gap;
    const int scatterX = kDesignW - edge - largeW - smallW;
    meters_.setBounds (meterX, kHeroTop + 2, scatterX - gap - meterX, kHeroBot - kHeroTop - 4);
    scatter_.setBounds (scatterX, y, smallW, cellH);
    dryWet_.setBounds (scatterX + smallW, y, largeW, cellH);

    int tabX = 28;
    const auto tabFont = font (13.0f, Weight::semibold);
    constexpr int kTabPadX = 12;
    constexpr int kTabGap = 16;
    for (int i = 0; i < kTabCount; ++i)
    {
        const int tw = (int) std::ceil (textWidth (tabFont, kTabNames[i])) + kTabPadX * 2;
        tabs_[i].setBounds (tabX, kTabY, tw, kTabH);
        tabX += tw + kTabGap;
        pages_[i].setBounds (kPageX, kPageY, kPageW, kPageH);
    }

    layoutPages();
}

void FullReflectionReverbEditor::layoutPages()
{
    const int kh = knobH();

    {
        const auto m = masterGeom();
        Knob* tail[] = { &preDelay_, &hfDamp_, &modulation_, &stereoWidth_ };
        for (int i = 0; i < 4; ++i)
            tail[i]->setBounds (i * m.tailW, m.row1, m.tailW, kh);
        t60Lo_.setBounds (0, m.row2, m.decayW, kh);
        t60Hi_.setBounds (m.decayW, m.row2, m.decayW, kh);
        output_.setBounds (m.outX, m.row2, m.outW, kh);
    }

    {
        const auto c = charGeom();
        Knob* geo[] = { &roomW_, &roomH_, &roomD_ };
        for (int i = 0; i < 3; ++i)
            geo[i]->setBounds (i * c.geoW, c.row1, c.geoW, kh);
        focus_.setBounds (0, c.row2, c.ceilW, kh);
        aim_.setBounds (c.ceilW, c.row2, c.ceilW, kh);
        sizeBox_.setBounds (c.boxX, c.row2, c.boxW, c.boxH);
        shapeBox_.setBounds (c.boxX, c.row2 + c.boxDy, c.boxW, c.boxH);
        ceilBox_.setBounds (c.boxX, c.row2 + 2 * c.boxDy, c.boxW, c.boxH);
    }

    {
        const auto a = advGeom();
        order_.setBounds (0, a.row1, a.engW, kh);
        inject_.setBounds (a.engW, a.row1, a.engW, kh);
        randomize_.setBounds (a.toggleX, a.toggleY, a.toggleW, 34);
        Knob* src[] = { &srcX_, &srcY_, &srcZ_ };
        Knob* lis[] = { &lisX_, &lisY_, &lisZ_ };
        for (int i = 0; i < 3; ++i)
        {
            src[i]->setBounds (i * a.srcW, a.row2, a.srcW, kh);
            lis[i]->setBounds (a.lisX + i * a.lisW, a.row2, a.lisW, kh);
        }
        binaural_.setBounds (a.binX, a.binY, a.binW, a.binH);
    }

    {
        const auto r = reflGeom();
        wallBeta_.setBounds (0, r.row1, r.wallW, kh);
        air_.setBounds (0, r.row2, r.wallW, kh);
        Knob* faces[] = { &wallL_, &wallR_, &wallF_, &wallB_, &wallFl_, &wallC_ };
        juce::ComboBox* mats[] = { &matL_, &matR_, &matF_, &matB_, &matFl_, &matC_ };
        for (int i = 0; i < 6; ++i)
        {
            const int x = r.faceX + i * r.faceW;
            faces[i]->setBounds (x, r.row1, r.faceW, kh);
            mats[i]->setBounds (x + 6, r.matY, r.faceW - 14, r.matH);
        }
    }
}

// ---------------------------------------------------------------------------
// Paint

void FullReflectionReverbEditor::paintConsole (juce::Graphics& g)
{
    g.fillAll (bg());

    regTick (g, 6.0f, 6.0f, 1.0f, 1.0f);
    regTick (g, (float) kDesignW - 6.0f, 6.0f, -1.0f, 1.0f);
    regTick (g, 6.0f, (float) kDesignH - 6.0f, 1.0f, -1.0f);
    regTick (g, (float) kDesignW - 6.0f, (float) kDesignH - 6.0f, -1.0f, -1.0f);

    {
        const auto band = juce::Rectangle<int> (28, kHeroTop, kDesignW - 56, kHeroBot - kHeroTop);
        g.saveState();
        g.reduceClipRegion (band);
        g.excludeClipRegion (meters_.getBounds().expanded (6, 2));
        for (int x = band.getX(); x <= band.getRight(); x += 12)
        {
            const bool major = ((x - band.getX()) % 60) == 0;
            g.setColour (major ? gridMajor() : gridFine());
            g.drawVerticalLine (x, (float) band.getY(), (float) band.getBottom());
        }
        for (int y = band.getY(); y <= band.getBottom(); y += 12)
        {
            const bool major = ((y - band.getY()) % 60) == 0;
            g.setColour (major ? gridMajor() : gridFine());
            g.drawHorizontalLine (y, (float) band.getX(), (float) band.getRight());
        }
        g.restoreState();
    }

    {
        // Header band only. The clip stops short of the meter block (y >= kHeroTop).
        g.saveState();
        g.reduceClipRegion (juce::Rectangle<int> (330, 8, 490, 52));
        g.setColour (rayColour());
        const juce::PathStrokeType stroke (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        auto ray = [&] (std::initializer_list<juce::Point<float>> pts)
        {
            juce::Path p;
            bool first = true;
            for (auto pt : pts)
            {
                if (first) { p.startNewSubPath (pt); first = false; }
                else       p.lineTo (pt);
            }
            g.strokePath (p, stroke);
        };
        ray ({ { 348.0f, 48.0f }, { 490.0f, 16.0f }, { 640.0f, 50.0f }, { 790.0f, 18.0f } });
        ray ({ { 390.0f, 54.0f }, { 560.0f, 22.0f }, { 730.0f, 46.0f } });
        g.fillEllipse (544.0f, 31.0f, 3.6f, 3.6f);
        g.restoreState();
    }

    g.setColour (text());
    g.setFont (font (20.0f, Weight::semibold));
    g.drawText ("Full Reflection Reverb", 28, 12, 460, 26, juce::Justification::centredLeft);
    g.setColour (text2());
    g.setFont (font (11.5f, Weight::medium));
    g.drawText (u8 ("ISM Early \xc2\xb7 Jot FDN Late"), 28, 38, 460, 16, juce::Justification::centredLeft);

    dimensionRule (g, 28.0f, (float) kDesignW - 28.0f, (float) kHeaderRule);
    dimensionRule (g, 28.0f, (float) kDesignW - 28.0f, (float) (kTabY + kTabH));
    dimensionRule (g, 28.0f, (float) kDesignW - 28.0f, (float) kFooterY);

    g.setFont (font (11.5f, Weight::regular));
    g.setColour (text2());
    g.drawFittedText (kTabNotes[tab_], { 28, kNoteY, kDesignW - 56, kNoteH },
                      juce::Justification::centredLeft, 1, 1.0f);

    paintFooter (g, kFooter);
}

void FullReflectionReverbEditor::paintFooter (juce::Graphics& g, juce::Rectangle<int> r)
{
    const auto label = u8 ("FULL REFLECTION REVERB  |  SHEET 01  \xc2\xb7  ISM/FDN");
    auto sheetFont = font (10.0f, Weight::semibold).withExtraKerningFactor (0.04f);
    const float tw = textWidth (sheetFont, label);
    const float bw = tw + 18.0f;
    const float bh = 22.0f;
    auto box = juce::Rectangle<float> ((float) r.getRight() - 22.0f - bw,
                                       (float) r.getCentreY() - bh * 0.5f,
                                       bw, bh);
    g.setColour (sheetLine());
    g.drawRect (box, 1.0f);
    g.setFont (sheetFont);
    g.setColour (decoText());
    g.drawText (label, box, juce::Justification::centred, false);

    auto left = r.reduced (28, 6);
    left.removeFromRight ((int) bw + 36);

    const auto* h = shownHelp_;
    if (h == nullptr)
    {
        auto row = left;
        const int lineH = row.getHeight() / 2;
        g.setFont (font (11.0f, Weight::regular));
        g.setColour (text2());
        g.drawFittedText ("Hover a control for its value and what it does.",
                          row.removeFromTop (lineH), juce::Justification::centredLeft, 1, 1.0f);
        g.setColour (text3());
        g.drawFittedText (u8 ("Drag vertically \xc2\xb7 Shift-drag fine \xc2\xb7 Mouse wheel \xc2\xb7 Double-click resets to default."),
                          row, juce::Justification::centredLeft, 1, 1.0f);
        return;
    }

    auto row = left;
    const int lineH = juce::jmax (16, row.getHeight() / 2);
    auto top = row.removeFromTop (lineH);

    const auto nameFont = font (11.5f, Weight::semibold);
    g.setFont (nameFont);
    g.setColour (h->colour);
    const int nw = (int) std::ceil (textWidth (nameFont, h->name)) + 10;
    g.drawFittedText (h->name, top.removeFromLeft (juce::jmin (nw, top.getWidth())),
                      juce::Justification::centredLeft, 1, 1.0f);

    const juce::String value = h->value ? h->value() : juce::String();
    if (value.isNotEmpty())
    {
        const auto vf = font (11.5f, Weight::medium);
        g.setFont (vf);
        g.setColour (text());
        const int vw = (int) std::ceil (textWidth (vf, value)) + 12;
        g.drawFittedText (value, top.removeFromLeft (juce::jmin (vw, top.getWidth())),
                          juce::Justification::centredLeft, 1, 1.0f);
    }

    juce::String sentence = h->sentence;
    if (h->target == &ceilBox_)
        sentence = u8 (fr::ceilingHonestyTooltip ((fr::CeilingType) juce::jmax (0, ceilBox_.getSelectedItemIndex())));
    g.setFont (font (11.0f, Weight::regular));
    g.setColour (text2());
    g.drawFittedText (sentence, row, juce::Justification::centredLeft, 2, 1.0f);
}
