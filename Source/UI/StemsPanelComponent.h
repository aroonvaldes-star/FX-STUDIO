#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "ArdesyLookAndFeel.h"
#include "VUMeterComponent.h"
#include "../DSP/LiveStemsEngine.h"
#include "../DSP/StemDeckEngine.h"
#include <array>
#include <functional>
#include <memory>

namespace ardesy::ui
{

class StemsPanelComponent : public juce::Component
{
public:
    StemsPanelComponent(juce::AudioProcessorValueTreeState& apvtsRef,
                        ardesy::dsp::LiveStemsEngine& liveEngineRef,
                        ardesy::dsp::StemDeckEngine& deckEngineRef)
        : apvts(apvtsRef), liveEngine(liveEngineRef), deckEngine(deckEngineRef)
    {
        // --- Top Mode Switcher ---
        auto setupModeBtn = [&](juce::TextButton& b, int mode)
        {
            b.onClick = [this, mode] { setViewMode(mode); };
            addAndMakeVisible(b);
        };
        setupModeBtn(modeLiveBtn, 0);
        setupModeBtn(modeDeckBtn, 1);

        // --- Live Stems Quick DJ Macros ---
        auto setupMacro = [&](juce::TextButton& b, juce::Colour col, std::function<void()> fn)
        {
            b.setColour(juce::TextButton::buttonColourId, Palette::panelRaised);
            b.setColour(juce::TextButton::textColourOffId, Palette::textMain);
            b.onClick = std::move(fn);
            liveMacroContainer.addAndMakeVisible(b);
            juce::ignoreUnused(col);
        };

        addAndMakeVisible(liveMacroContainer);
        setupMacro(macroFullBtn, Palette::mintGreen, [this] { applyLivePreset(1, 1, 1, 1, false, false, false, false); });
        setupMacro(macroAcapellaBtn, Palette::purpleBright, [this] { applyLivePreset(1, 1, 1, 1, true, false, false, false); });
        setupMacro(macroInstBtn, Palette::cyan, [this] { applyLivePreset(0, 1, 1, 1, false, false, false, false); });
        setupMacro(macroDrumsBtn, Palette::yellow, [this] { applyLivePreset(1, 1, 1, 1, false, true, false, false); });
        setupMacro(macroBassBtn, Palette::dangerRed, [this] { applyLivePreset(1, 1, 1, 1, false, false, true, false); });
        setupMacro(macroNoDrumsBtn, Palette::textMuted, [this] { applyLivePreset(1, 0, 1, 1, false, false, false, false); });

        // --- Studio 6-Stem Action Buttons ---
        addAndMakeVisible(deckActionContainer);
        separateSongBtn.setColour(juce::TextButton::buttonColourId, Palette::purpleBright);
        separateSongBtn.setTooltip("Elige una cancion MP3/WAV/FLAC y separala en 6 instrumentos con IA local (Demucs).");
        separateSongBtn.onClick = [this] { launchSeparateSongDialog(); };
        deckActionContainer.addAndMakeVisible(separateSongBtn);

        loadFolderBtn.setColour(juce::TextButton::buttonColourId, Palette::cyan);
        loadFolderBtn.setTooltip("Carga una carpeta con pistas separadas (vocals, drums, bass, guitar, piano, other).");
        loadFolderBtn.onClick = [this] { launchLoadFolderDialog(); };
        deckActionContainer.addAndMakeVisible(loadFolderBtn);

        openAudacityBtn.setColour(juce::TextButton::buttonColourId, Palette::yellow);
        openAudacityBtn.setTooltip("Abre las 6 pistas separadas directamente en Audacity para editar.");
        openAudacityBtn.onClick = [this] { deckEngine.openLoadedInAudacity(); };
        deckActionContainer.addAndMakeVisible(openAudacityBtn);

        // =====================================================================
        // VIEW 0: LIVE STEMS (VDJ / TIEMPO REAL - 5 VERTICAL COLUMNS)
        // =====================================================================
        addAndMakeVisible(liveView);

        const std::array<const char*, 4> liveNames   {{ "VOCALS", "DRUMS", "BASS", "INST / MELODY" }};
        const std::array<const char*, 4> gainIds     {{ "stemVoxGain", "stemDrumGain", "stemBassGain", "stemInstGain" }};
        const std::array<const char*, 4> muteIds     {{ "stemVoxMute", "stemDrumMute", "stemBassMute", "stemInstMute" }};
        const std::array<const char*, 4> soloIds     {{ "stemVoxSolo", "stemDrumSolo", "stemBassSolo", "stemInstSolo" }};
        const std::array<juce::Colour, 4> liveColors {{
            Palette::purpleBright, Palette::yellow, Palette::dangerRed, Palette::cyan
        }};

        for (size_t i = 0; i < 4; ++i)
        {
            auto& col = liveCols[i];
            col.title = liveNames[i];
            col.accent = liveColors[i];

            col.soloBtn.setButtonText("SOLO");
            col.soloBtn.setClickingTogglesState(true);
            col.soloBtn.setColour(juce::TextButton::buttonOnColourId, Palette::yellow);
            liveView.addAndMakeVisible(col.soloBtn);
            col.soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, soloIds[i], col.soloBtn);

            col.muteBtn.setButtonText("MUTE");
            col.muteBtn.setClickingTogglesState(true);
            col.muteBtn.setColour(juce::TextButton::buttonOnColourId, Palette::dangerRed);
            liveView.addAndMakeVisible(col.muteBtn);
            col.muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, muteIds[i], col.muteBtn);

            col.gainKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            col.gainKnob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
            col.gainKnob.setColour(juce::Slider::rotarySliderFillColourId, liveColors[i]);
            col.gainKnob.setMouseDragSensitivity(130);
            col.gainKnob.setDoubleClickReturnValue(true, 1.0);
            liveView.addAndMakeVisible(col.gainKnob);
            col.gainAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, gainIds[i], col.gainKnob);

            col.gainLabel.setText("NIVEL", juce::dontSendNotification);
            col.gainLabel.setJustificationType(juce::Justification::centred);
            col.gainLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            col.gainLabel.setColour(juce::Label::textColourId, Palette::textMuted);
            liveView.addAndMakeVisible(col.gainLabel);

            liveView.addAndMakeVisible(col.meter);
        }

        // Control Column (Focus + Reset + Guide)
        focusLabel.setText("SEPARACION", juce::dontSendNotification);
        focusLabel.setJustificationType(juce::Justification::centred);
        focusLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        focusLabel.setColour(juce::Label::textColourId, Palette::textMuted);
        liveView.addAndMakeVisible(focusLabel);

        focusKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        focusKnob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
        focusKnob.setColour(juce::Slider::rotarySliderFillColourId, Palette::mintGreen);
        focusKnob.setMouseDragSensitivity(130);
        focusKnob.setDoubleClickReturnValue(true, 0.72);
        liveView.addAndMakeVisible(focusKnob);
        focusAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "stemFocus", focusKnob);

        liveResetBtn.setColour(juce::TextButton::buttonColourId, Palette::panelRaised);
        liveResetBtn.onClick = [this] { applyLivePreset(1, 1, 1, 1, false, false, false, false); };
        liveView.addAndMakeVisible(liveResetBtn);

        liveInfoLabel.setText(
            "Separa en tiempo real el audio de Virtual DJ o Audacity.\n\n"
            "Usa SOLO para Acapella / Drums o MUTE para Instrumental.\n\n"
            "Al 100% pasa limpio (0 latencia).",
            juce::dontSendNotification);
        liveInfoLabel.setJustificationType(juce::Justification::topLeft);
        liveInfoLabel.setFont(juce::FontOptions(10.5f));
        liveInfoLabel.setColour(juce::Label::textColourId, Palette::textMuted);
        liveView.addAndMakeVisible(liveInfoLabel);

        // =====================================================================
        // VIEW 1: 6-STEMS STUDIO DECK (IA DEMUCS - 6 VERTICAL COLUMNS)
        // =====================================================================
        addAndMakeVisible(deckView);

        playBtn.setColour(juce::TextButton::buttonOnColourId, Palette::mintGreen);
        playBtn.onClick = [this]
        {
            deckEngine.setPlaying(!deckEngine.isPlaying());
            refreshFromEngines();
        };
        deckView.addAndMakeVisible(playBtn);

        stopBtn.setColour(juce::TextButton::buttonColourId, Palette::dangerRed);
        stopBtn.onClick = [this]
        {
            deckEngine.stopAndRewind();
            refreshFromEngines();
        };
        deckView.addAndMakeVisible(stopBtn);

        loopBtn.setClickingTogglesState(true);
        loopBtn.setToggleState(true, juce::dontSendNotification);
        loopBtn.setColour(juce::TextButton::buttonOnColourId, Palette::cyan);
        loopBtn.onClick = [this] { deckEngine.setLooping(loopBtn.getToggleState()); };
        deckView.addAndMakeVisible(loopBtn);

        deckResetBtn.setColour(juce::TextButton::buttonColourId, Palette::panelRaised);
        deckResetBtn.onClick = [this]
        {
            deckEngine.resetMixer();
            for (size_t i = 0; i < 6; ++i)
            {
                deckCols[i].fader.setValue(1.0, juce::dontSendNotification);
                deckCols[i].soloBtn.setToggleState(false, juce::dontSendNotification);
                deckCols[i].muteBtn.setToggleState(false, juce::dontSendNotification);
            }
        };
        deckView.addAndMakeVisible(deckResetBtn);

        seekBar.onSeek = [this](double norm) { deckEngine.setNormalizedPosition(norm); };
        deckView.addAndMakeVisible(seekBar);

        deckStatusLabel.setJustificationType(juce::Justification::centredLeft);
        deckStatusLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        deckStatusLabel.setColour(juce::Label::textColourId, Palette::textMain);
        deckStatusLabel.setColour(juce::Label::backgroundColourId, Palette::bgDark);
        deckView.addAndMakeVisible(deckStatusLabel);

        const auto& deckLabels = ardesy::dsp::StemDeckEngine::getStemLabels();
        const std::array<juce::Colour, 6> deckColors {{
            Palette::purpleBright,
            Palette::yellow,
            Palette::dangerRed,
            Palette::cyan,
            Palette::mintGreen,
            Palette::textMuted
        }};

        for (size_t i = 0; i < 6; ++i)
        {
            auto& col = deckCols[i];
            col.title = deckLabels[i];
            col.accent = deckColors[i];

            col.soloBtn.setButtonText("SOLO");
            col.soloBtn.setClickingTogglesState(true);
            col.soloBtn.setColour(juce::TextButton::buttonOnColourId, Palette::yellow);
            col.soloBtn.onClick = [this, i] { deckEngine.setStemSolo(static_cast<int>(i), deckCols[i].soloBtn.getToggleState()); };
            deckView.addAndMakeVisible(col.soloBtn);

            col.muteBtn.setButtonText("MUTE");
            col.muteBtn.setClickingTogglesState(true);
            col.muteBtn.setColour(juce::TextButton::buttonOnColourId, Palette::dangerRed);
            col.muteBtn.onClick = [this, i] { deckEngine.setStemMute(static_cast<int>(i), deckCols[i].muteBtn.getToggleState()); };
            deckView.addAndMakeVisible(col.muteBtn);

            col.fader.setSliderStyle(juce::Slider::LinearVertical);
            col.fader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 58, 17);
            col.fader.textFromValueFunction = [](double v)
            {
                return juce::String(juce::roundToInt(v * 100.0)) + "%";
            };
            col.fader.valueFromTextFunction = [](const juce::String& t)
            {
                return juce::jlimit(0.0, 1.5, t.removeCharacters("%").getDoubleValue() / 100.0);
            };
            col.fader.setRange(0.0, 1.5, 0.01);
            col.fader.setValue(1.0, juce::dontSendNotification);
            col.fader.updateText();
            col.fader.setDoubleClickReturnValue(true, 1.0);
            col.fader.setColour(juce::Slider::trackColourId, deckColors[i]);
            col.fader.onValueChange = [this, i]
            {
                deckEngine.setStemGain(static_cast<int>(i), static_cast<float>(deckCols[i].fader.getValue()));
            };
            deckView.addAndMakeVisible(col.fader);

            deckView.addAndMakeVisible(col.meter);
        }

        setViewMode(0);
        refreshFromEngines();
    }

    void setViewMode(int mode)
    {
        viewMode = juce::jlimit(0, 1, mode);
        liveView.setVisible(viewMode == 0);
        liveMacroContainer.setVisible(viewMode == 0);
        deckView.setVisible(viewMode == 1);
        deckActionContainer.setVisible(viewMode == 1);

        modeLiveBtn.setColour(juce::TextButton::buttonColourId,
            viewMode == 0 ? Palette::cyan : Palette::panelRaised);
        modeDeckBtn.setColour(juce::TextButton::buttonColourId,
            viewMode == 1 ? Palette::purpleBright : Palette::panelRaised);

        repaint();
    }

    int getViewMode() const { return viewMode; }

    void refreshFromEngines()
    {
        for (size_t i = 0; i < 4; ++i)
            liveCols[i].meter.setLevels(liveEngine.getStemLevel(static_cast<int>(i)), 0.0f);

        for (size_t i = 0; i < 6; ++i)
            deckCols[i].meter.setLevels(deckEngine.getStemLevel(static_cast<int>(i)), 0.0f);

        const bool playingNow = deckEngine.isPlaying();
        playBtn.setButtonText(playingNow ? "PAUSE" : "PLAY");
        playBtn.setColour(juce::TextButton::buttonColourId,
            playingNow ? Palette::mintGreen : Palette::panelRaised);

        const bool isBusy = deckEngine.isBusy();
        separateSongBtn.setEnabled(!isBusy);
        loadFolderBtn.setEnabled(!isBusy);
        openAudacityBtn.setEnabled(deckEngine.hasLoadedStems());

        seekBar.setProgress(deckEngine.getNormalizedPosition(),
                            deckEngine.getLoadedTrackName(),
                            formatTime(deckEngine.getCurrentSeconds()) + " / " + formatTime(deckEngine.getLengthSeconds()));

        deckStatusLabel.setText("  " + deckEngine.getStatusText(), juce::dontSendNotification);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        b.removeFromTop(36); // Top mode/action bar

        auto drawColumnCard = [&](juce::Rectangle<int> area, const juce::String& title, juce::Colour accent, bool present = true)
        {
            g.setColour(Palette::panelBg);
            g.fillRoundedRectangle(area.toFloat(), 6.0f);
            g.setColour(Palette::panelBorder);
            g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 6.0f, 1.0f);

            auto hdr = area.removeFromTop(24);
            g.setColour(Palette::panelHeader);
            g.fillRoundedRectangle(hdr.toFloat(), 6.0f);
            g.fillRect(hdr.removeFromBottom(6));

            g.setColour(present ? accent : Palette::textMuted);
            g.fillRoundedRectangle(static_cast<float>(area.getX() + 8), static_cast<float>(area.getY() - 18), 3.0f, 12.0f, 1.5f);

            g.setColour(present ? Palette::textMain : Palette::textMuted);
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            g.drawText(title, area.getX() + 16, area.getY() - 24, area.getWidth() - 20, 24, juce::Justification::centredLeft, true);
        };

        if (viewMode == 0)
        {
            const int gap = 6;
            const int colW = (b.getWidth() - gap * 4) / 5;
            for (int i = 0; i < 4; ++i)
            {
                auto colArea = juce::Rectangle<int>(b.getX() + i * (colW + gap), b.getY(), colW, b.getHeight());
                drawColumnCard(colArea, liveCols[static_cast<size_t>(i)].title, liveCols[static_cast<size_t>(i)].accent);
            }
            auto ctrlArea = juce::Rectangle<int>(b.getX() + 4 * (colW + gap), b.getY(),
                                                 b.getRight() - (b.getX() + 4 * (colW + gap)), b.getHeight());
            drawColumnCard(ctrlArea, "ISOLATOR", Palette::mintGreen);
        }
        else
        {
            auto transportCard = b.removeFromTop(64);
            g.setColour(Palette::panelBg);
            g.fillRoundedRectangle(transportCard.toFloat(), 6.0f);
            g.setColour(Palette::panelBorder);
            g.drawRoundedRectangle(transportCard.toFloat().reduced(0.5f), 6.0f, 1.0f);

            b.removeFromTop(6);
            const int gap = 6;
            const int colW = (b.getWidth() - gap * 5) / 6;
            for (int i = 0; i < 6; ++i)
            {
                const int x = b.getX() + i * (colW + gap);
                const int w = (i == 5) ? (b.getRight() - x) : colW;
                const bool present = !deckEngine.hasLoadedStems() || deckEngine.isStemPresent(i);
                drawColumnCard({ x, b.getY(), w, b.getHeight() },
                               deckCols[static_cast<size_t>(i)].title,
                               deckCols[static_cast<size_t>(i)].accent,
                               present);
            }
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto topBar = area.removeFromTop(30);
        area.removeFromTop(6);

        modeLiveBtn.setBounds(topBar.removeFromLeft(152));
        topBar.removeFromLeft(6);
        modeDeckBtn.setBounds(topBar.removeFromLeft(166));
        topBar.removeFromLeft(10);

        // Live macros bar
        liveMacroContainer.setBounds(topBar);
        {
            auto mb = liveMacroContainer.getLocalBounds();
            const int bw = std::max(54, (mb.getWidth() - 5 * 4) / 6);
            std::array<juce::TextButton*, 6> btns {{
                &macroFullBtn, &macroAcapellaBtn, &macroInstBtn, &macroDrumsBtn, &macroBassBtn, &macroNoDrumsBtn
            }};
            for (size_t i = 0; i < btns.size(); ++i)
            {
                const int x = static_cast<int>(i) * (bw + 4);
                const int w = (i == 5) ? (mb.getWidth() - x) : bw;
                btns[i]->setBounds(x, 0, w, mb.getHeight());
            }
        }

        // Studio 6-Stem actions bar
        deckActionContainer.setBounds(topBar);
        {
            auto db = deckActionContainer.getLocalBounds();
            const int w = (db.getWidth() - 8) / 3;
            separateSongBtn.setBounds(db.removeFromLeft(w));
            db.removeFromLeft(4);
            loadFolderBtn.setBounds(db.removeFromLeft(w));
            db.removeFromLeft(4);
            openAudacityBtn.setBounds(db);
        }

        // View 0: Live Stems (5 vertical columns)
        liveView.setBounds(area);
        {
            auto b = liveView.getLocalBounds();
            const int gap = 6;
            const int colW = (b.getWidth() - gap * 4) / 5;

            for (int i = 0; i < 4; ++i)
            {
                auto colArea = juce::Rectangle<int>(b.getX() + i * (colW + gap), b.getY(), colW, b.getHeight());
                auto inner = colArea.reduced(10, 8);
                inner.removeFromTop(24); // header

                auto& col = liveCols[static_cast<size_t>(i)];
                auto btnRow = inner.removeFromTop(28);
                col.soloBtn.setBounds(btnRow.removeFromLeft((btnRow.getWidth() - 5) / 2));
                btnRow.removeFromLeft(5);
                col.muteBtn.setBounds(btnRow);

                inner.removeFromTop(10);
                col.gainLabel.setBounds(inner.removeFromTop(14));
                auto knobArea = inner.removeFromTop(std::min(132, inner.getHeight() / 2));
                col.gainKnob.setBounds(knobArea);

                inner.removeFromTop(10);
                const int meterW = 24;
                col.meter.setBounds(inner.withSizeKeepingCentre(meterW, std::max(40, inner.getHeight() - 4)));
            }

            // Column 4: Control
            auto ctrlArea = juce::Rectangle<int>(b.getX() + 4 * (colW + gap), b.getY(),
                                                 b.getRight() - (b.getX() + 4 * (colW + gap)), b.getHeight());
            auto inner = ctrlArea.reduced(10, 8);
            inner.removeFromTop(24);
            focusLabel.setBounds(inner.removeFromTop(14));
            focusKnob.setBounds(inner.removeFromTop(116));
            inner.removeFromTop(10);
            liveResetBtn.setBounds(inner.removeFromTop(30));
            inner.removeFromTop(12);
            liveInfoLabel.setBounds(inner);
        }

        // View 1: 6-Stems Studio Deck
        deckView.setBounds(area);
        {
            auto b = deckView.getLocalBounds();
            auto transportCard = b.removeFromTop(64).reduced(8, 6);
            auto tRow = transportCard.removeFromTop(28);
            playBtn.setBounds(tRow.removeFromLeft(66));
            tRow.removeFromLeft(5);
            stopBtn.setBounds(tRow.removeFromLeft(54));
            tRow.removeFromLeft(5);
            loopBtn.setBounds(tRow.removeFromLeft(54));
            tRow.removeFromLeft(8);
            deckResetBtn.setBounds(tRow.removeFromRight(66));
            tRow.removeFromRight(8);
            seekBar.setBounds(tRow);

            transportCard.removeFromTop(4);
            deckStatusLabel.setBounds(transportCard);

            b.removeFromTop(6);
            const int gap = 6;
            const int colW = (b.getWidth() - gap * 5) / 6;

            for (int i = 0; i < 6; ++i)
            {
                const int x = b.getX() + i * (colW + gap);
                const int w = (i == 5) ? (b.getRight() - x) : colW;
                auto inner = juce::Rectangle<int>(x, b.getY(), w, b.getHeight()).reduced(8, 8);
                inner.removeFromTop(24);

                auto& col = deckCols[static_cast<size_t>(i)];
                col.soloBtn.setBounds(inner.removeFromTop(26));
                inner.removeFromTop(5);
                col.muteBtn.setBounds(inner.removeFromTop(26));
                inner.removeFromTop(10);

                auto meterArea = inner.removeFromRight(18);
                inner.removeFromRight(4);
                col.fader.setBounds(inner);
                col.meter.setBounds(meterArea.reduced(0, 6));
            }
        }
    }

private:
    class SeekBar : public juce::Component
    {
    public:
        std::function<void(double)> onSeek;

        void setProgress(double p, const juce::String& name, const juce::String& timeStr)
        {
            progress = juce::jlimit(0.0, 1.0, p);
            trackText = name;
            timeText = timeStr;
            repaint();
        }

        void paint(juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour(Palette::bgDark);
            g.fillRoundedRectangle(b, 4.0f);

            if (progress > 0.001)
            {
                auto fill = b.withWidth(b.getWidth() * static_cast<float>(progress));
                g.setColour(Palette::purpleBright.withAlpha(0.55f));
                g.fillRoundedRectangle(fill, 4.0f);
            }

            g.setColour(Palette::panelBorder);
            g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

            auto inner = getLocalBounds().reduced(8, 0);
            g.setColour(Palette::textMain);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            g.drawText(trackText, inner.removeFromLeft(inner.getWidth() - 92), juce::Justification::centredLeft, true);
            g.setColour(Palette::yellow);
            g.drawText(timeText, inner, juce::Justification::centredRight, false);
        }

        void mouseDown(const juce::MouseEvent& e) override { seekAt(e.x); }
        void mouseDrag(const juce::MouseEvent& e) override { seekAt(e.x); }

    private:
        void seekAt(int x)
        {
            if (onSeek && getWidth() > 0)
                onSeek(juce::jlimit(0.0, 1.0, static_cast<double>(x) / static_cast<double>(getWidth())));
        }

        double progress = 0.0;
        juce::String trackText { "Sin cancion cargada" };
        juce::String timeText  { "00:00 / 00:00" };
    };

    struct LiveStemCol
    {
        juce::String title;
        juce::Colour accent;
        juce::TextButton soloBtn, muteBtn;
        juce::Label gainLabel;
        juce::Slider gainKnob;
        VUMeterComponent meter { false };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> soloAtt, muteAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAtt;
    };

    struct DeckStemCol
    {
        juce::String title;
        juce::Colour accent;
        juce::TextButton soloBtn, muteBtn;
        juce::Slider fader;
        VUMeterComponent meter { false };
    };

    void setParam(const juce::String& id, float plainVal)
    {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(plainVal));
    }

    void applyLivePreset(float vox, float drum, float bass, float inst,
                         bool soloV, bool soloD, bool soloB, bool soloI)
    {
        setParam("stemVoxGain", vox);
        setParam("stemDrumGain", drum);
        setParam("stemBassGain", bass);
        setParam("stemInstGain", inst);
        setParam("stemVoxMute", vox <= 0.01f ? 1.0f : 0.0f);
        setParam("stemDrumMute", drum <= 0.01f ? 1.0f : 0.0f);
        setParam("stemBassMute", bass <= 0.01f ? 1.0f : 0.0f);
        setParam("stemInstMute", inst <= 0.01f ? 1.0f : 0.0f);
        if (vox <= 0.01f) setParam("stemVoxGain", 1.0f);
        if (drum <= 0.01f) setParam("stemDrumGain", 1.0f);
        if (bass <= 0.01f) setParam("stemBassGain", 1.0f);
        if (inst <= 0.01f) setParam("stemInstGain", 1.0f);
        setParam("stemVoxSolo", soloV ? 1.0f : 0.0f);
        setParam("stemDrumSolo", soloD ? 1.0f : 0.0f);
        setParam("stemBassSolo", soloB ? 1.0f : 0.0f);
        setParam("stemInstSolo", soloI ? 1.0f : 0.0f);
    }

    void launchSeparateSongDialog()
    {
        activeChooser = std::make_unique<juce::FileChooser>(
            "Elegir cancion para separar en 6 instrumentos (IA Demucs)",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.mp3;*.wav;*.flac;*.ogg;*.m4a;*.aiff");

        auto browserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        activeChooser->launchAsync(browserFlags, [this](const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file.existsAsFile())
                deckEngine.startAISeparationAsync(file);
        });
    }

    void launchLoadFolderDialog()
    {
        activeChooser = std::make_unique<juce::FileChooser>(
            "Elegir carpeta con pistas separadas (vocals, drums, bass, guitar, piano, other)",
            ardesy::dsp::StemDeckEngine::getDefaultStemsDirectory());

        auto browserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
        activeChooser->launchAsync(browserFlags, [this](const juce::FileChooser& fc)
        {
            auto folder = fc.getResult();
            if (folder.isDirectory())
                deckEngine.loadStemFolderAsync(folder);
        });
    }

    static juce::String formatTime(double secs)
    {
        const int total = std::max(0, static_cast<int>(std::floor(secs)));
        const int m = total / 60;
        const int s = total % 60;
        return juce::String(m).paddedLeft('0', 2) + ":" + juce::String(s).paddedLeft('0', 2);
    }

    juce::AudioProcessorValueTreeState& apvts;
    ardesy::dsp::LiveStemsEngine& liveEngine;
    ardesy::dsp::StemDeckEngine& deckEngine;

    int viewMode = 0; // 0: Live Stems (Real-Time), 1: 6-Stems Studio (Demucs AI)

    juce::TextButton modeLiveBtn { "LIVE STEMS (VDJ)" };
    juce::TextButton modeDeckBtn { "6-STEMS STUDIO (IA)" };

    juce::Component liveMacroContainer;
    juce::TextButton macroFullBtn     { "FULL" };
    juce::TextButton macroAcapellaBtn { "ACAPELLA" };
    juce::TextButton macroInstBtn     { "NO VOX" };
    juce::TextButton macroDrumsBtn    { "DRUMS" };
    juce::TextButton macroBassBtn     { "BASS" };
    juce::TextButton macroNoDrumsBtn  { "NO DRUMS" };

    juce::Component deckActionContainer;
    juce::TextButton separateSongBtn { "SEPARAR CANCION (IA)" };
    juce::TextButton loadFolderBtn   { "CARGAR CARPETA" };
    juce::TextButton openAudacityBtn { "ABRIR AUDACITY" };

    // View 0
    juce::Component liveView;
    std::array<LiveStemCol, 4> liveCols;
    juce::Label focusLabel;
    juce::Slider focusKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> focusAtt;
    juce::TextButton liveResetBtn { "RESET STEMS" };
    juce::Label liveInfoLabel;

    // View 1
    juce::Component deckView;
    juce::TextButton playBtn      { "PLAY" };
    juce::TextButton stopBtn      { "STOP" };
    juce::TextButton loopBtn      { "LOOP" };
    juce::TextButton deckResetBtn { "RESET" };
    SeekBar seekBar;
    juce::Label deckStatusLabel;
    std::array<DeckStemCol, 6> deckCols;

    std::unique_ptr<juce::FileChooser> activeChooser;
};

} // namespace ardesy::ui
