#include "MeterBridge.h"

namespace fr::ui
{
namespace
{
    constexpr float kScaleMarks[] = { 6.0f, 0.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f };
    const char* const kNames[] = { "IN", "OUT", "ER", "LATE" };
    constexpr float kBarW = 6.0f;
}

MeterBridge::MeterBridge()
{
    setTitle ("Meters");
    setDescription ("Sample peak meters: input, output, early reflections bus, late reverb bus.");
    setInterceptsMouseClicks (true, false);
    setOpaque (false);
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
    // Title row 26, name + peak readout 40 below the bars, scale column on the left.
    return getLocalBounds().toFloat().withTrimmedTop (28.0f).withTrimmedBottom (40.0f)
                                     .withTrimmedLeft (48.0f).withTrimmedRight (6.0f);
}

float MeterBridge::yForDb (float db, juce::Rectangle<float> bar) const noexcept
{
    const float t = (juce::jlimit (kFloorDb, kCeilDb, db) - kFloorDb) / (kCeilDb - kFloorDb);
    return bar.getBottom() - t * bar.getHeight();
}

juce::Array<juce::Rectangle<int>> MeterBridge::clearRects() const
{
    juce::Array<juce::Rectangle<int>> out;
    auto all = getLocalBounds();
    out.add (all.withHeight (26));
    out.add (all.removeFromBottom (42));
    out.add (getLocalBounds().withWidth (52));

    const auto area = barArea();
    const float colW = area.getWidth() / (float) numChannels;
    for (int i = 0; i < numChannels; ++i)
    {
        const float cx = area.getX() + colW * ((float) i + 0.5f);
        out.add (juce::Rectangle<float> (cx - 11.0f, area.getY() - 2.0f,
                                         22.0f, area.getHeight() + 4.0f).toNearestInt());
    }
    return out;
}

void MeterBridge::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    auto head = r.reduced (2.0f, 0.0f).removeFromTop (20.0f);
    g.setFont (font (12.5f, Weight::medium));
    g.setColour (secondary());
    g.drawText ("Meters", head, juce::Justification::centredLeft);

    if (bypassed_)
    {
        g.setFont (font (11.0f, Weight::semibold));
        g.setColour (accent());
        g.drawText ("BYPASSED", head, juce::Justification::centredRight);
    }
    else
    {
        g.setFont (font (10.5f, Weight::regular));
        g.setColour (tertiary());
        g.drawText ("peak dBFS", head, juce::Justification::centredRight);
    }

    if (decorate())
    {
        const float y = 22.0f;
        const float x0 = 2.0f, x1 = r.getRight() - 2.0f;
        g.setColour (deco().withAlpha (alpha::underline));
        g.drawLine (x0, y, x1, y, 0.75f);
        g.setColour (deco().withAlpha (alpha::ticks));
        for (float x : { x0, x1 })
            g.drawLine (x - 3.0f, y + 3.0f, x + 3.0f, y - 3.0f, 0.75f);
    }

    const auto area = barArea();
    const float colW = area.getWidth() / (float) numChannels;

    g.setFont (font (10.0f, Weight::regular));
    for (float mark : kScaleMarks)
    {
        const float y = yForDb (mark, area);
        const bool zero = std::abs (mark) < 0.1f;
        g.setColour (zero ? secondary() : tertiary());
        const auto label = mark > 0.0f ? "+" + juce::String ((int) mark) : juce::String ((int) mark);
        g.drawText (label, juce::Rectangle<float> (0.0f, y - 7.0f, area.getX() - 8.0f, 14.0f),
                    juce::Justification::centredRight);
        g.setColour (zero ? secondary() : hairline());
        g.fillRect (area.getX() - 6.0f, y - 0.5f, 4.0f, 1.0f);
    }

    for (int i = 0; i < numChannels; ++i)
    {
        const auto& b = ch_[(size_t) i];
        const float cx = area.getX() + colW * ((float) i + 0.5f);
        auto well = juce::Rectangle<float> (cx - kBarW * 0.5f, area.getY(), kBarW, area.getHeight());

        g.setColour (track());
        g.fillRoundedRectangle (well, 3.0f);

        if (b.levelDb > kFloorDb)
        {
            const float y = yForDb (b.levelDb, area);
            auto fill = well.withTop (y);
            if (fill.getHeight() > 1.0f)
            {
                g.setColour (accent());
                g.fillRoundedRectangle (fill, 3.0f);
            }
        }

        if (b.holdDb > kFloorDb)
        {
            const float yp = yForDb (b.holdDb, area);
            g.setColour (peak());
            g.fillRect (cx - 6.0f, yp - 0.75f, 12.0f, 1.5f);
        }

        const float labelY = area.getBottom() + 6.0f;
        auto nameFont = font (10.0f, Weight::semibold).withExtraKerningFactor (0.06f);
        g.setFont (nameFont);
        g.setColour (secondary());
        g.drawText (kNames[i], juce::Rectangle<float> (cx - colW * 0.5f, labelY, colW, 14.0f),
                    juce::Justification::centred);

        juce::String v = juce::String::fromUTF8 ("\xe2\x80\x94");
        juce::Colour vc = tertiary();
        auto vf = font (11.5f, Weight::medium);
        if (b.holdDb > 0.0f)
        {
            v = "OVER";
            vc = accent();
            vf = font (11.5f, Weight::semibold);
        }
        else if (b.holdDb > kFloorDb)
        {
            v = juce::String (b.holdDb, 1);
            vc = primary();
        }
        g.setFont (vf);
        g.setColour (vc);
        g.drawText (v, juce::Rectangle<float> (cx - colW * 0.5f, labelY + 14.0f, colW, 16.0f),
                    juce::Justification::centred);
    }
}
}
