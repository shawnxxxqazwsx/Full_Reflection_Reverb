#include "MeterBridge.h"

#include <cmath>

namespace fr::ui
{
namespace
{
    constexpr float kCx = 170.0f;   // 906 − 736
    constexpr float kCy = 154.0f;   // 212 − 58
    constexpr float kRingR[] = { 98.0f, 82.0f, 66.0f, 50.0f };
    constexpr float kRingW = 10.0f;
    const char* const kNames[] = { "IN", "OUT", "ER", "LATE" };

    juce::Colour ringColour (int i)
    {
        if (i == MeterBridge::er)   return groupOf (Group::space).lit;
        if (i == MeterBridge::late) return groupOf (Group::decay).lit;
        return meterIO();
    }

    juce::String dbText (float db)
    {
        if (db < -99.0f)
            return "-inf dB";
        return juce::String (db, 1) + " dB";
    }

    juce::Point<float> polar (float radius, float angle)
    {
        return { kCx + std::sin (angle) * radius, kCy - std::cos (angle) * radius };
    }
}

MeterBridge::MeterBridge()
{
    setTitle ("Meters");
    setDescription ("Concentric sample-peak meters for input, output, early reflections and late reverb.");
    badges_[in]   = { 8.0f, 314.0f, 156.0f, 24.0f };
    badges_[out]  = { 176.0f, 314.0f, 156.0f, 24.0f };
    badges_[er]   = { 8.0f, 344.0f, 156.0f, 24.0f };
    badges_[late] = { 176.0f, 344.0f, 156.0f, 24.0f };
}

float MeterBridge::angleForDb (float db) noexcept
{
    db = juce::jlimit (-60.0f, 6.0f, db);
    return -0.75f * juce::MathConstants<float>::pi
         + (db + 60.0f) / 66.0f * 1.5f * juce::MathConstants<float>::pi;
}

void MeterBridge::tick (const std::array<float, numChannels>& linearPeaks, bool bypassed, float dt)
{
    bypassed_ = bypassed;
    dt = juce::jlimit (0.0f, 0.1f, dt);
    for (int i = 0; i < numChannels; ++i)
    {
        auto& b = ch_[(size_t) i];
        const float x = linearPeaks[(size_t) i];
        const float db = x > 1.0e-6f ? 20.0f * std::log10 (x) : -120.0f;
        const float tau = db > b.levelDb ? 0.005f : 0.300f;
        const float k = 1.0f - std::exp (-dt / tau);
        b.levelDb += (db - b.levelDb) * k;

        if (b.levelDb >= b.holdDb)
        {
            b.holdDb = b.levelDb;
            b.holdLeft = 1.5f;
        }
        else if (b.holdLeft > 0.0f)
            b.holdLeft -= dt;
        else
            b.holdDb = juce::jmax (b.levelDb, b.holdDb - 20.0f * dt);
    }
    repaint();
}

void MeterBridge::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < numChannels; ++i)
    {
        if (badges_[(size_t) i].contains (e.position))
        {
            ch_[(size_t) i].holdDb = ch_[(size_t) i].levelDb;
            ch_[(size_t) i].holdLeft = 0.0f;
            repaint();
            return;
        }
    }
}

void MeterBridge::paint (juce::Graphics& g)
{
    const float aStart = angleForDb (-60.0f);
    const float aEnd = angleForDb (6.0f);
    const float aZero = angleForDb (0.0f);
    const juce::PathStrokeType ringStroke (kRingW, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::butt);

    {
        juce::ColourGradient bezel (bezTop(), kCx, kCy - 148.0f, bezBot(), kCx, kCy + 148.0f, false);
        g.setGradientFill (bezel);
        g.fillEllipse (kCx - 148.0f, kCy - 148.0f, 296.0f, 296.0f);
        juce::ColourGradient well (dispTop(), kCx, kCy - 136.0f, dispBot(), kCx, kCy + 136.0f, false);
        g.setGradientFill (well);
        g.fillEllipse (kCx - 136.0f, kCy - 136.0f, 272.0f, 272.0f);
        juce::ColourGradient bottomGlow (meterGlow().withAlpha (0.10f), kCx, kCy + 80.0f,
                                         meterGlow().withAlpha (0.0f), kCx, kCy + 80.0f, true);
        g.setGradientFill (bottomGlow);
        g.fillEllipse (kCx - 136.0f, kCy - 20.0f, 272.0f, 200.0f);
    }

    g.setFont (font (10.0f, Weight::semibold));
    for (int k = 0; k <= 22; ++k)
    {
        const float db = -60.0f + 3.0f * (float) k;
        const float a = angleForDb (db);
        const bool major = std::abs (std::fmod (db + 60.0f, 12.0f)) < 0.01f || db > 5.9f;
        const float r0 = 105.5f;
        const float r1 = major ? 112.0f : 108.0f;
        g.setColour (mScale().withAlpha (major ? 0.95f : 0.45f));
        g.drawLine (juce::Line<float> (polar (r0, a), polar (r1, a)), major ? 1.3f : 1.0f);
        if (major)
        {
            const auto p = polar (122.0f, a);
            const auto label = db > 0.0f ? "+" + juce::String ((int) db) : juce::String ((int) db);
            g.drawText (label, juce::Rectangle<float> (p.x - 14.0f, p.y - 7.0f, 28.0f, 14.0f),
                        juce::Justification::centred, false);
        }
    }

    for (int i = 0; i < numChannels; ++i)
    {
        const float r = kRingR[i];
        juce::Path track;
        track.addCentredArc (kCx, kCy, r, r, 0.0f, aStart, aEnd, true);
        g.setColour (meterTrack());
        g.strokePath (track, ringStroke);

        const float level = ch_[(size_t) i].levelDb;
        const auto col = ringColour (i);
        if (level > -60.0f)
        {
            juce::Path body;
            body.addCentredArc (kCx, kCy, r, r, 0.0f, aStart, juce::jmin (angleForDb (level), aZero), true);
            g.setColour (col);
            g.strokePath (body, ringStroke);
        }
        if (level > 0.0f)
        {
            juce::Path hot;
            hot.addCentredArc (kCx, kCy, r, r, 0.0f, aZero, angleForDb (level), true);
            g.setColour (over());
            g.strokePath (hot, ringStroke);
        }

        // Left-middle of the name, 9 px to the right of this ring's −60 dB end.
        const auto anchor = polar (r, aStart) + juce::Point<float> (kRingW * 0.9f, 1.0f);
        g.setColour (mLabel());
        g.setFont (font (10.0f, Weight::extra).withExtraKerningFactor (0.06f));
        g.drawText (kNames[i], juce::Rectangle<float> (anchor.x, anchor.y - 5.5f, 36.0f, 11.0f),
                    juce::Justification::centredLeft, false);

        if (ch_[(size_t) i].holdDb > -60.0f)
        {
            const auto hp = polar (r, angleForDb (ch_[(size_t) i].holdDb));
            g.setColour (peakHold());
            g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (hp));
        }
    }

    for (int i = 0; i < numChannels; ++i)
    {
        auto badge = badges_[(size_t) i];
        g.setColour (chip());
        g.fillRoundedRectangle (badge, 12.0f);
        g.setColour (neuDark().withAlpha (0.35f));
        g.drawRoundedRectangle (badge, 12.0f, 1.0f);

        auto dot = juce::Rectangle<float> (badge.getX() + 10.0f, badge.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setColour (ringColour (i));
        g.fillEllipse (dot);
        if (i == in || i == out)
        {
            g.setColour (meterIOEdge());
            g.drawEllipse (dot, 0.8f);
        }

        g.setColour (text2());
        g.setFont (font (10.0f, Weight::extra));
        g.drawText (kNames[i], badge.withTrimmedLeft (22).withTrimmedRight (70),
                    juce::Justification::centredLeft, false);
        g.setColour (text());
        g.setFont (font (11.0f, Weight::bold));
        g.drawText (dbText (ch_[(size_t) i].holdDb), badge.withTrimmedLeft (52).withTrimmedRight (8),
                    juce::Justification::centredRight, false);
    }

    juce::ignoreUnused (bypassed_);
}
}
