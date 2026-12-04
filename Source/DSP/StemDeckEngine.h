#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace ardesy::dsp
{

/**
 * Built-in 6-Instrument Studio Stem Player & Local AI Separator (Demucs htdemucs_6s).
 * Plays 6 perfectly phase-locked stereo stems (Vocals, Drums, Bass, Guitar, Piano, Other)
 * directly inside the plugin and routes them into Master EQ + 18 VDJ FX.
 */
class StemDeckEngine
{
public:
    static constexpr int kNumStems = 6;

    static const std::array<const char*, kNumStems>& getStemLabels()
    {
        static const std::array<const char*, kNumStems> labels {{
            "VOCALS", "DRUMS", "BASS", "GUITAR", "PIANO", "OTHER"
        }};
        return labels;
    }

    static const std::array<const char*, kNumStems>& getStemFileKeys()
    {
        static const std::array<const char*, kNumStems> keys {{
            "vocals", "drums", "bass", "guitar", "piano", "other"
        }};
        return keys;
    }

    StemDeckEngine()
    {
        formatManager.registerBasicFormats();
        for (size_t i = 0; i < kNumStems; ++i)
        {
            gains[i].store(1.0f);
            mutes[i].store(false);
            solos[i].store(false);
            levels[i].store(0.0f);
            stemPresent[i].store(false);
        }
    }

    ~StemDeckEngine()
    {
        if (workerThread != nullptr)
        {
            workerThread->signalThreadShouldExit();
            workerThread->stopThread(4000);
            workerThread.reset();
        }
    }

    void prepare(double sr)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
    }

    // --- Transport & Mixer Controls (UI / Main Thread) ---
    void setPlaying(bool shouldPlay)
    {
        if (!hasStems.load())
            return;
        playing.store(shouldPlay);
    }

    bool isPlaying() const { return playing.load(); }

    void stopAndRewind()
    {
        playing.store(false);
        playheadSample.store(0);
        for (auto& lvl : levels)
            lvl.store(0.0f);
    }

    void setLooping(bool shouldLoop) { looping.store(shouldLoop); }
    bool isLooping() const { return looping.load(); }

    void setNormalizedPosition(double norm)
    {
        const int64_t len = totalSamples.load();
        if (len <= 0)
            return;
        const auto pos = static_cast<int64_t>(juce::jlimit(0.0, 0.9999, norm) * static_cast<double>(len));
        playheadSample.store(pos);
    }

    double getNormalizedPosition() const
    {
        const int64_t len = totalSamples.load();
        if (len <= 0)
            return 0.0;
        return juce::jlimit(0.0, 1.0, static_cast<double>(playheadSample.load()) / static_cast<double>(len));
    }

    double getCurrentSeconds() const
    {
        return static_cast<double>(playheadSample.load()) / std::max(1.0, sampleRate);
    }

    double getLengthSeconds() const
    {
        return static_cast<double>(totalSamples.load()) / std::max(1.0, sampleRate);
    }

    bool hasLoadedStems() const { return hasStems.load(); }
    bool isBusy() const { return busy.load(); }

    void setStemGain(int i, float g)
    {
        if (i >= 0 && i < kNumStems)
            gains[static_cast<size_t>(i)].store(juce::jlimit(0.0f, 1.5f, g));
    }

    float getStemGain(int i) const
    {
        return (i >= 0 && i < kNumStems) ? gains[static_cast<size_t>(i)].load() : 1.0f;
    }

    void setStemMute(int i, bool m)
    {
        if (i >= 0 && i < kNumStems)
            mutes[static_cast<size_t>(i)].store(m);
    }

    bool getStemMute(int i) const
    {
        return (i >= 0 && i < kNumStems) ? mutes[static_cast<size_t>(i)].load() : false;
    }

    void setStemSolo(int i, bool s)
    {
        if (i >= 0 && i < kNumStems)
            solos[static_cast<size_t>(i)].store(s);
    }

    bool getStemSolo(int i) const
    {
        return (i >= 0 && i < kNumStems) ? solos[static_cast<size_t>(i)].load() : false;
    }

    bool isStemPresent(int i) const
    {
        return (i >= 0 && i < kNumStems) ? stemPresent[static_cast<size_t>(i)].load() : false;
    }

    float getStemLevel(int i) const
    {
        return (i >= 0 && i < kNumStems) ? levels[static_cast<size_t>(i)].load() : 0.0f;
    }

    void resetMixer()
    {
        for (size_t i = 0; i < kNumStems; ++i)
        {
            gains[i].store(1.0f);
            mutes[i].store(false);
            solos[i].store(false);
        }
    }

    juce::String getStatusText() const
    {
        const juce::ScopedLock sl(statusLock);
        return statusText;
    }

    juce::String getLoadedTrackName() const
    {
        const juce::ScopedLock sl(statusLock);
        return loadedTrackName;
    }

    juce::File getLoadedFolder() const
    {
        const juce::ScopedLock sl(statusLock);
        return loadedFolder;
    }

    static juce::File getDefaultStemsDirectory()
    {
       #if JUCE_WINDOWS
        // In Bottles/Wine on Fedora, Linux home is mounted under Z:\home\<user>
        juce::File zHome("Z:\\home");
        if (zHome.isDirectory())
        {
            for (const auto& entry : juce::RangedDirectoryIterator(zHome, false, "*", juce::File::findDirectories))
            {
                auto cand = entry.getFile().getChildFile("Musica").getChildFile("Stems_Studio");
                if (cand.isDirectory())
                    return cand;
            }
        }
       #endif
        auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
        auto musica = home.getChildFile("Musica").getChildFile("Stems_Studio");
        if (musica.isDirectory())
            return musica;
        return home.getChildFile("Music");
    }

    // --- Async Folder Loader ---
    void loadStemFolderAsync(const juce::File& folder)
    {
        if (busy.load() || !folder.isDirectory())
            return;

        stopPreviousWorker();
        busy.store(true);
        setStatus("Cargando stems desde " + folder.getFileName() + "...");

        workerThread = std::make_unique<LoadWorker>(*this, folder);
        workerThread->startThread();
    }

    // --- Async Local AI 6-Stem Separator (Demucs htdemucs_6s) ---
    void startAISeparationAsync(const juce::File& audioFile)
    {
        if (busy.load() || !audioFile.existsAsFile())
            return;

        stopPreviousWorker();
        busy.store(true);
        setStatus("Iniciando IA (6 instrumentos): " + audioFile.getFileName() + "...");

        workerThread = std::make_unique<SeparateWorker>(*this, audioFile);
        workerThread->startThread();
    }

    // --- Open Loaded Stems directly in Audacity ---
    bool openLoadedInAudacity() const
    {
        const juce::File folder = getLoadedFolder();
        if (!folder.isDirectory())
            return false;

        juce::StringArray wavPaths;
        const auto& keys = getStemFileKeys();
        for (int i = 0; i < kNumStems; ++i)
        {
            auto f = findStemFile(folder, keys[static_cast<size_t>(i)]);
            if (f.existsAsFile())
                wavPaths.add(f.getFullPathName());
        }
        if (wavPaths.isEmpty())
            return false;

       #if JUCE_LINUX
        // Try native audacity first, then Flatpak Audacity
        juce::StringArray cmdNative;
        cmdNative.add("audacity");
        cmdNative.addArray(wavPaths);
        juce::ChildProcess proc;
        if (proc.start(cmdNative, 0))
            return true;

        juce::StringArray cmdFlatpak;
        cmdFlatpak.add("flatpak");
        cmdFlatpak.add("run");
        cmdFlatpak.add("org.audacityteam.Audacity");
        cmdFlatpak.addArray(wavPaths);
        return proc.start(cmdFlatpak, 0);
       #else
        folder.revealToUser();
        return true;
       #endif
    }

    // --- Real-Time Audio Mixing (lock-free try-lock) ---
    void process(juce::AudioBuffer<float>& buffer)
    {
        if (!playing.load() || !hasStems.load())
            return;

        const juce::SpinLock::ScopedTryLockType tryLock(deckLock);
        if (!tryLock.isLocked() || activeDeck == nullptr || activeDeck->lengthSamples <= 0)
            return;

        const int numSamples = buffer.getNumSamples();
        const int numChannels = std::min(buffer.getNumChannels(), 2);
        if (numSamples <= 0 || numChannels <= 0)
            return;

        bool anySolo = false;
        for (size_t i = 0; i < kNumStems; ++i)
            if (solos[i].load()) anySolo = true;

        std::array<float, kNumStems> effGains {};
        for (size_t i = 0; i < kNumStems; ++i)
        {
            if (anySolo)
                effGains[i] = solos[i].load() ? gains[i].load() : 0.0f;
            else
                effGains[i] = mutes[i].load() ? 0.0f : gains[i].load();
        }

        const int64_t deckLen = activeDeck->lengthSamples;
        int64_t pos = playheadSample.load();
        const bool doLoop = looping.load();

        auto* outL = buffer.getWritePointer(0);
        auto* outR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

        std::array<float, kNumStems> peaks {};

        for (int s = 0; s < numSamples; ++s)
        {
            if (pos >= deckLen)
            {
                if (doLoop)
                    pos = 0;
                else
                {
                    playing.store(false);
                    pos = 0;
                    break;
                }
            }

            float mixL = 0.0f;
            float mixR = 0.0f;
            const int idx = static_cast<int>(pos);

            for (size_t st = 0; st < kNumStems; ++st)
            {
                const auto& stemBuf = activeDeck->stems[st];
                if (idx >= stemBuf.getNumSamples() || effGains[st] <= 1e-5f)
                    continue;

                const float g = effGains[st];
                const float sl = stemBuf.getSample(0, idx) * g;
                const float sr = (stemBuf.getNumChannels() > 1 ? stemBuf.getSample(1, idx) : stemBuf.getSample(0, idx)) * g;
                mixL += sl;
                mixR += sr;
                peaks[st] = std::max(peaks[st], std::max(std::abs(sl), std::abs(sr)));
            }

            outL[s] += mixL;
            if (outR)
                outR[s] += mixR;

            ++pos;
        }

        playheadSample.store(pos);

        for (size_t st = 0; st < kNumStems; ++st)
        {
            const float prev = levels[st].load();
            levels[st].store(std::max(peaks[st], prev * 0.82f));
        }
    }

private:
    struct StemSet
    {
        std::array<juce::AudioBuffer<float>, kNumStems> stems;
        int64_t lengthSamples = 0;
    };

    void stopPreviousWorker()
    {
        if (workerThread != nullptr)
        {
            workerThread->signalThreadShouldExit();
            workerThread->stopThread(3000);
            workerThread.reset();
        }
    }

    void setStatus(const juce::String& text)
    {
        const juce::ScopedLock sl(statusLock);
        statusText = text;
    }

    static juce::File findStemFile(const juce::File& folder, const juce::String& key)
    {
        const char* exts[] = { ".wav", ".flac", ".ogg", ".mp3", ".aiff" };
        for (const char* ext : exts)
        {
            auto f = folder.getChildFile(key + ext);
            if (f.existsAsFile())
                return f;
        }
        // Fallback: scan case-insensitively
        for (const auto& entry : juce::RangedDirectoryIterator(folder, false, "*", juce::File::findFiles))
        {
            auto f = entry.getFile();
            if (f.getFileNameWithoutExtension().toLowerCase().contains(key))
                return f;
        }
        return {};
    }

    bool loadFolderBlocking(const juce::File& folder)
    {
        auto newSet = std::make_shared<StemSet>();
        int loadedCount = 0;
        int64_t maxLen = 0;
        const auto& keys = getStemFileKeys();
        std::array<bool, kNumStems> foundFlags {};

        for (int i = 0; i < kNumStems; ++i)
        {
            auto f = findStemFile(folder, keys[static_cast<size_t>(i)]);
            if (!f.existsAsFile())
                continue;

            std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(f));
            if (reader == nullptr || reader->lengthInSamples <= 0)
                continue;

            const int srcSamples = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, 48000LL * 60LL * 15LL));
            const int srcCh = std::min(static_cast<int>(reader->numChannels), 2);
            juce::AudioBuffer<float> raw(srcCh, srcSamples);
            reader->read(&raw, 0, srcSamples, 0, true, srcCh > 1);

            const double ratio = sampleRate / std::max(1.0, reader->sampleRate);
            const int dstSamples = std::max(1, static_cast<int>(std::round(static_cast<double>(srcSamples) * ratio)));

            auto& dst = newSet->stems[static_cast<size_t>(i)];
            dst.setSize(2, dstSamples, false, true, true);

            if (std::abs(ratio - 1.0) < 1e-4)
            {
                dst.copyFrom(0, 0, raw, 0, 0, std::min(srcSamples, dstSamples));
                dst.copyFrom(1, 0, raw, srcCh > 1 ? 1 : 0, 0, std::min(srcSamples, dstSamples));
            }
            else
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto* srcPtr = raw.getReadPointer(ch < srcCh ? ch : 0);
                    auto* dstPtr = dst.getWritePointer(ch);
                    for (int n = 0; n < dstSamples; ++n)
                    {
                        const double srcPos = static_cast<double>(n) / ratio;
                        const int i0 = juce::jlimit(0, srcSamples - 1, static_cast<int>(srcPos));
                        const int i1 = std::min(srcSamples - 1, i0 + 1);
                        const float frac = static_cast<float>(srcPos - static_cast<double>(i0));
                        dstPtr[n] = srcPtr[i0] * (1.0f - frac) + srcPtr[i1] * frac;
                    }
                }
            }

            maxLen = std::max<int64_t>(maxLen, dstSamples);
            foundFlags[static_cast<size_t>(i)] = true;
            ++loadedCount;
        }

        if (loadedCount == 0)
        {
            setStatus("No se encontraron pistas WAV (vocals/drums/bass/guitar/piano/other).");
            return false;
        }

        newSet->lengthSamples = maxLen;

        {
            const juce::SpinLock::ScopedLockType sl(deckLock);
            activeDeck = std::move(newSet);
        }

        totalSamples.store(maxLen);
        playheadSample.store(0);
        for (size_t i = 0; i < kNumStems; ++i)
            stemPresent[i].store(foundFlags[i]);
        hasStems.store(true);

        {
            const juce::ScopedLock sl(statusLock);
            loadedFolder = folder;
            loadedTrackName = folder.getFileName();
            statusText = "LISTO: " + juce::String(loadedCount) + " instrumentos cargados (" + folder.getFileName() + ")";
        }

        return true;
    }

    class LoadWorker : public juce::Thread
    {
    public:
        LoadWorker(StemDeckEngine& o, juce::File f) : juce::Thread("StemLoadWorker"), owner(o), folder(std::move(f)) {}
        void run() override
        {
            owner.loadFolderBlocking(folder);
            owner.busy.store(false);
        }
    private:
        StemDeckEngine& owner;
        juce::File folder;
    };

    class SeparateWorker : public juce::Thread
    {
    public:
        SeparateWorker(StemDeckEngine& o, juce::File f) : juce::Thread("StemAISeparator"), owner(o), audioFile(std::move(f)) {}

        void run() override
        {
           #if JUCE_LINUX
            auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
            auto pyBin = home.getChildFile("stems-env").getChildFile("bin").getChildFile("python");

            juce::File runnerScript;
            const juce::File candidates[] = {
                home.getChildFile(".local").getChildFile("share").getChildFile("ardesy61").getChildFile("run_stems.py"),
                home.getChildFile("ardesy61-master-fx").getChildFile("scripts").getChildFile("run_stems.py")
            };
            for (const auto& c : candidates)
            {
                if (c.existsAsFile())
                {
                    runnerScript = c;
                    break;
                }
            }

            if (!pyBin.existsAsFile() || !runnerScript.existsAsFile())
            {
                owner.setStatus("Falta motor IA local. Ejecuta ./scripts/install-all-fedora.sh en tu terminal.");
                owner.busy.store(false);
                return;
            }

            auto outRoot = home.getChildFile("Musica").getChildFile("Stems_Studio");
            auto stemFolder = outRoot.getChildFile(audioFile.getFileNameWithoutExtension());
            stemFolder.createDirectory();

            owner.setStatus("Separando 6 instrumentos con IA (Demucs htdemucs_6s)... espera ~30-90s");

            juce::StringArray cmd;
            cmd.add(pyBin.getFullPathName());
            cmd.add(runnerScript.getFullPathName());
            cmd.add(audioFile.getFullPathName());
            cmd.add("htdemucs_6s");
            cmd.add(stemFolder.getFullPathName());

            juce::ChildProcess proc;
            if (!proc.start(cmd, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
            {
                owner.setStatus("Error al iniciar motor Demucs IA.");
                owner.busy.store(false);
                return;
            }

            juce::String lastLine;
            char buf[256];
            while (proc.isRunning() && !threadShouldExit())
            {
                const int n = proc.readProcessOutput(buf, sizeof(buf) - 1);
                if (n > 0)
                {
                    buf[n] = '\0';
                    juce::String chunk(buf);
                    auto lines = juce::StringArray::fromLines(chunk);
                    for (const auto& l : lines)
                    {
                        auto trimmed = l.trim();
                        if (trimmed.isNotEmpty())
                        {
                            lastLine = trimmed;
                            owner.setStatus("IA: " + trimmed.substring(0, 72));
                        }
                    }
                }
                else
                {
                    wait(120);
                }
            }

            if (threadShouldExit())
            {
                proc.kill();
                owner.setStatus("Separacion cancelada.");
                owner.busy.store(false);
                return;
            }

            const int exitCode = static_cast<int>(proc.getExitCode());
            if (exitCode != 0)
            {
                owner.setStatus("Error IA (codigo " + juce::String(exitCode) + "): " + lastLine.substring(0, 60));
                owner.busy.store(false);
                return;
            }

            if (stemFolder.isDirectory())
            {
                owner.setStatus("Cargando las 6 pistas separadas...");
                owner.loadFolderBlocking(stemFolder);
            }
            else
            {
                owner.setStatus("Separacion lista en " + outRoot.getFullPathName());
            }
           #else
            owner.setStatus("En Virtual DJ/Bottles usa LIVE STEMS o carga carpetas desde Z:\\home\\...\\Musica\\Stems_Studio");
           #endif
            owner.busy.store(false);
        }

    private:
        StemDeckEngine& owner;
        juce::File audioFile;
    };

    juce::AudioFormatManager formatManager;
    double sampleRate = 44100.0;

    juce::SpinLock deckLock;
    std::shared_ptr<StemSet> activeDeck;

    std::atomic<bool> playing { false };
    std::atomic<bool> looping { true };
    std::atomic<bool> hasStems { false };
    std::atomic<bool> busy { false };
    std::atomic<int64_t> playheadSample { 0 };
    std::atomic<int64_t> totalSamples { 0 };

    std::array<std::atomic<float>, kNumStems> gains {};
    std::array<std::atomic<bool>, kNumStems> mutes {};
    std::array<std::atomic<bool>, kNumStems> solos {};
    std::array<std::atomic<bool>, kNumStems> stemPresent {};
    std::array<std::atomic<float>, kNumStems> levels {};

    mutable juce::CriticalSection statusLock;
    juce::String statusText { "LIVE STEMS activo en vivo | O separa/carga 6 pistas IA aqui." };
    juce::String loadedTrackName { "Sin cancion cargada" };
    juce::File loadedFolder;

    std::unique_ptr<juce::Thread> workerThread;
};

} // namespace ardesy::dsp
