#pragma once
#include "FXStudioTheme.h"
#include "FXStudioAudioEngine.h"
#include <array>

namespace fxstudio
{
class SamplerPad : public juce::Component
{
public:
    SamplerPad(int idx, const juce::String& nameText, const juce::String& typeText,
               const juce::String& keyText, juce::Colour col)
        : padIdx(idx), padName(nameText), padType(typeText), keyHint(keyText), accent(col)
    {}

    std::function<void(int)> onTrigger;
    std::function<void(int)> onRelease;
    std::function<void(int)> onLoadFile;

    void setCustomName(const juce::String& n) { padName = n; repaint(); }
    void triggerVisual() { hitAlpha = 1.0f; repaint(); }

    void decay()
    {
        if (hitAlpha > 0.01f)
        {
            hitAlpha *= 0.84f;
            if (hitAlpha < 0.02f) hitAlpha = 0.0f;
            repaint();
        }
    }

    void stop() { hitAlpha = 0.0f; repaint(); }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto bg = juce::Colour(0xff0c121b).interpolatedWith(accent.withAlpha(0.38f), hitAlpha);
        g.setColour(bg);
        g.fillRoundedRectangle(b, 6.0f);

        g.setColour(hitAlpha > 0.1f ? accent : juce::Colour(0xff223044));
        g.drawRoundedRectangle(b, 6.0f, 1.0f);

        g.setColour(accent);
        g.fillRect(b.getX() + 3.0f, b.getY(), b.getWidth() - 6.0f, 2.5f);

        auto r = getLocalBounds().reduced(6, 5);
        g.setColour(juce::Colour(0xffeef4fc));
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText(padName, r.removeFromTop(16), juce::Justification::centredLeft, true);

        auto bot = r.removeFromBottom(14);
        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(9.0f));
        g.drawText(padType, bot, juce::Justification::centredLeft);

        if (keyHint.isNotEmpty())
        {
            g.setColour(accent);
            g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
            g.drawText(keyHint, bot, juce::Justification::centredRight);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isRightButtonDown())
        {
            if (onLoadFile) onLoadFile(padIdx);
            return;
        }
        triggerVisual();
        if (onTrigger) onTrigger(padIdx);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!e.mods.isRightButtonDown() && onRelease)
            onRelease(padIdx);
    }

private:
    int padIdx;
    juce::String padName, padType, keyHint;
    juce::Colour accent;
    float hitAlpha = 0.0f;
};

class SamplerView : public juce::Component, private juce::Timer
{
public:
    SamplerView(FXStudioAudioEngine& eng) : engine(eng)
    {
        addAndMakeVisible(bankA); bankA.setRadioGroupId(10); bankA.setToggleState(true, juce::dontSendNotification);
        addAndMakeVisible(bankB); bankB.setRadioGroupId(10);
        addAndMakeVisible(bankC); bankC.setRadioGroupId(10);
        addAndMakeVisible(bankD); bankD.setRadioGroupId(10);

        addAndMakeVisible(oneShotBtn); oneShotBtn.setRadioGroupId(11); oneShotBtn.setToggleState(true, juce::dontSendNotification);
        addAndMakeVisible(loopBtn);    loopBtn.setRadioGroupId(11);
        addAndMakeVisible(gateBtn);    gateBtn.setRadioGroupId(11);
        oneShotBtn.onClick = [this] { playMode = 0; };
        loopBtn.onClick    = [this] { playMode = 1; };
        gateBtn.onClick    = [this] { playMode = 2; };

        addAndMakeVisible(quantBtn); quantBtn.setClickingTogglesState(true);
        quantBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff3ddc84));
        addAndMakeVisible(stopAllBtn);
        stopAllBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff5d5d));
        stopAllBtn.onClick = [this]
        {
            engine.stopAllPads();
            for (auto* p : pads) p->stop();
        };

        struct RowDef { const char* cat; juce::uint32 col; std::array<const char*, 8> keys; };
        static const std::array<RowDef, 8> rows = {{
            { "Kick",       0xff22d3ee, { "1","2","3","4","5","6","7","8" } },
            { "Snare",      0xff3da5ff, { "Q","W","E","R","T","Y","U","I" } },
            { "Hat / Clap", 0xff8bf33a, { "A","S","D","F","G","H","J","K" } },
            { "Bass / 808", 0xffff9a2e, { "Z","X","C","V","B","N","M","," } },
            { "Synth Loop", 0xffe040fb, { "","","","","","","","" } },
            { "Vocal Chop", 0xffff5d8f, { "","","","","","","","" } },
            { "Perc Loop",  0xffffd23f, { "","","","","","","","" } },
            { "FX / Riser", 0xfff5c542, { "NP1","NP2","NP3","NP4","NP5","NP6","NP7","NP8" } }
        }};

        for (int r = 0; r < 8; ++r)
        {
            for (int c = 0; c < 8; ++c)
            {
                int idx = r * 8 + c;
                auto* p = pads.add(new SamplerPad(
                    idx,
                    juce::String(rows[static_cast<size_t>(r)].cat) + " " + juce::String(c + 1),
                    r < 4 ? "1-Shot" : "Loop",
                    rows[static_cast<size_t>(r)].keys[static_cast<size_t>(c)],
                    juce::Colour(rows[static_cast<size_t>(r)].col)));
                p->onTrigger  = [this](int i) { engine.triggerPad(i, playMode); };
                p->onRelease  = [this](int i) { engine.releasePad(i); };
                p->onLoadFile = [this](int i) { choosePadFile(i); };
                addAndMakeVisible(p);
            }
        }
        startTimerHz(30);
    }

    bool handleKeyPress(const juce::KeyPress& key)
    {
        if (!isVisible()) return false;
        auto ch = juce::CharacterFunctions::toUpperCase(key.getTextCharacter());
        static const char* row0 = "12345678";
        static const char* row1 = "QWERTYUI";
        static const char* row2 = "ASDFGHJK";
        static const char* row3 = "ZXCVBNM,";
        int idx = -1;
        for (int c = 0; c < 8; ++c)
        {
            if (ch == row0[c]) idx = c;
            else if (ch == row1[c]) idx = 8 + c;
            else if (ch == row2[c]) idx = 16 + c;
            else if (ch == row3[c]) idx = 24 + c;
        }
        int kc = key.getKeyCode();
        if (kc >= juce::KeyPress::numberPad1 && kc <= juce::KeyPress::numberPad8)
            idx = 56 + (kc - juce::KeyPress::numberPad1);

        if (idx >= 0 && idx < pads.size())
        {
            pads[idx]->triggerVisual();
            engine.triggerPad(idx, playMode);
            return true;
        }
        return false;
    }

    void paint(juce::Graphics& g) override
    {
        auto bar = getLocalBounds().removeFromTop(36).toFloat();
        g.setColour(juce::Colour(0xff0c121b));
        g.fillRoundedRectangle(bar, 8.0f);

        g.setColour(juce::Colour(0xff00e5ff));
        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        g.drawText("SAMPLER 8x8", bar.reduced(12, 0), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto bar = b.removeFromTop(36).reduced(8, 6);
        bar.removeFromLeft(110);
        bankA.setBounds(bar.removeFromLeft(66).reduced(2, 0));
        bankB.setBounds(bar.removeFromLeft(66).reduced(2, 0));
        bankC.setBounds(bar.removeFromLeft(66).reduced(2, 0));
        bankD.setBounds(bar.removeFromLeft(66).reduced(2, 0));
        bar.removeFromLeft(12);
        oneShotBtn.setBounds(bar.removeFromLeft(74).reduced(2, 0));
        loopBtn.setBounds(bar.removeFromLeft(56).reduced(2, 0));
        gateBtn.setBounds(bar.removeFromLeft(56).reduced(2, 0));

        stopAllBtn.setBounds(bar.removeFromRight(80).reduced(2, 0));
        quantBtn.setBounds(bar.removeFromRight(100).reduced(2, 0));

        b.removeFromTop(8);
        int pw = (b.getWidth() - 7 * 6) / 8;
        int ph = (b.getHeight() - 7 * 6) / 8;
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c)
                pads[r * 8 + c]->setBounds(c * (pw + 6), b.getY() + r * (ph + 6), pw, ph);
    }

private:
    void choosePadFile(int padIdx)
    {
        chooser = std::make_unique<juce::FileChooser>("Cargar sample en Pad " + juce::String(padIdx + 1),
            juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.ogg;*.aiff");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, padIdx](const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f.existsAsFile() && engine.loadPadFile(padIdx, f))
                    pads[padIdx]->setCustomName(f.getFileNameWithoutExtension());
            });
    }

    void timerCallback() override
    {
        for (auto* p : pads) p->decay();
    }

    FXStudioAudioEngine& engine;
    int playMode = 0; // 0=OneShot, 1=Loop, 2=Gate
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton bankA { "Banco A" }, bankB { "Banco B" }, bankC { "Banco C" }, bankD { "Banco D" };
    juce::TextButton oneShotBtn { "One-Shot" }, loopBtn { "Loop" }, gateBtn { "Gate" };
    juce::TextButton quantBtn { "Quantize 1/16" }, stopAllBtn { "Stop All" };
    juce::OwnedArray<SamplerPad> pads;
};
} // namespace fxstudio
