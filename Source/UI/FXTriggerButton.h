#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "ArdesyLookAndFeel.h"

namespace ardesy::ui
{

// Matte tactile DJ FX Trigger Button supporting Momentary (HOLD) and Toggle (LATCH) modes.
class FXTriggerButton : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    FXTriggerButton(juce::AudioProcessorValueTreeState& state,
                    juce::String parameterId,
                    juce::String labelText,
                    juce::Colour accentCol,
                    juce::String keyHint = "")
        : apvts(state),
          paramId(std::move(parameterId)),
          title(std::move(labelText)),
          accent(accentCol),
          shortcut(std::move(keyHint))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setMomentaryMode(bool momentary) { momentaryMode = momentary; }
    void setShowShortcut(bool show)
    {
        if (showShortcut != show)
        {
            showShortcut = show;
            repaint();
        }
    }

    bool isActive() const
    {
        if (auto* v = apvts.getRawParameterValue(paramId))
            return v->load() > 0.5f;
        return false;
    }

    void refreshFromParam()
    {
        const bool nowOn = isActive();
        if (nowOn != lastPaintedOn)
        {
            lastPaintedOn = nowOn;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced(1.0f);
        const bool on = isActive();
        lastPaintedOn = on;

        juce::Colour bg = on ? accent
                             : (isHovered ? Palette::panelRaised.brighter(0.06f) : Palette::panelRaised);
        if (isPressed)
            bg = bg.brighter(0.10f);

        g.setColour(bg);
        g.fillRoundedRectangle(b, 4.5f);

        g.setColour(on ? accent.brighter(0.28f) : Palette::panelBorder);
        g.drawRoundedRectangle(b, 4.5f, on ? 1.3f : 1.0f);

        // Matte LED pip
        const float ledR = 3.2f;
        const float ledX = b.getX() + 8.5f;
        const float ledY = b.getCentreY();
        g.setColour(on ? juce::Colour(0xFF141619) : accent.withAlpha(0.55f));
        g.fillEllipse(ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

        const bool darkText = on && (accent.getPerceivedBrightness() > 0.50f);
        g.setColour(darkText ? juce::Colour(0xFF111317) : (on ? juce::Colour(0xFFF5F7FA) : juce::Colour(0xFFEAEDF4)));
        const float fontSize = b.getHeight() >= 28.0f ? 11.0f : 9.8f;
        g.setFont(juce::FontOptions(fontSize, juce::Font::bold));

        auto textRect = b.withTrimmedLeft(15.0f).withTrimmedRight(showShortcut && shortcut.isNotEmpty() ? 19.0f : 5.0f);
        g.drawText(title, textRect, juce::Justification::centred);

        if (showShortcut && shortcut.isNotEmpty())
        {
            const auto keyR = juce::Rectangle<float>(b.getRight() - 18.0f, b.getCentreY() - 7.5f, 15.0f, 15.0f);
            g.setColour(on ? juce::Colour(0x33000000) : Palette::bgDark);
            g.fillRoundedRectangle(keyR, 3.0f);
            g.setColour(on ? (darkText ? juce::Colour(0xFF141619) : juce::Colour(0xFFF5F7FA)) : Palette::textMuted);
            g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
            g.drawText(shortcut, keyR, juce::Justification::centred);
        }
    }

    void mouseEnter(const juce::MouseEvent&) override { isHovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { isHovered = false; repaint(); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        isPressed = true;
        const bool useMomentary = momentaryMode || e.mods.isRightButtonDown();
        activeMomentaryPress = useMomentary;

        if (auto* p = apvts.getParameter(paramId))
        {
            if (useMomentary)
                p->setValueNotifyingHost(1.0f);
            else
                p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        isPressed = false;
        if (activeMomentaryPress)
        {
            activeMomentaryPress = false;
            if (auto* p = apvts.getParameter(paramId))
                p->setValueNotifyingHost(0.0f);
        }
        repaint();
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String paramId;
    juce::String title;
    juce::Colour accent;
    juce::String shortcut;
    bool momentaryMode = false;
    bool showShortcut = false;
    bool isHovered = false;
    bool isPressed = false;
    bool activeMomentaryPress = false;
    bool lastPaintedOn = false;
};

// Matte segmented choice pill bar (supports 1-row or 2-row compact layout inside narrow columns!)
class ChoicePillBar : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    ChoicePillBar(juce::AudioProcessorValueTreeState& state,
                  juce::String parameterId,
                  juce::StringArray labels,
                  juce::Colour accentCol,
                  int numRows = 1)
        : apvts(state), paramId(std::move(parameterId)), items(std::move(labels)), accent(accentCol), rows(std::max(1, numRows))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    int getSelectedIndex() const
    {
        if (auto* v = apvts.getRawParameterValue(paramId))
            return juce::jlimit(0, std::max(0, items.size() - 1), juce::roundToInt(v->load()));
        return 0;
    }

    void refreshFromParam()
    {
        const int idx = getSelectedIndex();
        if (idx != lastPaintedIdx)
        {
            lastPaintedIdx = idx;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced(1.0f);
        const int n = items.size();
        if (n <= 0) return;

        g.setColour(Palette::bgDark);
        g.fillRoundedRectangle(b, 4.5f);
        g.setColour(Palette::panelBorder);
        g.drawRoundedRectangle(b, 4.5f, 1.0f);

        const int sel = getSelectedIndex();
        lastPaintedIdx = sel;

        const int cols = (n + rows - 1) / rows;
        const float cellW = b.getWidth() / static_cast<float>(cols);
        const float cellH = b.getHeight() / static_cast<float>(rows);

        for (int i = 0; i < n; ++i)
        {
            const int r = i / cols;
            const int c = i % cols;
            const auto cell = juce::Rectangle<float>(
                b.getX() + static_cast<float>(c) * cellW,
                b.getY() + static_cast<float>(r) * cellH,
                cellW, cellH).reduced(1.2f);
            const bool isSel = (i == sel);
            if (isSel)
            {
                g.setColour(accent);
                g.fillRoundedRectangle(cell, 3.5f);
            }
            const bool darkText = isSel && (accent.getPerceivedBrightness() > 0.50f);
            g.setColour(isSel ? (darkText ? juce::Colour(0xFF111317) : juce::Colour(0xFFF5F7FA)) : juce::Colour(0xFFB3B9C6));
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.drawText(items[i], cell, juce::Justification::centred);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int n = items.size();
        if (n <= 1) return;
        const auto b = getLocalBounds().toFloat().reduced(1.0f);
        const int cols = (n + rows - 1) / rows;
        const int c = juce::jlimit(0, cols - 1, static_cast<int>((e.position.x - b.getX()) / (b.getWidth() / static_cast<float>(cols))));
        const int r = juce::jlimit(0, rows - 1, static_cast<int>((e.position.y - b.getY()) / (b.getHeight() / static_cast<float>(rows))));
        const int idx = juce::jlimit(0, n - 1, r * cols + c);
        if (auto* p = apvts.getParameter(paramId))
            p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(idx)));
        repaint();
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String paramId;
    juce::StringArray items;
    juce::Colour accent;
    int rows = 1;
    int lastPaintedIdx = -1;
};

} // namespace ardesy::ui
