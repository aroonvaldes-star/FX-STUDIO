#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "ArdesyLookAndFeel.h"
#include <array>
#include <cmath>

namespace ardesy::ui
{

// Interactive live DJ Touch XY Performance Pad
// Supports: Filter (LPF/HPF + Reso), Echo (Div + Mix), Reverb (Size + Mix),
// Flanger (Rate + Depth), Bitcrush (Crush + FX Mix).
// In HOLD mode (default), releasing the mouse returns cleanly to neutral!
class XYPadComponent : public juce::Component
{
public:
    enum Target
    {
        TargetFilter = 0,
        TargetEcho,
        TargetReverb,
        TargetFlanger,
        TargetCrush
    };

    explicit XYPadComponent(juce::AudioProcessorValueTreeState& state)
        : apvts(state)
    {
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        syncFromParameters();
    }

    void setTarget(Target t)
    {
        if (target != t)
        {
            target = t;
            syncFromParameters();
            repaint();
        }
    }

    Target getTarget() const { return target; }

    void setHoldMode(bool shouldHold)
    {
        holdMode = shouldHold;
        repaint();
    }

    bool isHoldMode() const { return holdMode; }

    void syncFromParameters()
    {
        if (isDragging)
            return;

        float nx = 0.5f, ny = 0.25f;
        switch (target)
        {
            case TargetFilter:
                nx = (apvts.getRawParameterValue("colorFilter")->load() + 1.0f) * 0.5f;
                ny = apvts.getRawParameterValue("colorReso")->load();
                break;
            case TargetEcho:
                nx = apvts.getRawParameterValue("echoDiv")->load() / 5.0f;
                ny = apvts.getRawParameterValue("echoMix")->load();
                break;
            case TargetReverb:
                nx = (apvts.getRawParameterValue("reverbSize")->load() - 0.1f) / 0.86f;
                ny = apvts.getRawParameterValue("reverbMix")->load();
                break;
            case TargetFlanger:
                nx = std::sqrt(juce::jlimit(0.0f, 1.0f, (apvts.getRawParameterValue("flangerRate")->load() - 0.05f) / 5.95f));
                ny = apvts.getRawParameterValue("flangerDepth")->load();
                break;
            case TargetCrush:
                nx = apvts.getRawParameterValue("crushAmount")->load();
                ny = apvts.getRawParameterValue("fxDryWet")->load();
                break;
        }
        const float clampedX = juce::jlimit(0.0f, 1.0f, nx);
        const float clampedY = juce::jlimit(0.0f, 1.0f, ny);
        if (std::abs(clampedX - normX) > 0.002f || std::abs(clampedY - normY) > 0.002f)
        {
            normX = clampedX;
            normY = clampedY;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced(1.5f);
        const juce::Colour accent = getAccentColour();

        // Matte dark pad surface
        g.setColour(Palette::bgDark);
        g.fillRoundedRectangle(b, 6.0f);

        // Subtle technical grid
        g.setColour(Palette::panelBorder.withAlpha(0.55f));
        for (int i = 1; i < 4; ++i)
        {
            const float gx = b.getX() + b.getWidth() * (static_cast<float>(i) / 4.0f);
            const float gy = b.getY() + b.getHeight() * (static_cast<float>(i) / 4.0f);
            g.drawVerticalLine(static_cast<int>(gx), b.getY() + 4.0f, b.getBottom() - 4.0f);
            g.drawHorizontalLine(static_cast<int>(gy), b.getX() + 4.0f, b.getRight() - 4.0f);
        }

        if (target == TargetFilter)
        {
            g.setColour(Palette::textMuted.withAlpha(0.4f));
            g.drawVerticalLine(static_cast<int>(b.getCentreX()), b.getY() + 4.0f, b.getBottom() - 4.0f);

            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.setColour(Palette::cyan.withAlpha(0.8f));
            g.drawText("LPF", b.reduced(8.0f, 6.0f), juce::Justification::bottomLeft);
            g.setColour(Palette::yellow.withAlpha(0.8f));
            g.drawText("HPF", b.reduced(8.0f, 6.0f), juce::Justification::bottomRight);
        }
        else
        {
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.setColour(Palette::textMuted.withAlpha(0.65f));
            g.drawText(getXLabel(), b.reduced(8.0f, 5.0f), juce::Justification::bottomRight);
            g.drawText(getYLabel(), b.reduced(8.0f, 5.0f), juce::Justification::topLeft);
        }

        const float px = b.getX() + 10.0f + normX * (b.getWidth() - 20.0f);
        const float py = b.getBottom() - 10.0f - normY * (b.getHeight() - 20.0f);

        // Matte crosshairs
        g.setColour(accent.withAlpha(isDragging ? 0.65f : 0.30f));
        g.drawHorizontalLine(static_cast<int>(py), b.getX() + 3.0f, b.getRight() - 3.0f);
        g.drawVerticalLine(static_cast<int>(px), b.getY() + 3.0f, b.getBottom() - 3.0f);

        // Clean matte puck (no neon glow)
        const float puckR = isDragging ? 8.0f : 6.5f;
        g.setColour(accent);
        g.fillEllipse(px - puckR, py - puckR, puckR * 2.0f, puckR * 2.0f);
        g.setColour(Palette::textMain);
        g.drawEllipse(px - puckR, py - puckR, puckR * 2.0f, puckR * 2.0f, 1.4f);

        // Top-right live readout
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.setColour(isDragging ? Palette::textMain : Palette::textMuted);
        g.drawText(getLiveReadout(), b.reduced(8.0f, 5.0f), juce::Justification::topRight);

        // Mode tag bottom-center
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.setColour(isDragging ? accent : Palette::textMuted.withAlpha(0.7f));
        g.drawText(holdMode ? "HOLD | SUELTA = OFF" : "LOCK | FIJO", b.reduced(6.0f, 5.0f), juce::Justification::centredBottom);

        // Frame border
        g.setColour(isDragging ? accent : Palette::panelBorder);
        g.drawRoundedRectangle(b, 8.0f, isDragging ? 1.8f : 1.1f);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        isDragging = true;
        updateFromPoint(e.position, true);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        updateFromPoint(e.position, true);
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        isDragging = false;
        if (holdMode)
            releaseToNeutral();
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        releaseToNeutral();
        repaint();
    }

private:
    void setParam(const juce::String& id, float plainVal)
    {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(plainVal));
    }

    void updateFromPoint(juce::Point<float> pt, bool engageFx)
    {
        const auto b = getLocalBounds().toFloat().reduced(10.0f);
        normX = juce::jlimit(0.0f, 1.0f, (pt.x - b.getX()) / std::max(1.0f, b.getWidth()));
        normY = juce::jlimit(0.0f, 1.0f, 1.0f - (pt.y - b.getY()) / std::max(1.0f, b.getHeight()));

        switch (target)
        {
            case TargetFilter:
            {
                const float filterVal = normX * 2.0f - 1.0f;
                setParam("colorFilter", filterVal);
                setParam("colorReso", normY);
                break;
            }
            case TargetEcho:
            {
                if (engageFx) setParam("echoOn", 1.0f);
                setParam("echoDiv", std::round(normX * 5.0f));
                setParam("echoMix", normY);
                break;
            }
            case TargetReverb:
            {
                if (engageFx) setParam("reverbOn", 1.0f);
                setParam("reverbSize", 0.1f + normX * 0.86f);
                setParam("reverbMix", normY);
                break;
            }
            case TargetFlanger:
            {
                if (engageFx) setParam("flangerOn", 1.0f);
                setParam("flangerRate", 0.05f + normX * normX * 5.95f);
                setParam("flangerDepth", normY);
                break;
            }
            case TargetCrush:
            {
                if (engageFx) setParam("crushOn", 1.0f);
                setParam("crushAmount", normX);
                setParam("fxDryWet", std::max(0.15f, normY));
                break;
            }
        }
        repaint();
    }

    void releaseToNeutral()
    {
        switch (target)
        {
            case TargetFilter:
                setParam("colorFilter", 0.0f);
                setParam("colorReso", 0.25f);
                normX = 0.5f;
                normY = 0.25f;
                break;
            case TargetEcho:
                setParam("echoOn", 0.0f);
                break;
            case TargetReverb:
                setParam("reverbOn", 0.0f);
                break;
            case TargetFlanger:
                setParam("flangerOn", 0.0f);
                break;
            case TargetCrush:
                setParam("crushOn", 0.0f);
                break;
        }
    }

    juce::Colour getAccentColour() const
    {
        switch (target)
        {
            case TargetFilter:  return normX < 0.48f ? Palette::cyan : (normX > 0.52f ? Palette::yellow : Palette::purpleBright);
            case TargetEcho:    return Palette::purpleBright;
            case TargetReverb:  return Palette::cyan;
            case TargetFlanger: return Palette::mintGreen;
            case TargetCrush:   return Palette::yellow;
        }
        return Palette::purple;
    }

    juce::String getXLabel() const
    {
        switch (target)
        {
            case TargetFilter:  return "FILTER";
            case TargetEcho:    return "BEAT ->";
            case TargetReverb:  return "SIZE ->";
            case TargetFlanger: return "RATE ->";
            case TargetCrush:   return "CRUSH ->";
        }
        return "FILTER";
    }

    juce::String getYLabel() const
    {
        switch (target)
        {
            case TargetFilter:  return "^ RESO";
            case TargetEcho:    return "^ MIX";
            case TargetReverb:  return "^ MIX";
            case TargetFlanger: return "^ DEPTH";
            case TargetCrush:   return "^ MIX";
        }
        return "^ MIX";
    }

    juce::String getLiveReadout() const
    {
        switch (target)
        {
            case TargetFilter:
            {
                const float f = normX * 2.0f - 1.0f;
                if (std::abs(f) < 0.03f) return "FILTER OFF";
                return (f < 0.0f ? "LPF " : "HPF ") + juce::String(juce::roundToInt(std::abs(f) * 100.0f))
                     + "% | R:" + juce::String(juce::roundToInt(normY * 100.0f)) + "%";
            }
            case TargetEcho:
            {
                static const char* divs[] { "1/8", "1/4", "3/8", "1/2", "3/4", "1/1" };
                const int idx = juce::jlimit(0, 5, juce::roundToInt(normX * 5.0f));
                return juce::String("ECHO ") + divs[idx] + " | " + juce::String(juce::roundToInt(normY * 100.0f)) + "%";
            }
            case TargetReverb:
                return "VERB S:" + juce::String(juce::roundToInt((0.1f + normX * 0.86f) * 100.0f))
                     + "% | M:" + juce::String(juce::roundToInt(normY * 100.0f)) + "%";
            case TargetFlanger:
                return "FLG " + juce::String(0.05f + normX * normX * 5.95f, 1)
                     + "Hz | " + juce::String(juce::roundToInt(normY * 100.0f)) + "%";
            case TargetCrush:
                return "CRUSH " + juce::String(juce::roundToInt(normX * 100.0f)) + "%";
        }
        return {};
    }

    juce::AudioProcessorValueTreeState& apvts;
    Target target = TargetFilter;
    bool holdMode = true;
    bool isDragging = false;
    float normX = 0.5f;
    float normY = 0.25f;
};

} // namespace ardesy::ui
