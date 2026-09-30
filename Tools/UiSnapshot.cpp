// Headless editor snapshot: instantiates processor + editor and writes a PNG.
//   FrrUiSnapshot <out.png> [--scale <percent>] [--tab <name>] [--signal]
//   --tab is Master, Character, Advanced or Reflections (exact button text).
//                 [--hover <control title>] [--selftest]
// --hover puts the editor on the (Xvfb) desktop and warps the real pointer
// onto the control, so the footer help strip is driven by the normal path.
// --selftest drives the knob mouse handlers and checks the APVTS values.
// Run under Xvfb on Linux. UI only; never part of a plug-in binary.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "PositionPad.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <type_traits>

#if __has_include("ConsoleKnob.h")
 #include "ConsoleKnob.h"
 #define FRR_HAS_CONSOLE_KNOB 1
#else
 #define FRR_HAS_CONSOLE_KNOB 0
#endif

namespace
{
    template <typename T, typename = void>
    struct HasUiScale : std::false_type {};

    template <typename T>
    struct HasUiScale<T, std::void_t<decltype (std::declval<T&>().setUiScalePercent (100))>>
        : std::true_type {};

    template <typename Editor>
    bool applyScale (juce::Component& ed, int percent)
    {
        if constexpr (HasUiScale<Editor>::value)
        {
            if (auto* e = dynamic_cast<Editor*> (&ed))
            {
                e->setUiScalePercent (percent);
                return true;
            }
        }
        juce::ignoreUnused (ed, percent);
        return false;
    }

    juce::Button* findButton (juce::Component& root, const juce::String& text)
    {
        for (auto* c : root.getChildren())
        {
            if (auto* b = dynamic_cast<juce::Button*> (c))
                if (b->getButtonText() == text)
                    return b;
            if (auto* found = findButton (*c, text))
                return found;
        }
        return nullptr;
    }

    juce::Component* findTitled (juce::Component& root, const juce::String& title)
    {
        for (auto* c : root.getChildren())
        {
            if (! c->isVisible())
                continue;
            if (c->getTitle() == title)
                return c;
            if (auto* found = findTitled (*c, title))
                return found;
        }
        return nullptr;
    }

    void pump (int ms)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
    }
}

#if FRR_HAS_CONSOLE_KNOB
int runSelfTest (juce::Component& ed, FullReflectionReverbProcessor& proc)
{
    int failures = 0;
    auto check = [&failures] (bool ok, const juce::String& what)
    {
        std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
        failures += ok ? 0 : 1;
    };

    auto* knob = dynamic_cast<fr::ui::ConsoleKnob*> (findTitled (ed, "RT60"));
    auto* dial = knob != nullptr ? &knob->dial() : nullptr;
    check (dial != nullptr, "RT60 is a rotary Dial");
    if (dial == nullptr)
        return failures;
    check (dial->getSliderStyle() == juce::Slider::RotaryVerticalDrag, "RT60 style is RotaryVerticalDrag");

    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto param = [&proc] { return proc.apvts.getRawParameterValue (IDs::rt60)->load(); };
    auto norm = [&proc] { auto* p = proc.apvts.getParameter (IDs::rt60); return p->getValue(); };
    auto t = juce::Time::getCurrentTime();
    auto ev = [&] (juce::Point<float> pos, juce::ModifierKeys mods, int clicks)
    {
        t = t + juce::RelativeTime::milliseconds (40);
        return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, dial, dial, t,
                                 pos, t, clicks, false);
    };
    const auto c = dial->getLocalBounds().getCentre().toFloat();
    const auto lmb = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    const auto lmbShift = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);

    const float def = param();
    const float n0 = norm();
    dial->mouseDown (ev (c, lmb, 1));
    dial->mouseDrag (ev (c.translated (0, -40.0f), lmb, 1));
    dial->mouseUp (ev (c.translated (0, -40.0f), {}, 1));
    const float n1 = norm();
    const float coarse = n1 - n0;
    check (coarse > 0.10f && coarse < 0.15f,
           "drag up 40 px raises RT60 by " + juce::String (coarse, 4) + " (normalised, expect 40/320)");

    dial->mouseDown (ev (c, lmbShift, 1));
    dial->mouseDrag (ev (c.translated (0, -40.0f), lmbShift, 1));
    dial->mouseUp (ev (c.translated (0, -40.0f), {}, 1));
    const float fine = norm() - n1;
    check (fine > 0.0f && std::abs (fine * 5.0f - coarse) < 0.01f,
           "Shift-drag 40 px raises RT60 by " + juce::String (fine, 4) + " (1/5 of normal)");

    const float beforeWheel = param();
    juce::MouseWheelDetails w {};
    w.deltaY = 0.25f;
    dial->mouseWheelMove (ev (c, {}, 0), w);
    check (param() > beforeWheel, "mouse wheel up raises RT60 to " + juce::String (param(), 3) + " s");

    dial->mouseDoubleClick (ev (c, lmb, 2));
    check (std::abs (param() - 3.20f) < 1.0e-3f,
           "double-click resets RT60 to the APVTS default (" + juce::String (param(), 2) + " s, was "
               + juce::String (def, 2) + ")");

    if (auto* advanced = findButton (ed, "Advanced"))
    {
        advanced->setToggleState (true, juce::dontSendNotification);
        if (advanced->onClick)
            advanced->onClick();
    }
    check (findTitled (ed, "Early") == nullptr, "Advanced hides Early");
    check (findTitled (ed, "Late") == nullptr, "Advanced hides Late");
    check (findTitled (ed, "Src Height") != nullptr, "Src Z is labelled Src Height");
    check (findTitled (ed, "Binaural (unused)") == nullptr, "no Binaural control");

    auto* pad = dynamic_cast<PositionPad*> (findTitled (ed, "Plan"));
    check (pad != nullptr, "Advanced plan is visible");
    if (pad != nullptr)
    {
        auto load = [&proc] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
        const auto src0 = load (IDs::srcX);
        const auto lis0 = load (IDs::lisX);
        const auto origin = pad->markerPosition (true);
        auto pev = [&] (juce::Point<float> pos, juce::ModifierKeys mods, int clicks)
        {
            t = t + juce::RelativeTime::milliseconds (40);
            return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, pad, pad, t,
                                     pos, t, clicks, false);
        };
        pad->mouseDown (pev ({ 8.0f, 8.0f }, lmb, 1));
        pad->mouseUp (pev ({ 8.0f, 8.0f }, {}, 1));
        check (std::abs (load (IDs::srcX) - src0) < 1.0e-4f, "plan misses do not move the source");

        pad->mouseDown (pev (origin, lmb, 1));
        pad->mouseDrag (pev (origin.translated (50.0f, 0.0f), lmb, 1));
        pad->mouseUp (pev (origin.translated (50.0f, 0.0f), {}, 1));
        const float coarseX = load (IDs::srcX) - src0;
        check (coarseX > 0.7f && coarseX < 1.3f,
               "plan drag 50 px moves Src X by " + juce::String (coarseX, 3) + " m");
        check (std::abs (load (IDs::lisX) - lis0) < 1.0e-4f, "source drag leaves Lis X alone");

        const float mid = load (IDs::srcX);
        const auto midPt = pad->markerPosition (true);
        pad->mouseDown (pev (midPt, lmbShift, 1));
        pad->mouseDrag (pev (midPt.translated (50.0f, 0.0f), lmbShift, 1));
        pad->mouseUp (pev (midPt.translated (50.0f, 0.0f), {}, 1));
        const float fineX = load (IDs::srcX) - mid;
        check (fineX > 0.0f && std::abs (fineX * 5.0f - coarseX) < 0.08f,
               "Shift-drag on the plan is 1/5 (" + juce::String (fineX, 3) + " m)");

        pad->grabKeyboardFocus();
        pad->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        const float yAfter = load (IDs::srcY);
        check (std::abs (yAfter - 1.55f) < 1.0e-3f, "up arrow adds 0.05 m to Src Y (" + juce::String (yAfter, 2) + ")");
        pad->keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0));
        check (std::abs (load (IDs::srcX) - (mid + fineX + 0.01f)) < 1.0e-3f, "shift-right nudges Src X by 0.01 m");

        pad->mouseDown (pev (pad->markerPosition (true), lmb, 2));
        check (std::abs (load (IDs::srcX) - 2.00f) < 1.0e-3f
                   && std::abs (load (IDs::srcY) - 1.50f) < 1.0e-3f
                   && std::abs (load (IDs::srcZ) - 1.60f) < 1.0e-3f,
               "double-click resets source X/Y/Z");
        check (std::abs (load (IDs::lisX) - lis0) < 1.0e-4f, "source reset leaves the listener");
    }

    check (dial->getTextFromValue (dial->getValue()).endsWith (" s"), "RT60 readout carries unit 's'");
    auto* acc = dial->getAccessibilityHandler();
    check (acc != nullptr, "RT60 exposes an accessibility handler");
    if (acc != nullptr)
        check (acc->getTitle() == "RT60" && acc->getValueInterface() != nullptr,
               "accessibility title '" + acc->getTitle() + "' + value '" + acc->getValueInterface()->getCurrentValueAsString() + "'");

    return failures;
}
#else
int runSelfTest (juce::Component&, FullReflectionReverbProcessor&) { return 0; }
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::String out = "snapshot.png", tab;
    int scale = 100;
    bool signal = false, selftest = false;
    juce::String hover;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--scale" && i + 1 < argc)      scale = juce::String (argv[++i]).getIntValue();
        else if (a == "--tab" && i + 1 < argc)   tab = argv[++i];
        else if (a == "--signal")                signal = true;
        else if (a == "--hover" && i + 1 < argc) hover = argv[++i];
        else if (a == "--selftest")              selftest = true;
        else                                     out = a;
    }

    constexpr double fs = 48000.0;
    constexpr int block = 512;
    auto proc = std::make_unique<FullReflectionReverbProcessor>();
    proc->setPlayConfigDetails (2, 2, fs, block);
    proc->prepareToPlay (fs, block);
    pump (50);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorIfNeeded());
    if (ed == nullptr)
        return 1;
    ed->setVisible (true);

    if (scale != 100 && ! applyScale<FullReflectionReverbEditor> (*ed, scale))
        std::fprintf (stderr, "editor has no setUiScalePercent; scale ignored\n");

    if (tab.isNotEmpty())
    {
        if (auto* b = findButton (*ed, tab))
        {
            b->setToggleState (true, juce::dontSendNotification);
            if (b->onClick)
                b->onClick();
        }
        else
        {
            std::fprintf (stderr, "tab '%s' not found (Master, Character, Advanced, Reflections)\n",
                          tab.toRawUTF8());
            return 2;
        }
    }

    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    juce::Random rng (1234);
    const int blocks = signal ? (int) (1.2 * fs / block) : 4;
    for (int b = 0; b < blocks; ++b)
    {
        buf.clear();
        if (signal)
        {
            // A 0.25 s noise burst every 0.6 s at about -12 dBFS.
            for (int i = 0; i < block; ++i)
            {
                const int n = b * block + i;
                const bool on = (n % (int) (0.6 * fs)) < (int) (0.25 * fs);
                const float x = on ? 0.25f * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f;
                buf.setSample (0, i, x);
                buf.setSample (1, i, x);
            }
        }
        proc->processBlock (buf, midi);
        pump (2);
    }
    pump (120);

    if (hover.isNotEmpty() || selftest)
    {
        ed->addToDesktop (0);
        ed->setTopLeftPosition (0, 0);
        ed->setVisible (true);
        pump (300);
    }

    int failures = 0;
    if (selftest)
        failures = runSelfTest (*ed, *proc);

    if (hover.isNotEmpty())
    {
        if (auto* c = findTitled (*ed, hover))
        {
            juce::Desktop::setMousePosition (c->getScreenBounds().getCentre());
            pump (400);
        }
        else
            std::fprintf (stderr, "control '%s' not found\n", hover.toRawUTF8());
    }

    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (out);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png;
    if (! os.openedOk() || ! png.writeImageToStream (img, os))
        return 2;
    std::printf ("%s %dx%d\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());

    ed.reset();
    proc->releaseResources();
    return failures == 0 ? 0 : 3;
}
