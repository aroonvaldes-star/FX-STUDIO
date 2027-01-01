using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Threading.Tasks;

namespace FXStudioWPF.Sync;

/// <summary>
/// Fachada de alto nivel para sincronización multi-instancia (MemoryMappedFile)
/// integrada con FXStudioWPF.
/// </summary>
public sealed class SyncManager : IDisposable
{
    private readonly MemoryMappedFileSync _mmfSync;
    private bool _disposed;

    public event Action<MemoryMappedFileSync.SyncSettings>? SettingsChanged;
    public event Action<List<MemoryMappedFileSync.DeckState>>? DecksStateChanged;
    public event Action<List<MemoryMappedFileSync.AudioFileIndex>>? AudioIndexChanged;
    public event Action<MemoryMappedFileSync.SyncCommand>? CommandReceived;
    public event Action<int>? InstanceCountChanged;
    public event Action<string>? ErrorOccurred;

    public bool IsFirstInstance => _mmfSync.IsFirstInstance;
    public int InstanceCount => _mmfSync.InstanceCount;

    public SyncManager(string instanceName = "FXStudio_6Decks")
    {
        _mmfSync = new MemoryMappedFileSync(instanceName);

        _mmfSync.SettingsChanged += OnSettingsChanged;
        _mmfSync.DecksStateChanged += OnDecksStateChanged;
        _mmfSync.AudioIndexChanged += OnAudioIndexChanged;
        _mmfSync.CommandReceived += OnCommandReceived;
        _mmfSync.InstanceCountChanged += OnInstanceCountChanged;
        _mmfSync.ErrorOccurred += OnErrorOccurred;
    }

    // API Pública - Settings
    public MemoryMappedFileSync.SyncSettings GetSettings() => _mmfSync.GetSettings();

    public void UpdateSettings(Action<MemoryMappedFileSync.SyncSettings> modifyAction) =>
        _mmfSync.UpdateSettings(modifyAction);

    public void SetSetting(string key, object value)
    {
        _mmfSync.UpdateSettings(s =>
        {
            var prop = s.GetType().GetProperty(key);
            if (prop != null && prop.CanWrite)
            {
                prop.SetValue(s, Convert.ChangeType(value, prop.PropertyType));
            }
            else
            {
                s.Custom[key] = value;
            }
        });
    }

    public T? GetSetting<T>(string key, T? defaultValue = default)
    {
        var settings = GetSettings();
        var prop = settings.GetType().GetProperty(key);
        if (prop != null && prop.GetValue(settings) is T propVal) return propVal;
        if (settings.Custom.TryGetValue(key, out var val) && val is T tVal) return tVal;
        return defaultValue;
    }

    // API Pública - Deck States
    public List<MemoryMappedFileSync.DeckState> GetAllDecksState() => _mmfSync.GetAllDecksState();

    public MemoryMappedFileSync.DeckState GetDeckState(string deckId) => _mmfSync.GetDeckState(deckId);

    public void UpdateDeckState(MemoryMappedFileSync.DeckState deckState) => _mmfSync.UpdateDeckState(deckState);

    public void UpdateDeckState(string deckId, Action<MemoryMappedFileSync.DeckState> modifyAction)
    {
        var deck = GetDeckState(deckId);
        modifyAction(deck);
        _mmfSync.UpdateDeckState(deck);
    }

    public void UpdateMultipleDecks(IEnumerable<MemoryMappedFileSync.DeckState> deckStates) =>
        _mmfSync.UpdateMultipleDecks(deckStates);

    public void SetDeckPlaying(string deckId, bool playing) =>
        UpdateDeckState(deckId, d => { d.IsPlaying = playing; d.IsPaused = !playing; });

    public void SetDeckPosition(string deckId, double positionSeconds) =>
        UpdateDeckState(deckId, d => d.Position = positionSeconds);

    public void SetDeckVolume(string deckId, double volume) =>
        UpdateDeckState(deckId, d => d.Volume = Math.Clamp(volume, 0.0, 1.0));

    public void SetDeckTrack(string deckId, string trackPath, double duration = 0) =>
        UpdateDeckState(deckId, d => { d.CurrentTrackPath = trackPath; d.Duration = duration; d.Position = 0; });

    public void SetDeckTitle(string deckId, string title) =>
        UpdateDeckState(deckId, d => d.Title = title ?? "");

    public void SetDeckBpm(string deckId, int bpm, int baseBpm = 0) =>
        UpdateDeckState(deckId, d => { d.Bpm = bpm; d.BaseBpm = baseBpm > 0 ? baseBpm : bpm; });

    public void SetDeckPlaybackRate(string deckId, double rate) =>
        UpdateDeckState(deckId, d => d.PlaybackRate = Math.Clamp(rate, 0.25, 4.0));

    public void SetDeckBeatOffset(string deckId, double beatOffsetSeconds) =>
        UpdateDeckState(deckId, d => d.BeatOffset = beatOffsetSeconds);

    public void SetDeckLoop(string deckId, bool loopOn, double loopStart = 0, double loopLen = 0) =>
        UpdateDeckState(deckId, d => { d.LoopOn = loopOn; d.LoopStart = loopStart; d.LoopLen = loopLen; });

    public void SetDeckWaveformHash(string deckId, string fileHash) =>
        UpdateDeckState(deckId, d => d.FileHash = fileHash ?? "");

    public void LoadDeckTrackFull(
        string deckId,
        string trackPath,
        string title,
        double duration,
        int bpm,
        int baseBpm = 0,
        string fileHash = "")
    {
        UpdateDeckState(deckId, d =>
        {
            d.CurrentTrackPath = trackPath;
            d.Title = title ?? "";
            d.Duration = duration;
            d.Position = 0;
            d.Bpm = bpm;
            d.BaseBpm = baseBpm > 0 ? baseBpm : bpm;
            d.PlaybackRate = 1.0;
            d.BeatOffset = 0;
            d.LoopOn = false;
            d.LoopStart = 0;
            d.LoopLen = 0;
            d.FileHash = fileHash ?? "";
        });
    }

    public void AddDeckEffect(string deckId, MemoryMappedFileSync.ActiveEffect effect)
    {
        UpdateDeckState(deckId, d =>
        {
            d.ActiveEffects.RemoveAll(e => e.EffectId == effect.EffectId);
            d.ActiveEffects.Add(effect);
        });
    }

    public void RemoveDeckEffect(string deckId, string effectId) =>
        UpdateDeckState(deckId, d => d.ActiveEffects.RemoveAll(e => e.EffectId == effectId));

    public void ClearDeckEffects(string deckId) =>
        UpdateDeckState(deckId, d => d.ActiveEffects.Clear());

    // API Pública - Audio File Index
    public List<MemoryMappedFileSync.AudioFileIndex> GetAudioIndex() => _mmfSync.GetAudioIndex();

    public MemoryMappedFileSync.AudioFileIndex? FindAudioFile(string fileHash) => _mmfSync.FindAudioFile(fileHash);

    public async Task<MemoryMappedFileSync.AudioFileIndex> RegisterAudioFileAsync(
        string filePath,
        string[]? stemsPaths = null)
    {
        var fileInfo = new FileInfo(filePath);
        if (!fileInfo.Exists) throw new FileNotFoundException("Archivo no encontrado", filePath);

        var hash = await ComputeFileHashAsync(filePath);

        var index = new MemoryMappedFileSync.AudioFileIndex
        {
            FileHash = hash,
            OriginalPath = filePath,
            CachedPath = filePath,
            FileSize = fileInfo.Length,
            CachedAt = DateTime.UtcNow,
            LastAccessed = DateTime.UtcNow,
            StemsPaths = stemsPaths ?? Array.Empty<string>()
        };

        _mmfSync.AddOrUpdateAudioFile(index);
        return index;
    }

    public void SetAudioFileWaveformData(
        string fileHash,
        float[] peaks,
        float[] cores,
        float[] transients,
        float[]? kickOnsets = null,
        int bins = 0,
        double duration = 0)
    {
        var existing = FindAudioFile(fileHash);
        if (existing != null)
        {
            existing.WavePeaks = peaks;
            existing.WaveCores = cores;
            existing.WaveTransients = transients;
            existing.WaveKickOnsets = kickOnsets;
            existing.WaveBins = bins > 0 ? bins : peaks.Length;
            existing.WaveDuration = duration;
            existing.LastAccessed = DateTime.UtcNow;
            _mmfSync.AddOrUpdateAudioFile(existing);
        }
    }

    public MemoryMappedFileSync.AudioFileIndex? GetAudioFileWithWaveform(string fileHash) =>
        FindAudioFile(fileHash);

    public void UpdateAudioFileStems(string fileHash, string[] stemsPaths)
    {
        var existing = FindAudioFile(fileHash);
        if (existing != null)
        {
            existing.StemsPaths = stemsPaths;
            existing.LastAccessed = DateTime.UtcNow;
            _mmfSync.AddOrUpdateAudioFile(existing);
        }
    }

    public void MarkAudioFileAccessed(string fileHash)
    {
        var existing = FindAudioFile(fileHash);
        if (existing != null)
        {
            existing.LastAccessed = DateTime.UtcNow;
            _mmfSync.AddOrUpdateAudioFile(existing);
        }
    }

    private static async Task<string> ComputeFileHashAsync(string filePath)
    {
        using var sha256 = SHA256.Create();
        await using var stream = File.OpenRead(filePath);
        var hashBytes = await sha256.ComputeHashAsync(stream);
        return Convert.ToHexString(hashBytes).ToLowerInvariant();
    }

    // API Pública - Comandos
    public void SendCommand(MemoryMappedFileSync.SyncCommand command) => _mmfSync.SendCommand(command);
    public void SendPlayCommand(string deckId) => _mmfSync.SendPlayCommand(deckId);
    public void SendPauseCommand(string deckId) => _mmfSync.SendPauseCommand(deckId);
    public void SendSeekCommand(string deckId, double position) => _mmfSync.SendSeekCommand(deckId, position);
    public void SendLoadTrackCommand(string deckId, string trackPath) => _mmfSync.SendLoadTrackCommand(deckId, trackPath);

    public void SendEffectCommand(
        string deckId,
        string effectId,
        bool enable,
        Dictionary<string, object>? parameters = null) =>
        _mmfSync.SendEffectCommand(deckId, effectId, enable, parameters);

    public void SendSyncRequest() => _mmfSync.SendSyncRequest();

    // Event Handlers
    private void OnSettingsChanged(MemoryMappedFileSync.SyncSettings settings) => SettingsChanged?.Invoke(settings);
    private void OnDecksStateChanged(List<MemoryMappedFileSync.DeckState> decks) => DecksStateChanged?.Invoke(decks);
    private void OnAudioIndexChanged(List<MemoryMappedFileSync.AudioFileIndex> index) => AudioIndexChanged?.Invoke(index);
    private void OnCommandReceived(MemoryMappedFileSync.SyncCommand command) => CommandReceived?.Invoke(command);
    private void OnInstanceCountChanged(int count) => InstanceCountChanged?.Invoke(count);
    private void OnErrorOccurred(string error) => ErrorOccurred?.Invoke(error);

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _mmfSync.SettingsChanged -= OnSettingsChanged;
        _mmfSync.DecksStateChanged -= OnDecksStateChanged;
        _mmfSync.AudioIndexChanged -= OnAudioIndexChanged;
        _mmfSync.CommandReceived -= OnCommandReceived;
        _mmfSync.InstanceCountChanged -= OnInstanceCountChanged;
        _mmfSync.ErrorOccurred -= OnErrorOccurred;
        _mmfSync.Dispose();
    }
}
