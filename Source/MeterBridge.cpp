#include "MeterBridge.h"

namespace fr::ui
{
namespace
{
    constexpr float kScaleMarks[] = { 6.0f, 0.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f };

    const char* const kNames[] = { "IN", "OUT", "ER", "LATE" };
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
    // Room above for the +6 label, room below for the channel name and hold readout.
    return getLocalBounds().toFloat().withTrimmedTop (28.0f).withTrimmedBottom (40.0f)
                                     .withTrimmedLeft (40.0f).withTrimmedRight (12.0f);
}

float MeterBridge::yForDb (float db, juce::Rectangle<float> bar) const noexcept
{
    const float t = (juce::jlimit (kFloorDb, kCeilDb, db) - kFloorDb) / (kCeilDb - kFloorDb);
    return bar.getBottom() - t * bar.getHeight();
}

void MeterBridge::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (bg());
    g.fillRect (r);

    auto head = r.removeFromTop (20.0f).reduced (4.0f, 0.0f);
    const auto titleFont = font (11.5f, Weight::semibold);
    g.setFont (titleFont);
    g.setColour (text2());
    const juce::String title ("Meters");
    const float tw = juce::GlyphArrangement::getStringWidth (titleFont, title);
    g.drawText (title, head.removeFromLeft (tw + 2.0f), juce::Justification::centredLeft);

    auto rule = head.removeFromLeft (juce::jmin (72.0f, head.getWidth() * 0.45f)).reduced (6.0f, 0.0f);
    const float y = rule.getCentreY();
    g.setColour (line());
    g.drawLine (rule.getX(), y, rule.getRight(), y, 1.0f);
    g.setColour (tickMark());
    g.drawLine (rule.getX(), y, rule.getX() - 4.0f, y - 4.0f, 1.0f);
    g.drawLine (rule.getRight(), y, rule.getRight() + 4.0f, y - 4.0f, 1.0f);

    g.setFont (font (11.0f, Weight::medium));
    g.setColour (bypassed_ ? accent() : text3());
    g.drawText (bypassed_ ? "BYPASSED" : "peak dBFS", head, juce::Justification::centredRight);

    const auto area = barArea();
    const float colW = area.getWidth() / (float) numChannels;
    constexpr float barW = 6.0f;

    g.setFont (font (10.0f, Weight::regular));
    for (float mark : kScaleMarks)
    {
        const float my = yForDb (mark, area);
        g.setColour (mark == 0.0f ? text2() : text3());
        g.fillRect (area.getX() - 8.0f, my - 0.5f, 5.0f, 1.0f);
        const auto label = mark > 0.0f ? "+" + juce::String ((int) mark) : juce::String ((int) mark);
        g.drawText (label, juce::Rectangle<float> (r.getX(), my - 7.0f, area.getX() - r.getX() - 10.0f, 14.0f),
                    juce::Justification::centredRight);
    }

    {
        const float y0 = yForDb (0.0f, area);
        g.setColour (line());
        g.drawLine (area.getX(), y0, area.getRight(), y0, 1.0f);
    }

    for (int i = 0; i < numChannels; ++i)
    {
        const auto& b = ch_[(size_t) i];
        const float cx = area.getX() + colW * ((float) i + 0.5f);
        auto slot = juce::Rectangle<float> (cx - barW * 0.5f, area.getY(), barW, area.getHeight());

        g.setColour (track());
        g.fillRoundedRectangle (slot, 3.0f);

        const float levelY = yForDb (b.levelDb, area);
        if (levelY < area.getBottom() - 0.5f)
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (slot, 3.0f);
            g.reduceClipRegion (clip);
            g.setColour (accent());
            g.fillRect (slot.getX(), levelY, slot.getWidth(), area.getBottom() - levelY);
            g.restoreState();
        }

        if (b.holdDb > kFloorDb)
        {
            const float hy = yForDb (b.holdDb, area);
            g.setColour (text());
            g.fillRect (cx - 6.0f, hy - 0.75f, 12.0f, 1.5f);
        }

        const float labelY = area.getBottom() + 6.0f;
        g.setFont (font (10.0f, Weight::semibold));
        g.setColour (text2());
        g.drawText (kNames[i], juce::Rectangle<float> (cx - colW * 0.5f, labelY, colW, 14.0f),
                    juce::Justification::centred);

        juce::String v = juce::String::fromUTF8 ("\xe2\x80\x94");
        if (b.holdDb > 0.0f)
            v = "OVER";
        else if (b.holdDb > kFloorDb)
            v = juce::String (b.holdDb, 1);
        g.setFont (font (11.5f, b.holdDb > 0.0f ? Weight::semibold : Weight::medium));
        g.setColour (b.holdDb > kFloorDb ? text() : text3());
        g.drawText (v, juce::Rectangle<float> (cx - colW * 0.5f, labelY + 14.0f, colW, 16.0f),
                    juce::Justification::centred);
    }
}
}
