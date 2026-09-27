#include "MeterBridge.h"

namespace fr::ui
{
namespace
{
    constexpr float kSegDb = 2.0f;
    constexpr int kSegments = (int) ((MeterBridge::kCeilDb - MeterBridge::kFloorDb) / kSegDb);   // 33
    constexpr float kScaleMarks[] = { 6.0f, 0.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f };

    const char* const kNames[] = { "IN", "OUT", "ER", "LATE" };

    juce::Colour channelColour (int i)
    {
        switch (i)
        {
            case MeterBridge::in:   return muted();
            case MeterBridge::out:  return teal();
            case MeterBridge::er:   return gold();
            case MeterBridge::late: return teal();
            default:                break;
        }
        return muted();
    }
}

MeterBridge::MeterBridge()
{
    setTitle ("Meters");
    setDescription ("Sample peak meters: input, output, early reflections bus, late reverb bus.");
    setInterceptsMouseClicks (true, false);
}

void MeterBridge::tick (const std::array<float, numChannels>& linearPeaks, bool bypassed, float dt)
{
    bypassed_ = bypassed;
    for (int i = 0; i < numChannels; ++i)
    {
        auto& b = ch_[(size_t) i];
        const float x = bypassed ? 0.0f : linearPeaks[(size_t) i];
        const float db = x > 1.0e-6f ? 20.0f * std::log10 (x) : -120.0f;

        b.levelDb = db >= b.levelDb ? db : juce::jmax (db, b.levelDb - kReleaseDbPerSec * dt);

        if (b.levelDb >= b.holdDb)
        {
            b.holdDb = b.levelDb;
            b.holdLeft = kHoldSeconds;
        }
        else if (b.holdLeft > 0.0f)
            b.holdLeft -= dt;
        else
            b.holdDb = juce::jmax (b.levelDb, b.holdDb - kReleaseDbPerSec * dt);
    }
    repaint();
}

juce::Rectangle<float> MeterBridge::barArea() const
{
    // Header 26, labels + numbers 36 below the bars.
    return getLocalBounds().toFloat().withTrimmedTop (30.0f).withTrimmedBottom (42.0f)
                                     .withTrimmedLeft (44.0f).withTrimmedRight (18.0f);
}

float MeterBridge::yForDb (float db, juce::Rectangle<float> bar) const noexcept
{
    const float t = (juce::jlimit (kFloorDb, kCeilDb, db) - kFloorDb) / (kCeilDb - kFloorDb);
    return bar.getBottom() - t * bar.getHeight();
}

void MeterBridge::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel());
    g.fillRect (r);
    g.setColour (hair());
    g.drawRect (r, 1.0f);

    auto head = r.reduced (12.0f, 0.0f).removeFromTop (26.0f).withTrimmedTop (4.0f);
    g.setFont (font (11.0f, true));
    g.setColour (gold());
    g.drawText ("METERS", head, juce::Justification::centredLeft);
    g.setFont (font (11.0f));
    g.setColour (muted());
    g.drawText (bypassed_ ? "BYPASSED" : "peak dBFS", head, juce::Justification::centredRight);

    const auto area = barArea();
    const float colW = area.getWidth() / (float) numChannels;
    const float barW = juce::jmin (26.0f, colW - 14.0f);

    // Scale column.
    g.setFont (font (10.5f));
    for (float mark : kScaleMarks)
    {
        const float y = yForDb (mark, area);
        g.setColour (mark == 0.0f ? muted() : hair());
        g.fillRect (area.getX() - 6.0f, y - 0.5f, 4.0f, 1.0f);
        g.setColour (muted());
        const auto label = mark > 0.0f ? "+" + juce::String ((int) mark) : juce::String ((int) mark);
        g.drawText (label, juce::Rectangle<float> (r.getX() + 4.0f, y - 7.0f, area.getX() - r.getX() - 12.0f, 14.0f),
                    juce::Justification::centredRight);
    }

    const float segH = area.getHeight() / (float) kSegments;
    for (int i = 0; i < numChannels; ++i)
    {
        const auto col = channelColour (i);
        const auto& b = ch_[(size_t) i];
        const float cx = area.getX() + colW * ((float) i + 0.5f);
        auto well = juce::Rectangle<float> (cx - barW * 0.5f - 2.0f, area.getY() - 2.0f,
                                            barW + 4.0f, area.getHeight() + 4.0f);
        g.setColour (fr::ui::well());
        g.fillRect (well);

        for (int s = 0; s < kSegments; ++s)
        {
            const float lo = kFloorDb + kSegDb * (float) s;
            const bool lit = b.levelDb > lo;
            const bool overZero = lo >= 0.0f;
            const float y1 = area.getBottom() - segH * (float) (s + 1);
            juce::Colour c = lit ? (overZero ? over (col) : col) : unlit (col);
            g.setColour (c);
            g.fillRect (cx - barW * 0.5f, y1 + 0.5f, barW, segH - 1.5f);
        }

        if (b.holdDb > kFloorDb)
        {
            g.setColour (text());
            g.fillRect (cx - barW * 0.5f, yForDb (b.holdDb, area) - 1.0f, barW, 2.0f);
        }

        const float labelY = area.getBottom() + 6.0f;
        g.setFont (font (11.0f, true));
        g.setColour (col);
        g.drawText (kNames[i], juce::Rectangle<float> (cx - colW * 0.5f, labelY, colW, 15.0f),
                    juce::Justification::centred);

        juce::String v = juce::String::fromUTF8 ("\xe2\x80\x94");
        if (b.holdDb > 0.0f)
            v = "OVER";
        else if (b.holdDb > kFloorDb)
            v = juce::String (b.holdDb, 1);
        g.setFont (font (11.0f, b.holdDb > 0.0f));
        g.setColour (b.holdDb > kFloorDb ? text() : muted());
        g.drawText (v, juce::Rectangle<float> (cx - colW * 0.5f, labelY + 15.0f, colW, 15.0f),
                    juce::Justification::centred);
    }
}
}
