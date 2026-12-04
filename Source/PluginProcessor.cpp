#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
juce::AudioParameterFloatAttributes makePctAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; });
}

juce::AudioParameterFloatAttributes makeDbAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        {
            if (std::abs(v) < 0.05f) return juce::String("0.0 dB");
            return (v > 0.0f ? "+" : "") + juce::String(v, 1) + " dB";
        });
}

juce::AudioParameterFloatAttributes makeFilterAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        {
            if (std::abs(v) < 0.018f) return juce::String("OFF");
            const int pct = juce::roundToInt(std::abs(v) * 100.0f);
            return (v < 0.0f ? "LPF " : "HPF ") + juce::String(pct) + "%";
        });
}

juce::AudioParameterFloatAttributes makeHzAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        {
            if (v >= 1000.0f) return juce::String(v / 1000.0f, 1) + " kHz";
            return juce::String(juce::roundToInt(v)) + " Hz";
        });
}

juce::AudioParameterFloatAttributes makeSecAttr()
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction(
        [](float v, int)
        {
            if (v < 0.1f) return juce::String(juce::roundToInt(v * 1000.0f)) + " ms";
            return juce::String(v, 2) + " s";
        });
}
} // namespace

Ardesy61MasterFXProcessor::Ardesy61MasterFXProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withInput("Mic In", juce::AudioChannelSet::stereo(), false)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorParameter* Ardesy61MasterFXProcessor::getBypassParameter() const
{
    return apvts.getParameter("bypass");
}

juce::AudioProcessorValueTreeState::ParameterLayout Ardesy61MasterFXProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // --- TOP PRIORITY PARAMS (Exposed first to Virtual DJ FX Slot & MIDI Controllers!) ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("bypass", "Master Bypass", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("fxDryWet", "Master FX Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 1.0f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("colorFilter", "Color Filter",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.005f), 0.0f, makeFilterAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("colorReso", "Filter Resonance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("chainMode", "VDJ Chain Mode",
        juce::StringArray { "INSERT", "SEND (VDJ)" }, 0));

    // --- MASTER MIXER & 3-BAND ISOLATOR EQ ---
    params.push_back(std::make_unique<juce::AudioParameterFloat>("eqLow", "EQ Low",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("eqMid", "EQ Mid",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("eqHigh", "EQ High",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterBool>("killLow", "Kill Low", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("killMid", "Kill Mid", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("killHigh", "Kill High", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("masterGain", "Master Gain",
        juce::NormalisableRange<float>(-24.0f, 6.0f, 0.1f), 0.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterBool>("limiterOn", "Safety Limiter", true));

    // --- TEMPO ---
    params.push_back(std::make_unique<juce::AudioParameterFloat>("manualBpm", "Manual BPM",
        juce::NormalisableRange<float>(60.0f, 200.0f, 0.1f), 128.0f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("hostSync", "Host Sync", true));

    // --- FX 1: ECHO ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("echoOn", "Echo On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("echoDiv", "Echo Division",
        juce::StringArray { "1/8", "1/4", "3/8", "1/2", "3/4", "1/1" }, 2));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("echoFeedback", "Echo Feedback",
        juce::NormalisableRange<float>(0.0f, 0.88f, 0.01f), 0.55f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("echoMix", "Echo Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.48f, makePctAttr()));

    // --- FX 2: REVERB ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("reverbOn", "Reverb On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("reverbSize", "Reverb Size",
        juce::NormalisableRange<float>(0.1f, 0.96f, 0.01f), 0.68f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("reverbDamp", "Reverb Damp",
        juce::NormalisableRange<float>(0.05f, 0.95f, 0.01f), 0.38f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("reverbMix", "Reverb Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.36f, makePctAttr()));

    // --- FX 3: FLANGER ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("flangerOn", "Flanger On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flangerRate", "Flanger Rate",
        juce::NormalisableRange<float>(0.05f, 6.0f, 0.01f, 0.5f), 0.35f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2) + " Hz"; })));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flangerDepth", "Flanger Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.72f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flangerFeedback", "Flanger Feedback",
        juce::NormalisableRange<float>(0.0f, 0.85f, 0.01f), 0.55f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("flangerMix", "Flanger Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.55f, makePctAttr()));

    // --- FX 4: ROLL / BEAT REPEAT ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("rollOn", "Roll On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("rollDiv", "Roll Beat",
        juce::StringArray { "1/16", "1/8", "1/4", "1/2", "1/1" }, 2));

    // --- FX 5: VINYL BRAKE ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("brakeOn", "Vinyl Brake", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("brakeTime", "Brake Time",
        juce::NormalisableRange<float>(0.15f, 3.0f, 0.05f), 0.95f, makeSecAttr()));

    // --- FX 6: BITCRUSHER ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("crushOn", "Bitcrusher On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("crushAmount", "Crush Amount",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.55f, makePctAttr()));

    // --- BANK B: VDJ COLOR FX (7..12) ---
    auto makeSemiAttr = []()
    {
        return juce::AudioParameterFloatAttributes().withStringFromValueFunction(
            [](float v, int)
            {
                const int st = juce::roundToInt(v);
                if (st == 0) return juce::String("0 st");
                return (st > 0 ? "+" : "") + juce::String(st) + " st";
            });
    };

    params.push_back(std::make_unique<juce::AudioParameterBool>("cutOn", "Cut Gate On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("cutDiv", "Cut Beat",
        juce::StringArray { "1/16", "1/8", "1/4", "1/2" }, 1));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("cutDepth", "Cut Depth",
        juce::NormalisableRange<float>(0.1f, 1.0f, 0.01f), 0.90f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("distOn", "Distortion On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("distDrive", "Distortion Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.60f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("distTone", "Distortion Tone",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.65f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("distMix", "Distortion Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.70f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("noiseOn", "Noise Sweep On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("noiseColor", "Noise Color",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.35f, makeFilterAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("noiseLevel", "Noise Level",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("spiralOn", "Spiral On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("spiralPitch", "Spiral Pitch",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 5.0f, makeSemiAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("spiralMix", "Spiral Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.50f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("pitchOn", "Pitch Shift On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("pitchSemis", "Pitch Semitones",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 0.0f, makeSemiAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("pitchMix", "Pitch Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 1.0f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("phaserOn", "Phaser On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("phaserRate", "Phaser Rate",
        juce::NormalisableRange<float>(0.05f, 6.0f, 0.01f, 0.5f), 0.45f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 2) + " Hz"; })));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("phaserDepth", "Phaser Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.75f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("phaserMix", "Phaser Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.60f, makePctAttr()));

    // --- BANK C: VDJ BEAT & TURNTABLIST FX (13..18) ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("backspinOn", "Backspin On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("backspinTime", "Backspin Time",
        juce::NormalisableRange<float>(0.25f, 2.0f, 0.05f), 0.75f, makeSecAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("reverseOn", "Reverse On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("reverseDiv", "Reverse Beat",
        juce::StringArray { "1/2", "1/1", "2/1" }, 1));

    params.push_back(std::make_unique<juce::AudioParameterBool>("beatgridOn", "BeatGrid On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("beatgridPattern", "BeatGrid Pattern",
        juce::StringArray { "STUT", "SHUF", "BNCE", "HALF" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterBool>("autowahOn", "Auto-Wah On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("autowahDiv", "Auto-Wah Beat",
        juce::StringArray { "1/4", "1/2", "1/1", "2/1", "4/1" }, 2));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("autowahDepth", "Auto-Wah Depth",
        juce::NormalisableRange<float>(0.1f, 1.0f, 0.01f), 0.75f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("autopanOn", "Auto-Pan On", false));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("autopanDiv", "Auto-Pan Beat",
        juce::StringArray { "1/8", "1/4", "1/2", "1/1", "2/1" }, 1));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("autopanDepth", "Auto-Pan Depth",
        juce::NormalisableRange<float>(0.1f, 1.0f, 0.01f), 0.85f, makePctAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("robotOn", "Robot Ring On", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("robotFreq", "Robot Freq",
        juce::NormalisableRange<float>(30.0f, 650.0f, 1.0f, 0.45f), 110.0f, makeHzAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("robotMix", "Robot Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.70f, makePctAttr()));

    // --- SAMPLER ---
    params.push_back(std::make_unique<juce::AudioParameterFloat>("samplerVol", "Sampler Volume",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 0.85f, makePctAttr()));

    // --- PIANO / SYNTH / PEDALS ---
    params.push_back(std::make_unique<juce::AudioParameterChoice>("synthMode", "Instrument Mode",
        juce::StringArray { "GRAND PIANO", "E-PIANO", "SUPERSAW", "808 BASS", "CLUB ORGAN" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("synthVol", "Synth Volume",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 0.80f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("synthCutoff", "Synth Cutoff",
        juce::NormalisableRange<float>(160.0f, 16000.0f, 1.0f, 0.35f), 9000.0f, makeHzAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("synthReso", "Synth Resonance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.20f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("synthAttack", "Synth Attack",
        juce::NormalisableRange<float>(0.002f, 0.8f, 0.002f, 0.4f), 0.008f, makeSecAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("synthRelease", "Synth Release",
        juce::NormalisableRange<float>(0.03f, 2.5f, 0.01f, 0.5f), 0.45f, makeSecAttr()));

    params.push_back(std::make_unique<juce::AudioParameterBool>("pedalSustain", "Sustain Pedal", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("pedalWah", "Wah Pedal",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stompOverdrive", "Overdrive Pedal", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stompChorus", "Chorus Pedal", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stompOctaver", "Octaver Pedal", false));

    // --- MICROPHONE / VOCAL BOOTH ---
    params.push_back(std::make_unique<juce::AudioParameterBool>("micOn", "Mic On", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("micSlotMode", "Mic Direct Slot Mode", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("micTalkover", "Talkover Duck", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micDuckDb", "Talkover Duck dB",
        juce::NormalisableRange<float>(-20.0f, -3.0f, 0.5f), -10.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micGainDb", "Mic Gain",
        juce::NormalisableRange<float>(-12.0f, 24.0f, 0.1f), 0.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micGateDb", "Mic Noise Gate",
        juce::NormalisableRange<float>(-60.0f, -15.0f, 0.5f), -44.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micComp", "Mic Compressor",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.45f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micToneLow", "Mic Low",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micToneHigh", "Mic High",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 2.0f, makeDbAttr()));
    params.push_back(std::make_unique<juce::AudioParameterChoice>("micFxMode", "Vocal FX",
        juce::StringArray { "CLEAN", "RADIO / MEGA", "CLUB ECHO", "STADIUM VERB", "ROBOT RING" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("micFxMix", "Vocal FX Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.40f, makePctAttr()));

    // --- LIVE STEMS REAL-TIME ISOLATOR (Vocals, Drums, Bass, Inst) ---
    params.push_back(std::make_unique<juce::AudioParameterFloat>("stemVoxGain", "Stems Vocals",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 1.0f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("stemDrumGain", "Stems Drums",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 1.0f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("stemBassGain", "Stems Bass",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 1.0f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("stemInstGain", "Stems Instruments",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 1.0f, makePctAttr()));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemVoxMute", "Mute Vocals", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemDrumMute", "Mute Drums", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemBassMute", "Mute Bass", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemInstMute", "Mute Instruments", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemVoxSolo", "Solo Vocals", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemDrumSolo", "Solo Drums", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemBassSolo", "Solo Bass", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("stemInstSolo", "Solo Instruments", false));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("stemFocus", "Stems Separation",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.72f, makePctAttr()));

    return { params.begin(), params.end() };
}

void Ardesy61MasterFXProcessor::setParamPlain(const juce::String& id, float plainValue)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(plainValue));
}

const juce::String Ardesy61MasterFXProcessor::getProgramName(int index)
{
    switch (index)
    {
        case 0:  return "01 - VDJ Chain Clean";
        case 1:  return "02 - Club Dub & Space";
        case 2:  return "03 - Build-Up & Drop";
        case 3:  return "04 - Lo-Fi Jet Deck";
        case 4:  return "05 - Broadcast Vocal";
        default: return "01 - VDJ Chain Clean";
    }
}

void Ardesy61MasterFXProcessor::setCurrentProgram(int index)
{
    currentPresetIndex = juce::jlimit(0, kNumPresets - 1, index);

    // Reset common clean defaults first
    setParamPlain("bypass", 0.0f);
    setParamPlain("eqLow", 0.0f);
    setParamPlain("eqMid", 0.0f);
    setParamPlain("eqHigh", 0.0f);
    setParamPlain("killLow", 0.0f);
    setParamPlain("killMid", 0.0f);
    setParamPlain("killHigh", 0.0f);
    setParamPlain("colorFilter", 0.0f);
    setParamPlain("colorReso", 0.25f);
    setParamPlain("fxDryWet", 1.0f);
    setParamPlain("echoOn", 0.0f);
    setParamPlain("reverbOn", 0.0f);
    setParamPlain("flangerOn", 0.0f);
    setParamPlain("rollOn", 0.0f);
    setParamPlain("brakeOn", 0.0f);
    setParamPlain("crushOn", 0.0f);
    setParamPlain("cutOn", 0.0f);
    setParamPlain("distOn", 0.0f);
    setParamPlain("noiseOn", 0.0f);
    setParamPlain("spiralOn", 0.0f);
    setParamPlain("pitchOn", 0.0f);
    setParamPlain("phaserOn", 0.0f);
    setParamPlain("backspinOn", 0.0f);
    setParamPlain("reverseOn", 0.0f);
    setParamPlain("beatgridOn", 0.0f);
    setParamPlain("autowahOn", 0.0f);
    setParamPlain("autopanOn", 0.0f);
    setParamPlain("robotOn", 0.0f);

    switch (currentPresetIndex)
    {
        case 0: // VDJ Chain Clean (100% transparent, SEND mode ready)
            setParamPlain("chainMode", 1.0f); // SEND (VDJ)
            setParamPlain("echoDiv", 2.0f);
            setParamPlain("echoFeedback", 0.52f);
            setParamPlain("echoMix", 0.45f);
            setParamPlain("reverbSize", 0.68f);
            setParamPlain("reverbMix", 0.35f);
            break;

        case 1: // Club Dub & Space
            setParamPlain("chainMode", 1.0f); // SEND (VDJ)
            setParamPlain("echoOn", 1.0f);
            setParamPlain("echoDiv", 2.0f); // 3/8
            setParamPlain("echoFeedback", 0.62f);
            setParamPlain("echoMix", 0.48f);
            setParamPlain("reverbOn", 1.0f);
            setParamPlain("reverbSize", 0.78f);
            setParamPlain("reverbDamp", 0.32f);
            setParamPlain("reverbMix", 0.32f);
            break;

        case 2: // Build-Up & Drop
            setParamPlain("chainMode", 0.0f); // INSERT
            setParamPlain("colorFilter", 0.22f);
            setParamPlain("colorReso", 0.58f);
            setParamPlain("rollDiv", 1.0f); // 1/8
            setParamPlain("brakeTime", 0.55f);
            setParamPlain("reverbSize", 0.85f);
            setParamPlain("reverbMix", 0.45f);
            break;

        case 3: // Lo-Fi Jet Deck
            setParamPlain("chainMode", 0.0f);
            setParamPlain("flangerOn", 1.0f);
            setParamPlain("flangerRate", 0.28f);
            setParamPlain("flangerDepth", 0.78f);
            setParamPlain("flangerMix", 0.48f);
            setParamPlain("crushOn", 1.0f);
            setParamPlain("crushAmount", 0.38f);
            break;

        case 4: // Broadcast Vocal
            setParamPlain("chainMode", 1.0f);
            setParamPlain("micOn", 1.0f);
            setParamPlain("micTalkover", 1.0f);
            setParamPlain("micDuckDb", -11.0f);
            setParamPlain("micComp", 0.55f);
            setParamPlain("micToneHigh", 3.0f);
            setParamPlain("micFxMode", 2.0f); // CLUB ECHO
            setParamPlain("micFxMix", 0.28f);
            break;
    }
}

void Ardesy61MasterFXProcessor::resetLiveStems()
{
    setParamPlain("stemVoxGain", 1.0f);
    setParamPlain("stemDrumGain", 1.0f);
    setParamPlain("stemBassGain", 1.0f);
    setParamPlain("stemInstGain", 1.0f);
    setParamPlain("stemVoxMute", 0.0f);
    setParamPlain("stemDrumMute", 0.0f);
    setParamPlain("stemBassMute", 0.0f);
    setParamPlain("stemInstMute", 0.0f);
    setParamPlain("stemVoxSolo", 0.0f);
    setParamPlain("stemDrumSolo", 0.0f);
    setParamPlain("stemBassSolo", 0.0f);
    setParamPlain("stemInstSolo", 0.0f);
}

void Ardesy61MasterFXProcessor::panicStopAll()
{
    sampler.stopAll();
    stemDeck.stopAndRewind();
    synthPiano.allNotesOff();
    resetLiveStems();
    setParamPlain("echoOn", 0.0f);
    setParamPlain("reverbOn", 0.0f);
    setParamPlain("flangerOn", 0.0f);
    setParamPlain("rollOn", 0.0f);
    setParamPlain("brakeOn", 0.0f);
    setParamPlain("crushOn", 0.0f);
    setParamPlain("cutOn", 0.0f);
    setParamPlain("distOn", 0.0f);
    setParamPlain("noiseOn", 0.0f);
    setParamPlain("spiralOn", 0.0f);
    setParamPlain("pitchOn", 0.0f);
    setParamPlain("phaserOn", 0.0f);
    setParamPlain("backspinOn", 0.0f);
    setParamPlain("reverseOn", 0.0f);
    setParamPlain("beatgridOn", 0.0f);
    setParamPlain("autowahOn", 0.0f);
    setParamPlain("autopanOn", 0.0f);
    setParamPlain("robotOn", 0.0f);
    setParamPlain("killLow", 0.0f);
    setParamPlain("killMid", 0.0f);
    setParamPlain("killHigh", 0.0f);
    setParamPlain("colorFilter", 0.0f);
    pendingResetTails.store(true);
}

void Ardesy61MasterFXProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(samplesPerBlock);
    spec.numChannels = 2;

    liveStems.prepare(sampleRate);
    stemDeck.prepare(sampleRate);
    isolatorEQ.prepare(spec);
    fxRack.prepare(spec);
    vdjBank.prepare(spec);
    sampler.prepare(sampleRate);
    synthPiano.prepare(spec);
    micChannel.prepare(spec);

    dryBuffer.setSize(2, std::max(4096, samplesPerBlock + 256));
}

void Ardesy61MasterFXProcessor::releaseResources()
{
    liveStems.reset();
    isolatorEQ.reset();
    fxRack.reset();
    vdjBank.reset();
    synthPiano.reset();
    micChannel.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool Ardesy61MasterFXProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn = layouts.getMainInputChannelSet();
    if (mainOut != juce::AudioChannelSet::stereo() && mainOut != juce::AudioChannelSet::mono())
        return false;
    if (mainIn != mainOut)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto auxIn = layouts.inputBuses[1];
        if (!auxIn.isDisabled() && auxIn != juce::AudioChannelSet::mono() && auxIn != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}
#endif

void Ardesy61MasterFXProcessor::registerTapTempo()
{
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    if (lastTapTimeMs > 0.0)
    {
        const double deltaMs = nowMs - lastTapTimeMs;
        if (deltaMs > 250.0 && deltaMs < 1500.0)
        {
            const double instantBpm = 60000.0 / deltaMs;
            smoothedTapBpm = smoothedTapBpm * 0.45 + instantBpm * 0.55;
            const float clamped = static_cast<float>(juce::jlimit(60.0, 200.0, smoothedTapBpm));
            setParamPlain("manualBpm", clamped);
            setParamPlain("hostSync", 0.0f);
        }
    }
    lastTapTimeMs = nowMs;
}

void Ardesy61MasterFXProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainBus = getBusBuffer(buffer, true, 0);
    const int numSamples = mainBus.getNumSamples();
    const int numChannels = juce::jmin(mainBus.getNumChannels(), 2);

    if (pendingResetTails.exchange(false))
    {
        fxRack.reset();
        vdjBank.reset();
    }

    // True Master Bypass: bit-exact pass-through (zero interference with VDJ FX!)
    if (apvts.getRawParameterValue("bypass")->load() > 0.5f)
    {
        float peakL = 0.0f, peakR = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float mag = mainBus.getMagnitude(ch, 0, numSamples);
            if (ch == 0) peakL = mag; else peakR = mag;
        }
        if (numChannels == 1) peakR = peakL;
        outLevelL.store(peakL);
        outLevelR.store(peakR);
        limiterEngaged.store(false);
        return;
    }

    // Optional Aux Mic Bus
    const juce::AudioBuffer<float>* auxMicPtr = nullptr;
    juce::AudioBuffer<float> auxMicBus;
    if (getBusCount(true) > 1 && getBus(true, 1)->isEnabled())
    {
        auxMicBus = getBusBuffer(buffer, true, 1);
        if (auxMicBus.getNumChannels() > 0)
            auxMicPtr = &auxMicBus;
    }

    // 1. Handle MIDI Input
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            if (note >= 36 && note < 36 + ardesy::dsp::SamplerEngine::kNumPads)
                sampler.triggerPad(note - 36);
            else if (note >= 44)
                synthPiano.noteOn(note, msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();
            if (note >= 44)
                synthPiano.noteOff(note);
        }
        else if (msg.isController())
        {
            const int cc = msg.getControllerNumber();
            const float val = static_cast<float>(msg.getControllerValue()) / 127.0f;
            if (cc == 64)
                setParamPlain("pedalSustain", val >= 0.5f ? 1.0f : 0.0f);
            else if (cc == 1 || cc == 11)
                setParamPlain("pedalWah", val);
        }
    }

    // 2. Resolve BPM (Virtual DJ Host Sync or Manual/Tap)
    double bpm = static_cast<double>(apvts.getRawParameterValue("manualBpm")->load());
    bool gotHostBpm = false;
    if (apvts.getRawParameterValue("hostSync")->load() > 0.5f)
    {
        if (auto* ph = getPlayHead())
        {
            if (const auto pos = ph->getPosition())
            {
                if (const auto hostBpm = pos->getBpm())
                {
                    if (*hostBpm >= 40.0 && *hostBpm <= 240.0)
                    {
                        bpm = *hostBpm;
                        gotHostBpm = true;
                    }
                }
            }
        }
    }
    effectiveBpm.store(bpm);
    hostBpmDetected.store(gotHostBpm);

    // 2b. Built-in 6-Instrument Studio Stem Deck (mixes when playing; 0 CPU when stopped)
    stemDeck.process(mainBus);

    // 2c. Real-Time Live Stems Isolator (true zero-latency bypass when neutral!)
    ardesy::dsp::LiveStemsEngine::Params lsp;
    lsp.vocalsGain = apvts.getRawParameterValue("stemVoxGain")->load();
    lsp.drumsGain  = apvts.getRawParameterValue("stemDrumGain")->load();
    lsp.bassGain   = apvts.getRawParameterValue("stemBassGain")->load();
    lsp.instGain   = apvts.getRawParameterValue("stemInstGain")->load();
    lsp.vocalsMute = apvts.getRawParameterValue("stemVoxMute")->load() > 0.5f;
    lsp.drumsMute  = apvts.getRawParameterValue("stemDrumMute")->load() > 0.5f;
    lsp.bassMute   = apvts.getRawParameterValue("stemBassMute")->load() > 0.5f;
    lsp.instMute   = apvts.getRawParameterValue("stemInstMute")->load() > 0.5f;
    lsp.vocalsSolo = apvts.getRawParameterValue("stemVoxSolo")->load() > 0.5f;
    lsp.drumsSolo  = apvts.getRawParameterValue("stemDrumSolo")->load() > 0.5f;
    lsp.bassSolo   = apvts.getRawParameterValue("stemBassSolo")->load() > 0.5f;
    lsp.instSolo   = apvts.getRawParameterValue("stemInstSolo")->load() > 0.5f;
    lsp.focus      = apvts.getRawParameterValue("stemFocus")->load();
    liveStems.process(mainBus, lsp);

    // Copy dry signal for Master FX Dry/Wet blend
    if (dryBuffer.getNumSamples() < numSamples)
        dryBuffer.setSize(2, numSamples, false, false, true);
    for (int ch = 0; ch < numChannels; ++ch)
        dryBuffer.copyFrom(ch, 0, mainBus, ch, 0, numSamples);

    const bool sendOnlyMode = apvts.getRawParameterValue("chainMode")->load() > 0.5f;

    // 3. 3-Band Isolator EQ + Master Bipolar Color Filter (true-bypass when neutral!)
    isolatorEQ.setParameters(
        apvts.getRawParameterValue("eqLow")->load(),
        apvts.getRawParameterValue("eqMid")->load(),
        apvts.getRawParameterValue("eqHigh")->load(),
        apvts.getRawParameterValue("killLow")->load() > 0.5f,
        apvts.getRawParameterValue("killMid")->load() > 0.5f,
        apvts.getRawParameterValue("killHigh")->load() > 0.5f,
        apvts.getRawParameterValue("colorFilter")->load(),
        apvts.getRawParameterValue("colorReso")->load());
    isolatorEQ.process(mainBus);

    // 4. Master DJ FX Rack
    ardesy::dsp::FXParameters fx;
    fx.bpm = bpm;
    fx.echoOn = apvts.getRawParameterValue("echoOn")->load() > 0.5f;
    fx.echoDivIndex = static_cast<int>(apvts.getRawParameterValue("echoDiv")->load());
    fx.echoFeedback = apvts.getRawParameterValue("echoFeedback")->load();
    fx.echoMix = apvts.getRawParameterValue("echoMix")->load();

    fx.reverbOn = apvts.getRawParameterValue("reverbOn")->load() > 0.5f;
    fx.reverbSize = apvts.getRawParameterValue("reverbSize")->load();
    fx.reverbDamp = apvts.getRawParameterValue("reverbDamp")->load();
    fx.reverbMix = apvts.getRawParameterValue("reverbMix")->load();

    fx.flangerOn = apvts.getRawParameterValue("flangerOn")->load() > 0.5f;
    fx.flangerRate = apvts.getRawParameterValue("flangerRate")->load();
    fx.flangerDepth = apvts.getRawParameterValue("flangerDepth")->load();
    fx.flangerFeedback = apvts.getRawParameterValue("flangerFeedback")->load();
    fx.flangerMix = apvts.getRawParameterValue("flangerMix")->load();

    fx.rollOn = apvts.getRawParameterValue("rollOn")->load() > 0.5f;
    fx.rollDivIndex = static_cast<int>(apvts.getRawParameterValue("rollDiv")->load());

    fx.brakeOn = apvts.getRawParameterValue("brakeOn")->load() > 0.5f;
    fx.brakeTimeSec = apvts.getRawParameterValue("brakeTime")->load();

    fx.crushOn = apvts.getRawParameterValue("crushOn")->load() > 0.5f;
    fx.crushAmount = apvts.getRawParameterValue("crushAmount")->load();

    fxRack.process(mainBus, fx, sendOnlyMode);

    // 4b. Full Virtual DJ Color FX & Beat/Turntablist FX Bank (12 extra FX)
    ardesy::dsp::VDJExtraFXParameters vfx;
    vfx.bpm = bpm;
    vfx.cutOn = apvts.getRawParameterValue("cutOn")->load() > 0.5f;
    vfx.cutDivIndex = static_cast<int>(apvts.getRawParameterValue("cutDiv")->load());
    vfx.cutDepth = apvts.getRawParameterValue("cutDepth")->load();

    vfx.distOn = apvts.getRawParameterValue("distOn")->load() > 0.5f;
    vfx.distDrive = apvts.getRawParameterValue("distDrive")->load();
    vfx.distTone = apvts.getRawParameterValue("distTone")->load();
    vfx.distMix = apvts.getRawParameterValue("distMix")->load();

    vfx.noiseOn = apvts.getRawParameterValue("noiseOn")->load() > 0.5f;
    vfx.noiseColor = apvts.getRawParameterValue("noiseColor")->load();
    vfx.noiseLevel = apvts.getRawParameterValue("noiseLevel")->load();

    vfx.spiralOn = apvts.getRawParameterValue("spiralOn")->load() > 0.5f;
    vfx.spiralPitch = apvts.getRawParameterValue("spiralPitch")->load();
    vfx.spiralMix = apvts.getRawParameterValue("spiralMix")->load();

    vfx.pitchOn = apvts.getRawParameterValue("pitchOn")->load() > 0.5f;
    vfx.pitchSemis = apvts.getRawParameterValue("pitchSemis")->load();
    vfx.pitchMix = apvts.getRawParameterValue("pitchMix")->load();

    vfx.phaserOn = apvts.getRawParameterValue("phaserOn")->load() > 0.5f;
    vfx.phaserRate = apvts.getRawParameterValue("phaserRate")->load();
    vfx.phaserDepth = apvts.getRawParameterValue("phaserDepth")->load();
    vfx.phaserMix = apvts.getRawParameterValue("phaserMix")->load();

    vfx.backspinOn = apvts.getRawParameterValue("backspinOn")->load() > 0.5f;
    vfx.backspinTime = apvts.getRawParameterValue("backspinTime")->load();

    vfx.reverseOn = apvts.getRawParameterValue("reverseOn")->load() > 0.5f;
    vfx.reverseDivIndex = static_cast<int>(apvts.getRawParameterValue("reverseDiv")->load());

    vfx.beatgridOn = apvts.getRawParameterValue("beatgridOn")->load() > 0.5f;
    vfx.beatgridPattern = static_cast<int>(apvts.getRawParameterValue("beatgridPattern")->load());

    vfx.autowahOn = apvts.getRawParameterValue("autowahOn")->load() > 0.5f;
    vfx.autowahDivIndex = static_cast<int>(apvts.getRawParameterValue("autowahDiv")->load());
    vfx.autowahDepth = apvts.getRawParameterValue("autowahDepth")->load();

    vfx.autopanOn = apvts.getRawParameterValue("autopanOn")->load() > 0.5f;
    vfx.autopanDivIndex = static_cast<int>(apvts.getRawParameterValue("autopanDiv")->load());
    vfx.autopanDepth = apvts.getRawParameterValue("autopanDepth")->load();

    vfx.robotOn = apvts.getRawParameterValue("robotOn")->load() > 0.5f;
    vfx.robotFreq = apvts.getRawParameterValue("robotFreq")->load();
    vfx.robotMix = apvts.getRawParameterValue("robotMix")->load();

    vdjBank.process(mainBus, vfx, sendOnlyMode);

    // Master Dry/Wet blend for FX/EQ section
    const float fxMix = apvts.getRawParameterValue("fxDryWet")->load();
    if (fxMix < 0.999f)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* wet = mainBus.getWritePointer(ch);
            const auto* dry = dryBuffer.getReadPointer(ch);
            for (int s = 0; s < numSamples; ++s)
                wet[s] = dry[s] * (1.0f - fxMix) + wet[s] * fxMix;
        }
    }

    // 5. Sampler Pads (One-shots & Live Loop)
    const float samplerGain = apvts.getRawParameterValue("samplerVol")->load();
    sampler.process(mainBus, samplerGain, bpm);

    // 6. Piano / Synth + Stomp Pedals
    ardesy::dsp::SynthPedalParameters sp;
    sp.instrumentMode = static_cast<int>(apvts.getRawParameterValue("synthMode")->load());
    sp.volume = apvts.getRawParameterValue("synthVol")->load();
    sp.cutoffHz = apvts.getRawParameterValue("synthCutoff")->load();
    sp.resonance = apvts.getRawParameterValue("synthReso")->load();
    sp.attackSec = apvts.getRawParameterValue("synthAttack")->load();
    sp.releaseSec = apvts.getRawParameterValue("synthRelease")->load();
    sp.sustainPedal = apvts.getRawParameterValue("pedalSustain")->load() > 0.5f;
    sp.wahPedal = apvts.getRawParameterValue("pedalWah")->load();
    sp.overdriveStomp = apvts.getRawParameterValue("stompOverdrive")->load() > 0.5f;
    sp.chorusStomp = apvts.getRawParameterValue("stompChorus")->load() > 0.5f;
    sp.octaverStomp = apvts.getRawParameterValue("stompOctaver")->load() > 0.5f;
    synthPiano.processAndMix(mainBus, sp);

    // 7. Microphone / Vocal Booth + Talkover
    ardesy::dsp::MicParameters mp;
    mp.micOn = apvts.getRawParameterValue("micOn")->load() > 0.5f;
    mp.micSlotMode = apvts.getRawParameterValue("micSlotMode")->load() > 0.5f;
    mp.talkoverOn = apvts.getRawParameterValue("micTalkover")->load() > 0.5f;
    mp.talkoverDuckDb = apvts.getRawParameterValue("micDuckDb")->load();
    mp.micGainDb = apvts.getRawParameterValue("micGainDb")->load();
    mp.gateThresholdDb = apvts.getRawParameterValue("micGateDb")->load();
    mp.compAmount = apvts.getRawParameterValue("micComp")->load();
    mp.toneLowDb = apvts.getRawParameterValue("micToneLow")->load();
    mp.toneHighDb = apvts.getRawParameterValue("micToneHigh")->load();
    mp.vocalFxMode = static_cast<int>(apvts.getRawParameterValue("micFxMode")->load());
    mp.vocalFxMix = apvts.getRawParameterValue("micFxMix")->load();
    micChannel.process(mainBus, auxMicPtr, mp);

    // 8. Master Gain + Transparent Brickwall Safety Limiter (1.0 unity below -0.7 dBFS!)
    const float masterDb = apvts.getRawParameterValue("masterGain")->load();
    const float masterLin = std::abs(masterDb) < 0.02f ? 1.0f : juce::Decibels::decibelsToGain(masterDb);
    const bool limitOn = apvts.getRawParameterValue("limiterOn")->load() > 0.5f;

    float peakL = 0.0f;
    float peakR = 0.0f;
    bool limTripped = false;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* data = mainBus.getWritePointer(ch);
        for (int s = 0; s < numSamples; ++s)
        {
            float v = data[s] * masterLin;
            if (limitOn)
            {
                constexpr float knee = 0.92f;
                const float av = std::abs(v);
                if (av > knee)
                {
                    limTripped = true;
                    const float sign = v >= 0.0f ? 1.0f : -1.0f;
                    const float excess = av - knee;
                    v = sign * (knee + 0.07f * std::tanh(excess / 0.07f));
                }
            }
            data[s] = v;

            const float a = std::abs(v);
            if (ch == 0) peakL = std::max(peakL, a);
            else peakR = std::max(peakR, a);
        }
    }

    if (numChannels == 1)
        peakR = peakL;

    outLevelL.store(peakL);
    outLevelR.store(peakR);
    limiterEngaged.store(limTripped);
}

juce::AudioProcessorEditor* Ardesy61MasterFXProcessor::createEditor()
{
    return new Ardesy61MasterFXEditor(*this);
}

void Ardesy61MasterFXProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void Ardesy61MasterFXProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Ardesy61MasterFXProcessor();
}
