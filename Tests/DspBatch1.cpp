// Processor-level checks for DSP batch 1: C1, H4, H5, M5.
// Headless. Does not open an editor.

#include "Parameters.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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

    if (gFails != 0)
    {
        std::fprintf (stderr, "\n%d processor check(s) failed\n", gFails);
        return 1;
    }
    std::printf ("\nAll DSP batch 1 processor checks passed.\n");
    return 0;
}
