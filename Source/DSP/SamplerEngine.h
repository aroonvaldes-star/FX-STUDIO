#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace ardesy::dsp
{

class SamplerEngine
{
public:
    static constexpr int kNumPads = 8;

    struct PadInfo
    {
        juce::String name;
        juce::String keyLabel;
        bool isLiveLoopPad = false;
    };

    static const std::array<PadInfo, kNumPads>& getDefaultPadInfo()
    {
        static const std::array<PadInfo, kNumPads> info {{
            { "AIR HORN",  "Q", false },
            { "SUB DROP",  "W", false },
            { "RISER FX",  "E", false },
            { "LASER ZAP", "R", false },
            { "CLAP HIT",  "A", false },
            { "DUB SIREN", "S", false },
            { "SCRATCH",   "D", false },
            { "LIVE LOOP", "F", true  }
        }};
        return info;
    }

    SamplerEngine()
    {
        formatManager.registerBasicFormats();
        const auto& defaults = getDefaultPadInfo();
        for (int i = 0; i < kNumPads; ++i)
        {
            padNames[static_cast<size_t>(i)] = defaults[static_cast<size_t>(i)].name;
            loopEnabled[static_cast<size_t>(i)].store(defaults[static_cast<size_t>(i)].isLiveLoopPad);
            playing[static_cast<size_t>(i)].store(false);
            progress[static_cast<size_t>(i)].store(0.0f);
            pendingTrigger[static_cast<size_t>(i)].store(false);
            pendingStop[static_cast<size_t>(i)].store(false);
        }
    }

    void prepare(double sr)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        const int maxLiveCapSamples = static_cast<int>(sampleRate * 8.5);
        for (int ch = 0; ch < 2; ++ch)
            liveRing[ch].assign(static_cast<size_t>(maxLiveCapSamples), 0.0f);
        liveRingWritePos = 0;

        if (!defaultsGenerated)
        {
            generateBuiltInSamples();
            defaultsGenerated = true;
        }
    }

    void setLiveLoopBars(float bars)
    {
        liveLoopBars.store(juce::jlimit(0.5f, 2.0f, bars));
    }

    float getLiveLoopBars() const { return liveLoopBars.load(); }

    void triggerPad(int index)
    {
        if (index < 0 || index >= kNumPads)
            return;
        pendingTrigger[static_cast<size_t>(index)].store(true);
    }

    void stopPad(int index)
    {
        if (index < 0 || index >= kNumPads)
            return;
        pendingStop[static_cast<size_t>(index)].store(true);
    }

    void stopAll()
    {
        for (int i = 0; i < kNumPads; ++i)
            pendingStop[static_cast<size_t>(i)].store(true);
    }

    void setLoopEnabled(int index, bool shouldLoop)
    {
        if (index >= 0 && index < kNumPads)
            loopEnabled[static_cast<size_t>(index)].store(shouldLoop);
    }

    bool isLoopEnabled(int index) const
    {
        if (index >= 0 && index < kNumPads)
            return loopEnabled[static_cast<size_t>(index)].load();
        return false;
    }

    bool isPadPlaying(int index) const
    {
        if (index >= 0 && index < kNumPads)
            return playing[static_cast<size_t>(index)].load();
        return false;
    }

    float getPadProgress(int index) const
    {
        if (index >= 0 && index < kNumPads)
            return progress[static_cast<size_t>(index)].load();
        return 0.0f;
    }

    bool isCustomLoaded(int index) const
    {
        if (index >= 0 && index < kNumPads)
            return customLoaded[static_cast<size_t>(index)];
        return false;
    }

    juce::String getPadName(int index) const
    {
        const juce::ScopedLock sl(nameLock);
        if (index >= 0 && index < kNumPads)
            return padNames[static_cast<size_t>(index)];
        return {};
    }

    void restoreDefaultPad(int index)
    {
        if (index < 0 || index >= kNumPads)
            return;
        const auto idx = static_cast<size_t>(index);
        stopPad(index);
        {
            const juce::ScopedLock sl(bufferSwapLock);
            padBuffers[idx] = defaultBuffers[idx];
            padSampleRates[idx] = sampleRate;
            customLoaded[idx] = false;
        }
        {
            const juce::ScopedLock sl(nameLock);
            padNames[idx] = getDefaultPadInfo()[idx].name;
        }
        loopEnabled[idx].store(getDefaultPadInfo()[idx].isLiveLoopPad);
    }

    bool loadAudioFile(int index, const juce::File& file)
    {
        if (index < 0 || index >= kNumPads || !file.existsAsFile())
            return false;

        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (reader == nullptr || reader->lengthInSamples <= 0)
            return false;

        const int maxSamples = static_cast<int>(reader->sampleRate * 30.0);
        const int numSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, maxSamples));
        auto newBuf = std::make_shared<juce::AudioBuffer<float>>(2, numSamples);
        newBuf->clear();

        if (reader->numChannels == 1)
        {
            juce::AudioBuffer<float> mono(1, numSamples);
            reader->read(&mono, 0, numSamples, 0, true, false);
            newBuf->copyFrom(0, 0, mono, 0, 0, numSamples);
            newBuf->copyFrom(1, 0, mono, 0, 0, numSamples);
        }
        else
        {
            reader->read(newBuf.get(), 0, numSamples, 0, true, true);
        }

        const float mag = newBuf->getMagnitude(0, numSamples);
        if (mag > 0.0001f)
            newBuf->applyGain(0.85f / mag);

        {
            const juce::ScopedLock sl(bufferSwapLock);
            padBuffers[static_cast<size_t>(index)] = std::move(newBuf);
            padSampleRates[static_cast<size_t>(index)] = reader->sampleRate;
            customLoaded[static_cast<size_t>(index)] = true;
        }
        {
            const juce::ScopedLock sl(nameLock);
            padNames[static_cast<size_t>(index)] = file.getFileNameWithoutExtension().substring(0, 14).toUpperCase();
        }
        return true;
    }

    void process(juce::AudioBuffer<float>& buffer, float samplerGain, double bpm)
    {
        const int numChannels = juce::jmin(buffer.getNumChannels(), 2);
        const int numSamples = buffer.getNumSamples();
        const int ringSize = static_cast<int>(liveRing[0].size());

        if (ringSize > 0)
        {
            for (int s = 0; s < numSamples; ++s)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                    liveRing[ch][static_cast<size_t>(liveRingWritePos)] = buffer.getSample(ch, s);
                liveRingWritePos = (liveRingWritePos + 1) % ringSize;
            }
        }

        const juce::ScopedTryLock tryLock(bufferSwapLock);
        if (!tryLock.isLocked())
            return;

        for (int i = 0; i < kNumPads; ++i)
        {
            const auto idx = static_cast<size_t>(i);

            if (pendingStop[idx].exchange(false))
            {
                playing[idx].store(false);
                progress[idx].store(0.0f);
                playPos[idx] = 0.0;
            }

            if (pendingTrigger[idx].exchange(false))
            {
                if (i == kNumPads - 1 && !customLoaded[idx])
                {
                    if (playing[idx].load())
                    {
                        playing[idx].store(false);
                        progress[idx].store(0.0f);
                    }
                    else
                    {
                        captureLiveLoop(bpm);
                        playPos[idx] = 0.0;
                        playing[idx].store(true);
                    }
                }
                else
                {
                    playPos[idx] = 0.0;
                    playing[idx].store(true);
                }
            }

            if (!playing[idx].load())
                continue;

            auto& sampleBuf = padBuffers[idx];
            if (sampleBuf == nullptr || sampleBuf->getNumSamples() <= 1)
            {
                playing[idx].store(false);
                progress[idx].store(0.0f);
                continue;
            }

            const int len = sampleBuf->getNumSamples();
            const double rateRatio = padSampleRates[idx] / sampleRate;
            const bool shouldLoop = loopEnabled[idx].load();

            for (int s = 0; s < numSamples; ++s)
            {
                const int p0 = static_cast<int>(playPos[idx]);
                if (p0 >= len - 1)
                {
                    if (shouldLoop)
                    {
                        playPos[idx] = 0.0;
                    }
                    else
                    {
                        playing[idx].store(false);
                        progress[idx].store(0.0f);
                        break;
                    }
                }

                const int idx0 = static_cast<int>(playPos[idx]) % len;
                const int idx1 = (idx0 + 1) % len;
                const float frac = static_cast<float>(playPos[idx] - std::floor(playPos[idx]));
                const float fadeIn = idx0 < 48 ? (static_cast<float>(idx0) / 48.0f) : 1.0f;

                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const int srcCh = juce::jmin(ch, sampleBuf->getNumChannels() - 1);
                    const float smp = (sampleBuf->getSample(srcCh, idx0) * (1.0f - frac)
                                     + sampleBuf->getSample(srcCh, idx1) * frac) * fadeIn;
                    buffer.addSample(ch, s, smp * samplerGain);
                }

                playPos[idx] += rateRatio;
            }

            if (playing[idx].load())
                progress[idx].store(juce::jlimit(0.0f, 1.0f, static_cast<float>(playPos[idx] / static_cast<double>(len))));
        }
    }

private:
    void captureLiveLoop(double bpm)
    {
        const double safeBpm = juce::jlimit(60.0, 200.0, bpm);
        const int ringSize = static_cast<int>(liveRing[0].size());
        const double beats = 4.0 * static_cast<double>(liveLoopBars.load());
        const int barSamples = juce::jlimit(
            1024,
            std::max(1024, ringSize - 64),
            static_cast<int>((60.0 / safeBpm) * beats * sampleRate));

        auto cap = std::make_shared<juce::AudioBuffer<float>>(2, barSamples);
        const int startPos = (liveRingWritePos - barSamples + ringSize) % ringSize;
        for (int s = 0; s < barSamples; ++s)
        {
            const int rIdx = (startPos + s) % ringSize;
            float env = 1.0f;
            if (s < 64) env = static_cast<float>(s) / 64.0f;
            else if (s > barSamples - 64) env = static_cast<float>(barSamples - s) / 64.0f;

            cap->setSample(0, s, liveRing[0][static_cast<size_t>(rIdx)] * env);
            cap->setSample(1, s, liveRing[1][static_cast<size_t>(rIdx)] * env);
        }
        padBuffers[kNumPads - 1] = std::move(cap);
        padSampleRates[kNumPads - 1] = sampleRate;
    }

    void generateBuiltInSamples()
    {
        const double sr = sampleRate;
        juce::Random rng(61061);

        auto makeBuf = [&](int padIdx, double durSec, auto synthFn)
        {
            const int len = static_cast<int>(sr * durSec);
            auto buf = std::make_shared<juce::AudioBuffer<float>>(2, len);
            for (int i = 0; i < len; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                const double norm = static_cast<double>(i) / static_cast<double>(len);
                const float sample = synthFn(t, norm, i);
                buf->setSample(0, i, sample);
                buf->setSample(1, i, sample);
            }
            const float mag = buf->getMagnitude(0, len);
            if (mag > 0.001f)
                buf->applyGain(0.82f / mag);

            defaultBuffers[static_cast<size_t>(padIdx)] = buf;
            padBuffers[static_cast<size_t>(padIdx)] = std::move(buf);
            padSampleRates[static_cast<size_t>(padIdx)] = sr;
            customLoaded[static_cast<size_t>(padIdx)] = false;
        };

        // 0: AIR HORN
        makeBuf(0, 1.05, [](double t, double norm, int) -> float
        {
            const double pitchEnv = 1.0 - 0.04 * std::exp(-t * 22.0);
            const double env = std::min(1.0, t / 0.012) * (norm > 0.72 ? (1.0 - (norm - 0.72) / 0.28) : 1.0);
            const double f1 = 440.0 * pitchEnv;
            const double f2 = 554.37 * pitchEnv;
            const double f3 = 659.25 * pitchEnv;
            double s = 0.0;
            for (int h = 1; h <= 5; ++h)
            {
                const double w = 1.0 / static_cast<double>(h);
                s += w * (std::sin(juce::MathConstants<double>::twoPi * f1 * h * t)
                        + std::sin(juce::MathConstants<double>::twoPi * f2 * h * t)
                        + std::sin(juce::MathConstants<double>::twoPi * f3 * h * t));
            }
            return static_cast<float>(std::tanh(s * 0.55) * env);
        });

        // 1: SUB DROP
        double subPhase = 0.0;
        makeBuf(1, 1.45, [&](double t, double norm, int) -> float
        {
            const double freq = 32.0 + 95.0 * std::exp(-t * 3.8);
            subPhase += juce::MathConstants<double>::twoPi * freq / sr;
            const double env = std::min(1.0, t / 0.008) * std::pow(1.0 - norm, 1.4);
            return static_cast<float>(std::tanh(std::sin(subPhase) * 1.6) * env);
        });

        // 2: RISER FX
        double riserPhase = 0.0;
        makeBuf(2, 1.8, [&](double t, double norm, int) -> float
        {
            const double freq = 140.0 * std::pow(12.0, norm);
            riserPhase += juce::MathConstants<double>::twoPi * freq / sr;
            const double noise = (rng.nextFloat() * 2.0f - 1.0f) * 0.35;
            const double saw = std::sin(riserPhase) + 0.4 * std::sin(riserPhase * 2.01);
            const double env = std::pow(norm, 1.8) * (norm > 0.94 ? (1.0 - (norm - 0.94) / 0.06) : 1.0);
            return static_cast<float>((saw * 0.6 + noise) * env);
        });

        // 3: LASER ZAP
        double zapPhase = 0.0;
        makeBuf(3, 0.42, [&](double t, double norm, int) -> float
        {
            const double freq = 2600.0 * std::exp(-t * 14.0) + 90.0;
            zapPhase += juce::MathConstants<double>::twoPi * freq / sr;
            const double env = std::min(1.0, t / 0.004) * (1.0 - norm);
            return static_cast<float>(std::tanh(std::sin(zapPhase) * 1.8) * env);
        });

        // 4: CLAP HIT
        makeBuf(4, 0.32, [&](double t, double, int) -> float
        {
            const double noise = rng.nextFloat() * 2.0f - 1.0f;
            const double burst = std::exp(-std::fmod(t, 0.011) * 260.0) * (t < 0.036 ? 1.0 : 0.0);
            const double tail = std::exp(-t * 16.0);
            const double body = std::sin(juce::MathConstants<double>::twoPi * 190.0 * t) * std::exp(-t * 35.0) * 0.5;
            return static_cast<float>(noise * (burst * 0.9 + tail * 0.65) + body);
        });

        // 5: DUB SIREN
        double sirenPhase = 0.0;
        makeBuf(5, 1.35, [&](double t, double norm, int) -> float
        {
            const double lfo = std::sin(juce::MathConstants<double>::twoPi * 6.5 * t);
            const double freq = 620.0 + 260.0 * lfo;
            sirenPhase += juce::MathConstants<double>::twoPi * freq / sr;
            const double env = std::min(1.0, t / 0.015) * (norm > 0.8 ? (1.0 - (norm - 0.8) / 0.2) : 1.0);
            return static_cast<float>(std::tanh(std::sin(sirenPhase) * 1.4) * env);
        });

        // 6: VINYL SCRATCH
        double scrPhase = 0.0;
        makeBuf(6, 0.55, [&](double t, double norm, int) -> float
        {
            const double motion = std::sin(juce::MathConstants<double>::twoPi * 5.2 * t);
            const double freq = 320.0 + 900.0 * std::abs(motion);
            scrPhase += juce::MathConstants<double>::twoPi * freq / sr;
            const double grit = (rng.nextFloat() * 2.0f - 1.0f) * 0.25;
            const double env = std::abs(motion) * (1.0 - norm * 0.7);
            return static_cast<float>(std::tanh((std::sin(scrPhase) + 0.5 * std::sin(scrPhase * 3.0) + grit) * 1.5) * env);
        });

        // 7: LIVE LOOP placeholder
        defaultBuffers[7] = std::make_shared<juce::AudioBuffer<float>>(2, 512);
        defaultBuffers[7]->clear();
        padBuffers[7] = defaultBuffers[7];
        padSampleRates[7] = sr;
        customLoaded[7] = false;
    }

    double sampleRate = 44100.0;
    bool defaultsGenerated = false;
    std::atomic<float> liveLoopBars { 1.0f };

    juce::AudioFormatManager formatManager;
    juce::CriticalSection bufferSwapLock;
    mutable juce::CriticalSection nameLock;

    std::array<std::shared_ptr<juce::AudioBuffer<float>>, kNumPads> defaultBuffers;
    std::array<std::shared_ptr<juce::AudioBuffer<float>>, kNumPads> padBuffers;
    std::array<double, kNumPads> padSampleRates {};
    std::array<bool, kNumPads> customLoaded {};
    std::array<juce::String, kNumPads> padNames;

    std::array<double, kNumPads> playPos {};
    std::array<std::atomic<bool>, kNumPads> loopEnabled;
    std::array<std::atomic<bool>, kNumPads> playing;
    std::array<std::atomic<float>, kNumPads> progress;
    std::array<std::atomic<bool>, kNumPads> pendingTrigger;
    std::array<std::atomic<bool>, kNumPads> pendingStop;

    std::array<std::vector<float>, 2> liveRing;
    int liveRingWritePos = 0;
};

} // namespace ardesy::dsp
