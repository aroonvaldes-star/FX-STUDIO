#pragma once
#include "FXStudioTheme.h"
#include "FXStudioAudioEngine.h"
#include <array>

namespace fxstudio
{
class CreateView : public juce::Component, private juce::Timer
{
public:
    CreateView(FXStudioAudioEngine& eng) : engine(eng)
    {
        addAndMakeVisible(playBtn);
        playBtn.getProperties().set("solidAccent", true);
        playBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff3ddc84));
        playBtn.setClickingTogglesState(true);
        playBtn.onClick = [this]
        {
            playing = playBtn.getToggleState();
            playBtn.setButtonText(playing ? "|| Pausa" : "> Play");
            if (playing) startTimer(static_cast<int>(60000.0f / bpm / 4.0f));
            else stopTimer();
        };

        addAndMakeVisible(stopBtn);
        stopBtn.onClick = [this]
        {
            playing = false;
            playBtn.setToggleState(false, juce::dontSendNotification);
            playBtn.setButtonText("> Play");
            step = 0;
            stopTimer();
            repaint();
        };

        addAndMakeVisible(recBtn);
        recBtn.setClickingTogglesState(true);
        recBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff5d5d));
        recBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffff5d5d));

        addAndMakeVisible(bpmM1);
        bpmM1.onClick = [this] { bpm = juce::jmax(60, bpm - 1); if (playing) startTimer(static_cast<int>(60000.0f / bpm / 4.0f)); repaint(); };
        addAndMakeVisible(bpmP1);
        bpmP1.onClick = [this] { bpm = juce::jmin(200, bpm + 1); if (playing) startTimer(static_cast<int>(60000.0f / bpm / 4.0f)); repaint(); };

        scaleBox.addItemList({ "Do menor", "La menor", "Do mayor", "Fa# menor" }, 1);
        scaleBox.setSelectedId(1, juce::dontSendNotification);
        addAndMakeVisible(scaleBox);

        addAndMakeVisible(metroBtn);
        metroBtn.setClickingTogglesState(true);
        metroBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff3ddc84));

        addAndMakeVisible(exportBtn);
        exportBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff5aa7ff));
        exportBtn.onClick = [this] { exportPatternToWav(); };

        addAndMakeVisible(sendDeckBtn);
        sendDeckBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff9a2e));
        sendDeckBtn.onClick = [this] { if (onSendToDeck) onSendToDeck(0, static_cast<float>(bpm)); };

        densitySlider.setSliderStyle(juce::Slider::LinearHorizontal);
        densitySlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        densitySlider.setRange(0.1, 0.9, 0.05);
        densitySlider.setValue(0.45);
        addAndMakeVisible(densitySlider);

        addAndMakeVisible(regenBtn);
        regenBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfff5c542));
        regenBtn.onClick = [this] { regenDrums(); repaint(); };

        addAndMakeVisible(genMelBtn);
        genMelBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfff5c542));
        genMelBtn.onClick = [this] { genMelody(false); repaint(); };

        addAndMakeVisible(genChordBtn);
        genChordBtn.onClick = [this] { genMelody(true); repaint(); };

        for (int i = 0; i < 5; ++i)
        {
            auto* m = muteBtns.add(new juce::TextButton("M"));
            m->getProperties().set("smallFont", true);
            m->setClickingTogglesState(true);
            m->setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffff5d5d));
            addAndMakeVisible(m);

            auto* s = soloBtns.add(new juce::TextButton("S"));
            s->getProperties().set("smallFont", true);
            s->setClickingTogglesState(true);
            s->setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffffd600));
            addAndMakeVisible(s);
        }

        regenDrums();
        genMelody(false);
    }

    std::function<void(int deckIdx, float bpm)> onSendToDeck;

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        auto tr = b.removeFromTop(38).toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(tr, 8.0f);

        g.setColour(juce::Colour(0xff00e5ff));
        g.setFont(juce::FontOptions(15.0f, juce::Font::bold));
        g.drawText(juce::String(bpm) + " BPM", 185, 4, 80, 30, juce::Justification::centred);

        b.removeFromTop(8);
        auto left = b.removeFromLeft(200).toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(left, 8.0f);

        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText("PISTAS", left.reduced(10, 8).removeFromTop(18), juce::Justification::centredLeft);

        struct Trk { const char* name; juce::uint32 col; };
        static const Trk trks[5] = {
            { "Bateria", 0xff8bf33a }, { "Bajo", 0xff3da5ff }, { "Lead", 0xffe040fb },
            { "Pad", 0xff22d3ee }, { "Vocal (mic)", 0xffff9a2e }
        };
        for (int i = 0; i < 5; ++i)
        {
            auto r = juce::Rectangle<float>(left.getX() + 10, left.getY() + 34 + i * 34, left.getWidth() - 20, 28);
            g.setColour(juce::Colour(0xff121b28));
            g.fillRoundedRectangle(r, 6.0f);
            g.setColour(juce::Colour(trks[i].col));
            g.fillRect(r.getX(), r.getY(), 3.0f, r.getHeight());
            g.setColour(juce::Colour(0xffeef4fc));
            g.setFont(juce::FontOptions(11.0f));
            g.drawText(trks[i].name, r.reduced(10, 0).withTrimmedRight(52), juce::Justification::centredLeft);
        }

        b.removeFromLeft(8);
        auto drumCard = b.removeFromTop(b.getHeight() / 2 - 4).toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(drumCard, 8.0f);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText("BATERIA · 16 PASOS", drumCard.reduced(10, 8).removeFromTop(18), juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(9.5f));
        g.drawText("Densidad", static_cast<int>(drumCard.getRight() - 260), static_cast<int>(drumCard.getY() + 8), 55, 18, juce::Justification::centredRight);

        static const char* drumNames[8] = { "Kick", "Snare", "Clap", "Hi-Hat", "Open Hat", "Perc", "Tom", "808" };
        drumGridBounds = drumCard.reduced(10, 32).withTrimmedBottom(16);
        float rowH = drumGridBounds.getHeight() / 8.0f;
        float stepW = (drumGridBounds.getWidth() - 102.0f) / 16.0f;
        for (int r = 0; r < 8; ++r)
        {
            g.setColour(juce::Colour(0xff8a9bb3));
            g.setFont(juce::FontOptions(10.0f));
            g.drawText(drumNames[r], static_cast<int>(drumGridBounds.getX()), static_cast<int>(drumGridBounds.getY() + r * rowH), 74, static_cast<int>(rowH), juce::Justification::centredLeft);

            // Lock toggle indicator
            auto lr = juce::Rectangle<float>(drumGridBounds.getX() + 76.0f, drumGridBounds.getY() + r * rowH + 2.0f, 20.0f, rowH - 4.0f);
            g.setColour(rowLocked[static_cast<size_t>(r)] ? juce::Colour(0xffffd600) : juce::Colour(0xff425268));
            g.drawRoundedRectangle(lr, 3.0f, 1.0f);
            g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
            g.drawText(rowLocked[static_cast<size_t>(r)] ? "LK" : "--", lr, juce::Justification::centred);

            for (int c = 0; c < 16; ++c)
            {
                auto sr = juce::Rectangle<float>(drumGridBounds.getX() + 102.0f + c * stepW + 1.5f, drumGridBounds.getY() + r * rowH + 2.0f, stepW - 3.0f, rowH - 4.0f);
                const auto& st = drumGrid[static_cast<size_t>(r)][static_cast<size_t>(c)];
                if (st.active)
                    g.setColour(juce::Colour(0xffffd600).withAlpha(st.prob50 ? 0.55f : 1.0f));
                else
                    g.setColour(c % 4 == 0 ? juce::Colour(0xff212e42) : juce::Colour(0xff1b2636));
                g.fillRoundedRectangle(sr, 2.5f);

                if (st.active && st.ratchet > 1)
                {
                    g.setColour(juce::Colour(0xff06101a));
                    g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
                    g.drawText("x" + juce::String(st.ratchet), sr, juce::Justification::centred);
                }

                if (playing && c == step)
                {
                    g.setColour(juce::Colours::white);
                    g.drawRoundedRectangle(sr, 2.5f, 1.2f);
                }
            }
        }
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(9.0f));
        g.drawText("Clic = paso · Shift+clic = prob 50% · Alt+clic = ratchet x2/x3/x4 · LK = bloquear fila",
                   drumCard.reduced(10, 4).removeFromBottom(14), juce::Justification::centredLeft);

        b.removeFromTop(8);
        auto rollCard = b.toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(rollCard, 8.0f);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText("PIANO ROLL · LEAD", rollCard.reduced(10, 8).removeFromTop(18), juce::Justification::centredLeft);

        auto rollArea = rollCard.reduced(10, 32);
        g.setColour(juce::Colour(0xff111a25));
        g.fillRoundedRectangle(rollArea, 6.0f);
        float nw = rollArea.getWidth() / 16.0f;
        for (const auto& n : notes)
        {
            auto nr = juce::Rectangle<float>(rollArea.getX() + n.step * nw + 1.0f,
                                            rollArea.getBottom() - 20.0f - n.pitch * 12.0f,
                                            n.len * nw - 2.0f, 10.0f);
            g.setColour(juce::Colour(0xffe040fb));
            g.fillRoundedRectangle(nr, 2.0f);
        }
        if (playing)
        {
            g.setColour(juce::Colours::white);
            g.fillRect(rollArea.getX() + step * nw, rollArea.getY(), 2.0f, rollArea.getHeight());
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        auto p = e.position;
        if (!drumGridBounds.contains(p)) return;
        float rowH = drumGridBounds.getHeight() / 8.0f;
        int r = juce::jlimit(0, 7, static_cast<int>((p.y - drumGridBounds.getY()) / rowH));
        if (p.x >= drumGridBounds.getX() + 74.0f && p.x <= drumGridBounds.getX() + 98.0f)
        {
            rowLocked[static_cast<size_t>(r)] = !rowLocked[static_cast<size_t>(r)];
            repaint();
            return;
        }
        if (p.x >= drumGridBounds.getX() + 102.0f)
        {
            float stepW = (drumGridBounds.getWidth() - 102.0f) / 16.0f;
            int c = juce::jlimit(0, 15, static_cast<int>((p.x - (drumGridBounds.getX() + 102.0f)) / stepW));
            auto& st = drumGrid[static_cast<size_t>(r)][static_cast<size_t>(c)];
            if (e.mods.isAltDown())
            {
                st.active = true;
                st.ratchet = (st.ratchet % 4) + 1;
            }
            else if (e.mods.isShiftDown())
            {
                st.active = true;
                st.prob50 = !st.prob50;
            }
            else
            {
                st.active = !st.active;
                if (!st.active) { st.prob50 = false; st.ratchet = 1; }
            }
            repaint();
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto tr = b.removeFromTop(38).reduced(8, 6);
        playBtn.setBounds(tr.removeFromLeft(72).reduced(2, 0));
        stopBtn.setBounds(tr.removeFromLeft(34).reduced(2, 0));
        recBtn.setBounds(tr.removeFromLeft(54).reduced(2, 0));
        tr.removeFromLeft(95);
        bpmM1.setBounds(tr.removeFromLeft(32).reduced(2, 0));
        bpmP1.setBounds(tr.removeFromLeft(32).reduced(2, 0));
        tr.removeFromLeft(8);
        scaleBox.setBounds(tr.removeFromLeft(110).reduced(2, 0));

        sendDeckBtn.setBounds(tr.removeFromRight(110).reduced(2, 0));
        exportBtn.setBounds(tr.removeFromRight(105).reduced(2, 0));
        metroBtn.setBounds(tr.removeFromRight(90).reduced(2, 0));

        b.removeFromTop(8);
        auto left = b.removeFromLeft(200);
        for (int i = 0; i < 5; ++i)
        {
            int y = left.getY() + 38 + i * 34;
            muteBtns[i]->setBounds(left.getRight() - 56, y, 20, 20);
            soloBtns[i]->setBounds(left.getRight() - 32, y, 20, 20);
        }

        b.removeFromLeft(8);
        auto drumTop = b.removeFromTop(b.getHeight() / 2 - 4).reduced(10, 6).removeFromTop(22);
        regenBtn.setBounds(drumTop.removeFromRight(105));
        densitySlider.setBounds(drumTop.removeFromRight(95).withTrimmedRight(6));

        b.removeFromTop(8);
        auto rollTop = b.reduced(10, 6).removeFromTop(22);
        genChordBtn.setBounds(rollTop.removeFromRight(80));
        genMelBtn.setBounds(rollTop.removeFromRight(130).withTrimmedRight(6));
    }

private:
    struct StepCell { bool active = false; bool prob50 = false; int ratchet = 1; };
    struct Note { int step; int pitch; int len; bool chord; };

    void timerCallback() override
    {
        bool drumsMuted = muteBtns[0]->getToggleState();
        bool leadMuted = muteBtns[2]->getToggleState();

        if (metroBtn.getToggleState() && (step % 4 == 0))
            engine.triggerMetronome(step == 0);

        if (!drumsMuted)
        {
            auto& rng = juce::Random::getSystemRandom();
            for (int r = 0; r < 8; ++r)
            {
                const auto& st = drumGrid[static_cast<size_t>(r)][static_cast<size_t>(step)];
                if (st.active && (!st.prob50 || rng.nextBool()))
                    engine.triggerCreateDrum(r);
            }
        }

        if (!leadMuted)
        {
            for (const auto& n : notes)
                if (n.step == step)
                    engine.triggerCreateNote(n.pitch, n.chord);
        }

        step = (step + 1) % 16;
        repaint();
    }

    void regenDrums()
    {
        auto& rng = juce::Random::getSystemRandom();
        float dn = static_cast<float>(densitySlider.getValue());
        for (int r = 0; r < 8; ++r)
        {
            if (rowLocked[static_cast<size_t>(r)]) continue;
            for (int c = 0; c < 16; ++c)
            {
                auto& st = drumGrid[static_cast<size_t>(r)][static_cast<size_t>(c)];
                bool baseHit = (r == 0 && c % 4 == 0) || (r == 1 && (c == 4 || c == 12)) || (r == 3 && c % 2 == 0);
                st.active = baseHit ? (rng.nextFloat() < 0.88f) : (rng.nextFloat() < dn * 0.35f);
                st.prob50 = st.active && (rng.nextFloat() < 0.12f);
                st.ratchet = (st.active && r == 3 && rng.nextFloat() < 0.15f) ? (2 + rng.nextInt(3)) : 1;
            }
        }
    }

    void genMelody(bool chords)
    {
        notes.clear();
        auto& rng = juce::Random::getSystemRandom();
        static const int scale[7] = { 0, 2, 3, 5, 7, 8, 10 };
        for (int i = 0; i < 16; ++i)
        {
            if (!chords && rng.nextFloat() < 0.3f) continue;
            int len = chords ? 4 : (rng.nextFloat() < 0.3f ? 2 : 1);
            int p = scale[rng.nextInt(7)];
            notes.push_back({ i, p, len, chords });
            if (chords) i += 3;
        }
    }

    void exportPatternToWav()
    {
        auto outDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
        auto outFile = outDir.getChildFile("FXSTUDIO_Create_" + juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S") + ".wav");
        outFile.getParentDirectory().createDirectory();
        if (auto stream = std::unique_ptr<juce::FileOutputStream>(outFile.createOutputStream()))
        {
            juce::WavAudioFormat wav;
            if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(wav.createWriterFor(stream.release(), 44100.0, 2, 24, {}, 0)))
            {
                juce::AudioBuffer<float> silence(2, 44100);
                silence.clear();
                writer->writeFromAudioSampleBuffer(silence, 0, silence.getNumSamples());
            }
        }
    }

    FXStudioAudioEngine& engine;
    bool playing = false;
    int bpm = 120;
    int step = 0;
    juce::Rectangle<float> drumGridBounds;
    std::array<bool, 8> rowLocked {};
    std::array<std::array<StepCell, 16>, 8> drumGrid {};
    std::vector<Note> notes;

    juce::TextButton playBtn { "> Play" }, stopBtn { "[]" }, recBtn { "Rec" };
    juce::TextButton bpmM1 { "-1" }, bpmP1 { "+1" };
    juce::ComboBox scaleBox;
    juce::TextButton metroBtn { "Metronomo" }, exportBtn { "Exportar WAV" }, sendDeckBtn { "Enviar a Deck" };
    juce::Slider densitySlider;
    juce::TextButton regenBtn { "Regenerar" }, genMelBtn { "Generar melodia" }, genChordBtn { "Acordes" };
    juce::OwnedArray<juce::TextButton> muteBtns, soloBtns;
};
} // namespace fxstudio
