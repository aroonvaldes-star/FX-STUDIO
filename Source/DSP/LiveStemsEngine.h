#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace ardesy::dsp
{

/**
 * Real-time 4-Stem Spectral Isolator (Vocals, Drums, Bass, Instruments/Melody)
 * using 2048-pt 75%-overlap Hann-windowed STFT with:
 *   - Phase-coherent bass band split (< 180 Hz)
 *   - Broadband vertical-flux percussive detector (HPSS-style) for Drums/Kick/Hats
 *   - Center-dominance Mid-channel formant mask for Vocals (200 Hz - 6.5 kHz)
 *   - Exact partition of unity: M_bass + M_drum + M_vox + M_inst == M[k],
 *     S_bass + S_drum + S_inst == S[k], guaranteeing uncolored neutral sum.
 *   - True zero-latency bit-exact bypass when all stems are at 100% and no mute/solo.
 */
class LiveStemsEngine
{
public:
    static constexpr int kFFTOrder = 11;
    static constexpr int kFFTSize  = 1 << kFFTOrder; // 2048
    static constexpr int kHopSize  = kFFTSize / 4;   // 512 (75% overlap)
    static constexpr int kNumBins  = kFFTSize / 2 + 1; // 1025
    static constexpr int kNumStems = 4; // 0: Vocals, 1: Drums, 2: Bass, 3: Inst

    struct Params
    {
        float vocalsGain = 1.0f; // 0.0 .. 1.5
        float drumsGain  = 1.0f;
        float bassGain   = 1.0f;
        float instGain   = 1.0f;

        bool vocalsMute = false;
        bool drumsMute  = false;
        bool bassMute   = false;
        bool instMute   = false;

        bool vocalsSolo = false;
        bool drumsSolo  = false;
        bool bassSolo   = false;
        bool instSolo   = false;

        float focus = 0.72f; // 0.0 .. 1.0 separation sharpness
    };

    LiveStemsEngine() : fft(kFFTOrder)
    {
        for (int n = 0; n < kFFTSize; ++n)
        {
            const float phase = juce::MathConstants<float>::twoPi * static_cast<float>(n)
                                / static_cast<float>(kFFTSize);
            window[static_cast<size_t>(n)] = 0.5f * (1.0f - std::cos(phase));
        }
        for (int i = 0; i < kNumStems; ++i)
            stemLevels[static_cast<size_t>(i)].store(0.0f);
    }

    void prepare(double sr)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        reset();
    }

    void reset()
    {
        for (size_t ch = 0; ch < 2; ++ch)
        {
            inRing[ch].fill(0.0f);
            outRing[ch].fill(0.0f);
            fftBuf[ch].fill(0.0f);
        }
        harmEnv.fill(0.0f);
        frameMag.fill(0.0f);
        rawFlux.fill(0.0f);
        inWritePos = 0;
        outReadPos = 0;
        hopCounter = 0;
        activeWet = 0.0f;
        smVox = smDrum = smBass = smInst = 1.0f;
        for (auto& lvl : stemLevels)
            lvl.store(0.0f);
    }

    void process(juce::AudioBuffer<float>& buffer, const Params& p)
    {
        const int numSamples = buffer.getNumSamples();
        const int numChannels = std::min(buffer.getNumChannels(), 2);
        if (numSamples <= 0 || numChannels <= 0)
            return;

        const bool anySolo = p.vocalsSolo || p.drumsSolo || p.bassSolo || p.instSolo;
        auto effGain = [&](float gain, bool mute, bool solo) -> float
        {
            if (anySolo)
                return solo ? juce::jlimit(0.0f, 1.5f, gain) : 0.0f;
            return mute ? 0.0f : juce::jlimit(0.0f, 1.5f, gain);
        };

        const float targetVox  = effGain(p.vocalsGain, p.vocalsMute, p.vocalsSolo);
        const float targetDrum = effGain(p.drumsGain,  p.drumsMute,  p.drumsSolo);
        const float targetBass = effGain(p.bassGain,   p.bassMute,   p.bassSolo);
        const float targetInst = effGain(p.instGain,   p.instMute,   p.instSolo);

        const bool neutral = (std::abs(targetVox  - 1.0f) < 1e-4f)
                          && (std::abs(targetDrum - 1.0f) < 1e-4f)
                          && (std::abs(targetBass - 1.0f) < 1e-4f)
                          && (std::abs(targetInst - 1.0f) < 1e-4f);

        // True zero-latency bit-exact bypass when completely neutral and settled
        if (neutral && activeWet <= 1e-5f)
        {
            // Lightly feed passive meters so UI still reacts gently on Stems tab
            updatePassiveMeters(buffer, numChannels, numSamples);
            return;
        }

        const float targetWet = neutral ? 0.0f : 1.0f;
        const float wetStep = 1.0f / 512.0f;
        const float focus = juce::jlimit(0.0f, 1.0f, p.focus);

        auto* chL = buffer.getWritePointer(0);
        auto* chR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int s = 0; s < numSamples; ++s)
        {
            const float inL = chL[s];
            const float inR = chR ? chR[s] : inL;

            // Smooth gain parameters
            smVox  += (targetVox  - smVox)  * 0.004f;
            smDrum += (targetDrum - smDrum) * 0.004f;
            smBass += (targetBass - smBass) * 0.004f;
            smInst += (targetInst - smInst) * 0.004f;

            // Smooth engage/disengage ramp
            if (activeWet < targetWet)
                activeWet = std::min(targetWet, activeWet + wetStep);
            else if (activeWet > targetWet)
                activeWet = std::max(targetWet, activeWet - wetStep);

            const size_t wIdx = static_cast<size_t>(inWritePos);
            inRing[0][wIdx] = inL;
            inRing[1][wIdx] = inR;

            const size_t rIdx = static_cast<size_t>(outReadPos);
            const float wetL = outRing[0][rIdx];
            const float wetR = outRing[1][rIdx];
            outRing[0][rIdx] = 0.0f;
            outRing[1][rIdx] = 0.0f;

            inWritePos = (inWritePos + 1) & (kFFTSize - 1);
            outReadPos = (outReadPos + 1) & (kFFTSize - 1);

            if (++hopCounter >= kHopSize)
            {
                hopCounter = 0;
                processFrame(smVox, smDrum, smBass, smInst, focus);
            }

            const float outL = inL * (1.0f - activeWet) + wetL * activeWet;
            const float outR = inR * (1.0f - activeWet) + wetR * activeWet;

            chL[s] = outL;
            if (chR)
                chR[s] = outR;
        }
    }

    float getStemLevel(int index) const
    {
        if (index < 0 || index >= kNumStems)
            return 0.0f;
        return stemLevels[static_cast<size_t>(index)].load();
    }

private:
    static inline float smoothStep(float edge0, float edge1, float x) noexcept
    {
        if (x <= edge0) return 0.0f;
        if (x >= edge1) return 1.0f;
        const float t = (x - edge0) / (edge1 - edge0);
        return t * t * (3.0f - 2.0f * t);
    }

    void updatePassiveMeters(const juce::AudioBuffer<float>& buffer, int numChannels, int numSamples)
    {
        float peak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            peak = std::max(peak, buffer.getMagnitude(ch, 0, numSamples));

        const float prev0 = stemLevels[0].load();
        const float decay = 0.85f;
        const float v = std::max(peak * 0.7f, prev0 * decay);
        for (int i = 0; i < kNumStems; ++i)
            stemLevels[static_cast<size_t>(i)].store(v);
    }

    void processFrame(float gVox, float gDrum, float gBass, float gInst, float focus)
    {
        // Copy most recent kFFTSize samples into fftBuf with analysis Hann window
        for (size_t ch = 0; ch < 2; ++ch)
        {
            auto& buf = fftBuf[ch];
            std::fill(buf.begin(), buf.end(), 0.0f);
            for (int n = 0; n < kFFTSize; ++n)
            {
                const size_t idx = static_cast<size_t>((inWritePos + n) & (kFFTSize - 1));
                buf[static_cast<size_t>(n)] = inRing[ch][idx] * window[static_cast<size_t>(n)];
            }
            fft.performRealOnlyForwardTransform(buf.data(), true);
        }

        const float binHz = static_cast<float>(sampleRate) / static_cast<float>(kFFTSize);

        // Pass 1: Magnitude & harmonic slow envelope
        for (int k = 0; k < kNumBins; ++k)
        {
            const size_t rIdx = static_cast<size_t>(2 * k);
            const size_t iIdx = rIdx + 1;
            const float Lr = fftBuf[0][rIdx];
            const float Li = fftBuf[0][iIdx];
            const float Rr = fftBuf[1][rIdx];
            const float Ri = fftBuf[1][iIdx];

            const float Mr = 0.5f * (Lr + Rr);
            const float Mi = 0.5f * (Li + Ri);
            const float Sr = 0.5f * (Lr - Rr);
            const float Si = 0.5f * (Li - Ri);

            const float magM = std::sqrt(Mr * Mr + Mi * Mi);
            const float magS = std::sqrt(Sr * Sr + Si * Si);
            const float mag = magM + magS;

            const size_t bk = static_cast<size_t>(k);
            frameMag[bk] = mag;

            // Slow harmonic follower (slower rise on bursts so percussive spikes stand out)
            const float alpha = (mag > harmEnv[bk]) ? 0.14f : 0.22f;
            harmEnv[bk] += (mag - harmEnv[bk]) * alpha;

            rawFlux[bk] = std::max(0.0f, mag - harmEnv[bk]) / (mag + 1e-5f);
        }

        // Pass 2: Spectral stem decomposition with exact partition of unity
        float energyVox = 0.0f, energyDrum = 0.0f, energyBass = 0.0f, energyInst = 0.0f;
        const float sideReject = 0.65f + 0.45f * focus;
        const float centerPow  = 1.15f + 0.95f * focus;
        const float drumBoost  = 1.25f + 0.95f * focus;

        for (int k = 0; k < kNumBins; ++k)
        {
            const size_t bk = static_cast<size_t>(k);
            const size_t rIdx = static_cast<size_t>(2 * k);
            const size_t iIdx = rIdx + 1;
            const float freq = static_cast<float>(k) * binHz;

            const float Lr = fftBuf[0][rIdx];
            const float Li = fftBuf[0][iIdx];
            const float Rr = fftBuf[1][rIdx];
            const float Ri = fftBuf[1][iIdx];

            const float Mr = 0.5f * (Lr + Rr);
            const float Mi = 0.5f * (Li + Ri);
            const float Sr = 0.5f * (Lr - Rr);
            const float Si = 0.5f * (Li - Ri);

            const float magM = std::sqrt(Mr * Mr + Mi * Mi);
            const float magS = std::sqrt(Sr * Sr + Si * Si);

            // Vertical broadband flux across neighboring bins (signature of drums/percussion)
            const int k0 = std::max(0, k - 2);
            const int k1 = std::min(kNumBins - 1, k + 2);
            float vertFlux = 0.0f;
            for (int j = k0; j <= k1; ++j)
                vertFlux += rawFlux[static_cast<size_t>(j)];
            vertFlux /= static_cast<float>(k1 - k0 + 1);

            // 1. Bass band (< 180 Hz)
            const float wBassBand = 1.0f - smoothStep(130.0f, 235.0f, freq);
            const float kickPart  = juce::jlimit(0.0f, 0.85f, vertFlux * drumBoost * 0.85f);
            const float wBass     = wBassBand * (1.0f - kickPart);

            // 2. Drums (percussive transients + kick punch + crisp hi-hat transients)
            const float hiHatBias = smoothStep(6200.0f, 9500.0f, freq) * 0.25f * rawFlux[bk];
            const float drumMidHi = juce::jlimit(0.0f, 1.0f,
                (0.65f * vertFlux + 0.35f * rawFlux[bk]) * drumBoost + hiHatBias);
            const float wDrum     = (1.0f - wBassBand) * drumMidHi + wBassBand * kickPart;

            // 3. Vocals (center-dominant harmonic energy in vocal formant band)
            const float voxLow  = smoothStep(165.0f, 310.0f, freq);
            const float voxHigh = 1.0f - smoothStep(4600.0f, 8800.0f, freq);
            const float voxBand = voxLow * voxHigh;

            const float centerNorm = juce::jlimit(0.0f, 1.0f,
                (magM - sideReject * magS) / (magM + magS + 1e-5f));
            const float centerMask = std::pow(centerNorm, centerPow);
            const float wVoxMid    = (1.0f - wBassBand) * (1.0f - drumMidHi) * voxBand * centerMask;

            // 4. Instruments / Melody (exact complement -> sum == 1.0!)
            const float wInstMid  = std::max(0.0f, 1.0f - wBass - wDrum - wVoxMid);
            const float wInstSide = std::max(0.0f, 1.0f - wBass - wDrum);

            const float gainM = wBass * gBass + wDrum * gDrum + wVoxMid * gVox + wInstMid * gInst;
            const float gainS = wBass * gBass + wDrum * gDrum + wInstSide * gInst;

            // Track stem output energy for live meters
            const float m2 = magM * magM;
            const float s2 = magS * magS;
            energyVox  += m2 * (wVoxMid * gVox) * (wVoxMid * gVox);
            energyDrum += (m2 + s2) * (wDrum * gDrum) * (wDrum * gDrum);
            energyBass += (m2 + s2) * (wBass * gBass) * (wBass * gBass);
            energyInst += m2 * (wInstMid * gInst) * (wInstMid * gInst)
                        + s2 * (wInstSide * gInst) * (wInstSide * gInst);

            const float MrOut = Mr * gainM;
            const float MiOut = Mi * gainM;
            const float SrOut = Sr * gainS;
            const float SiOut = Si * gainS;

            fftBuf[0][rIdx] = MrOut + SrOut;
            fftBuf[0][iIdx] = MiOut + SiOut;
            fftBuf[1][rIdx] = MrOut - SrOut;
            fftBuf[1][iIdx] = MiOut - SiOut;
        }

        // Update stem VU meters
        const float normScale = 1.0f / static_cast<float>(kFFTSize * 0.35f);
        const std::array<float, 4> newLvls {{
            juce::jlimit(0.0f, 1.0f, std::sqrt(energyVox)  * normScale * 1.8f),
            juce::jlimit(0.0f, 1.0f, std::sqrt(energyDrum) * normScale * 1.8f),
            juce::jlimit(0.0f, 1.0f, std::sqrt(energyBass) * normScale * 1.4f),
            juce::jlimit(0.0f, 1.0f, std::sqrt(energyInst) * normScale * 1.6f)
        }};
        for (size_t i = 0; i < kNumStems; ++i)
        {
            const float prev = stemLevels[i].load();
            stemLevels[i].store(std::max(newLvls[i], prev * 0.80f));
        }

        // Inverse FFT + synthesis Hann window + COLA normalization (2/3 for 75% overlap)
        constexpr float colaNorm = 2.0f / 3.0f;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            auto& buf = fftBuf[ch];
            fft.performRealOnlyInverseTransform(buf.data());
            for (int n = 0; n < kFFTSize; ++n)
            {
                const size_t idx = static_cast<size_t>((outReadPos + n) & (kFFTSize - 1));
                outRing[ch][idx] += buf[static_cast<size_t>(n)] * window[static_cast<size_t>(n)] * colaNorm;
            }
        }
    }

    juce::dsp::FFT fft;
    double sampleRate = 44100.0;

    std::array<float, kFFTSize> window {};
    std::array<std::array<float, kFFTSize>, 2> inRing {};
    std::array<std::array<float, kFFTSize>, 2> outRing {};
    std::array<std::array<float, kFFTSize * 2>, 2> fftBuf {};

    std::array<float, kNumBins> harmEnv {};
    std::array<float, kNumBins> frameMag {};
    std::array<float, kNumBins> rawFlux {};

    int inWritePos = 0;
    int outReadPos = 0;
    int hopCounter = 0;

    float activeWet = 0.0f;
    float smVox = 1.0f, smDrum = 1.0f, smBass = 1.0f, smInst = 1.0f;

    std::array<std::atomic<float>, kNumStems> stemLevels {};
};

} // namespace ardesy::dsp
