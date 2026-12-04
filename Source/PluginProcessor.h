#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>

#include "DSP/IsolatorEQ.h"
#include "DSP/LiveStemsEngine.h"
#include "DSP/StemDeckEngine.h"
#include "DSP/DJEffectsRack.h"
#include "DSP/VDJEffectsBank.h"
#include "DSP/SamplerEngine.h"
#include "DSP/SynthPianoEngine.h"
#include "DSP/MicChannel.h"

class Ardesy61MasterFXProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kNumPresets = 5;

    Ardesy61MasterFXProcessor();
    ~Ardesy61MasterFXProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
   #endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    juce::AudioProcessorParameter* getBypassParameter() const override;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return kNumPresets; }
    int getCurrentProgram() override { return currentPresetIndex; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    ardesy::dsp::LiveStemsEngine& getLiveStems() { return liveStems; }
    ardesy::dsp::StemDeckEngine& getStemDeck() { return stemDeck; }
    ardesy::dsp::SamplerEngine& getSampler() { return sampler; }
    ardesy::dsp::SynthPianoEngine& getSynthPiano() { return synthPiano; }
    ardesy::dsp::MicChannel& getMicChannel() { return micChannel; }

    // Real-time telemetry for UI
    float getOutLevelL() const { return outLevelL.load(); }
    float getOutLevelR() const { return outLevelR.load(); }
    float getMicLevel() const { return micChannel.getMicPeakLevel(); }
    bool isMicDucking() const { return micChannel.isDuckingActive(); }
    bool isLimiterEngaged() const { return limiterEngaged.load(); }
    double getEffectiveBpm() const { return effectiveBpm.load(); }
    bool isHostBpmDetected() const { return hostBpmDetected.load(); }

    void registerTapTempo();
    void panicStopAll();
    void resetLiveStems();

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void setParamPlain(const juce::String& id, float plainValue);

    juce::AudioProcessorValueTreeState apvts;
    int currentPresetIndex = 0;

    ardesy::dsp::LiveStemsEngine liveStems;
    ardesy::dsp::StemDeckEngine stemDeck;
    ardesy::dsp::IsolatorEQ isolatorEQ;
    ardesy::dsp::DJEffectsRack fxRack;
    ardesy::dsp::VDJEffectsBank vdjBank;
    ardesy::dsp::SamplerEngine sampler;
    ardesy::dsp::SynthPianoEngine synthPiano;
    ardesy::dsp::MicChannel micChannel;

    juce::AudioBuffer<float> dryBuffer;

    std::atomic<float> outLevelL { 0.0f };
    std::atomic<float> outLevelR { 0.0f };
    std::atomic<bool> limiterEngaged { false };
    std::atomic<double> effectiveBpm { 128.0 };
    std::atomic<bool> hostBpmDetected { false };
    std::atomic<bool> pendingResetTails { false };

    // Tap tempo state (UI thread)
    double lastTapTimeMs = 0.0;
    double smoothedTapBpm = 128.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Ardesy61MasterFXProcessor)
};
