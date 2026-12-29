using System.Collections.Concurrent;
using System.IO;
using System.Text.Json;
using FXStudioWpf.Models;
using NAudio.Dsp;
using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace FXStudioWpf.Services;

public sealed class AudioEngineService : IDisposable
{
    private const int OutputSampleRate = 44100;
    private const int OutputChannels = 2;

    private WaveOutEvent? _waveOut;
    private MixingSampleProvider? _mixer;
    private readonly object _initLock = new();
    private bool _audioUnavailable;

    private readonly ConcurrentDictionary<string, CachedSample> _sampleCache = new();
    public List<InstrumentSampleInfo> Instruments { get; } = new();

    // Micrófono FX en vivo
    private WaveInEvent? _micIn;
    private BufferedWaveProvider? _micBuffer;
    private MicDspSampleProvider? _micDsp;
    public bool IsMicActive { get; private set; }
    public event Action<float>? MicLevelChanged;

    private sealed class CachedSample
    {
        public required float[] MonoOrInterleaved { get; init; }
        public required int SampleRate { get; init; }
        public required int Channels { get; init; }
    }

    public AudioEngineService()
    {
        LoadManifest();
    }

    private void EnsureOutputInitialized()
    {
        if (_waveOut != null || _audioUnavailable) return;
        lock (_initLock)
        {
            if (_waveOut != null || _audioUnavailable) return;
            try
            {
                _mixer = new MixingSampleProvider(WaveFormat.CreateIeeeFloatWaveFormat(OutputSampleRate, OutputChannels))
                {
                    ReadFully = true
                };
                _waveOut = new WaveOutEvent { DesiredLatency = 60 };
                _waveOut.Init(_mixer);
                _waveOut.Play();
            }
            catch
            {
                _audioUnavailable = true;
            }
        }
    }

    private static string ResolveSamplesRoot()
    {
        string[] candidates =
        {
            Path.Combine(AppContext.BaseDirectory, "samples"),
            Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "tauri-app", "dist", "samples")),
            Path.GetFullPath(Path.Combine(Environment.CurrentDirectory, "samples")),
            Path.GetFullPath(Path.Combine(Environment.CurrentDirectory, "..", "tauri-app", "dist", "samples"))
        };
        foreach (var c in candidates)
            if (Directory.Exists(c)) return c;
        return candidates[0];
    }

    private void LoadManifest()
    {
        string[] palette =
        {
            "#FB923C", "#38BDF8", "#60A5FA", "#F59E0B", "#EAB308", "#A855F7",
            "#EC4899", "#10B981", "#22C55E", "#F43F5E", "#EF4444", "#818CF8",
            "#C084FC", "#2DD4BF", "#34D399", "#FBBF24", "#FB7185", "#F97316",
            "#06B6D4", "#8B5CF6", "#14B8A6", "#F472B6"
        };

        var root = ResolveSamplesRoot();
        var manifestPath = Path.Combine(root, "manifest.json");
        if (File.Exists(manifestPath))
        {
            try
            {
                using var doc = JsonDocument.Parse(File.ReadAllText(manifestPath));
                if (doc.RootElement.TryGetProperty("instruments", out var arr))
                {
                    int idx = 0;
                    foreach (var el in arr.EnumerateArray())
                    {
                        var relFile = el.GetProperty("file").GetString() ?? "";
                        var fileName = Path.GetFileName(relFile);
                        Instruments.Add(new InstrumentSampleInfo
                        {
                            Id = el.GetProperty("id").GetString() ?? $"inst_{idx}",
                            Name = el.GetProperty("name").GetString() ?? $"Inst {idx + 1}",
                            File = Path.Combine(root, fileName),
                            Program = el.TryGetProperty("program", out var p) ? p.GetInt32() : 0,
                            BaseMidi = el.TryGetProperty("baseMidi", out var bm) ? bm.GetInt32() : 60,
                            ColorHex = palette[idx % palette.Length]
                        });
                        idx++;
                    }
                }
            }
            catch
            {
                // Fallback below
            }
        }

        if (Instruments.Count == 0)
        {
            Instruments.Add(new InstrumentSampleInfo { Id = "marimba", Name = "Marimba", BaseMidi = 60, ColorHex = "#FB923C" });
            Instruments.Add(new InstrumentSampleInfo { Id = "piano_clasico", Name = "Piano Clásico", BaseMidi = 60, ColorHex = "#38BDF8" });
            Instruments.Add(new InstrumentSampleInfo { Id = "sub_bass", Name = "Sub Bass", BaseMidi = 36, ColorHex = "#EF4444" });
            Instruments.Add(new InstrumentSampleInfo { Id = "lead", Name = "Lead Saw", BaseMidi = 60, ColorHex = "#8B5CF6" });
        }
    }

    public (float[] Samples, int SampleRate, int Channels)? LoadAudioFile(string path)
    {
        if (!File.Exists(path)) return null;
        try
        {
            using var reader = new AudioFileReader(path);
            var list = new List<float>(Math.Max(4096, (int)(reader.Length / 4)));
            var buffer = new float[reader.WaveFormat.SampleRate * reader.WaveFormat.Channels];
            int read;
            while ((read = reader.Read(buffer, 0, buffer.Length)) > 0)
            {
                for (int i = 0; i < read; i++) list.Add(buffer[i]);
            }
            return (list.ToArray(), reader.WaveFormat.SampleRate, reader.WaveFormat.Channels);
        }
        catch
        {
            return null;
        }
    }

    private CachedSample? GetOrLoadInstrumentSample(InstrumentSampleInfo inst)
    {
        if (string.IsNullOrWhiteSpace(inst.File) || !File.Exists(inst.File))
            return null;

        return _sampleCache.GetOrAdd(inst.Id, _ =>
        {
            var loaded = LoadAudioFile(inst.File);
            if (loaded is null)
            {
                return new CachedSample
                {
                    MonoOrInterleaved = Array.Empty<float>(),
                    SampleRate = OutputSampleRate,
                    Channels = 1
                };
            }
            return new CachedSample
            {
                MonoOrInterleaved = loaded.Value.Samples,
                SampleRate = loaded.Value.SampleRate,
                Channels = loaded.Value.Channels
            };
        });
    }

    public void PlayNote(string instrumentId, int midiNote, float volume = 0.75f, float durationSec = 1.4f, float[]? customWav = null, int customRate = 44100, int customChannels = 1)
    {
        EnsureOutputInitialized();
        if (_mixer == null) return;

        volume = Math.Clamp(volume, 0f, 1.5f);

        if (customWav != null && customWav.Length > 0)
        {
            double ratio = Math.Pow(2.0, (midiNote - 60) / 12.0);
            var voice = new ResampledVoiceProvider(customWav, customRate, customChannels, OutputSampleRate, ratio, volume, 0f, 1f, durationSec);
            _mixer.AddMixerInput(voice);
            return;
        }

        var inst = Instruments.FirstOrDefault(i => i.Id == instrumentId) ?? Instruments.FirstOrDefault();
        var cached = inst != null ? GetOrLoadInstrumentSample(inst) : null;

        if (cached != null && cached.MonoOrInterleaved.Length > 0 && inst != null)
        {
            double ratio = Math.Pow(2.0, (midiNote - inst.BaseMidi) / 12.0);
            var voice = new ResampledVoiceProvider(
                cached.MonoOrInterleaved,
                cached.SampleRate,
                cached.Channels,
                OutputSampleRate,
                ratio,
                volume,
                0f,
                1f,
                durationSec);
            _mixer.AddMixerInput(voice);
        }
        else
        {
            double freq = 440.0 * Math.Pow(2.0, (midiNote - 69) / 12.0);
            var synth = new SynthFallbackVoiceProvider(OutputSampleRate, freq, volume * 0.45f, Math.Min(durationSec, 1.2f));
            _mixer.AddMixerInput(synth);
        }
    }

    public void PlaySamplePad(SamplePadModel pad, float volume = 0.8f)
    {
        EnsureOutputInitialized();
        if (_mixer == null) return;

        if (pad.AudioSamples != null && pad.AudioSamples.Length > 0)
        {
            var voice = new ResampledVoiceProvider(
                pad.AudioSamples,
                pad.SampleRate,
                pad.Channels,
                OutputSampleRate,
                1.0,
                Math.Clamp(volume, 0f, 1.5f),
                Math.Clamp(pad.StartRatio, 0f, 0.99f),
                Math.Clamp(pad.EndRatio, 0.01f, 1f),
                maxDurationSec: 30f);
            _mixer.AddMixerInput(voice);
            return;
        }

        // Built-in percussion synth fallback for empty default pads
        var drum = new SynthDrumVoiceProvider(OutputSampleRate, pad.Index, Math.Clamp(volume, 0f, 1.2f));
        _mixer.AddMixerInput(drum);
    }

    public static List<(string Name, float Start, float End)> SliceAudio(float[] samples, int channels, bool byPeaks, int count = 8)
    {
        var result = new List<(string, float, float)>(count);
        int totalFrames = samples.Length / Math.Max(1, channels);
        if (totalFrames <= 0)
        {
            for (int i = 0; i < count; i++)
                result.Add(($"Corte {i + 1}", i / (float)count, (i + 1) / (float)count));
            return result;
        }

        if (!byPeaks)
        {
            for (int i = 0; i < count; i++)
                result.Add(($"MPC {i + 1}", i / (float)count, (i + 1) / (float)count));
            return result;
        }

        int block = Math.Max(256, totalFrames / 256);
        var energies = new List<(int Frame, float Energy)>();
        for (int f = 0; f < totalFrames; f += block)
        {
            float sum = 0;
            int end = Math.Min(totalFrames, f + block);
            for (int j = f; j < end; j++)
            {
                float s = Math.Abs(samples[j * channels]);
                sum += s;
            }
            energies.Add((f, sum / Math.Max(1, end - f)));
        }

        int minGap = totalFrames / (count * 2);
        var peaks = new List<int> { 0 };
        foreach (var e in energies.OrderByDescending(x => x.Energy))
        {
            if (peaks.Count >= count) break;
            if (peaks.All(p => Math.Abs(p - e.Frame) >= minGap))
                peaks.Add(e.Frame);
        }
        peaks.Sort();
        while (peaks.Count < count)
            peaks.Add((int)((peaks.Count / (float)count) * totalFrames));

        for (int i = 0; i < count; i++)
        {
            float start = peaks[i] / (float)totalFrames;
            float end = (i + 1 < count ? peaks[i + 1] : totalFrames) / (float)totalFrames;
            if (end <= start + 0.01f) end = Math.Min(1f, start + (1f / count));
            result.Add(($"Pico {i + 1}", start, end));
        }
        return result;
    }

    public static List<string> GetMicDevices()
    {
        var list = new List<string>();
        try
        {
            for (int i = 0; i < WaveIn.DeviceCount; i++)
            {
                var caps = WaveIn.GetCapabilities(i);
                list.Add($"{i}: {caps.ProductName}");
            }
        }
        catch
        {
            // Ignored on non-Windows host
        }
        if (list.Count == 0)
            list.Add("0: Micrófono predeterminado del sistema");
        return list;
    }

    public bool StartMic(int deviceIndex, MicPresetModel preset, bool monitorEnabled, out string error)
    {
        error = string.Empty;
        StopMic();
        try
        {
            EnsureOutputInitialized();
            if (_mixer == null)
            {
                error = "No hay dispositivo de salida de audio disponible.";
                return false;
            }

            _micIn = new WaveInEvent
            {
                DeviceNumber = Math.Max(0, deviceIndex),
                WaveFormat = new WaveFormat(OutputSampleRate, 16, 1),
                BufferMilliseconds = 30
            };

            _micBuffer = new BufferedWaveProvider(_micIn.WaveFormat)
            {
                DiscardOnBufferOverflow = true,
                BufferDuration = TimeSpan.FromMilliseconds(250)
            };

            _micIn.DataAvailable += (_, e) => _micBuffer?.AddSamples(e.Buffer, 0, e.BytesRecorded);

            _micDsp = new MicDspSampleProvider(_micBuffer.ToSampleProvider(), OutputSampleRate)
            {
                MonitorEnabled = monitorEnabled
            };
            _micDsp.ApplyPreset(preset);
            _micDsp.LevelUpdated += lvl => MicLevelChanged?.Invoke(lvl);

            _mixer.AddMixerInput(_micDsp);
            _micIn.StartRecording();
            IsMicActive = true;
            return true;
        }
        catch (Exception ex)
        {
            StopMic();
            error = ex.Message;
            return false;
        }
    }

    public void UpdateMicParams(MicPresetModel preset, bool monitorEnabled)
    {
        if (_micDsp == null) return;
        _micDsp.MonitorEnabled = monitorEnabled;
        _micDsp.ApplyPreset(preset);
    }

    public void StopMic()
    {
        IsMicActive = false;
        if (_micDsp != null && _mixer != null)
        {
            _mixer.RemoveMixerInput(_micDsp);
            _micDsp = null;
        }
        if (_micIn != null)
        {
            try { _micIn.StopRecording(); } catch { }
            _micIn.Dispose();
            _micIn = null;
        }
        _micBuffer = null;
        MicLevelChanged?.Invoke(0f);
    }

    public void Dispose()
    {
        StopMic();
        if (_waveOut != null)
        {
            try { _waveOut.Stop(); } catch { }
            _waveOut.Dispose();
            _waveOut = null;
        }
    }

    /// <summary>Linearly resampled pitch-shifted stereo voice for WAV playback.</summary>
    private sealed class ResampledVoiceProvider : ISampleProvider
    {
        private readonly float[] _src;
        private readonly int _srcChannels;
        private readonly double _step;
        private readonly int _endFrame;
        private readonly float _gain;
        private readonly int _maxOutFrames;
        private double _posFrame;
        private int _framesEmitted;

        public WaveFormat WaveFormat { get; }

        public ResampledVoiceProvider(
            float[] src, int srcRate, int srcChannels, int outRate,
            double pitchRatio, float gain, float startRatio, float endRatio, float maxDurationSec)
        {
            _src = src;
            _srcChannels = Math.Max(1, srcChannels);
            int totalFrames = src.Length / _srcChannels;
            int startFrame = Math.Clamp((int)(totalFrames * startRatio), 0, Math.Max(0, totalFrames - 1));
            _endFrame = Math.Clamp((int)(totalFrames * endRatio), startFrame + 1, totalFrames);
            _posFrame = startFrame;
            _step = (srcRate / (double)outRate) * pitchRatio;
            _gain = gain;
            _maxOutFrames = (int)(outRate * maxDurationSec);
            WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(outRate, 2);
        }

        public int Read(float[] buffer, int offset, int count)
        {
            int framesRequested = count / 2;
            int outSamples = 0;
            for (int f = 0; f < framesRequested; f++)
            {
                if (_posFrame >= _endFrame - 1 || _framesEmitted >= _maxOutFrames)
                    break;

                int i0 = (int)_posFrame;
                float frac = (float)(_posFrame - i0);
                int i1 = Math.Min(i0 + 1, _endFrame - 1);

                float left, right;
                if (_srcChannels == 1)
                {
                    float s = _src[i0] + (_src[i1] - _src[i0]) * frac;
                    left = right = s;
                }
                else
                {
                    left = _src[i0 * _srcChannels] + (_src[i1 * _srcChannels] - _src[i0 * _srcChannels]) * frac;
                    right = _src[i0 * _srcChannels + 1] + (_src[i1 * _srcChannels + 1] - _src[i0 * _srcChannels + 1]) * frac;
                }

                // Soft fade-out at tail to prevent clicks
                float env = 1f;
                int remaining = _maxOutFrames - _framesEmitted;
                if (remaining < 1200)
                    env = remaining / 1200f;

                buffer[offset + outSamples++] = left * _gain * env;
                buffer[offset + outSamples++] = right * _gain * env;

                _posFrame += _step;
                _framesEmitted++;
            }
            return outSamples;
        }
    }

    private sealed class SynthFallbackVoiceProvider : ISampleProvider
    {
        private readonly double _phaseInc;
        private readonly float _gain;
        private readonly int _totalFrames;
        private double _phase;
        private int _frames;

        public WaveFormat WaveFormat { get; }

        public SynthFallbackVoiceProvider(int sampleRate, double freq, float gain, float durationSec)
        {
            WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(sampleRate, 2);
            _phaseInc = 2.0 * Math.PI * freq / sampleRate;
            _gain = gain;
            _totalFrames = (int)(sampleRate * durationSec);
        }

        public int Read(float[] buffer, int offset, int count)
        {
            int frames = count / 2;
            int written = 0;
            for (int i = 0; i < frames && _frames < _totalFrames; i++)
            {
                float env = MathF.Exp(-4.5f * _frames / _totalFrames);
                float sample = (float)(Math.Sin(_phase) * 0.7 + Math.Sin(_phase * 2.0) * 0.2 + Math.Sin(_phase * 3.0) * 0.1) * _gain * env;
                buffer[offset + written++] = sample;
                buffer[offset + written++] = sample;
                _phase += _phaseInc;
                _frames++;
            }
            return written;
        }
    }

    private sealed class SynthDrumVoiceProvider : ISampleProvider
    {
        private readonly int _padIndex;
        private readonly float _gain;
        private readonly int _sampleRate;
        private readonly int _totalFrames;
        private readonly Random _rng = new();
        private double _phase;
        private int _frames;

        public WaveFormat WaveFormat { get; }

        public SynthDrumVoiceProvider(int sampleRate, int padIndex, float gain)
        {
            _sampleRate = sampleRate;
            _padIndex = padIndex;
            _gain = gain * 0.6f;
            _totalFrames = (int)(sampleRate * 0.35f);
            WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(sampleRate, 2);
        }

        public int Read(float[] buffer, int offset, int count)
        {
            int frames = count / 2;
            int written = 0;
            for (int i = 0; i < frames && _frames < _totalFrames; i++)
            {
                float t = _frames / (float)_sampleRate;
                float env = MathF.Exp(-t * (10f + (_padIndex % 4) * 5f));
                float s;
                if (_padIndex % 4 == 0) // Kick
                {
                    double f = 150.0 * Math.Exp(-t * 22.0) + 46.0;
                    _phase += 2.0 * Math.PI * f / _sampleRate;
                    s = (float)Math.Sin(_phase) * env;
                }
                else if (_padIndex % 4 == 1) // Snare
                {
                    _phase += 2.0 * Math.PI * 190.0 / _sampleRate;
                    s = ((float)Math.Sin(_phase) * 0.45f + (float)(_rng.NextDouble() * 2 - 1) * 0.55f) * env;
                }
                else if (_padIndex % 4 == 2) // HiHat
                {
                    s = (float)(_rng.NextDouble() * 2 - 1) * MathF.Exp(-t * 36f) * 0.6f;
                }
                else // Perc / Clap
                {
                    double f = 320.0 + (_padIndex * 65.0);
                    _phase += 2.0 * Math.PI * f / _sampleRate;
                    s = ((float)Math.Sin(_phase) * 0.6f + (float)(_rng.NextDouble() * 2 - 1) * 0.25f) * env;
                }

                s *= _gain;
                buffer[offset + written++] = s;
                buffer[offset + written++] = s;
                _frames++;
            }
            return written;
        }
    }

    /// <summary>Live microphone DSP chain: Gain -> Formant Biquad -> Drive -> RingMod/Vocoder -> Echo -> Reverb.</summary>
    private sealed class MicDspSampleProvider : ISampleProvider
    {
        private readonly ISampleProvider _source;
        private readonly int _sampleRate;
        private readonly float[] _monoScratch = new float[4096];

        private readonly float[] _delayLine;
        private int _delayIdx;
        private readonly float[] _rev1;
        private readonly float[] _rev2;
        private int _rev1Idx;
        private int _rev2Idx;

        private BiQuadFilter _bandpass;
        private bool _useBandpass;
        private bool _useRing;
        private float _gain = 1.2f;
        private float _mix = 0.85f;
        private float _carrierHz = 135f;
        private float _drive = 0.22f;
        private float _echo = 0.26f;
        private float _reverb = 0.28f;
        private double _carrierPhase;

        public bool MonitorEnabled { get; set; }
        public event Action<float>? LevelUpdated;
        public WaveFormat WaveFormat { get; }

        public MicDspSampleProvider(ISampleProvider monoSource, int sampleRate)
        {
            _source = monoSource;
            _sampleRate = sampleRate;
            WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(sampleRate, 2);
            _delayLine = new float[(int)(sampleRate * 0.26)];
            _rev1 = new float[(int)(sampleRate * 0.043)];
            _rev2 = new float[(int)(sampleRate * 0.067)];
            _bandpass = BiQuadFilter.BandPassFilterConstantPeakGain(sampleRate, 1450f, 4.5f);
        }

        public void ApplyPreset(MicPresetModel p)
        {
            _gain = (p.Gain / 100f) * 1.8f;
            _mix = p.Mix / 100f;
            _carrierHz = p.CarrierHz;
            _drive = p.Drive / 100f;
            _echo = (p.Echo / 100f) * 0.65f;
            _reverb = (p.Reverb / 100f) * 0.68f;
            _useRing = p.RingMod && p.CarrierHz > 0;
            _useBandpass = p.BandpassHz > 0;
            if (_useBandpass)
                _bandpass = BiQuadFilter.BandPassFilterConstantPeakGain(_sampleRate, Math.Clamp(p.BandpassHz, 80f, 12000f), Math.Clamp(p.BandpassQ, 0.5f, 12f));
        }

        public int Read(float[] buffer, int offset, int count)
        {
            int frames = Math.Min(count / 2, _monoScratch.Length);
            int read = _source.Read(_monoScratch, 0, frames);
            float sumSq = 0f;

            for (int i = 0; i < frames; i++)
            {
                float dry = i < read ? _monoScratch[i] * _gain : 0f;
                sumSq += dry * dry;

                float wet = dry;
                if (_useBandpass)
                    wet = _bandpass.Transform(wet);

                if (_drive > 0.01f)
                {
                    float k = 1f + _drive * 14f;
                    wet = MathF.Tanh(wet * k) / MathF.Tanh(k);
                }

                if (_useRing)
                {
                    _carrierPhase += _carrierHz / _sampleRate;
                    if (_carrierPhase >= 1.0) _carrierPhase -= 1.0;
                    float saw = (float)(2.0 * _carrierPhase - 1.0);
                    wet *= (0.35f + 0.9f * saw);
                }

                // Echo delay
                float delayed = _delayLine[_delayIdx];
                _delayLine[_delayIdx] = wet + delayed * 0.42f;
                _delayIdx = (_delayIdx + 1) % _delayLine.Length;
                wet += delayed * _echo;

                // Dual comb reverb
                float r1 = _rev1[_rev1Idx];
                float r2 = _rev2[_rev2Idx];
                _rev1[_rev1Idx] = wet + r1 * 0.62f;
                _rev2[_rev2Idx] = wet + r2 * 0.58f;
                _rev1Idx = (_rev1Idx + 1) % _rev1.Length;
                _rev2Idx = (_rev2Idx + 1) % _rev2.Length;
                wet += (r1 + r2) * 0.5f * _reverb;

                float mixed = dry * (1f - _mix * 0.75f) + wet * _mix;
                mixed = Math.Clamp(mixed, -0.95f, 0.95f);

                float outSample = MonitorEnabled ? mixed * 0.9f : 0f;
                buffer[offset + i * 2] = outSample;
                buffer[offset + i * 2 + 1] = outSample;
            }

            float rms = frames > 0 ? MathF.Sqrt(sumSq / frames) : 0f;
            LevelUpdated?.Invoke(Math.Clamp(rms * 3.5f, 0f, 1f));
            return frames * 2;
        }
    }
}
