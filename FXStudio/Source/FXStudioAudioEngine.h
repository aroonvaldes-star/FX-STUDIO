#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/IsolatorEQ.h"
#include <array>
#include <atomic>
#include <vector>
#include <cmath>
#include <memory>
#include <algorithm>

namespace fxstudio
{
struct FXSlotState
{
    std::atomic<int> fxIndex { 0 };
    std::atomic<bool> active { false };
    std::array<std::atomic<float>, 3> params { 0.5f, 0.5f, 0.5f };
};

struct DeckParams
{
    std::atomic<bool> playing { false };
    std::atomic<bool> fxEnabled { true };
    std::atomic<float> bpm { 128.0f };
    std::atomic<float> baseBpm { 128.0f };
    std::atomic<float> eqLow { 0.5f };
    std::atomic<float> eqMid { 0.5f };
    std::atomic<float> eqHigh { 0.5f };
    std::atomic<float> volume { 0.8f };
    std::atomic<int> colorFx { -1 };    // -1 = none, 0..9
    std::atomic<int> releaseFx { -1 };  // -1 = none, 0..4
    std::atomic<int> stemMode { 0 };    // 0=ALL,1=VOC,2=INST,3=BASS,4=BEAT
    std::atomic<bool> seqActive { false };
    std::atomic<bool> seqGate { false };
    std::atomic<bool> seqEcho { false };
    std::atomic<bool> seqFilter { false };
    std::atomic<bool> seqReverse { false };
    std::array<FXSlotState, 9> slots;
};

class FXStudioAudioEngine
{
public:
    FXStudioAudioEngine()
    {
        formatManager.registerBasicFormats();
        static const float initBpms[4] = { 128.0f, 126.0f, 124.5f, 130.0f };
        for (int d = 0; d < 4; ++d)
        {
            deckParams[static_cast<size_t>(d)].bpm.store(initBpms[d]);
            deckParams[static_cast<size_t>(d)].baseBpm.store(initBpms[d]);
        }
    }

    ~FXStudioAudioEngine() { stopMasterRecording(); }

    void prepare(double sr, int blockSize)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32>(juce::jmax(64, blockSize)), 2 };

        for (int d = 0; d < 4; ++d)
        {
            auto& dsp = deckDsp[static_cast<size_t>(d)];
            dsp.eq.prepare(spec);
            dsp.reverb.prepare(spec);
            dsp.stemFilter.prepare(spec);
            dsp.toneFilter.prepare(spec);

            const size_t bufLen = static_cast<size_t>(sampleRate * 2.5);
            dsp.delayBufL.assign(bufLen, 0.0f);
            dsp.delayBufR.assign(bufLen, 0.0f);
            dsp.rollBufL.assign(bufLen, 0.0f);
            dsp.rollBufR.assign(bufLen, 0.0f);
            dsp.delayWrite = 0;
            dsp.rollWrite = 0;
            dsp.rollCaptured = false;
            dsp.lfoPhase = 0.0f;
            dsp.gatePhase = 0.0f;
            dsp.ringPhase = 0.0f;
            dsp.crushHoldL = dsp.crushHoldR = 0.0f;
            dsp.crushCounter = 0;
            dsp.envFollower = 0.0f;
            dsp.lpStateL = dsp.lpStateR = 0.0f;
            dsp.hpStateL = dsp.hpStateR = 0.0f;
            dsp.brakeSpeed = 1.0f;

            if (decks[static_cast<size_t>(d)].buffer.getNumSamples() == 0)
                generateDemoDeckLoop(d, deckParams[static_cast<size_t>(d)].baseBpm.load());
        }

        generateSamplerBank();
        masterPeak.store(0.0f);
    }

    void process(juce::AudioBuffer<float>& outBuffer)
    {
        const double tStart = juce::Time::getMillisecondCounterHiRes();
        const int numSamples = outBuffer.getNumSamples();
        const int numCh = juce::jmin(2, outBuffer.getNumChannels());
        outBuffer.clear();

        if (deckScratch.getNumChannels() < 2 || deckScratch.getNumSamples() < numSamples)
            deckScratch.setSize(2, numSamples, false, false, true);

        // 1. Mix 4 Decks
        for (int d = 0; d < 4; ++d)
        {
            auto& dp = deckParams[static_cast<size_t>(d)];
            if (!dp.playing.load())
                continue;

            auto& deck = decks[static_cast<size_t>(d)];
            std::shared_ptr<juce::AudioBuffer<float>> bufCopy;
            {
                const juce::SpinLock::ScopedLockType lock(deck.lock);
                if (deck.buffer.getNumSamples() > 0)
                    bufCopy = std::make_shared<juce::AudioBuffer<float>>(deck.buffer);
            }
            if (!bufCopy || bufCopy->getNumSamples() == 0)
                continue;

            deckScratch.clear();
            auto& dsp = deckDsp[static_cast<size_t>(d)];
            const int srcLen = bufCopy->getNumSamples();
            double rateRatio = juce::jlimit(0.25, 2.5,
                static_cast<double>(dp.bpm.load()) / juce::jmax(40.0f, dp.baseBpm.load()));

            // Release FX: Backspin (1) / Brake (2) / Tape Stop (4)
            int rel = dp.releaseFx.load();
            if (rel == 1) // Backspin
            {
                rateRatio *= -1.6;
            }
            else if (rel == 2 || rel == 4) // Brake / Tape Stop
            {
                dsp.brakeSpeed = juce::jmax(0.02f, dsp.brakeSpeed * 0.96f);
                rateRatio *= static_cast<double>(dsp.brakeSpeed);
            }
            else
            {
                dsp.brakeSpeed = 1.0f;
            }

            if (dp.seqActive.load() && dp.seqReverse.load())
                rateRatio = -std::abs(rateRatio);

            double pos = deck.playPos.load();
            const float* srcL = bufCopy->getReadPointer(0);
            const float* srcR = bufCopy->getNumChannels() > 1 ? bufCopy->getReadPointer(1) : srcL;
            float* dstL = deckScratch.getWritePointer(0);
            float* dstR = deckScratch.getWritePointer(1);

            for (int i = 0; i < numSamples; ++i)
            {
                int i0 = static_cast<int>(std::floor(pos)) % srcLen;
                if (i0 < 0) i0 += srcLen;
                int i1 = (i0 + 1) % srcLen;
                float frac = static_cast<float>(pos - std::floor(pos));

                dstL[i] = srcL[i0] + (srcL[i1] - srcL[i0]) * frac;
                dstR[i] = srcR[i0] + (srcR[i1] - srcR[i0]) * frac;

                pos += rateRatio;
                while (pos >= srcLen) pos -= srcLen;
                while (pos < 0.0) pos += srcLen;
            }
            deck.playPos.store(pos);

            // Stem FX focus EQ/Mid-Side shaping
            processStemFocus(d, deckScratch, numSamples);

            // Isolator EQ + Color FX Filter
            float lowDb  = (dp.eqLow.load()  - 0.5f) * 24.0f;
            float midDb  = (dp.eqMid.load()  - 0.5f) * 24.0f;
            float highDb = (dp.eqHigh.load() - 0.5f) * 24.0f;
            float colorPos = 0.0f;
            int cfx = dp.colorFx.load();
            if (cfx == 0) colorPos = -0.45f;      // Filter (LPF)
            else if (cfx == 5) colorPos = 0.45f;  // Sweep (HPF)
            dsp.eq.setParameters(lowDb, midDb, highDb, lowDb <= -11.8f, midDb <= -11.8f, highDb <= -11.8f, colorPos, 0.45f);
            dsp.eq.process(deckScratch);

            // Color FX extra processors (Dub Echo, Noise, Space, Crush, Jet, Mobius, Flanger, Bitcrush)
            if (cfx >= 0)
                processColorFX(d, cfx, deckScratch, numSamples);

            // Apply 9 FX slots + Release Echo/Loop Out + Seq triggers if FX ON
            if (dp.fxEnabled.load())
                processDeckFX(d, deckScratch, numSamples);

            if (rel == 0) // Echo Out
                applySingleFX(d, 1, 0.55f, 0.72f, 0.75f, deckScratch, numSamples);
            else if (rel == 3) // Loop Out
                applySingleFX(d, 26, 0.25f, 0.9f, 0.85f, deckScratch, numSamples);

            if (dp.seqActive.load())
            {
                if (dp.seqGate.load())   applySingleFX(d, 4, 0.6f, 0.5f, 0.8f, deckScratch, numSamples);
                if (dp.seqEcho.load())   applySingleFX(d, 1, 0.35f, 0.65f, 0.6f, deckScratch, numSamples);
                if (dp.seqFilter.load()) applySingleFX(d, 2, 0.5f, 0.7f, 0.6f, deckScratch, numSamples);
            }

            if (recSampleDeck.load() == d)
                captureSampleFrame(deckScratch, numSamples);

            float vol = dp.volume.load() * 1.25f;
            for (int ch = 0; ch < numCh; ++ch)
                outBuffer.addFrom(ch, 0, deckScratch, ch, 0, numSamples, vol);
        }

        // 2. Mix Sampler 8x8 active pads
        processSampler(outBuffer, numSamples, numCh);

        // 3. Mix Create Mode Synth & Drums
        processCreateVoices(outBuffer, numSamples, numCh);

        // 4. Master Gain + Safety Soft Limiter
        float mGain = masterVolume.load() * 1.15f;
        float peak = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            float* data = outBuffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i)
            {
                float s = std::tanh(data[i] * mGain);
                data[i] = s;
                peak = juce::jmax(peak, std::abs(s));
            }
        }
        masterPeak.store(peak);

        // 5. Master WAV Recorder
        if (auto* w = activeWriter.load())
            w->write(outBuffer.getArrayOfReadPointers(), numSamples);

        const double elapsedMs = juce::Time::getMillisecondCounterHiRes() - tStart;
        const double blockMs = (static_cast<double>(numSamples) / sampleRate) * 1000.0;
        cpuLoad.store(static_cast<float>(juce::jlimit(0.0, 1.0, elapsedMs / juce::jmax(0.1, blockMs))));
    }

    // --- Public single-effect test helper (used for verification & FX blocks) ---
    void applySingleFX(int d, int fx, float p0, float p1, float p2, juce::AudioBuffer<float>& buf, int numSamples)
    {
        auto& dp = deckParams[static_cast<size_t>(d)];
        auto& dsp = deckDsp[static_cast<size_t>(d)];
        float* L = buf.getWritePointer(0);
        float* R = buf.getWritePointer(1);
        const int delayCap = static_cast<int>(dsp.delayBufL.size());
        const float bpmVal = juce::jmax(60.0f, dp.bpm.load());

        switch (fx)
        {
            case 0: // Reverb
            case 5: // Shimmer
            {
                juce::dsp::Reverb::Parameters rp;
                rp.roomSize = 0.35f + p1 * 0.62f;
                rp.damping = (fx == 5) ? 0.12f : (0.15f + p0 * 0.65f);
                rp.wetLevel = 0.25f + p2 * 0.65f;
                rp.dryLevel = 1.0f - rp.wetLevel * 0.35f;
                dsp.reverb.setParameters(rp);
                juce::dsp::AudioBlock<float> blk(buf);
                juce::dsp::ProcessContextReplacing<float> ctx(blk);
                dsp.reverb.process(ctx);
                if (fx == 5) // Shimmer octave sparkle
                {
                    float shimmerMix = 0.15f + p0 * 0.35f;
                    for (int i = 0; i < numSamples; ++i)
                    {
                        float oct = std::abs(L[i]) * 2.0f - std::abs(R[i]);
                        L[i] += oct * shimmerMix * 0.25f;
                        R[i] += oct * shimmerMix * 0.25f;
                    }
                }
                break;
            }
            case 1:  // Echo
            case 11: // Tape Echo
            case 19: // BFX-DelayLowKill
            case 20: // BFX-DelayReverse
            case 21: // BFX-EchoPingPong
            case 22: // BFX-EchoPitchDown
            case 23: // BFX-EchoPitchUp
            case 25: // BFX-GateEcho
            {
                float beatSec = 60.0f / bpmVal;
                int delaySamp = juce::jlimit(64, delayCap - 1, static_cast<int>(beatSec * (0.25f + p0 * 0.75f) * sampleRate));
                float fb = juce::jlimit(0.0f, 0.85f, 0.25f + p1 * 0.58f);
                float mix = juce::jlimit(0.0f, 1.0f, 0.28f + p2 * 0.65f);
                for (int i = 0; i < numSamples; ++i)
                {
                    int offset = (fx == 20) ? (delaySamp - (i % juce::jmax(1, delaySamp))) : delaySamp;
                    int rIdx = (dsp.delayWrite - offset + delayCap) % delayCap;
                    float dL = dsp.delayBufL[static_cast<size_t>(rIdx)];
                    float dR = dsp.delayBufR[static_cast<size_t>(rIdx)];

                    if (fx == 21) std::swap(dL, dR); // PingPong
                    if (fx == 19) // LowKill on delay return
                    {
                        dsp.hpStateL = 0.96f * dsp.hpStateL + 0.04f * dL;
                        dsp.hpStateR = 0.96f * dsp.hpStateR + 0.04f * dR;
                        dL -= dsp.hpStateL;
                        dR -= dsp.hpStateR;
                    }
                    if (fx == 11) // Tape wear warmth
                    {
                        dL = std::tanh(dL * (1.2f + p2));
                        dR = std::tanh(dR * (1.2f + p2));
                    }
                    if (fx == 22 || fx == 23) // Pitch Down / Up ring modulation shimmer
                    {
                        dsp.ringPhase += (fx == 23 ? 110.0f : 55.0f) / static_cast<float>(sampleRate);
                        if (dsp.ringPhase >= 1.0f) dsp.ringPhase -= 1.0f;
                        float mod = std::cos(2.0f * juce::MathConstants<float>::pi * dsp.ringPhase);
                        dL = dL * 0.65f + dL * mod * 0.35f;
                        dR = dR * 0.65f + dR * mod * 0.35f;
                    }
                    if (fx == 25) // GateEcho
                    {
                        dsp.gatePhase += (bpmVal / 60.0f) * 2.0f / static_cast<float>(sampleRate);
                        if (dsp.gatePhase >= 1.0f) dsp.gatePhase -= 1.0f;
                        float g = dsp.gatePhase < (0.35f + p0 * 0.4f) ? 1.0f : 0.1f;
                        dL *= g; dR *= g;
                    }

                    dsp.delayBufL[static_cast<size_t>(dsp.delayWrite)] = L[i] + dL * fb;
                    dsp.delayBufR[static_cast<size_t>(dsp.delayWrite)] = R[i] + dR * fb;
                    L[i] = L[i] * (1.0f - mix * 0.35f) + dL * mix;
                    R[i] = R[i] * (1.0f - mix * 0.35f) + dR * mix;
                    dsp.delayWrite = (dsp.delayWrite + 1) % delayCap;
                }
                break;
            }
            case 2:  // Flanger
            case 3:  // Phaser
            case 8:  // Chorus
            case 24: // BFX-FlangerPan
            case 34: // Vibrato
            {
                float rate = 0.25f + p0 * 5.0f;
                float depth = 0.25f + p1 * 0.72f;
                for (int i = 0; i < numSamples; ++i)
                {
                    dsp.lfoPhase += rate / static_cast<float>(sampleRate);
                    if (dsp.lfoPhase >= 1.0f) dsp.lfoPhase -= 1.0f;
                    float s = std::sin(2.0f * juce::MathConstants<float>::pi * dsp.lfoPhase);
                    float mod = 0.5f + 0.5f * s;
                    float ms = (fx == 8) ? (8.0f + mod * 12.0f * depth) : (1.5f + mod * 8.5f * depth);
                    int tap = juce::jlimit(8, delayCap - 1, static_cast<int>(ms * 0.001f * sampleRate));
                    int rIdx = (dsp.delayWrite - tap + delayCap) % delayCap;

                    float fb = (fx == 2 || fx == 3 || fx == 24) ? (0.35f + p2 * 0.45f) : 0.0f;
                    dsp.delayBufL[static_cast<size_t>(dsp.delayWrite)] = L[i] + dsp.delayBufL[static_cast<size_t>(rIdx)] * fb;
                    dsp.delayBufR[static_cast<size_t>(dsp.delayWrite)] = R[i] + dsp.delayBufR[static_cast<size_t>(rIdx)] * fb;

                    float wL = dsp.delayBufL[static_cast<size_t>(rIdx)];
                    float wR = dsp.delayBufR[static_cast<size_t>(rIdx)];
                    if (fx == 34) { L[i] = wL; R[i] = wR; } // Pure Vibrato
                    else if (fx == 24) // FlangerPan
                    {
                        float pan = 0.5f + 0.45f * s;
                        L[i] = (L[i] * 0.6f + wL * 0.6f) * (1.2f - pan);
                        R[i] = (R[i] * 0.6f + wR * 0.6f) * (0.2f + pan);
                    }
                    else
                    {
                        L[i] = L[i] * 0.65f + wL * 0.55f * depth;
                        R[i] = R[i] * 0.65f + wR * 0.55f * depth;
                    }
                    dsp.delayWrite = (dsp.delayWrite + 1) % delayCap;
                }
                break;
            }
            case 4: // Gater
            case 9: // Tremolo
            {
                float rateHz = (bpmVal / 60.0f) * std::pow(2.0f, 1.0f + std::floor(p0 * 3.0f));
                float dutyOrDepth = 0.25f + p1 * 0.6f;
                for (int i = 0; i < numSamples; ++i)
                {
                    dsp.gatePhase += rateHz / static_cast<float>(sampleRate);
                    if (dsp.gatePhase >= 1.0f) dsp.gatePhase -= 1.0f;
                    float g = (fx == 4)
                        ? (dsp.gatePhase < dutyOrDepth ? 1.0f : 0.06f)
                        : (1.0f - dutyOrDepth * 0.5f * (1.0f + std::sin(2.0f * juce::MathConstants<float>::pi * dsp.gatePhase)));
                    L[i] *= g; R[i] *= g;
                }
                break;
            }
            case 6:  // Granular
            case 18: // BFX-RollSlip
            case 26: // BFX-Roll
            {
                const int rollCap = static_cast<int>(dsp.rollBufL.size());
                int grainLen = juce::jlimit(256, rollCap - 1, static_cast<int>((60.0f / bpmVal) * (0.125f + p0 * 0.375f) * sampleRate));
                float mix = (fx == 26) ? (0.4f + p1 * 0.6f) : (0.5f + p1 * 0.5f);
                for (int i = 0; i < numSamples; ++i)
                {
                    dsp.rollBufL[static_cast<size_t>(dsp.rollWrite)] = L[i];
                    dsp.rollBufR[static_cast<size_t>(dsp.rollWrite)] = R[i];
                    int rIdx = (dsp.rollWrite - grainLen + (i % grainLen) + rollCap) % rollCap;
                    float gL = dsp.rollBufL[static_cast<size_t>(rIdx)];
                    float gR = dsp.rollBufR[static_cast<size_t>(rIdx)];
                    L[i] = L[i] * (1.0f - mix) + gL * mix;
                    R[i] = R[i] * (1.0f - mix) + gR * mix;
                    dsp.rollWrite = (dsp.rollWrite + 1) % rollCap;
                }
                break;
            }
            case 7: // Vinyl (Crackle + Wow)
            {
                float crackle = 0.015f + p0 * 0.06f;
                float wow = 0.002f + p1 * 0.006f;
                for (int i = 0; i < numSamples; ++i)
                {
                    dsp.lfoPhase += 0.55f / static_cast<float>(sampleRate);
                    if (dsp.lfoPhase >= 1.0f) dsp.lfoPhase -= 1.0f;
                    int tap = juce::jlimit(8, delayCap - 1, static_cast<int>((0.004f + wow * std::sin(2.0f * juce::MathConstants<float>::pi * dsp.lfoPhase)) * sampleRate));
                    int rIdx = (dsp.delayWrite - tap + delayCap) % delayCap;
                    dsp.delayBufL[static_cast<size_t>(dsp.delayWrite)] = L[i];
                    dsp.delayBufR[static_cast<size_t>(dsp.delayWrite)] = R[i];
                    float pop = ((i * 1103515245 + 12345) & 0x7fff) < 25 ? crackle : 0.0f;
                    dsp.lpStateL = dsp.lpStateL * 0.25f + dsp.delayBufL[static_cast<size_t>(rIdx)] * 0.75f;
                    dsp.lpStateR = dsp.lpStateR * 0.25f + dsp.delayBufR[static_cast<size_t>(rIdx)] * 0.75f;
                    L[i] = dsp.lpStateL + pop;
                    R[i] = dsp.lpStateR + pop;
                    dsp.delayWrite = (dsp.delayWrite + 1) % delayCap;
                }
                break;
            }
            case 10: // Bitcrusher
            {
                int holdN = juce::jmax(1, static_cast<int>(1.0f + p1 * 18.0f));
                float levels = std::pow(2.0f, 3.0f + (1.0f - p0) * 9.0f);
                for (int i = 0; i < numSamples; ++i)
                {
                    if (++dsp.crushCounter >= holdN)
                    {
                        dsp.crushCounter = 0;
                        dsp.crushHoldL = std::round(L[i] * levels) / levels;
                        dsp.crushHoldR = std::round(R[i] * levels) / levels;
                    }
                    L[i] = dsp.crushHoldL; R[i] = dsp.crushHoldR;
                }
                break;
            }
            case 12: // Freq Shifter
            case 13: // Vocoder
            case 17: // Harmonizer
            case 32: // Pitch Shifter
            {
                float shiftHz = (fx == 12) ? ((p0 - 0.5f) * 320.0f)
                              : (fx == 17) ? (120.0f + p0 * 240.0f)
                              : (fx == 32) ? ((p0 - 0.5f) * 180.0f)
                              : 90.0f + p0 * 140.0f;
                float mix = 0.35f + p1 * 0.55f;
                for (int i = 0; i < numSamples; ++i)
                {
                    dsp.ringPhase += std::abs(shiftHz) / static_cast<float>(sampleRate);
                    if (dsp.ringPhase >= 1.0f) dsp.ringPhase -= 1.0f;
                    float mod = std::sin(2.0f * juce::MathConstants<float>::pi * dsp.ringPhase);
                    L[i] = L[i] * (1.0f - mix * 0.5f) + (L[i] * mod) * mix;
                    R[i] = R[i] * (1.0f - mix * 0.5f) + (R[i] * mod) * mix;
                }
                break;
            }
            case 14: // Stereo Width
            {
                float width = 0.5f + p0 * 1.5f;
                for (int i = 0; i < numSamples; ++i)
                {
                    float mid = 0.5f * (L[i] + R[i]);
                    float side = 0.5f * (L[i] - R[i]) * width;
                    L[i] = mid + side; R[i] = mid - side;
                }
                break;
            }
            case 15: // Transient
            case 28: // Compressor
            case 31: // Limiter
            case 36: // Expander
            {
                float thresh = 0.12f + (1.0f - p0) * 0.5f;
                float ratio = (fx == 31) ? 0.1f : (0.25f + p1 * 0.6f);
                for (int i = 0; i < numSamples; ++i)
                {
                    float lvl = juce::jmax(std::abs(L[i]), std::abs(R[i]));
                    dsp.envFollower = dsp.envFollower * 0.992f + lvl * 0.008f;
                    float gain = 1.0f;
                    if (fx == 15) // Transient punch
                        gain = lvl > dsp.envFollower ? (1.0f + p0 * 0.8f) : (1.0f - p1 * 0.35f);
                    else if (fx == 36) // Expander
                        gain = dsp.envFollower < thresh ? (0.4f + p1 * 0.3f) : 1.15f;
                    else // Compressor / Limiter
                        gain = dsp.envFollower > thresh ? (thresh + (dsp.envFollower - thresh) * ratio) / juce::jmax(0.001f, dsp.envFollower) : (1.0f + p1 * 0.35f);

                    L[i] *= gain; R[i] *= gain;
                }
                break;
            }
            case 16: // Saturation
            case 27: // Amp Simulator
            case 30: // Exciter
            case 33: // Preamp
            {
                float drive = 1.2f + p0 * 6.0f;
                float tone = 0.25f + p1 * 0.65f;
                for (int i = 0; i < numSamples; ++i)
                {
                    float sL = std::tanh(L[i] * drive);
                    float sR = std::tanh(R[i] * drive);
                    if (fx == 30) // Exciter harmonic sparkle
                    {
                        dsp.hpStateL = 0.85f * dsp.hpStateL + 0.15f * L[i];
                        dsp.hpStateR = 0.85f * dsp.hpStateR + 0.15f * R[i];
                        float hL = L[i] - dsp.hpStateL;
                        float hR = R[i] - dsp.hpStateR;
                        sL = L[i] + std::tanh(hL * drive) * tone * 0.6f;
                        sR = R[i] + std::tanh(hR * drive) * tone * 0.6f;
                    }
                    L[i] = sL * (0.75f + tone * 0.25f);
                    R[i] = sR * (0.75f + tone * 0.25f);
                }
                break;
            }
            case 29: // De-Esser
            case 35: // Vocal Proc
            {
                float amt = 0.25f + p0 * 0.6f;
                for (int i = 0; i < numSamples; ++i)
                {
                    dsp.lpStateL = dsp.lpStateL * (1.0f - 0.18f) + L[i] * 0.18f;
                    dsp.lpStateR = dsp.lpStateR * (1.0f - 0.18f) + R[i] * 0.18f;
                    float hiL = L[i] - dsp.lpStateL;
                    float hiR = R[i] - dsp.lpStateR;
                    if (fx == 29) // De-Esser tames sibilance
                    {
                        L[i] = dsp.lpStateL + hiL * (1.0f - amt * 0.65f);
                        R[i] = dsp.lpStateR + hiR * (1.0f - amt * 0.65f);
                    }
                    else // Vocal Proc (air + gentle comp)
                    {
                        L[i] = std::tanh((L[i] + hiL * amt * 0.7f) * 1.25f);
                        R[i] = std::tanh((R[i] + hiR * amt * 0.7f) * 1.25f);
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    // --- Deck Loading & Waveforms ---
    bool loadDeckFile(int deckIdx, const juce::File& file, float detectedBpm = 128.0f)
    {
        if (deckIdx < 0 || deckIdx >= 4) return false;
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (!reader) return false;

        const int srcLen = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, static_cast<juce::int64>(reader->sampleRate * 600)));
        juce::AudioBuffer<float> tmp(static_cast<int>(reader->numChannels), srcLen);
        reader->read(&tmp, 0, srcLen, 0, true, true);

        juce::AudioBuffer<float> stereo(2, srcLen);
        stereo.copyFrom(0, 0, tmp, 0, 0, srcLen);
        stereo.copyFrom(1, 0, tmp, tmp.getNumChannels() > 1 ? 1 : 0, 0, srcLen);

        auto& deck = decks[static_cast<size_t>(deckIdx)];
        {
            const juce::SpinLock::ScopedLockType lock(deck.lock);
            deck.buffer = std::move(stereo);
            deck.playPos.store(0.0);
            deck.title = file.getFileNameWithoutExtension();
            computeWaveformPeaks(deck);
        }
        deckParams[static_cast<size_t>(deckIdx)].baseBpm.store(detectedBpm);
        deckParams[static_cast<size_t>(deckIdx)].bpm.store(detectedBpm);
        deckParams[static_cast<size_t>(deckIdx)].playing.store(true);
        return true;
    }

    void generateDemoDeckLoop(int deckIdx, float bpmVal)
    {
        if (deckIdx < 0 || deckIdx >= 4) return;
        const double beatSec = 60.0 / juce::jmax(60.0f, bpmVal);
        const int barSamples = static_cast<int>(beatSec * 4.0 * sampleRate);
        juce::AudioBuffer<float> buf(2, barSamples);
        buf.clear();

        float* L = buf.getWritePointer(0);
        float* R = buf.getWritePointer(1);
        const int beatSamples = barSamples / 4;

        for (int i = 0; i < barSamples; ++i)
        {
            double t = static_cast<double>(i) / sampleRate;
            int inBeat = i % beatSamples;
            double bt = static_cast<double>(inBeat) / sampleRate;

            float sL = 0.0f, sR = 0.0f;
            if (deckIdx == 0)
            {
                float kickEnv = std::exp(-static_cast<float>(bt) * 16.0f);
                float kickFreq = 48.0f + 110.0f * std::exp(-static_cast<float>(bt) * 35.0f);
                float kick = std::sin(2.0f * juce::MathConstants<float>::pi * kickFreq * static_cast<float>(bt)) * kickEnv * 0.75f;
                int halfBeat = i % (beatSamples / 2);
                float hatEnv = (inBeat > beatSamples / 2) ? std::exp(-static_cast<float>(halfBeat) / static_cast<float>(sampleRate) * 28.0f) : 0.0f;
                float hat = ((static_cast<float>(std::sin(i * 12.9898) * 43758.5453) - std::floor(static_cast<float>(std::sin(i * 12.9898) * 43758.5453))) * 2.0f - 1.0f) * hatEnv * 0.22f;
                sL = kick + hat; sR = kick + hat * 0.9f;
            }
            else if (deckIdx == 1)
            {
                static const float notes[4] = { 55.0f, 55.0f, 65.4f, 73.4f };
                int step = (i * 8) / barSamples;
                double st = std::fmod(t, beatSec * 0.5);
                float env = std::exp(-static_cast<float>(st) * 9.0f);
                float f = notes[step % 4];
                float bass = std::tanh(std::sin(2.0f * juce::MathConstants<float>::pi * f * static_cast<float>(t)) * 1.8f) * env * 0.55f;
                sL = sR = bass;
            }
            else if (deckIdx == 2)
            {
                static const float arp[8] = { 261.63f, 311.13f, 392.0f, 466.16f, 392.0f, 311.13f, 523.25f, 392.0f };
                int step = (i * 8) / barSamples;
                double st = std::fmod(t, beatSec * 0.5);
                float env = std::exp(-static_cast<float>(st) * 11.0f);
                float ph = static_cast<float>(std::fmod(t * arp[step % 8], 1.0));
                float saw = (ph * 2.0f - 1.0f) * env * 0.32f;
                sL = saw * 0.9f; sR = saw * 1.0f;
            }
            else
            {
                float pad = (std::sin(2.0f * juce::MathConstants<float>::pi * 196.0f * static_cast<float>(t))
                           + std::sin(2.0f * juce::MathConstants<float>::pi * 293.66f * static_cast<float>(t)) * 0.7f) * 0.16f;
                sL = pad; sR = pad * 0.95f;
            }
            L[i] = sL; R[i] = sR;
        }

        auto& deck = decks[static_cast<size_t>(deckIdx)];
        {
            const juce::SpinLock::ScopedLockType lock(deck.lock);
            deck.buffer = std::move(buf);
            deck.playPos.store(0.0);
            deck.title = "Demo Loop " + juce::String(deckIdx + 1);
            computeWaveformPeaks(deck);
        }
        deckParams[static_cast<size_t>(deckIdx)].baseBpm.store(bpmVal);
    }

    float getDeckNormalizedPos(int deckIdx) const
    {
        if (deckIdx < 0 || deckIdx >= 4) return 0.0f;
        const auto& d = decks[static_cast<size_t>(deckIdx)];
        int len = d.buffer.getNumSamples();
        if (len <= 0) return 0.0f;
        return static_cast<float>(std::fmod(d.playPos.load(), static_cast<double>(len)) / static_cast<double>(len));
    }

    std::vector<float> getDeckPeaks(int deckIdx) const
    {
        if (deckIdx < 0 || deckIdx >= 4) return {};
        const auto& d = decks[static_cast<size_t>(deckIdx)];
        const juce::SpinLock::ScopedLockType lock(d.lock);
        return d.peaks;
    }

    // --- Sampler 8x8 ---
    void triggerPad(int padIdx, int mode)
    {
        if (padIdx < 0 || padIdx >= 64) return;
        auto& p = samplerPads[static_cast<size_t>(padIdx)];
        p.mode.store(mode);
        p.pos.store(0.0);
        p.playing.store(true);
    }

    void releasePad(int padIdx)
    {
        if (padIdx < 0 || padIdx >= 64) return;
        if (samplerPads[static_cast<size_t>(padIdx)].mode.load() == 2)
            samplerPads[static_cast<size_t>(padIdx)].playing.store(false);
    }

    void stopAllPads()
    {
        for (auto& p : samplerPads) p.playing.store(false);
    }

    bool loadPadFile(int padIdx, const juce::File& file)
    {
        if (padIdx < 0 || padIdx >= 64) return false;
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (!reader) return false;
        const int len = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, static_cast<juce::int64>(reader->sampleRate * 30)));
        juce::AudioBuffer<float> tmp(static_cast<int>(reader->numChannels), len);
        reader->read(&tmp, 0, len, 0, true, true);
        juce::AudioBuffer<float> stereo(2, len);
        stereo.copyFrom(0, 0, tmp, 0, 0, len);
        stereo.copyFrom(1, 0, tmp, tmp.getNumChannels() > 1 ? 1 : 0, 0, len);

        auto& p = samplerPads[static_cast<size_t>(padIdx)];
        const juce::SpinLock::ScopedLockType lock(p.lock);
        p.buffer = std::move(stereo);
        p.pos.store(0.0);
        return true;
    }

    void toggleRecordSampleFromDeck(int deckIdx, int targetPadIdx = 0)
    {
        if (recSampleDeck.load() == deckIdx)
        {
            recSampleDeck.store(-1);
            if (recSampleSamples > 256)
            {
                auto& p = samplerPads[static_cast<size_t>(juce::jlimit(0, 63, targetPadIdx))];
                const juce::SpinLock::ScopedLockType lock(p.lock);
                p.buffer.setSize(2, recSampleSamples);
                p.buffer.copyFrom(0, 0, recSampleBuffer, 0, 0, recSampleSamples);
                p.buffer.copyFrom(1, 0, recSampleBuffer, 1, 0, recSampleSamples);
                p.pos.store(0.0);
            }
            recSampleSamples = 0;
        }
        else
        {
            recSampleBuffer.setSize(2, static_cast<int>(sampleRate * 4.0));
            recSampleBuffer.clear();
            recSampleSamples = 0;
            recSampleDeck.store(deckIdx);
        }
    }

    // --- Create Mode Voices ---
    void triggerCreateDrum(int row)
    {
        for (auto& v : createDrums)
        {
            if (!v.active.load())
            {
                v.row = row;
                v.phase = 0.0f;
                v.env = 1.0f;
                v.active.store(true);
                return;
            }
        }
    }

    void triggerCreateNote(int pitchOffset, bool isChord)
    {
        auto spawn = [this](float freq)
        {
            for (auto& v : createNotes)
            {
                if (!v.active.load())
                {
                    v.freq = freq;
                    v.phase = 0.0f;
                    v.env = 1.0f;
                    v.active.store(true);
                    return;
                }
            }
        };
        float baseFreq = 261.63f * std::pow(2.0f, static_cast<float>(pitchOffset) / 12.0f);
        spawn(baseFreq);
        if (isChord)
        {
            spawn(baseFreq * std::pow(2.0f, 3.0f / 12.0f));
            spawn(baseFreq * std::pow(2.0f, 7.0f / 12.0f));
        }
    }

    void triggerMetronome(bool accented)
    {
        metroFreq = accented ? 1400.0f : 950.0f;
        metroEnv.store(1.0f);
    }

    // --- Master Recording ---
    bool startMasterRecording(const juce::File& targetFile)
    {
        stopMasterRecording();
        targetFile.getParentDirectory().createDirectory();
        if (targetFile.existsAsFile()) targetFile.deleteFile();
        auto stream = std::unique_ptr<juce::FileOutputStream>(targetFile.createOutputStream());
        if (!stream) return false;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.release(), sampleRate, 2, 24, {}, 0));
        if (!writer) return false;
        recThread.startThread();
        threadedWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(writer.release(), recThread, 32768);
        activeWriter.store(threadedWriter.get());
        return true;
    }

    void stopMasterRecording()
    {
        activeWriter.store(nullptr);
        threadedWriter.reset();
        recThread.stopThread(1000);
    }

    bool isRecordingMaster() const { return activeWriter.load() != nullptr; }

    std::array<DeckParams, 4> deckParams;
    std::atomic<float> masterVolume { 0.85f };
    std::atomic<float> masterPeak { 0.0f };
    std::atomic<float> cpuLoad { 0.05f };

private:
    struct DeckAudio
    {
        juce::SpinLock lock;
        juce::AudioBuffer<float> buffer;
        std::atomic<double> playPos { 0.0 };
        juce::String title;
        std::vector<float> peaks;
    };

    struct DeckDSP
    {
        ardesy::dsp::IsolatorEQ eq;
        juce::dsp::Reverb reverb;
        juce::dsp::StateVariableTPTFilter<float> stemFilter;
        juce::dsp::StateVariableTPTFilter<float> toneFilter;
        std::vector<float> delayBufL, delayBufR;
        std::vector<float> rollBufL, rollBufR;
        int delayWrite = 0;
        int rollWrite = 0;
        bool rollCaptured = false;
        float lfoPhase = 0.0f;
        float gatePhase = 0.0f;
        float ringPhase = 0.0f;
        float crushHoldL = 0.0f, crushHoldR = 0.0f;
        int crushCounter = 0;
        float envFollower = 0.0f;
        float lpStateL = 0.0f, lpStateR = 0.0f;
        float hpStateL = 0.0f, hpStateR = 0.0f;
        float brakeSpeed = 1.0f;
    };

    struct PadAudio
    {
        juce::SpinLock lock;
        juce::AudioBuffer<float> buffer;
        std::atomic<double> pos { 0.0 };
        std::atomic<bool> playing { false };
        std::atomic<int> mode { 0 };
    };

    struct DrumVoice { std::atomic<bool> active { false }; int row = 0; float phase = 0.0f; float env = 0.0f; };
    struct NoteVoice { std::atomic<bool> active { false }; float freq = 261.63f; float phase = 0.0f; float env = 0.0f; };

    void computeWaveformPeaks(DeckAudio& deck)
    {
        const int numBins = 512;
        deck.peaks.assign(numBins, 0.0f);
        const int len = deck.buffer.getNumSamples();
        if (len <= 0) return;
        const float* L = deck.buffer.getReadPointer(0);
        const int step = juce::jmax(1, len / numBins);
        for (int b = 0; b < numBins; ++b)
        {
            float pk = 0.0f;
            int start = b * step;
            int end = juce::jmin(len, start + step);
            for (int i = start; i < end; ++i)
                pk = juce::jmax(pk, std::abs(L[i]));
            deck.peaks[static_cast<size_t>(b)] = pk;
        }
    }

    void processStemFocus(int d, juce::AudioBuffer<float>& buf, int numSamples)
    {
        int mode = deckParams[static_cast<size_t>(d)].stemMode.load();
        if (mode == 0) return; // ALL
        auto& dsp = deckDsp[static_cast<size_t>(d)];
        float* L = buf.getWritePointer(0);
        float* R = buf.getWritePointer(1);

        if (mode == 1) // VOC (mid-focused bandpass)
        {
            dsp.stemFilter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
            dsp.stemFilter.setCutoffFrequency(1200.0f);
            dsp.stemFilter.setResonance(0.7f);
            juce::dsp::AudioBlock<float> blk(buf);
            juce::dsp::ProcessContextReplacing<float> ctx(blk);
            dsp.stemFilter.process(ctx);
        }
        else if (mode == 3) // BASS (LPF 240Hz)
        {
            dsp.stemFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
            dsp.stemFilter.setCutoffFrequency(240.0f);
            dsp.stemFilter.setResonance(0.707f);
            juce::dsp::AudioBlock<float> blk(buf);
            juce::dsp::ProcessContextReplacing<float> ctx(blk);
            dsp.stemFilter.process(ctx);
        }
        else if (mode == 4) // BEAT (HPF + punch)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                float mid = 0.5f * (L[i] + R[i]);
                L[i] = mid * 1.1f;
                R[i] = mid * 1.1f;
            }
        }
        // mode == 2 (INST) passes full instrumental mix cleanly
    }

    void processColorFX(int d, int cfx, juce::AudioBuffer<float>& buf, int numSamples)
    {
        // 0:Filter(Isolator), 1:Dub Echo, 2:Noise, 3:Space, 4:Crush, 5:Sweep(Isolator), 6:Jet, 7:Mobius, 8:Flanger, 9:Bitcrush
        switch (cfx)
        {
            case 1: applySingleFX(d, 1, 0.45f, 0.55f, 0.45f, buf, numSamples); break;  // Dub Echo
            case 2: applySingleFX(d, 7, 0.65f, 0.4f, 0.5f, buf, numSamples); break;    // Noise
            case 3: applySingleFX(d, 0, 0.45f, 0.65f, 0.35f, buf, numSamples); break;  // Space
            case 4:
            case 9: applySingleFX(d, 10, 0.55f, 0.35f, 0.6f, buf, numSamples); break;  // Crush / Bitcrush
            case 6: applySingleFX(d, 2, 0.7f, 0.75f, 0.65f, buf, numSamples); break;   // Jet
            case 7: applySingleFX(d, 3, 0.6f, 0.7f, 0.6f, buf, numSamples); break;     // Mobius
            case 8: applySingleFX(d, 2, 0.45f, 0.6f, 0.5f, buf, numSamples); break;    // Flanger
            default: break;
        }
    }

    void processDeckFX(int d, juce::AudioBuffer<float>& buf, int numSamples)
    {
        auto& dp = deckParams[static_cast<size_t>(d)];
        for (int s = 0; s < 9; ++s)
        {
            const auto& slot = dp.slots[static_cast<size_t>(s)];
            if (!slot.active.load()) continue;
            applySingleFX(d, slot.fxIndex.load(),
                          slot.params[0].load(), slot.params[1].load(), slot.params[2].load(),
                          buf, numSamples);
        }
    }

    void captureSampleFrame(const juce::AudioBuffer<float>& buf, int numSamples)
    {
        int cap = recSampleBuffer.getNumSamples();
        int toCopy = juce::jmin(numSamples, cap - recSampleSamples);
        if (toCopy > 0)
        {
            recSampleBuffer.copyFrom(0, recSampleSamples, buf, 0, 0, toCopy);
            recSampleBuffer.copyFrom(1, recSampleSamples, buf, 1, 0, toCopy);
            recSampleSamples += toCopy;
        }
    }

    void generateSamplerBank()
    {
        for (int r = 0; r < 8; ++r)
        {
            for (int c = 0; c < 8; ++c)
            {
                int idx = r * 8 + c;
                int len = static_cast<int>(sampleRate * (r < 4 ? 0.35 : 0.75));
                juce::AudioBuffer<float> buf(2, len);
                float* L = buf.getWritePointer(0);
                float* R = buf.getWritePointer(1);

                for (int i = 0; i < len; ++i)
                {
                    float t = static_cast<float>(i) / static_cast<float>(sampleRate);
                    float s = 0.0f;
                    if (r == 0)
                    {
                        float f = (45.0f + c * 4.0f) + 120.0f * std::exp(-t * 32.0f);
                        s = std::sin(2.0f * juce::MathConstants<float>::pi * f * t) * std::exp(-t * (10.0f + c));
                    }
                    else if (r == 1)
                    {
                        float noise = (std::fmod(std::sin(i * 19.31f + c) * 43758.5f, 1.0f) * 2.0f - 1.0f);
                        float body = std::sin(2.0f * juce::MathConstants<float>::pi * (160.0f + c * 15.0f) * t);
                        s = (noise * 0.6f + body * 0.4f) * std::exp(-t * 14.0f);
                    }
                    else if (r == 2)
                    {
                        float noise = (std::fmod(std::sin(i * 31.7f + c) * 29481.3f, 1.0f) * 2.0f - 1.0f);
                        s = noise * std::exp(-t * (c < 4 ? 38.0f : 14.0f)) * 0.6f;
                    }
                    else if (r == 3)
                    {
                        float f = 45.0f * std::pow(2.0f, static_cast<float>(c) / 12.0f);
                        s = std::tanh(std::sin(2.0f * juce::MathConstants<float>::pi * f * t) * 2.0f) * std::exp(-t * 5.0f);
                    }
                    else if (r == 4)
                    {
                        float f = 220.0f * std::pow(2.0f, static_cast<float>(c) / 7.0f);
                        s = (std::fmod(t * f, 1.0f) * 2.0f - 1.0f) * std::exp(-t * 3.5f) * 0.45f;
                    }
                    else if (r == 5)
                    {
                        float f = 330.0f + c * 40.0f;
                        s = (std::sin(2.0f * juce::MathConstants<float>::pi * f * t) + 0.5f * std::sin(2.0f * juce::MathConstants<float>::pi * f * 2.5f * t)) * std::exp(-t * 6.0f) * 0.5f;
                    }
                    else if (r == 6)
                    {
                        float f = 420.0f + c * 75.0f;
                        s = std::sin(2.0f * juce::MathConstants<float>::pi * f * t * std::exp(-t * 8.0f)) * std::exp(-t * 18.0f) * 0.65f;
                    }
                    else
                    {
                        float f = 180.0f + t * (900.0f + c * 200.0f);
                        s = std::sin(2.0f * juce::MathConstants<float>::pi * f * t) * (1.0f - t / 0.75f) * 0.5f;
                    }
                    L[i] = s * 0.85f; R[i] = s * 0.85f;
                }

                auto& p = samplerPads[static_cast<size_t>(idx)];
                const juce::SpinLock::ScopedLockType lock(p.lock);
                p.buffer = std::move(buf);
            }
        }
    }

    void processSampler(juce::AudioBuffer<float>& out, int numSamples, int numCh)
    {
        for (auto& p : samplerPads)
        {
            if (!p.playing.load()) continue;
            const juce::SpinLock::ScopedTryLockType lock(p.lock);
            if (!lock.isLocked() || p.buffer.getNumSamples() == 0) continue;

            const int len = p.buffer.getNumSamples();
            int pos = static_cast<int>(p.pos.load());
            const int mode = p.mode.load();
            const float* srcL = p.buffer.getReadPointer(0);
            const float* srcR = p.buffer.getNumChannels() > 1 ? p.buffer.getReadPointer(1) : srcL;

            for (int i = 0; i < numSamples; ++i)
            {
                if (pos >= len)
                {
                    if (mode == 1) pos = 0;
                    else { p.playing.store(false); break; }
                }
                if (numCh > 0) out.addSample(0, i, srcL[pos] * 0.85f);
                if (numCh > 1) out.addSample(1, i, srcR[pos] * 0.85f);
                ++pos;
            }
            p.pos.store(static_cast<double>(pos));
        }
    }

    void processCreateVoices(juce::AudioBuffer<float>& out, int numSamples, int numCh)
    {
        for (auto& v : createDrums)
        {
            if (!v.active.load()) continue;
            for (int i = 0; i < numSamples; ++i)
            {
                float s = 0.0f;
                if (v.row == 0 || v.row == 6 || v.row == 7)
                {
                    float base = (v.row == 6) ? 110.0f : 48.0f;
                    float f = base + 100.0f * v.env;
                    v.phase += f / static_cast<float>(sampleRate);
                    s = std::sin(2.0f * juce::MathConstants<float>::pi * v.phase) * v.env * 0.7f;
                    v.env *= 0.9988f;
                }
                else
                {
                    float noise = std::fmod(std::sin((i + v.phase) * 17.3f) * 43758.5f, 1.0f) * 2.0f - 1.0f;
                    v.phase += 1.0f;
                    s = noise * v.env * 0.45f;
                    v.env *= (v.row == 3 ? 0.996f : 0.9985f);
                }
                for (int ch = 0; ch < numCh; ++ch) out.addSample(ch, i, s);
                if (v.env < 0.002f) { v.active.store(false); break; }
            }
        }

        for (auto& v : createNotes)
        {
            if (!v.active.load()) continue;
            for (int i = 0; i < numSamples; ++i)
            {
                v.phase += v.freq / static_cast<float>(sampleRate);
                if (v.phase >= 1.0f) v.phase -= 1.0f;
                float s = ((v.phase * 2.0f - 1.0f) * 0.6f + std::sin(2.0f * juce::MathConstants<float>::pi * v.phase) * 0.4f) * v.env * 0.25f;
                for (int ch = 0; ch < numCh; ++ch) out.addSample(ch, i, s);
                v.env *= 0.9993f;
                if (v.env < 0.002f) { v.active.store(false); break; }
            }
        }

        float me = metroEnv.load();
        if (me > 0.002f)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                metroPhase += metroFreq / static_cast<float>(sampleRate);
                if (metroPhase >= 1.0f) metroPhase -= 1.0f;
                float s = std::sin(2.0f * juce::MathConstants<float>::pi * metroPhase) * me * 0.3f;
                for (int ch = 0; ch < numCh; ++ch) out.addSample(ch, i, s);
                me *= 0.997f;
            }
            metroEnv.store(me);
        }
    }

    double sampleRate = 44100.0;
    juce::AudioFormatManager formatManager;
    juce::AudioBuffer<float> deckScratch;

    std::array<DeckAudio, 4> decks;
    std::array<DeckDSP, 4> deckDsp;
    std::array<PadAudio, 64> samplerPads;
    std::array<DrumVoice, 16> createDrums;
    std::array<NoteVoice, 16> createNotes;

    std::atomic<int> recSampleDeck { -1 };
    juce::AudioBuffer<float> recSampleBuffer;
    int recSampleSamples = 0;

    std::atomic<float> metroEnv { 0.0f };
    float metroFreq = 1000.0f;
    float metroPhase = 0.0f;

    juce::TimeSliceThread recThread { "FXStudioMasterRec" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    std::atomic<juce::AudioFormatWriter::ThreadedWriter*> activeWriter { nullptr };
};
} // namespace fxstudio
