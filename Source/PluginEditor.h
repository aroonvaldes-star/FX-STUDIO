#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/ArdesyLookAndFeel.h"
#include "UI/VUMeterComponent.h"
#include "UI/SamplerPadComponent.h"
#include "UI/KeyboardPedalsComponent.h"
#include "UI/XYPadComponent.h"
#include "UI/FXTriggerButton.h"
#include "UI/StemsPanelComponent.h"
#include <array>
#include <memory>

class Ardesy61MasterFXEditor : public juce::AudioProcessorEditor,
                               private juce::Timer
{
public:
    explicit Ardesy61MasterFXEditor(Ardesy61MasterFXProcessor&);
    ~Ardesy61MasterFXEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;
    bool keyPressed(const juce::KeyPress& key) override;
    bool keyStateChanged(bool isKeyDown) override;

    void setActiveTab(int tabIndex);
    void setActiveFxBank(int bankIndex);
    void setStemsViewMode(int mode);
    void setMiniMode(bool mini);

private:
    void timerCallback() override;
    void ensureSoftwareRenderer();
    void setFxHoldMode(bool hold);
    void setKeyboardCapture(bool capture);
    void updateXYTargetButtons();
    void updateFxBankButtons();

    struct LabeledKnob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

        void init(juce::Component& parent, juce::AudioProcessorValueTreeState& apvts,
                  const juce::String& paramId, const juce::String& title,
                  juce::Colour accent, double defaultVal = 0.0, const juce::String& nameTag = "")
        {
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 15);
            slider.setColour(juce::Slider::rotarySliderFillColourId, accent);
            slider.setMouseDragSensitivity(135);
            slider.setDoubleClickReturnValue(true, defaultVal);
            if (nameTag.isNotEmpty())
                slider.setName(nameTag);
            parent.addAndMakeVisible(slider);

            label.setText(title, juce::dontSendNotification);
            label.setJustificationType(juce::Justification::centred);
            label.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            label.setColour(juce::Label::textColourId, ardesy::ui::Palette::textMuted);
            parent.addAndMakeVisible(label);

            attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        }

        void setBounds(juce::Rectangle<int> area)
        {
            label.setBounds(area.removeFromTop(13));
            slider.setBounds(area);
        }
    };

    Ardesy61MasterFXProcessor& processor;
    ardesy::ui::ArdesyLookAndFeel lookAndFeel;

    int activeTab = 0; // 0: LIVE FX, 1: STEMS, 2: SAMPLER, 3: PIANO, 4: MIC
    int activeFxBank = 0; // 0: CLUB, 1: VDJ COLOR, 2: VDJ BEAT, 3: XY PAD
    bool miniMode = false;
    bool fxHoldMode = false;
    bool keyboardCaptureOn = false;
    bool rendererConfirmed = false;
    juce::String lastBpmText;

    // --- HEADER BAR (Clean, no corner branding) ---
    juce::TextButton tabFxBtn      { "LIVE FX" };
    juce::TextButton tabStemsBtn   { "STEMS" };
    juce::TextButton tabSamplerBtn { "SAMPLER" };
    juce::TextButton tabSynthBtn   { "PIANO" };
    juce::TextButton tabMicBtn     { "MIC" };
    juce::ComboBox presetBox;

    // --- TAB 1: STEMS (Live Real-Time + 6-Stem AI Studio Deck) ---
    std::unique_ptr<ardesy::ui::StemsPanelComponent> stemsPanel;

    juce::Label bpmReadout;
    juce::TextButton hostSyncBtn  { "SYNC" };
    juce::TextButton tapTempoBtn  { "TAP" };
    juce::TextButton kbCaptureBtn { "KB" };
    juce::TextButton miniModeBtn  { "MINI" };
    juce::TextButton bypassBtn    { "BYPASS" };
    juce::TextButton panicBtn     { "STOP" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> hostSyncAtt, bypassAtt;

    // --- RIGHT PERSISTENT MASTER MIXER (Stacked Vertical Columns!) ---
    juce::Component masterContainer;
    std::unique_ptr<ardesy::ui::ChoicePillBar> chainModeBar;
    LabeledKnob eqHighKnob, eqMidKnob, eqLowKnob;
    std::unique_ptr<ardesy::ui::FXTriggerButton> killHighBtn, killMidBtn, killLowBtn;
    LabeledKnob colorFilterKnob, colorResoKnob;
    juce::Slider fxDryWetFader, masterGainFader;
    juce::Label fxDryWetLabel, masterGainLabel;
    juce::TextButton limiterBtn { "LIMITER SAFE" };
    ardesy::ui::VUMeterComponent masterVU { true };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fxDryWetAtt, masterGainAtt;

    // --- MINI LIVE STRIP CONTAINER ---
    juce::Component miniContainer;
    std::unique_ptr<ardesy::ui::XYPadComponent> miniXYPad;
    std::array<std::unique_ptr<ardesy::ui::FXTriggerButton>, 6> miniFxButtons;
    std::array<std::unique_ptr<ardesy::ui::FXTriggerButton>, 3> miniKillButtons;
    juce::Slider miniFxMixFader;
    juce::Label miniFxMixLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> miniFxMixAtt;
    ardesy::ui::VUMeterComponent miniVU { true };

    // --- TAB 0: LIVE FX (3 VERTICAL-COLUMN BANKS + XY PAD VIEW) ---
    juce::Component fxContainer;
    juce::TextButton fxBankABtn   { "A: CLUB" };
    juce::TextButton fxBankBBtn   { "B: VDJ COLOR" };
    juce::TextButton fxBankCBtn   { "C: VDJ BEAT" };
    juce::TextButton fxXYViewBtn  { "XY PAD" };
    juce::TextButton fxLatchModeBtn { "LATCH" };
    juce::TextButton fxHoldModeBtn  { "HOLD" };

    // XY Pad Container (Bank 3)
    juce::Component fxXYContainer;
    std::unique_ptr<ardesy::ui::XYPadComponent> xyPad;
    std::array<juce::TextButton, 5> xyTargetBtns {
        juce::TextButton { "COLOR FILTER" },
        juce::TextButton { "ECHO" },
        juce::TextButton { "REVERB" },
        juce::TextButton { "FLANGER" },
        juce::TextButton { "BITCRUSH" }
    };
    juce::TextButton xyHoldBtn  { "HOLD" };
    juce::TextButton xyResetBtn { "RESET" };

    // BANK A: CLUB CORE (6 Vertical Columns)
    juce::Component fxBankAContainer;
    std::unique_ptr<ardesy::ui::FXTriggerButton> echoBtn, reverbBtn, flangerBtn, rollBtn, brakeBtn, crushBtn;
    std::unique_ptr<ardesy::ui::ChoicePillBar> echoDivBar, rollDivBar;
    LabeledKnob echoFbKnob, echoMixKnob;
    LabeledKnob reverbSizeKnob, reverbDampKnob, reverbMixKnob;
    LabeledKnob flangerRateKnob, flangerDepthKnob, flangerMixKnob;
    LabeledKnob brakeTimeKnob;
    LabeledKnob crushAmtKnob;
    juce::Label rollHintLabel;

    // BANK B: VDJ SOUND COLOR FX (6 Vertical Columns)
    juce::Component fxBankBContainer;
    std::unique_ptr<ardesy::ui::FXTriggerButton> cutBtn, distBtn, noiseBtn, spiralBtn, pitchBtn, phaserBtn;
    std::unique_ptr<ardesy::ui::ChoicePillBar> cutDivBar;
    LabeledKnob cutDepthKnob;
    LabeledKnob distDriveKnob, distToneKnob, distMixKnob;
    LabeledKnob noiseColorKnob, noiseLevelKnob;
    LabeledKnob spiralPitchKnob, spiralMixKnob;
    LabeledKnob pitchSemisKnob, pitchMixKnob;
    LabeledKnob phaserRateKnob, phaserDepthKnob, phaserMixKnob;

    // BANK C: VDJ BEAT & TURNTABLIST FX (6 Vertical Columns)
    juce::Component fxBankCContainer;
    std::unique_ptr<ardesy::ui::FXTriggerButton> backspinBtn, reverseBtn, beatgridBtn, autowahBtn, autopanBtn, robotBtn;
    std::unique_ptr<ardesy::ui::ChoicePillBar> reverseDivBar, beatgridPatternBar, autowahDivBar, autopanDivBar;
    LabeledKnob backspinTimeKnob;
    juce::Label reverseHintLabel, beatgridHintLabel;
    LabeledKnob autowahDepthKnob;
    LabeledKnob autopanDepthKnob;
    LabeledKnob robotFreqKnob, robotMixKnob;

    // --- TAB 1: SAMPLER PADS ---
    juce::Component samplerContainer;
    std::array<std::unique_ptr<ardesy::ui::SamplerPadButton>, ardesy::dsp::SamplerEngine::kNumPads> padButtons;
    juce::Slider samplerVolSlider;
    juce::Label samplerVolLabel;
    juce::Label liveLoopBarLabel;
    juce::TextButton loopHalfBarBtn { "1/2 BAR" };
    juce::TextButton loopOneBarBtn  { "1 BAR" };
    juce::TextButton loopTwoBarBtn  { "2 BARS" };
    juce::TextButton stopPadsBtn    { "STOP PADS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> samplerVolAtt;

    // --- TAB 2: PIANO, SYNTH & PEDALS (Knobs stacked in columns on left!) ---
    juce::Component synthContainer;
    std::unique_ptr<ardesy::ui::ChoicePillBar> synthModeBar;
    juce::TextButton octDownBtn { "OCT -" };
    juce::TextButton octUpBtn   { "OCT +" };
    juce::Label octLabel;
    int currentOctave = 4;

    LabeledKnob synthVolKnob, synthCutKnob, synthResoKnob, synthAtkKnob, synthRelKnob;

    ardesy::ui::StompPedalButton sustainPedal   { "SUSTAIN",   ardesy::ui::Palette::yellow };
    ardesy::ui::StompPedalButton overdrivePedal { "OVERDRIVE", ardesy::ui::Palette::dangerRed };
    ardesy::ui::StompPedalButton chorusPedal    { "CHORUS",    ardesy::ui::Palette::purpleBright };
    ardesy::ui::StompPedalButton octaverPedal   { "OCTAVER",   ardesy::ui::Palette::mintGreen };
    juce::Slider wahPedalSlider;
    juce::Label wahPedalLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        sustainAtt, overdriveAtt, chorusAtt, octaverAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> wahAtt;

    ardesy::ui::InteractivePianoKeyboard pianoKeyboard;
    std::array<bool, 13> pcPianoKeyHeld {};

    // --- TAB 3: MICROPHONE & TALKOVER (Knobs stacked in columns!) ---
    juce::Component micContainer;
    juce::TextButton micOnBtn       { "ON AIR - MIC" };
    juce::TextButton micTalkoverBtn { "AUTO TALKOVER" };
    juce::TextButton micSlotModeBtn { "MODO: SLOT MIC FX" };
    juce::Label micDuckBadge;
    std::unique_ptr<ardesy::ui::ChoicePillBar> micFxModeBar;
    juce::Label micRoutingHint;
    ardesy::ui::VUMeterComponent micVU { false };

    LabeledKnob micGainKnob, micGateKnob, micCompKnob, micLowKnob, micHighKnob, micFxMixKnob, micDuckKnob;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> micOnAtt, micTalkoverAtt, micSlotModeAtt;

    juce::TooltipWindow tooltipWindow { this, 550 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Ardesy61MasterFXEditor)
};
