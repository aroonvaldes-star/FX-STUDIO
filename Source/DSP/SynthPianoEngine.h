#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace ardesy::dsp
{

struct SynthPedalParameters
{
    int instrumentMode = 0; // 0: Grand Piano, 1: E-Piano, 2: SuperSaw, 3: 808 Bass, 4: Club Organ
    float volume = 0.75f;
    float cutoffHz = 8500.0f;
    float resonance = 0.25f;
    float attackSec = 0.008f;
    float releaseSec = 0.45f;

    // Pedals
    bool sustainPedal = false;
    float wahPedal = 0.0f;       // 0.0 = off/bypass, > 0.02 = active wah sweep (250 Hz .. 3600 Hz)
    bool overdriveStomp = false;
    bool chorusStomp = false;
    bool octaverStomp = false;
};

class SynthPianoEngine
{
public:
    static constexpr int kMaxVoices = 10;

    SynthPianoEngine()
    {
        pendingEvents.reserve(64);
    }

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate > 0.0 ? spec.sampleRate : 44100.0;

        masterFilter.prepare(spec);
        masterFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);

        wahFilter.prepare(spec);
        wahFilter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
        wahFilter.setResonance(3.2f);

        for (int ch = 0; ch < 2; ++ch)
            chorusBuf[ch].assign(static_cast<size_t>(sampleRate * 0.04) + 64, 0.0f);
        chorusWritePos = 0;
        chorusPhase = 0.0;

        reset();
    }

    void reset()
    {
        for (auto& v : voices)
            v = Voice {};
        for (auto& flag : activeNoteFlags)
            flag.store(false);
        for (int ch = 0; ch < 2; ++ch)
            std::fill(chorusBuf[ch].begin(), chorusBuf[ch].end(), 0.0f);
        masterFilter.reset();
        wahFilter.reset();
    }

    void noteOn(int midiNote, float velocity = 0.85f)
    {
        const juce::ScopedLock sl(eventLock);
        pendingEvents.push_back({ true, midiNote, juce::jlimit(0.05f, 1.0f, velocity) });
    }

    void noteOff(int midiNote)
    {
        const juce::ScopedLock sl(eventLock);
        pendingEvents.push_back({ false, midiNote, 0.0f });
    }

    void allNotesOff()
    {
        const juce::ScopedLock sl(eventLock);
        pendingAllNotesOff = true;
    }

    bool isNoteActive(int midiNote) const
    {
        if (midiNote < 0 || midiNote >= 128)
            return false;
        return activeNoteFlags[static_cast<size_t>(midiNote)].load();
    }

    void processAndMix(juce::AudioBuffer<float>& outBuffer, const SynthPedalParameters& p)
    {
        const int numChannels = juce::jmin(outBuffer.getNumChannels(), 2);
        const int numSamples = outBuffer.getNumSamples();

        // Drain UI / MIDI note events safely
        {
            const juce::ScopedTryLock tryLock(eventLock);
            if (tryLock.isLocked())
            {
                if (pendingAllNotesOff)
                {
                    for (auto& v : voices)
                    {
                        v.active = false;
                        v.heldBySustain = false;
                    }
                    for (auto& flag : activeNoteFlags)
                        flag.store(false);
                    pendingAllNotesOff = false;
                }

                for (const auto& ev : pendingEvents)
                {
                    if (ev.isNoteOn)
                        startVoice(ev.midiNote, ev.velocity, p);
                    else
                        releaseVoice(ev.midiNote, p.sustainPedal);
                }
                pendingEvents.clear();
            }
        }

        // Handle sustain pedal lift
        if (wasSustainDown && !p.sustainPedal)
        {
            for (auto& v : voices)
            {
                if (v.active && v.heldBySustain)
                {
                    v.heldBySustain = false;
                    v.releasing = true;
                }
            }
        }
        wasSustainDown = p.sustainPedal;

        bool anyActive = false;
        for (const auto& v : voices)
        {
            if (v.active)
            {
                anyActive = true;
                break;
            }
        }
        if (!anyActive)
            return;

        const float safeCutoff = juce::jlimit(120.0f, static_cast<float>(sampleRate * 0.44), p.cutoffHz);
        const float safeReso = juce::jmap(juce::jlimit(0.0f, 1.0f, p.resonance), 0.707f, 5.5f);
        masterFilter.setCutoffFrequency(safeCutoff);
        masterFilter.setResonance(safeReso);

        const bool wahActive = p.wahPedal > 0.02f;
        const float wahFreq = 260.0f * std::pow(3400.0f / 260.0f, juce::jlimit(0.0f, 1.0f, p.wahPedal));
        wahFilter.setCutoffFrequency(wahFreq);

        const int chorusSize = static_cast<int>(chorusBuf[0].size());
        const double chorusInc = juce::MathConstants<double>::twoPi * 0.85 / sampleRate;

        const float attackRate = 1.0f / std::max(8.0f, static_cast<float>(p.attackSec * sampleRate));
        const float releaseRate = 1.0f / std::max(40.0f, static_cast<float>(p.releaseSec * sampleRate));

        for (int s = 0; s < numSamples; ++s)
        {
            float sumL = 0.0f;
            float sumR = 0.0f;

            for (auto& v : voices)
            {
                if (!v.active)
                    continue;

                if (!v.releasing)
                {
                    if (v.env < 1.0f)
                        v.env = std::min(1.0f, v.env + attackRate);

                    if (p.instrumentMode == 0)
                        v.decayEnv *= v.pianoDecayCoeff;
                    else if (p.instrumentMode == 1)
                        v.decayEnv *= v.epianoDecayCoeff;
                }
                else
                {
                    v.env -= releaseRate;
                    if (v.env <= 0.0005f)
                    {
                        v.active = false;
                        v.env = 0.0f;
                        if (v.midiNote >= 0 && v.midiNote < 128)
                            activeNoteFlags[static_cast<size_t>(v.midiNote)].store(false);
                        continue;
                    }
                }

                float sampleL = 0.0f;
                float sampleR = 0.0f;
                const double ph = v.phase;

                switch (p.instrumentMode)
                {
                    case 0: // GRAND PIANO
                    {
                        const float hammer = static_cast<float>(std::exp(-v.ageSec * 28.0));
                        const float body = static_cast<float>(
                              1.00 * std::sin(ph)
                            + 0.42 * std::sin(ph * 2.0) * (0.4 + 0.6 * v.decayEnv)
                            + 0.22 * std::sin(ph * 3.0) * (0.25 + 0.75 * v.decayEnv)
                            + 0.14 * std::sin(ph * 4.0) * hammer
                            + 0.08 * std::sin(ph * 5.0) * hammer);
                        sampleL = body * 0.42f * v.decayEnv;
                        sampleR = sampleL;
                        break;
                    }
                    case 1: // ELECTRIC PIANO
                    {
                        const double mod = std::sin(ph * 7.0) * 1.4 * std::exp(-v.ageSec * 12.0);
                        const float tine = static_cast<float>(std::sin(ph + mod));
                        const float warm = static_cast<float>(std::sin(ph) + 0.25 * std::sin(ph * 2.0));
                        const float trem = 0.85f + 0.15f * static_cast<float>(std::sin(v.ageSec * 28.0));
                        sampleL = (warm * 0.6f + tine * 0.35f) * 0.45f * v.decayEnv * trem;
                        sampleR = sampleL * (1.0f - 0.12f * static_cast<float>(std::sin(v.ageSec * 28.0)));
                        break;
                    }
                    case 2: // SUPER SAW LEAD
                    {
                        auto saw = [](double pVal) -> float
                        {
                            const double norm = std::fmod(pVal / juce::MathConstants<double>::twoPi, 1.0);
                            return static_cast<float>(2.0 * norm - 1.0);
                        };
                        const float s0 = saw(v.phase);
                        const float s1 = saw(v.phaseDetune1);
                        const float s2 = saw(v.phaseDetune2);
                        sampleL = (s0 * 0.5f + s1 * 0.45f + s2 * 0.25f) * 0.35f;
                        sampleR = (s0 * 0.5f + s2 * 0.45f + s1 * 0.25f) * 0.35f;
                        break;
                    }
                    case 3: // SUB BASS / 808
                    {
                        const float punch = static_cast<float>(std::sin(ph) * 0.85 + std::sin(ph * 2.0) * 0.25);
                        sampleL = std::tanh(punch * 1.6f) * 0.55f;
                        sampleR = sampleL;
                        break;
                    }
                    case 4: // CLUB ORGAN / M1 STAB
                    default:
                    {
                        const float org = static_cast<float>(
                              0.85 * std::sin(ph)
                            + 0.65 * std::sin(ph * 2.0)
                            + 0.45 * std::sin(ph * 3.0)
                            + 0.30 * std::sin(ph * 4.0)
                            + 0.20 * std::sin(ph * 6.0));
                        sampleL = std::tanh(org * 0.5f) * 0.48f;
                        sampleR = sampleL;
                        break;
                    }
                }

                if (p.octaverStomp)
                {
                    const float sub = static_cast<float>(std::sin(v.subPhase)) * 0.35f;
                    sampleL += sub;
                    sampleR += sub;
                }

                const float amp = v.env * v.velocity;
                sumL += sampleL * amp;
                sumR += sampleR * amp;

                v.phase += v.phaseInc;
                v.subPhase += v.phaseInc * 0.5;
                v.phaseDetune1 += v.phaseInc * 1.0075;
                v.phaseDetune2 += v.phaseInc * 0.9925;
                v.ageSec += 1.0 / sampleRate;
            }

            sumL = masterFilter.processSample(0, sumL);
            sumR = masterFilter.processSample(1, sumR);

            if (p.overdriveStomp)
            {
                sumL = std::tanh(sumL * 3.8f) * 0.72f;
                sumR = std::tanh(sumR * 3.8f) * 0.72f;
            }

            if (wahActive)
            {
                const float wahL = wahFilter.processSample(0, sumL) * 2.1f;
                const float wahR = wahFilter.processSample(1, sumR) * 2.1f;
                sumL = sumL * 0.35f + wahL * 0.75f;
                sumR = sumR * 0.35f + wahR * 0.75f;
            }

            if (p.chorusStomp && chorusSize > 32)
            {
                chorusPhase += chorusInc;
                if (chorusPhase >= juce::MathConstants<double>::twoPi)
                    chorusPhase -= juce::MathConstants<double>::twoPi;

                chorusBuf[0][static_cast<size_t>(chorusWritePos)] = sumL;
                chorusBuf[1][static_cast<size_t>(chorusWritePos)] = sumR;

                const float dL = static_cast<float>((0.008 + 0.004 * std::sin(chorusPhase)) * sampleRate);
                const float dR = static_cast<float>((0.008 + 0.004 * std::sin(chorusPhase + 1.57)) * sampleRate);

                sumL = sumL * 0.65f + readChorus(0, dL, chorusSize) * 0.55f;
                sumR = sumR * 0.65f + readChorus(1, dR, chorusSize) * 0.55f;
                chorusWritePos = (chorusWritePos + 1) % chorusSize;
            }

            const float outGain = p.volume * 0.68f;
            if (numChannels >= 1) outBuffer.addSample(0, s, std::tanh(sumL * outGain));
            if (numChannels >= 2) outBuffer.addSample(1, s, std::tanh(sumR * outGain));
        }
    }

private:
    struct NoteEvent
    {
        bool isNoteOn = true;
        int midiNote = 60;
        float velocity = 0.8f;
    };

    struct Voice
    {
        bool active = false;
        bool releasing = false;
        bool heldBySustain = false;
        int midiNote = -1;
        float velocity = 0.8f;
        float env = 0.0f;
        float decayEnv = 1.0f;
        float pianoDecayCoeff = 0.99995f;
        float epianoDecayCoeff = 0.99993f;
        double phase = 0.0;
        double subPhase = 0.0;
        double phaseDetune1 = 0.0;
        double phaseDetune2 = 0.0;
        double phaseInc = 0.0;
        double ageSec = 0.0;
    };

    void startVoice(int midiNote, float velocity, const SynthPedalParameters&)
    {
        Voice* target = nullptr;
        for (auto& v : voices)
        {
            if (v.active && v.midiNote == midiNote)
            {
                target = &v;
                break;
            }
        }
        if (target == nullptr)
        {
            for (auto& v : voices)
            {
                if (!v.active)
                {
                    target = &v;
                    break;
                }
            }
        }
        if (target == nullptr)
        {
            target = &voices[0];
            for (auto& v : voices)
                if (v.ageSec > target->ageSec)
                    target = &v;

            // Clear stolen note visual flag so keys never stay stuck lit
            if (target->midiNote >= 0 && target->midiNote < 128)
                activeNoteFlags[static_cast<size_t>(target->midiNote)].store(false);
        }

        const double freq = 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
        target->active = true;
        target->releasing = false;
        target->heldBySustain = false;
        target->midiNote = midiNote;
        target->velocity = velocity;
        target->env = 0.0f;
        target->decayEnv = 1.0f;
        target->pianoDecayCoeff = static_cast<float>(std::exp(-1.15 / sampleRate));
        target->epianoDecayCoeff = static_cast<float>(std::exp(-0.95 / sampleRate));
        target->phase = 0.0;
        target->subPhase = 0.0;
        target->phaseDetune1 = 0.0;
        target->phaseDetune2 = 0.0;
        target->phaseInc = juce::MathConstants<double>::twoPi * freq / sampleRate;
        target->ageSec = 0.0;

        if (midiNote >= 0 && midiNote < 128)
            activeNoteFlags[static_cast<size_t>(midiNote)].store(true);
    }

    void releaseVoice(int midiNote, bool sustainDown)
    {
        for (auto& v : voices)
        {
            if (v.active && v.midiNote == midiNote)
            {
                if (sustainDown)
                    v.heldBySustain = true;
                else
                    v.releasing = true;
            }
        }
    }

    float readChorus(int ch, float delaySamples, int size) const
    {
        float rp = static_cast<float>(chorusWritePos) - delaySamples;
        while (rp < 0.0f) rp += static_cast<float>(size);
        const int i0 = static_cast<int>(rp) % size;
        const int i1 = (i0 + 1) % size;
        const float f = rp - std::floor(rp);
        return chorusBuf[static_cast<size_t>(ch)][static_cast<size_t>(i0)] * (1.0f - f)
             + chorusBuf[static_cast<size_t>(ch)][static_cast<size_t>(i1)] * f;
    }

    double sampleRate = 44100.0;
    std::array<Voice, kMaxVoices> voices;
    std::array<std::atomic<bool>, 128> activeNoteFlags {};

    juce::CriticalSection eventLock;
    std::vector<NoteEvent> pendingEvents;
    bool pendingAllNotesOff = false;
    bool wasSustainDown = false;

    juce::dsp::StateVariableTPTFilter<float> masterFilter;
    juce::dsp::StateVariableTPTFilter<float> wahFilter;

    std::array<std::vector<float>, 2> chorusBuf;
    int chorusWritePos = 0;
    double chorusPhase = 0.0;
};

} // namespace ardesy::dsp
