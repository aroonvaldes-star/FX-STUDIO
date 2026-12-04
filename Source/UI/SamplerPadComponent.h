#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/SamplerEngine.h"
#include "ArdesyLookAndFeel.h"
#include <cmath>

namespace ardesy::ui
{

class SamplerPadButton : public juce::Component,
                         public juce::FileDragAndDropTarget
{
public:
    SamplerPadButton(ardesy::dsp::SamplerEngine& eng, int index, juce::String keyBadge, juce::Colour padAccent)
        : engine(eng), padIndex(index), keyText(std::move(keyBadge)), accentColour(padAccent)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void refreshIfChanged()
    {
        const bool p = engine.isPadPlaying(padIndex);
        const float pr = engine.getPadProgress(padIndex);
        const bool lp = engine.isLoopEnabled(padIndex);
        if (p != lastPlaying || lp != lastLoop || std::abs(pr - lastProgress) > 0.015f)
        {
            lastPlaying = p;
            lastLoop = lp;
            lastProgress = pr;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced(2.0f);
        const bool isPlaying = engine.isPadPlaying(padIndex);
        const bool isLoop = engine.isLoopEnabled(padIndex);
        const bool isCustom = engine.isCustomLoaded(padIndex);
        const float prog = engine.getPadProgress(padIndex);
        lastPlaying = isPlaying;
        lastLoop = isLoop;
        lastProgress = prog;

        juce::Colour fill = isPlaying ? accentColour
                          : (isDown ? accentColour.withAlpha(0.70f)
                          : (isDragOver ? Palette::purpleBright.withAlpha(0.45f)
                          : (isHovered ? Palette::panelRaised.brighter(0.06f) : Palette::panelRaised)));

        g.setColour(fill);
        g.fillRoundedRectangle(b, 6.0f);

        // Matte Border
        g.setColour(isPlaying ? accentColour.brighter(0.28f) : (isHovered ? accentColour : Palette::panelBorder));
        g.drawRoundedRectangle(b, 6.0f, isPlaying ? 1.6f : 1.1f);

        // Keycap badge (top-left)
        const auto keyRect = juce::Rectangle<float>(b.getX() + 7.0f, b.getY() + 6.0f, 22.0f, 18.0f);
        g.setColour(isPlaying ? juce::Colour(0x88000000) : juce::Colour(0xFF0E1018));
        g.fillRoundedRectangle(keyRect, 4.0f);
        g.setColour(isPlaying ? juce::Colours::white : accentColour);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(keyText, keyRect, juce::Justification::centred);

        // Loop / Custom badge (top-right)
        if (isLoop)
        {
            const auto loopRect = juce::Rectangle<float>(b.getRight() - 42.0f, b.getY() + 6.0f, 35.0f, 17.0f);
            g.setColour(isPlaying ? juce::Colour(0x99000000) : Palette::purple.withAlpha(0.85f));
            g.fillRoundedRectangle(loopRect, 4.0f);
            g.setColour(juce::Colours::white);
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.drawText("LOOP", loopRect, juce::Justification::centred);
        }
        else if (isCustom)
        {
            const auto wavRect = juce::Rectangle<float>(b.getRight() - 40.0f, b.getY() + 6.0f, 33.0f, 17.0f);
            g.setColour(Palette::mintGreen.withAlpha(0.25f));
            g.fillRoundedRectangle(wavRect, 4.0f);
            g.setColour(Palette::mintGreen);
            g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
            g.drawText("USER", wavRect, juce::Justification::centred);
        }

        // Pad Name
        const bool brightTextBg = isPlaying && (accentColour == Palette::yellow || accentColour == Palette::cyan || accentColour == Palette::mintGreen);
        g.setColour(brightTextBg ? juce::Colour(0xFF0B0D12) : (isPlaying ? juce::Colours::white : Palette::textMain));
        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.drawText(engine.getPadName(padIndex), b.reduced(8.0f, 18.0f), juce::Justification::centred);

        // Subtle helper hint when idle
        if (!isPlaying && b.getHeight() >= 72.0f)
        {
            g.setColour(Palette::textMuted.withAlpha(0.65f));
            g.setFont(juce::FontOptions(9.5f));
            g.drawText(padIndex == 7 && !isCustom ? "GRABA LOOP EN VIVO" : "CLIC DER: CARGAR WAV",
                       b.withTrimmedTop(b.getHeight() - 22.0f).reduced(6.0f, 0.0f),
                       juce::Justification::centred);
        }

        // Playhead progress bar at bottom
        if (isPlaying && prog > 0.0f)
        {
            const float barW = (b.getWidth() - 14.0f) * prog;
            g.setColour(juce::Colour(0xAA0B0D12));
            g.fillRoundedRectangle(b.getX() + 7.0f, b.getBottom() - 9.0f, b.getWidth() - 14.0f, 4.5f, 2.0f);
            g.setColour(juce::Colours::white);
            g.fillRoundedRectangle(b.getX() + 7.0f, b.getBottom() - 9.0f, barW, 4.5f, 2.0f);
        }
    }

    void mouseEnter(const juce::MouseEvent&) override { isHovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { isHovered = false; repaint(); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown())
        {
            showContextMenu();
            return;
        }
        isDown = true;
        engine.triggerPad(padIndex);
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        isDown = false;
        repaint();
    }

    bool isInterestedInFileDrag(const juce::StringArray& files) override
    {
        for (const auto& f : files)
        {
            const auto ext = juce::File(f).getFileExtension().toLowerCase();
            if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".ogg" || ext == ".mp3")
                return true;
        }
        return false;
    }

    void fileDragEnter(const juce::StringArray&, int, int) override { isDragOver = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { isDragOver = false; repaint(); }

    void filesDropped(const juce::StringArray& files, int, int) override
    {
        isDragOver = false;
        if (!files.isEmpty())
            engine.loadAudioFile(padIndex, juce::File(files[0]));
        repaint();
    }

private:
    void showContextMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(1, "Cargar WAV / MP3 / FLAC...");
        menu.addItem(2, engine.isLoopEnabled(padIndex) ? "Desactivar Loop" : "Activar Loop");
        menu.addItem(3, "Detener Pad");
        if (engine.isCustomLoaded(padIndex))
        {
            menu.addSeparator();
            menu.addItem(4, "Restaurar sonido integrado");
        }

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
            [this](int result)
            {
                if (result == 1)
                {
                    fileChooser = std::make_unique<juce::FileChooser>(
                        "Cargar Sample para Pad " + juce::String(padIndex + 1),
                        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
                        "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
                    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                        [this](const juce::FileChooser& fc)
                        {
                            const auto f = fc.getResult();
                            if (f.existsAsFile())
                            {
                                engine.loadAudioFile(padIndex, f);
                                repaint();
                            }
                        });
                }
                else if (result == 2)
                {
                    engine.setLoopEnabled(padIndex, !engine.isLoopEnabled(padIndex));
                    repaint();
                }
                else if (result == 3)
                {
                    engine.stopPad(padIndex);
                    repaint();
                }
                else if (result == 4)
                {
                    engine.restoreDefaultPad(padIndex);
                    repaint();
                }
            });
    }

    ardesy::dsp::SamplerEngine& engine;
    int padIndex = 0;
    juce::String keyText;
    juce::Colour accentColour;
    bool isHovered = false;
    bool isDown = false;
    bool isDragOver = false;
    bool lastPlaying = false;
    bool lastLoop = false;
    float lastProgress = 0.0f;
    std::unique_ptr<juce::FileChooser> fileChooser;
};

} // namespace ardesy::ui
