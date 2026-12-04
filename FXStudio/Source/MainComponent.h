#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "FXStudioTheme.h"
#include "FXStudioAudioEngine.h"
#include "MixView.h"
#include "SamplerView.h"
#include "CreateView.h"
#include "LibraryView.h"

class MainComponent : public juce::AudioAppComponent, private juce::Timer
{
public:
    MainComponent()
    {
        setLookAndFeel(&laf);
        setWantsKeyboardFocus(true);

        auto setupModeBtn = [this](juce::TextButton& b, int idx)
        {
            b.setRadioGroupId(1);
            b.setClickingTogglesState(true);
            b.getProperties().set("solidAccent", true);
            b.getProperties().set("boldText", true);
            b.setColour(juce::TextButton::buttonOnColourId, currentTheme.decks[0]);
            b.onClick = [this, idx] { setMode(idx); };
            addAndMakeVisible(b);
        };
        setupModeBtn(mixBtn, 0);
        setupModeBtn(samplerBtn, 1);
        setupModeBtn(createBtn, 2);
        setupModeBtn(libBtn, 3);
        mixBtn.setToggleState(true, juce::dontSendNotification);

        addAndMakeVisible(audioSettingsBtn);
        audioSettingsBtn.setClickingTogglesState(true);
        audioSettingsBtn.setToggleState(true, juce::dontSendNotification);
        audioSettingsBtn.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff3ddc84));
        audioSettingsBtn.onClick = [this] { showAudioSettings(); };

        addAndMakeVisible(postFaderBtn);
        postFaderBtn.setClickingTogglesState(true);
        postFaderBtn.setToggleState(true, juce::dontSendNotification);
        postFaderBtn.setColour(juce::TextButton::buttonOnColourId, currentTheme.decks[0]);

        addAndMakeVisible(lockBtn);
        lockBtn.setClickingTogglesState(true);
        lockBtn.setColour(juce::TextButton::buttonOnColourId, currentTheme.decks[0]);

        addAndMakeVisible(cleanFxBtn);
        cleanFxBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfff5c542));
        cleanFxBtn.onClick = [this] { mixView.cleanAllFX(); };

        addAndMakeVisible(themeBtn);
        themeBtn.onClick = [this] { toggleTheme(); };

        addAndMakeVisible(importFxBtn);
        importFxBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff5aa7ff));
        importFxBtn.onClick = [this] { importFxOrderJson(); };

        masterKnob.onChange = [this](float v) { audioEngine.masterVolume.store(v); };
        addAndMakeVisible(masterKnob);

        addAndMakeVisible(mixView);
        addChildComponent(samplerView);
        addChildComponent(createView);
        addChildComponent(libraryView);

        libraryView.onLoadToDeck = [this](int deckIdx, const juce::File& file, float bpm)
        {
            mixView.loadTrackToDeck(deckIdx, file, bpm);
            setMode(0);
            mixBtn.setToggleState(true, juce::dontSendNotification);
        };

        createView.onSendToDeck = [this](int deckIdx, float bpm)
        {
            mixView.loadTrackToDeck(deckIdx, juce::File(), bpm);
            setMode(0);
            mixBtn.setToggleState(true, juce::dontSendNotification);
        };

        setAudioChannels(0, 2);
        setSize(1480, 880);
        startTimerHz(10);
    }

    ~MainComponent() override
    {
        stopTimer();
        shutdownAudio();
        setLookAndFeel(nullptr);
    }

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override
    {
        audioEngine.prepare(sampleRate, samplesPerBlockExpected);
    }

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        if (bufferToFill.buffer == nullptr) return;
        juce::AudioBuffer<float> sub(bufferToFill.buffer->getArrayOfWritePointers(),
                                     bufferToFill.buffer->getNumChannels(),
                                     bufferToFill.startSample,
                                     bufferToFill.numSamples);
        audioEngine.process(sub);
    }

    void releaseResources() override {}

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (samplerView.handleKeyPress(key))
            return true;
        return false;
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(currentTheme.bg);

        auto header = getLocalBounds().removeFromTop(44).reduced(8, 4).toFloat();
        g.setColour(currentTheme.panel);
        g.fillRoundedRectangle(header, 8.0f);

        g.setColour(currentTheme.txt);
        g.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        g.drawText("FX STUDIO", 18, 6, 94, 32, juce::Justification::centredLeft);

        // Mode switcher pill container
        g.setColour(currentTheme.panel2);
        g.fillRoundedRectangle(114.0f, 8.0f, 334.0f, 28.0f, 6.0f);

        // Vertical separators aligned to actual button positions
        g.setColour(currentTheme.line);
        g.fillRect(452.0f, 12.0f, 1.0f, 20.0f);
        if (mixView.isVisible())
        {
            g.fillRect(754.0f, 12.0f, 1.0f, 20.0f);

            // Stat pill on right (.mixonly)
            auto stat = getLocalBounds().removeFromTop(44).reduced(12, 7).removeFromRight(235).toFloat();
            g.setColour(currentTheme.panel2);
            g.fillRoundedRectangle(stat, 6.0f);
            g.setColour(currentTheme.line);
            g.drawRoundedRectangle(stat, 6.0f, 1.0f);

            auto bpmRect = stat.withTrimmedLeft(48).withTrimmedRight(72);
            g.setColour(currentTheme.dim);
            g.setFont(juce::FontOptions(8.5f));
            g.drawText("MASTER", bpmRect.removeFromLeft(42), juce::Justification::centredRight);
            g.setColour(currentTheme.txt);
            g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
            g.drawText(juce::String(masterBpm, 1), bpmRect.removeFromLeft(44), juce::Justification::centred);
            g.setColour(currentTheme.dim);
            g.setFont(juce::FontOptions(8.5f));
            g.drawText("BPM", bpmRect, juce::Justification::centredLeft);

            auto cpuArea = stat.removeFromRight(68).reduced(6, 0);
            g.setColour(currentTheme.dim);
            g.setFont(juce::FontOptions(8.5f));
            g.drawText("CPU", cpuArea.removeFromLeft(22), juce::Justification::centredLeft);
            auto bar = cpuArea.withSizeKeepingCentre(cpuArea.getWidth(), 4.0f);
            g.setColour(juce::Colour(0xff1d2a3a));
            g.fillRoundedRectangle(bar, 2.0f);
            float cpu = juce::jlimit(0.05f, 1.0f, audioEngine.cpuLoad.load());
            g.setColour(currentTheme.decks[0]);
            g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * cpu), 2.0f);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(8);
        auto hdr = b.removeFromTop(36).reduced(0, 2);
        hdr.removeFromLeft(108);

        mixBtn.setBounds(hdr.removeFromLeft(78).reduced(2));
        samplerBtn.setBounds(hdr.removeFromLeft(98).reduced(2));
        createBtn.setBounds(hdr.removeFromLeft(66).reduced(2));
        libBtn.setBounds(hdr.removeFromLeft(88).reduced(2));
        hdr.removeFromLeft(12);

        audioSettingsBtn.setBounds(hdr.removeFromLeft(154).reduced(2));
        postFaderBtn.setBounds(hdr.removeFromLeft(82).reduced(2));
        lockBtn.setBounds(hdr.removeFromLeft(56).reduced(2));
        hdr.removeFromLeft(10);
        cleanFxBtn.setBounds(hdr.removeFromLeft(72).reduced(2));
        themeBtn.setBounds(hdr.removeFromLeft(72).reduced(2));
        importFxBtn.setBounds(hdr.removeFromLeft(118).reduced(2));

        auto statArea = hdr.removeFromRight(239);
        masterKnob.setBounds(statArea.removeFromLeft(44).reduced(2, 0));

        b.removeFromTop(6);
        mixView.setBounds(b);
        samplerView.setBounds(b);
        createView.setBounds(b);
        libraryView.setBounds(b);
    }

private:
    void timerCallback() override
    {
        repaint(getLocalBounds().removeFromTop(42));
    }

    void setMode(int m)
    {
        bool isMix = (m == 0);
        mixView.setVisible(isMix);
        samplerView.setVisible(m == 1);
        createView.setVisible(m == 2);
        libraryView.setVisible(m == 3);

        postFaderBtn.setVisible(isMix);
        cleanFxBtn.setVisible(isMix);
        importFxBtn.setVisible(isMix);
        masterKnob.setVisible(isMix);
        repaint();
    }

    void toggleTheme()
    {
        grayTheme = !grayTheme;
        currentTheme = grayTheme ? fxstudio::ThemeColors::gray() : fxstudio::ThemeColors::neon();
        laf.applyTheme(currentTheme);
        themeBtn.setButtonText(grayTheme ? "Neon" : "Grises");
        mixView.applyTheme(currentTheme);
        repaint();
    }

    void importFxOrderJson()
    {
        chooser = std::make_unique<juce::FileChooser>("Importar orden FX (.json)",
            juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*.json");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (!f.existsAsFile()) return;
                auto parsed = juce::JSON::parse(f);
                if (auto* arr = parsed.getArray())
                {
                    std::vector<int> order;
                    const auto& cat = fxstudio::getFXCatalog();
                    for (const auto& item : *arr)
                    {
                        if (item.isInt()) order.push_back(static_cast<int>(item));
                        else
                        {
                            auto name = item.toString();
                            for (int i = 0; i < static_cast<int>(cat.size()); ++i)
                                if (name.equalsIgnoreCase(cat[static_cast<size_t>(i)].name)) { order.push_back(i); break; }
                        }
                    }
                    if (!order.empty()) mixView.applyFxOrderToAll(order);
                }
            });
    }

    void showAudioSettings()
    {
        audioSettingsBtn.setToggleState(true, juce::dontSendNotification);
        auto* selector = new juce::AudioDeviceSelectorComponent(
            deviceManager, 0, 2, 2, 4, true, true, true, false);
        selector->setSize(500, 420);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned(selector);
        o.dialogTitle = "Audio / MIDI (PipeWire / ALSA)";
        o.dialogBackgroundColour = currentTheme.panel;
        o.escapeKeyTriggersCloseButton = true;
        o.launchAsync();
    }

    float masterBpm = 128.0f;
    bool grayTheme = false;
    fxstudio::ThemeColors currentTheme = fxstudio::ThemeColors::neon();
    fxstudio::FXStudioLookAndFeel laf;
    fxstudio::FXStudioAudioEngine audioEngine;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::TextButton mixBtn { "Mezclar" };
    juce::TextButton samplerBtn { "Sampler 8x8" };
    juce::TextButton createBtn { "Crear" };
    juce::TextButton libBtn { "Biblioteca" };

    juce::TextButton audioSettingsBtn { "Audio: PipeWire 48k · 5 ms" };
    juce::TextButton postFaderBtn { "Post-Fader" };
    juce::TextButton lockBtn { "Lock" };
    juce::TextButton cleanFxBtn { "CleanFX" };
    juce::TextButton themeBtn { "Grises" };
    juce::TextButton importFxBtn { "Importar orden FX" };

    fxstudio::FXKnob masterKnob { "MASTER", juce::Colour(0xff3ddc84), 0.85f };

    fxstudio::MixView mixView { masterBpm, audioEngine };
    fxstudio::SamplerView samplerView { audioEngine };
    fxstudio::CreateView createView { audioEngine };
    fxstudio::LibraryView libraryView;
};
