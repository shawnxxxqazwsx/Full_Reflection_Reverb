// Processor-level checks for DSP batch 2.
// Headless. Does not open an editor.

#include "Parameters.h"
#include "PluginProcessor.h"
#include "PlanGeometry.h"
#include "DspCommon.h"
#include "SpeakerLayout.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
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
            std::printf ("  ok  %s\n", msg);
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

    void renderInto (FullReflectionReverbProcessor& p, juce::AudioBuffer<float>& buf, int block)
    {
        juce::MidiBuffer midi;
        const int n = buf.getNumSamples();
        const int ch = buf.getNumChannels();
        int done = 0;
        while (done < n)
        {
            const int m = std::min (block, n - done);
            juce::AudioBuffer<float> chunk (ch, m);
            for (int c = 0; c < ch; ++c)
                chunk.copyFrom (c, 0, buf, c, done, m);
            p.processBlock (chunk, midi);
            for (int c = 0; c < ch; ++c)
                buf.copyFrom (c, done, chunk, c, 0, m);
            done += m;
        }
    }

    float maxAdjacent (const juce::AudioBuffer<float>& buf, int a, int b)
    {
        float m = 0.0f;
        b = std::min (b, buf.getNumSamples());
        for (int c = 0; c < buf.getNumChannels(); ++c)
        {
            const float* x = buf.getReadPointer (c);
            for (int i = std::max (1, a); i < b; ++i)
                m = std::max (m, std::abs (x[i] - x[i - 1]));
        }
        return m;
    }

    int firstAbove (const float* x, int n, int from, float thr)
    {
        for (int i = from; i < n; ++i)
            if (std::abs (x[i]) > thr)
                return i;
        return -1;
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("Full Reflection Reverb — DSP batch 2\n");

    // 1. FDN DC: 8 Hz loop blocker. The inject keeps its common term
    // (the Mid image). Proof is on FdnReverb::process, before the 25 Hz HPF.
    {
        fr::FdnReverb fdn;
        fdn.prepare (48000.0);
        fr::FdnConfig c;
        c.sampleRate = 48000.0f;
        c.rt60 = 8.0f;
        c.hfDamping = 0.28f;
        c.modulation = 0.0f;
        c.predelaySeconds = 0.008f;
        c.handoffSeconds = 0.065f;
        c.handoffGain = 0.2f;
        c.roomMean = 4.333f;
        c.lateWidth = 1.0f;
        fdn.setConfig (c);
        const float dc = fdn.inputDcSum();
        std::printf ("  DC  input sum %.3e (common term kept for the Mid image)\n", dc);

        constexpr int n = 48000 * 8;
        std::vector<float> in ((size_t) n), outL ((size_t) n), outR ((size_t) n);
        uint32_t rng = 0x1234567u;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            in[(size_t) i] = ((rng >> 8) & 0xffff) / 32768.0f - 1.0f;
            in[(size_t) i] *= 0.1f;
        }
        int done = 0;
        while (done < n)
        {
            const int m = std::min (256, n - done);
            fdn.process (in.data() + done, outL.data() + done, outR.data() + done, m);
            done += m;
        }
        const float a = 1.0f - std::exp (-6.2831853f * 40.0f / 48000.0f);
        double y = 0.0, eEarly = 0.0, eLate = 0.0, eAll = 0.0, nEarly = 0, nLate = 0;
        // After the RT60=8 s tank has filled: 4–5 s vs 7–8 s. A DC
        // resonance grows across that window; a blocked tank does not.
        for (int i = 0; i < n; ++i)
        {
            const float x = outL[(size_t) i] + outR[(size_t) i];
            y += a * ((double) x - y);
            eAll += (double) x * x;
            if (i >= 48000 * 4 && i < 48000 * 5)
            {
                eEarly += y * y;
                nEarly += 1.0;
            }
            if (i >= 48000 * 7 && i < 48000 * 8)
            {
                eLate += y * y;
                nLate += 1.0;
            }
        }
        const double rEarly = eEarly / std::max (1.0, nEarly);
        const double rLate = eLate / std::max (1.0, nLate);
        const double ratio = rLate / std::max (1.0e-30, rEarly);
        const double subShare = rLate / std::max (1.0e-30, eAll / (double) n);
        std::printf ("  DC  sub40 (7-8s)/(4-5s)=%.3f  late LP rms=%.3e  share=%.4f\n",
                     ratio, std::sqrt (rLate), subShare);
        // Sub energy itself is unchanged by the low shelf (same late/early
        // ratio). Its share of broadband rises when the air band gets shorter.
        expectTrue (ratio < 1.25 && subShare < 0.030,
                    "sub-40 Hz tank energy does not keep growing after the tank is full");

        std::vector<float> dcIn ((size_t) 48000 * 2, 0.2f), dL (dcIn.size()), dR (dcIn.size());
        fr::FdnReverb fdn2;
        fdn2.prepare (48000.0);
        fdn2.setConfig (c);
        done = 0;
        const int n2 = (int) dcIn.size();
        while (done < n2)
        {
            const int m = std::min (256, n2 - done);
            fdn2.process (dcIn.data() + done, dL.data() + done, dR.data() + done, m);
            done += m;
        }
        double mean = 0.0;
        const int tail = 48000 / 2;
        for (int i = n2 - tail; i < n2; ++i)
            mean += (double) dL[(size_t) i] + (double) dR[(size_t) i];
        mean /= (double) tail;
        std::printf ("  DC  constant-input tail mean %.3e\n", mean);
        expectTrue (std::abs (mean) < 5.0e-3, "an 8 Hz loop blocker kills a DC drive");
    }

    // L/R correlation on the same FDN impulse IsmSanityCheck uses.
    // Unmodulated keeps the legacy 0.570 +/- 0.015 fingerprint.
    // With distributed AP loss the modulated (0.22) fixture is 0.527452.
    // This is a deterministic model fingerprint, not a perceptual target.
    // The prior source measured 0.526375, near its old 0.512 +/- 0.015 limit.
    {
        auto pearson = [] (float modulation) -> double
        {
            fr::FdnReverb fdn;
            fr::FdnConfig sc;
            sc.sampleRate = 48000.0f;
            sc.rt60 = 2.5f;
            sc.hfDamping = 0.35f;
            sc.predelaySeconds = 0.0f;
            sc.handoffSeconds = 0.0f;
            sc.handoffGain = 0.5f;
            sc.roomMean = 4.333f;
            sc.modulation = modulation;
            sc.lateWidth = 1.0f;
            fdn.prepare (48000.0);
            fdn.setConfig (sc);
            constexpr int kNs = 24000;
            std::vector<float> xin ((size_t) kNs, 0.0f), lch ((size_t) kNs), rch ((size_t) kNs);
            xin[0] = 1.0f;
            fdn.process (xin.data(), lch.data(), rch.data(), kNs);
            double eL = 0.0, eR = 0.0, eLR = 0.0;
            for (int i = 3000; i < kNs; ++i)
            {
                const double L = (double) lch[(size_t) i];
                const double R = (double) rch[(size_t) i];
                eL += L * L;
                eR += R * R;
                eLR += L * R;
            }
            return eLR / std::sqrt (std::max (1.0e-30, eL * eR));
        };
        const double unmod = pearson (0.0f);
        const double mod = pearson (0.22f);
        std::printf ("  corr  unmodulated %.3f  modulated %.3f  floor 0.50\n", unmod, mod);
        expectTrue (unmod > 0.50 && mod > 0.50, "L/R correlation stays above 0.50");
        expectTrue (std::abs (unmod - 0.570) < 0.015, "unmodulated L/R correlation is 0.570");
        expectTrue (std::abs (mod - 0.527452) < 0.015, "modulated L/R correlation matches the 0.527452 distributed-loss fingerprint");
    }

    // Velvet-noise inject. Abel echo density on the first 30 ms of FDN energy.
    // Gaussian noise scores 1. The plain impulse onset is sparse; the velvet is not.
    {
        auto etaOnset = [] (float velvet) -> double
        {
            fr::FdnReverb fdn;
            fr::FdnConfig sc;
            sc.sampleRate = 48000.0f;
            sc.rt60 = 2.5f;
            sc.hfDamping = 0.35f;
            sc.predelaySeconds = 0.0f;
            sc.handoffSeconds = 0.0f;
            sc.handoffGain = 0.5f;
            sc.roomMean = 4.333f;
            sc.modulation = 0.0f;
            sc.lateWidth = 1.0f;
            sc.velvet = velvet;
            sc.takeoverSeconds = -1.0f;
            fdn.prepare (48000.0);
            fdn.setConfig (sc);
            constexpr int kNs = 8000;
            std::vector<float> xin ((size_t) kNs, 0.0f), lch ((size_t) kNs), rch ((size_t) kNs);
            xin[0] = 1.0f;
            fdn.process (xin.data(), lch.data(), rch.data(), kNs);
            int i0 = 0;
            for (int i = 0; i < kNs; ++i)
                if (std::abs (lch[(size_t) i]) > 1.0e-5f)
                {
                    i0 = i;
                    break;
                }
            const int a = i0;
            const int b = std::min (kNs, i0 + 1440);
            const int n = b - a;
            double mean = 0.0;
            for (int i = a; i < b; ++i)
                mean += lch[(size_t) i];
            mean /= (double) n;
            double e = 0.0;
            for (int i = a; i < b; ++i)
            {
                const double d = lch[(size_t) i] - mean;
                e += d * d;
            }
            const double sig = std::sqrt (e / (double) n);
            int c = 0;
            for (int i = a; i < b; ++i)
                if (std::abs (lch[(size_t) i] - mean) > sig)
                    ++c;
            constexpr double kGauss = 0.31731050786;
            return ((double) c / (double) n) / kGauss;
        };
        const double before = etaOnset (0.0f);
        const double after = etaOnset (1.0f);
        std::printf ("  velvet echo density  onset η %.3f → %.3f\n", before, after);
        expectTrue (before < 0.12, "plain FDN onset is still sparse");
        expectTrue (after > before * 3.0 && after > 0.20,
                    "velvet inject raises onset echo density");
    }

    // 2. H1 ISM crossfade when the source moves.
    {
        constexpr int n = 48000;
        auto p = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*p, IDs::modulation, 0.0f);
        setParam (*p, IDs::randomizeIsm, 0.0f);
        setParam (*p, IDs::earlyLateMix, 0.0f);
        setParam (*p, IDs::dryWet, 1.0f);
        p->prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buf (2, n);
        uint32_t rng = 9u;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float s = 0.15f * (((rng >> 8) & 0xffff) / 32768.0f - 1.0f);
            buf.setSample (0, i, s);
            buf.setSample (1, i, s);
        }
        juce::MidiBuffer midi;
        int done = 0;
        bool moved = false;
        while (done < n)
        {
            const int m = std::min (256, n - done);
            juce::AudioBuffer<float> chunk (2, m);
            for (int c = 0; c < 2; ++c)
                chunk.copyFrom (c, 0, buf, c, done, m);
            if (! moved && done >= 24000)
            {
                setParam (*p, IDs::srcX, 3.4f);
                moved = true;
            }
            p->processBlock (chunk, midi);
            if (moved && done < 25000)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            for (int c = 0; c < 2; ++c)
                buf.copyFrom (c, done, chunk, c, 0, m);
            done += m;
        }
        const float steady = maxAdjacent (buf, 8000, 20000);
        const float jump = maxAdjacent (buf, 24000, 28000);
        std::printf ("  H1  src move step steady=%.4f jump=%.4f ratio=%.2f\n",
                     steady, jump, jump / std::max (1.0e-8f, steady));
        expectTrue (steady > 1.0e-5f && jump < steady * 4.0f,
                    "moving the source does not click the ER bus");
    }

    // 3. H3 delay crossfade on an RT60 jump.
    {
        constexpr int n = 48000;
        auto p = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*p, IDs::modulation, 0.0f);
        setParam (*p, IDs::randomizeIsm, 0.0f);
        setParam (*p, IDs::earlyLateMix, 1.0f);
        setParam (*p, IDs::dryWet, 1.0f);
        setParam (*p, IDs::rt60, 3.2f);
        p->setNonRealtime (true);
        p->prepareToPlay (48000.0, 256);
        auto control = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*control, IDs::modulation, 0.0f);
        setParam (*control, IDs::randomizeIsm, 0.0f);
        setParam (*control, IDs::earlyLateMix, 1.0f);
        setParam (*control, IDs::dryWet, 1.0f);
        setParam (*control, IDs::rt60, 3.2f);
        control->setNonRealtime (true);
        control->prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buf (2, n), controlBuf (2, n);
        uint32_t rng = 11u;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float s = 0.12f * (((rng >> 8) & 0xffff) / 32768.0f - 1.0f);
            buf.setSample (0, i, s);
            buf.setSample (1, i, s);
        }
        controlBuf.makeCopyOf (buf);
        juce::MidiBuffer midi;
        int done = 0;
        int jumpAt = -1;
        bool jumped = false;
        while (done < n)
        {
            // Block size is 256, so done never lands on 24000.
            if (! jumped && done + 256 >= 24000)
            {
                setParam (*p, IDs::rt60, 8.0f);
                jumpAt = done;
                jumped = true;
            }
            const int m = std::min (256, n - done);
            juce::AudioBuffer<float> chunk (2, m), controlChunk (2, m);
            for (int c = 0; c < 2; ++c)
            {
                chunk.copyFrom (c, 0, buf, c, done, m);
                controlChunk.copyFrom (c, 0, controlBuf, c, done, m);
            }
            p->processBlock (chunk, midi);
            control->processBlock (controlChunk, midi);
            for (int c = 0; c < 2; ++c)
            {
                buf.copyFrom (c, done, chunk, c, 0, m);
                controlBuf.copyFrom (c, done, controlChunk, c, 0, m);
            }
            done += m;
        }
        const float steady = maxAdjacent (buf, 8000, 20000);
        const float jump = maxAdjacent (buf, 24000, 26400);
        const float ratio = jump / std::max (1.0e-8f, steady);
        const float rt = p->lateFdnConfig().rt60;
        std::printf ("  H3  RT60 3.2→8 step steady=%.4f jump=%.4f ratio=%.2f  rt60=%.3f\n",
                     steady, jump, ratio, rt);
        expectTrue (steady > 1.0e-5f && jump < steady * 4.0f,
                    "an RT60 jump crossfades the FDN reads");
        // A per-channel adjacent-sample fingerprint changes with the output
        // diffusion basis. Compare the same stimulus with no parameter event
        // instead, retaining the existing 4x discontinuity safety bound.
        const float controlJump = maxAdjacent (controlBuf, 24000, 26400);
        bool preEventIdentical = jumpAt >= 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < jumpAt; ++i)
                preEventIdentical = preEventIdentical
                    && buf.getSample (c, i) == controlBuf.getSample (c, i);
        std::printf ("  H3 control adjacent=%.4f event/control=%.2f pre-event identical=%d\n",
                     controlJump, jump / std::max (1.0e-8f, controlJump), (int) preEventIdentical);
        expectTrue (preEventIdentical,
                    "RT60 event and no-change control match exactly before the event");
        expectTrue (controlJump > 1.0e-5f && jump < controlJump * 4.0f,
                    "RT60 transition stays within the no-change control safety bound");
        expectTrue (std::abs (rt - 8.0f) < 0.05f,
                    "RT60 8 s is the configured tank length target");
    }

    // 4. M6 bypass crossfade and pre-delay on the ER path.
    {
        constexpr int n = 24000;
        auto p = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*p, IDs::modulation, 0.0f);
        setParam (*p, IDs::dryWet, 1.0f);
        p->prepareToPlay (48000.0, 128);
        juce::AudioBuffer<float> buf (2, n);
        for (int i = 0; i < n; ++i)
        {
            const float s = 0.2f * std::sin (2.0f * 3.14159265f * 440.0f * (float) i / 48000.0f);
            buf.setSample (0, i, s);
            buf.setSample (1, i, s);
        }
        juce::MidiBuffer midi;
        int done = 0;
        while (done < n)
        {
            if (done == 8000)
                setParam (*p, IDs::bypass, 1.0f);
            const int m = std::min (128, n - done);
            juce::AudioBuffer<float> chunk (2, m);
            for (int c = 0; c < 2; ++c)
                chunk.copyFrom (c, 0, buf, c, done, m);
            p->processBlock (chunk, midi);
            for (int c = 0; c < 2; ++c)
                buf.copyFrom (c, done, chunk, c, 0, m);
            done += m;
        }
        const float steady = maxAdjacent (buf, 2000, 7000);
        const float jump = maxAdjacent (buf, 8000, 9000);
        std::printf ("  M6  bypass step steady=%.4f jump=%.4f ratio=%.2f\n",
                     steady, jump, jump / std::max (1.0e-8f, steady));
        expectTrue (jump < steady * 3.0f, "bypass crossfades instead of switching");

        auto onset = [] (float preMs) -> int
        {
            auto q = std::make_unique<FullReflectionReverbProcessor>();
            setParam (*q, IDs::preDelay, preMs);
            setParam (*q, IDs::earlyLateMix, 0.0f);
            setParam (*q, IDs::dryWet, 1.0f);
            setParam (*q, IDs::modulation, 0.0f);
            setParam (*q, IDs::randomizeIsm, 0.0f);
            setParam (*q, IDs::outputGain, 0.0f);
            q->prepareToPlay (48000.0, 256);
            juce::AudioBuffer<float> b (2, 48000);
            b.clear();
            b.setSample (0, 0, 1.0f);
            b.setSample (1, 0, 1.0f);
            renderInto (*q, b, 256);
            return firstAbove (b.getReadPointer (0), b.getNumSamples(), 64, 1.0e-4f);
        };
        const int z = onset (0.0f);
        const int d8 = onset (8.0f);
        const int d50 = onset (50.0f);
        const double ms8 = 1000.0 * (double) (d8 - z) / 48000.0;
        const double ms50 = 1000.0 * (double) (d50 - z) / 48000.0;
        std::printf ("  M6  ER onset shift  8 ms → %.2f ms   50 ms → %.2f ms\n", ms8, ms50);
        expectTrue (z > 0 && d8 > z && d50 > d8, "ER onset moves later as Pre-Delay rises");
        expectTrue (ms8 > 5.0 && ms8 < 12.0, "default 8 ms Pre-Delay also delays the ER path");
        expectTrue (ms50 > 45.0 && ms50 < 56.0, "50 ms Pre-Delay shifts the ER onset by about 50 ms");

        // Retarget mid-fade: 0 → 80 ms, then 5 ms at 8 ms into the 20 ms fade.
        // The impulse is placed after the restarted fade has settled. If the
        // second target were ignored until the first fade ended, the onset
        // would still be tens of milliseconds late.
        // Change points sit on the 128-sample block grid. A sample index
        // that is not a block start never reaches setParam.
        constexpr int kPrime = 2048;
        constexpr int kToward = 384;
        constexpr int kSettle = 1536;
        constexpr int kAt = kPrime + kToward + kSettle;
        constexpr int kTot = kAt + 8000;
        auto impulseOnset = [] (bool retarget) -> int
        {
            auto q = std::make_unique<FullReflectionReverbProcessor>();
            setParam (*q, IDs::preDelay, 0.0f);
            setParam (*q, IDs::earlyLateMix, 0.0f);
            setParam (*q, IDs::dryWet, 1.0f);
            setParam (*q, IDs::modulation, 0.0f);
            setParam (*q, IDs::randomizeIsm, 0.0f);
            setParam (*q, IDs::outputGain, 0.0f);
            q->prepareToPlay (48000.0, 128);
            juce::AudioBuffer<float> b (2, kTot);
            b.clear();
            b.setSample (0, kAt, 1.0f);
            b.setSample (1, kAt, 1.0f);
            juce::MidiBuffer midi;
            int done = 0;
            while (done < kTot)
            {
                if (done == kPrime)
                    setParam (*q, IDs::preDelay, 80.0f);
                if (retarget && done == kPrime + kToward)
                    setParam (*q, IDs::preDelay, 5.0f);
                const int m = std::min (128, kTot - done);
                juce::AudioBuffer<float> chunk (2, m);
                for (int c = 0; c < 2; ++c)
                    chunk.copyFrom (c, 0, b, c, done, m);
                q->processBlock (chunk, midi);
                for (int c = 0; c < 2; ++c)
                    b.copyFrom (c, done, chunk, c, 0, m);
                done += m;
            }
            return firstAbove (b.getReadPointer (0), kTot, kAt, 1.0e-4f);
        };
        auto held = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*held, IDs::preDelay, 5.0f);
        setParam (*held, IDs::earlyLateMix, 0.0f);
        setParam (*held, IDs::dryWet, 1.0f);
        setParam (*held, IDs::modulation, 0.0f);
        setParam (*held, IDs::randomizeIsm, 0.0f);
        setParam (*held, IDs::outputGain, 0.0f);
        held->prepareToPlay (48000.0, 128);
        juce::AudioBuffer<float> heldBuf (2, kTot);
        heldBuf.clear();
        heldBuf.setSample (0, kAt, 1.0f);
        heldBuf.setSample (1, kAt, 1.0f);
        renderInto (*held, heldBuf, 128);
        const int onsetHeld = firstAbove (heldBuf.getReadPointer (0), kTot, kAt, 1.0e-4f);
        const int onsetMove = impulseOnset (true);
        std::printf ("  predelay retarget onset %d  held-5 ms onset %d\n", onsetMove, onsetHeld);
        expectTrue (onsetMove > 0 && onsetHeld > 0
                    && std::abs (onsetMove - onsetHeld) < 16,
                    "a mid-fade Pre-Delay change settles on the new delay");

        // 1 kHz is an integer number of cycles in 80 ms, so a restart that
        // jumps to one delay (the old destination, or the energy-weighted
        // single tap) steps. Freezing the blend that is already playing does not.
        auto sine = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*sine, IDs::preDelay, 0.0f);
        setParam (*sine, IDs::earlyLateMix, 0.0f);
        setParam (*sine, IDs::dryWet, 1.0f);
        setParam (*sine, IDs::modulation, 0.0f);
        setParam (*sine, IDs::randomizeIsm, 0.0f);
        setParam (*sine, IDs::outputGain, 0.0f);
        sine->prepareToPlay (48000.0, 128);
        constexpr int kSine = 6000;
        constexpr int kTo80 = 2048;
        constexpr int kTo10 = 2048 + 384;
        juce::AudioBuffer<float> sb (2, kSine);
        for (int i = 0; i < kSine; ++i)
        {
            const float s = 0.35f * std::sin (2.0f * 3.14159265f * 1000.0f * (float) i / 48000.0f);
            sb.setSample (0, i, s);
            sb.setSample (1, i, s);
        }
        juce::MidiBuffer sineMidi;
        int sineDone = 0;
        while (sineDone < kSine)
        {
            if (sineDone == kTo80)
                setParam (*sine, IDs::preDelay, 80.0f);
            if (sineDone == kTo10)
                setParam (*sine, IDs::preDelay, 10.0f);
            const int m = std::min (128, kSine - sineDone);
            juce::AudioBuffer<float> chunk (2, m);
            for (int c = 0; c < 2; ++c)
                chunk.copyFrom (c, 0, sb, c, sineDone, m);
            sine->processBlock (chunk, sineMidi);
            for (int c = 0; c < 2; ++c)
                sb.copyFrom (c, sineDone, chunk, c, 0, m);
            sineDone += m;
        }
        const float during = maxAdjacent (sb, 2200, 2400);
        const float atRetarget = maxAdjacent (sb, kTo10 - 2, kTo10 + 256);
        std::printf ("  predelay retarget adjacent  during-fade=%.4f  at-retarget=%.4f\n",
                     during, atRetarget);
        expectTrue (during > 1.0e-6f && atRetarget < during * 4.0f,
                    "retargeting Pre-Delay mid-fade does not step");
    }

    // FDN pre-delay uses the same freeze as ErPredelay. A 1 kHz sine is an
    // integer number of cycles in 40 ms, so jumping predToS_ mid-fade steps.
    {
        fr::FdnReverb fdn;
        fdn.prepare (48000.0);
        fr::FdnConfig c;
        c.sampleRate = 48000.0f;
        c.rt60 = 2.5f;
        c.hfDamping = 0.0f;
        c.predelaySeconds = 0.0f;
        c.handoffSeconds = 0.0f;
        c.handoffGain = 1.0f;
        c.modulation = 0.0f;
        c.roomMean = 4.333f;
        fdn.setConfig (c);
        constexpr int kN = 6000;
        constexpr int kTo40 = 2048;
        constexpr int kTo5 = 2048 + 384;
        std::vector<float> in ((size_t) kN), outL ((size_t) kN), outR ((size_t) kN);
        for (int i = 0; i < kN; ++i)
            in[(size_t) i] = 0.35f * std::sin (2.0f * 3.14159265f * 1000.0f * (float) i / 48000.0f);
        int done = 0;
        while (done < kN)
        {
            if (done == kTo40)
            {
                c.predelaySeconds = 0.040f;
                fdn.setConfig (c);
            }
            if (done == kTo5)
            {
                c.predelaySeconds = 0.005f;
                fdn.setConfig (c);
            }
            const int m = std::min (128, kN - done);
            fdn.process (in.data() + done, outL.data() + done, outR.data() + done, m);
            done += m;
        }
        auto maxAdj = [&] (int a, int b)
        {
            float m = 0.0f;
            for (int i = a + 1; i < b && i < kN; ++i)
                m = std::max (m, std::abs (outL[(size_t) i] - outL[(size_t) i - 1]));
            return m;
        };
        const float during = maxAdj (2200, 2400);
        const float atRetarget = maxAdj (kTo5 - 2, kTo5 + 256);
        std::printf ("  fdn predelay retarget adjacent  during-fade=%.4f  at-retarget=%.4f\n",
                     during, atRetarget);
        // Velvet smears the during-fade adjacent down to a few thousandths.
        // The retarget must stay on that same small scale, not a raw step.
        expectTrue (during > 1.0e-6f && atRetarget < 0.05f && atRetarget < during * 8.0f,
                    "retargeting FDN pre-delay mid-fade does not step");
    }

    // ISM publish while the audio thread is inside process() must not tear
    // the tap table that process() is reading. The in-flight block matches
    // a render that never published.
    {
        fr::IsmConfig cfg;
        cfg.order = 2;
        cfg.randomize = false;
        cfg.includeDirect = true;
        cfg.sampleRate = 48000.0f;
        cfg.lx = 4.0f;
        cfg.ly = 3.0f;
        cfg.lz = 2.5f;
        cfg.src = { 1.0f, 1.0f, 1.2f };
        cfg.lis = { 1.35f, 1.15f, 1.2f };
        const auto first = fr::ImageSourceEngine::buildTaps (cfg);
        cfg.lis.x = 3.2f;
        const auto second = fr::ImageSourceEngine::buildTaps (cfg);
        fr::ImageSourceEngine ref;
        fr::ImageSourceEngine live;
        ref.prepare (48000.0, 1.2f);
        live.prepare (48000.0, 1.2f);
        ref.publish (first);
        live.publish (first);
        constexpr int kN = 8192;
        std::vector<float> xin ((size_t) kN, 0.0f), rL ((size_t) kN), rR ((size_t) kN);
        std::vector<float> oL ((size_t) kN, 0.0f), oR ((size_t) kN, 0.0f);
        xin[0] = 1.0f;
        std::vector<float> prime ((size_t) 128, 0.0f), pL (128), pR (128);
        prime[0] = 1.0f;
        ref.process (prime.data(), pL.data(), pR.data(), 128);
        live.process (prime.data(), pL.data(), pR.data(), 128);
        ref.process (xin.data(), rL.data(), rR.data(), kN);
        std::atomic<int> go { 0 };
        std::thread audio ([&]
        {
            go.store (1, std::memory_order_release);
            live.process (xin.data(), oL.data(), oR.data(), kN);
        });
        while (go.load (std::memory_order_acquire) == 0)
            std::this_thread::yield();
        int spins = 0;
        while (spins < 1000000 && oL[400] == 0.0f && oR[400] == 0.0f)
        {
            ++spins;
            std::this_thread::yield();
        }
        for (int k = 0; k < 40; ++k)
            live.publish ((k & 1) != 0 ? second : first);
        audio.join();
        float diff = 0.0f;
        for (int i = 0; i < kN; ++i)
            diff = std::max (diff, std::abs (oL[(size_t) i] - rL[(size_t) i]));
        std::printf ("  ism publish-during-process max|diff|=%.3e  spins=%d\n", diff, spins);
        expectTrue (diff == 0.0f, "a publish during process does not tear the tap table");
        expectTrue (std::abs (live.publishedHandoffSeconds() - second.lateHandoffSeconds) < 1.0e-5f,
                    "the last publish commits its handoff metadata");
        std::vector<float> tailL (256), tailR (256), z (256, 0.0f);
        live.process (z.data(), tailL.data(), tailR.data(), 256);
        bool finite = true;
        for (int i = 0; i < 256; ++i)
            finite = finite && std::isfinite (tailL[(size_t) i]) && std::isfinite (tailR[(size_t) i]);
        expectTrue (finite, "the geometry posted during process is applied on a later block");
    }

    // Forced timeout: audioBusy_ is held the way process() holds it. publish()
    // must park the new geometry and leave the bank being read unchanged.
    {
        fr::IsmConfig cfg;
        cfg.order = 2;
        cfg.randomize = false;
        cfg.includeDirect = true;
        cfg.sampleRate = 48000.0f;
        cfg.lx = 5.0f;
        cfg.ly = 4.0f;
        cfg.lz = 3.0f;
        cfg.src = { 1.2f, 1.4f, 1.3f };
        cfg.lis = { 3.6f, 2.2f, 1.3f };
        const auto first = fr::ImageSourceEngine::buildTaps (cfg);
        cfg.lis = { 1.4f, 3.1f, 1.5f };
        const auto second = fr::ImageSourceEngine::buildTaps (cfg);
        fr::ImageSourceEngine eng;
        eng.prepare (48000.0, 1.2f);
        eng.publish (first);
        std::vector<float> xin (256, 0.0f), oL (256), oR (256);
        xin[0] = 1.0f;
        eng.process (xin.data(), oL.data(), oR.data(), 256);
        const double heard = eng.debugHeardBankStamp();
        eng.debugSetAudioBusy (true);
        eng.publish (second);
        const double during = eng.debugHeardBankStamp();
        const float meta = eng.publishedHandoffSeconds();
        eng.debugSetAudioBusy (false);
        std::printf ("  ism forced-timeout bank stamp %.6f → %.6f  meta %.4f\n",
                     heard, during, meta);
        expectTrue (heard > 0.0 && during == heard,
                    "a forced publish timeout does not mutate the bank being read");
        expectTrue (std::abs (meta - second.lateHandoffSeconds) < 1.0e-5f,
                    "a forced timeout still commits handoff metadata");
        eng.process (xin.data(), oL.data(), oR.data(), 256);
        const double after = eng.debugHeardBankStamp();
        expectTrue (after != heard,
                    "the parked geometry is applied on the next process");
    }

    // 5. H2 BFS vs truncated DFS.
    {
        fr::planGeo::PlanImage dfs[1024];
        fr::planGeo::PlanImage bfs[1024];
        fr::planGeo::CollectStats sd, sb;
        const float Lx = 10.0f, Ly = 8.0f;
        const float sx = 2.5f, sy = 6.0f, lx = 3.0f, ly = 5.0f;
        const int nD = fr::planGeo::collectPlanImagesDfs (fr::PlanShape::lShape, Lx, Ly, sx, sy, lx, ly,
                                                          2, dfs, 1024, 4096, &sd);
        const int nB = fr::planGeo::collectPlanImagesBfs (fr::PlanShape::lShape, Lx, Ly, sx, sy, lx, ly,
                                                          2, bfs, 1024, 4096, &sb);
        int missing = 0;
        for (int i = 0; i < nD; ++i)
        {
            bool hit = false;
            for (int j = 0; j < nB; ++j)
            {
                const float dx = dfs[i].x - bfs[j].x;
                const float dy = dfs[i].y - bfs[j].y;
                if (dx * dx + dy * dy < 9.0e-4f)
                    hit = true;
            }
            if (! hit)
                ++missing;
        }
        std::printf ("  H2  order2 L  DFS=%d (frontier %d)  BFS=%d (frontier %d)  missing=%d\n",
                     nD, sd.frontier, nB, sb.frontier, missing);
        expectTrue (sd.frontier < 4096 && nD > 4 && missing == 0,
                    "uncapped order-2 BFS contains every DFS image");

        fr::planGeo::CollectStats sdT, sbT;
        const int nDt = fr::planGeo::collectPlanImagesDfs (fr::PlanShape::polygon, 12.0f, 9.0f,
                                                           3.0f, 4.0f, 6.0f, 5.0f,
                                                           5, dfs, 1024, 256, &sdT);
        const int nBt = fr::planGeo::collectPlanImagesBfs (fr::PlanShape::polygon, 12.0f, 9.0f,
                                                           3.0f, 4.0f, 6.0f, 5.0f,
                                                           5, bfs, 1024, 4096, &sbT);
        int missT = 0;
        for (int i = 0; i < nDt; ++i)
        {
            bool hit = false;
            for (int j = 0; j < nBt; ++j)
            {
                const float dx = dfs[i].x - bfs[j].x;
                const float dy = dfs[i].y - bfs[j].y;
                if (dx * dx + dy * dy < 9.0e-4f)
                    hit = true;
            }
            if (! hit)
                ++missT;
        }
        std::printf ("  H2  truncated DFS frontier=%d kept=%d  BFS frontier=%d kept=%d  missing=%d\n",
                     sdT.frontier, nDt, sbT.frontier, nBt, missT);
        expectTrue (sdT.frontier >= 256 && missT == 0 && nBt >= nDt,
                    "when DFS hits its cap, BFS still contains those images");

        fr::planGeo::Wall walls[20];
        const int nw = fr::planGeo::buildPlanWalls (fr::PlanShape::lShape, Lx, Ly, walls, 20);
        int shared = 0, rights = 0;
        for (int i = 0; i < nw; ++i)
        {
            if (walls[i].sharedBeta)
                ++shared;
            else if (walls[i].face == 1)
                ++rights;
        }
        std::printf ("  M2  L walls=%d  sharedBeta=%d  unique Right=%d\n", nw, shared, rights);
        expectTrue (shared >= 2 && rights == 1,
                    "the L inner corner does not reuse the outer Right β");

        fr::planGeo::CollectStats st;
        fr::planGeo::PlanImage imgs[1024];
        const int nL = fr::planGeo::collectPlanImages (fr::PlanShape::lShape, Lx, Ly, sx, sy, lx, ly,
                                                       4, imgs, 1024, &st);
        int inNotch = 0, sharedHits = 0;
        for (int i = 0; i < nL; ++i)
        {
            if (imgs[i].x > 0.62f * Lx && imgs[i].y < 0.42f * Ly)
                ++inNotch;
            if (imgs[i].hitsShared > 0)
                ++sharedHits;
        }
        std::printf ("  M1  L kept=%d occluded=%d invalid=%d notch=%d sharedHits=%d\n",
                     nL, st.occludedDropped, st.invalidDropped, inNotch, sharedHits);
        // Image sources live outside the room, so a coordinate test on the
        // notch rectangle is the wrong gate. Valid+Visible is segment
        // occlusion, not diffraction.
        expectTrue (st.occludedDropped > 0 && nL > 0,
                    "L-shape drops occluded images (segment blocking, not a full concave ISM)");
        expectTrue (sharedHits > 0, "duplicate cardinal walls are counted on the global β");

        // Two threads, one BFS table each. A shared static node array would
        // interleave the walks and fail this equality check.
        {
            const float bx = 10.0f, by = 8.0f;
            const float bsx = 2.5f, bsy = 6.0f, blx = 3.0f, bly = 5.0f;
            auto take = [&] ()
            {
                std::vector<fr::planGeo::PlanImage> imgs (256);
                const int n = fr::planGeo::collectPlanImagesBfs (fr::PlanShape::lShape, bx, by,
                                                                 bsx, bsy, blx, bly,
                                                                 3, imgs.data(), (int) imgs.size(),
                                                                 4096, nullptr);
                imgs.resize ((size_t) std::max (0, n));
                return imgs;
            };
            const auto ref = take();
            std::atomic<int> bad { 0 };
            auto worker = [&] ()
            {
                for (int k = 0; k < 12; ++k)
                {
                    const auto got = take();
                    if (got.size() != ref.size())
                    {
                        bad.fetch_add (1);
                        continue;
                    }
                    for (size_t i = 0; i < got.size(); ++i)
                    {
                        const float dx = got[i].x - ref[i].x;
                        const float dy = got[i].y - ref[i].y;
                        if (dx * dx + dy * dy > 1.0e-8f || got[i].order != ref[i].order
                            || got[i].hitsShared != ref[i].hitsShared)
                            bad.fetch_add (1);
                    }
                }
            };
            std::thread t0 (worker), t1 (worker);
            t0.join();
            t1.join();
            const auto again = take();
            const bool mainOk = again.size() == ref.size();
            std::printf ("  H2  concurrent BFS images=%d  mismatches=%d\n",
                         (int) ref.size(), bad.load());
            expectTrue (ref.size() > 4 && bad.load() == 0 && mainOk,
                        "two threads recomputing BFS geometry match a sequential walk");
        }
    }

    // 6. binauralMonitor does not move the main bus.
    {
        constexpr int n = 4096;
        auto a = std::make_unique<FullReflectionReverbProcessor>();
        auto b = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*b, IDs::binauralMonitor, 1.0f);
        a->prepareToPlay (48000.0, 256);
        b->prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> ba (2, n), bb (2, n);
        ba.clear();
        bb.clear();
        ba.setSample (0, 0, 1.0f);
        ba.setSample (1, 0, 0.7f);
        bb.makeCopyOf (ba);
        renderInto (*a, ba, 256);
        renderInto (*b, bb, 256);
        double maxD = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                maxD = std::max (maxD, (double) std::abs (ba.getSample (c, i) - bb.getSample (c, i)));
        std::printf ("  binauralMonitor on/off max|diff|=%.3e\n", maxD);
        expectTrue (maxD == 0.0, "binauralMonitor does not change processBlock");
        auto* bp = a->apvts.getParameter (IDs::binauralMonitor);
        const bool notAuto = bp != nullptr && ! bp->isAutomatable();
        const auto pname = bp != nullptr ? bp->getName (64) : juce::String();
        std::printf ("  binauralMonitor automatable=%d  name=%s\n",
                     bp != nullptr && bp->isAutomatable() ? 1 : 0,
                     pname.toRawUTF8());
        expectTrue (notAuto && pname.contains ("unused"),
                    "binauralMonitor stays non-automatable and is named unused");
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (bp);
        expectTrue (withId != nullptr && withId->paramID == "binauralMonitor",
                    "binauralMonitor APVTS id is unchanged");
    }

    // 7. HOA dry per ACN, processor T30 bands, EDC continuity, loudness print.
    {
        auto hoa = std::make_unique<FullReflectionReverbProcessor>();
        expectTrue (setLayout (*hoa, juce::AudioChannelSet::stereo(),
                               juce::AudioChannelSet::ambisonic (3)),
                    "HOA3 layout accepted");
        setParam (*hoa, IDs::dryWet, 0.0f);
        setParam (*hoa, IDs::outputGain, 0.0f);
        hoa->prepareToPlay (48000.0, 64);
        const int nOut = hoa->getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf (nOut, 64);
        buf.clear();
        buf.setSample (1, 0, 1.0f);
        renderInto (*hoa, buf, 64);
        float enc[16] {};
        float dx = 0, dy = 0, dz = 0;
        fr::azElToRoomDir (-30.0f, 0.0f, dx, dy, dz);
        fr::encodeHoaAcnSn3d (3, dx, dy, dz, enc);
        constexpr float kPan = 0.70710678118f;
        using CT = juce::AudioChannelSet::ChannelType;
        const CT acnType[16] = {
            CT::ambisonicACN0,  CT::ambisonicACN1,  CT::ambisonicACN2,  CT::ambisonicACN3,
            CT::ambisonicACN4,  CT::ambisonicACN5,  CT::ambisonicACN6,  CT::ambisonicACN7,
            CT::ambisonicACN8,  CT::ambisonicACN9,  CT::ambisonicACN10, CT::ambisonicACN11,
            CT::ambisonicACN12, CT::ambisonicACN13, CT::ambisonicACN14, CT::ambisonicACN15
        };
        double maxE = 0.0;
        int found = 0;
        for (int acn = 0; acn < 16; ++acn)
        {
            const int host = channelIndex (*hoa, acnType[acn]);
            if (host < 0)
                continue;
            ++found;
            const double e = std::abs ((double) buf.getSample (host, 0) - (double) kPan * enc[acn]);
            maxE = std::max (maxE, e);
        }
        std::printf ("  HOA3 channels found=%d / 16\n", found);
        expectTrue (found == 16, "HOA3 bus exposes ACN 0..15");
        std::printf ("  HOA3 dryWet=0 R-only max|ACN error|=%.3e\n", maxE);
        expectTrue (maxE < 1.0e-4, "HOA3 dry matches encodeHoaAcnSn3d on every ACN");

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
        auto butter = [] (float fc, float sr, bool high) -> Biquad
        {
            const float k = std::tan (3.14159265f * fc / sr);
            const float s2 = 1.41421356f;
            const float norm = 1.0f / (1.0f + s2 * k + k * k);
            Biquad b;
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
            b.a2 = (1.0f + (high ? -s2 : s2) * k + k * k) * norm;
            if (! high)
                b.a2 = (1.0f - s2 * k + k * k) * norm;
            return b;
        };
        constexpr double sr = 48000.0;
        constexpr int N = 48000 * 8;
        auto p = std::make_unique<FullReflectionReverbProcessor>();
        setParam (*p, IDs::dryWet, 1.0f);
        setParam (*p, IDs::modulation, 0.30f);
        p->prepareToPlay (sr, 256);
        juce::AudioBuffer<float> ir (2, N);
        ir.clear();
        ir.setSample (0, 0, 1.0f);
        ir.setSample (1, 0, 1.0f);
        renderInto (*p, ir, 256);
        auto t30 = [] (const std::vector<float>& power, double sampleRate) -> double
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
                const double t = (double) i / sampleRate;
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
        auto bandT = [&] (float hpHz, float lpHz) -> double
        {
            auto hpL1 = butter (hpHz, (float) sr, true);
            auto hpL2 = butter (hpHz, (float) sr, true);
            auto lpL1 = butter (lpHz, (float) sr, false);
            auto lpL2 = butter (lpHz, (float) sr, false);
            auto hpR1 = butter (hpHz, (float) sr, true);
            auto hpR2 = butter (hpHz, (float) sr, true);
            auto lpR1 = butter (lpHz, (float) sr, false);
            auto lpR2 = butter (lpHz, (float) sr, false);
            std::vector<float> power ((size_t) N);
            for (int i = 0; i < N; ++i)
            {
                const float L = lpL2.tick (lpL1.tick (hpL2.tick (hpL1.tick (ir.getSample (0, i)))));
                const float R = lpR2.tick (lpR1.tick (hpR2.tick (hpR1.tick (ir.getSample (1, i)))));
                power[(size_t) i] = L * L + R * R;
            }
            return t30 (power, sr);
        };
        const double tLo = bandT (125.0f, 250.0f);
        const double tMid = bandT (500.0f, 1000.0f);
        const double tHi = bandT (6000.0f, 10000.0f);
        std::printf ("  T30  125-250=%.3f s  500-1k=%.3f s  6-10k=%.3f s\n", tLo, tMid, tHi);
        expectTrue (tMid > 0.0 && std::abs (tMid - 3.20) / 3.20 < 0.10,
                    "processBlock mid T30 stays within 10% of 3.20 s");
        expectTrue (tHi > 0.0 && tHi < tMid, "HF damping makes the 6–10 kHz T30 shorter than mid");

        double prev = 0.0;
        double maxJump = 0.0;
        bool have = false;
        for (int frame = 2; frame < 16; ++frame)
        {
            const int a = frame * 480;
            double e = 0.0;
            for (int i = a; i < a + 480; ++i)
            {
                const float L = ir.getSample (0, i);
                const float R = ir.getSample (1, i);
                e += (double) L * L + (double) R * R;
            }
            if (have && prev > 1.0e-18 && e > 1.0e-18)
            {
                const double db = std::abs (10.0 * std::log10 (e / prev));
                maxJump = std::max (maxJump, db);
            }
            prev = e;
            have = true;
        }
        std::printf ("  EDC  max adjacent 10 ms jump in 20–160 ms = %.2f dB\n", maxJump);
        expectTrue (maxJump < 8.0, "processor EDC has no step across the handoff");
    }

    // Default-mix peak cell the docs quote: HOA3, RT60 8 s, true 2×2×2 m
    // (positions clamped, wall β left at 0.98), input −8 dBFS RMS, 100% wet.
    // Output 0 and Output +12. The +12 number is what README / CHANGELOG cite.
    {
        constexpr int kN = 48000 * 3;
        constexpr float kTargetRms = 0.12589254117f;
        constexpr float kPlus10 = 3.16227766f;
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
        const auto baseL = pink (kN, 1u);
        const auto baseR = pink (kN, 2u);
        auto peakDb = [&] (float outDb) -> double
        {
            auto p = std::make_unique<FullReflectionReverbProcessor>();
            expectTrue (setLayout (*p, juce::AudioChannelSet::stereo(),
                                   juce::AudioChannelSet::ambisonic (3)),
                        "HOA3 peak-cell layout accepted");
            setParam (*p, IDs::dryWet, 1.0f);
            setParam (*p, IDs::rt60, 8.0f);
            setParam (*p, IDs::roomWidth, 2.0f);
            setParam (*p, IDs::roomDepth, 2.0f);
            setParam (*p, IDs::roomHeight, 2.0f);
            setParam (*p, IDs::outputGain, outDb);
            p->prepareToPlay (48000.0, 256);
            const int nOut = p->getTotalNumOutputChannels();
            juce::AudioBuffer<float> buf (nOut, kN);
            buf.clear();
            int done = 0;
            juce::MidiBuffer midi;
            double pk = 0.0;
            bool finite = true;
            while (done < kN)
            {
                const int m = std::min (256, kN - done);
                juce::AudioBuffer<float> chunk (nOut, m);
                chunk.clear();
                for (int i = 0; i < m; ++i)
                {
                    chunk.setSample (0, i, baseL[(size_t) (done + i)] * kPlus10);
                    if (chunk.getNumChannels() > 1)
                        chunk.setSample (1, i, baseR[(size_t) (done + i)] * kPlus10);
                }
                p->processBlock (chunk, midi);
                for (int c = 0; c < nOut; ++c)
                {
                    const float* x = chunk.getReadPointer (c);
                    for (int i = 0; i < m; ++i)
                    {
                        if (! std::isfinite (x[i]))
                            finite = false;
                        pk = std::max (pk, (double) std::abs (x[i]));
                    }
                }
                done += m;
            }
            expectTrue (finite, "HOA3 2x2x2 peak cell is finite");
            return 20.0 * std::log10 (std::max (pk, 1.0e-20));
        };
        const double out0 = peakDb (0.0f);
        const double out12 = peakDb (12.0f);
        std::printf ("  peak-cell HOA3 2x2x2 RT60 8 in -8  out0 %.2f dBFS  out+12 %.2f dBFS\n",
                     out0, out12);
        expectTrue (std::abs ((out12 - out0) - 12.0) < 0.05,
                    "Output +12 dB is 12 dB above Output 0 on the 2x2x2 cell");
        // Locked to this render. README and CHANGELOG quote the same pair.
        constexpr double kDocOut0 = 9.02;
        constexpr double kDocOut12 = 21.02;
        char msg[160];
        std::snprintf (msg, sizeof msg,
                       "2x2x2 Output 0 peak %.2f dBFS matches the documented %.2f",
                       out0, kDocOut0);
        expectTrue (std::abs (out0 - kDocOut0) < 1.0, msg);
        std::snprintf (msg, sizeof msg,
                       "2x2x2 Output +12 peak %.2f dBFS matches the documented %.2f",
                       out12, kDocOut12);
        expectTrue (std::abs (out12 - kDocOut12) < 1.0, msg);
    }

    if (gFails == 0)
        std::printf ("All DSP batch 2 checks passed\n");
    else
        std::printf ("%d DSP batch 2 checks failed\n", gFails);
    return gFails == 0 ? 0 : 1;
}
