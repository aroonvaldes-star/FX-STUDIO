#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>
#include <algorithm>

namespace ardesy::dsp
{

struct FXParameters
{
    double bpm = 128.0;

    // 1. Echo / Dub Delay
    bool echoOn = false;
    int echoDivIndex = 2; // 0: 1/8, 1: 1/4, 2: 3/8, 3: 1/2, 4: 3/4, 5: 1/1
    float echoFeedback = 0.55f;
    float echoMix = 0.48f;

    // 2. Reverb
    bool reverbOn = false;
    float reverbSize = 0.68f;
    float reverbDamp = 0.38f;
    float reverbMix = 0.36f;

    // 3. Flanger / Jet
    bool flangerOn = false;
    float flangerRate = 0.35f;
    float flangerDepth = 0.72f;
    float flangerFeedback = 0.55f;
    float flangerMix = 0.55f;

    // 4. Roll / Beat Repeat
    bool rollOn = false;
    int rollDivIndex = 2; // 0: 1/16, 1: 1/8, 2: 1/4, 3: 1/2, 4: 1/1

    // 5. Vinyl Brake
    bool brakeOn = false;
    float brakeTimeSec = 0.95f;

    // 6. Bitcrusher / Lo-Fi
    bool crushOn = false;
    float crushAmount = 0.55f;
};

class DJEffectsRack
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 0.0 ? spec.sampleRate : 44100.0;
        const int maxSamples4Sec = static_cast<int>(sampleRate * 4.5) + 16;

        for (int ch = 0; ch < 2; ++ch)
        {
            echoBuf[ch].assign(static_cast<size_t>(maxSamples4Sec), 0.0f);
            flangerBuf[ch].assign(static_cast<size_t>(sampleRate * 0.05) + 64, 0.0f);
            rollBuf[ch].assign(static_cast<size_t>(maxSamples4Sec), 0.0f);
            brakeBuf[ch].assign(static_cast<size_t>(maxSamples4Sec), 0.0f);
        }

        echoToneLP.prepare(spec);
        echoToneLP.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        echoToneLP.setCutoffFrequency(4800.0f);
        echoToneLP.setResonance(0.707f);

        echoToneHP.prepare(spec);
        echoToneHP.setType(juce::dsp::StateVariableTPTFilterType::highpass);
        echoToneHP.setCutoffFrequency(200.0f);
        echoToneHP.setResonance(0.707f);

        reverb.prepare(spec);
        reverbWetBuf.setSize(2, static_cast<int>(spec.maximumBlockSize) + 256);
        reverbWetBuf.clear();

        echoSendSmooth.reset(sampleRate, 0.012);
        echoDelaySmooth.reset(sampleRate, 0.035);
        echoMixSmooth.reset(sampleRate, 0.015);
        reverbSendSmooth.reset(sampleRate, 0.015);
        reverbMixSmooth.reset(sampleRate, 0.020);
        flangerMixSmooth.reset(sampleRate, 0.015);
        crushMixSmooth.reset(sampleRate, 0.015);
        rollMixSmooth.reset(sampleRate, 0.008);
        brakeMixSmooth.reset(sampleRate, 0.012);

        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill(echoBuf[ch].begin(), echoBuf[ch].end(), 0.0f);
            std::fill(flangerBuf[ch].begin(), flangerBuf[ch].end(), 0.0f);
            std::fill(rollBuf[ch].begin(), rollBuf[ch].end(), 0.0f);
            std::fill(brakeBuf[ch].begin(), brakeBuf[ch].end(), 0.0f);
            crushHold[ch] = 0.0f;
            crushCounter[ch] = 0;
        }
        echoWritePos = 0;
        echoTailEnergy = 0.0f;
        flangerWritePos = 0;
        flangerPhase = 0.0;

        rollWritePos = 0;
        rollCaptureOrigin = 0;
        rollPlayOffset = 0;
        rollLoopLength = 1;
        wasRollOn = false;

        brakeWritePos = 0;
        brakeReadPos = 0.0;
        brakeSpeed = 1.0;
        wasBrakeOn = false;

        reverbTailSamplesLeft = 0;
        reverbWetBuf.clear();

        echoToneLP.reset();
        echoToneHP.reset();
        reverb.reset();

        echoSendSmooth.setCurrentAndTargetValue(0.0f);
        echoMixSmooth.setCurrentAndTargetValue(0.0f);
        reverbSendSmooth.setCurrentAndTargetValue(0.0f);
        reverbMixSmooth.setCurrentAndTargetValue(0.0f);
        flangerMixSmooth.setCurrentAndTargetValue(0.0f);
        crushMixSmooth.setCurrentAndTargetValue(0.0f);
        rollMixSmooth.setCurrentAndTargetValue(0.0f);
        brakeMixSmooth.setCurrentAndTargetValue(0.0f);
    }

    void process(juce::AudioBuffer<float>& buffer, const FXParameters& p, bool sendOnlyMode = false)
    {
        const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
        const int numSamples = buffer.getNumSamples();
        const double safeBpm = juce::jlimit(40.0, 240.0, p.bpm);
        const double secPerBeat = 60.0 / safeBpm;

        // Echo division multipliers (beats)
        static constexpr std::array<double, 6> echoBeats { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
        const double echoBeatMult = echoBeats[static_cast<size_t>(juce::jlimit(0, 5, p.echoDivIndex))];
        const float targetEchoDelaySamples = juce::jlimit(
            64.0f,
            static_cast<float>(echoBuf[0].size() - 8),
            static_cast<float>(secPerBeat * echoBeatMult * sampleRate));

        echoDelaySmooth.setTargetValue(targetEchoDelaySamples);
        echoSendSmooth.setTargetValue(p.echoOn ? 1.0f : 0.0f);
        echoMixSmooth.setTargetValue(p.echoMix);
        flangerMixSmooth.setTargetValue(p.flangerOn ? p.flangerMix : 0.0f);
        crushMixSmooth.setTargetValue(p.crushOn ? 1.0f : 0.0f);
        rollMixSmooth.setTargetValue(p.rollOn ? 1.0f : 0.0f);
        brakeMixSmooth.setTargetValue(p.brakeOn ? 1.0f : 0.0f);
        reverbSendSmooth.setTargetValue(p.reverbOn ? 1.0f : 0.0f);
        reverbMixSmooth.setTargetValue(p.reverbMix);

        if (p.reverbOn)
            reverbTailSamplesLeft = static_cast<int>(sampleRate * (1.2 + p.reverbSize * 3.2));

        // Roll division multipliers (beats)
        static constexpr std::array<double, 5> rollBeats { 0.125, 0.25, 0.5, 1.0, 2.0 };
        const double rollBeatMult = rollBeats[static_cast<size_t>(juce::jlimit(0, 4, p.rollDivIndex))];
        const int targetRollLen = juce::jlimit(
            128,
            static_cast<int>(rollBuf[0].size() - 16),
            static_cast<int>(secPerBeat * rollBeatMult * sampleRate));

        if (p.rollOn && !wasRollOn)
        {
            rollLoopLength = targetRollLen;
            rollCaptureOrigin = (rollWritePos - rollLoopLength + static_cast<int>(rollBuf[0].size()))
                              % static_cast<int>(rollBuf[0].size());
            rollPlayOffset = 0;
        }
        else if (p.rollOn)
        {
            rollLoopLength = targetRollLen;
        }
        wasRollOn = p.rollOn;

        // Vinyl Brake state transitions
        if (p.brakeOn && !wasBrakeOn)
        {
            brakeReadPos = static_cast<double>(brakeWritePos);
            brakeSpeed = 1.0;
        }
        wasBrakeOn = p.brakeOn;

        const double brakeTimeSafe = juce::jlimit(0.15, 3.5, static_cast<double>(p.brakeTimeSec));
        const double brakeDecayCoeff = std::exp(-3.6 / (brakeTimeSafe * sampleRate));

        // Bitcrusher parameters
        const int downsampleFactor = juce::jlimit(1, 30, 1 + static_cast<int>(p.crushAmount * p.crushAmount * 26.0f));
        const float bitSteps = std::pow(2.0f, juce::jmap(p.crushAmount, 14.0f, 3.2f));

        // Flanger LFO increment
        const double flangerInc = juce::MathConstants<double>::twoPi * juce::jlimit(0.05, 8.0, static_cast<double>(p.flangerRate)) / sampleRate;
        const int flangerSize = static_cast<int>(flangerBuf[0].size());
        const int echoSize = static_cast<int>(echoBuf[0].size());
        const int rollSize = static_cast<int>(rollBuf[0].size());
        const int brakeSize = static_cast<int>(brakeBuf[0].size());

        const bool echoActiveOrTail = p.echoOn || echoSendSmooth.isSmoothing() || echoTailEnergy > 0.00015f;
        const bool flangerActive = p.flangerOn || flangerMixSmooth.isSmoothing() || flangerMixSmooth.getCurrentValue() > 0.0001f;
        const bool crushActive = p.crushOn || crushMixSmooth.isSmoothing() || crushMixSmooth.getCurrentValue() > 0.0001f;
        const bool rollActive = p.rollOn || rollMixSmooth.isSmoothing() || rollMixSmooth.getCurrentValue() > 0.0001f;
        const bool brakeActive = p.brakeOn || brakeMixSmooth.isSmoothing() || brakeMixSmooth.getCurrentValue() > 0.0001f;

        if (reverbWetBuf.getNumSamples() < numSamples)
            reverbWetBuf.setSize(2, numSamples, false, false, true);

        float maxEchoOut = 0.0f;

        for (int s = 0; s < numSamples; ++s)
        {
            const float crushWet   = crushMixSmooth.getNextValue();
            const float flangerWet = flangerMixSmooth.getNextValue();
            const float echoSend   = echoSendSmooth.getNextValue();
            const float echoDelay  = echoDelaySmooth.getNextValue();
            const float echoMix    = echoMixSmooth.getNextValue();
            const float rollMix    = rollMixSmooth.getNextValue();
            const float brakeMix   = brakeMixSmooth.getNextValue();
            const float revSend    = reverbSendSmooth.getNextValue();

            flangerPhase += flangerInc;
            if (flangerPhase >= juce::MathConstants<double>::twoPi)
                flangerPhase -= juce::MathConstants<double>::twoPi;

            // Exponential Technics-style vinyl spin-down
            if (p.brakeOn)
                brakeSpeed *= brakeDecayCoeff;
            else
                brakeSpeed = 1.0;

            // Pre-read echo stereo channels for subtle dub ping-pong spread
            float echoReadL = 0.0f;
            float echoReadR = 0.0f;
            if (echoActiveOrTail)
            {
                const float rawL = readLinear(echoBuf[0], echoWritePos, echoDelay, echoSize);
                const float rawR = readLinear(echoBuf[1], echoWritePos, echoDelay * 1.015f, echoSize);
                echoReadL = echoToneHP.processSample(0, echoToneLP.processSample(0, rawL));
                echoReadR = echoToneHP.processSample(1, echoToneLP.processSample(1, rawR));
                maxEchoOut = std::max(maxEchoOut, std::max(std::abs(echoReadL), std::abs(echoReadR)));
            }

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float dryIn = buffer.getSample(ch, s);
                float x = dryIn;
                float sendOut = 0.0f;

                // Always keep rolling capture buffers warm so Roll & Vinyl Brake trigger instantaneously without glitches
                rollBuf[ch][static_cast<size_t>(rollWritePos)] = dryIn;
                brakeBuf[ch][static_cast<size_t>(brakeWritePos)] = dryIn;

                // --- 1. BITCRUSHER / LO-FI ---
                if (crushActive && crushWet > 0.0001f)
                {
                    if (++crushCounter[ch] >= downsampleFactor)
                    {
                        crushCounter[ch] = 0;
                        crushHold[ch] = std::round(x * bitSteps) / bitSteps;
                    }
                    if (sendOnlyMode)
                        sendOut += (crushHold[ch] - x) * crushWet;
                    else
                        x = x * (1.0f - crushWet) + crushHold[ch] * crushWet;
                }

                // --- 2. FLANGER / JET ---
                {
                    const double lfo = 0.5 * (1.0 + std::sin(flangerPhase + (ch == 1 ? 0.75 : 0.0)));
                    const float minDelay = static_cast<float>(0.0007 * sampleRate);
                    const float maxDelay = static_cast<float>((0.001 + 0.0075 * p.flangerDepth) * sampleRate);
                    const float dSamples = minDelay + static_cast<float>(lfo) * (maxDelay - minDelay);

                    if (flangerActive && flangerWet > 0.0001f)
                    {
                        const float delayed = readLinear(flangerBuf[ch], flangerWritePos, dSamples, flangerSize);
                        const float fb = juce::jlimit(0.0f, 0.85f, p.flangerFeedback);
                        flangerBuf[ch][static_cast<size_t>(flangerWritePos)] = std::tanh(x + delayed * fb * (p.flangerOn ? 1.0f : 0.0f));
                        if (sendOnlyMode)
                            sendOut += delayed * flangerWet * 0.7f;
                        else
                            x = x * (1.0f - flangerWet * 0.45f) + delayed * flangerWet * 0.75f;
                    }
                    else
                    {
                        flangerBuf[ch][static_cast<size_t>(flangerWritePos)] = x;
                    }
                }

                // --- 3. ROLL / BEAT REPEAT ---
                if (rollActive && rollMix > 0.0001f)
                {
                    const int idx = (rollCaptureOrigin + rollPlayOffset) % rollSize;
                    float looped = rollBuf[ch][static_cast<size_t>(idx)];
                    constexpr int xfade = 48;
                    if (rollPlayOffset < xfade)
                        looped *= static_cast<float>(rollPlayOffset) / static_cast<float>(xfade);
                    else if (rollPlayOffset > rollLoopLength - xfade)
                        looped *= static_cast<float>(std::max(0, rollLoopLength - rollPlayOffset)) / static_cast<float>(xfade);

                    if (!sendOnlyMode)
                        x = x * (1.0f - rollMix) + looped * rollMix;
                    else
                        sendOut += looped * rollMix * 0.7f;
                }

                // --- 4. VINYL BRAKE / TAPE STOP ---
                if (brakeActive && brakeMix > 0.0001f)
                {
                    float braked = 0.0f;
                    if (brakeSpeed > 0.015)
                    {
                        const int idx0 = static_cast<int>(brakeReadPos) % brakeSize;
                        const int idx1 = (idx0 + 1) % brakeSize;
                        const float frac = static_cast<float>(brakeReadPos - std::floor(brakeReadPos));
                        const float slowed = brakeBuf[ch][static_cast<size_t>(idx0)] * (1.0f - frac)
                                           + brakeBuf[ch][static_cast<size_t>(idx1)] * frac;
                        const float fade = static_cast<float>(juce::jlimit(0.0, 1.0, (brakeSpeed - 0.015) * 14.0));
                        braked = slowed * fade;
                    }
                    if (!sendOnlyMode)
                        x = x * (1.0f - brakeMix) + braked * brakeMix;
                    else
                        sendOut += (braked - x) * brakeMix;
                }

                // --- 5. ECHO / DUB DELAY (with stereo cross-feed & smooth natural tail) ---
                if (echoActiveOrTail)
                {
                    const float fb = juce::jlimit(0.0f, 0.88f, p.echoFeedback);
                    const float delayed = (ch == 0) ? echoReadL : echoReadR;
                    const float other   = (ch == 0) ? echoReadR : echoReadL;
                    const float feedbackSig = delayed * 0.82f + other * 0.18f;
                    echoBuf[ch][static_cast<size_t>(echoWritePos)] = std::tanh(x * echoSend + feedbackSig * fb);

                    if (sendOnlyMode)
                        sendOut += delayed * echoMix;
                    else
                        x = x * (1.0f - echoMix * 0.25f) + delayed * echoMix * 0.90f;
                }

                // Feed reverb send buffer cleanly
                reverbWetBuf.setSample(ch, s, (sendOnlyMode ? dryIn : x) * revSend);

                buffer.setSample(ch, s, sendOnlyMode ? (dryIn + sendOut) : x);
            }

            flangerWritePos = (flangerWritePos + 1) % flangerSize;
            echoWritePos    = (echoWritePos + 1) % echoSize;
            rollWritePos    = (rollWritePos + 1) % rollSize;
            if (rollActive)
                rollPlayOffset = (rollPlayOffset + 1) % std::max(1, rollLoopLength);

            brakeWritePos = (brakeWritePos + 1) % brakeSize;
            if (brakeActive)
            {
                brakeReadPos += brakeSpeed;
                if (brakeReadPos >= static_cast<double>(brakeSize))
                    brakeReadPos -= static_cast<double>(brakeSize);
            }
        }

        echoTailEnergy = std::max(maxEchoOut, echoTailEnergy * 0.92f);

        // --- 6. CLUB REVERB (100% wet buffer blended smoothly, natural tail on bypass!) ---
        if (reverbTailSamplesLeft > 0 || p.reverbOn)
        {
            juce::dsp::Reverb::Parameters revParams;
            revParams.roomSize   = juce::jlimit(0.1f, 0.96f, p.reverbSize);
            revParams.damping    = juce::jlimit(0.05f, 0.95f, p.reverbDamp);
            revParams.width      = 1.0f;
            revParams.freezeMode = 0.0f;
            revParams.wetLevel   = 1.0f;
            revParams.dryLevel   = 0.0f;
            reverb.setParameters(revParams);

            juce::dsp::AudioBlock<float> wetBlock(reverbWetBuf.getArrayOfWritePointers(), 2, static_cast<size_t>(numSamples));
            juce::dsp::ProcessContextReplacing<float> ctx(wetBlock);
            reverb.process(ctx);

            for (int s = 0; s < numSamples; ++s)
            {
                const float rMix = reverbMixSmooth.getNextValue();
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float cur = buffer.getSample(ch, s);
                    const float wet = reverbWetBuf.getSample(ch, s) * rMix * 0.95f;
                    buffer.setSample(ch, s, cur + wet);
                }
            }

            if (!p.reverbOn)
                reverbTailSamplesLeft = std::max(0, reverbTailSamplesLeft - numSamples);
        }
    }

private:
    static float readLinear(const std::vector<float>& buf, int writePos, float delaySamples, int size)
    {
        float readPos = static_cast<float>(writePos) - delaySamples;
        while (readPos < 0.0f)
            readPos += static_cast<float>(size);
        const int idx0 = static_cast<int>(readPos) % size;
        const int idx1 = (idx0 + 1) % size;
        const float frac = readPos - std::floor(readPos);
        return buf[static_cast<size_t>(idx0)] * (1.0f - frac) + buf[static_cast<size_t>(idx1)] * frac;
    }

    double sampleRate = 44100.0;

    std::array<std::vector<float>, 2> echoBuf;
    int echoWritePos = 0;
    float echoTailEnergy = 0.0f;
    juce::dsp::StateVariableTPTFilter<float> echoToneLP;
    juce::dsp::StateVariableTPTFilter<float> echoToneHP;

    std::array<std::vector<float>, 2> flangerBuf;
    int flangerWritePos = 0;
    double flangerPhase = 0.0;

    std::array<std::vector<float>, 2> rollBuf;
    int rollWritePos = 0;
    int rollCaptureOrigin = 0;
    int rollPlayOffset = 0;
    int rollLoopLength = 1;
    bool wasRollOn = false;

    std::array<std::vector<float>, 2> brakeBuf;
    int brakeWritePos = 0;
    double brakeReadPos = 0.0;
    double brakeSpeed = 1.0;
    bool wasBrakeOn = false;

    std::array<float, 2> crushHold { 0.0f, 0.0f };
    std::array<int, 2> crushCounter { 0, 0 };

    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> reverbWetBuf;
    int reverbTailSamplesLeft = 0;

    juce::SmoothedValue<float> echoSendSmooth { 0.0f };
    juce::SmoothedValue<float> echoDelaySmooth { 22050.0f };
    juce::SmoothedValue<float> echoMixSmooth { 0.48f };
    juce::SmoothedValue<float> reverbSendSmooth { 0.0f };
    juce::SmoothedValue<float> reverbMixSmooth { 0.36f };
    juce::SmoothedValue<float> flangerMixSmooth { 0.0f };
    juce::SmoothedValue<float> crushMixSmooth { 0.0f };
    juce::SmoothedValue<float> rollMixSmooth { 0.0f };
    juce::SmoothedValue<float> brakeMixSmooth { 0.0f };
};

} // namespace ardesy::dsp
