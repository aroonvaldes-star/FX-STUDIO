#pragma once
#include "FXStudioTheme.h"
#include "FXStudioAudioEngine.h"
#include <array>
#include <cmath>

namespace fxstudio
{
class WaveformStrip : public juce::Component, private juce::Timer
{
public:
    WaveformStrip(FXStudioAudioEngine& eng) : engine(eng)
    {
        addAndMakeVisible(modeBtn);
        modeBtn.setButtonText("Fija");
        modeBtn.onClick = [this]
        {
            fixedMode = !fixedMode;
            modeBtn.setButtonText(fixedMode ? "Fija" : "Movil");
        };
        startTimerHz(30);
    }

    void setTheme(const ThemeColors& t) { theme = t; repaint(); }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(theme.panel);
        g.fillRoundedRectangle(b, 8.0f);

        auto waveArea = b.withTrimmedRight(64.0f);
        float w = waveArea.getWidth();
        float lh = waveArea.getHeight() / 4.0f;

        for (int d = 0; d < 4; ++d)
        {
            float y0 = waveArea.getY() + d * lh;
            auto col = theme.decks[static_cast<size_t>(d)];
            float normPos = engine.getDeckNormalizedPos(d);
            float vol = engine.deckParams[static_cast<size_t>(d)].volume.load();
            float ph = fixedMode ? (8.0f + normPos * (w - 14.0f)) : (w * 0.5f);
            auto peaks = engine.getDeckPeaks(d);

            g.setColour(col);
            g.fillRect(2.0f, y0 + 2.0f, 3.0f, lh - 4.0f);

            const int numBins = static_cast<int>(peaks.size());
            for (float x = 8.0f; x < w - 4.0f; x += 2.5f)
            {
                float normX = (x - 8.0f) / juce::jmax(1.0f, w - 12.0f);
                float sampleNorm = fixedMode ? normX : std::fmod(normX + normPos - 0.5f + 1.0f, 1.0f);

                if (std::fmod(sampleNorm * 16.0f, 1.0f) < 0.05f)
                {
                    g.setColour(juce::Colour(0x14ffffff));
                    g.fillRect(x, y0, 1.0f, lh);
                }

                float pk = 0.25f;
                if (numBins > 0)
                {
                    int bin = juce::jlimit(0, numBins - 1, static_cast<int>(sampleNorm * numBins));
                    pk = peaks[static_cast<size_t>(bin)];
                }
                float amp = juce::jlimit(0.08f, 1.0f, pk) * vol * (lh * 0.45f);
                g.setColour(col.withAlpha(x < ph ? 0.95f : 0.4f));
                g.fillRect(x, y0 + lh * 0.5f - amp, 1.6f, amp * 2.0f);
            }

            if (fixedMode)
            {
                g.setColour(juce::Colours::white);
                g.fillRect(ph, y0 + 1.0f, 2.0f, lh - 2.0f);
            }
        }

        if (!fixedMode)
        {
            g.setColour(juce::Colours::white);
            g.fillRect(w * 0.5f - 1.0f, 0.0f, 2.0f, b.getHeight());
        }
    }

    void resized() override
    {
        modeBtn.setBounds(getLocalBounds().removeFromRight(58).reduced(6, 20));
    }

private:
    void timerCallback() override { repaint(); }

    FXStudioAudioEngine& engine;
    ThemeColors theme = ThemeColors::neon();
    bool fixedMode = true;
    juce::TextButton modeBtn;
};

class CollapsibleChipSection : public juce::Component
{
public:
    CollapsibleChipSection(const juce::String& titleText, const juce::StringArray& items,
                           int defaultActiveIdx, juce::Colour accent, bool startOpen = false)
        : title(titleText), activeIdx(defaultActiveIdx), accentCol(accent), isOpen(startOpen)
    {
        headerBtn.setButtonText(titleText);
        headerBtn.setConnectedEdges(juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        headerBtn.onClick = [this]
        {
            isOpen = !isOpen;
            for (auto* b : chipBtns) b->setVisible(isOpen);
            if (onHeightChanged) onHeightChanged();
        };
        addAndMakeVisible(headerBtn);

        for (int i = 0; i < items.size(); ++i)
        {
            auto* b = chipBtns.add(new juce::TextButton(items[i]));
            b->getProperties().set("smallFont", true);
            b->setClickingTogglesState(true);
            b->setColour(juce::TextButton::buttonOnColourId, accentCol);
            b->setToggleState(i == defaultActiveIdx, juce::dontSendNotification);
            b->setVisible(isOpen);
            b->onClick = [this, i]
            {
                if (activeIdx == i)
                {
                    activeIdx = -1;
                    chipBtns[i]->setToggleState(false, juce::dontSendNotification);
                }
                else
                {
                    activeIdx = i;
                    for (int j = 0; j < chipBtns.size(); ++j)
                        chipBtns[j]->setToggleState(j == i, juce::dontSendNotification);
                }
                if (onSelectionChanged) onSelectionChanged(activeIdx);
                repaint();
            };
            addChildComponent(b);
            if (isOpen) b->setVisible(true);
        }
    }

    int getDesiredHeight() const
    {
        if (!isOpen) return 22;
        int rows = (chipBtns.size() + 4) / 5;
        return 24 + rows * 22;
    }

    void setAccent(juce::Colour c)
    {
        accentCol = c;
        for (auto* b : chipBtns) b->setColour(juce::TextButton::buttonOnColourId, c);
        repaint();
    }

    void clearSelection()
    {
        activeIdx = -1;
        for (auto* b : chipBtns) b->setToggleState(false, juce::dontSendNotification);
        if (onSelectionChanged) onSelectionChanged(-1);
        repaint();
    }

    std::function<void()> onHeightChanged;
    std::function<void(int)> onSelectionChanged;

    void paint(juce::Graphics& g) override
    {
        auto top = getLocalBounds().removeFromTop(20);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f));
        g.drawText(title, top.reduced(2, 0), juce::Justification::centredLeft);

        juce::String actTxt = activeIdx >= 0 ? chipBtns[activeIdx]->getButtonText() : "--";
        g.setColour(accentCol);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(actTxt, top.withTrimmedLeft(64).withTrimmedRight(18), juce::Justification::centredLeft);

        g.setColour(juce::Colour(0xff8a9bb3));
        g.drawText(isOpen ? "v" : ">", top.removeFromRight(16), juce::Justification::centred);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        headerBtn.setBounds(b.removeFromTop(20));
        headerBtn.setAlpha(0.0f);
        if (!isOpen) return;
        b.removeFromTop(2);
        int x = 0, y = b.getY();
        int maxW = b.getWidth();
        for (auto* btn : chipBtns)
        {
            int w = juce::jmax(40, btn->getButtonText().length() * 6 + 14);
            if (x + w > maxW && x > 0) { x = 0; y += 22; }
            btn->setBounds(x, y, w, 19);
            x += w + 3;
        }
    }

private:
    juce::String title;
    int activeIdx = -1;
    juce::Colour accentCol;
    bool isOpen = false;
    juce::TextButton headerBtn;
    juce::OwnedArray<juce::TextButton> chipBtns;
};

class FXSeqSlicerSection : public juce::Component, private juce::Timer
{
public:
    FXSeqSlicerSection(juce::Colour accent, DeckParams& dpRef)
        : accentCol(accent), dp(dpRef)
    {
        headerBtn.onClick = [this]
        {
            isOpen = !isOpen;
            updateVisibility();
            if (onHeightChanged) onHeightChanged();
        };
        addAndMakeVisible(headerBtn);

        seqTabBtn.setButtonText("FX Seq");
        seqTabBtn.getProperties().set("smallFont", true);
        seqTabBtn.setClickingTogglesState(true);
        seqTabBtn.setRadioGroupId(70);
        seqTabBtn.setToggleState(true, juce::dontSendNotification);
        seqTabBtn.setColour(juce::TextButton::buttonOnColourId, accentCol);
        seqTabBtn.onClick = [this] { showSlicer = false; updateVisibility(); repaint(); };

        slicerTabBtn.setButtonText("Slicer");
        slicerTabBtn.getProperties().set("smallFont", true);
        slicerTabBtn.setClickingTogglesState(true);
        slicerTabBtn.setRadioGroupId(70);
        slicerTabBtn.setColour(juce::TextButton::buttonOnColourId, accentCol);
        slicerTabBtn.onClick = [this] { showSlicer = true; updateVisibility(); repaint(); };

        regenBtn.setButtonText("Rnd");
        regenBtn.getProperties().set("smallFont", true);
        regenBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfff5c542));
        regenBtn.onClick = [this] { regenSeq(); repaint(); };

        goBtn.setButtonText(">");
        goBtn.getProperties().set("smallFont", true);
        goBtn.setClickingTogglesState(true);
        goBtn.setColour(juce::TextButton::buttonOnColourId, accentCol);
        goBtn.onClick = [this]
        {
            bool active = goBtn.getToggleState();
            dp.seqActive.store(active);
            if (active) startTimer(static_cast<int>(60000.0f / juce::jmax(60.0f, dp.bpm.load()) / 4.0f));
            else
            {
                stopTimer();
                dp.seqGate.store(false);
                dp.seqEcho.store(false);
                dp.seqFilter.store(false);
                dp.seqReverse.store(false);
            }
            repaint();
        };

        for (int i = 0; i < 8; ++i)
        {
            auto* b = sliceBtns.add(new juce::TextButton(juce::String(i + 1)));
            b->getProperties().set("smallFont", true);
            b->setClickingTogglesState(true);
            b->setColour(juce::TextButton::buttonOnColourId, accentCol);
            addChildComponent(b);
        }

        static const char* beatNames[5] = { "1 beat", "2 beats", "4 beats", "Reverse", "Stutter" };
        for (int i = 0; i < 5; ++i)
        {
            auto* b = slicerOptBtns.add(new juce::TextButton(beatNames[i]));
            b->getProperties().set("smallFont", true);
            b->setClickingTogglesState(true);
            if (i < 3) b->setRadioGroupId(71);
            if (i == 0) b->setToggleState(true, juce::dontSendNotification);
            b->setColour(juce::TextButton::buttonOnColourId, accentCol);
            if (i == 3) b->onClick = [this, b] { dp.seqActive.store(true); dp.seqReverse.store(b->getToggleState()); };
            if (i == 4) b->onClick = [this, b] { dp.seqActive.store(true); dp.seqGate.store(b->getToggleState()); };
            addChildComponent(b);
        }

        addChildComponent(seqTabBtn);
        addChildComponent(slicerTabBtn);
        addChildComponent(regenBtn);
        addChildComponent(goBtn);

        regenSeq();
        updateVisibility();
    }

    int getDesiredHeight() const { return isOpen ? 120 : 22; }

    void setAccent(juce::Colour c)
    {
        accentCol = c;
        seqTabBtn.setColour(juce::TextButton::buttonOnColourId, c);
        slicerTabBtn.setColour(juce::TextButton::buttonOnColourId, c);
        goBtn.setColour(juce::TextButton::buttonOnColourId, c);
        for (auto* b : sliceBtns) b->setColour(juce::TextButton::buttonOnColourId, c);
        repaint();
    }

    std::function<void()> onHeightChanged;

    void paint(juce::Graphics& g) override
    {
        auto top = getLocalBounds().removeFromTop(20);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f));
        g.drawText("FX Seq / Slicer", top.reduced(2, 0), juce::Justification::centredLeft);

        g.setColour(accentCol);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(showSlicer ? "Slicer" : (goBtn.getToggleState() ? "ON" : "--"),
                   top.withTrimmedLeft(96).withTrimmedRight(18), juce::Justification::centredLeft);

        g.setColour(juce::Colour(0xff8a9bb3));
        g.drawText(isOpen ? "v" : ">", top.removeFromRight(16), juce::Justification::centred);

        if (!isOpen || showSlicer) return;

        static const char* rowNames[4] = { "Gater", "Echo", "Filter", "Rev" };
        gridBounds = getLocalBounds().withTrimmedTop(46).reduced(2, 2).toFloat();
        float rh = gridBounds.getHeight() / 4.0f;
        float sw = (gridBounds.getWidth() - 42.0f) / 16.0f;
        for (int r = 0; r < 4; ++r)
        {
            g.setColour(juce::Colour(0xff8a9bb3));
            g.setFont(juce::FontOptions(8.5f));
            g.drawText(rowNames[r], static_cast<int>(gridBounds.getX()), static_cast<int>(gridBounds.getY() + r * rh), 40, static_cast<int>(rh), juce::Justification::centredLeft);
            for (int c = 0; c < 16; ++c)
            {
                auto sr = juce::Rectangle<float>(gridBounds.getX() + 42.0f + c * sw + 1.0f, gridBounds.getY() + r * rh + 1.5f, sw - 2.0f, rh - 3.0f);
                g.setColour(seqGrid[static_cast<size_t>(r)][static_cast<size_t>(c)] ? accentCol : juce::Colour(0xff1b2636));
                g.fillRoundedRectangle(sr, 2.0f);
                if (goBtn.getToggleState() && c == step)
                {
                    g.setColour(juce::Colours::white);
                    g.drawRoundedRectangle(sr, 2.0f, 1.0f);
                }
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!isOpen || showSlicer || !gridBounds.contains(e.position)) return;
        if (e.position.x < gridBounds.getX() + 42.0f) return;
        float rh = gridBounds.getHeight() / 4.0f;
        float sw = (gridBounds.getWidth() - 42.0f) / 16.0f;
        int r = juce::jlimit(0, 3, static_cast<int>((e.position.y - gridBounds.getY()) / rh));
        int c = juce::jlimit(0, 15, static_cast<int>((e.position.x - (gridBounds.getX() + 42.0f)) / sw));
        seqGrid[static_cast<size_t>(r)][static_cast<size_t>(c)] = !seqGrid[static_cast<size_t>(r)][static_cast<size_t>(c)];
        repaint();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        headerBtn.setBounds(b.removeFromTop(20));
        headerBtn.setAlpha(0.0f);
        if (!isOpen) return;

        b.removeFromTop(2);
        auto tabs = b.removeFromTop(20);
        seqTabBtn.setBounds(tabs.removeFromLeft(54).reduced(1, 0));
        slicerTabBtn.setBounds(tabs.removeFromLeft(54).reduced(1, 0));
        goBtn.setBounds(tabs.removeFromRight(28).reduced(1, 0));
        regenBtn.setBounds(tabs.removeFromRight(36).reduced(1, 0));

        if (showSlicer)
        {
            b.removeFromTop(4);
            auto row = b.removeFromTop(28);
            int sw = row.getWidth() / 8;
            for (int i = 0; i < 8; ++i)
                sliceBtns[i]->setBounds(row.removeFromLeft(sw).reduced(1, 0));

            b.removeFromTop(4);
            auto optRow = b.removeFromTop(20);
            int ow = optRow.getWidth() / 5;
            for (int i = 0; i < 5; ++i)
                slicerOptBtns[i]->setBounds(optRow.removeFromLeft(ow).reduced(1, 0));
        }
    }

private:
    void timerCallback() override
    {
        dp.seqGate.store(seqGrid[0][static_cast<size_t>(step)]);
        dp.seqEcho.store(seqGrid[1][static_cast<size_t>(step)]);
        dp.seqFilter.store(seqGrid[2][static_cast<size_t>(step)]);
        dp.seqReverse.store(seqGrid[3][static_cast<size_t>(step)]);
        step = (step + 1) % 16;
        repaint();
    }

    void regenSeq()
    {
        auto& rng = juce::Random::getSystemRandom();
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 16; ++c)
                seqGrid[static_cast<size_t>(r)][static_cast<size_t>(c)] = rng.nextFloat() < (r == 0 ? 0.45f : 0.18f);
    }

    void updateVisibility()
    {
        seqTabBtn.setVisible(isOpen);
        slicerTabBtn.setVisible(isOpen);
        regenBtn.setVisible(isOpen);
        goBtn.setVisible(isOpen);
        for (auto* b : sliceBtns) b->setVisible(isOpen && showSlicer);
        for (auto* b : slicerOptBtns) b->setVisible(isOpen && showSlicer);
        resized();
    }

    juce::Colour accentCol;
    DeckParams& dp;
    bool isOpen = false;
    bool showSlicer = false;
    int step = 0;
    juce::Rectangle<float> gridBounds;
    std::array<std::array<bool, 16>, 4> seqGrid {};
    juce::TextButton headerBtn, seqTabBtn, slicerTabBtn, regenBtn, goBtn;
    juce::OwnedArray<juce::TextButton> sliceBtns;
    juce::OwnedArray<juce::TextButton> slicerOptBtns;
};

class FXSlotBlock : public juce::Component
{
public:
    FXSlotBlock(juce::Colour accent, int defaultFxIndex, FXSlotState& slotStateRef)
        : accentCol(accent), slotState(slotStateRef)
    {
        const auto& cat = getFXCatalog();
        for (int i = 0; i < static_cast<int>(cat.size()); ++i)
            fxCombo.addItem(cat[static_cast<size_t>(i)].name, i + 1);
        fxCombo.setSelectedId(defaultFxIndex + 1, juce::dontSendNotification);
        fxCombo.setColour(juce::ComboBox::textColourId, accentCol);
        slotState.fxIndex.store(defaultFxIndex);

        fxCombo.onChange = [this]
        {
            slotState.fxIndex.store(juce::jmax(0, fxCombo.getSelectedId() - 1));
            rebuildKnobs();
        };
        addAndMakeVisible(fxCombo);

        powerBtn.setButtonText("FX");
        powerBtn.getProperties().set("smallFont", true);
        powerBtn.setClickingTogglesState(true);
        powerBtn.setColour(juce::TextButton::buttonOnColourId, accentCol);
        powerBtn.onClick = [this] { slotState.active.store(powerBtn.getToggleState()); };
        addAndMakeVisible(powerBtn);

        rebuildKnobs();
    }

    void setAccent(juce::Colour c)
    {
        accentCol = c;
        fxCombo.setColour(juce::ComboBox::textColourId, c);
        powerBtn.setColour(juce::TextButton::buttonOnColourId, c);
        for (auto* k : knobs) k->setAccent(c);
        repaint();
    }

    void resetKnobs()
    {
        for (int i = 0; i < knobs.size(); ++i)
        {
            knobs[i]->reset();
            slotState.params[static_cast<size_t>(i)].store(0.0f);
        }
        powerBtn.setToggleState(false, juce::dontSendNotification);
        slotState.active.store(false);
    }

    void setFxByIndex(int idx)
    {
        fxCombo.setSelectedId(idx + 1, juce::sendNotificationSync);
    }

    int getFxIndex() const { return juce::jmax(0, fxCombo.getSelectedId() - 1); }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(0xff121b28));
        g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(5, 4);
        auto top = b.removeFromTop(20);
        powerBtn.setBounds(top.removeFromRight(32));
        fxCombo.setBounds(top.withTrimmedRight(4));

        if (!knobs.isEmpty())
        {
            int n = knobs.size();
            int kw = b.getWidth() / n;
            for (int i = 0; i < n; ++i)
                knobs[i]->setBounds(b.removeFromLeft(kw).reduced(2, 0));
        }
    }

private:
    void rebuildKnobs()
    {
        knobs.clear();
        int idx = juce::jmax(0, fxCombo.getSelectedId() - 1);
        const auto& def = getFXCatalog()[static_cast<size_t>(idx)];
        for (int i = 0; i < static_cast<int>(def.params.size()); ++i)
        {
            auto* k = knobs.add(new FXKnob(def.params[static_cast<size_t>(i)], accentCol, 0.35f));
            slotState.params[static_cast<size_t>(i)].store(0.35f);
            k->onChange = [this, i](float v)
            {
                slotState.params[static_cast<size_t>(i)].store(v);
                if (v > 0.02f && !powerBtn.getToggleState())
                {
                    powerBtn.setToggleState(true, juce::dontSendNotification);
                    slotState.active.store(true);
                }
            };
            addAndMakeVisible(k);
        }
        resized();
    }

    juce::Colour accentCol;
    FXSlotState& slotState;
    juce::ComboBox fxCombo;
    juce::TextButton powerBtn;
    juce::OwnedArray<FXKnob> knobs;
};

class DeckColumn : public juce::Component
{
public:
    DeckColumn(int deckIndex, juce::Colour accent, float& masterBpmRef, FXStudioAudioEngine& eng)
        : index(deckIndex), accentCol(accent), masterBpm(masterBpmRef), engine(eng)
    {
        auto& dp = engine.deckParams[static_cast<size_t>(index)];

        fxOnBtn.setButtonText("FX ON");
        fxOnBtn.getProperties().set("solidAccent", true);
        fxOnBtn.getProperties().set("smallFont", true);
        fxOnBtn.setClickingTogglesState(true);
        fxOnBtn.setColour(juce::TextButton::buttonOnColourId, accentCol);
        fxOnBtn.setToggleState(true, juce::dontSendNotification);
        fxOnBtn.onClick = [this, &dp]
        {
            bool on = fxOnBtn.getToggleState();
            dp.fxEnabled.store(on);
            fxOnBtn.setButtonText(on ? "FX ON" : "FX OFF");
        };
        addAndMakeVisible(fxOnBtn);

        menuBtn.setButtonText("...");
        menuBtn.onClick = [this] { showDeckMenu(); };
        addAndMakeVisible(menuBtn);

        auto setupBpmBtn = [this, &dp](juce::TextButton& btn, const juce::String& txt, float delta, bool isSync = false)
        {
            btn.setButtonText(txt);
            btn.getProperties().set("smallFont", true);
            btn.onClick = [this, &dp, delta, isSync]
            {
                if (isSync)
                {
                    synced = !synced;
                    syncBtn.setToggleState(synced, juce::dontSendNotification);
                    if (synced) dp.bpm.store(masterBpm);
                }
                else
                {
                    synced = false;
                    syncBtn.setToggleState(false, juce::dontSendNotification);
                    dp.bpm.store(juce::jlimit(60.0f, 200.0f, dp.bpm.load() + delta));
                }
                repaint();
            };
            addAndMakeVisible(btn);
        };
        setupBpmBtn(bpmM1, "-1", -1.0f);
        setupBpmBtn(bpmM05, "-.5", -0.5f);
        setupBpmBtn(bpmP05, "+.5", 0.5f);
        setupBpmBtn(bpmP1, "+1", 1.0f);
        setupBpmBtn(syncBtn, "SYNC", 0.0f, true);
        syncBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colours::white);

        playBtn.setButtonText("> Play");
        playBtn.getProperties().set("solidAccent", true);
        playBtn.getProperties().set("smallFont", true);
        playBtn.setClickingTogglesState(true);
        playBtn.setColour(juce::TextButton::buttonOnColourId, accentCol);
        playBtn.setToggleState(dp.playing.load(), juce::dontSendNotification);
        playBtn.onClick = [this, &dp]
        {
            bool p = playBtn.getToggleState();
            dp.playing.store(p);
            playBtn.setButtonText(p ? "|| Pausa" : "> Play");
        };
        addAndMakeVisible(playBtn);

        recSampleBtn.setButtonText("Rec Sample");
        recSampleBtn.getProperties().set("smallFont", true);
        recSampleBtn.setClickingTogglesState(true);
        recSampleBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff9a2e));
        recSampleBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffff9a2e));
        recSampleBtn.onClick = [this] { engine.toggleRecordSampleFromDeck(index, index); };
        addAndMakeVisible(recSampleBtn);

        recMasterBtn.setButtonText("Rec Master");
        recMasterBtn.getProperties().set("smallFont", true);
        recMasterBtn.setClickingTogglesState(true);
        recMasterBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff5d5d));
        recMasterBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffff5d5d));
        recMasterBtn.onClick = [this] { if (onToggleMasterRec) onToggleMasterRec(recMasterBtn); };
        addAndMakeVisible(recMasterBtn);

        // Collapsible sections inside scrollable area
        stemSec = std::make_unique<CollapsibleChipSection>(
            "Stem FX", juce::StringArray { "ALL", "VOC", "INST", "BASS", "BEAT" }, 2, accentCol, true);
        stemSec->onHeightChanged = [this] { layoutScrollContent(); };
        stemSec->onSelectionChanged = [&dp](int idx) { dp.stemMode.store(juce::jmax(0, idx)); };
        scrollContent.addAndMakeVisible(*stemSec);

        colorSec = std::make_unique<CollapsibleChipSection>(
            "Color FX", juce::StringArray { "Filter", "Dub Echo", "Noise", "Space", "Crush", "Sweep", "Jet", "Mobius", "Flanger", "Bitcrush" }, 3, accentCol, false);
        colorSec->onHeightChanged = [this] { layoutScrollContent(); };
        colorSec->onSelectionChanged = [&dp](int idx) { dp.colorFx.store(idx); };
        scrollContent.addAndMakeVisible(*colorSec);

        releaseSec = std::make_unique<CollapsibleChipSection>(
            "Release FX", juce::StringArray { "Echo Out", "Backspin", "Brake", "Loop Out", "Tape Stop" }, -1, accentCol, false);
        releaseSec->onHeightChanged = [this] { layoutScrollContent(); };
        releaseSec->onSelectionChanged = [&dp](int idx) { dp.releaseFx.store(idx); };
        scrollContent.addAndMakeVisible(*releaseSec);

        seqSec = std::make_unique<FXSeqSlicerSection>(accentCol, dp);
        seqSec->onHeightChanged = [this] { layoutScrollContent(); };
        scrollContent.addAndMakeVisible(*seqSec);

        static const int defaultSlots[9] = { 0, 1, 2, 4, 3, 18, 19, 21, 25 };
        for (int i = 0; i < 9; ++i)
        {
            auto* s = slots.add(new FXSlotBlock(accentCol, defaultSlots[i], dp.slots[static_cast<size_t>(i)]));
            scrollContent.addAndMakeVisible(s);
        }

        scrollViewport.setViewedComponent(&scrollContent, false);
        scrollViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(scrollViewport);

        static const char* mixLabels[4] = { "Bajos", "Medios", "Altos", "Vol" };
        for (int i = 0; i < 4; ++i)
        {
            auto* k = mixKnobs.add(new FXKnob(mixLabels[i], accentCol, i == 3 ? 0.8f : 0.5f));
            k->onChange = [this, i, &dp](float v)
            {
                if (i == 0) dp.eqLow.store(v);
                else if (i == 1) dp.eqMid.store(v);
                else if (i == 2) dp.eqHigh.store(v);
                else dp.volume.store(v);
            };
            addAndMakeVisible(k);
        }
    }

    void setAccent(juce::Colour c)
    {
        accentCol = c;
        fxOnBtn.setColour(juce::TextButton::buttonOnColourId, c);
        playBtn.setColour(juce::TextButton::buttonOnColourId, c);
        stemSec->setAccent(c);
        colorSec->setAccent(c);
        releaseSec->setAccent(c);
        seqSec->setAccent(c);
        for (auto* s : slots) s->setAccent(c);
        for (auto* k : mixKnobs) k->setAccent(c);
        repaint();
    }

    void cleanFX()
    {
        for (auto* s : slots) s->resetKnobs();
        colorSec->clearSelection();
        releaseSec->clearSelection();
    }

    void syncPlayStateUI()
    {
        bool p = engine.deckParams[static_cast<size_t>(index)].playing.load();
        playBtn.setToggleState(p, juce::dontSendNotification);
        playBtn.setButtonText(p ? "|| Pausa" : "> Play");
        repaint();
    }

    void setSlotOrder(const std::vector<int>& order)
    {
        for (int i = 0; i < juce::jmin(9, static_cast<int>(order.size())); ++i)
            slots[i]->setFxByIndex(order[static_cast<size_t>(i)]);
    }

    std::function<void(juce::TextButton&)> onToggleMasterRec;
    std::function<void(int)> onCloneFxFromDeck;

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(accentCol.withAlpha(0.35f));
        g.drawRoundedRectangle(b, 8.0f, 1.0f);
        g.setColour(accentCol);
        g.fillRect(b.getX() + 4.0f, b.getY(), b.getWidth() - 8.0f, 3.0f);

        g.setColour(accentCol);
        g.fillEllipse(10.0f, 13.0f, 8.0f, 8.0f);
        g.setColour(juce::Colour(0xffeef4fc));
        g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText("Deck " + juce::String(index + 1), 22, 7, 70, 20, juce::Justification::centredLeft);

        float curBpm = engine.deckParams[static_cast<size_t>(index)].bpm.load();
        float diff = curBpm - masterBpm;
        auto bpmBox = juce::Rectangle<int>(6, 33, getWidth() - 12, 34);
        g.setColour(juce::Colour(0xff121b28));
        g.fillRoundedRectangle(bpmBox.toFloat(), 6.0f);
        g.setColour(accentCol);
        g.setFont(juce::FontOptions(14.5f, juce::Font::bold));
        g.drawText(juce::String(curBpm, 1), bpmBox.withTrimmedBottom(10), juce::Justification::centred);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(8.5f));
        juce::String diffStr = std::abs(diff) < 0.05f ? "= MASTER" : ((diff > 0 ? "+" : "") + juce::String(diff, 1) + " vs master");
        g.drawText(diffStr, bpmBox.removeFromBottom(12), juce::Justification::centred);

        auto mixBar = getLocalBounds().removeFromBottom(58).reduced(4, 2);
        g.setColour(juce::Colour(0xff121b28));
        g.fillRoundedRectangle(mixBar.toFloat(), 6.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(6);
        auto hdr = b.removeFromTop(23);
        menuBtn.setBounds(hdr.removeFromRight(26));
        fxOnBtn.setBounds(hdr.removeFromRight(56).withTrimmedRight(4));

        b.removeFromTop(4);
        auto bpmRow = b.removeFromTop(34).reduced(2, 4);
        bpmM1.setBounds(bpmRow.removeFromLeft(26));
        bpmM05.setBounds(bpmRow.removeFromLeft(28));
        syncBtn.setBounds(bpmRow.removeFromRight(38));
        bpmP1.setBounds(bpmRow.removeFromRight(26));
        bpmP05.setBounds(bpmRow.removeFromRight(28));

        b.removeFromTop(4);
        auto trRow = b.removeFromTop(22);
        int tw = trRow.getWidth() / 3;
        playBtn.setBounds(trRow.removeFromLeft(tw).reduced(1, 0));
        recSampleBtn.setBounds(trRow.removeFromLeft(tw).reduced(1, 0));
        recMasterBtn.setBounds(trRow.reduced(1, 0));

        auto mixBar = b.removeFromBottom(54).reduced(2, 2);
        int mw = mixBar.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
            mixKnobs[i]->setBounds(mixBar.removeFromLeft(mw).reduced(2, 0));

        b.removeFromTop(5);
        b.removeFromBottom(4);
        scrollViewport.setBounds(b);
        layoutScrollContent();
    }

private:
    void layoutScrollContent()
    {
        int w = juce::jmax(120, scrollViewport.getWidth() - 10);
        int y = 0;
        for (auto* sec : { stemSec.get(), colorSec.get(), releaseSec.get() })
        {
            int h = sec->getDesiredHeight();
            sec->setBounds(0, y, w, h);
            y += h + 4;
        }
        {
            int h = seqSec->getDesiredHeight();
            seqSec->setBounds(0, y, w, h);
            y += h + 4;
        }
        const int slotH = 70;
        for (auto* s : slots)
        {
            s->setBounds(0, y, w, slotH);
            y += slotH + 5;
        }
        scrollContent.setSize(w, y);
    }

    void showDeckMenu()
    {
        juce::PopupMenu m;
        m.addItem(1, "Cargar audio (WAV/MP3/FLAC)...");
        m.addItem(2, "Clonar FX a todos los decks");
        m.addItem(3, "Reset deck");
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(menuBtn), [this](int res)
        {
            if (res == 1)
            {
                chooser = std::make_unique<juce::FileChooser>("Cargar audio en Deck " + juce::String(index + 1),
                    juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.ogg;*.aiff");
                chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                    [this](const juce::FileChooser& fc)
                    {
                        auto f = fc.getResult();
                        if (f.existsAsFile() && engine.loadDeckFile(index, f, masterBpm))
                            syncPlayStateUI();
                    });
            }
            else if (res == 2 && onCloneFxFromDeck)
            {
                onCloneFxFromDeck(index);
            }
            else if (res == 3)
            {
                cleanFX();
                for (int i = 0; i < 4; ++i) mixKnobs[i]->reset();
            }
        });
    }

    int index;
    juce::Colour accentCol;
    float& masterBpm;
    FXStudioAudioEngine& engine;
    bool synced = false;

    juce::TextButton fxOnBtn, menuBtn;
    juce::TextButton bpmM1, bpmM05, bpmP05, bpmP1, syncBtn;
    juce::TextButton playBtn, recSampleBtn, recMasterBtn;

    juce::Viewport scrollViewport;
    juce::Component scrollContent;
    std::unique_ptr<CollapsibleChipSection> stemSec, colorSec, releaseSec;
    std::unique_ptr<FXSeqSlicerSection> seqSec;
    juce::OwnedArray<FXSlotBlock> slots;
    juce::OwnedArray<FXKnob> mixKnobs;
    std::unique_ptr<juce::FileChooser> chooser;
};

class MixView : public juce::Component
{
public:
    MixView(float& masterBpmRef, FXStudioAudioEngine& eng)
        : masterBpm(masterBpmRef), engine(eng), waves(eng)
    {
        addAndMakeVisible(waves);
        auto theme = ThemeColors::neon();
        for (int i = 0; i < 4; ++i)
        {
            auto* d = decks.add(new DeckColumn(i, theme.decks[static_cast<size_t>(i)], masterBpm, engine));
            d->onToggleMasterRec = [this](juce::TextButton& btn) { toggleMasterRecording(btn); };
            d->onCloneFxFromDeck = [this](int src) { cloneFxToAll(src); };
            addAndMakeVisible(d);
        }
    }

    void applyTheme(const ThemeColors& t)
    {
        waves.setTheme(t);
        for (int i = 0; i < 4; ++i)
            decks[i]->setAccent(t.decks[static_cast<size_t>(i)]);
    }

    void cleanAllFX()
    {
        for (auto* d : decks) d->cleanFX();
    }

    void loadTrackToDeck(int deckIdx, const juce::File& file, float bpm)
    {
        if (deckIdx < 0 || deckIdx >= decks.size()) return;
        if (file.existsAsFile())
            engine.loadDeckFile(deckIdx, file, bpm);
        else
        {
            engine.generateDemoDeckLoop(deckIdx, bpm);
            engine.deckParams[static_cast<size_t>(deckIdx)].bpm.store(bpm);
            engine.deckParams[static_cast<size_t>(deckIdx)].playing.store(true);
        }
        decks[deckIdx]->syncPlayStateUI();
    }

    void applyFxOrderToAll(const std::vector<int>& order)
    {
        for (auto* d : decks) d->setSlotOrder(order);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        waves.setBounds(b.removeFromTop(72));
        b.removeFromTop(8);
        int dw = (b.getWidth() - 24) / 4;
        for (int i = 0; i < 4; ++i)
        {
            decks[i]->setBounds(b.removeFromLeft(dw));
            b.removeFromLeft(8);
        }
    }

private:
    void cloneFxToAll(int srcIdx)
    {
        std::vector<int> order;
        auto& srcSlots = engine.deckParams[static_cast<size_t>(srcIdx)].slots;
        for (int i = 0; i < 9; ++i) order.push_back(srcSlots[static_cast<size_t>(i)].fxIndex.load());
        applyFxOrderToAll(order);
    }

    void toggleMasterRecording(juce::TextButton& btn)
    {
        if (engine.isRecordingMaster())
        {
            engine.stopMasterRecording();
            btn.setToggleState(false, juce::dontSendNotification);
            btn.setButtonText("Rec Master");
        }
        else
        {
            auto outDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
            auto fname = "FXSTUDIO_Master_" + juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".wav";
            if (engine.startMasterRecording(outDir.getChildFile(fname)))
            {
                btn.setToggleState(true, juce::dontSendNotification);
                btn.setButtonText("REC WAV...");
            }
        }
    }

    float& masterBpm;
    FXStudioAudioEngine& engine;
    WaveformStrip waves;
    juce::OwnedArray<DeckColumn> decks;
};
} // namespace fxstudio
