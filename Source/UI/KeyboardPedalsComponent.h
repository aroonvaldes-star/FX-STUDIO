#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/SynthPianoEngine.h"
#include "ArdesyLookAndFeel.h"
#include <array>

namespace ardesy::ui
{

class InteractivePianoKeyboard : public juce::Component
{
public:
    explicit InteractivePianoKeyboard(ardesy::dsp::SynthPianoEngine& synthRef)
        : synth(synthRef)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setBaseOctave(int octave)
    {
        baseMidiNote = juce::jlimit(24, 72, octave * 12);
        repaint();
    }

    int getBaseMidiNote() const { return baseMidiNote; }

    void refreshIfChanged()
    {
        uint32_t mask = 0;
        for (int i = 0; i < 25; ++i)
        {
            if (synth.isNoteActive(baseMidiNote + i))
                mask |= (1u << static_cast<unsigned>(i));
        }
        if (mask != lastActiveMask)
        {
            lastActiveMask = mask;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(juce::Colour(0xFF080A0F));
        g.fillRoundedRectangle(area, 6.0f);

        const float keyW = area.getWidth() / static_cast<float>(kNumWhiteKeys);
        const float whiteH = area.getHeight();
        const float blackW = keyW * 0.62f;
        const float blackH = whiteH * 0.58f;

        // 1. White Keys
        for (int i = 0; i < kNumWhiteKeys; ++i)
        {
            const int note = baseMidiNote + kWhiteOffsets[static_cast<size_t>(i)];
            const bool active = synth.isNoteActive(note);
            const juce::Rectangle<float> r(area.getX() + static_cast<float>(i) * keyW + 1.0f,
                                           area.getY() + 1.0f, keyW - 2.0f, whiteH - 2.0f);

            if (active)
            {
                g.setColour(Palette::yellowGlow);
            }
            else
            {
                juce::ColourGradient kg(juce::Colour(0xFFF3F5FA), r.getX(), r.getY(),
                                        juce::Colour(0xFFD8DCE8), r.getX(), r.getBottom(), false);
                g.setGradientFill(kg);
            }
            g.fillRoundedRectangle(r, 4.0f);
            g.setColour(active ? Palette::purple : juce::Colour(0xFF282D3E));
            g.drawRoundedRectangle(r, 4.0f, active ? 2.0f : 1.0f);

            if (i % 7 == 0)
            {
                const int octNum = (note / 12) - 1;
                g.setColour(active ? juce::Colour(0xFF0B0D12) : juce::Colour(0xFF565C73));
                g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
                g.drawText("C" + juce::String(octNum), r.withTrimmedTop(whiteH - 20.0f), juce::Justification::centred);
            }
        }

        // 2. Black Keys
        for (int i = 0; i < kNumWhiteKeys - 1; ++i)
        {
            const int semi = kWhiteOffsets[static_cast<size_t>(i)] % 12;
            if (semi == 4 || semi == 11)
                continue;

            const int note = baseMidiNote + kWhiteOffsets[static_cast<size_t>(i)] + 1;
            const bool active = synth.isNoteActive(note);
            const float bx = area.getX() + static_cast<float>(i + 1) * keyW - blackW * 0.5f;
            const juce::Rectangle<float> r(bx, area.getY() + 1.0f, blackW, blackH);

            g.setColour(active ? Palette::purpleBright : juce::Colour(0xFF151822));
            g.fillRoundedRectangle(r, 3.5f);
            g.setColour(active ? Palette::yellow : juce::Colour(0xFF393F54));
            g.drawRoundedRectangle(r, 3.5f, 1.2f);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const int note = hitTestNote(e.position);
        if (note >= 0)
        {
            mouseHeldNote = note;
            const float vel = juce::jlimit(0.45f, 1.0f, e.position.y / std::max(1.0f, static_cast<float>(getHeight())));
            synth.noteOn(note, vel);
            repaint();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        const int note = hitTestNote(e.position);
        if (note != mouseHeldNote)
        {
            if (mouseHeldNote >= 0)
                synth.noteOff(mouseHeldNote);
            mouseHeldNote = note;
            if (mouseHeldNote >= 0)
            {
                const float vel = juce::jlimit(0.45f, 1.0f, e.position.y / std::max(1.0f, static_cast<float>(getHeight())));
                synth.noteOn(mouseHeldNote, vel);
            }
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (mouseHeldNote >= 0)
        {
            synth.noteOff(mouseHeldNote);
            mouseHeldNote = -1;
            repaint();
        }
    }

private:
    static constexpr int kNumWhiteKeys = 15;
    static constexpr std::array<int, kNumWhiteKeys> kWhiteOffsets {
        0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24
    };

    int hitTestNote(juce::Point<float> pt) const
    {
        const auto area = getLocalBounds().toFloat().reduced(2.0f);
        if (!area.contains(pt))
            return -1;

        const float keyW = area.getWidth() / static_cast<float>(kNumWhiteKeys);
        const float blackW = keyW * 0.62f;
        const float blackH = area.getHeight() * 0.58f;

        for (int i = 0; i < kNumWhiteKeys - 1; ++i)
        {
            const int semi = kWhiteOffsets[static_cast<size_t>(i)] % 12;
            if (semi == 4 || semi == 11)
                continue;
            const float bx = area.getX() + static_cast<float>(i + 1) * keyW - blackW * 0.5f;
            const juce::Rectangle<float> r(bx, area.getY() + 1.0f, blackW, blackH);
            if (r.contains(pt))
                return baseMidiNote + kWhiteOffsets[static_cast<size_t>(i)] + 1;
        }

        const int whiteIdx = juce::jlimit(0, kNumWhiteKeys - 1,
            static_cast<int>((pt.x - area.getX()) / keyW));
        return baseMidiNote + kWhiteOffsets[static_cast<size_t>(whiteIdx)];
    }

    ardesy::dsp::SynthPianoEngine& synth;
    int baseMidiNote = 48;
    int mouseHeldNote = -1;
    uint32_t lastActiveMask = 0;
};

class StompPedalButton : public juce::TextButton
{
public:
    StompPedalButton(const juce::String& title, juce::Colour ledCol)
        : juce::TextButton(title), ledColour(ledCol)
    {
        setClickingTogglesState(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto b = getLocalBounds().toFloat().reduced(2.0f);
        const bool on = getToggleState();

        juce::Colour body = on ? juce::Colour(0xFF222738) : juce::Colour(0xFF161923);
        if (down) body = body.brighter(0.12f);
        else if (highlighted) body = body.brighter(0.06f);

        g.setColour(body);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(on ? ledColour : Palette::panelBorder);
        g.drawRoundedRectangle(b, 8.0f, on ? 1.8f : 1.1f);

        const float ledR = 4.2f;
        const float cx = b.getCentreX();
        const float ledY = b.getY() + 12.0f;
        if (on)
        {
            g.setColour(ledColour.withAlpha(0.35f));
            g.fillEllipse(cx - ledR * 2.2f, ledY - ledR * 2.2f, ledR * 4.4f, ledR * 4.4f);
        }
        g.setColour(on ? ledColour : ledColour.withAlpha(0.22f));
        g.fillEllipse(cx - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

        g.setColour(on ? juce::Colours::white : Palette::textMuted);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(getButtonText(), b.withTrimmedTop(20.0f).withTrimmedBottom(26.0f), juce::Justification::centred);

        const float swR = 9.0f;
        const float swY = b.getBottom() - 15.0f;
        g.setColour(juce::Colour(0xFF4F566D));
        g.fillEllipse(cx - swR, swY - swR, swR * 2.0f, swR * 2.0f);
        g.setColour(on ? ledColour.withAlpha(0.85f) : juce::Colour(0xFF9EA5BC));
        g.fillEllipse(cx - swR * 0.58f, swY - swR * 0.58f, swR * 1.16f, swR * 1.16f);
    }

private:
    juce::Colour ledColour;
};

} // namespace ardesy::ui
