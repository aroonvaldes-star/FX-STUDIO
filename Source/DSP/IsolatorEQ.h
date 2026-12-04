#pragma once

#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <algorithm>

namespace ardesy::dsp
{

class IsolatorEQ
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 0.0 ? spec.sampleRate : 44100.0;

        lowPassLow.prepare(spec);
        lowPassLow.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        lowPassLow.setCutoffFrequency(250.0f);

        highPassLow.prepare(spec);
        highPassLow.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
        highPassLow.setCutoffFrequency(250.0f);

        lowPassMid.prepare(spec);
        lowPassMid.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
        lowPassMid.setCutoffFrequency(2500.0f);

        highPassHigh.prepare(spec);
        highPassHigh.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
        highPassHigh.setCutoffFrequency(2500.0f);

        allPassHighAlign.prepare(spec);
        allPassHighAlign.setType(juce::dsp::LinkwitzRileyFilterType::allpass);
        allPassHighAlign.setCutoffFrequency(2500.0f);

        colorFilter.prepare(spec);
        colorFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        colorFilter.setCutoffFrequency(18000.0f);
        colorFilter.setResonance(0.707f);

        lowGain.reset(sampleRate, 0.012);
        midGain.reset(sampleRate, 0.012);
        highGain.reset(sampleRate, 0.012);
        eqEngageMix.reset(sampleRate, 0.010);
        filterMix.reset(sampleRate, 0.012);
        filterCutoff.reset(sampleRate, 0.012);
        filterResonance.reset(sampleRate, 0.012);

        reset();
    }

    void reset()
    {
        lowPassLow.reset();
        highPassLow.reset();
        lowPassMid.reset();
        highPassHigh.reset();
        allPassHighAlign.reset();
        colorFilter.reset();

        lowGain.setCurrentAndTargetValue(1.0f);
        midGain.setCurrentAndTargetValue(1.0f);
        highGain.setCurrentAndTargetValue(1.0f);
        eqEngageMix.setCurrentAndTargetValue(0.0f);
        filterMix.setCurrentAndTargetValue(0.0f);
        filterCutoff.setCurrentAndTargetValue(18000.0f);
        filterResonance.setCurrentAndTargetValue(0.707f);
    }

    void setParameters(float lowDb, float midDb, float highDb,
                       bool killLow, bool killMid, bool killHigh,
                       float colorFilterPos, float colorResonance)
    {
        auto dbToIsolatorGain = [](float db, bool killed) -> float
        {
            if (killed || db <= -23.5f)
                return 0.0f;
            return juce::Decibels::decibelsToGain(db);
        };

        const bool eqNeutral = !killLow && !killMid && !killHigh
                            && std::abs(lowDb) < 0.08f
                            && std::abs(midDb) < 0.08f
                            && std::abs(highDb) < 0.08f;

        eqEngageMix.setTargetValue(eqNeutral ? 0.0f : 1.0f);
        lowGain.setTargetValue(dbToIsolatorGain(lowDb, killLow));
        midGain.setTargetValue(dbToIsolatorGain(midDb, killMid));
        highGain.setTargetValue(dbToIsolatorGain(highDb, killHigh));

        const float absPos = std::abs(colorFilterPos);
        if (absPos < 0.018f)
        {
            filterMix.setTargetValue(0.0f);
            filterCutoff.setTargetValue(isLowPassMode ? 19000.0f : 25.0f);
        }
        else
        {
            const float normalized = juce::jlimit(0.0f, 1.0f, (absPos - 0.018f) / 0.982f);
            filterMix.setTargetValue(juce::jlimit(0.0f, 1.0f, normalized * 7.5f));

            if (colorFilterPos < 0.0f)
            {
                if (!isLowPassMode)
                {
                    colorFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
                    colorFilter.reset();
                    isLowPassMode = true;
                }
                const float cutoff = 18000.0f * std::pow(65.0f / 18000.0f, normalized);
                filterCutoff.setTargetValue(cutoff);
            }
            else
            {
                if (isLowPassMode)
                {
                    colorFilter.setType(juce::dsp::StateVariableTPTFilterType::highpass);
                    colorFilter.reset();
                    isLowPassMode = false;
                }
                const float cutoff = 25.0f * std::pow(11500.0f / 25.0f, normalized);
                filterCutoff.setTargetValue(cutoff);
            }
        }

        filterResonance.setTargetValue(juce::jmap(juce::jlimit(0.0f, 1.0f, colorResonance), 0.707f, 6.0f));
    }

    bool isEffectivelyBypassed() const
    {
        return !eqEngageMix.isSmoothing() && eqEngageMix.getCurrentValue() <= 0.0001f
            && !filterMix.isSmoothing() && filterMix.getCurrentValue() <= 0.0001f;
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        // True zero-coloration pass-through when EQ & Color Filter are neutral
        if (isEffectivelyBypassed())
            return;

        const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
        const int numSamples = buffer.getNumSamples();

        const bool runEQ = eqEngageMix.isSmoothing() || eqEngageMix.getCurrentValue() > 0.0001f;
        const bool runFilter = filterMix.isSmoothing() || filterMix.getCurrentValue() > 0.0001f;

        for (int s = 0; s < numSamples; ++s)
        {
            const float eqWet = eqEngageMix.getNextValue();
            const float gLow  = lowGain.getNextValue();
            const float gMid  = midGain.getNextValue();
            const float gHigh = highGain.getNextValue();

            const float fMix = filterMix.getNextValue();
            const float fCut = juce::jlimit(20.0f, static_cast<float>(sampleRate * 0.45), filterCutoff.getNextValue());
            const float fRes = filterResonance.getNextValue();

            if (runFilter)
            {
                colorFilter.setCutoffFrequency(fCut);
                colorFilter.setResonance(fRes);
            }

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float x = buffer.getSample(ch, s);
                float y = x;

                if (runEQ)
                {
                    const float lowRaw   = lowPassLow.processSample(ch, x);
                    const float lowBand  = allPassHighAlign.processSample(ch, lowRaw);
                    const float midHigh  = highPassLow.processSample(ch, x);
                    const float midBand  = lowPassMid.processSample(ch, midHigh);
                    const float highBand = highPassHigh.processSample(ch, midHigh);

                    const float eqOut = lowBand * gLow + midBand * gMid + highBand * gHigh;
                    y = x * (1.0f - eqWet) + eqOut * eqWet;
                }

                if (runFilter)
                {
                    const float filtered = colorFilter.processSample(ch, y);
                    y = y * (1.0f - fMix) + filtered * fMix;
                }

                buffer.setSample(ch, s, y);
            }
        }
    }

private:
    double sampleRate = 44100.0;
    bool isLowPassMode = true;

    juce::dsp::LinkwitzRileyFilter<float> lowPassLow;
    juce::dsp::LinkwitzRileyFilter<float> highPassLow;
    juce::dsp::LinkwitzRileyFilter<float> lowPassMid;
    juce::dsp::LinkwitzRileyFilter<float> highPassHigh;
    juce::dsp::LinkwitzRileyFilter<float> allPassHighAlign;

    juce::dsp::StateVariableTPTFilter<float> colorFilter;

    juce::SmoothedValue<float> lowGain { 1.0f };
    juce::SmoothedValue<float> midGain { 1.0f };
    juce::SmoothedValue<float> highGain { 1.0f };
    juce::SmoothedValue<float> eqEngageMix { 0.0f };
    juce::SmoothedValue<float> filterMix { 0.0f };
    juce::SmoothedValue<float> filterCutoff { 18000.0f };
    juce::SmoothedValue<float> filterResonance { 0.707f };
};

} // namespace ardesy::dsp
