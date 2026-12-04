#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>
#include <algorithm>

namespace ardesy::dsp
{

struct VDJExtraFXParameters
{
    double bpm = 128.0;

    // --- BANK B: VDJ COLOR FX ---
    // 7. Cut / Trance Gate
    bool cutOn = false;
    int cutDivIndex = 1;      // 0: 1/16, 1: 1/8, 2: 1/4, 3: 1/2
    float cutDepth = 0.90f;

    // 8. Distortion / Overdrive
    bool distOn = false;
    float distDrive = 0.60f;
    float distTone = 0.65f;
    float distMix = 0.70f;

    // 9. Noise Sweep (VDJ Noise Color FX)
    bool noiseOn = false;
    float noiseColor = 0.35f; // -1..+1 (dark wind -> bright club hiss)
    float noiseLevel = 0.40f;

    // 10. Spiral (Pitch-shifting feedback delay)
    bool spiralOn = false;
    float spiralPitch = 5.0f; // -12..+12 semitones per repeat
    float spiralMix = 0.50f;

    // 11. Pitch Shift (real-time +-12 st)
    bool pitchOn = false;
    float pitchSemis = 0.0f;  // -12..+12
    float pitchMix = 1.0f;

    // 12. Phaser (stereo 4-stage allpass)
    bool phaserOn = false;
    float phaserRate = 0.45f; // Hz
    float phaserDepth = 0.75f;
    float phaserMix = 0.60f;

    // --- BANK C: VDJ BEAT & TURNTABLIST FX ---
    // 13. Backspin
    bool backspinOn = false;
    float backspinTime = 0.75f; // 0.25..2.0s

    // 14. Reverse / Flippin
    bool reverseOn = false;
    int reverseDivIndex = 2; // 0: 1/2, 1: 1/1, 2: 2/1 beats

    // 15. BeatGrid / Slicer
    bool beatgridOn = false;
    int beatgridPattern = 0; // 0: STUTTER, 1: SHUFFLE, 2: BOUNCE, 3: HALF-STEP

    // 16. Auto-Wah (BPM Filter LFO)
    bool autowahOn = false;
    int autowahDivIndex = 2; // 0: 1/4, 1: 1/2, 2: 1/1, 3: 2/1, 4: 4/1
    float autowahDepth = 0.75f;

    // 17. Auto-Pan (BPM Stereo Pan)
    bool autopanOn = false;
    int autopanDivIndex = 1; // 0: 1/8, 1: 1/4, 2: 1/2, 3: 1/1, 4: 2/1
    float autopanDepth = 0.85f;

    // 18. Robot / Ring Mod
    bool robotOn = false;
    float robotFreq = 110.0f; // 30..650 Hz
    float robotMix = 0.70f;
};

class VDJEffectsBank
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 0.0 ? spec.sampleRate : 44100.0;

        const int buf3Sec = static_cast<int>(sampleRate * 3.5) + 64;
        const int pitchBufLen = static_cast<int>(sampleRate * 0.12) + 64; // 120ms grain buffer

        for (size_t ch = 0; ch < 2; ++ch)
        {
            spiralBuf[ch].assign(static_cast<size_t>(buf3Sec), 0.0f);
            pitchBuf[ch].assign(static_cast<size_t>(pitchBufLen), 0.0f);
            backspinBuf[ch].assign(static_cast<size_t>(buf3Sec), 0.0f);
            reverseBuf[ch].assign(static_cast<size_t>(buf3Sec), 0.0f);
            beatgridBuf[ch].assign(static_cast<size_t>(sampleRate * 4.5) + 64, 0.0f);
        }

        distToneLP.prepare(spec);
        distToneLP.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        distToneLP.setResonance(0.707f);

        noiseFilter.prepare(spec);
        noiseFilter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
        noiseFilter.setResonance(2.8f);

        autowahFilter.prepare(spec);
        autowahFilter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
        autowahFilter.setResonance(3.2f);

        cutMixSmooth.reset(sampleRate, 0.008);
        distMixSmooth.reset(sampleRate, 0.012);
        noiseMixSmooth.reset(sampleRate, 0.015);
        spiralSendSmooth.reset(sampleRate, 0.015);
        pitchMixSmooth.reset(sampleRate, 0.015);
        phaserMixSmooth.reset(sampleRate, 0.015);
        backspinMixSmooth.reset(sampleRate, 0.008);
        reverseMixSmooth.reset(sampleRate, 0.010);
        beatgridMixSmooth.reset(sampleRate, 0.010);
        autowahMixSmooth.reset(sampleRate, 0.015);
        autopanMixSmooth.reset(sampleRate, 0.015);
        robotMixSmooth.reset(sampleRate, 0.012);

        reset();
    }

    void reset()
    {
        for (size_t ch = 0; ch < 2; ++ch)
        {
            std::fill(spiralBuf[ch].begin(), spiralBuf[ch].end(), 0.0f);
            std::fill(pitchBuf[ch].begin(), pitchBuf[ch].end(), 0.0f);
            std::fill(backspinBuf[ch].begin(), backspinBuf[ch].end(), 0.0f);
            std::fill(reverseBuf[ch].begin(), reverseBuf[ch].end(), 0.0f);
            std::fill(beatgridBuf[ch].begin(), beatgridBuf[ch].end(), 0.0f);
            phaserState[ch].fill(0.0f);
            phaserFb[ch] = 0.0f;
        }

        cutPhase = 0.0;
        cutGateEnv = 1.0f;
        spiralWritePos = 0;
        spiralGrainPhase = 0.0;
        spiralTailEnergy = 0.0f;
        pitchWritePos = 0;
        pitchGrainPhase = 0.0;
        phaserPhase = 0.0;

        backspinWritePos = 0;
        backspinReadPos = 0.0;
        backspinSpeed = 1.0;
        backspinElapsed = 0.0;
        wasBackspinOn = false;

        reverseWritePos = 0;
        reverseAnchorPos = 0;
        reverseOffset = 0;
        wasReverseOn = false;

        beatgridWritePos = 0;
        beatgridCaptureStart = 0;
        beatgridStepSample = 0;
        beatgridStepIndex = 0;
        wasBeatgridOn = false;

        autowahPhase = 0.0;
        autopanPhase = 0.0;
        robotPhase = 0.0;

        distToneLP.reset();
        noiseFilter.reset();
        autowahFilter.reset();

        cutMixSmooth.setCurrentAndTargetValue(0.0f);
        distMixSmooth.setCurrentAndTargetValue(0.0f);
        noiseMixSmooth.setCurrentAndTargetValue(0.0f);
        spiralSendSmooth.setCurrentAndTargetValue(0.0f);
        pitchMixSmooth.setCurrentAndTargetValue(0.0f);
        phaserMixSmooth.setCurrentAndTargetValue(0.0f);
        backspinMixSmooth.setCurrentAndTargetValue(0.0f);
        reverseMixSmooth.setCurrentAndTargetValue(0.0f);
        beatgridMixSmooth.setCurrentAndTargetValue(0.0f);
        autowahMixSmooth.setCurrentAndTargetValue(0.0f);
        autopanMixSmooth.setCurrentAndTargetValue(0.0f);
        robotMixSmooth.setCurrentAndTargetValue(0.0f);
    }

    void process(juce::AudioBuffer<float>& buffer, const VDJExtraFXParameters& p, bool sendOnlyMode = false)
    {
        const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
        const int numSamples = buffer.getNumSamples();
        const double safeBpm = juce::jlimit(40.0, 240.0, p.bpm);
        const double secPerBeat = 60.0 / safeBpm;

        // Keep capture rings warm so Backspin / Reverse / BeatGrid engage instantaneously
        const int bsSize = static_cast<int>(backspinBuf[0].size());
        const int revSize = static_cast<int>(reverseBuf[0].size());
        const int bgSize = static_cast<int>(beatgridBuf[0].size());
        const int pitchSize = static_cast<int>(pitchBuf[0].size());
        const int spiralSize = static_cast<int>(spiralBuf[0].size());

        // Set smooth targets
        cutMixSmooth.setTargetValue(p.cutOn ? 1.0f : 0.0f);
        distMixSmooth.setTargetValue(p.distOn ? p.distMix : 0.0f);
        noiseMixSmooth.setTargetValue(p.noiseOn ? p.noiseLevel : 0.0f);
        spiralSendSmooth.setTargetValue(p.spiralOn ? 1.0f : 0.0f);
        pitchMixSmooth.setTargetValue(p.pitchOn ? p.pitchMix : 0.0f);
        phaserMixSmooth.setTargetValue(p.phaserOn ? p.phaserMix : 0.0f);
        backspinMixSmooth.setTargetValue(p.backspinOn ? 1.0f : 0.0f);
        reverseMixSmooth.setTargetValue(p.reverseOn ? 1.0f : 0.0f);
        beatgridMixSmooth.setTargetValue(p.beatgridOn ? 1.0f : 0.0f);
        autowahMixSmooth.setTargetValue(p.autowahOn ? 1.0f : 0.0f);
        autopanMixSmooth.setTargetValue(p.autopanOn ? p.autopanDepth : 0.0f);
        robotMixSmooth.setTargetValue(p.robotOn ? p.robotMix : 0.0f);

        // Quick check: if every single extra FX is completely idle, only update rolling capture buffers and return bit-exact!
        const bool anyActive =
               p.cutOn      || cutMixSmooth.isSmoothing()      || cutMixSmooth.getCurrentValue() > 0.0001f
            || p.distOn     || distMixSmooth.isSmoothing()     || distMixSmooth.getCurrentValue() > 0.0001f
            || p.noiseOn    || noiseMixSmooth.isSmoothing()    || noiseMixSmooth.getCurrentValue() > 0.0001f
            || p.spiralOn   || spiralSendSmooth.isSmoothing()  || spiralTailEnergy > 0.00015f
            || p.pitchOn    || pitchMixSmooth.isSmoothing()    || pitchMixSmooth.getCurrentValue() > 0.0001f
            || p.phaserOn   || phaserMixSmooth.isSmoothing()   || phaserMixSmooth.getCurrentValue() > 0.0001f
            || p.backspinOn || backspinMixSmooth.isSmoothing() || backspinMixSmooth.getCurrentValue() > 0.0001f
            || p.reverseOn  || reverseMixSmooth.isSmoothing()  || reverseMixSmooth.getCurrentValue() > 0.0001f
            || p.beatgridOn || beatgridMixSmooth.isSmoothing() || beatgridMixSmooth.getCurrentValue() > 0.0001f
            || p.autowahOn  || autowahMixSmooth.isSmoothing()  || autowahMixSmooth.getCurrentValue() > 0.0001f
            || p.autopanOn  || autopanMixSmooth.isSmoothing()  || autopanMixSmooth.getCurrentValue() > 0.0001f
            || p.robotOn    || robotMixSmooth.isSmoothing()    || robotMixSmooth.getCurrentValue() > 0.0001f;

        if (!anyActive)
        {
            for (int s = 0; s < numSamples; ++s)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float x = buffer.getSample(ch, s);
                    const auto u = static_cast<size_t>(ch);
                    backspinBuf[u][static_cast<size_t>(backspinWritePos)] = x;
                    reverseBuf[u][static_cast<size_t>(reverseWritePos)] = x;
                    beatgridBuf[u][static_cast<size_t>(beatgridWritePos)] = x;
                    pitchBuf[u][static_cast<size_t>(pitchWritePos)] = x;
                }
                backspinWritePos = (backspinWritePos + 1) % bsSize;
                reverseWritePos  = (reverseWritePos + 1) % revSize;
                beatgridWritePos = (beatgridWritePos + 1) % bgSize;
                pitchWritePos    = (pitchWritePos + 1) % pitchSize;
            }
            wasBackspinOn = false;
            wasReverseOn = false;
            wasBeatgridOn = false;
            return;
        }

        // Edge triggers for time-capture FX
        if (p.backspinOn && !wasBackspinOn)
        {
            backspinReadPos = static_cast<double>(backspinWritePos);
            backspinSpeed = 1.15;
            backspinElapsed = 0.0;
        }
        wasBackspinOn = p.backspinOn;

        static constexpr std::array<double, 3> revBeats { 0.5, 1.0, 2.0 };
        const int revChunkLen = juce::jlimit(256, revSize - 64,
            static_cast<int>(secPerBeat * revBeats[static_cast<size_t>(juce::jlimit(0, 2, p.reverseDivIndex))] * sampleRate));
        if (p.reverseOn && !wasReverseOn)
        {
            reverseAnchorPos = reverseWritePos;
            reverseOffset = 0;
        }
        wasReverseOn = p.reverseOn;

        const int sliceLen = juce::jlimit(256, bgSize / 10, static_cast<int>(secPerBeat * 0.5 * sampleRate)); // 1/8 beat slice
        if (p.beatgridOn && !wasBeatgridOn)
        {
            const int barLen = sliceLen * 8;
            beatgridCaptureStart = (beatgridWritePos - barLen + bgSize) % bgSize;
            beatgridStepSample = 0;
            beatgridStepIndex = 0;
        }
        wasBeatgridOn = p.beatgridOn;

        // Precompute per-block increments
        static constexpr std::array<double, 4> cutBeats { 0.125, 0.25, 0.5, 1.0 };
        const double cutInc = 1.0 / (secPerBeat * cutBeats[static_cast<size_t>(juce::jlimit(0, 3, p.cutDivIndex))] * sampleRate);

        const float distGain = 1.0f + p.distDrive * 14.0f;
        const float distCutoff = 1200.0f + p.distTone * 14800.0f;
        distToneLP.setCutoffFrequency(juce::jlimit(400.0f, static_cast<float>(sampleRate * 0.44), distCutoff));

        const float noiseNorm = (juce::jlimit(-1.0f, 1.0f, p.noiseColor) + 1.0f) * 0.5f;
        const float noiseFreq = 220.0f * std::pow(11000.0f / 220.0f, noiseNorm);
        noiseFilter.setCutoffFrequency(juce::jlimit(120.0f, static_cast<float>(sampleRate * 0.44), noiseFreq));

        const double pitchRatio = std::pow(2.0, static_cast<double>(juce::jlimit(-12.0f, 12.0f, p.pitchSemis)) / 12.0);
        const double grainWindowSamples = sampleRate * 0.045; // 45ms Hann grain
        const double pitchPhaseInc = (1.0 - pitchRatio) / grainWindowSamples;

        const double spiralRatio = std::pow(2.0, static_cast<double>(juce::jlimit(-12.0f, 12.0f, p.spiralPitch)) / 12.0);
        const double spiralPhaseInc = (1.0 - spiralRatio) / (sampleRate * 0.055);
        const float spiralDelaySamples = juce::jlimit(256.0f, static_cast<float>(spiralSize - 64),
                                                      static_cast<float>(secPerBeat * 0.5 * sampleRate));

        const double phaserInc = juce::MathConstants<double>::twoPi * juce::jlimit(0.05, 6.0, static_cast<double>(p.phaserRate)) / sampleRate;

        static constexpr std::array<double, 5> wahBeats { 0.25, 0.5, 1.0, 2.0, 4.0 };
        const double wahInc = juce::MathConstants<double>::twoPi / (secPerBeat * wahBeats[static_cast<size_t>(juce::jlimit(0, 4, p.autowahDivIndex))] * sampleRate);

        static constexpr std::array<double, 5> panBeats { 0.125, 0.25, 0.5, 1.0, 2.0 };
        const double panInc = juce::MathConstants<double>::twoPi / (secPerBeat * panBeats[static_cast<size_t>(juce::jlimit(0, 4, p.autopanDivIndex))] * sampleRate);

        const double robotInc = juce::MathConstants<double>::twoPi * juce::jlimit(30.0, 650.0, static_cast<double>(p.robotFreq)) / sampleRate;

        // BeatGrid step slice maps (8 steps)
        static constexpr std::array<std::array<int, 8>, 4> bgPatterns {{
            { 0, 0, 1, 1, 2, 2, 0, 3 }, // 0: STUTTER
            { 0, 2, 1, 3, 4, 6, 5, 7 }, // 1: SHUFFLE
            { 0, 4, 2, 6, 1, 5, 3, 7 }, // 2: BOUNCE
            { 0, 0, 0, 2, 4, 4, 6, 2 }  // 3: HALF-STEP
        }};
        const auto& pattern = bgPatterns[static_cast<size_t>(juce::jlimit(0, 3, p.beatgridPattern))];

        float maxSpiralOut = 0.0f;

        for (int s = 0; s < numSamples; ++s)
        {
            const float cutWet      = cutMixSmooth.getNextValue();
            const float distWet     = distMixSmooth.getNextValue();
            const float noiseWet    = noiseMixSmooth.getNextValue();
            const float spiralSend  = spiralSendSmooth.getNextValue();
            const float pitchWet    = pitchMixSmooth.getNextValue();
            const float phaserWet   = phaserMixSmooth.getNextValue();
            const float backspinWet = backspinMixSmooth.getNextValue();
            const float reverseWet  = reverseMixSmooth.getNextValue();
            const float beatgridWet = beatgridMixSmooth.getNextValue();
            const float autowahWet  = autowahMixSmooth.getNextValue();
            const float autopanWet  = autopanMixSmooth.getNextValue();
            const float robotWet    = robotMixSmooth.getNextValue();

            // Advance LFOs
            cutPhase += cutInc;
            if (cutPhase >= 1.0) cutPhase -= 1.0;
            const float targetGate = (cutPhase < 0.52) ? 1.0f : (1.0f - p.cutDepth);
            cutGateEnv += 0.045f * (targetGate - cutGateEnv);

            phaserPhase += phaserInc;
            if (phaserPhase >= juce::MathConstants<double>::twoPi) phaserPhase -= juce::MathConstants<double>::twoPi;

            autowahPhase += wahInc;
            if (autowahPhase >= juce::MathConstants<double>::twoPi) autowahPhase -= juce::MathConstants<double>::twoPi;
            if (autowahWet > 0.0001f)
            {
                const float lfo = 0.5f * (1.0f + static_cast<float>(std::sin(autowahPhase)));
                const float wahFreq = 260.0f * std::pow(3600.0f / 260.0f, lfo * p.autowahDepth + (1.0f - p.autowahDepth) * 0.5f);
                autowahFilter.setCutoffFrequency(juce::jlimit(120.0f, static_cast<float>(sampleRate * 0.44), wahFreq));
            }

            autopanPhase += panInc;
            if (autopanPhase >= juce::MathConstants<double>::twoPi) autopanPhase -= juce::MathConstants<double>::twoPi;
            const float panSin = static_cast<float>(std::sin(autopanPhase));

            robotPhase += robotInc;
            if (robotPhase >= juce::MathConstants<double>::twoPi) robotPhase -= juce::MathConstants<double>::twoPi;
            const float robotCarrier = static_cast<float>(std::sin(robotPhase));

            // Grain phases (wrapped 0..1)
            pitchGrainPhase += pitchPhaseInc;
            while (pitchGrainPhase >= 1.0) pitchGrainPhase -= 1.0;
            while (pitchGrainPhase < 0.0)  pitchGrainPhase += 1.0;

            spiralGrainPhase += spiralPhaseInc;
            while (spiralGrainPhase >= 1.0) spiralGrainPhase -= 1.0;
            while (spiralGrainPhase < 0.0)  spiralGrainPhase += 1.0;

            // Backspin physics (accelerating reverse spin + smooth fade out)
            float backspinEnv = 1.0f;
            if (p.backspinOn)
            {
                const double dur = juce::jlimit(0.25, 2.5, static_cast<double>(p.backspinTime));
                backspinElapsed += 1.0 / sampleRate;
                const double prog = juce::jlimit(0.0, 1.0, backspinElapsed / dur);
                backspinSpeed = 1.2 + prog * 3.4;
                backspinEnv = static_cast<float>(prog < 0.75 ? 1.0 : std::max(0.0, 1.0 - (prog - 0.75) / 0.25));
            }

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto u = static_cast<size_t>(ch);
                const float dryIn = buffer.getSample(ch, s);
                float x = dryIn;
                float sendOut = 0.0f;

                // Always keep capture rings warm
                backspinBuf[u][static_cast<size_t>(backspinWritePos)] = dryIn;
                reverseBuf[u][static_cast<size_t>(reverseWritePos)] = dryIn;
                beatgridBuf[u][static_cast<size_t>(beatgridWritePos)] = dryIn;
                pitchBuf[u][static_cast<size_t>(pitchWritePos)] = x;

                // --- 1. PITCH SHIFT (+-12 semitones dual-grain Hann) ---
                if (pitchWet > 0.0001f && std::abs(p.pitchSemis) > 0.05f)
                {
                    const double phA = pitchGrainPhase;
                    const double phB = phA + 0.5 >= 1.0 ? phA - 0.5 : phA + 0.5;
                    const float wA = static_cast<float>(0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * phA)));
                    const float wB = static_cast<float>(0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * phB)));
                    const float sA = readLinear(pitchBuf[u], pitchWritePos, static_cast<float>(phA * grainWindowSamples + 4.0), pitchSize);
                    const float sB = readLinear(pitchBuf[u], pitchWritePos, static_cast<float>(phB * grainWindowSamples + 4.0), pitchSize);
                    const float pitched = sA * wA + sB * wB;
                    if (sendOnlyMode) sendOut += (pitched - x) * pitchWet;
                    else x = x * (1.0f - pitchWet) + pitched * pitchWet;
                }

                // --- 2. DISTORTION / OVERDRIVE ---
                if (distWet > 0.0001f)
                {
                    const float driven = std::tanh(x * distGain + 0.12f * x * x) * 0.78f;
                    const float toned = distToneLP.processSample(ch, driven);
                    if (sendOnlyMode) sendOut += (toned - x) * distWet;
                    else x = x * (1.0f - distWet) + toned * distWet;
                }

                // --- 3. PHASER (4-stage stereo all-pass) ---
                if (phaserWet > 0.0001f)
                {
                    const double lfo = 0.5 * (1.0 + std::sin(phaserPhase + (ch == 1 ? 1.5707963 : 0.0)));
                    const float minF = 240.0f;
                    const float maxF = 240.0f + 2800.0f * p.phaserDepth;
                    const float f = minF + static_cast<float>(lfo) * (maxF - minF);
                    const float t = static_cast<float>(std::tan(juce::MathConstants<double>::pi * static_cast<double>(f) / sampleRate));
                    const float coeff = (1.0f - t) / (1.0f + t);

                    float ap = x + phaserFb[u] * 0.45f;
                    for (int st = 0; st < 4; ++st)
                    {
                        const float y = -ap * coeff + phaserState[u][static_cast<size_t>(st)];
                        phaserState[u][static_cast<size_t>(st)] = y * coeff + ap;
                        ap = y;
                    }
                    phaserFb[u] = std::tanh(ap);
                    if (sendOnlyMode) sendOut += ap * phaserWet * 0.65f;
                    else x = x * (1.0f - phaserWet * 0.45f) + ap * phaserWet * 0.70f;
                }

                // --- 4. AUTO-WAH (BPM Bandpass LFO) ---
                if (autowahWet > 0.0001f)
                {
                    const float wah = autowahFilter.processSample(ch, x) * 2.1f;
                    if (sendOnlyMode) sendOut += wah * autowahWet * 0.7f;
                    else x = x * (1.0f - autowahWet * 0.65f) + wah * autowahWet * 0.85f;
                }

                // --- 5. ROBOT / RING MOD ---
                if (robotWet > 0.0001f)
                {
                    const float ring = x * robotCarrier * 1.25f;
                    if (sendOnlyMode) sendOut += (ring - x) * robotWet;
                    else x = x * (1.0f - robotWet) + ring * robotWet;
                }

                // --- 6. CUT / TRANCE GATE ---
                if (cutWet > 0.0001f)
                {
                    const float gated = x * cutGateEnv;
                    if (!sendOnlyMode)
                        x = x * (1.0f - cutWet) + gated * cutWet;
                }

                // --- 7. AUTO-PAN (BPM Stereo Swing) ---
                if (autopanWet > 0.0001f)
                {
                    const float chMod = (ch == 0) ? (0.5f - 0.5f * panSin) : (0.5f + 0.5f * panSin);
                    const float panGain = (1.0f - autopanWet) + autopanWet * (0.25f + 1.15f * chMod);
                    if (!sendOnlyMode)
                        x *= panGain;
                }

                // --- 8. BEATGRID / SLICER ---
                if (beatgridWet > 0.0001f)
                {
                    const int targetSlice = pattern[static_cast<size_t>(beatgridStepIndex % 8)];
                    const int rIdx = (beatgridCaptureStart + targetSlice * sliceLen + beatgridStepSample) % bgSize;
                    float sliced = beatgridBuf[u][static_cast<size_t>(rIdx)];
                    constexpr int xf = 48;
                    if (beatgridStepSample < xf)
                        sliced *= static_cast<float>(beatgridStepSample) / static_cast<float>(xf);
                    else if (beatgridStepSample > sliceLen - xf)
                        sliced *= static_cast<float>(std::max(0, sliceLen - beatgridStepSample)) / static_cast<float>(xf);

                    if (!sendOnlyMode) x = x * (1.0f - beatgridWet) + sliced * beatgridWet;
                    else sendOut += sliced * beatgridWet * 0.7f;
                }

                // --- 9. REVERSE / FLIPPIN ---
                if (reverseWet > 0.0001f)
                {
                    int rIdx = (reverseAnchorPos - reverseOffset) % revSize;
                    if (rIdx < 0) rIdx += revSize;
                    float revSig = reverseBuf[u][static_cast<size_t>(rIdx)];
                    constexpr int xf = 64;
                    if (reverseOffset < xf)
                        revSig *= static_cast<float>(reverseOffset) / static_cast<float>(xf);
                    else if (reverseOffset > revChunkLen - xf)
                        revSig *= static_cast<float>(std::max(0, revChunkLen - reverseOffset)) / static_cast<float>(xf);

                    if (!sendOnlyMode) x = x * (1.0f - reverseWet) + revSig * reverseWet;
                    else sendOut += revSig * reverseWet * 0.75f;
                }

                // --- 10. BACKSPIN ---
                if (backspinWet > 0.0001f)
                {
                    double rp = backspinReadPos;
                    while (rp < 0.0) rp += static_cast<double>(bsSize);
                    const int i0 = static_cast<int>(rp) % bsSize;
                    const int i1 = (i0 + 1) % bsSize;
                    const float frac = static_cast<float>(rp - std::floor(rp));
                    const float bsSig = (backspinBuf[u][static_cast<size_t>(i0)] * (1.0f - frac)
                                       + backspinBuf[u][static_cast<size_t>(i1)] * frac) * backspinEnv;

                    if (!sendOnlyMode) x = x * (1.0f - backspinWet) + bsSig * backspinWet;
                    else sendOut += bsSig * backspinWet;
                }

                // --- 11. SPIRAL (Pitch-shifting feedback delay with smooth tail!) ---
                if (p.spiralOn || spiralSendSmooth.isSmoothing() || spiralTailEnergy > 0.00015f)
                {
                    const double phA = spiralGrainPhase;
                    const double phB = phA + 0.5 >= 1.0 ? phA - 0.5 : phA + 0.5;
                    const float wA = static_cast<float>(0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * phA)));
                    const float wB = static_cast<float>(0.5 * (1.0 - std::cos(juce::MathConstants<double>::twoPi * phB)));
                    const float dA = spiralDelaySamples + static_cast<float>(phA * sampleRate * 0.055);
                    const float dB = spiralDelaySamples + static_cast<float>(phB * sampleRate * 0.055);
                    const float delayed = readLinear(spiralBuf[u], spiralWritePos, dA, spiralSize) * wA
                                        + readLinear(spiralBuf[u], spiralWritePos, dB, spiralSize) * wB;
                    maxSpiralOut = std::max(maxSpiralOut, std::abs(delayed));

                    spiralBuf[u][static_cast<size_t>(spiralWritePos)] = std::tanh(x * spiralSend + delayed * 0.62f);
                    if (sendOnlyMode) sendOut += delayed * p.spiralMix;
                    else x = x + delayed * p.spiralMix * 0.85f;
                }

                // --- 12. NOISE SWEEP (VDJ Noise Color FX) ---
                if (noiseWet > 0.0001f)
                {
                    const float white = rng.nextFloat() * 2.0f - 1.0f;
                    const float swept = noiseFilter.processSample(ch, white) * 1.6f;
                    if (sendOnlyMode) sendOut += swept * noiseWet;
                    else x += swept * noiseWet;
                }

                buffer.setSample(ch, s, sendOnlyMode ? (dryIn + sendOut) : x);
            }

            // Advance write/read pointers
            pitchWritePos    = (pitchWritePos + 1) % pitchSize;
            spiralWritePos   = (spiralWritePos + 1) % spiralSize;
            backspinWritePos = (backspinWritePos + 1) % bsSize;
            reverseWritePos  = (reverseWritePos + 1) % revSize;
            beatgridWritePos = (beatgridWritePos + 1) % bgSize;

            if (p.backspinOn)
            {
                backspinReadPos -= backspinSpeed;
                while (backspinReadPos < 0.0) backspinReadPos += static_cast<double>(bsSize);
            }
            if (p.reverseOn)
            {
                if (++reverseOffset >= revChunkLen)
                {
                    reverseAnchorPos = reverseWritePos;
                    reverseOffset = 0;
                }
            }
            if (p.beatgridOn)
            {
                if (++beatgridStepSample >= sliceLen)
                {
                    beatgridStepSample = 0;
                    beatgridStepIndex = (beatgridStepIndex + 1) % 8;
                }
            }
        }

        spiralTailEnergy = std::max(maxSpiralOut, spiralTailEnergy * 0.92f);
    }

private:
    static float readLinear(const std::vector<float>& buf, int writePos, float delaySamples, int size)
    {
        float rp = static_cast<float>(writePos) - delaySamples;
        while (rp < 0.0f) rp += static_cast<float>(size);
        const int i0 = static_cast<int>(rp) % size;
        const int i1 = (i0 + 1) % size;
        const float f = rp - std::floor(rp);
        return buf[static_cast<size_t>(i0)] * (1.0f - f) + buf[static_cast<size_t>(i1)] * f;
    }

    double sampleRate = 44100.0;
    juce::Random rng { 616161 };

    double cutPhase = 0.0;
    float cutGateEnv = 1.0f;

    juce::dsp::StateVariableTPTFilter<float> distToneLP;
    juce::dsp::StateVariableTPTFilter<float> noiseFilter;
    juce::dsp::StateVariableTPTFilter<float> autowahFilter;

    std::array<std::vector<float>, 2> spiralBuf;
    int spiralWritePos = 0;
    double spiralGrainPhase = 0.0;
    float spiralTailEnergy = 0.0f;

    std::array<std::vector<float>, 2> pitchBuf;
    int pitchWritePos = 0;
    double pitchGrainPhase = 0.0;

    std::array<std::array<float, 4>, 2> phaserState {};
    std::array<float, 2> phaserFb { 0.0f, 0.0f };
    double phaserPhase = 0.0;

    std::array<std::vector<float>, 2> backspinBuf;
    int backspinWritePos = 0;
    double backspinReadPos = 0.0;
    double backspinSpeed = 1.0;
    double backspinElapsed = 0.0;
    bool wasBackspinOn = false;

    std::array<std::vector<float>, 2> reverseBuf;
    int reverseWritePos = 0;
    int reverseAnchorPos = 0;
    int reverseOffset = 0;
    bool wasReverseOn = false;

    std::array<std::vector<float>, 2> beatgridBuf;
    int beatgridWritePos = 0;
    int beatgridCaptureStart = 0;
    int beatgridStepSample = 0;
    int beatgridStepIndex = 0;
    bool wasBeatgridOn = false;

    double autowahPhase = 0.0;
    double autopanPhase = 0.0;
    double robotPhase = 0.0;

    juce::SmoothedValue<float> cutMixSmooth { 0.0f };
    juce::SmoothedValue<float> distMixSmooth { 0.0f };
    juce::SmoothedValue<float> noiseMixSmooth { 0.0f };
    juce::SmoothedValue<float> spiralSendSmooth { 0.0f };
    juce::SmoothedValue<float> pitchMixSmooth { 0.0f };
    juce::SmoothedValue<float> phaserMixSmooth { 0.0f };
    juce::SmoothedValue<float> backspinMixSmooth { 0.0f };
    juce::SmoothedValue<float> reverseMixSmooth { 0.0f };
    juce::SmoothedValue<float> beatgridMixSmooth { 0.0f };
    juce::SmoothedValue<float> autowahMixSmooth { 0.0f };
    juce::SmoothedValue<float> autopanMixSmooth { 0.0f };
    juce::SmoothedValue<float> robotMixSmooth { 0.0f };
};

} // namespace ardesy::dsp
