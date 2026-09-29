// Processor-level checks for DSP batch 1: C1, H4, H5, M5.
// Headless. Does not open an editor.

#include "Parameters.h"
#include "PluginProcessor.h"
#include "ScatterSmear.h"
#include "DspCommon.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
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
                           float earlyLate) -> juce::AudioBuffer<float>
        {
            FullReflectionReverbProcessor p;
            setLayout (p, juce::AudioChannelSet::stereo(), outSet);
            if (dryWet >= 0.0f)
                setParam (p, IDs::dryWet, dryWet);
            if (earlyLate >= 0.0f)
                setParam (p, IDs::earlyLateMix, earlyLate);
            if (bypass)
                setParam (p, IDs::bypass, 1.0f);
            p.prepareToPlay (fs, 256);
            const int n = (int) inL.size();
            const int nOut = p.getTotalNumOutputChannels();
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
                p.processBlock (chunk, midi);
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
                     "wetTrim stereo %.2f / bed %.2f / ambi %.2f dB  "
                     "constant-power @0.38 %.2f dB  APVTS dryWet default %.2f (norm 0 dB)\n",
                     kEarly, 20.0 * std::log10 (kEarly), blur,
                     erCoef, 20.0 * std::log10 (erCoef),
                     fr::kDefaultEarlyLateMix, 20.0 * std::log10 (fr::kDefaultEarlyLateMix),
                     lift, 20.0 * std::log10 (lift),
                     20.0 * std::log10 (1.0f - 0.38f),
                     20.0 * std::log10 (0.38f),
                     20.0 * std::log10 (0.25),
                     20.0 * std::log10 (fr::kWetTrimStereo),
                     20.0 * std::log10 (fr::kWetTrimBed),
                     20.0 * std::log10 (fr::kWetTrimAmbi),
                     20.0 * std::log10 (cp38),
                     fr::kDefaultDryWet);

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
            // dryWet < 0 leaves the APVTS default (100% wet) unset.
            const auto byp = render (cs.set, -1.0f, true, pinkL, pinkR, -1.0f);
            const auto def = render (cs.set, -1.0f, false, pinkL, pinkR, -1.0f);
            const auto tr = render (cs.set, -1.0f, false, burstL, burstR, -1.0f);
            const Lvl Lb = levels (byp, kMeasA, kPinkN);
            const Lvl Ld = levels (def, kMeasA, kPinkN);
            const Lvl Lt = levels (tr, 0, 48000);
            const double wetDb = db (Ld.total) - db (Lb.total);
            std::printf ("  level %-8s pink bypass  meanRMS %.2f  total %.2f  K %.2f  peak %.2f dBFS\n",
                         cs.name, db (Lb.rms), db (Lb.total), db (Lb.k), db (Lb.peak));
            std::printf ("  level %-8s pink default meanRMS %.2f  total %.2f  K %.2f  peak %.2f  "
                         "vsBypass total %.2f dB\n",
                         cs.name, db (Ld.rms), db (Ld.total), db (Ld.k), db (Ld.peak), wetDb);
            std::printf ("  level %-8s burst default peak %.2f dBFS\n", cs.name, db (Lt.peak));
            char msg[192];
            std::snprintf (msg, sizeof msg,
                           "%s default 100%% wet total vs bypass %.2f dB is inside [-3, 0]",
                           cs.name, wetDb);
            expectTrue (wetDb >= -3.0 && wetDb <= 0.15, msg);
            std::snprintf (msg, sizeof msg,
                           "%s default peaks stay below 0 dBFS (pink %.2f, burst %.2f)",
                           cs.name, db (Ld.peak), db (Lt.peak));
            expectTrue (Ld.peak < 1.0 && Lt.peak < 1.0, msg);
            if (std::strcmp (cs.name, "stereo") == 0)
            {
                const auto explicitWet = render (cs.set, 1.0f, false, pinkL, pinkR, -1.0f);
                const Lvl Le = levels (explicitWet, kMeasA, kPinkN);
                const double match = db (Le.total) - db (Ld.total);
                std::snprintf (msg, sizeof msg,
                               "stereo explicit dryWet 1 matches the new default (%.3f dB)",
                               match);
                expectTrue (std::abs (match) < 0.05, msg);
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
            const auto erOnly = render (juce::AudioChannelSet::stereo(), 1.0f, false, pinkL, pinkR, 0.0f);
            const auto lateOnly = render (juce::AudioChannelSet::stereo(), 1.0f, false, pinkL, pinkR, 1.0f);
            const Lvl Le = levels (erOnly, kMeasA, kPinkN);
            const Lvl Ll = levels (lateOnly, kMeasA, kPinkN);
            std::printf ("  level stereo pink ER-only total %.2f dB   late-only total %.2f dB\n",
                         db (Le.total), db (Ll.total));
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
