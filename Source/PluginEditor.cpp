#include "PluginEditor.h"

using namespace ardesy::ui;

namespace
{
void setupToggle(juce::Component& parent, juce::TextButton& btn, juce::Colour onCol)
{
    btn.setClickingTogglesState(true);
    btn.setColour(juce::TextButton::buttonOnColourId, onCol);
    btn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    parent.addAndMakeVisible(btn);
}

void drawModuleCard(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title = "",
                    juce::Colour accentBar = Palette::panelBorder)
{
    auto f = bounds.toFloat().reduced(2.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(f, 6.0f);
    g.setColour(Palette::panelBorder);
    g.drawRoundedRectangle(f, 6.0f, 1.0f);

    if (title.isNotEmpty())
    {
        auto header = f.removeFromTop(21.0f);
        g.setColour(Palette::panelHeader);
        g.fillRoundedRectangle(header, 5.5f);

        g.setColour(accentBar);
        g.fillRoundedRectangle(header.getX() + 5.0f, header.getCentreY() - 4.5f, 2.5f, 9.0f, 1.0f);

        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.drawText(title, header.withTrimmedLeft(12.0f).withTrimmedRight(6.0f), juce::Justification::centredLeft);
    }
}
} // namespace

Ardesy61MasterFXEditor::Ardesy61MasterFXEditor(Ardesy61MasterFXProcessor& p)
    : AudioProcessorEditor(&p),
      processor(p),
      pianoKeyboard(p.getSynthPiano())
{
    juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
    setLookAndFeel(&lookAndFeel);
    setOpaque(true);

    keyboardCaptureOn = (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone);
    setWantsKeyboardFocus(keyboardCaptureOn);

    auto& apvts = processor.getAPVTS();

    // =========================================================================
    // HEADER BAR (Clean, no corner brand text)
    // =========================================================================
    for (auto* b : { &tabFxBtn, &tabStemsBtn, &tabSamplerBtn, &tabSynthBtn, &tabMicBtn })
    {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible(b);
    }
    tabFxBtn.onClick      = [this] { if (miniMode) setMiniMode(false); setActiveTab(0); };
    tabStemsBtn.onClick   = [this] { if (miniMode) setMiniMode(false); setActiveTab(1); };
    tabSamplerBtn.onClick = [this] { if (miniMode) setMiniMode(false); setActiveTab(2); };
    tabSynthBtn.onClick   = [this] { if (miniMode) setMiniMode(false); setActiveTab(3); };
    tabMicBtn.onClick     = [this] { if (miniMode) setMiniMode(false); setActiveTab(4); };

    for (int i = 0; i < Ardesy61MasterFXProcessor::kNumPresets; ++i)
        presetBox.addItem(processor.getProgramName(i), i + 1);
    presetBox.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
            processor.setCurrentProgram(idx);
    };
    addAndMakeVisible(presetBox);

    bpmReadout.setText("128.0 BPM", juce::dontSendNotification);
    bpmReadout.setJustificationType(juce::Justification::centred);
    bpmReadout.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    bpmReadout.setColour(juce::Label::textColourId, Palette::yellow);
    addAndMakeVisible(bpmReadout);

    setupToggle(*this, hostSyncBtn, Palette::cyan);
    hostSyncAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "hostSync", hostSyncBtn);

    tapTempoBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    tapTempoBtn.onClick = [this] { processor.registerTapTempo(); };
    addAndMakeVisible(tapTempoBtn);

    kbCaptureBtn.setClickingTogglesState(true);
    kbCaptureBtn.setToggleState(keyboardCaptureOn, juce::dontSendNotification);
    kbCaptureBtn.setColour(juce::TextButton::buttonOnColourId, Palette::purple);
    kbCaptureBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    kbCaptureBtn.setTooltip("Activar/Desactivar atajos de teclado (OFF por defecto para no interferir con Virtual DJ/Audacity)");
    kbCaptureBtn.onClick = [this] { setKeyboardCapture(kbCaptureBtn.getToggleState()); };
    addAndMakeVisible(kbCaptureBtn);

    miniModeBtn.setClickingTogglesState(true);
    miniModeBtn.setColour(juce::TextButton::buttonOnColourId, Palette::yellow);
    miniModeBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    miniModeBtn.setTooltip("Alternar barra compacta MINI");
    miniModeBtn.onClick = [this] { setMiniMode(miniModeBtn.getToggleState()); };
    addAndMakeVisible(miniModeBtn);

    setupToggle(*this, bypassBtn, Palette::yellow);
    bypassBtn.setTooltip("True Bypass: deja pasar el audio sin procesar");
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "bypass", bypassBtn);

    panicBtn.setColour(juce::TextButton::buttonColourId, Palette::dangerRed);
    panicBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    panicBtn.setTooltip("STOP: apaga todos los efectos, colas, pads y notas");
    panicBtn.onClick = [this] { processor.panicStopAll(); };
    addAndMakeVisible(panicBtn);

    // =========================================================================
    // RIGHT PERSISTENT MASTER MIXER (Vertical Column Stacks!)
    // =========================================================================
    addAndMakeVisible(masterContainer);

    chainModeBar = std::make_unique<ChoicePillBar>(apvts, "chainMode",
        juce::StringArray { "INSERT", "SEND VDJ" }, Palette::cyan);
    chainModeBar->setTooltip("INSERT: procesa todo en linea | SEND VDJ: suma solo FX sin alterar efectos activos de Virtual DJ");
    masterContainer.addAndMakeVisible(*chainModeBar);

    eqHighKnob.init(masterContainer, apvts, "eqHigh", "HIGH", Palette::purpleBright, 0.0);
    eqMidKnob.init(masterContainer, apvts, "eqMid", "MID", Palette::purple, 0.0);
    eqLowKnob.init(masterContainer, apvts, "eqLow", "LOW", Palette::yellow, 0.0);

    killHighBtn = std::make_unique<FXTriggerButton>(apvts, "killHigh", "K-HI", Palette::dangerRed, "C");
    killMidBtn  = std::make_unique<FXTriggerButton>(apvts, "killMid",  "K-MD", Palette::dangerRed, "X");
    killLowBtn  = std::make_unique<FXTriggerButton>(apvts, "killLow",  "K-LO", Palette::dangerRed, "Z");
    masterContainer.addAndMakeVisible(*killHighBtn);
    masterContainer.addAndMakeVisible(*killMidBtn);
    masterContainer.addAndMakeVisible(*killLowBtn);

    colorFilterKnob.init(masterContainer, apvts, "colorFilter", "FILTER", Palette::cyan, 0.0, "colorFilter");
    colorResoKnob.init(masterContainer, apvts, "colorReso", "RESO", Palette::purpleBright, 0.25);

    fxDryWetFader.setSliderStyle(juce::Slider::LinearVertical);
    fxDryWetFader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 44, 15);
    fxDryWetFader.setColour(juce::Slider::trackColourId, Palette::purple);
    fxDryWetFader.setDoubleClickReturnValue(true, 1.0);
    masterContainer.addAndMakeVisible(fxDryWetFader);
    fxDryWetAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "fxDryWet", fxDryWetFader);

    fxDryWetLabel.setText("FX", juce::dontSendNotification);
    fxDryWetLabel.setJustificationType(juce::Justification::centred);
    fxDryWetLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    fxDryWetLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    masterContainer.addAndMakeVisible(fxDryWetLabel);

    masterGainFader.setSliderStyle(juce::Slider::LinearVertical);
    masterGainFader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 44, 15);
    masterGainFader.setColour(juce::Slider::trackColourId, Palette::yellow);
    masterGainFader.setDoubleClickReturnValue(true, 0.0);
    masterContainer.addAndMakeVisible(masterGainFader);
    masterGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "masterGain", masterGainFader);

    masterGainLabel.setText("OUT", juce::dontSendNotification);
    masterGainLabel.setJustificationType(juce::Justification::centred);
    masterGainLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    masterGainLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    masterContainer.addAndMakeVisible(masterGainLabel);

    setupToggle(masterContainer, limiterBtn, Palette::mintGreen);
    limiterAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "limiterOn", limiterBtn);

    masterContainer.addAndMakeVisible(masterVU);

    // =========================================================================
    // MINI LIVE STRIP CONTAINER
    // =========================================================================
    addChildComponent(miniContainer);

    miniXYPad = std::make_unique<XYPadComponent>(apvts);
    miniXYPad->setTarget(XYPadComponent::TargetFilter);
    miniXYPad->setHoldMode(true);
    miniContainer.addAndMakeVisible(*miniXYPad);

    struct MiniFxSpec { const char* id; const char* title; juce::Colour col; const char* key; };
    const std::array<MiniFxSpec, 6> miniSpecs {{
        { "echoOn",    "ECHO",        Palette::purple,    "1" },
        { "reverbOn",  "REVERB",      Palette::cyan,      "2" },
        { "flangerOn", "FLANGER",     Palette::mintGreen, "3" },
        { "rollOn",    "ROLL",        Palette::yellow,    "4" },
        { "brakeOn",   "VINYL BRAKE", Palette::dangerRed, "5" },
        { "crushOn",   "BITCRUSH",    Palette::yellow,    "6" }
    }};
    for (size_t i = 0; i < 6; ++i)
    {
        miniFxButtons[i] = std::make_unique<FXTriggerButton>(apvts, miniSpecs[i].id, miniSpecs[i].title, miniSpecs[i].col, miniSpecs[i].key);
        miniContainer.addAndMakeVisible(*miniFxButtons[i]);
    }

    miniKillButtons[0] = std::make_unique<FXTriggerButton>(apvts, "killHigh", "KILL HIGH", Palette::dangerRed, "C");
    miniKillButtons[1] = std::make_unique<FXTriggerButton>(apvts, "killMid",  "KILL MID",  Palette::dangerRed, "X");
    miniKillButtons[2] = std::make_unique<FXTriggerButton>(apvts, "killLow",  "KILL LOW",  Palette::dangerRed, "Z");
    for (auto& k : miniKillButtons)
        miniContainer.addAndMakeVisible(*k);

    miniFxMixFader.setSliderStyle(juce::Slider::LinearVertical);
    miniFxMixFader.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 44, 15);
    miniFxMixFader.setColour(juce::Slider::trackColourId, Palette::purple);
    miniFxMixFader.setDoubleClickReturnValue(true, 1.0);
    miniContainer.addAndMakeVisible(miniFxMixFader);
    miniFxMixAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "fxDryWet", miniFxMixFader);

    miniFxMixLabel.setText("FX MIX", juce::dontSendNotification);
    miniFxMixLabel.setJustificationType(juce::Justification::centred);
    miniFxMixLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    miniFxMixLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    miniContainer.addAndMakeVisible(miniFxMixLabel);

    miniContainer.addAndMakeVisible(miniVU);

    // =========================================================================
    // TAB 0: LIVE FX (3 VERTICAL-COLUMN BANKS + XY PAD VIEW)
    // =========================================================================
    addAndMakeVisible(fxContainer);

    for (auto* b : { &fxBankABtn, &fxBankBBtn, &fxBankCBtn, &fxXYViewBtn, &fxLatchModeBtn, &fxHoldModeBtn })
    {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        fxContainer.addAndMakeVisible(b);
    }
    fxBankABtn.onClick     = [this] { setActiveFxBank(0); };
    fxBankBBtn.onClick     = [this] { setActiveFxBank(1); };
    fxBankCBtn.onClick     = [this] { setActiveFxBank(2); };
    fxXYViewBtn.onClick    = [this] { setActiveFxBank(3); };
    fxLatchModeBtn.onClick = [this] { setFxHoldMode(false); };
    fxHoldModeBtn.onClick  = [this] { setFxHoldMode(true); };

    fxContainer.addAndMakeVisible(fxBankAContainer);
    fxContainer.addChildComponent(fxBankBContainer);
    fxContainer.addChildComponent(fxBankCContainer);
    fxContainer.addChildComponent(fxXYContainer);

    // --- XY PAD VIEW ---
    xyPad = std::make_unique<XYPadComponent>(apvts);
    fxXYContainer.addAndMakeVisible(*xyPad);
    for (size_t i = 0; i < xyTargetBtns.size(); ++i)
    {
        xyTargetBtns[i].setMouseCursor(juce::MouseCursor::PointingHandCursor);
        xyTargetBtns[i].onClick = [this, i]
        {
            xyPad->setTarget(static_cast<XYPadComponent::Target>(i));
            updateXYTargetButtons();
        };
        fxXYContainer.addAndMakeVisible(xyTargetBtns[i]);
    }
    updateXYTargetButtons();

    xyHoldBtn.setClickingTogglesState(true);
    xyHoldBtn.setToggleState(true, juce::dontSendNotification);
    xyHoldBtn.setColour(juce::TextButton::buttonOnColourId, Palette::cyan);
    xyHoldBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    xyHoldBtn.onClick = [this]
    {
        const bool hold = xyHoldBtn.getToggleState();
        xyPad->setHoldMode(hold);
        xyHoldBtn.setButtonText(hold ? "HOLD" : "LOCK");
    };
    fxXYContainer.addAndMakeVisible(xyHoldBtn);

    xyResetBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    xyResetBtn.onClick = [this]
    {
        if (auto* param = processor.getAPVTS().getParameter("colorFilter")) param->setValueNotifyingHost(param->convertTo0to1(0.0f));
        if (auto* param = processor.getAPVTS().getParameter("colorReso"))   param->setValueNotifyingHost(param->convertTo0to1(0.25f));
        xyPad->syncFromParameters();
        xyPad->repaint();
    };
    fxXYContainer.addAndMakeVisible(xyResetBtn);

    // --- BANK A: CLUB CORE (6 Vertical Channel Columns) ---
    echoBtn    = std::make_unique<FXTriggerButton>(apvts, "echoOn",    "ECHO",    Palette::purple,    "1");
    reverbBtn  = std::make_unique<FXTriggerButton>(apvts, "reverbOn",  "REVERB",  Palette::cyan,      "2");
    flangerBtn = std::make_unique<FXTriggerButton>(apvts, "flangerOn", "FLANGER", Palette::mintGreen, "3");
    rollBtn    = std::make_unique<FXTriggerButton>(apvts, "rollOn",    "ROLL",    Palette::yellow,    "4");
    brakeBtn   = std::make_unique<FXTriggerButton>(apvts, "brakeOn",   "BRAKE",   Palette::dangerRed, "5");
    crushBtn   = std::make_unique<FXTriggerButton>(apvts, "crushOn",   "CRUSH",   Palette::yellow,    "6");

    for (auto* b : { echoBtn.get(), reverbBtn.get(), flangerBtn.get(), rollBtn.get(), brakeBtn.get(), crushBtn.get() })
        fxBankAContainer.addAndMakeVisible(*b);

    echoDivBar = std::make_unique<ChoicePillBar>(apvts, "echoDiv",
        juce::StringArray { "1/8", "1/4", "3/8", "1/2", "3/4", "1/1" }, Palette::purple, 2);
    fxBankAContainer.addAndMakeVisible(*echoDivBar);
    echoFbKnob.init(fxBankAContainer, apvts, "echoFeedback", "FEEDBACK", Palette::purpleBright, 0.55);
    echoMixKnob.init(fxBankAContainer, apvts, "echoMix", "MIX", Palette::yellow, 0.48);

    reverbSizeKnob.init(fxBankAContainer, apvts, "reverbSize", "SIZE", Palette::cyan, 0.68);
    reverbDampKnob.init(fxBankAContainer, apvts, "reverbDamp", "DAMP", Palette::purpleBright, 0.38);
    reverbMixKnob.init(fxBankAContainer, apvts, "reverbMix", "MIX", Palette::yellow, 0.36);

    flangerRateKnob.init(fxBankAContainer, apvts, "flangerRate", "RATE", Palette::mintGreen, 0.35);
    flangerDepthKnob.init(fxBankAContainer, apvts, "flangerDepth", "DEPTH", Palette::purpleBright, 0.72);
    flangerMixKnob.init(fxBankAContainer, apvts, "flangerMix", "MIX", Palette::yellow, 0.55);

    rollDivBar = std::make_unique<ChoicePillBar>(apvts, "rollDiv",
        juce::StringArray { "1/16", "1/8", "1/4", "1/2", "1/1" }, Palette::yellow, 5);
    fxBankAContainer.addAndMakeVisible(*rollDivBar);

    rollHintLabel.setText("Beat\nStutter", juce::dontSendNotification);
    rollHintLabel.setJustificationType(juce::Justification::centred);
    rollHintLabel.setFont(juce::FontOptions(9.5f));
    rollHintLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    fxBankAContainer.addAndMakeVisible(rollHintLabel);

    brakeTimeKnob.init(fxBankAContainer, apvts, "brakeTime", "TIME", Palette::dangerRed, 0.95);
    crushAmtKnob.init(fxBankAContainer, apvts, "crushAmount", "CRUSH", Palette::yellow, 0.55);

    // --- BANK B: VDJ SOUND COLOR FX (6 Vertical Channel Columns) ---
    cutBtn    = std::make_unique<FXTriggerButton>(apvts, "cutOn",    "CUT",    Palette::yellow);
    distBtn   = std::make_unique<FXTriggerButton>(apvts, "distOn",   "DIST",   Palette::dangerRed);
    noiseBtn  = std::make_unique<FXTriggerButton>(apvts, "noiseOn",  "NOISE",  Palette::cyan);
    spiralBtn = std::make_unique<FXTriggerButton>(apvts, "spiralOn", "SPIRAL", Palette::purple);
    pitchBtn  = std::make_unique<FXTriggerButton>(apvts, "pitchOn",  "PITCH",  Palette::mintGreen);
    phaserBtn = std::make_unique<FXTriggerButton>(apvts, "phaserOn", "PHASER", Palette::purpleBright);

    for (auto* b : { cutBtn.get(), distBtn.get(), noiseBtn.get(), spiralBtn.get(), pitchBtn.get(), phaserBtn.get() })
        fxBankBContainer.addAndMakeVisible(*b);

    cutDivBar = std::make_unique<ChoicePillBar>(apvts, "cutDiv",
        juce::StringArray { "1/16", "1/8", "1/4", "1/2" }, Palette::yellow, 2);
    fxBankBContainer.addAndMakeVisible(*cutDivBar);
    cutDepthKnob.init(fxBankBContainer, apvts, "cutDepth", "DEPTH", Palette::yellow, 0.90);

    distDriveKnob.init(fxBankBContainer, apvts, "distDrive", "DRIVE", Palette::dangerRed, 0.60);
    distToneKnob.init(fxBankBContainer, apvts, "distTone", "TONE", Palette::yellow, 0.65);
    distMixKnob.init(fxBankBContainer, apvts, "distMix", "MIX", Palette::purpleBright, 0.70);

    noiseColorKnob.init(fxBankBContainer, apvts, "noiseColor", "SWEEP", Palette::cyan, 0.35, "colorFilter");
    noiseLevelKnob.init(fxBankBContainer, apvts, "noiseLevel", "LEVEL", Palette::yellow, 0.35);

    spiralPitchKnob.init(fxBankBContainer, apvts, "spiralPitch", "PITCH", Palette::purpleBright, 5.0);
    spiralMixKnob.init(fxBankBContainer, apvts, "spiralMix", "MIX", Palette::cyan, 0.50);

    pitchSemisKnob.init(fxBankBContainer, apvts, "pitchSemis", "SEMITONES", Palette::mintGreen, 0.0);
    pitchMixKnob.init(fxBankBContainer, apvts, "pitchMix", "MIX", Palette::yellow, 1.0);

    phaserRateKnob.init(fxBankBContainer, apvts, "phaserRate", "RATE", Palette::purpleBright, 0.45);
    phaserDepthKnob.init(fxBankBContainer, apvts, "phaserDepth", "DEPTH", Palette::cyan, 0.75);
    phaserMixKnob.init(fxBankBContainer, apvts, "phaserMix", "MIX", Palette::yellow, 0.60);

    // --- BANK C: VDJ BEAT & TURNTABLIST FX (6 Vertical Channel Columns) ---
    backspinBtn = std::make_unique<FXTriggerButton>(apvts, "backspinOn", "BACKSPIN", Palette::dangerRed);
    reverseBtn  = std::make_unique<FXTriggerButton>(apvts, "reverseOn",  "REVERSE",  Palette::cyan);
    beatgridBtn = std::make_unique<FXTriggerButton>(apvts, "beatgridOn", "BEATGRID", Palette::yellow);
    autowahBtn  = std::make_unique<FXTriggerButton>(apvts, "autowahOn",  "AUTO-WAH", Palette::mintGreen);
    autopanBtn  = std::make_unique<FXTriggerButton>(apvts, "autopanOn",  "AUTO-PAN", Palette::purple);
    robotBtn    = std::make_unique<FXTriggerButton>(apvts, "robotOn",    "ROBOT",    Palette::purpleBright);

    for (auto* b : { backspinBtn.get(), reverseBtn.get(), beatgridBtn.get(), autowahBtn.get(), autopanBtn.get(), robotBtn.get() })
        fxBankCContainer.addAndMakeVisible(*b);

    backspinTimeKnob.init(fxBankCContainer, apvts, "backspinTime", "TIME", Palette::dangerRed, 0.75);

    reverseDivBar = std::make_unique<ChoicePillBar>(apvts, "reverseDiv",
        juce::StringArray { "1/2 BEAT", "1/1 BEAT", "2/1 BEAT" }, Palette::cyan, 3);
    fxBankCContainer.addAndMakeVisible(*reverseDivBar);
    reverseHintLabel.setText("Flippin\nReverse", juce::dontSendNotification);
    reverseHintLabel.setJustificationType(juce::Justification::centred);
    reverseHintLabel.setFont(juce::FontOptions(9.5f));
    reverseHintLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    fxBankCContainer.addAndMakeVisible(reverseHintLabel);

    beatgridPatternBar = std::make_unique<ChoicePillBar>(apvts, "beatgridPattern",
        juce::StringArray { "STUTTER", "SHUFFLE", "BOUNCE", "HALF-STEP" }, Palette::yellow, 4);
    fxBankCContainer.addAndMakeVisible(*beatgridPatternBar);
    beatgridHintLabel.setText("1/8 Slice\nPattern", juce::dontSendNotification);
    beatgridHintLabel.setJustificationType(juce::Justification::centred);
    beatgridHintLabel.setFont(juce::FontOptions(9.5f));
    beatgridHintLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    fxBankCContainer.addAndMakeVisible(beatgridHintLabel);

    autowahDivBar = std::make_unique<ChoicePillBar>(apvts, "autowahDiv",
        juce::StringArray { "1/4", "1/2", "1/1", "2/1", "4/1" }, Palette::mintGreen, 2);
    fxBankCContainer.addAndMakeVisible(*autowahDivBar);
    autowahDepthKnob.init(fxBankCContainer, apvts, "autowahDepth", "DEPTH", Palette::mintGreen, 0.75);

    autopanDivBar = std::make_unique<ChoicePillBar>(apvts, "autopanDiv",
        juce::StringArray { "1/8", "1/4", "1/2", "1/1", "2/1" }, Palette::purple, 2);
    fxBankCContainer.addAndMakeVisible(*autopanDivBar);
    autopanDepthKnob.init(fxBankCContainer, apvts, "autopanDepth", "DEPTH", Palette::purpleBright, 0.85);

    robotFreqKnob.init(fxBankCContainer, apvts, "robotFreq", "TONO", Palette::purpleBright, 110.0);
    robotMixKnob.init(fxBankCContainer, apvts, "robotMix", "MIX", Palette::yellow, 0.70);

    setFxHoldMode(false);
    setActiveFxBank(0);

    // =========================================================================
    // TAB 1: SAMPLER PADS
    // =========================================================================
    addChildComponent(samplerContainer);

    const auto& defaults = ardesy::dsp::SamplerEngine::getDefaultPadInfo();
    for (int i = 0; i < ardesy::dsp::SamplerEngine::kNumPads; ++i)
    {
        const juce::Colour padCol = (i == 7) ? Palette::cyan : (i < 4 ? Palette::yellow : Palette::purple);
        padButtons[static_cast<size_t>(i)] = std::make_unique<SamplerPadButton>(
            processor.getSampler(), i, defaults[static_cast<size_t>(i)].keyLabel, padCol);
        samplerContainer.addAndMakeVisible(*padButtons[static_cast<size_t>(i)]);
    }

    samplerVolSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    samplerVolSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 46, 18);
    samplerVolSlider.setColour(juce::Slider::trackColourId, Palette::yellow);
    samplerVolSlider.setDoubleClickReturnValue(true, 0.85);
    samplerContainer.addAndMakeVisible(samplerVolSlider);
    samplerVolAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "samplerVol", samplerVolSlider);

    samplerVolLabel.setText("VOL SAMPLER", juce::dontSendNotification);
    samplerVolLabel.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    samplerVolLabel.setColour(juce::Label::textColourId, Palette::textMuted);
    samplerContainer.addAndMakeVisible(samplerVolLabel);

    liveLoopBarLabel.setText("LIVE LOOP:", juce::dontSendNotification);
    liveLoopBarLabel.setJustificationType(juce::Justification::centredRight);
    liveLoopBarLabel.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    liveLoopBarLabel.setColour(juce::Label::textColourId, Palette::cyan);
    samplerContainer.addAndMakeVisible(liveLoopBarLabel);

    auto updateLoopBarBtns = [this](float bars)
    {
        processor.getSampler().setLiveLoopBars(bars);
        loopHalfBarBtn.setColour(juce::TextButton::buttonColourId, bars < 0.75f ? Palette::cyan : Palette::panelRaised);
        loopOneBarBtn.setColour(juce::TextButton::buttonColourId, (bars >= 0.75f && bars < 1.5f) ? Palette::cyan : Palette::panelRaised);
        loopTwoBarBtn.setColour(juce::TextButton::buttonColourId, bars >= 1.5f ? Palette::cyan : Palette::panelRaised);
        loopHalfBarBtn.repaint();
        loopOneBarBtn.repaint();
        loopTwoBarBtn.repaint();
    };
    loopHalfBarBtn.onClick = [updateLoopBarBtns] { updateLoopBarBtns(0.5f); };
    loopOneBarBtn.onClick  = [updateLoopBarBtns] { updateLoopBarBtns(1.0f); };
    loopTwoBarBtn.onClick  = [updateLoopBarBtns] { updateLoopBarBtns(2.0f); };
    for (auto* b : { &loopHalfBarBtn, &loopOneBarBtn, &loopTwoBarBtn })
    {
        b->setMouseCursor(juce::MouseCursor::PointingHandCursor);
        samplerContainer.addAndMakeVisible(b);
    }
    updateLoopBarBtns(1.0f);

    stopPadsBtn.setColour(juce::TextButton::buttonColourId, Palette::dangerRed);
    stopPadsBtn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    stopPadsBtn.onClick = [this] { processor.getSampler().stopAll(); };
    samplerContainer.addAndMakeVisible(stopPadsBtn);

    // =========================================================================
    // TAB 2: PIANO, SYNTH & PEDALS (Stacked Knob Columns on Left)
    // =========================================================================
    addChildComponent(synthContainer);

    synthModeBar = std::make_unique<ChoicePillBar>(apvts, "synthMode",
        juce::StringArray { "PIANO", "E-PNO", "SAW", "808", "ORGAN" }, Palette::purple);
    synthContainer.addAndMakeVisible(*synthModeBar);

    octDownBtn.onClick = [this]
    {
        currentOctave = juce::jlimit(2, 6, currentOctave - 1);
        pianoKeyboard.setBaseOctave(currentOctave);
        octLabel.setText("OCT C" + juce::String(currentOctave - 1), juce::dontSendNotification);
    };
    octUpBtn.onClick = [this]
    {
        currentOctave = juce::jlimit(2, 6, currentOctave + 1);
        pianoKeyboard.setBaseOctave(currentOctave);
        octLabel.setText("OCT C" + juce::String(currentOctave - 1), juce::dontSendNotification);
    };
    octLabel.setText("OCT C3", juce::dontSendNotification);
    octLabel.setJustificationType(juce::Justification::centred);
    octLabel.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    octLabel.setColour(juce::Label::textColourId, Palette::yellow);

    synthContainer.addAndMakeVisible(octDownBtn);
    synthContainer.addAndMakeVisible(octUpBtn);
    synthContainer.addAndMakeVisible(octLabel);

    synthVolKnob.init(synthContainer, apvts, "synthVol", "VOL", Palette::yellow, 0.80);
    synthCutKnob.init(synthContainer, apvts, "synthCutoff", "CUTOFF", Palette::cyan, 9000.0);
    synthResoKnob.init(synthContainer, apvts, "synthReso", "RESO", Palette::purpleBright, 0.20);
    synthAtkKnob.init(synthContainer, apvts, "synthAttack", "ATTACK", Palette::mintGreen, 0.008);
    synthRelKnob.init(synthContainer, apvts, "synthRelease", "RELEASE", Palette::mintGreen, 0.45);

    synthContainer.addAndMakeVisible(sustainPedal);
    synthContainer.addAndMakeVisible(overdrivePedal);
    synthContainer.addAndMakeVisible(chorusPedal);
    synthContainer.addAndMakeVisible(octaverPedal);

    sustainAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "pedalSustain", sustainPedal);
    overdriveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "stompOverdrive", overdrivePedal);
    chorusAtt    = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "stompChorus", chorusPedal);
    octaverAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "stompOctaver", octaverPedal);

    wahPedalSlider.setSliderStyle(juce::Slider::LinearVertical);
    wahPedalSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 46, 15);
    wahPedalSlider.setColour(juce::Slider::trackColourId, Palette::yellow);
    wahPedalSlider.setDoubleClickReturnValue(true, 0.0);
    synthContainer.addAndMakeVisible(wahPedalSlider);
    wahAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "pedalWah", wahPedalSlider);

    wahPedalLabel.setText("WAH", juce::dontSendNotification);
    wahPedalLabel.setJustificationType(juce::Justification::centred);
    wahPedalLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    wahPedalLabel.setColour(juce::Label::textColourId, Palette::yellow);
    synthContainer.addAndMakeVisible(wahPedalLabel);

    pianoKeyboard.setBaseOctave(currentOctave);
    synthContainer.addAndMakeVisible(pianoKeyboard);

    // =========================================================================
    // TAB 3: MICROPHONE & TALKOVER (Stacked Vertical Knob Columns)
    // =========================================================================
    addChildComponent(micContainer);

    setupToggle(micContainer, micOnBtn, Palette::dangerRed);
    setupToggle(micContainer, micTalkoverBtn, Palette::yellow);
    setupToggle(micContainer, micSlotModeBtn, Palette::purple);

    micOnAtt       = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "micOn", micOnBtn);
    micTalkoverAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "micTalkover", micTalkoverBtn);
    micSlotModeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "micSlotMode", micSlotModeBtn);

    micDuckBadge.setText("DUCK: STANDBY", juce::dontSendNotification);
    micDuckBadge.setJustificationType(juce::Justification::centred);
    micDuckBadge.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    micDuckBadge.setColour(juce::Label::textColourId, Palette::textMuted);
    micContainer.addAndMakeVisible(micDuckBadge);

    micFxModeBar = std::make_unique<ChoicePillBar>(apvts, "micFxMode",
        juce::StringArray { "CLEAN VOCAL", "RADIO / MEGA", "CLUB ECHO", "STADIUM VERB", "ROBOT RING" }, Palette::purple, 5);
    micContainer.addAndMakeVisible(*micFxModeBar);

    micRoutingHint.setText(
        "Audacity / Virtual DJ: Activa 'MODO: SLOT MIC FX' en tu pista de voz o canal Mic FX. En Master FX usa 'AUTO TALKOVER'.",
        juce::dontSendNotification);
    micRoutingHint.setFont(juce::FontOptions(10.5f));
    micRoutingHint.setColour(juce::Label::textColourId, Palette::textMuted);
    micContainer.addAndMakeVisible(micRoutingHint);

    micContainer.addAndMakeVisible(micVU);

    micGainKnob.init(micContainer, apvts, "micGainDb", "MIC GAIN", Palette::yellow, 0.0);
    micGateKnob.init(micContainer, apvts, "micGateDb", "NOISE GATE", Palette::cyan, -44.0);
    micCompKnob.init(micContainer, apvts, "micComp", "COMP", Palette::mintGreen, 0.45);
    micDuckKnob.init(micContainer, apvts, "micDuckDb", "DUCKING", Palette::dangerRed, -10.0);
    micLowKnob.init(micContainer, apvts, "micToneLow", "VOZ LOW", Palette::purple, 0.0);
    micHighKnob.init(micContainer, apvts, "micToneHigh", "VOZ HIGH", Palette::purpleBright, 2.0);
    micFxMixKnob.init(micContainer, apvts, "micFxMix", "FX VOCAL", Palette::yellow, 0.40);

    // =========================================================================
    // TAB 1: STEMS (Real-Time Live Isolator + 6-Instrument AI Studio Deck)
    // =========================================================================
    stemsPanel = std::make_unique<StemsPanelComponent>(apvts, processor.getLiveStems(), processor.getStemDeck());
    addChildComponent(*stemsPanel);

    setKeyboardCapture(keyboardCaptureOn);
    setActiveTab(0);
    setResizable(true, true);
    setResizeLimits(840, 470, 1440, 880);
    setSize(940, 540);
    startTimerHz(24);
}

Ardesy61MasterFXEditor::~Ardesy61MasterFXEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

void Ardesy61MasterFXEditor::setActiveTab(int tabIndex)
{
    activeTab = juce::jlimit(0, 4, tabIndex);
    fxContainer.setVisible(!miniMode && activeTab == 0);
    if (stemsPanel != nullptr)
        stemsPanel->setVisible(!miniMode && activeTab == 1);
    samplerContainer.setVisible(!miniMode && activeTab == 2);
    synthContainer.setVisible(!miniMode && activeTab == 3);
    micContainer.setVisible(!miniMode && activeTab == 4);

    tabFxBtn.setColour(juce::TextButton::buttonColourId,      (!miniMode && activeTab == 0) ? Palette::purple : Palette::panelRaised);
    tabStemsBtn.setColour(juce::TextButton::buttonColourId,   (!miniMode && activeTab == 1) ? Palette::cyan   : Palette::panelRaised);
    tabSamplerBtn.setColour(juce::TextButton::buttonColourId, (!miniMode && activeTab == 2) ? Palette::purple : Palette::panelRaised);
    tabSynthBtn.setColour(juce::TextButton::buttonColourId,   (!miniMode && activeTab == 3) ? Palette::purple : Palette::panelRaised);
    tabMicBtn.setColour(juce::TextButton::buttonColourId,     (!miniMode && activeTab == 4) ? Palette::purple : Palette::panelRaised);
    repaint();
}

void Ardesy61MasterFXEditor::setStemsViewMode(int mode)
{
    if (stemsPanel != nullptr)
        stemsPanel->setViewMode(mode);
}

void Ardesy61MasterFXEditor::setActiveFxBank(int bankIndex)
{
    activeFxBank = juce::jlimit(0, 3, bankIndex);
    fxBankAContainer.setVisible(activeFxBank == 0);
    fxBankBContainer.setVisible(activeFxBank == 1);
    fxBankCContainer.setVisible(activeFxBank == 2);
    fxXYContainer.setVisible(activeFxBank == 3);
    updateFxBankButtons();
    repaint();
}

void Ardesy61MasterFXEditor::updateFxBankButtons()
{
    auto& apvts = processor.getAPVTS();
    auto isOn = [&](const char* id) { return apvts.getRawParameterValue(id)->load() > 0.5f; };

    const bool anyA = isOn("echoOn") || isOn("reverbOn") || isOn("flangerOn") || isOn("rollOn") || isOn("brakeOn") || isOn("crushOn");
    const bool anyB = isOn("cutOn") || isOn("distOn") || isOn("noiseOn") || isOn("spiralOn") || isOn("pitchOn") || isOn("phaserOn");
    const bool anyC = isOn("backspinOn") || isOn("reverseOn") || isOn("beatgridOn") || isOn("autowahOn") || isOn("autopanOn") || isOn("robotOn");

    fxBankABtn.setButtonText(anyA ? "A: CLUB *" : "A: CLUB");
    fxBankBBtn.setButtonText(anyB ? "B: VDJ COLOR *" : "B: VDJ COLOR");
    fxBankCBtn.setButtonText(anyC ? "C: VDJ BEAT *" : "C: VDJ BEAT");

    fxBankABtn.setColour(juce::TextButton::buttonColourId,  activeFxBank == 0 ? Palette::purple : (anyA ? Palette::purple.withAlpha(0.35f) : Palette::panelRaised));
    fxBankBBtn.setColour(juce::TextButton::buttonColourId,  activeFxBank == 1 ? Palette::cyan   : (anyB ? Palette::cyan.withAlpha(0.30f) : Palette::panelRaised));
    fxBankCBtn.setColour(juce::TextButton::buttonColourId,  activeFxBank == 2 ? Palette::yellow : (anyC ? Palette::yellow.withAlpha(0.30f) : Palette::panelRaised));
    fxXYViewBtn.setColour(juce::TextButton::buttonColourId, activeFxBank == 3 ? Palette::mintGreen : Palette::panelRaised);
}

void Ardesy61MasterFXEditor::setMiniMode(bool mini)
{
    miniMode = mini;
    miniModeBtn.setToggleState(miniMode, juce::dontSendNotification);

    miniContainer.setVisible(miniMode);
    masterContainer.setVisible(!miniMode);
    fxContainer.setVisible(!miniMode && activeTab == 0);
    if (stemsPanel != nullptr)
        stemsPanel->setVisible(!miniMode && activeTab == 1);
    samplerContainer.setVisible(!miniMode && activeTab == 2);
    synthContainer.setVisible(!miniMode && activeTab == 3);
    micContainer.setVisible(!miniMode && activeTab == 4);

    const int curW = juce::jlimit(840, 1440, getWidth() > 0 ? getWidth() : 940);
    if (miniMode)
    {
        setResizeLimits(840, 175, 1440, 240);
        setSize(curW, 196);
    }
    else
    {
        setResizeLimits(840, 470, 1440, 880);
        setSize(curW, 540);
    }
    setActiveTab(activeTab);
    resized();
    repaint();
}

void Ardesy61MasterFXEditor::setFxHoldMode(bool hold)
{
    fxHoldMode = hold;
    fxLatchModeBtn.setColour(juce::TextButton::buttonColourId, !hold ? Palette::purple : Palette::panelRaised);
    fxHoldModeBtn.setColour(juce::TextButton::buttonColourId,  hold  ? Palette::yellow : Palette::panelRaised);
    fxLatchModeBtn.repaint();
    fxHoldModeBtn.repaint();

    for (auto* b : { echoBtn.get(), reverbBtn.get(), flangerBtn.get(), rollBtn.get(), brakeBtn.get(), crushBtn.get(),
                     cutBtn.get(), distBtn.get(), noiseBtn.get(), spiralBtn.get(), pitchBtn.get(), phaserBtn.get(),
                     backspinBtn.get(), reverseBtn.get(), beatgridBtn.get(), autowahBtn.get(), autopanBtn.get(), robotBtn.get(),
                     killHighBtn.get(), killMidBtn.get(), killLowBtn.get() })
        if (b != nullptr) b->setMomentaryMode(hold);

    for (auto& b : miniFxButtons)
        if (b != nullptr) b->setMomentaryMode(hold);
    for (auto& k : miniKillButtons)
        if (k != nullptr) k->setMomentaryMode(hold);
}

void Ardesy61MasterFXEditor::setKeyboardCapture(bool capture)
{
    keyboardCaptureOn = capture;
    setWantsKeyboardFocus(capture);

    for (auto* b : { echoBtn.get(), reverbBtn.get(), flangerBtn.get(), rollBtn.get(), brakeBtn.get(), crushBtn.get(),
                     killHighBtn.get(), killMidBtn.get(), killLowBtn.get() })
        if (b != nullptr) b->setShowShortcut(capture);
    for (auto& b : miniFxButtons)
        if (b != nullptr) b->setShowShortcut(capture);
    for (auto& k : miniKillButtons)
        if (k != nullptr) k->setShowShortcut(capture);
}

void Ardesy61MasterFXEditor::updateXYTargetButtons()
{
    const int sel = static_cast<int>(xyPad->getTarget());
    for (size_t i = 0; i < xyTargetBtns.size(); ++i)
    {
        xyTargetBtns[i].setColour(juce::TextButton::buttonColourId,
            static_cast<int>(i) == sel ? Palette::purple : Palette::panelRaised);
        xyTargetBtns[i].repaint();
    }
}

void Ardesy61MasterFXEditor::ensureSoftwareRenderer()
{
   #if JUCE_WINDOWS
    auto switchPeerToSoftware = [](juce::ComponentPeer* peer) -> bool
    {
        if (peer == nullptr)
            return false;
        const auto engines = peer->getAvailableRenderingEngines();
        int swIdx = 0;
        for (int i = 0; i < engines.size(); ++i)
        {
            if (engines[i].containsIgnoreCase("Software"))
            {
                swIdx = i;
                break;
            }
        }
        if (peer->getCurrentRenderingEngine() != swIdx)
        {
            peer->setCurrentRenderingEngine(swIdx);
            return true;
        }
        return false;
    };

    auto* p1 = getPeer();
    auto* top = getTopLevelComponent();
    auto* p2 = (top != nullptr) ? top->getPeer() : nullptr;

    bool changed = switchPeerToSoftware(p1);
    changed = switchPeerToSoftware(p2) || changed;

    if (p1 != nullptr || p2 != nullptr)
        rendererConfirmed = true;

    if (changed)
        repaint();
   #endif
}

void Ardesy61MasterFXEditor::parentHierarchyChanged()
{
    rendererConfirmed = false;
    ensureSoftwareRenderer();
}

void Ardesy61MasterFXEditor::visibilityChanged()
{
    rendererConfirmed = false;
    ensureSoftwareRenderer();
}

void Ardesy61MasterFXEditor::timerCallback()
{
    if (!rendererConfirmed)
        ensureSoftwareRenderer();

    const float lvlL = processor.getOutLevelL();
    const float lvlR = processor.getOutLevelR();
    const bool lim = processor.isLimiterEngaged();

    if (miniMode)
    {
        miniVU.setLevels(lvlL, lvlR, lim);
        miniXYPad->syncFromParameters();
        for (auto& b : miniFxButtons)   b->refreshFromParam();
        for (auto& k : miniKillButtons) k->refreshFromParam();
    }
    else
    {
        masterVU.setLevels(lvlL, lvlR, lim);
        chainModeBar->refreshFromParam();
        killHighBtn->refreshFromParam();
        killMidBtn->refreshFromParam();
        killLowBtn->refreshFromParam();

        if (activeTab == 0)
        {
            updateFxBankButtons();
            if (activeFxBank == 0)
            {
                echoBtn->refreshFromParam();
                reverbBtn->refreshFromParam();
                flangerBtn->refreshFromParam();
                rollBtn->refreshFromParam();
                brakeBtn->refreshFromParam();
                crushBtn->refreshFromParam();
                echoDivBar->refreshFromParam();
                rollDivBar->refreshFromParam();
            }
            else if (activeFxBank == 1)
            {
                cutBtn->refreshFromParam();
                distBtn->refreshFromParam();
                noiseBtn->refreshFromParam();
                spiralBtn->refreshFromParam();
                pitchBtn->refreshFromParam();
                phaserBtn->refreshFromParam();
                cutDivBar->refreshFromParam();
            }
            else if (activeFxBank == 2)
            {
                backspinBtn->refreshFromParam();
                reverseBtn->refreshFromParam();
                beatgridBtn->refreshFromParam();
                autowahBtn->refreshFromParam();
                autopanBtn->refreshFromParam();
                robotBtn->refreshFromParam();
                reverseDivBar->refreshFromParam();
                beatgridPatternBar->refreshFromParam();
                autowahDivBar->refreshFromParam();
                autopanDivBar->refreshFromParam();
            }
            else
            {
                xyPad->syncFromParameters();
            }
        }
        else if (activeTab == 1)
        {
            if (stemsPanel != nullptr)
                stemsPanel->refreshFromEngines();
        }
        else if (activeTab == 2)
        {
            for (auto& pad : padButtons)
                if (pad != nullptr)
                    pad->refreshIfChanged();
        }
        else if (activeTab == 3)
        {
            synthModeBar->refreshFromParam();
            pianoKeyboard.refreshIfChanged();
        }
        else if (activeTab == 4)
        {
            micVU.setLevels(processor.getMicLevel());
            micFxModeBar->refreshFromParam();
            const bool ducking = processor.isMicDucking();
            const juce::String duckTxt = ducking ? "DUCK: ACTIVO" : "DUCK: STANDBY";
            if (micDuckBadge.getText() != duckTxt)
            {
                micDuckBadge.setText(duckTxt, juce::dontSendNotification);
                micDuckBadge.setColour(juce::Label::textColourId, ducking ? Palette::yellow : Palette::textMuted);
            }
        }
    }

    const juce::String src = processor.isHostBpmDetected() ? " S" : "";
    const juce::String bpmTxt = juce::String(processor.getEffectiveBpm(), 1) + src;
    if (bpmTxt != lastBpmText)
    {
        lastBpmText = bpmTxt;
        bpmReadout.setText(bpmTxt, juce::dontSendNotification);
    }
}

void Ardesy61MasterFXEditor::paint(juce::Graphics& g)
{
    g.fillAll(Palette::bgDark);

    auto area = getLocalBounds();
    auto header = area.removeFromTop(42);

    // Clean flat matte header bar (no corner branding)
    g.setColour(Palette::panelBg);
    g.fillRect(header);
    g.setColour(Palette::panelBorder);
    g.fillRect(header.removeFromBottom(1));

    if (miniMode)
    {
        auto strip = area.reduced(6, 4);
        drawModuleCard(g, strip.removeFromLeft(190), "TOUCH FILTER XY", Palette::cyan);
        auto rightZone = strip.removeFromRight(236);
        drawModuleCard(g, strip, "LIVE FX TRIGGERS", Palette::purple);
        drawModuleCard(g, rightZone.removeFromLeft(108), "EQ KILLS", Palette::dangerRed);
        drawModuleCard(g, rightZone, "MIX / VU", Palette::yellow);
        return;
    }

    // Right Master Mixer Card (230px wide, stacked vertical columns)
    auto masterArea = area.removeFromRight(230).reduced(5);
    drawModuleCard(g, masterArea, "MASTER | VDJ CHAIN", Palette::yellow);

    // Main Left Workspace Cards
    auto mainArea = area.reduced(5);
    if (activeTab == 0)
    {
        mainArea.removeFromTop(30); // Bank selector bar

        if (activeFxBank == 3)
        {
            drawModuleCard(g, mainArea, "TOUCH FX XY PAD", Palette::cyan);
        }
        else
        {
            // 6 Vertical Channel-Strip Columns!
            const int colW = mainArea.getWidth() / 6;
            std::array<juce::String, 6> titles;
            std::array<juce::Colour, 6> accents;

            if (activeFxBank == 0)
            {
                titles  = { "ECHO", "REVERB", "FLANGER", "ROLL", "BRAKE", "CRUSH" };
                accents = { Palette::purple, Palette::cyan, Palette::mintGreen,
                            Palette::yellow, Palette::dangerRed, Palette::yellow };
            }
            else if (activeFxBank == 1)
            {
                titles  = { "CUT", "DISTORTION", "NOISE", "SPIRAL", "PITCH", "PHASER" };
                accents = { Palette::yellow, Palette::dangerRed, Palette::cyan,
                            Palette::purple, Palette::mintGreen, Palette::purpleBright };
            }
            else
            {
                titles  = { "BACKSPIN", "REVERSE", "BEATGRID", "AUTO-WAH", "AUTO-PAN", "ROBOT" };
                accents = { Palette::dangerRed, Palette::cyan, Palette::yellow,
                            Palette::mintGreen, Palette::purple, Palette::purpleBright };
            }

            for (int c = 0; c < 6; ++c)
            {
                const int w = (c == 5) ? (mainArea.getRight() - (mainArea.getX() + c * colW)) : colW;
                drawModuleCard(g, { mainArea.getX() + c * colW, mainArea.getY(), w, mainArea.getHeight() },
                               titles[static_cast<size_t>(c)], accents[static_cast<size_t>(c)]);
            }
        }
    }
    else if (activeTab == 2)
    {
        drawModuleCard(g, mainArea, "SAMPLER DECK & LIVE LOOP  (Arrastra WAV/MP3/FLAC o Clic Derecho en cualquier Pad)", Palette::yellow);
    }
    else if (activeTab == 3)
    {
        auto topHalf = mainArea.removeFromTop(276);
        auto leftCols = topHalf.removeFromLeft(224);
        drawModuleCard(g, leftCols, "SINTESIS (COLUMNAS)", Palette::purple);
        drawModuleCard(g, topHalf, "INSTRUMENTO & PEDALERA", Palette::yellow);
        drawModuleCard(g, mainArea, "TECLADO INTERACTIVO  (Click/arrastra o activa KB arriba)", Palette::cyan);
    }
    else if (activeTab == 4)
    {
        auto leftCtrl = mainArea.removeFromLeft(248);
        drawModuleCard(g, leftCtrl, "CABINA & MODOS VOCALES", Palette::dangerRed);
        drawModuleCard(g, mainArea, "PROCESADOR VOCAL (COLUMNAS)", Palette::purple);
    }
}

void Ardesy61MasterFXEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(42).reduced(8, 7);

    // Tabs start flush on the left (no corner logo!)
    tabFxBtn.setBounds(header.removeFromLeft(66).reduced(2, 0));
    tabStemsBtn.setBounds(header.removeFromLeft(60).reduced(2, 0));
    tabSamplerBtn.setBounds(header.removeFromLeft(74).reduced(2, 0));
    tabSynthBtn.setBounds(header.removeFromLeft(56).reduced(2, 0));
    tabMicBtn.setBounds(header.removeFromLeft(46).reduced(2, 0));

    // Right Utility Controls
    panicBtn.setBounds(header.removeFromRight(50).reduced(2, 0));
    bypassBtn.setBounds(header.removeFromRight(60).reduced(2, 0));
    miniModeBtn.setBounds(header.removeFromRight(46).reduced(2, 0));
    kbCaptureBtn.setBounds(header.removeFromRight(34).reduced(2, 0));
    tapTempoBtn.setBounds(header.removeFromRight(38).reduced(2, 0));
    hostSyncBtn.setBounds(header.removeFromRight(44).reduced(2, 0));
    bpmReadout.setBounds(header.removeFromRight(68));

    header.reduce(6, 0);
    if (header.getWidth() >= 100)
    {
        presetBox.setVisible(true);
        presetBox.setBounds(header.withWidth(std::min(190, header.getWidth())));
    }
    else
    {
        presetBox.setVisible(false);
    }

    // =========================================================================
    // MINI STRIP LAYOUT
    // =========================================================================
    if (miniMode)
    {
        miniContainer.setBounds(area.reduced(6, 4));
        auto b = miniContainer.getLocalBounds();

        auto xyCard = b.removeFromLeft(190).reduced(8);
        xyCard.removeFromTop(20);
        miniXYPad->setBounds(xyCard);

        auto rightZone = b.removeFromRight(236);
        auto killCard = rightZone.removeFromLeft(108).reduced(8);
        killCard.removeFromTop(20);
        const int kh = killCard.getHeight() / 3;
        for (int i = 0; i < 3; ++i)
            miniKillButtons[static_cast<size_t>(i)]->setBounds(killCard.removeFromTop(kh).reduced(1, 2));

        auto mixCard = rightZone.reduced(8);
        mixCard.removeFromTop(20);
        miniVU.setBounds(mixCard.removeFromRight(42).reduced(2));
        miniFxMixLabel.setBounds(mixCard.removeFromTop(14));
        miniFxMixFader.setBounds(mixCard.reduced(4, 0));

        auto fxCard = b.reduced(8);
        fxCard.removeFromTop(20);
        const int cw = fxCard.getWidth() / 3;
        const int rh = fxCard.getHeight() / 2;
        for (int i = 0; i < 6; ++i)
        {
            const int c = i % 3;
            const int r = i / 3;
            miniFxButtons[static_cast<size_t>(i)]->setBounds(
                fxCard.getX() + c * cw + 3, fxCard.getY() + r * rh + 3, cw - 6, rh - 6);
        }
        return;
    }

    // =========================================================================
    // RIGHT PERSISTENT MASTER MIXER (Stacked Vertical Columns!)
    // =========================================================================
    auto masterOuter = area.removeFromRight(230).reduced(5);
    masterContainer.setBounds(masterOuter);
    {
        auto m = masterContainer.getLocalBounds().reduced(8);
        m.removeFromTop(21);

        chainModeBar->setBounds(m.removeFromTop(22).reduced(1, 0));
        m.removeFromTop(6);

        limiterBtn.setBounds(m.removeFromBottom(23).reduced(1, 0));
        m.removeFromBottom(6);

        // 3 Vertical Columns inside Master Mixer:
        // Col 1 (EQ Stack: HIGH -> K-HI -> MID -> K-MD -> LOW -> K-LO)
        // Col 2 (Filter Stack: FILTER -> RESO -> FX/OUT Faders)
        // Col 3 (Full-height Stereo VU)
        masterVU.setBounds(m.removeFromRight(34).reduced(1));
        m.removeFromRight(4);

        auto eqCol = m.removeFromLeft(74);
        const int eqSlotH = eqCol.getHeight() / 3;
        auto placeEqBand = [&](LabeledKnob& knob, FXTriggerButton& kill, juce::Rectangle<int> slot)
        {
            kill.setBounds(slot.removeFromBottom(21).reduced(2, 1));
            knob.setBounds(slot.reduced(1));
        };
        placeEqBand(eqHighKnob, *killHighBtn, eqCol.removeFromTop(eqSlotH));
        placeEqBand(eqMidKnob,  *killMidBtn,  eqCol.removeFromTop(eqSlotH));
        placeEqBand(eqLowKnob,  *killLowBtn,  eqCol);

        m.removeFromLeft(4);
        auto filtCol = m;
        colorFilterKnob.setBounds(filtCol.removeFromTop(96).reduced(1));
        colorResoKnob.setBounds(filtCol.removeFromTop(92).reduced(1));
        filtCol.removeFromTop(4);

        auto leftF = filtCol.removeFromLeft(filtCol.getWidth() / 2);
        fxDryWetLabel.setBounds(leftF.removeFromTop(13));
        fxDryWetFader.setBounds(leftF.reduced(1, 0));
        masterGainLabel.setBounds(filtCol.removeFromTop(13));
        masterGainFader.setBounds(filtCol.reduced(1, 0));
    }

    // =========================================================================
    // MAIN WORKSPACE CONTAINERS
    // =========================================================================
    auto mainArea = area.reduced(5);
    fxContainer.setBounds(mainArea);
    if (stemsPanel != nullptr)
        stemsPanel->setBounds(mainArea);
    samplerContainer.setBounds(mainArea);
    synthContainer.setBounds(mainArea);
    micContainer.setBounds(mainArea);

    // --- TAB 0: LIVE FX (6 VERTICAL CHANNEL-STRIP COLUMNS + XY PAD VIEW) ---
    {
        auto b = fxContainer.getLocalBounds();
        auto modeStrip = b.removeFromTop(30).reduced(2, 3);
        fxBankABtn.setBounds(modeStrip.removeFromLeft(90).reduced(2, 0));
        fxBankBBtn.setBounds(modeStrip.removeFromLeft(118).reduced(2, 0));
        fxBankCBtn.setBounds(modeStrip.removeFromLeft(112).reduced(2, 0));
        fxXYViewBtn.setBounds(modeStrip.removeFromLeft(76).reduced(2, 0));

        fxHoldModeBtn.setBounds(modeStrip.removeFromRight(62).reduced(2, 0));
        fxLatchModeBtn.setBounds(modeStrip.removeFromRight(66).reduced(2, 0));

        fxBankAContainer.setBounds(b);
        fxBankBContainer.setBounds(b);
        fxBankCContainer.setBounds(b);
        fxXYContainer.setBounds(b);

        // XY Pad full view layout
        {
            auto xy = fxXYContainer.getLocalBounds().reduced(10);
            xy.removeFromTop(22);
            auto topRow = xy.removeFromTop(28);
            const int tw = topRow.getWidth() / 5;
            for (size_t i = 0; i < xyTargetBtns.size(); ++i)
                xyTargetBtns[i].setBounds(topRow.removeFromLeft(i == 4 ? topRow.getWidth() : tw).reduced(2));

            xy.removeFromTop(6);
            auto botRow = xy.removeFromBottom(28);
            xyHoldBtn.setBounds(botRow.removeFromLeft(120).reduced(2));
            xyResetBtn.setBounds(botRow.removeFromLeft(100).reduced(2));
            xy.removeFromBottom(6);
            xyPad->setBounds(xy);
        }

        const int colW = b.getWidth() / 6;
        auto colInner = [&](int c)
        {
            const int w = (c == 5) ? (b.getWidth() - c * colW) : colW;
            auto r = juce::Rectangle<int>(c * colW, 0, w, b.getHeight()).reduced(7);
            r.removeFromTop(21);
            return r;
        };

        auto stackKnobs = [](juce::Rectangle<int> areaToFill, std::initializer_list<LabeledKnob*> knobs)
        {
            const int n = static_cast<int>(knobs.size());
            if (n <= 0) return;
            const int maxKnobH = 114;
            const int slotH = std::min(maxKnobH, areaToFill.getHeight() / n);
            for (auto* k : knobs)
                k->setBounds(areaToFill.removeFromTop(slotH).reduced(2, 3));
        };

        // --- BANK A (6 Vertical Columns) ---
        {
            auto c = colInner(0);
            echoBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(6);
            echoDivBar->setBounds(c.removeFromTop(44).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &echoFbKnob, &echoMixKnob });
        }
        {
            auto c = colInner(1);
            reverbBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &reverbSizeKnob, &reverbDampKnob, &reverbMixKnob });
        }
        {
            auto c = colInner(2);
            flangerBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &flangerRateKnob, &flangerDepthKnob, &flangerMixKnob });
        }
        {
            auto c = colInner(3);
            rollBtn->setBounds(c.removeFromTop(42).reduced(1));
            c.removeFromTop(10);
            rollDivBar->setBounds(c.removeFromTop(160).reduced(2));
            c.removeFromTop(10);
            rollHintLabel.setBounds(c.removeFromTop(36));
        }
        {
            auto c = colInner(4);
            brakeBtn->setBounds(c.removeFromTop(42).reduced(1));
            c.removeFromTop(12);
            stackKnobs(c, { &brakeTimeKnob });
        }
        {
            auto c = colInner(5);
            crushBtn->setBounds(c.removeFromTop(42).reduced(1));
            c.removeFromTop(12);
            stackKnobs(c, { &crushAmtKnob });
        }

        // --- BANK B (6 Vertical Columns: VDJ Color FX) ---
        {
            auto c = colInner(0);
            cutBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(6);
            cutDivBar->setBounds(c.removeFromTop(44).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &cutDepthKnob });
        }
        {
            auto c = colInner(1);
            distBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &distDriveKnob, &distToneKnob, &distMixKnob });
        }
        {
            auto c = colInner(2);
            noiseBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &noiseColorKnob, &noiseLevelKnob });
        }
        {
            auto c = colInner(3);
            spiralBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &spiralPitchKnob, &spiralMixKnob });
        }
        {
            auto c = colInner(4);
            pitchBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &pitchSemisKnob, &pitchMixKnob });
        }
        {
            auto c = colInner(5);
            phaserBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &phaserRateKnob, &phaserDepthKnob, &phaserMixKnob });
        }

        // --- BANK C (6 Vertical Columns: VDJ Beat & Turntablist FX) ---
        {
            auto c = colInner(0);
            backspinBtn->setBounds(c.removeFromTop(42).reduced(1));
            c.removeFromTop(12);
            stackKnobs(c, { &backspinTimeKnob });
        }
        {
            auto c = colInner(1);
            reverseBtn->setBounds(c.removeFromTop(42).reduced(1));
            c.removeFromTop(10);
            reverseDivBar->setBounds(c.removeFromTop(108).reduced(2));
            c.removeFromTop(10);
            reverseHintLabel.setBounds(c.removeFromTop(36));
        }
        {
            auto c = colInner(2);
            beatgridBtn->setBounds(c.removeFromTop(42).reduced(1));
            c.removeFromTop(10);
            beatgridPatternBar->setBounds(c.removeFromTop(136).reduced(2));
            c.removeFromTop(10);
            beatgridHintLabel.setBounds(c.removeFromTop(36));
        }
        {
            auto c = colInner(3);
            autowahBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(6);
            autowahDivBar->setBounds(c.removeFromTop(44).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &autowahDepthKnob });
        }
        {
            auto c = colInner(4);
            autopanBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(6);
            autopanDivBar->setBounds(c.removeFromTop(44).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &autopanDepthKnob });
        }
        {
            auto c = colInner(5);
            robotBtn->setBounds(c.removeFromTop(32).reduced(1));
            c.removeFromTop(8);
            stackKnobs(c, { &robotFreqKnob, &robotMixKnob });
        }
    }

    // --- TAB 1: SAMPLER PADS ---
    {
        auto b = samplerContainer.getLocalBounds().reduced(10);
        b.removeFromTop(23);

        auto topBar = b.removeFromTop(34);
        samplerVolLabel.setBounds(topBar.removeFromLeft(88));
        samplerVolSlider.setBounds(topBar.removeFromLeft(190).reduced(0, 4));
        stopPadsBtn.setBounds(topBar.removeFromRight(86).reduced(2));
        loopTwoBarBtn.setBounds(topBar.removeFromRight(58).reduced(2));
        loopOneBarBtn.setBounds(topBar.removeFromRight(52).reduced(2));
        loopHalfBarBtn.setBounds(topBar.removeFromRight(60).reduced(2));
        liveLoopBarLabel.setBounds(topBar.removeFromRight(76).reduced(2));

        b.removeFromTop(8);
        const int pw = b.getWidth() / 4;
        const int ph = b.getHeight() / 2;
        for (int i = 0; i < ardesy::dsp::SamplerEngine::kNumPads; ++i)
        {
            const int col = i % 4;
            const int row = i / 4;
            padButtons[static_cast<size_t>(i)]->setBounds(
                b.getX() + col * pw + 4, b.getY() + row * ph + 4, pw - 8, ph - 8);
        }
    }

    // --- TAB 2: PIANO, SYNTH & PEDALS (Knobs Stacked in 2 Vertical Columns on Left) ---
    {
        auto b = synthContainer.getLocalBounds();
        auto topHalf = b.removeFromTop(276);

        // Left: 2 vertical stacked knob columns (VOL/CUTOFF/RESO | ATTACK/RELEASE)
        auto knobCard = topHalf.removeFromLeft(224).reduced(8);
        knobCard.removeFromTop(22);
        auto col1 = knobCard.removeFromLeft(knobCard.getWidth() / 2);
        auto col2 = knobCard;
        const int kh3 = col1.getHeight() / 3;
        synthVolKnob.setBounds(col1.removeFromTop(kh3).reduced(2));
        synthCutKnob.setBounds(col1.removeFromTop(kh3).reduced(2));
        synthResoKnob.setBounds(col1.reduced(2));
        synthAtkKnob.setBounds(col2.removeFromTop(kh3).reduced(2));
        synthRelKnob.setBounds(col2.removeFromTop(kh3).reduced(2));

        // Right: Mode selector, Octave, Pedalboard + Wah
        auto rightCard = topHalf.reduced(8);
        rightCard.removeFromTop(22);
        auto modeRow = rightCard.removeFromTop(30);
        synthModeBar->setBounds(modeRow.removeFromLeft(260).reduced(1));
        modeRow.removeFromLeft(8);
        octDownBtn.setBounds(modeRow.removeFromLeft(56).reduced(1));
        octUpBtn.setBounds(modeRow.removeFromRight(56).reduced(1));
        octLabel.setBounds(modeRow);

        rightCard.removeFromTop(10);
        auto wahZone = rightCard.removeFromRight(84);
        wahPedalLabel.setBounds(wahZone.removeFromTop(14));
        wahPedalSlider.setBounds(wahZone.reduced(10, 0));

        const int pedW = rightCard.getWidth() / 4;
        sustainPedal.setBounds(rightCard.removeFromLeft(pedW).reduced(4, 6));
        overdrivePedal.setBounds(rightCard.removeFromLeft(pedW).reduced(4, 6));
        chorusPedal.setBounds(rightCard.removeFromLeft(pedW).reduced(4, 6));
        octaverPedal.setBounds(rightCard.reduced(4, 6));

        // Bottom Interactive Keyboard
        auto keysArea = b.reduced(10);
        keysArea.removeFromTop(22);
        pianoKeyboard.setBounds(keysArea);
    }

    // --- TAB 3: MICROPHONE & TALKOVER (Knobs Stacked in 2 Vertical Columns) ---
    {
        auto b = micContainer.getLocalBounds();

        auto leftCard = b.removeFromLeft(248).reduced(10);
        leftCard.removeFromTop(23);
        micOnBtn.setBounds(leftCard.removeFromTop(38).reduced(2));
        leftCard.removeFromTop(6);
        micTalkoverBtn.setBounds(leftCard.removeFromTop(34).reduced(2));
        leftCard.removeFromTop(6);
        micSlotModeBtn.setBounds(leftCard.removeFromTop(34).reduced(2));
        leftCard.removeFromTop(6);
        micDuckBadge.setBounds(leftCard.removeFromTop(22));
        leftCard.removeFromTop(8);
        micFxModeBar->setBounds(leftCard.removeFromTop(165).reduced(2));
        leftCard.removeFromTop(8);
        micRoutingHint.setBounds(leftCard);

        auto rightCard = b.reduced(10);
        rightCard.removeFromTop(23);
        micVU.setBounds(rightCard.removeFromRight(46).reduced(4, 6));
        rightCard.removeFromRight(8);

        // 2 Vertical Stacked Knob Columns (Dynamics/Duck | Tone/FX)
        auto col1 = rightCard.removeFromLeft(rightCard.getWidth() / 2);
        auto col2 = rightCard;

        const int h4 = col1.getHeight() / 4;
        micGainKnob.setBounds(col1.removeFromTop(h4).reduced(8, 2));
        micGateKnob.setBounds(col1.removeFromTop(h4).reduced(8, 2));
        micCompKnob.setBounds(col1.removeFromTop(h4).reduced(8, 2));
        micDuckKnob.setBounds(col1.reduced(8, 2));

        const int h3 = col2.getHeight() / 3;
        micLowKnob.setBounds(col2.removeFromTop(h3).reduced(8, 6));
        micHighKnob.setBounds(col2.removeFromTop(h3).reduced(8, 6));
        micFxMixKnob.setBounds(col2.reduced(8, 6));
    }
}

bool Ardesy61MasterFXEditor::keyPressed(const juce::KeyPress& key)
{
    if (!keyboardCaptureOn)
        return false;

    const auto ch = juce::CharacterFunctions::toUpperCase(key.getTextCharacter());
    auto& apvts = processor.getAPVTS();

    auto toggleParam = [&](const juce::String& id)
    {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
    };

    if (key == juce::KeyPress::escapeKey)
    {
        processor.panicStopAll();
        return true;
    }
    if (key == juce::KeyPress::spaceKey)
    {
        processor.registerTapTempo();
        return true;
    }

    if (ch == 'Z') { toggleParam("killLow"); return true; }
    if (ch == 'X') { toggleParam("killMid"); return true; }
    if (ch == 'C') { toggleParam("killHigh"); return true; }

    static constexpr std::array<std::array<const char*, 6>, 3> bankParamIds {{
        { "echoOn",     "reverbOn",  "flangerOn",  "rollOn",    "brakeOn",   "crushOn"  },
        { "cutOn",      "distOn",    "noiseOn",    "spiralOn",  "pitchOn",   "phaserOn" },
        { "backspinOn", "reverseOn", "beatgridOn", "autowahOn", "autopanOn", "robotOn"  }
    }};
    if (ch >= '1' && ch <= '6' && activeFxBank < 3)
    {
        const size_t idx = static_cast<size_t>(ch - '1');
        toggleParam(bankParamIds[static_cast<size_t>(activeFxBank)][idx]);
        return true;
    }

    if (!miniMode && activeTab == 2)
    {
        static constexpr std::array<juce::juce_wchar, 8> padKeys { 'Q', 'W', 'E', 'R', 'A', 'S', 'D', 'F' };
        for (int i = 0; i < 8; ++i)
        {
            if (ch == padKeys[static_cast<size_t>(i)])
            {
                processor.getSampler().triggerPad(i);
                return true;
            }
        }
    }

    return false;
}

bool Ardesy61MasterFXEditor::keyStateChanged(bool)
{
    if (!keyboardCaptureOn || miniMode || activeTab != 3)
        return false;

    static constexpr std::array<int, 13> pianoKeyCodes {
        'A', 'W', 'S', 'E', 'D', 'F', 'T', 'G', 'Y', 'H', 'U', 'J', 'K'
    };

    const int baseNote = pianoKeyboard.getBaseMidiNote();
    bool handled = false;
    for (int i = 0; i < 13; ++i)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown(pianoKeyCodes[static_cast<size_t>(i)]);
        if (down && !pcPianoKeyHeld[static_cast<size_t>(i)])
        {
            pcPianoKeyHeld[static_cast<size_t>(i)] = true;
            processor.getSynthPiano().noteOn(baseNote + i, 0.85f);
            handled = true;
        }
        else if (!down && pcPianoKeyHeld[static_cast<size_t>(i)])
        {
            pcPianoKeyHeld[static_cast<size_t>(i)] = false;
            processor.getSynthPiano().noteOff(baseNote + i);
            handled = true;
        }
    }
    return handled;
}
