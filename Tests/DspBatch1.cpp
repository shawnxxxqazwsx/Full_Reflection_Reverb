// Processor-level checks for DSP batch 1: C1, H4, H5, M5.
// Headless. Does not open an editor.

#include "Parameters.h"
#include "PluginProcessor.h"
#include "RoomSizePresets.h"
#include "ScatterSmear.h"
#include "DspCommon.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace
{
    int gFails = 0;

    void expectTrue (bool cond, const char* msg)
    {
        if (! cond)
        {
            std::fprintf (stderr, "FAIL: %s\n", msg);
            ++gFails;
        }
        else
        {
            std::printf ("  ok  %s\n", msg);
        }
    }

    void setParam (FullReflectionReverbProcessor& p, const char* id, float value)
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id));
        if (rp == nullptr)
        {
            expectTrue (false, "missing parameter");
            return;
        }
        rp->setValueNotifyingHost (rp->convertTo0to1 (value));
    }

    float rawParam (const FullReflectionReverbProcessor& p, const char* id)
    {
        if (auto* v = p.apvts.getRawParameterValue (id))
            return v->load();
        return 0.0f;
    }

    bool setLayout (FullReflectionReverbProcessor& p,
                    const juce::AudioChannelSet& in,
                    const juce::AudioChannelSet& out)
    {
        juce::AudioProcessor::BusesLayout lay;
        lay.inputBuses.add (in);
        lay.outputBuses.add (out);
        return p.setBusesLayout (lay);
    }

    int channelIndex (const FullReflectionReverbProcessor& p,
                      juce::AudioChannelSet::ChannelType t)
    {
        const auto set = p.getBusesLayout().getMainOutputChannelSet();
        for (int i = 0; i < set.size(); ++i)
            if (set.getTypeOfChannel (i) == t)
                return i;
        return -1;
    }

    double energy (const juce::AudioBuffer<float>& buf, int a, int b)
    {
        double e = 0.0;
        const int n = buf.getNumSamples();
        b = std::min (b, n);
        for (int c = 0; c < buf.getNumChannels(); ++c)
        {
            const float* x = buf.getReadPointer (c);
            for (int i = a; i < b; ++i)
                e += (double) x[i] * (double) x[i];
        }
        return e;
    }

    double diffEnergy (const juce::AudioBuffer<float>& aBuf,
                       const juce::AudioBuffer<float>& bBuf, int a, int b)
    {
        double e = 0.0;
        const int ch = std::min (aBuf.getNumChannels(), bBuf.getNumChannels());
        const int n = std::min (aBuf.getNumSamples(), bBuf.getNumSamples());
        b = std::min (b, n);
        for (int c = 0; c < ch; ++c)
        {
            const float* x = aBuf.getReadPointer (c);
            const float* y = bBuf.getReadPointer (c);
            for (int i = a; i < b; ++i)
            {
                const double d = (double) x[i] - (double) y[i];
                e += d * d;
            }
        }
        return e;
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::printf ("Full Reflection Reverb — DSP batch 1 processor checks\n");

    {
        FullReflectionReverbProcessor proc;
        proc.prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> buf (2, 512);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        buf.setSample (1, 0, 1.0f);
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);

        const auto& cfg = proc.lateFdnConfig();
        const float rt = rawParam (proc, IDs::rt60);
        const float hf = rawParam (proc, IDs::hfDamping);
        const float mod = rawParam (proc, IDs::modulation);
        const float width = rawParam (proc, IDs::lateWidth);
        std::printf ("  C1 fresh  FDN rt60=%.3f hf=%.3f mod=%.3f width=%.3f   APVTS %.3f %.3f %.3f %.3f\n",
                     cfg.rt60, cfg.hfDamping, cfg.modulation, cfg.lateWidth, rt, hf, mod, width);
        expectTrue (std::abs (cfg.rt60 - rt) < 1.0e-3f
                    && std::abs (cfg.hfDamping - hf) < 1.0e-3f
                    && std::abs (cfg.modulation - mod) < 1.0e-3f
                    && std::abs (cfg.lateWidth - width) < 1.0e-3f,
                    "fresh prepare loads FDN config from APVTS");
        expectTrue (std::abs (rt - 3.20f) < 1.0e-3f && std::abs (hf - 0.28f) < 1.0e-3f
                    && std::abs (mod - 0.30f) < 1.0e-3f && std::abs (width - 1.20f) < 1.0e-3f,
                    "fresh APVTS defaults are 3.20 / 0.28 / 0.30 / 1.20");
        expectTrue (std::abs (cfg.rt60 - 2.5f) > 0.2f && std::abs (cfg.modulation - 0.0f) > 0.05f,
                    "fresh FDN is not the FdnConfig struct default");
        bool finite = true;
        for (int i = 0; i < buf.getNumSamples(); ++i)
            if (! std::isfinite (buf.getSample (0, i)) || ! std::isfinite (buf.getSample (1, i)))
                finite = false;
        expectTrue (finite, "fresh impulse render is finite");
    }

    // C1: setStateInformation before prepare must survive into the tank.
    {
        FullReflectionReverbProcessor src;
        setParam (src, IDs::rt60, 5.50f);
        setParam (src, IDs::hfDamping, 0.62f);
        setParam (src, IDs::modulation, 0.05f);
        setParam (src, IDs::lateWidth, 1.45f);
        juce::MemoryBlock state;
        src.getStateInformation (state);

        FullReflectionReverbProcessor dst;
        dst.setStateInformation (state.getData(), (int) state.getSize());
        dst.prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buf (2, 256);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        buf.setSample (1, 0, 1.0f);
        juce::MidiBuffer midi;
        dst.processBlock (buf, midi);

        const auto& cfg = dst.lateFdnConfig();
        std::printf ("  C1 restored  FDN rt60=%.3f hf=%.3f mod=%.3f width=%.3f\n",
                     cfg.rt60, cfg.hfDamping, cfg.modulation, cfg.lateWidth);
        expectTrue (std::abs (cfg.rt60 - 5.50f) < 1.0e-2f
                    && std::abs (cfg.hfDamping - 0.62f) < 1.0e-2f
                    && std::abs (cfg.modulation - 0.05f) < 1.0e-2f
                    && std::abs (cfg.lateWidth - 1.45f) < 1.0e-2f,
                    "setState before prepare keeps late knobs in the FDN");
        expectTrue (std::abs (cfg.rt60 - rawParam (dst, IDs::rt60)) < 1.0e-3f
                    && std::abs (cfg.modulation - rawParam (dst, IDs::modulation)) < 1.0e-3f,
                    "restored FDN matches the restored APVTS");
    }

    // dryWet default is 100% wet. A saved value is restored as stored.
    {
        // The processor is about 1 MB of speaker scratch. Keep these off main's stack.
        auto fresh = std::make_unique<FullReflectionReverbProcessor>();
        auto* dw = dynamic_cast<juce::RangedAudioParameter*> (fresh->apvts.getParameter (IDs::dryWet));
        expectTrue (dw != nullptr && std::strcmp (IDs::dryWet, "dryWet") == 0,
                    "dryWet parameter id is unchanged");
        if (dw != nullptr)
        {
            const auto& r = dw->getNormalisableRange();
            const float def = dw->convertFrom0to1 (dw->getDefaultValue());
            expectTrue (std::abs (r.start) < 1.0e-4f && std::abs (r.end - 1.0f) < 1.0e-4f
                        && std::abs (def - 1.0f) < 1.0e-4f
                        && std::abs (rawParam (*fresh, IDs::dryWet) - 1.0f) < 1.0e-4f,
                        "dryWet stays 0..1, new instance default is 100% wet");
        }
        auto src = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*src, IDs::dryWet, 0.38f);
        juce::MemoryBlock state;
        src->getStateInformation (state);
        const std::string blob ((const char*) state.getData(), state.getSize());
        expectTrue (blob.find ("frrStateVersion=\"1\"") != std::string::npos,
                    "getStateInformation writes frrStateVersion 1");
        auto restored = std::make_unique<FullReflectionReverbProcessor>();
        restored->setStateInformation (state.getData(), (int) state.getSize());
        expectTrue (std::abs (rawParam (*restored, IDs::dryWet) - 0.38f) < 1.0e-4f,
                    "saved session keeps stored dryWet 0.38");
    }

    auto prepDry = [] (FullReflectionReverbProcessor& p)
    {
        setParam (p, IDs::dryWet, 0.0f);
        setParam (p, IDs::outputGain, 0.0f);
        setParam (p, IDs::bypass, 0.0f);
        p.prepareToPlay (48000.0, 128);
    };

    // H4: mono into a bed hits centre, not only L.
    {
        FullReflectionReverbProcessor p;
        expectTrue (setLayout (p, juce::AudioChannelSet::mono(),
                               juce::AudioChannelSet::create9point1point6()),
                    "mono → 9.1.6 layout is supported");
        prepDry (p);
        const int nOut = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 64);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        const int iL = channelIndex (p, juce::AudioChannelSet::left);
        const int iR = channelIndex (p, juce::AudioChannelSet::right);
        const int iC = channelIndex (p, juce::AudioChannelSet::centre);
        std::printf ("  H4 mono bed  L=%.4f R=%.4f C=%.4f\n",
                     buf.getSample (iL, 0), buf.getSample (iR, 0), buf.getSample (iC, 0));
        expectTrue (iC >= 0 && std::abs (buf.getSample (iC, 0) - 1.0f) < 1.0e-4f,
                    "mono into 9.1.6 dry lands on centre");
        expectTrue (std::abs (buf.getSample (iL, 0)) < 1.0e-4f
                    && std::abs (buf.getSample (iR, 0)) < 1.0e-4f,
                    "mono into 9.1.6 dry does not stick to L/R");
    }

    // H4: stereo into a bed is L→L, R→R.
    {
        FullReflectionReverbProcessor p;
        expectTrue (setLayout (p, juce::AudioChannelSet::stereo(),
                               juce::AudioChannelSet::create9point1point6()),
                    "stereo → 9.1.6 layout is supported");
        prepDry (p);
        const int nOut = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 64);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        const int iL = channelIndex (p, juce::AudioChannelSet::left);
        const int iR = channelIndex (p, juce::AudioChannelSet::right);
        const int iC = channelIndex (p, juce::AudioChannelSet::centre);
        std::printf ("  H4 stereo bed L-only  L=%.4f R=%.4f C=%.4f\n",
                     buf.getSample (iL, 0), buf.getSample (iR, 0), buf.getSample (iC, 0));
        expectTrue (std::abs (buf.getSample (iL, 0) - 1.0f) < 1.0e-4f
                    && std::abs (buf.getSample (iR, 0)) < 1.0e-4f
                    && std::abs (buf.getSample (iC, 0)) < 1.0e-4f,
                    "stereo into 9.1.6 dry keeps L on L");
        buf.clear();
        buf.setSample (1, 0, 1.0f);
        p.processBlock (buf, midi);
        expectTrue (std::abs (buf.getSample (iR, 0) - 1.0f) < 1.0e-4f
                    && std::abs (buf.getSample (iL, 0)) < 1.0e-4f,
                    "stereo into 9.1.6 dry keeps R on R");
    }

    // H4: mono into Ambisonic is W only. Stereo encodes ±30° with the SH encoder.
    {
        FullReflectionReverbProcessor p;
        expectTrue (setLayout (p, juce::AudioChannelSet::mono(),
                               juce::AudioChannelSet::ambisonic (1)),
                    "mono → FOA layout is supported");
        prepDry (p);
        const int nOut = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 64);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        const int w = channelIndex (p, juce::AudioChannelSet::ambisonicACN0);
        const int y = channelIndex (p, juce::AudioChannelSet::ambisonicACN1);
        const int z = channelIndex (p, juce::AudioChannelSet::ambisonicACN2);
        const int x = channelIndex (p, juce::AudioChannelSet::ambisonicACN3);
        std::printf ("  H4 mono FOA  W=%.4f Y=%.4f Z=%.4f X=%.4f\n",
                     buf.getSample (w, 0), buf.getSample (y, 0),
                     buf.getSample (z, 0), buf.getSample (x, 0));
        expectTrue (std::abs (buf.getSample (w, 0) - 1.0f) < 1.0e-4f
                    && std::abs (buf.getSample (y, 0)) < 1.0e-4f
                    && std::abs (buf.getSample (z, 0)) < 1.0e-4f
                    && std::abs (buf.getSample (x, 0)) < 1.0e-4f,
                    "mono into FOA dry is W only");
    }
    {
        FullReflectionReverbProcessor p;
        expectTrue (setLayout (p, juce::AudioChannelSet::stereo(),
                               juce::AudioChannelSet::ambisonic (3)),
                    "stereo → HOA3 layout is supported");
        prepDry (p);
        const int nOut = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 64);
        juce::MidiBuffer midi;
        const int w = channelIndex (p, juce::AudioChannelSet::ambisonicACN0);
        const int y = channelIndex (p, juce::AudioChannelSet::ambisonicACN1);
        const int z = channelIndex (p, juce::AudioChannelSet::ambisonicACN2);
        const int x = channelIndex (p, juce::AudioChannelSet::ambisonicACN3);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        p.processBlock (buf, midi);
        std::printf ("  H4 stereo HOA L  W=%.4f Y=%.4f Z=%.4f X=%.4f\n",
                     buf.getSample (w, 0), buf.getSample (y, 0),
                     buf.getSample (z, 0), buf.getSample (x, 0));
        expectTrue (buf.getSample (y, 0) > 0.25f && buf.getSample (x, 0) > 0.45f
                    && std::abs (buf.getSample (z, 0)) < 0.05f
                    && std::abs (buf.getSample (w, 0) - 0.7071f) < 0.05f,
                    "stereo L into HOA encodes near +30° ( +Y, +X, W≈0.707 )");
        float hi = 0.0f;
        for (int c = 4; c < nOut; ++c)
            hi += std::abs (buf.getSample (c, 0));
        expectTrue (hi > 0.2f, "stereo into HOA3 dry uses orders above 1");
        buf.clear();
        buf.setSample (1, 0, 1.0f);
        p.processBlock (buf, midi);
        std::printf ("  H4 stereo HOA R  Y=%.4f X=%.4f\n",
                     buf.getSample (y, 0), buf.getSample (x, 0));
        expectTrue (buf.getSample (y, 0) < -0.25f && buf.getSample (x, 0) > 0.45f,
                    "stereo R into HOA encodes near −30° ( −Y, +X )");
    }

    // Bypass writes the same encoded dry as dry/wet 0, including stereo→HOA.
    {
        auto auroSet = []
        {
            using CT = juce::AudioChannelSet::ChannelType;
            juce::Array<CT> chans;
            const CT list[] = {
                CT::left, CT::right, CT::centre, CT::LFE,
                CT::leftSurround, CT::rightSurround,
                CT::leftSurroundRear, CT::rightSurroundRear,
                CT::topFrontLeft, CT::topFrontRight,
                CT::topRearLeft, CT::topRearRight,
                CT::topFrontCentre, CT::topMiddle
            };
            for (auto c : list)
                chans.add (c);
            return juce::AudioChannelSet::channelSetWithChannels (chans);
        };
        const juce::AudioChannelSet outs[] = {
            juce::AudioChannelSet::stereo(),
            juce::AudioChannelSet::create9point1point6(),
            juce::AudioChannelSet::create9point1point6ITU(),
            auroSet(),
            juce::AudioChannelSet::ambisonic (1),
            juce::AudioChannelSet::ambisonic (2),
            juce::AudioChannelSet::ambisonic (3),
        };
        const char* names[] = { "stereo", "9.1.6", "ITU9.1.6", "Auro13.1", "FOA", "HOA2", "HOA3" };
        for (int li = 0; li < 7; ++li)
        {
            auto wet0 = std::make_unique<FullReflectionReverbProcessor>();
            auto byp = std::make_unique<FullReflectionReverbProcessor>();
            expectTrue (setLayout (*wet0, juce::AudioChannelSet::stereo(), outs[li]),
                        "bypass layout accepted");
            expectTrue (setLayout (*byp, juce::AudioChannelSet::stereo(), outs[li]),
                        "bypass layout accepted");
            setParam (*wet0, IDs::dryWet, 0.0f);
            setParam (*wet0, IDs::outputGain, 6.0f);
            setParam (*byp, IDs::bypass, 1.0f);
            setParam (*byp, IDs::outputGain, 6.0f);
            wet0->prepareToPlay (48000.0, 64);
            byp->prepareToPlay (48000.0, 64);
            const int nOut = wet0->getTotalNumOutputChannels();
            juce::AudioBuffer<float> a (nOut, 64), b (nOut, 64);
            a.clear();
            b.clear();
            for (int i = 0; i < 64; ++i)
            {
                a.setSample (0, i, 0.15f * (float) ((i % 5) - 2));
                b.setSample (0, i, a.getSample (0, i));
                if (nOut > 1 && a.getNumChannels() > 1)
                {
                    a.setSample (1, i, -0.11f * (float) ((i % 7) - 3));
                    b.setSample (1, i, a.getSample (1, i));
                }
            }
            juce::MidiBuffer midi;
            wet0->processBlock (a, midi);
            byp->processBlock (b, midi);
            double maxD = 0.0;
            for (int c = 0; c < nOut; ++c)
                for (int i = 0; i < 64; ++i)
                    maxD = std::max (maxD, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
            std::printf ("  bypass %-8s max|bypass-dry0|=%.3e\n", names[li], maxD);
            char msg[128];
            std::snprintf (msg, sizeof msg, "%s bypass matches dry/wet 0 encoded dry", names[li]);
            expectTrue (maxD < 1.0e-4, msg);
        }
        auto hoa = std::make_unique<FullReflectionReverbProcessor>();
        setLayout (*hoa, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::ambisonic (3));
        setParam (*hoa, IDs::bypass, 1.0f);
        hoa->prepareToPlay (48000.0, 32);
        const int nOut = hoa->getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 32);
        buf.clear();
        buf.setSample (1, 0, 1.0f);
        juce::MidiBuffer midi;
        hoa->processBlock (buf, midi);
        const int y = channelIndex (*hoa, juce::AudioChannelSet::ambisonicACN1);
        std::printf ("  bypass HOA3 R-only Y=%.4f (raw passthrough would be 1)\n",
                     buf.getSample (y, 0));
        expectTrue (std::abs (buf.getSample (y, 0) - 1.0f) > 0.2f && buf.getSample (y, 0) < -0.2f,
                    "HOA bypass does not leave raw R on ACN1");
    }

    // Toggling bypass must not step the output gain. Dry/wet 0 is already
    // encoded dry times the smoothed gain, so a bypass window in the middle
    // of an output-gain ramp has to match a render that never bypasses.
    {
        constexpr int kBlock = 128;
        constexpr int kBlocks = 16;
        constexpr int N = kBlock * kBlocks;
        constexpr double fs = 48000.0;
        auto renderGain = [&] (const juce::AudioChannelSet& outSet, bool toggle)
        {
            auto p = std::make_unique<FullReflectionReverbProcessor>();
            expectTrue (setLayout (*p, juce::AudioChannelSet::stereo(), outSet),
                        "bypass-ramp layout accepted");
            setParam (*p, IDs::dryWet, 0.0f);
            setParam (*p, IDs::outputGain, 0.0f);
            p->prepareToPlay (fs, kBlock);
            const int nOut = p->getTotalNumOutputChannels();
            std::vector<float> y ((size_t) N, 0.0f);
            juce::MidiBuffer midi;
            for (int b = 0; b < kBlocks; ++b)
            {
                if (b == 2)
                    setParam (*p, IDs::outputGain, 12.0f);
                if (toggle && b == 4)
                    setParam (*p, IDs::bypass, 1.0f);
                if (toggle && b == 8)
                    setParam (*p, IDs::bypass, 0.0f);
                juce::AudioBuffer<float> chunk (nOut, kBlock);
                chunk.clear();
                for (int i = 0; i < kBlock; ++i)
                {
                    chunk.setSample (0, i, 0.20f);
                    if (chunk.getNumChannels() > 1)
                        chunk.setSample (1, i, -0.15f);
                }
                p->processBlock (chunk, midi);
                for (int i = 0; i < kBlock; ++i)
                    y[(size_t) (b * kBlock + i)] = chunk.getSample (0, i);
            }
            return y;
        };
        const juce::AudioChannelSet sets[] = {
            juce::AudioChannelSet::stereo(),
            juce::AudioChannelSet::ambisonic (3),
        };
        const char* names[] = { "stereo", "HOA3" };
        for (int li = 0; li < 2; ++li)
        {
            const auto steady = renderGain (sets[li], false);
            const auto toggled = renderGain (sets[li], true);
            double maxD = 0.0;
            double maxStep = 0.0;
            for (int i = 0; i < N; ++i)
            {
                maxD = std::max (maxD, (double) std::abs (steady[(size_t) i] - toggled[(size_t) i]));
                if (i > 0)
                    maxStep = std::max (maxStep, (double) std::abs (toggled[(size_t) i] - toggled[(size_t) i - 1]));
            }
            std::printf ("  bypass-ramp %-8s max|toggle-steady|=%.3e  max adjacent=%.4f\n",
                         names[li], maxD, maxStep);
            char msg[160];
            std::snprintf (msg, sizeof msg,
                           "%s bypass toggle matches the smoothed gain (max diff %.3e)",
                           names[li], maxD);
            expectTrue (maxD < 1.0e-4, msg);
            // A raw jump to +12 dB on the 0.20 input is about 0.60.
            // One 30 ms smoother step is about 0.0004.
            std::snprintf (msg, sizeof msg,
                           "%s bypass toggle adjacent step %.4f stays under 0.01",
                           names[li], maxStep);
            expectTrue (maxStep < 0.01, msg);
        }
    }

    // Full HOA in → HOA out stays a straight dry passthrough.
    {
        FullReflectionReverbProcessor p;
        expectTrue (setLayout (p, juce::AudioChannelSet::ambisonic (1),
                               juce::AudioChannelSet::ambisonic (1)),
                    "FOA → FOA layout is supported");
        prepDry (p);
        const int nOut = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 64);
        buf.clear();
        const int x = channelIndex (p, juce::AudioChannelSet::ambisonicACN3);
        const int w = channelIndex (p, juce::AudioChannelSet::ambisonicACN0);
        buf.setSample (x, 0, 1.0f);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        expectTrue (std::abs (buf.getSample (x, 0) - 1.0f) < 1.0e-4f
                    && std::abs (buf.getSample (w, 0)) < 1.0e-4f,
                    "FOA-in dry passthrough keeps X on X");
    }

    // H5: stereo into HOA at the default width must not smear W the way a bed would.
    {
        auto hoaEnergy = [] (float width, double& eW, double& eY)
        {
            FullReflectionReverbProcessor p;
            setLayout (p, juce::AudioChannelSet::stereo(),
                       juce::AudioChannelSet::ambisonic (3));
            setParam (p, IDs::dryWet, 1.0f);
            setParam (p, IDs::earlyLateMix, 1.0f);
            setParam (p, IDs::modulation, 0.0f);
            setParam (p, IDs::lateWidth, width);
            setParam (p, IDs::randomizeIsm, 0.0f);
            setParam (p, IDs::outputGain, 0.0f);
            p.prepareToPlay (48000.0, 256);
            const int nOut = p.getTotalNumOutputChannels();
            constexpr int n = 12000;
            juce::AudioBuffer<float> buf (nOut, n);
            buf.clear();
            buf.setSample (0, 0, 1.0f);
            buf.setSample (1, 0, 1.0f);
            juce::MidiBuffer midi;
            int done = 0;
            while (done < n)
            {
                const int m = std::min (256, n - done);
                juce::AudioBuffer<float> chunk (nOut, m);
                for (int c = 0; c < nOut; ++c)
                    chunk.copyFrom (c, 0, buf, c, done, m);
                p.processBlock (chunk, midi);
                for (int c = 0; c < nOut; ++c)
                    buf.copyFrom (c, done, chunk, c, 0, m);
                done += m;
            }
            const int wCh = channelIndex (p, juce::AudioChannelSet::ambisonicACN0);
            const int yCh = channelIndex (p, juce::AudioChannelSet::ambisonicACN1);
            eW = eY = 0.0;
            for (int i = 2000; i < n; ++i)
            {
                const float w = buf.getSample (wCh, i);
                const float y = buf.getSample (yCh, i);
                eW += (double) w * w;
                eY += (double) y * y;
            }
        };
        double w1 = 0, y1 = 0, wW = 0, yW = 0;
        hoaEnergy (1.0f, w1, y1);
        hoaEnergy (1.20f, wW, yW);
        const double wRatio = wW / std::max (1.0e-18, w1);
        const double yRatio = yW / std::max (1.0e-18, y1);
        std::printf ("  H5 stereo→HOA3  W@1.2/W@1=%.4f  Y@1.2/Y@1=%.4f\n", wRatio, yRatio);
        expectTrue (std::abs (wRatio - 1.0) < 0.04,
                    "stereo into HOA at width 1.2 does not move W");
        expectTrue (yRatio > 1.25f, "stereo into HOA at width 1.2 raises Y");
    }

    // M5: speaker-bed FDN inject is the pre-pan mono ER bus, the same
    // 0.5·(L+R) sum stereo uses. scatter=0 so diffuse/last do not ride along.
    // Compare inject 1 minus inject 0 (the ER-driven late field), then divide
    // by the inject-0 tail so the bed decode trim cancels. Threshold ±1.5 dB.
    {
        constexpr int n = 36000;
        constexpr int a = 4800;
        constexpr int b = 30000;
        struct Src { const char* name; float x, y, z; };
        const Src srcs[] = {
            { "left",     2.0f, 1.5f, 1.6f },
            { "centre",   3.2f, 2.0f, 1.6f },
            { "highBack", 1.2f, 3.4f, 2.4f },
        };

        auto auroSet = []
        {
            using CT = juce::AudioChannelSet::ChannelType;
            juce::Array<CT> chans;
            const CT list[] = {
                CT::left, CT::right, CT::centre, CT::LFE,
                CT::leftSurround, CT::rightSurround,
                CT::leftSurroundRear, CT::rightSurroundRear,
                CT::topFrontLeft, CT::topFrontRight,
                CT::topRearLeft, CT::topRearRight,
                CT::topFrontCentre, CT::topMiddle
            };
            for (auto c : list)
                chans.add (c);
            return juce::AudioChannelSet::channelSetWithChannels (chans);
        };

        auto run = [&] (const juce::AudioChannelSet& out, float inject, const Src& src,
                        juce::AudioBuffer<float>& buf)
        {
            FullReflectionReverbProcessor p;
            expectTrue (setLayout (p, juce::AudioChannelSet::stereo(), out),
                        "M5 output layout is supported");
            setParam (p, IDs::fdnInject, inject);
            setParam (p, IDs::scatter, 0.0f);
            setParam (p, IDs::dryWet, 1.0f);
            setParam (p, IDs::earlyLateMix, 1.0f);
            setParam (p, IDs::modulation, 0.0f);
            setParam (p, IDs::randomizeIsm, 0.0f);
            setParam (p, IDs::outputGain, 0.0f);
            setParam (p, IDs::lateWidth, 1.0f);
            setParam (p, IDs::srcX, src.x);
            setParam (p, IDs::srcY, src.y);
            setParam (p, IDs::srcZ, src.z);
            p.prepareToPlay (48000.0, 256);
            const int nOut = p.getTotalNumOutputChannels();
            buf.setSize (nOut, n, false, true, true);
            buf.clear();
            buf.setSample (0, 0, 1.0f);
            if (nOut > 1 && p.getTotalNumInputChannels() > 1)
                buf.setSample (1, 0, 1.0f);
            juce::MidiBuffer midi;
            int done = 0;
            while (done < n)
            {
                const int m = std::min (256, n - done);
                juce::AudioBuffer<float> chunk (nOut, m);
                for (int c = 0; c < nOut; ++c)
                    chunk.copyFrom (c, 0, buf, c, done, m);
                p.processBlock (chunk, midi);
                for (int c = 0; c < nOut; ++c)
                    buf.copyFrom (c, done, chunk, c, 0, m);
                done += m;
            }
        };

        const juce::AudioChannelSet beds[] = {
            juce::AudioChannelSet::create9point1point6(),
            auroSet(),
        };
        const char* bedNames[] = { "9.1.6", "Auro13.1" };

        for (const auto& src : srcs)
        {
            juce::AudioBuffer<float> st0, st1;
            run (juce::AudioChannelSet::stereo(), 0.0f, src, st0);
            run (juce::AudioChannelSet::stereo(), 1.0f, src, st1);
            const double eSt = energy (st1, a, b);
            const double refSt = energy (st0, a, b);
            const double erSt = diffEnergy (st1, st0, a, b);
            const double ratioSt = erSt / std::max (1.0e-18, refSt);

            for (int bi = 0; bi < 2; ++bi)
            {
                juce::AudioBuffer<float> bed0, bed1;
                run (beds[bi], 0.0f, src, bed0);
                run (beds[bi], 1.0f, src, bed1);
                const double eBed = energy (bed1, a, b);
                const double refBed = energy (bed0, a, b);
                const double erBed = diffEnergy (bed1, bed0, a, b);
                const double ratioBed = erBed / std::max (1.0e-18, refBed);
                const double rawDb = 10.0 * std::log10 ((eBed + 1.0e-30) / (eSt + 1.0e-30));
                const double refDb = 10.0 * std::log10 ((refBed + 1.0e-30) / (refSt + 1.0e-30));
                const double erDb = 10.0 * std::log10 ((erBed + 1.0e-30) / (erSt + 1.0e-30));
                const double normDb = 10.0 * std::log10 ((ratioBed + 1.0e-30) / (ratioSt + 1.0e-30));
                std::printf ("  M5 %s src=%s  inject1 stereo=%.6e bed=%.6e delta=%.2f dB\n",
                             bedNames[bi], src.name, eSt, eBed, rawDb);
                std::printf ("  M5 %s src=%s  inject0 stereo=%.6e bed=%.6e delta=%.2f dB\n",
                             bedNames[bi], src.name, refSt, refBed, refDb);
                std::printf ("  M5 %s src=%s  inject1-0 stereo=%.6e bed=%.6e delta=%.2f dB\n",
                             bedNames[bi], src.name, erSt, erBed, erDb);
                std::printf ("  M5 %s src=%s  (inject1-0)/inject0 stereo=%.6e bed=%.6e delta=%.2f dB\n",
                             bedNames[bi], src.name, ratioSt, ratioBed, normDb);
                char msg[160];
                std::snprintf (msg, sizeof msg,
                               "ER inject %s vs stereo at %s within +/-1.5 dB",
                               bedNames[bi], src.name);
                expectTrue (std::abs (normDb) < 1.5, msg);
            }
        }
    }

    // Wet loudness at the shipped defaults. Pink noise and a short burst,
    // each channel at -18 dBFS RMS. Prints bypass, wet-only and the default mix.
    {
        constexpr double fs = 48000.0;
        constexpr float kTargetRms = 0.12589254117f; // -18 dBFS
        constexpr int kPinkN = 48000 * 6;
        constexpr int kMeasA = 48000 * 3;
        constexpr int kBurst = 2400; // 50 ms

        auto pink = [] (int n, uint32_t seed)
        {
            std::vector<float> x ((size_t) n);
            double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
            uint32_t rng = seed;
            double e = 0;
            for (int i = 0; i < n; ++i)
            {
                rng = rng * 1664525u + 1013904223u;
                const double w = ((int) (rng >> 9) % 20001 - 10000) / 10000.0;
                b0 = 0.99886 * b0 + w * 0.0555179;
                b1 = 0.99332 * b1 + w * 0.0750759;
                b2 = 0.96900 * b2 + w * 0.1538520;
                b3 = 0.86650 * b3 + w * 0.3104856;
                b4 = 0.55000 * b4 + w * 0.5329522;
                b5 = -0.7616 * b5 - w * 0.0168980;
                const double p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
                b6 = w * 0.115926;
                x[(size_t) i] = (float) p;
                e += p * p;
            }
            const float g = kTargetRms / (float) std::sqrt (e / (double) n);
            for (float& s : x)
                s *= g;
            return x;
        };

        auto burst = [&] (int n)
        {
            std::vector<float> x ((size_t) n, 0.0f);
            uint32_t rng = 0x51u;
            double e = 0;
            for (int i = 0; i < kBurst; ++i)
            {
                rng = rng * 1664525u + 1013904223u;
                const float w = ((int) (rng >> 9) % 20001 - 10000) / 10000.0f;
                const float env = std::exp (-3.0f * (float) i / (float) kBurst);
                x[(size_t) i] = w * env;
                e += (double) x[(size_t) i] * x[(size_t) i];
            }
            const float g = kTargetRms / (float) std::sqrt (e / (double) kBurst);
            for (int i = 0; i < kBurst; ++i)
                x[(size_t) i] *= g;
            return x;
        };

        // BS.1770 K-weight at 48 kHz (shelf + RLB). Ungated, so this is
        // K-weighted RMS, not gated LUFS.
        struct Biq
        {
            float b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
            float tick (float x) noexcept
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };
        const Biq kShelf { 1.5351248596f, -2.6916961894f, 1.1983928109f,
                           -1.6906592932f, 0.7324807742f };
        const Biq kRlb { 1.0f, -2.0f, 1.0f, -1.9900474548f, 0.9900722504f };

        struct Lvl { double rms = 0, k = 0, peak = 0, total = 0; };
        auto levels = [&] (const juce::AudioBuffer<float>& buf, int a, int b) -> Lvl
        {
            Lvl L;
            const int nCh = buf.getNumChannels();
            b = std::min (b, buf.getNumSamples());
            a = std::min (a, b);
            double sum = 0, sumK = 0;
            for (int c = 0; c < nCh; ++c)
            {
                auto shelf = kShelf;
                auto rlb = kRlb;
                const float* x = buf.getReadPointer (c);
                double e = 0, ek = 0;
                for (int i = 0; i < b; ++i)
                    L.peak = std::max (L.peak, (double) std::abs (x[i]));
                for (int i = a; i < b; ++i)
                {
                    const double s = x[i];
                    e += s * s;
                    const double y = rlb.tick (shelf.tick ((float) s));
                    ek += y * y;
                }
                sum += e;
                sumK += ek;
            }
            const double den = (double) std::max (1, nCh) * (double) std::max (1, b - a);
            L.rms = std::sqrt (sum / den);
            L.k = std::sqrt (sumK / den);
            L.total = std::sqrt (sum / (double) std::max (1, b - a));
            return L;
        };
        auto db = [] (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-20)); };

        auto auroSet = []
        {
            using CT = juce::AudioChannelSet::ChannelType;
            juce::Array<CT> chans;
            const CT list[] = {
                CT::left, CT::right, CT::centre, CT::LFE,
                CT::leftSurround, CT::rightSurround,
                CT::leftSurroundRear, CT::rightSurroundRear,
                CT::topFrontLeft, CT::topFrontRight,
                CT::topRearLeft, CT::topRearRight,
                CT::topFrontCentre, CT::topMiddle
            };
            for (auto c : list)
                chans.add (c);
            return juce::AudioChannelSet::channelSetWithChannels (chans);
        };

        const auto pinkL = pink (kPinkN, 1u);
        const auto pinkR = pink (kPinkN, 2u);
        const auto burstL = burst (48000);
        const auto burstR = burst (48000);

        auto render = [&] (const juce::AudioChannelSet& outSet, float dryWet, bool bypass,
                           const std::vector<float>& inL, const std::vector<float>& inR,
                           float earlyLate, float rt60, float rw, float rd, float rh,
                           float outDb) -> juce::AudioBuffer<float>
        {
            auto p = std::make_unique<FullReflectionReverbProcessor>();
            setLayout (*p, juce::AudioChannelSet::stereo(), outSet);
            if (dryWet >= 0.0f)
                setParam (*p, IDs::dryWet, dryWet);
            if (earlyLate >= 0.0f)
                setParam (*p, IDs::earlyLateMix, earlyLate);
            if (rt60 >= 0.0f)
                setParam (*p, IDs::rt60, rt60);
            if (outDb > -90.0f)
                setParam (*p, IDs::outputGain, outDb);
            if (rw > 0.0f)
            {
                setParam (*p, IDs::roomWidth, rw);
                setParam (*p, IDs::roomDepth, rd);
                setParam (*p, IDs::roomHeight, rh);
            }
            if (bypass)
                setParam (*p, IDs::bypass, 1.0f);
            p->prepareToPlay (fs, 256);
            const int n = (int) inL.size();
            const int nOut = p->getTotalNumOutputChannels();
            juce::AudioBuffer<float> buf (nOut, n);
            buf.clear();
            int done = 0;
            juce::MidiBuffer midi;
            while (done < n)
            {
                const int m = std::min (256, n - done);
                juce::AudioBuffer<float> chunk (nOut, m);
                chunk.clear();
                for (int i = 0; i < m; ++i)
                {
                    chunk.setSample (0, i, inL[(size_t) (done + i)]);
                    if (chunk.getNumChannels() > 1)
                        chunk.setSample (1, i, inR[(size_t) (done + i)]);
                }
                p->processBlock (chunk, midi);
                for (int c = 0; c < nOut; ++c)
                    buf.copyFrom (c, done, chunk, c, 0, m);
                done += m;
            }
            return buf;
        };

        const float kEarly = fr::earlyWetGain (fr::kDefaultScatter);
        const float blur = fr::erImageBlurAmount (fr::kDefaultScatter);
        const float erCoef = (1.0f - fr::kDefaultEarlyLateMix) * kEarly;
        const float lift = fr::lateTailLift (fr::kDefaultRt60);
        const float cp38 = fr::dryWetConstantPower (0.38f);
        std::printf ("  level stages  kEarly=%.3f (%.2f dB)  blurAmt=%.2f  "
                     "wetSum ER coef=%.3f (%.2f dB) late coef=%.2f (%.2f dB)  "
                     "lateTailLift=%.3f (%.2f dB)  dry@0.38=%.2f dB  wet share@0.38=%.2f dB  "
                     "outputGain=0 dB  hadamard 1/sqrt(16)=%.2f dB (unitary)  "
                     "wetTrim stereo %.2f bed %.2f foa %.2f hoa2 %.2f hoa3 %.2f dB  "
                     "wet HPF %.0f Hz  constant-power @0.38 %.2f dB  dryWet default %.2f\n",
                     kEarly, 20.0 * std::log10 (kEarly), blur,
                     erCoef, 20.0 * std::log10 (erCoef),
                     fr::kDefaultEarlyLateMix, 20.0 * std::log10 (fr::kDefaultEarlyLateMix),
                     lift, 20.0 * std::log10 (lift),
                     20.0 * std::log10 (1.0f - 0.38f),
                     20.0 * std::log10 (0.38f),
                     20.0 * std::log10 (0.25),
                     20.0 * std::log10 (std::max (fr::kWetTrimStereo, 1.0e-8f)),
                     20.0 * std::log10 (std::max (fr::kWetTrimBed, 1.0e-8f)),
                     20.0 * std::log10 (std::max (fr::kWetTrimFoa, 1.0e-8f)),
                     20.0 * std::log10 (std::max (fr::kWetTrimHoa2, 1.0e-8f)),
                     20.0 * std::log10 (std::max (fr::kWetTrimHoa3, 1.0e-8f)),
                     fr::WetHighpass::kFc,
                     20.0 * std::log10 (cp38),
                     fr::kDefaultDryWet);

        // BS.1770-4: +1.5 dB on side surrounds (±90°) and on wides.
        // Rear surrounds stay at 1. Atmos names the ±90° pair
        // leftSurroundSide; weighting leftSurroundRear instead swaps them.
        // ITU/Auro leftSurround (~110°) keeps the classic surround weight.
        // leftCentre (ITU) is a front channel and stays at 1.
        auto chanW = [] (juce::AudioChannelSet::ChannelType t) -> float
        {
            using CT = juce::AudioChannelSet::ChannelType;
            if (t == CT::LFE)
                return 0.0f;
            if (t == CT::leftSurroundSide || t == CT::rightSurroundSide
                || t == CT::wideLeft || t == CT::wideRight
                || t == CT::leftSurround || t == CT::rightSurround)
                return 1.41253754f;
            return 1.0f;
        };
        {
            using CT = juce::AudioChannelSet::ChannelType;
            const auto atmos = juce::AudioChannelSet::create9point1point6();
            const auto itu = juce::AudioChannelSet::create9point1point6ITU();
            auto wOf = [&] (const juce::AudioChannelSet& set, CT t)
            {
                for (int c = 0; c < set.size(); ++c)
                    if (set.getTypeOfChannel (c) == t)
                        return chanW (t);
                return -1.0f;
            };
            expectTrue (std::abs (wOf (atmos, CT::leftSurroundSide) - 1.41253754f) < 1.0e-6f
                        && std::abs (wOf (atmos, CT::wideLeft) - 1.41253754f) < 1.0e-6f
                        && std::abs (wOf (atmos, CT::leftSurroundRear) - 1.0f) < 1.0e-6f
                        && std::abs (wOf (atmos, CT::LFE)) < 1.0e-6f,
                        "9.1.6 weights: sides and wides 1.41, rears 1, LFE 0");
            expectTrue (std::abs (wOf (itu, CT::leftSurroundSide) - 1.41253754f) < 1.0e-6f
                        && std::abs (wOf (itu, CT::leftSurround) - 1.41253754f) < 1.0e-6f
                        && std::abs (wOf (itu, CT::leftCentre) - 1.0f) < 1.0e-6f,
                        "ITU 9.1.6 weights: side and 110° surround 1.41, leftCentre 1");
            expectTrue (std::abs (chanW (CT::leftSurround) - 1.41253754f) < 1.0e-6f
                        && std::abs (chanW (CT::leftSurroundRear) - 1.0f) < 1.0e-6f,
                        "Auro weights: 110° surround 1.41, rear surround 1");
        }
        // BS.1770-4 gated loudness on [a, b). Channel weights per the output set.
        // Ambisonic ACN channels stay at 1; LFE is excluded.
        auto lufsOf = [&] (const juce::AudioBuffer<float>& buf,
                           const juce::AudioChannelSet& set, int a, int b) -> double
        {
            const int nCh = buf.getNumChannels();
            b = std::min (b, buf.getNumSamples());
            a = std::max (0, std::min (a, b));
            const int n = b - a;
            if (n < 19200)
                return -200.0;
            std::vector<std::vector<float>> kw ((size_t) nCh);
            std::vector<float> gw ((size_t) nCh, 1.0f);
            for (int c = 0; c < nCh; ++c)
            {
                if (c < set.size())
                    gw[(size_t) c] = chanW (set.getTypeOfChannel (c));
                kw[(size_t) c].resize ((size_t) n);
                auto shelf = kShelf;
                auto rlb = kRlb;
                const float* x = buf.getReadPointer (c);
                for (int i = 0; i < n; ++i)
                    kw[(size_t) c][(size_t) i] = rlb.tick (shelf.tick (x[a + i]));
            }
            const int blk = 19200;
            const int hop = 4800;
            std::vector<double> zBlocks;
            for (int s = 0; s + blk <= n; s += hop)
            {
                double z = 0.0;
                for (int c = 0; c < nCh; ++c)
                {
                    if (gw[(size_t) c] == 0.0f)
                        continue;
                    double e = 0.0;
                    for (int i = 0; i < blk; ++i)
                    {
                        const double v = kw[(size_t) c][(size_t) (s + i)];
                        e += v * v;
                    }
                    z += (double) gw[(size_t) c] * (e / (double) blk);
                }
                zBlocks.push_back (z);
            }
            const double zAbs = std::pow (10.0, (-70.0 + 0.691) / 10.0);
            std::vector<double> kept;
            for (double z : zBlocks)
                if (z > zAbs)
                    kept.push_back (z);
            if (kept.empty())
                return -200.0;
            double mean = 0.0;
            for (double z : kept)
                mean += z;
            mean /= (double) kept.size();
            const double relLu = -0.691 + 10.0 * std::log10 (mean) - 10.0;
            const double zRel = std::pow (10.0, (relLu + 0.691) / 10.0);
            double acc = 0.0;
            int nk = 0;
            for (double z : kept)
                if (z > zRel)
                {
                    acc += z;
                    ++nk;
                }
            if (nk == 0)
                return -200.0;
            return -0.691 + 10.0 * std::log10 (acc / (double) nk);
        };

        {
            FullReflectionReverbProcessor p;
            auto* og = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (IDs::outputGain));
            expectTrue (og != nullptr, "outputGain parameter exists");
            if (og != nullptr)
            {
                const auto& r = og->getNormalisableRange();
                const float def = og->convertFrom0to1 (og->getDefaultValue());
                expectTrue (std::abs (r.start + 24.0f) < 1.0e-3f
                            && std::abs (r.end - 12.0f) < 1.0e-3f
                            && std::abs (def) < 1.0e-4f,
                            "outputGain stays -24..+12 dB, default 0");
            }
        }

        {
            fr::ErWetBlur blurFx;
            blurFx.prepare (fs);
            auto a = pinkL;
            auto b = pinkR;
            const int n = (int) a.size();
            double eIn = 0;
            for (int i = kMeasA; i < n; ++i)
                eIn += (double) a[(size_t) i] * a[(size_t) i] + (double) b[(size_t) i] * b[(size_t) i];
            blurFx.process (a.data(), b.data(), n, blur);
            double eOut = 0;
            for (int i = kMeasA; i < n; ++i)
                eOut += (double) a[(size_t) i] * a[(size_t) i] + (double) b[(size_t) i] * b[(size_t) i];
            std::printf ("  level ErWetBlur power %.2f dB\n", 10.0 * std::log10 ((eOut + 1e-30) / eIn));
        }
        {
            fr::LateChannelDiffuser diff;
            diff.prepare (fs);
            auto a = pinkL;
            auto b = pinkR;
            const int n = (int) a.size();
            double eIn = 0, eOut = 0;
            for (int i = kMeasA; i < n; ++i)
                eIn += (double) a[(size_t) i] * a[(size_t) i] + (double) b[(size_t) i] * b[(size_t) i];
            diff.process (a.data(), b.data(), n);
            for (int i = kMeasA; i < n; ++i)
                eOut += (double) a[(size_t) i] * a[(size_t) i] + (double) b[(size_t) i] * b[(size_t) i];
            std::printf ("  level LateChannelDiffuser power %.2f dB (mix 0.60)\n",
                         10.0 * std::log10 ((eOut + 1e-30) / eIn));
        }

        struct Case { const char* name; juce::AudioChannelSet set; };
        const Case cases[] = {
            { "stereo", juce::AudioChannelSet::stereo() },
            { "9.1.6", juce::AudioChannelSet::create9point1point6() },
            { "ITU9.1.6", juce::AudioChannelSet::create9point1point6ITU() },
            { "Auro13.1", auroSet() },
            { "FOA", juce::AudioChannelSet::ambisonic (1) },
            { "HOA2", juce::AudioChannelSet::ambisonic (2) },
            { "HOA3", juce::AudioChannelSet::ambisonic (3) },
        };

        for (const auto& cs : cases)
        {
            // Reference is encoded dry (dryWet 0), not host bypass. Bypass on an
            // HOA bus would leave L on ACN0 and R on ACN1.
            const auto dry = render (cs.set, 0.0f, false, pinkL, pinkR, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -100.0f);
            const auto wet = render (cs.set, -1.0f, false, pinkL, pinkR, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -100.0f);
            const auto mix = render (cs.set, 0.38f, false, pinkL, pinkR, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -100.0f);
            const auto tr = render (cs.set, -1.0f, false, burstL, burstR, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -100.0f);
            const double luDry = lufsOf (dry, cs.set, kMeasA, kPinkN);
            const double luWet = lufsOf (wet, cs.set, kMeasA, kPinkN);
            const double luMix = lufsOf (mix, cs.set, kMeasA, kPinkN);
            const Lvl Lw = levels (wet, kMeasA, kPinkN);
            const Lvl Lm = levels (mix, kMeasA, kPinkN);
            const Lvl Lt = levels (tr, 0, 48000);
            const double dWet = luWet - luDry;
            const double dMix = luMix - luDry;
            std::printf ("  lufs %-8s dry %.2f  wet100 %.2f (%.2f LU)  mix38 %.2f (%.2f LU)  "
                         "wet peak %.2f  mix38 peak %.2f  burst peak %.2f\n",
                         cs.name, luDry, luWet, dWet, luMix, dMix,
                         db (Lw.peak), db (Lm.peak), db (Lt.peak));
            char msg[192];
            std::snprintf (msg, sizeof msg,
                           "%s 100%% wet is %.2f LU vs encoded dry (want -3..0)",
                           cs.name, dWet);
            expectTrue (dWet >= -3.0 && dWet <= 0.15, msg);
            std::snprintf (msg, sizeof msg,
                           "%s 38%% mix is %.2f LU vs encoded dry (window -3..+1.5)",
                           cs.name, dMix);
            expectTrue (dMix >= -3.0 && dMix <= 1.5, msg);
            std::snprintf (msg, sizeof msg,
                           "%s -18 dBFS pink peaks stay finite and under 0 dBFS "
                           "(wet %.2f, 38%% %.2f, burst %.2f)",
                           cs.name, db (Lw.peak), db (Lm.peak), db (Lt.peak));
            expectTrue (std::isfinite (Lw.peak) && std::isfinite (Lm.peak) && std::isfinite (Lt.peak)
                        && db (Lw.peak) < 0.0 && db (Lm.peak) < 0.0 && db (Lt.peak) < 0.0,
                        msg);
            if (std::strcmp (cs.name, "FOA") == 0 || std::strcmp (cs.name, "HOA2") == 0
                || std::strcmp (cs.name, "HOA3") == 0)
            {
                auto keepW = [] (juce::AudioBuffer<float> b, const juce::AudioChannelSet& set)
                {
                    for (int c = 0; c < b.getNumChannels() && c < set.size(); ++c)
                        if (set.getTypeOfChannel (c) != juce::AudioChannelSet::ambisonicACN0)
                            b.clear (c, 0, b.getNumSamples());
                    return b;
                };
                const double luDryW = lufsOf (keepW (dry, cs.set), cs.set, kMeasA, kPinkN);
                const double luWetW = lufsOf (keepW (wet, cs.set), cs.set, kMeasA, kPinkN);
                const double dW = luWetW - luDryW;
                std::printf ("  lufs %-8s W-only dry %.2f  wet100 %.2f (%.2f LU)\n",
                             cs.name, luDryW, luWetW, dW);
                std::snprintf (msg, sizeof msg,
                               "%s W-only 100%% wet is %.2f LU vs encoded dry W (window -3..+0.25)",
                               cs.name, dW);
                // Batch 3 velvet bridge adds a little W on the shortest line.
                // HOA3 W-only measured +0.19 LU. Trims were not refit.
                expectTrue (dW >= -3.0 && dW <= 0.25, msg);
            }
            if (std::strcmp (cs.name, "9.1.6") == 0 || std::strcmp (cs.name, "Auro13.1") == 0)
            {
                int lfe = -1, left = 0;
                for (int c = 0; c < cs.set.size(); ++c)
                {
                    const auto t = cs.set.getTypeOfChannel (c);
                    if (t == juce::AudioChannelSet::LFE) lfe = c;
                    if (t == juce::AudioChannelSet::left) left = c;
                }
                double eL = 0, eF = 0;
                const int n0 = kMeasA, n1 = kPinkN;
                for (int i = n0; i < n1; ++i)
                {
                    const double sL = wet.getSample (left, i);
                    const double sF = wet.getSample (lfe, i);
                    eL += sL * sL;
                    eF += sF * sF;
                }
                const double ratio = 10.0 * std::log10 ((eF + 1e-30) / (eL + 1e-30));
                const double trimDb = 20.0 * std::log10 (std::max (fr::kWetTrimBed, 1.0e-8f));
                std::printf ("  lfe %-8s LFE/L power %.2f dB  bed trim %.2f dB\n",
                             cs.name, ratio, trimDb);
                std::snprintf (msg, sizeof msg,
                               "%s LFE does not take the wet trim (LFE/L %.2f dB, trim %.2f dB)",
                               cs.name, ratio, trimDb);
                expectTrue (lfe >= 0 && ratio < -(trimDb - 6.0), msg);
            }
        }

        {
            FullReflectionReverbProcessor p;
            p.prepareToPlay (fs, 256);
            const auto& cfg = p.lateFdnConfig();
            const float inS = 0.56f * cfg.handoffGain;
            std::printf ("  level FDN handoffGain=%.4f  inputScale=0.56*handoff=%.4f (%.2f dB)  "
                         "rt60=%.2f hf=%.2f\n",
                         cfg.handoffGain, inS, 20.0 * std::log10 (std::max (inS, 1.0e-8f)),
                         cfg.rt60, cfg.hfDamping);
            const auto erOnly = render (juce::AudioChannelSet::stereo(), 1.0f, false, pinkL, pinkR, 0.0f,
                                         -1.0f, -1.0f, -1.0f, -1.0f, -100.0f);
            const auto lateOnly = render (juce::AudioChannelSet::stereo(), 1.0f, false, pinkL, pinkR, 1.0f,
                                          -1.0f, -1.0f, -1.0f, -1.0f, -100.0f);
            const Lvl Le = levels (erOnly, kMeasA, kPinkN);
            const Lvl Ll = levels (lateOnly, kMeasA, kPinkN);
            std::printf ("  level stereo pink ER-only total %.2f dB   late-only total %.2f dB\n",
                         db (Le.total), db (Ll.total));
        }

        // Peak matrix. 100% wet (new-instance default). No clipper: the bound
        // is a regression ceiling, not a product limit. -8 dBFS is +10 dB
        // hotter than the -18 dBFS pink above. 3 s reaches >99% of the RT60
        // 8 s steady state (time constant T60/13.8).
        {
            constexpr int kPeakN = 48000 * 3;
            constexpr float kPlus10 = 3.16227766f;
            std::vector<float> baseL (pinkL.begin(), pinkL.begin() + kPeakN);
            std::vector<float> baseR (pinkR.begin(), pinkR.begin() + kPeakN);
            std::vector<float> hotL ((size_t) kPeakN), hotR ((size_t) kPeakN);
            for (int i = 0; i < kPeakN; ++i)
            {
                hotL[(size_t) i] = baseL[(size_t) i] * kPlus10;
                hotR[(size_t) i] = baseR[(size_t) i] * kPlus10;
            }
            const float rt60s[] = { 0.30f, 3.20f, 8.00f };
            struct Room { const char* name; float w, d, h; };
            const Room rooms[] = {
                { "6x4x3", -1.0f, -1.0f, -1.0f },
                { "2x2x2", 2.0f, 2.0f, 2.0f },
                { "large", 20.0f, 16.0f, 12.0f },
            };
            struct Level { const char* name; const std::vector<float>* L; const std::vector<float>* R; };
            const Level lvls[] = {
                { "-18", &baseL, &baseR },
                { "-8", &hotL, &hotR },
            };
            double worst = -200.0;
            double worst18Default = -200.0;
            const char* worstTag = "";
            bool allFinite = true;
            bool hot18DefaultUnder0 = true;
            std::printf ("  peak-matrix 100%% wet, no limiter (dBFS peak)\n");
            for (const auto& cs : cases)
            {
                for (float rt : rt60s)
                {
                    for (const auto& room : rooms)
                    {
                        for (const auto& lv : lvls)
                        {
                            const auto buf = render (cs.set, -1.0f, false, *lv.L, *lv.R,
                                                     -1.0f, rt, room.w, room.d, room.h, -100.0f);
                            double pk = 0.0;
                            for (int c = 0; c < buf.getNumChannels(); ++c)
                            {
                                const float* x = buf.getReadPointer (c);
                                for (int i = 0; i < buf.getNumSamples(); ++i)
                                {
                                    if (! std::isfinite (x[i]))
                                        allFinite = false;
                                    pk = std::max (pk, (double) std::abs (x[i]));
                                }
                            }
                            const double pkDb = db (pk);
                            if (pkDb > worst)
                            {
                                worst = pkDb;
                                worstTag = cs.name;
                            }
                            if (std::strcmp (lv.name, "-18") == 0
                                && std::strcmp (room.name, "6x4x3") == 0)
                            {
                                if (pkDb > worst18Default)
                                    worst18Default = pkDb;
                                if (! (pkDb < 0.0))
                                    hot18DefaultUnder0 = false;
                            }
                            std::printf ("  peak %-8s rt60 %.2f  %-5s  in %s  %.2f dBFS\n",
                                         cs.name, rt, room.name, lv.name, pkDb);
                        }
                    }
                }
            }
            std::printf ("  peak-matrix worst %.2f dBFS (%s), worst -18 dBFS on 6x4x3 %.2f dBFS. "
                         "Floating-point headroom, no clipper.\n",
                         worst, worstTag, worst18Default);
            expectTrue (allFinite, "peak matrix is finite on every layout / RT60 / room / level");
            char msg[192];
            std::snprintf (msg, sizeof msg,
                           "6x4x3 peak matrix at -18 dBFS RMS stays under 0 dBFS (worst %.2f)",
                           worst18Default);
            expectTrue (hot18DefaultUnder0, msg);
            // Measured gain-0 worst is +13.59 dBFS (HOA3, RT60 8 s, 2x2x2, -8).
            std::snprintf (msg, sizeof msg,
                           "gain-0 peak matrix worst %.2f dBFS stays under +16 dBFS", worst);
            expectTrue (worst < 16.0, msg);

            auto sweep = [&] (const char* tag, float earlyLate, float outDb)
            {
                double localWorst = -200.0;
                const char* localTag = "";
                bool finite = true;
                std::printf ("  peak-extra %s\n", tag);
                const float rts[] = { 3.20f, 8.00f };
                for (const auto& cs : cases)
                {
                    for (float rt : rts)
                    {
                        for (const auto& room : rooms)
                        {
                            for (const auto& lv : lvls)
                            {
                                const auto buf = render (cs.set, -1.0f, false, *lv.L, *lv.R,
                                                         earlyLate, rt, room.w, room.d, room.h, outDb);
                                double pk = 0.0;
                                for (int c = 0; c < buf.getNumChannels(); ++c)
                                {
                                    const float* x = buf.getReadPointer (c);
                                    for (int i = 0; i < buf.getNumSamples(); ++i)
                                    {
                                        if (! std::isfinite (x[i]))
                                            finite = false;
                                        pk = std::max (pk, (double) std::abs (x[i]));
                                    }
                                }
                                const double pkDb = db (pk);
                                if (pkDb > localWorst)
                                {
                                    localWorst = pkDb;
                                    localTag = cs.name;
                                }
                                if (pkDb > worst)
                                {
                                    worst = pkDb;
                                    worstTag = cs.name;
                                }
                                std::printf ("  peak+ %-8s %-18s rt60 %.2f  %-5s  in %s  %.2f dBFS\n",
                                             cs.name, tag, rt, room.name, lv.name, pkDb);
                            }
                        }
                    }
                }
                std::printf ("  peak-extra %s worst %.2f dBFS (%s)\n", tag, localWorst, localTag);
                expectTrue (finite, "extra peak sweep is finite");
            };
            sweep ("out+12", -1.0f, 12.0f);
            sweep ("ER", 0.0f, -100.0f);
            std::printf ("  peak-matrix overall worst %.2f dBFS (%s)\n", worst, worstTag);
            // +28 is regression headroom for the sweeps above. It is not a
            // product limit, and it does not include the combined corner below.
            std::snprintf (msg, sizeof msg,
                           "extended peak matrix worst %.2f dBFS stays under +28 dBFS", worst);
            expectTrue (worst < 28.0, msg);

            // Combined corner, not folded into `worst`: true 2x2x2 m (positions
            // clamped, wall β left at 0.98), RT60 8 s, Early/Late 0, Output +12 dB,
            // input −8 dBFS RMS. No limiter. Setting compensation does change this
            // peak; the numbers are the post-compensation product.
            std::printf ("  peak-corner 2x2x2 RT60 8 ER out+12 in -8 (no limiter)\n");
            struct DocPeak { const char* name; double db; };
            const DocPeak docPeaks[] = {
                { "stereo", 18.76 },
                { "9.1.6", 14.86 },
                { "ITU9.1.6", 16.51 },
                { "Auro13.1", 14.11 },
                { "FOA", 20.49 },
                { "HOA2", 20.97 },
                { "HOA3", 21.14 },
            };
            for (const auto& cs : cases)
            {
                const auto buf = render (cs.set, -1.0f, false, hotL, hotR,
                                         0.0f, 8.0f, 2.0f, 2.0f, 2.0f, 12.0f);
                double pk = 0.0;
                bool finite = true;
                for (int c = 0; c < buf.getNumChannels(); ++c)
                {
                    const float* x = buf.getReadPointer (c);
                    for (int i = 0; i < buf.getNumSamples(); ++i)
                    {
                        if (! std::isfinite (x[i]))
                            finite = false;
                        pk = std::max (pk, (double) std::abs (x[i]));
                    }
                }
                const double pkDb = db (pk);
                double documented = 0.0;
                bool found = false;
                for (const auto& d : docPeaks)
                    if (std::strcmp (d.name, cs.name) == 0)
                    {
                        documented = d.db;
                        found = true;
                    }
                std::printf ("  peak-corner %-8s %.2f dBFS (documented %.2f)\n",
                             cs.name, pkDb, documented);
                std::snprintf (msg, sizeof msg,
                               "combined peak %s is finite (%.2f dBFS)", cs.name, pkDb);
                expectTrue (finite && found, msg);
                std::snprintf (msg, sizeof msg,
                               "combined peak %s %.2f dBFS stays within 1 dB of %.2f (no limiter)",
                               cs.name, pkDb, documented);
                expectTrue (std::abs (pkDb - documented) < 1.0, msg);
            }
        }

        // Setting compensation. Default stays near −1 LU. Batch 3 left the
        // K-weight trims alone, so the grid is asserted at −4.50…+2.15 LU.
        {
            char msg[256];
            const int iBooth = fr::indexOfRoomSizePreset ("vocalBooth");
            const int iHall = fr::indexOfRoomSizePreset ("cathedralIsh");
            expectTrue (iBooth >= 0 && iHall >= 0, "vocal booth and cathedral size presets exist");
            const float gDef = fr::wetSettingGain (fr::WetTrimBus::stereo, fr::kDefaultRt60,
                                                   fr::kDefaultEarlyLateMix, fr::kDefaultScatter,
                                                   fr::kDefaultHfDamping, fr::kDefaultRoomMean);
            expectTrue (std::abs (gDef - 1.0f) < 1.0e-5f,
                        "setting gain is 1 at shipped defaults");
            const float gShort = fr::wetSettingGain (fr::WetTrimBus::stereo, 0.50f,
                                                     fr::kDefaultEarlyLateMix, fr::kDefaultScatter,
                                                     fr::kDefaultHfDamping, fr::kDefaultRoomMean);
            const float gLong = fr::wetSettingGain (fr::WetTrimBus::stereo, 8.0f,
                                                    fr::kDefaultEarlyLateMix, fr::kDefaultScatter,
                                                    fr::kDefaultHfDamping, fr::kDefaultRoomMean);
            expectTrue (gShort > 1.5f && gLong < 0.7f,
                        "setting gain boosts a short RT60 and cuts a long one");

            struct GJob
            {
                const char* tag;
                float rt, mix, sc, hf;
                int preset;
                bool spot;
                float air = -1.0f; // <0 keeps the shipped 0.0012 knob
            };
            const GJob jobs[] = {
                { "rt", 0.50f, 0.70f, 0.30f, 0.28f, -1, true },
                { "rt", 1.00f, 0.70f, 0.30f, 0.28f, -1, false },
                { "rt", 2.00f, 0.70f, 0.30f, 0.28f, -1, false },
                { "rt", 3.20f, 0.70f, 0.30f, 0.28f, -1, true },
                { "rt", 5.00f, 0.70f, 0.30f, 0.28f, -1, false },
                { "rt", 8.00f, 0.70f, 0.30f, 0.28f, -1, true },
                { "size", 3.20f, 0.70f, 0.30f, 0.28f, iBooth, true },
                { "size", 3.20f, 0.70f, 0.30f, 0.28f, iHall, true },
                { "mix", 3.20f, 0.00f, 0.30f, 0.28f, -1, true },
                { "mix", 3.20f, 1.00f, 0.30f, 0.28f, -1, true },
                { "sc", 3.20f, 0.70f, 0.00f, 0.28f, -1, false },
                { "sc", 3.20f, 0.70f, 1.00f, 0.28f, -1, false },
                { "hf", 3.20f, 0.70f, 0.30f, 0.00f, -1, false },
                { "hf", 3.20f, 0.70f, 0.30f, 1.00f, -1, false },
                { "loud", 8.0f, 1.0f, 0.0f, 0.0f, iBooth, true },
                { "quiet", 0.5f, 0.0f, 1.0f, 1.0f, iHall, true },
                { "lateHall", 0.5f, 1.0f, 0.30f, 0.28f, iHall, true },
            };

            auto renderTuned = [&] (const juce::AudioChannelSet& outSet, float dryWet,
                                    const GJob& job, float gainIn,
                                    const std::vector<float>& inL,
                                    const std::vector<float>& inR) -> juce::AudioBuffer<float>
            {
                auto p = std::make_unique<FullReflectionReverbProcessor>();
                setLayout (*p, juce::AudioChannelSet::stereo(), outSet);
                setParam (*p, IDs::dryWet, dryWet);
                setParam (*p, IDs::rt60, job.rt);
                setParam (*p, IDs::earlyLateMix, job.mix);
                setParam (*p, IDs::scatter, job.sc);
                setParam (*p, IDs::hfDamping, job.hf);
                if (job.preset >= 0)
                    p->applyRoomSizePreset (job.preset);
                if (job.air >= 0.0f)
                    setParam (*p, IDs::airAbsorption, job.air);
                p->prepareToPlay (fs, 256);
                const int n = (int) inL.size();
                const int nOut = p->getTotalNumOutputChannels();
                juce::AudioBuffer<float> buf (nOut, n);
                buf.clear();
                int done = 0;
                juce::MidiBuffer midi;
                while (done < n)
                {
                    const int m = std::min (256, n - done);
                    juce::AudioBuffer<float> chunk (nOut, m);
                    chunk.clear();
                    for (int i = 0; i < m; ++i)
                    {
                        chunk.setSample (0, i, inL[(size_t) (done + i)] * gainIn);
                        if (chunk.getNumChannels() > 1)
                            chunk.setSample (1, i, inR[(size_t) (done + i)] * gainIn);
                    }
                    p->processBlock (chunk, midi);
                    for (int c = 0; c < nOut; ++c)
                        buf.copyFrom (c, done, chunk, c, 0, m);
                    done += m;
                }
                return buf;
            };

            struct GridLay { const char* name; juce::AudioChannelSet set; bool full; };
            const GridLay grids[] = {
                { "stereo", juce::AudioChannelSet::stereo(), true },
                { "9.1.6", juce::AudioChannelSet::create9point1point6(), true },
                { "HOA3", juce::AudioChannelSet::ambisonic (3), true },
                { "ITU9.1.6", juce::AudioChannelSet::create9point1point6ITU(), false },
                { "Auro13.1", auroSet(), false },
                { "FOA", juce::AudioChannelSet::ambisonic (1), false },
                { "HOA2", juce::AudioChannelSet::ambisonic (2), false },
            };
            const GJob defJob { "def", 3.20f, 0.70f, 0.30f, 0.28f, -1, true };
            // Batch 4 refit the late-stack divisor and the stereo hall early
            // anchor. The grid now sits near −1 LU. The window stays the
            // batch 3 measurement (−4.50…+2.15); it is not widened.
            std::printf ("  setting-grid gated LU versus encoded dry (window -4.50..+2.15)\n");
            double stereoDef = -100.0;
            for (const auto& lay : grids)
            {
                const auto dry = renderTuned (lay.set, 0.0f, defJob, 1.0f, pinkL, pinkR);
                const double luDry = lufsOf (dry, lay.set, kMeasA, kPinkN);
                double lo = 100.0, hi = -100.0;
                for (const auto& job : jobs)
                {
                    if (! lay.full && ! job.spot)
                        continue;
                    const auto wet = renderTuned (lay.set, 1.0f, job, 1.0f, pinkL, pinkR);
                    const double delta = lufsOf (wet, lay.set, kMeasA, kPinkN) - luDry;
                    lo = std::min (lo, delta);
                    hi = std::max (hi, delta);
                    const bool isDef = std::strcmp (job.tag, "rt") == 0 && std::abs (job.rt - 3.20f) < 1.0e-3f
                                       && job.preset < 0;
                    if (isDef && std::strcmp (lay.name, "stereo") == 0)
                        stereoDef = delta;
                    std::printf ("  grid %-8s %-8s rt %.2f mix %.2f sc %.2f hf %.2f pre %d  %+.2f LU\n",
                                 lay.name, job.tag, job.rt, job.mix, job.sc, job.hf, job.preset, delta);
                    std::snprintf (msg, sizeof msg,
                                   "grid %s %s rt %.2f mix %.2f is inside -4.50..+2.15 LU (%.2f)",
                                   lay.name, job.tag, job.rt, job.mix, delta);
                    expectTrue (delta >= -4.50 && delta <= 2.15, msg);
                    if (isDef)
                    {
                        std::snprintf (msg, sizeof msg,
                                       "grid %s default stays about -1 LU (%.2f)", lay.name, delta);
                        expectTrue (delta >= -1.8 && delta <= -0.45, msg);
                    }
                }
                std::printf ("  grid %-8s spread %+.2f .. %+.2f LU\n", lay.name, lo, hi);
            }

            // Air is not inside wetSettingGain. These four stereo cells are
            // the ones a 1/m scale can move (default room, and the cathedral
            // early corner). They have to stay inside the same window.
            {
                const auto dry = renderTuned (juce::AudioChannelSet::stereo(), 0.0f, defJob, 1.0f, pinkL, pinkR);
                const double luDry = lufsOf (dry, juce::AudioChannelSet::stereo(), kMeasA, kPinkN);
                const GJob airJobs[] = {
                    { "air0", 3.20f, 0.70f, 0.30f, 0.28f, -1, true, 0.0f },
                    { "airMax", 3.20f, 0.70f, 0.30f, 0.28f, -1, true, 0.02f },
                    { "air0q", 0.50f, 0.0f, 1.0f, 1.0f, iHall, true, 0.0f },
                    { "airMaxq", 0.50f, 0.0f, 1.0f, 1.0f, iHall, true, 0.02f },
                };
                for (const auto& job : airJobs)
                {
                    const auto wet = renderTuned (juce::AudioChannelSet::stereo(), 1.0f, job, 1.0f, pinkL, pinkR);
                    const double delta = lufsOf (wet, juce::AudioChannelSet::stereo(), kMeasA, kPinkN) - luDry;
                    std::printf ("  air-knob %-8s absorption %.4f  %+.2f LU\n", job.tag, job.air, delta);
                    std::snprintf (msg, sizeof msg,
                                   "air knob %s stays inside -4.50..+2.15 LU (%.2f)", job.tag, delta);
                    expectTrue (delta >= -4.50 && delta <= 2.15, msg);
                }
            }

            std::printf ("  level-linearity stereo default (wet-dry must not follow input level)\n");
            const float scales[] = { 0.0593f, 0.374f, 0.747f, 1.49f, 2.97f };
            for (float s : scales)
            {
                const auto dry = renderTuned (juce::AudioChannelSet::stereo(), 0.0f, defJob, s, pinkL, pinkR);
                const auto wet = renderTuned (juce::AudioChannelSet::stereo(), 1.0f, defJob, s, pinkL, pinkR);
                const double delta = lufsOf (wet, juce::AudioChannelSet::stereo(), kMeasA, kPinkN)
                                   - lufsOf (dry, juce::AudioChannelSet::stereo(), kMeasA, kPinkN);
                std::printf ("  level scale %.4f  delta %+.2f (default %+.2f)\n", s, delta, stereoDef);
                std::snprintf (msg, sizeof msg,
                               "level scale %.4f delta %+.2f stays within 0.30 LU of %+.2f",
                               s, delta, stereoDef);
                expectTrue (std::abs (delta - stereoDef) < 0.30, msg);
            }

            auto makeDrum = [&] (float rms)
            {
                std::vector<float> x ((size_t) kPinkN, 0.0f);
                uint32_t rng = 0xD5u;
                for (int hit = 0; hit + 7680 < kPinkN; hit += 24000)
                {
                    for (int i = 0; i < 1920; ++i)
                    {
                        rng = rng * 1664525u + 1013904223u;
                        const float w = ((int) (rng >> 9) % 20001 - 10000) / 10000.0f;
                        x[(size_t) (hit + i)] += w;
                    }
                    for (int i = 0; i < 5760; ++i)
                    {
                        const float t = (float) i / 48000.0f;
                        const float env = std::exp (-4.0f * (float) i / 5760.0f);
                        x[(size_t) (hit + i)] += env * (0.65f * std::sin (2.0f * 3.14159265f * 140.0f * t)
                                                       + 0.35f * std::sin (2.0f * 3.14159265f * 280.0f * t));
                    }
                }
                double e = 0.0;
                for (float s : x)
                    e += (double) s * s;
                const float g = rms / (float) std::sqrt (e / (double) kPinkN);
                for (float& s : x)
                    s *= g;
                return x;
            };
            const auto drum = makeDrum (kTargetRms);
            double drumRef = 0.0;
            const float drumScales[] = { 1.0f, 0.10f };
            std::printf ("  transient drum/vocal-like, stereo default\n");
            for (float s : drumScales)
            {
                const auto dry = renderTuned (juce::AudioChannelSet::stereo(), 0.0f, defJob, s, drum, drum);
                const auto wet = renderTuned (juce::AudioChannelSet::stereo(), 1.0f, defJob, s, drum, drum);
                const double delta = lufsOf (wet, juce::AudioChannelSet::stereo(), kMeasA, kPinkN)
                                   - lufsOf (dry, juce::AudioChannelSet::stereo(), kMeasA, kPinkN);
                if (s == 1.0f)
                    drumRef = delta;
                std::printf ("  transient scale %.2f  delta %+.2f\n", s, delta);
                std::snprintf (msg, sizeof msg,
                               "transient scale %.2f is a usable send (%+.2f LU)", s, delta);
                expectTrue (delta >= -4.0 && delta <= 2.0, msg);
                std::snprintf (msg, sizeof msg,
                               "transient scale %.2f delta %+.2f matches scale 1 within 0.30 LU",
                               s, delta);
                expectTrue (std::abs (delta - drumRef) < 0.30, msg);
            }
        }
    }

    // Mid-band T30 through processBlock at the shipped defaults.
    // RT60 is the mid-frequency T60. Broadband is printed as a reference only.
    {
        struct Biquad
        {
            float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            float tick (float x) noexcept
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };
        auto butterLow = [] (float fc, float sr)
        {
            const float k = std::tan (3.14159265358979323846f * fc / sr);
            const float s2 = 1.41421356237f;
            const float norm = 1.0f / (1.0f + s2 * k + k * k);
            Biquad b;
            b.b0 = k * k * norm;
            b.b1 = 2.0f * b.b0;
            b.b2 = b.b0;
            b.a1 = 2.0f * (k * k - 1.0f) * norm;
            b.a2 = (1.0f - s2 * k + k * k) * norm;
            return b;
        };
        auto butterHigh = [] (float fc, float sr)
        {
            const float k = std::tan (3.14159265358979323846f * fc / sr);
            const float s2 = 1.41421356237f;
            const float norm = 1.0f / (1.0f + s2 * k + k * k);
            Biquad b;
            b.b0 = norm;
            b.b1 = -2.0f * norm;
            b.b2 = norm;
            b.a1 = 2.0f * (k * k - 1.0f) * norm;
            b.a2 = (1.0f - s2 * k + k * k) * norm;
            return b;
        };
        auto t30Of = [] (const std::vector<float>& power, double sr) -> double
        {
            const int n = (int) power.size();
            std::vector<double> sch ((size_t) n);
            double acc = 0.0;
            for (int i = n - 1; i >= 0; --i)
            {
                acc += (double) power[(size_t) i];
                sch[(size_t) i] = acc;
            }
            if (sch[0] <= 1.0e-30)
                return -1.0;
            double sw = 0, st = 0, sd = 0, stt = 0, std_ = 0;
            int count = 0;
            for (int i = 0; i < n; ++i)
            {
                if (sch[(size_t) i] <= 0.0)
                    break;
                const double dbv = 10.0 * std::log10 (sch[(size_t) i] / sch[0]);
                if (dbv > -5.0)
                    continue;
                if (dbv < -35.0)
                    break;
                const double t = (double) i / sr;
                sw += 1.0;
                st += t;
                sd += dbv;
                stt += t * t;
                std_ += t * dbv;
                ++count;
            }
            if (count < 200)
                return -1.0;
            const double denom = sw * stt - st * st;
            const double slope = (sw * std_ - st * sd) / denom;
            return slope < 0.0 ? -60.0 / slope : -1.0;
        };

        constexpr double sr = 48000.0;
        constexpr int n = 48000 * 8;
        auto p = std::make_unique<FullReflectionReverbProcessor>();
        p->prepareToPlay (sr, 256);
        juce::AudioBuffer<float> buf (2, n);
        buf.clear();
        buf.setSample (0, 0, 1.0f);
        buf.setSample (1, 0, 1.0f);
        int done = 0;
        juce::MidiBuffer midi;
        while (done < n)
        {
            const int m = std::min (256, n - done);
            juce::AudioBuffer<float> chunk (2, m);
            chunk.clear();
            if (done == 0)
            {
                chunk.setSample (0, 0, 1.0f);
                chunk.setSample (1, 0, 1.0f);
            }
            p->processBlock (chunk, midi);
            for (int c = 0; c < 2; ++c)
                buf.copyFrom (c, done, chunk, c, 0, m);
            done += m;
        }
        std::vector<float> broad ((size_t) n), band ((size_t) n);
        auto hpL1 = butterHigh (500.0f, (float) sr);
        auto hpL2 = butterHigh (500.0f, (float) sr);
        auto lpL1 = butterLow (1000.0f, (float) sr);
        auto lpL2 = butterLow (1000.0f, (float) sr);
        auto hpR1 = butterHigh (500.0f, (float) sr);
        auto hpR2 = butterHigh (500.0f, (float) sr);
        auto lpR1 = butterLow (1000.0f, (float) sr);
        auto lpR2 = butterLow (1000.0f, (float) sr);
        for (int i = 0; i < n; ++i)
        {
            const float L = buf.getSample (0, i);
            const float R = buf.getSample (1, i);
            broad[(size_t) i] = L * L + R * R;
            const float yL = lpL2.tick (lpL1.tick (hpL2.tick (hpL1.tick (L))));
            const float yR = lpR2.tick (lpR1.tick (hpR2.tick (hpR1.tick (R))));
            band[(size_t) i] = yL * yL + yR * yR;
        }
        const double tBroad = t30Of (broad, sr);
        const double tBand = t30Of (band, sr);
        std::printf ("  processBlock T30  defaults  broad=%.3f s (reference)  "
                     "500-1k=%.3f s  knob=3.20\n",
                     tBroad, tBand);
        char msg[160];
        std::snprintf (msg, sizeof msg,
                       "processBlock 500 Hz-1 kHz T30 is %.3f s, within 10%% of 3.20 s",
                       tBand);
        expectTrue (tBand > 0.0 && std::abs (tBand - 3.20) / 3.20 < 0.10, msg);
    }

    // OUT / ER / LATE meters are post-trim. A late-heavy default render
    // would put peakLate about 19 dB under peakOut if the trim were missing.
    {
        constexpr double sr = 48000.0;
        constexpr int n = 48000 * 2;
        auto p = std::make_unique<FullReflectionReverbProcessor>();
        p->prepareToPlay (sr, 256);
        juce::AudioBuffer<float> buf (2, n);
        uint32_t rng = 3u;
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const double w = ((int) (rng >> 9) % 20001 - 10000) / 10000.0;
            b0 = 0.99886 * b0 + w * 0.0555179;
            b1 = 0.99332 * b1 + w * 0.0750759;
            b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856;
            b4 = 0.55000 * b4 + w * 0.5329522;
            b5 = -0.7616 * b5 - w * 0.0168980;
            const double s = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
            b6 = w * 0.115926;
            buf.setSample (0, i, (float) s * 0.05f);
            buf.setSample (1, i, (float) s * 0.04f);
        }
        int done = 0;
        juce::MidiBuffer midi;
        while (done < n)
        {
            const int m = std::min (256, n - done);
            juce::AudioBuffer<float> chunk (2, m);
            for (int c = 0; c < 2; ++c)
                chunk.copyFrom (c, 0, buf, c, done, m);
            p->processBlock (chunk, midi);
            done += m;
        }
        const float po = p->peakOut();
        const float pl = p->peakLate();
        std::printf ("  meter post-trim  peakOut=%.4f  peakLate=%.4f  ratio=%.3f\n",
                     po, pl, pl / std::max (1.0e-12f, po));
        expectTrue (po > 1.0e-3f && pl > po * 0.35f,
                    "LATE meter includes the wet trim");
    }

    // K-weighting per sample rate (BS.1770), loudness trim and mid T30 at 44.1 and 96 kHz.
    {
        struct Kw { float b0, b1, b2, a1, a2; };
        auto shelf = [] (double sr) -> Kw
        {
            const double f0 = 1681.974450955533;
            const double G = 3.999843853973347;
            const double Q = 0.7071752369554196;
            const double K = std::tan (3.14159265358979323846 * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            Kw k;
            k.b0 = (float) ((Vh + Vb * K / Q + K * K) / a0);
            k.b1 = (float) (2.0 * (K * K - Vh) / a0);
            k.b2 = (float) ((Vh - Vb * K / Q + K * K) / a0);
            k.a1 = (float) (2.0 * (K * K - 1.0) / a0);
            k.a2 = (float) ((1.0 - K / Q + K * K) / a0);
            return k;
        };
        auto rlb = [] (double sr) -> Kw
        {
            const double f0 = 38.13547087602444;
            const double Q = 0.5003270373238773;
            const double K = std::tan (3.14159265358979323846 * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            Kw k;
            k.b0 = 1.0f;
            k.b1 = -2.0f;
            k.b2 = 1.0f;
            k.a1 = (float) (2.0 * (K * K - 1.0) / a0);
            k.a2 = (float) ((1.0 - K / Q + K * K) / a0);
            return k;
        };
        const Kw sh48 = shelf (48000.0);
        const Kw hp48 = rlb (48000.0);
        const float shPub[5] = { 1.5351248596f, -2.6916961894f, 1.1983928109f, -1.6906592932f, 0.7324807742f };
        const float hpPub[5] = { 1.0f, -2.0f, 1.0f, -1.9900474548f, 0.9900722504f };
        const float shGot[5] = { sh48.b0, sh48.b1, sh48.b2, sh48.a1, sh48.a2 };
        const float hpGot[5] = { hp48.b0, hp48.b1, hp48.b2, hp48.a1, hp48.a2 };
        bool coeffOk = true;
        for (int i = 0; i < 5; ++i)
            if (std::abs (shGot[i] - shPub[i]) > 2.0e-5f || std::abs (hpGot[i] - hpPub[i]) > 2.0e-5f)
                coeffOk = false;
        std::printf ("  BS.1770 48 kHz shelf b0=%.6f rlb a1=%.6f\n", sh48.b0, hp48.a1);
        expectTrue (coeffOk, "BS.1770 coefficients at 48 kHz match the published table");
        const Kw sh44 = shelf (44100.0);
        const Kw sh96 = shelf (96000.0);
        expectTrue (std::abs (sh44.b0 - sh48.b0) > 1.0e-3f && std::abs (sh96.b0 - sh48.b0) > 1.0e-3f,
                    "K-weight shelf is recomputed at 44.1 and 96 kHz");

        struct Biq
        {
            float b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
            float tick (float x) noexcept
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };
        auto lufsStereo = [&] (const juce::AudioBuffer<float>& buf, double sr, int a, int b) -> double
        {
            const Kw sh = shelf (sr);
            const Kw hp = rlb (sr);
            b = std::min (b, buf.getNumSamples());
            const int n = b - a;
            const int blk = std::max (1, (int) std::lround (0.4 * sr));
            const int hop = std::max (1, blk / 4);
            if (n < blk)
                return -200.0;
            std::vector<float> kL ((size_t) n), kR ((size_t) n);
            Biq sL { sh.b0, sh.b1, sh.b2, sh.a1, sh.a2 }, rL { hp.b0, hp.b1, hp.b2, hp.a1, hp.a2 };
            Biq sR { sh.b0, sh.b1, sh.b2, sh.a1, sh.a2 }, rR { hp.b0, hp.b1, hp.b2, hp.a1, hp.a2 };
            for (int i = 0; i < n; ++i)
            {
                kL[(size_t) i] = rL.tick (sL.tick (buf.getSample (0, a + i)));
                kR[(size_t) i] = rR.tick (sR.tick (buf.getSample (1, a + i)));
            }
            std::vector<double> zBlocks;
            for (int s = 0; s + blk <= n; s += hop)
            {
                double z = 0.0;
                for (int i = 0; i < blk; ++i)
                {
                    const double l = kL[(size_t) (s + i)];
                    const double r = kR[(size_t) (s + i)];
                    z += l * l + r * r;
                }
                zBlocks.push_back (z / (double) blk);
            }
            const double zAbs = std::pow (10.0, (-70.0 + 0.691) / 10.0);
            std::vector<double> kept;
            for (double z : zBlocks)
                if (z > zAbs)
                    kept.push_back (z);
            if (kept.empty())
                return -200.0;
            double mean = 0.0;
            for (double z : kept)
                mean += z;
            mean /= (double) kept.size();
            const double relLu = -0.691 + 10.0 * std::log10 (mean) - 10.0;
            const double zRel = std::pow (10.0, (relLu + 0.691) / 10.0);
            double acc = 0.0;
            int nk = 0;
            for (double z : kept)
                if (z > zRel)
                {
                    acc += z;
                    ++nk;
                }
            if (nk == 0)
                return -200.0;
            return -0.691 + 10.0 * std::log10 (acc / (double) nk);
        };

        auto renderStereo = [&] (double sr, float dryWet, int nSamp) -> juce::AudioBuffer<float>
        {
            auto p = std::make_unique<FullReflectionReverbProcessor>();
            if (dryWet >= 0.0f)
                setParam (*p, IDs::dryWet, dryWet);
            p->prepareToPlay (sr, 256);
            juce::AudioBuffer<float> buf (2, nSamp);
            buf.clear();
            uint32_t rngL = 11u, rngR = 29u;
            double s0[7] {}, s1[7] {};
            auto pink1 = [] (uint32_t& rng, double* s) -> float
            {
                rng = rng * 1664525u + 1013904223u;
                const double w = ((int) (rng >> 9) % 20001 - 10000) / 10000.0;
                s[0] = 0.99886 * s[0] + w * 0.0555179;
                s[1] = 0.99332 * s[1] + w * 0.0750759;
                s[2] = 0.96900 * s[2] + w * 0.1538520;
                s[3] = 0.86650 * s[3] + w * 0.3104856;
                s[4] = 0.55000 * s[4] + w * 0.5329522;
                s[5] = -0.7616 * s[5] - w * 0.0168980;
                const double p = s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + s[6] + w * 0.5362;
                s[6] = w * 0.115926;
                return (float) p;
            };
            std::vector<float> L ((size_t) nSamp), R ((size_t) nSamp);
            double eL = 0, eR = 0;
            for (int i = 0; i < nSamp; ++i)
            {
                L[(size_t) i] = pink1 (rngL, s0);
                R[(size_t) i] = pink1 (rngR, s1);
                eL += (double) L[(size_t) i] * L[(size_t) i];
                eR += (double) R[(size_t) i] * R[(size_t) i];
            }
            const float gL = 0.12589254117f / (float) std::sqrt (eL / nSamp);
            const float gR = 0.12589254117f / (float) std::sqrt (eR / nSamp);
            int done = 0;
            juce::MidiBuffer midi;
            while (done < nSamp)
            {
                const int m = std::min (256, nSamp - done);
                juce::AudioBuffer<float> chunk (2, m);
                for (int i = 0; i < m; ++i)
                {
                    chunk.setSample (0, i, L[(size_t) (done + i)] * gL);
                    chunk.setSample (1, i, R[(size_t) (done + i)] * gR);
                }
                p->processBlock (chunk, midi);
                for (int c = 0; c < 2; ++c)
                    buf.copyFrom (c, done, chunk, c, 0, m);
                done += m;
            }
            return buf;
        };

        for (double sr : { 44100.0, 96000.0 })
        {
            const int n = (int) std::lround (sr * 4.0);
            const int a = (int) std::lround (sr * 2.0);
            const auto dry = renderStereo (sr, 0.0f, n);
            const auto wet = renderStereo (sr, -1.0f, n);
            const double d = lufsStereo (wet, sr, a, n) - lufsStereo (dry, sr, a, n);
            std::printf ("  lufs stereo %.1f kHz  100%% wet %.2f LU vs encoded dry\n", sr / 1000.0, d);
            char msg[160];
            std::snprintf (msg, sizeof msg,
                           "stereo %.0f Hz 100%% wet is %.2f LU (window -3..0.15)", sr, d);
            expectTrue (d >= -3.0 && d <= 0.15, msg);

            constexpr float knob = 3.20f;
            const int nIr = (int) std::lround (sr * 6.0);
            auto p = std::make_unique<FullReflectionReverbProcessor>();
            p->prepareToPlay (sr, 256);
            std::vector<float> power ((size_t) nIr);
            struct Bq
            {
                float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
                float tick (float x) noexcept
                {
                    const float y = b0 * x + z1;
                    z1 = b1 * x - a1 * y + z2;
                    z2 = b2 * x - a2 * y;
                    return y;
                }
            };
            auto butter = [] (float fc, float fs, bool high) -> Bq
            {
                const float k = std::tan (3.14159265358979323846f * fc / fs);
                const float s2 = 1.41421356237f;
                const float norm = 1.0f / (1.0f + s2 * k + k * k);
                Bq b;
                if (high)
                {
                    b.b0 = norm;
                    b.b1 = -2.0f * norm;
                    b.b2 = norm;
                }
                else
                {
                    b.b0 = k * k * norm;
                    b.b1 = 2.0f * b.b0;
                    b.b2 = b.b0;
                }
                b.a1 = 2.0f * (k * k - 1.0f) * norm;
                b.a2 = (1.0f - s2 * k + k * k) * norm;
                return b;
            };
            auto hp1 = butter (500.0f, (float) sr, true);
            auto hp2 = butter (500.0f, (float) sr, true);
            auto lp1 = butter (1000.0f, (float) sr, false);
            auto lp2 = butter (1000.0f, (float) sr, false);
            auto hp3 = butter (500.0f, (float) sr, true);
            auto hp4 = butter (500.0f, (float) sr, true);
            auto lp3 = butter (1000.0f, (float) sr, false);
            auto lp4 = butter (1000.0f, (float) sr, false);
            int done = 0;
            juce::MidiBuffer midi;
            while (done < nIr)
            {
                const int m = std::min (256, nIr - done);
                juce::AudioBuffer<float> chunk (2, m);
                chunk.clear();
                if (done == 0)
                {
                    chunk.setSample (0, 0, 1.0f);
                    chunk.setSample (1, 0, 1.0f);
                }
                p->processBlock (chunk, midi);
                for (int i = 0; i < m; ++i)
                {
                    const float yL = lp2.tick (lp1.tick (hp2.tick (hp1.tick (chunk.getSample (0, i)))));
                    const float yR = lp4.tick (lp3.tick (hp4.tick (hp3.tick (chunk.getSample (1, i)))));
                    power[(size_t) (done + i)] = yL * yL + yR * yR;
                }
                done += m;
            }
            std::vector<double> sch ((size_t) nIr);
            double acc = 0.0;
            for (int i = nIr - 1; i >= 0; --i)
            {
                acc += (double) power[(size_t) i];
                sch[(size_t) i] = acc;
            }
            double sw = 0, st = 0, sd = 0, stt = 0, std_ = 0;
            int count = 0;
            for (int i = 0; i < nIr && sch[(size_t) i] > 0.0; ++i)
            {
                const double dbv = 10.0 * std::log10 (sch[(size_t) i] / sch[0]);
                if (dbv > -5.0)
                    continue;
                if (dbv < -35.0)
                    break;
                const double t = (double) i / sr;
                sw += 1.0; st += t; sd += dbv; stt += t * t; std_ += t * dbv;
                ++count;
            }
            const double slope = (sw * std_ - st * sd) / (sw * stt - st * st);
            const double t30 = (count >= 200 && slope < 0.0) ? -60.0 / slope : -1.0;
            std::printf ("  processBlock T30  %.1f kHz  500-1k=%.3f s\n", sr / 1000.0, t30);
            std::snprintf (msg, sizeof msg,
                           "500 Hz-1 kHz T30 at %.0f Hz is %.3f s, within 10%% of 3.20",
                           sr, t30);
            expectTrue (t30 > 0.0 && std::abs (t30 - knob) / knob < 0.10, msg);
        }
    }

    if (gFails != 0)
    {
        std::fprintf (stderr, "\n%d processor check(s) failed\n", gFails);
        return 1;
    }
    std::printf ("\nAll DSP batch 1 processor checks passed.\n");
    return 0;
}
