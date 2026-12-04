#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

namespace ardesy::dsp
{

struct MicParameters
{
    bool micOn = false;
    bool micSlotMode = false;     // false = Aux/Sidechain + Music Mix; true = Direct Mic FX Slot
    bool talkoverOn = false;      // Ducks music when speaking (or manual duck if no Aux bus)
    float talkoverDuckDb = -10.0f;
    float micGainDb = 0.0f;
    float gateThresholdDb = -42.0f;
    float compAmount = 0.45f;     // 0..1
    float toneLowDb = 0.0f;       // -12..+12
    float toneHighDb = 2.0f;      // -12..+12
    int vocalFxMode = 0;          // 0: Clean, 1: Radio/Megaphone, 2: Club Echo, 3: Stadium Verb, 4: Robot
    float vocalFxMix = 0.40f;
};

class MicChannel
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 0.0 ? spec.sampleRate : 44100.0;

        juce::dsp::ProcessSpec monoSpec { sampleRate, spec.maximumBlockSize, 1 };

        hpClean.prepare(monoSpec);
        hpClean.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        hpClean.setCutoffFrequency(85.0f);

        radioHP.prepare(monoSpec);
        radioHP.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        radioHP.setCutoffFrequency(520.0f);

        radioLP.prepare(monoSpec);
        radioLP.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        radioLP.setCutoffFrequency(2900.0f);

        lowShelf.prepare(monoSpec);
        highShelf.prepare(monoSpec);
        lastToneLowDb = -999.0f;
        lastToneHighDb = -999.0f;
        updateToneFilters(0.0f, 2.0f);

        vocalDelayBuf.assign(static_cast<size_t>(sampleRate * 1.2) + 32, 0.0f);
        vocalDelayWrite = 0;

        vocalReverb.prepare(spec);
        vocalTempBuf.setSize(2, static_cast<int>(spec.maximumBlockSize) + 256);

        gateEnvSmooth.reset(sampleRate, 0.020);
        duckGainSmooth.reset(sampleRate, 0.055);
        talkoverHoldSamples = static_cast<int>(sampleRate * 0.38);

        reset();
    }

    void reset()
    {
        hpClean.reset();
        radioHP.reset();
        radioLP.reset();
        lowShelf.reset();
        highShelf.reset();
        std::fill(vocalDelayBuf.begin(), vocalDelayBuf.end(), 0.0f);
        vocalDelayWrite = 0;
        vocalReverb.reset();
        compEnv = 0.0f;
        robotPhase = 0.0;
        talkoverHoldCounter = 0;
        gateEnvSmooth.setCurrentAndTargetValue(0.0f);
        duckGainSmooth.setCurrentAndTargetValue(1.0f);
        micPeakLevel.store(0.0f);
        duckingActive.store(false);
    }

    float getMicPeakLevel() const { return micPeakLevel.load(); }
    bool isDuckingActive() const { return duckingActive.load(); }

    void process(juce::AudioBuffer<float>& mainBuffer,
                 const juce::AudioBuffer<float>* auxMicBuffer,
                 const MicParameters& p)
    {
        const int numSamples = mainBuffer.getNumSamples();
        const int mainCh = juce::jmin(mainBuffer.getNumChannels(), 2);

        if (!p.micOn)
        {
            // Smoothly restore duck gain if mic was turned off mid-talkover
            duckGainSmooth.setTargetValue(1.0f);
            if (duckGainSmooth.isSmoothing() || duckGainSmooth.getCurrentValue() < 0.999f)
            {
                for (int s = 0; s < numSamples; ++s)
                {
                    const float g = duckGainSmooth.getNextValue();
                    for (int ch = 0; ch < mainCh; ++ch)
                        mainBuffer.setSample(ch, s, mainBuffer.getSample(ch, s) * g);
                }
            }
            micPeakLevel.store(micPeakLevel.load() * 0.85f);
            duckingActive.store(false);
            return;
        }

        const bool useAux = (!p.micSlotMode && auxMicBuffer != nullptr && auxMicBuffer->getNumChannels() > 0);
        if (!p.micSlotMode && !useAux)
        {
            // No sidechain/aux mic bus connected (standard Virtual DJ Master FX stereo slot):
            // allow clean smooth manual Talkover ducking whenever TALKOVER is active!
            const float targetDuck = p.talkoverOn ? juce::Decibels::decibelsToGain(p.talkoverDuckDb) : 1.0f;
            duckGainSmooth.setTargetValue(targetDuck);
            duckingActive.store(p.talkoverOn);

            if (p.talkoverOn || duckGainSmooth.isSmoothing() || duckGainSmooth.getCurrentValue() < 0.999f)
            {
                for (int s = 0; s < numSamples; ++s)
                {
                    const float g = duckGainSmooth.getNextValue();
                    for (int ch = 0; ch < mainCh; ++ch)
                        mainBuffer.setSample(ch, s, mainBuffer.getSample(ch, s) * g);
                }
            }
            micPeakLevel.store(0.0f);
            return;
        }

        if (vocalTempBuf.getNumSamples() < numSamples)
            vocalTempBuf.setSize(2, numSamples, false, false, true);

        updateToneFilters(p.toneLowDb, p.toneHighDb);

        const float inputGain = juce::Decibels::decibelsToGain(p.micGainDb);
        const float gateThresh = juce::Decibels::decibelsToGain(p.gateThresholdDb);
        const float compRatio = 1.0f + p.compAmount * 7.0f;
        const float compThresh = juce::jmap(p.compAmount, 0.7f, 0.12f);
        const float compMakeup = 1.0f + p.compAmount * 1.25f;

        const int delaySamples = juce::jlimit(64, static_cast<int>(vocalDelayBuf.size()) - 8,
                                              static_cast<int>(sampleRate * 0.28));
        const double robotInc = juce::MathConstants<double>::twoPi * 68.0 / sampleRate;

        float blockPeak = 0.0f;

        for (int s = 0; s < numSamples; ++s)
        {
            float m = 0.0f;
            if (useAux)
            {
                m = auxMicBuffer->getSample(0, s);
                if (auxMicBuffer->getNumChannels() > 1)
                    m = 0.5f * (m + auxMicBuffer->getSample(1, s));
            }
            else
            {
                m = mainBuffer.getSample(0, s);
                if (mainCh > 1)
                    m = 0.5f * (m + mainBuffer.getSample(1, s));
            }

            m *= inputGain;

            // Sub-rumble HPF (85 Hz)
            m = hpClean.processSample(0, m);

            // Smooth Noise Gate
            const float absM = std::abs(m);
            gateEnvSmooth.setTargetValue(absM > gateThresh ? 1.0f : 0.0f);
            m *= gateEnvSmooth.getNextValue();

            // Smooth Vocal Compressor
            const float envCoeff = absM > compEnv ? 0.08f : 0.002f;
            compEnv += envCoeff * (absM - compEnv);
            if (compEnv > compThresh && compEnv > 0.0001f)
            {
                const float over = compEnv / compThresh;
                const float gainRed = std::pow(over, (1.0f / compRatio) - 1.0f);
                m *= gainRed;
            }
            m *= compMakeup;

            // 2-Band Vocal Tone
            m = lowShelf.processSample(m);
            m = highShelf.processSample(m);

            // Vocal FX Mode
            float fxSig = m;
            switch (p.vocalFxMode)
            {
                case 1: // RADIO / MEGAPHONE
                {
                    float r = radioLP.processSample(0, radioHP.processSample(0, m));
                    r = std::tanh(r * 3.5f) * 0.85f;
                    fxSig = m * (1.0f - p.vocalFxMix) + r * p.vocalFxMix;
                    break;
                }
                case 2: // CLUB ECHO
                {
                    int rp = vocalDelayWrite - delaySamples;
                    if (rp < 0) rp += static_cast<int>(vocalDelayBuf.size());
                    const float delayed = vocalDelayBuf[static_cast<size_t>(rp)];
                    vocalDelayBuf[static_cast<size_t>(vocalDelayWrite)] = std::tanh(m + delayed * 0.45f);
                    vocalDelayWrite = (vocalDelayWrite + 1) % static_cast<int>(vocalDelayBuf.size());
                    fxSig = m + delayed * p.vocalFxMix * 0.85f;
                    break;
                }
                case 4: // ROBOT / RING MOD
                {
                    robotPhase += robotInc;
                    if (robotPhase >= juce::MathConstants<double>::twoPi)
                        robotPhase -= juce::MathConstants<double>::twoPi;
                    const float ring = m * static_cast<float>(std::sin(robotPhase));
                    fxSig = m * (1.0f - p.vocalFxMix) + ring * p.vocalFxMix * 1.4f;
                    break;
                }
                default: // 0: CLEAN, 3: STADIUM VERB
                    fxSig = m;
                    break;
            }

            blockPeak = std::max(blockPeak, std::abs(fxSig));
            vocalTempBuf.setSample(0, s, fxSig);
            vocalTempBuf.setSample(1, s, fxSig);
        }

        // Stadium Reverb (Mode 3)
        if (p.vocalFxMode == 3)
        {
            juce::dsp::Reverb::Parameters rp;
            rp.roomSize = 0.82f;
            rp.damping = 0.35f;
            rp.width = 1.0f;
            rp.wetLevel = p.vocalFxMix * 0.85f;
            rp.dryLevel = 1.0f;
            vocalReverb.setParameters(rp);

            juce::dsp::AudioBlock<float> vBlock(vocalTempBuf.getArrayOfWritePointers(), 2, static_cast<size_t>(numSamples));
            juce::dsp::ProcessContextReplacing<float> ctx(vBlock);
            vocalReverb.process(ctx);
        }

        micPeakLevel.store(blockPeak);

        if (p.micSlotMode)
        {
            duckingActive.store(false);
            for (int ch = 0; ch < mainCh; ++ch)
                mainBuffer.copyFrom(ch, 0, vocalTempBuf, ch, 0, numSamples);
        }
        else
        {
            // Genuine speech-triggered Auto-Talkover with smooth 380ms hold!
            if (p.talkoverOn && blockPeak > 0.025f)
                talkoverHoldCounter = talkoverHoldSamples;
            else
                talkoverHoldCounter = std::max(0, talkoverHoldCounter - numSamples);

            const bool shouldDuck = p.talkoverOn && (talkoverHoldCounter > 0);
            duckingActive.store(shouldDuck);

            const float targetDuck = shouldDuck ? juce::Decibels::decibelsToGain(p.talkoverDuckDb) : 1.0f;
            duckGainSmooth.setTargetValue(targetDuck);

            for (int s = 0; s < numSamples; ++s)
            {
                const float duck = duckGainSmooth.getNextValue();
                for (int ch = 0; ch < mainCh; ++ch)
                {
                    const float music = mainBuffer.getSample(ch, s) * duck;
                    const float vocal = vocalTempBuf.getSample(ch, s);
                    mainBuffer.setSample(ch, s, music + vocal);
                }
            }
        }
    }

private:
    void updateToneFilters(float lowDb, float highDb)
    {
        if (std::abs(lowDb - lastToneLowDb) > 0.05f)
        {
            lastToneLowDb = lowDb;
            *lowShelf.coefficients = *juce::dsp::IIR::Coefficients<float>::makeLowShelf(
                sampleRate, 180.0f, 0.707f, juce::Decibels::decibelsToGain(lowDb));
        }
        if (std::abs(highDb - lastToneHighDb) > 0.05f)
        {
            lastToneHighDb = highDb;
            *highShelf.coefficients = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
                sampleRate, 4500.0f, 0.707f, juce::Decibels::decibelsToGain(highDb));
        }
    }

    double sampleRate = 44100.0;
    float lastToneLowDb = -999.0f;
    float lastToneHighDb = -999.0f;

    juce::dsp::StateVariableTPTFilter<float> hpClean;
    juce::dsp::StateVariableTPTFilter<float> radioHP;
    juce::dsp::StateVariableTPTFilter<float> radioLP;
    juce::dsp::IIR::Filter<float> lowShelf;
    juce::dsp::IIR::Filter<float> highShelf;

    std::vector<float> vocalDelayBuf;
    int vocalDelayWrite = 0;

    juce::dsp::Reverb vocalReverb;
    juce::AudioBuffer<float> vocalTempBuf;

    juce::SmoothedValue<float> gateEnvSmooth { 0.0f };
    juce::SmoothedValue<float> duckGainSmooth { 1.0f };
    float compEnv = 0.0f;
    double robotPhase = 0.0;
    int talkoverHoldSamples = 16000;
    int talkoverHoldCounter = 0;

    std::atomic<float> micPeakLevel { 0.0f };
    std::atomic<bool> duckingActive { false };
};

} // namespace ardesy::dsp
