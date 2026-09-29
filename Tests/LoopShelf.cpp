#include "FdnReverb.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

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

    float dbDiff (float got, float target)
    {
        if (! (got > 0.0f) || ! (target > 0.0f))
            return 1000.0f;
        return 20.0f * std::log10 (got / target);
    }

    bool coeffClose (const fr::FdnShelfCoeffs& a, const fr::FdnShelfCoeffs& b, float tol)
    {
        return std::abs (a.b0 - b.b0) <= tol
            && std::abs (a.b1 - b.b1) <= tol
            && std::abs (a.a1 - b.a1) <= tol;
    }

    float sineAmplitude (const fr::FdnShelfCoeffs& c, float freqHz, float fs, int n)
    {
        float z = 0.0f;
        double acc = 0.0;
        const int start = (n * 3) / 4;
        for (int i = 0; i < n; ++i)
        {
            const float x = std::sin (fr::kTwoPi * freqHz * (float) i / fs);
            const float y = fr::processFdnShelf (x, c, z);
            if (i >= start)
                acc += (double) y * (double) y;
        }
        const int count = n - start;
        return (float) (std::sqrt (acc / (double) count) * std::sqrt (2.0));
    }
}

int main()
{
    std::printf ("FDN low-shelf attenuation\n");

    const float rates[] = { 44100.0f, 48000.0f, 96000.0f };
    for (float fs : rates)
    {
        const float m = 0.062f * fs;
        const float tLo = 3.20f;
        const float tHi = 1.15f;
        const float gL = fr::fdnLoopGain (m, tLo, fs);
        const float gH = fr::fdnLoopGain (m, tHi, fs);
        const fr::FdnShelfCoeffs shelf = fr::fdnLowShelf (gL, gH, fr::kFdnBandSplitHz, fs);

        const float atDc = fr::fdnShelfMagnitude (shelf, 0.0f, fs);
        const float atNy = fr::fdnShelfMagnitude (shelf, 0.5f * fs, fs);
        const float at20 = fr::fdnShelfMagnitude (shelf, 20.0f, fs);
        const float at20k = fr::fdnShelfMagnitude (shelf, std::min (20000.0f, 0.45f * fs), fs);
        const float atSplit = fr::fdnShelfMagnitude (shelf, fr::kFdnBandSplitHz, fs);
        const float at300 = fr::fdnShelfMagnitude (shelf, 300.0f, fs);
        const float geom = std::sqrt (gL * gH);

        char msg[192];
        std::snprintf (msg, sizeof msg,
                       "fs %.0f DC hits T60 Low gain (rel %.2e)",
                       fs, (double) ((atDc - gL) / gL));
        expectTrue (std::abs (atDc - gL) / gL < 1.0e-5f, msg);

        std::snprintf (msg, sizeof msg,
                       "fs %.0f Nyquist hits T60 High gain (rel %.2e)",
                       fs, (double) ((atNy - gH) / gH));
        expectTrue (std::abs (atNy - gH) / gH < 1.0e-5f, msg);

        std::snprintf (msg, sizeof msg,
                       "fs %.0f 20 Hz is the low end (%.3f dB vs T60 Low)",
                       fs, dbDiff (at20, gL));
        expectTrue (std::abs (dbDiff (at20, gL)) < 0.05f, msg);

        std::snprintf (msg, sizeof msg,
                       "fs %.0f high end is T60 High (%.3f dB, f=%.0f)",
                       fs, dbDiff (at20k, gH), std::min (20000.0f, 0.45f * fs));
        expectTrue (std::abs (dbDiff (at20k, gH)) < 0.20f, msg);

        std::snprintf (msg, sizeof msg,
                       "fs %.0f crossover stays at 4 kHz (geom-mean %.3f dB, not 300 Hz)",
                       fs, dbDiff (atSplit, geom));
        expectTrue (std::abs (dbDiff (atSplit, geom)) < 0.02f, msg);
        expectTrue (std::abs (dbDiff (at300, gL)) < 0.15f
                        && std::abs (dbDiff (at300, geom)) > 0.5f,
                    "300 Hz stays on the low shelf, it is not the crossover");

        float prev = atDc;
        bool mono = true;
        for (int k = 1; k <= 24; ++k)
        {
            const float f = 20.0f * std::pow (2.0f, (float) k * 0.45f);
            if (f >= 0.5f * fs)
                break;
            const float mag = fr::fdnShelfMagnitude (shelf, f, fs);
            if (mag > prev + 1.0e-5f)
                mono = false;
            prev = mag;
        }
        expectTrue (mono, "shelf falls smoothly from T60 Low toward T60 High");

        const float sineLo = sineAmplitude (shelf, 40.0f, fs, (int) fs);
        const float sineHi = sineAmplitude (shelf, std::min (18000.0f, 0.42f * fs), fs, (int) fs / 4);
        const float expectLo = fr::fdnShelfMagnitude (shelf, 40.0f, fs);
        const float expectHi = fr::fdnShelfMagnitude (shelf, std::min (18000.0f, 0.42f * fs), fs);
        std::snprintf (msg, sizeof msg,
                       "fs %.0f running shelf matches |H| (low %.3f dB, high %.3f dB)",
                       fs, dbDiff (sineLo, expectLo), dbDiff (sineHi, expectHi));
        expectTrue (std::abs (dbDiff (sineLo, expectLo)) < 0.05f
                        && std::abs (dbDiff (sineHi, expectHi)) < 0.08f, msg);

        std::snprintf (msg, sizeof msg, "fs %.0f pole stays inside the unit circle", fs);
        expectTrue (std::abs (shelf.a1) < 0.999f, msg);
    }

    // Length change: scale the two gains by m2/m1. Same crossover, no second stage.
    {
        const float fs = 48000.0f;
        const float tLo = 2.80f;
        const float tHi = 1.10f;
        const float m1 = 1700.0f;
        const float m2 = 5300.0f;
        const float alpha = m2 / m1;
        const float gL1 = fr::fdnLoopGain (m1, tLo, fs);
        const float gH1 = fr::fdnLoopGain (m1, tHi, fs);
        const float gL2 = fr::fdnLoopGain (m2, tLo, fs);
        const float gH2 = fr::fdnLoopGain (m2, tHi, fs);
        const float relL = std::abs (std::pow (gL1, alpha) - gL2) / gL2;
        const float relH = std::abs (std::pow (gH1, alpha) - gH2) / gH2;
        char msg[160];
        std::snprintf (msg, sizeof msg,
                       "delay ratio scales both loop gains (low rel %.2e, high rel %.2e)",
                       relL, relH);
        expectTrue (relL < 1.0e-5f && relH < 1.0e-5f, msg);

        const fr::FdnShelfCoeffs scaled = fr::fdnLowShelf (std::pow (gL1, alpha), std::pow (gH1, alpha),
                                                           fr::kFdnBandSplitHz, fs);
        const fr::FdnShelfCoeffs direct = fr::fdnLowShelf (gL2, gH2, fr::kFdnBandSplitHz, fs);
        expectTrue (coeffClose (scaled, direct, 2.0e-5f),
                    "new length reuses the shelf; coefficients match a from-scratch design");
        const float geom2 = std::sqrt (gL2 * gH2);
        const float atSplit = fr::fdnShelfMagnitude (scaled, fr::kFdnBandSplitHz, fs);
        expectTrue (std::abs (dbDiff (atSplit, geom2)) < 0.02f,
                    "scaled shelf keeps the 4 kHz crossover");
    }

    // The tank's shelves are that filter. HF damping is the second section.
    {
        const float fs = 48000.0f;
        fr::FdnReverb fdn;
        fdn.prepare (fs);
        fr::FdnConfig c;
        c.sampleRate = fs;
        c.rt60 = 2.40f;
        c.t60LoRatio = 1.20f;
        c.t60HiRatio = 0.75f;
        c.hfDamping = 0.0f;
        c.roomMean = 4.333f;
        c.ceilingColor = 0.0f;
        c.modulation = 0.0f;
        c.predelaySeconds = 0.0f;
        c.handoffSeconds = 0.0f;
        c.handoffGain = 0.5f;
        fdn.setConfig (c);

        float tLo = 0.0f, tHi = 0.0f;
        fr::lateT60Bands (c.rt60, c.t60LoRatio, c.t60HiRatio, 0.0f, c.roomMean, 0.0f, tLo, tHi);
        const float tKnob = fr::lateT60KnobBand (c.rt60, c.t60HiRatio);
        bool ends = true;
        bool hfUnity = true;
        for (int i = 0; i < fr::FdnReverb::kLines; ++i)
        {
            const float m = (float) fdn.tunedDelaySamples (i);
            const float gL = fr::fdnLoopGain (m, tLo, fs);
            const float gK = fr::fdnLoopGain (m, tKnob, fs);
            const auto live = fdn.lineAttenuation (i);
            const float dc = fr::fdnShelfMagnitude (live.t60, 0.0f, fs);
            const float ny = fr::fdnShelfMagnitude (live.t60, 0.5f * fs, fs);
            if (std::abs (dc - gL) / gL > 1.0e-5f || std::abs (ny - gK) / gK > 1.0e-5f)
                ends = false;
            if (std::abs (live.hf.b0 - 1.0f) > 1.0e-6f || live.hf.b1 != 0.0f || live.hf.a1 != 0.0f)
                hfUnity = false;
            const float fullNy = fr::fdnShelfMagnitude (live.t60, 0.5f * fs, fs)
                                 * fr::fdnShelfMagnitude (live.hf, 0.5f * fs, fs);
            const float gFull = fr::fdnLoopGain (m, tHi, fs);
            if (std::abs (fullNy - gFull) / gFull > 1.0e-4f)
                ends = false;
        }
        expectTrue (ends, "live T60 shelf hits low at DC and the T60 High knob at Nyquist");
        expectTrue (hfUnity, "HF damping 0 leaves the HF shelf at unity");
        expectTrue (std::abs (tHi - tKnob) < 1.0e-4f, "HF 0 does not move the air-band T60 off the knob");

        const auto shelfOff = fdn.lineAttenuation (4).t60;
        c.hfDamping = 0.80f;
        c.ceilingColor = 0.08f;
        fdn.setConfig (c);
        const auto on = fdn.lineAttenuation (4);
        expectTrue (coeffClose (shelfOff, on.t60, 1.0e-6f),
                    "HF damping does not rewrite the T60 shelf");

        fr::lateT60Bands (c.rt60, c.t60LoRatio, c.t60HiRatio, c.hfDamping, c.roomMean,
                          c.ceilingColor, tLo, tHi);
        const float m4 = (float) fdn.tunedDelaySamples (4);
        const float gK = fr::fdnLoopGain (m4, fr::lateT60KnobBand (c.rt60, c.t60HiRatio), fs);
        const float gF = fr::fdnLoopGain (m4, tHi, fs);
        const float hfDc = fr::fdnShelfMagnitude (on.hf, 0.0f, fs);
        const float hfNy = fr::fdnShelfMagnitude (on.hf, 0.5f * fs, fs);
        const float t60Ny = fr::fdnShelfMagnitude (on.t60, 0.5f * fs, fs);
        char msg[180];
        std::snprintf (msg, sizeof msg,
                       "HF shelf is unity at DC (%.6f) and the extra air gain at Nyquist (got %.6f expect %.6f)",
                       hfDc, hfNy, gF / gK);
        expectTrue (std::abs (hfDc - 1.0f) < 1.0e-5f
                        && std::abs (hfNy - gF / gK) / (gF / gK) < 1.0e-4f, msg);
        expectTrue (std::abs (t60Ny - gK) / gK < 1.0e-5f,
                    "T60 shelf Nyquist stays on the T60 High knob while HF damping is on");

        // Two live lengths: scaling the short line's gains matches the long line.
        const int iShort = 0;
        const int iLong = 14;
        const float mS = (float) fdn.tunedDelaySamples (iShort);
        const float mL = (float) fdn.tunedDelaySamples (iLong);
        const float alpha = mL / mS;
        const auto sS = fdn.lineAttenuation (iShort);
        const auto sL = fdn.lineAttenuation (iLong);
        const float gLs = fr::fdnShelfMagnitude (sS.t60, 0.0f, fs);
        const float gHs = fr::fdnShelfMagnitude (sS.t60, 0.5f * fs, fs);
        const fr::FdnShelfCoeffs scaledT = fr::fdnLowShelf (std::pow (gLs, alpha), std::pow (gHs, alpha),
                                                            fr::kFdnBandSplitHz, fs);
        const float gHfS = fr::fdnShelfMagnitude (sS.hf, 0.5f * fs, fs);
        const fr::FdnShelfCoeffs scaledH = fr::fdnLowShelf (1.0f, std::pow (gHfS, alpha),
                                                            fr::kFdnBandSplitHz, fs);
        std::snprintf (msg, sizeof msg,
                       "line %d vs %d (%.0f → %.0f samples) scales, it does not redesign",
                       iShort, iLong, mS, mL);
        expectTrue (mL > mS * 1.2f && coeffClose (scaledT, sL.t60, 2.0e-5f)
                        && coeffClose (scaledH, sL.hf, 2.0e-5f), msg);
    }

    if (gFails != 0)
    {
        std::fprintf (stderr, "%d failure(s)\n", gFails);
        return 1;
    }
    std::printf ("all shelf checks passed\n");
    return 0;
}
