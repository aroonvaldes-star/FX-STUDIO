#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ArdesyLookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace ardesy::ui
{

class VUMeterComponent : public juce::Component
{
public:
    explicit VUMeterComponent(bool stereo = true) : isStereo(stereo) {}

    void setLevels(float left, float right = 0.0f, bool clip = false)
    {
        const float newL = std::max(left, levelL * 0.80f);
        const float newR = std::max(right, levelR * 0.80f);
        const float newPeakL = std::max(newL, peakL * 0.94f);
        const float newPeakR = std::max(newR, peakR * 0.94f);
        const bool newClip = clip || (left > 0.95f) || (right > 0.95f);

        const bool changed = std::abs(newL - levelL) > 0.004f
                          || std::abs(newR - levelR) > 0.004f
                          || std::abs(newPeakL - peakL) > 0.004f
                          || std::abs(newPeakR - peakR) > 0.004f
                          || (newClip != clipActive);

        levelL = newL;
        levelR = newR;
        peakL = newPeakL;
        peakR = newPeakR;
        clipActive = newClip;

        if (changed)
            repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced(1.5f);
        g.setColour(juce::Colour(0xFF080A0F));
        g.fillRoundedRectangle(area, 5.0f);
        g.setColour(clipActive ? Palette::dangerRed : Palette::panelBorder);
        g.drawRoundedRectangle(area, 5.0f, 1.0f);

        auto inner = area.reduced(3.5f);
        if (isStereo)
        {
            const float gap = 2.5f;
            const float barW = (inner.getWidth() - gap) * 0.5f;
            drawBar(g, { inner.getX(), inner.getY(), barW, inner.getHeight() }, levelL, peakL);
            drawBar(g, { inner.getX() + barW + gap, inner.getY(), barW, inner.getHeight() }, levelR, peakR);
        }
        else
        {
            drawBar(g, inner, levelL, peakL);
        }
    }

private:
    static void drawBar(juce::Graphics& g, juce::Rectangle<float> r, float lvl, float peak)
    {
        constexpr int kSegments = 16;
        const float segH = (r.getHeight() - static_cast<float>(kSegments - 1) * 1.5f) / static_cast<float>(kSegments);

        auto toNorm = [](float lin) -> float
        {
            const float db = juce::Decibels::gainToDecibels(lin, -60.0f);
            return juce::jlimit(0.0f, 1.0f, (db + 54.0f) / 57.0f);
        };

        const float normLvl = toNorm(lvl);
        const float normPeak = toNorm(peak);
        const int peakSeg = juce::jlimit(0, kSegments - 1, static_cast<int>(normPeak * static_cast<float>(kSegments)));

        for (int i = 0; i < kSegments; ++i)
        {
            const float frac = static_cast<float>(i + 1) / static_cast<float>(kSegments);
            const float y = r.getBottom() - static_cast<float>(i + 1) * segH - static_cast<float>(i) * 1.5f;
            const juce::Rectangle<float> segRect(r.getX(), y, r.getWidth(), segH);

            juce::Colour col = Palette::mintGreen;
            if (frac > 0.86f) col = Palette::dangerRed;
            else if (frac > 0.68f) col = Palette::yellow;
            else if (frac > 0.48f) col = Palette::cyan;

            const bool lit = (frac <= normLvl) || (i == peakSeg && normPeak > 0.03f);
            g.setColour(lit ? col : col.withAlpha(0.13f));
            g.fillRoundedRectangle(segRect, 1.5f);
        }
    }

    bool isStereo = true;
    float levelL = 0.0f;
    float levelR = 0.0f;
    float peakL = 0.0f;
    float peakR = 0.0f;
    bool clipActive = false;
};

} // namespace ardesy::ui
