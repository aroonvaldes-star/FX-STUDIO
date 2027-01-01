using System;
using System.Collections.Generic;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;

namespace FXStudioWPF.Sync;

/// <summary>
/// Sincronización multi-instancia de FX Studio basada en MemoryMappedFile con
/// validación estricta de capacidad por región, checksums en lectura/escritura,
/// recuperación ante AbandonedMutexException y conteo real de instancias.
/// </summary>
public sealed class MemoryMappedFileSync : IDisposable
{
    private const string MmfNamePrefix = "FXStudio_";
    private const string MutexNamePrefix = "FXStudio_Mutex_";
    private const string EventNamePrefix = "FXStudio_Event_";

    private const int MetadataVersion = 2;
    private static readonly TimeSpan MutexTimeout = TimeSpan.FromSeconds(2);

    private const long MetadataRegionSize = 8 * 1024;
    private const long SettingsRegionSize = 64 * 1024;
    private const long DecksRegionSize = 256 * 1024;
    private const long AudioIndexRegionSize = 512 * 1024;
    private const long CommandRegionSize = 32 * 1024;

    private const long TotalSize =
        MetadataRegionSize +
        SettingsRegionSize +
        DecksRegionSize +
        AudioIndexRegionSize +
        CommandRegionSize;

    private const long OffsetMetadata = 0;
    private const long OffsetSettings = OffsetMetadata + MetadataRegionSize;
    private const long OffsetDecks = OffsetSettings + SettingsRegionSize;
    private const long OffsetAudioIndex = OffsetDecks + DecksRegionSize;
    private const long OffsetCommands = OffsetAudioIndex + AudioIndexRegionSize;

    private static readonly int RegionHeaderSize = Marshal.SizeOf<RegionHeader>();

    [StructLayout(LayoutKind.Sequential, Pack = 1)]
    private struct MetadataHeader
    {
        public int Version;
        public int InstanceCount;
        public long LastWriteTicks;
        public Guid WriterInstanceId;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 1)]
    private struct RegionHeader
    {
        public int DataLength;
        public int Capacity;
        public long LastModifiedTicks;
        public uint SequenceNumber;
        public uint Checksum;
    }

    // ── Tipos públicos ──
    public class SyncSettings
    {
        public string Accent { get; set; } = "cyber";
        public double MasterVol { get; set; } = 0.85;
        public int VisibleDecks { get; set; } = 6;
        public int FxRows { get; set; } = 4;
        public bool ShowWaveforms { get; set; } = true;
        public Dictionary<string, object> Custom { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    }

    public class DeckState
    {
        public string DeckId { get; set; } = "";
        public string Title { get; set; } = "";
        public string CurrentTrackPath { get; set; } = "";
        public double Duration { get; set; }
        public double Position { get; set; }
        public double Volume { get; set; } = 0.8;
        public bool IsPlaying { get; set; }
        public bool IsPaused { get; set; }
        public int Bpm { get; set; }
        public int BaseBpm { get; set; }
        public double PlaybackRate { get; set; } = 1.0;
        public double BeatOffset { get; set; }
        public bool LoopOn { get; set; }
        public double LoopStart { get; set; }
        public double LoopLen { get; set; }
        public string FileHash { get; set; } = "";
        public List<ActiveEffect> ActiveEffects { get; set; } = new();
    }

    public class ActiveEffect
    {
        public string EffectId { get; set; } = "";
        public string Name { get; set; } = "";
        public Dictionary<string, object> Parameters { get; set; } = new();
        public bool Enabled { get; set; }
    }

    public class AudioFileIndex
    {
        public string FileHash { get; set; } = "";
        public string OriginalPath { get; set; } = "";
        public string CachedPath { get; set; } = "";
        public long FileSize { get; set; }
        public DateTime CachedAt { get; set; }
        public DateTime LastAccessed { get; set; }
        public string[] StemsPaths { get; set; } = Array.Empty<string>();
        public float[]? WavePeaks { get; set; }
        public float[]? WaveCores { get; set; }
        public float[]? WaveTransients { get; set; }
        public float[]? WaveKickOnsets { get; set; }
        public int WaveBins { get; set; }
        public double WaveDuration { get; set; }
    }

    public class SyncCommand
    {
        public string Type { get; set; } = "";
        public string TargetDeckId { get; set; } = "";
        public Dictionary<string, object> Payload { get; set; } = new();
        public Guid SourceInstanceId { get; set; }
        public long TimestampTicks { get; set; }
        public bool Processed { get; set; }
    }

    // ── Estado interno ──
    private readonly Guid _instanceId = Guid.NewGuid();
    private readonly MemoryMappedFile _mmf;
    private readonly Mutex _mutex;
    private readonly EventWaitHandle _changeEvent;
    private readonly MemoryMappedViewAccessor _accessor;
    private readonly Timer _pollTimer;
    private readonly JsonSerializerOptions _jsonOptions;
    private volatile bool _disposed;
    private int _isPolling;
    private bool _isFirstInstance;
    private int _cachedInstanceCount = 1;
    private uint _lastSettingsSeq;
    private uint _lastDecksSeq;
    private uint _lastAudioSeq;
    private uint _lastCommandSeq;

    public event Action<SyncSettings>? SettingsChanged;
    public event Action<List<DeckState>>? DecksStateChanged;
    public event Action<List<AudioFileIndex>>? AudioIndexChanged;
    public event Action<SyncCommand>? CommandReceived;
    public event Action<int>? InstanceCountChanged;
    public event Action<string>? ErrorOccurred;

    public bool IsFirstInstance => _isFirstInstance;
    public int InstanceCount => _cachedInstanceCount;
    public Guid InstanceId => _instanceId;

    public MemoryMappedFileSync(string instanceName = "FXStudio_6Decks")
    {
        _jsonOptions = new JsonSerializerOptions
        {
            PropertyNameCaseInsensitive = true,
            WriteIndented = false,
            DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
        };

        _mmf = MemoryMappedFile.CreateOrOpen(
            MmfNamePrefix + instanceName,
            TotalSize,
            MemoryMappedFileAccess.ReadWrite);

        _mutex = new Mutex(false, MutexNamePrefix + instanceName);
        _changeEvent = new EventWaitHandle(false, EventResetMode.AutoReset, EventNamePrefix + instanceName);
        _accessor = _mmf.CreateViewAccessor(0, TotalSize);

        RegisterInstance();

        _pollTimer = new Timer(PollChanges, null, TimeSpan.FromMilliseconds(150), TimeSpan.FromMilliseconds(150));
    }

    private bool TryAcquireMutex(out bool acquired)
    {
        acquired = false;
        if (_disposed) return false;
        try
        {
            acquired = _mutex.WaitOne(MutexTimeout);
            return acquired;
        }
        catch (AbandonedMutexException)
        {
            // Una instancia anterior terminó inesperadamente; ahora poseemos el mutex de forma segura.
            acquired = true;
            return true;
        }
        catch (ObjectDisposedException)
        {
            return false;
        }
    }

    private void ReleaseMutexSafe(bool acquired)
    {
        if (!acquired) return;
        try
        {
            _mutex.ReleaseMutex();
        }
        catch (ObjectDisposedException)
        {
        }
        catch (ApplicationException)
        {
        }
    }

    private void RegisterInstance()
    {
        if (!TryAcquireMutex(out var acquired)) return;
        int count;
        try
        {
            _accessor.Read(OffsetMetadata, out MetadataHeader meta);
            if (meta.Version != MetadataVersion || meta.InstanceCount < 0)
            {
                meta = new MetadataHeader
                {
                    Version = MetadataVersion,
                    InstanceCount = 1,
                    LastWriteTicks = DateTime.UtcNow.Ticks,
                    WriterInstanceId = _instanceId
                };
                _isFirstInstance = true;
            }
            else
            {
                _isFirstInstance = meta.InstanceCount == 0;
                meta.InstanceCount++;
                meta.LastWriteTicks = DateTime.UtcNow.Ticks;
                meta.WriterInstanceId = _instanceId;
            }

            _accessor.Write(OffsetMetadata, ref meta);
            count = meta.InstanceCount;
            _cachedInstanceCount = count;
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }

        InstanceCountChanged?.Invoke(count);
    }

    private void UnregisterInstance()
    {
        if (!TryAcquireMutex(out var acquired)) return;
        int count = 0;
        try
        {
            _accessor.Read(OffsetMetadata, out MetadataHeader meta);
            if (meta.Version == MetadataVersion)
            {
                meta.InstanceCount = Math.Max(0, meta.InstanceCount - 1);
                meta.LastWriteTicks = DateTime.UtcNow.Ticks;
                meta.WriterInstanceId = _instanceId;
                _accessor.Write(OffsetMetadata, ref meta);
                count = meta.InstanceCount;
            }
            _cachedInstanceCount = count;
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }

        InstanceCountChanged?.Invoke(count);
    }

    private RegionHeader ReadRegionHeader(long offset)
    {
        _accessor.Read(offset, out RegionHeader header);
        return header;
    }

    private void WriteRegionHeader(long offset, ref RegionHeader header)
    {
        _accessor.Write(offset, ref header);
    }

    private byte[] ReadRegionDataUnlocked(long offset, long regionSize, RegionHeader header)
    {
        var maxPayload = checked((int)(regionSize - RegionHeaderSize));
        if (header.DataLength <= 0) return Array.Empty<byte>();
        if (header.DataLength > maxPayload)
        {
            throw new InvalidDataException(
                $"Región MMF en offset {offset} excede capacidad ({header.DataLength} > {maxPayload} bytes).");
        }

        var data = new byte[header.DataLength];
        _accessor.ReadArray(offset + RegionHeaderSize, data, 0, header.DataLength);

        var expectedChecksum = CalculateChecksum(data);
        if (header.Checksum != 0 && header.Checksum != expectedChecksum)
        {
            throw new InvalidDataException(
                $"Checksum inválido en región MMF (offset {offset}): esperado {header.Checksum}, calculado {expectedChecksum}.");
        }

        return data;
    }

    private void WriteRegionDataUnlocked(long offset, long regionSize, ref RegionHeader header, byte[] data)
    {
        var maxPayload = checked((int)(regionSize - RegionHeaderSize));
        if (data.Length > maxPayload)
        {
            throw new InvalidOperationException(
                $"Payload MMF demasiado grande para región en offset {offset} ({data.Length} > {maxPayload} bytes).");
        }

        header.DataLength = data.Length;
        header.Capacity = maxPayload;
        header.LastModifiedTicks = DateTime.UtcNow.Ticks;
        header.SequenceNumber++;
        header.Checksum = CalculateChecksum(data);

        if (data.Length > 0)
        {
            _accessor.WriteArray(offset + RegionHeaderSize, data, 0, data.Length);
        }

        WriteRegionHeader(offset, ref header);
    }

    private static uint CalculateChecksum(byte[] data)
    {
        unchecked
        {
            uint hash = 2166136261u;
            foreach (var b in data)
            {
                hash ^= b;
                hash *= 16777619u;
            }
            return hash == 0 ? 1u : hash;
        }
    }

    // ── Settings ──
    private SyncSettings ReadSettingsUnlocked()
    {
        var regionHeader = ReadRegionHeader(OffsetSettings);
        if (regionHeader.DataLength <= 0) return new SyncSettings();
        var data = ReadRegionDataUnlocked(OffsetSettings, SettingsRegionSize, regionHeader);
        if (data.Length == 0) return new SyncSettings();
        var json = Encoding.UTF8.GetString(data);
        return JsonSerializer.Deserialize<SyncSettings>(json, _jsonOptions) ?? new SyncSettings();
    }

    public SyncSettings GetSettings()
    {
        if (!TryAcquireMutex(out var acquired)) return new SyncSettings();
        try
        {
            return ReadSettingsUnlocked();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"GetSettings: {ex.Message}");
            return new SyncSettings();
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    public void UpdateSettings(Action<SyncSettings> modifyAction)
    {
        if (!TryAcquireMutex(out var acquired)) return;
        try
        {
            var current = ReadSettingsUnlocked();
            modifyAction(current);
            var data = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(current, _jsonOptions));
            var regionHeader = ReadRegionHeader(OffsetSettings);
            WriteRegionDataUnlocked(OffsetSettings, SettingsRegionSize, ref regionHeader, data);
            _lastSettingsSeq = regionHeader.SequenceNumber;
            _changeEvent.Set();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"UpdateSettings: {ex.Message}");
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    // ── Decks ──
    private List<DeckState> ReadDecksUnlocked()
    {
        var regionHeader = ReadRegionHeader(OffsetDecks);
        if (regionHeader.DataLength <= 0) return new List<DeckState>();
        var data = ReadRegionDataUnlocked(OffsetDecks, DecksRegionSize, regionHeader);
        if (data.Length == 0) return new List<DeckState>();
        var json = Encoding.UTF8.GetString(data);
        return JsonSerializer.Deserialize<List<DeckState>>(json, _jsonOptions) ?? new List<DeckState>();
    }

    public List<DeckState> GetAllDecksState()
    {
        if (!TryAcquireMutex(out var acquired)) return new List<DeckState>();
        try
        {
            return ReadDecksUnlocked();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"GetAllDecksState: {ex.Message}");
            return new List<DeckState>();
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    public DeckState GetDeckState(string deckId)
    {
        var decks = GetAllDecksState();
        return decks.Find(d => d.DeckId == deckId) ?? new DeckState { DeckId = deckId };
    }

    public void UpdateDeckState(DeckState deckState)
    {
        if (!TryAcquireMutex(out var acquired)) return;
        try
        {
            var decks = ReadDecksUnlocked();
            var idx = decks.FindIndex(d => d.DeckId == deckState.DeckId);
            if (idx >= 0) decks[idx] = deckState;
            else decks.Add(deckState);

            var data = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(decks, _jsonOptions));
            var regionHeader = ReadRegionHeader(OffsetDecks);
            WriteRegionDataUnlocked(OffsetDecks, DecksRegionSize, ref regionHeader, data);
            _lastDecksSeq = regionHeader.SequenceNumber;
            _changeEvent.Set();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"UpdateDeckState: {ex.Message}");
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    public void UpdateMultipleDecks(IEnumerable<DeckState> deckStates)
    {
        if (!TryAcquireMutex(out var acquired)) return;
        try
        {
            var decks = ReadDecksUnlocked();
            foreach (var ds in deckStates)
            {
                var idx = decks.FindIndex(d => d.DeckId == ds.DeckId);
                if (idx >= 0) decks[idx] = ds;
                else decks.Add(ds);
            }

            var data = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(decks, _jsonOptions));
            var regionHeader = ReadRegionHeader(OffsetDecks);
            WriteRegionDataUnlocked(OffsetDecks, DecksRegionSize, ref regionHeader, data);
            _lastDecksSeq = regionHeader.SequenceNumber;
            _changeEvent.Set();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"UpdateMultipleDecks: {ex.Message}");
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    // ── Audio Index ──
    private List<AudioFileIndex> ReadAudioIndexUnlocked()
    {
        var regionHeader = ReadRegionHeader(OffsetAudioIndex);
        if (regionHeader.DataLength <= 0) return new List<AudioFileIndex>();
        var data = ReadRegionDataUnlocked(OffsetAudioIndex, AudioIndexRegionSize, regionHeader);
        if (data.Length == 0) return new List<AudioFileIndex>();
        var json = Encoding.UTF8.GetString(data);
        return JsonSerializer.Deserialize<List<AudioFileIndex>>(json, _jsonOptions) ?? new List<AudioFileIndex>();
    }

    public List<AudioFileIndex> GetAudioIndex()
    {
        if (!TryAcquireMutex(out var acquired)) return new List<AudioFileIndex>();
        try
        {
            return ReadAudioIndexUnlocked();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"GetAudioIndex: {ex.Message}");
            return new List<AudioFileIndex>();
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    public AudioFileIndex? FindAudioFile(string fileHash)
    {
        return GetAudioIndex().Find(a => a.FileHash == fileHash);
    }

    public void AddOrUpdateAudioFile(AudioFileIndex index)
    {
        if (!TryAcquireMutex(out var acquired)) return;
        try
        {
            var list = ReadAudioIndexUnlocked();
            var idx = list.FindIndex(a => a.FileHash == index.FileHash);
            if (idx >= 0) list[idx] = index;
            else list.Add(index);

            // Evicción LRU si el índice excede la capacidad de la región MMF
            var maxPayload = checked((int)(AudioIndexRegionSize - RegionHeaderSize));
            var data = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(list, _jsonOptions));
            while (data.Length > maxPayload && list.Count > 1)
            {
                list.Sort((a, b) => a.LastAccessed.CompareTo(b.LastAccessed));
                list.RemoveAt(0);
                data = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(list, _jsonOptions));
            }

            var regionHeader = ReadRegionHeader(OffsetAudioIndex);
            WriteRegionDataUnlocked(OffsetAudioIndex, AudioIndexRegionSize, ref regionHeader, data);
            _lastAudioSeq = regionHeader.SequenceNumber;
            _changeEvent.Set();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"AddOrUpdateAudioFile: {ex.Message}");
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    // ── Comandos ──
    public void SendCommand(SyncCommand command)
    {
        command.SourceInstanceId = _instanceId;
        command.TimestampTicks = DateTime.UtcNow.Ticks;
        command.Processed = false;

        if (!TryAcquireMutex(out var acquired)) return;
        try
        {
            var regionHeader = ReadRegionHeader(OffsetCommands);
            var data = regionHeader.DataLength > 0
                ? ReadRegionDataUnlocked(OffsetCommands, CommandRegionSize, regionHeader)
                : Array.Empty<byte>();
            var queue = data.Length > 0
                ? JsonSerializer.Deserialize<List<SyncCommand>>(Encoding.UTF8.GetString(data), _jsonOptions) ?? new List<SyncCommand>()
                : new List<SyncCommand>();

            queue.Add(command);
            // Mantener cola compacta dentro de 32 KB eliminando los más antiguos ya procesados o excedentes
            const int maxCommands = 128;
            if (queue.Count > maxCommands)
            {
                queue.RemoveRange(0, queue.Count - maxCommands);
            }

            var newData = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(queue, _jsonOptions));
            var maxPayload = checked((int)(CommandRegionSize - RegionHeaderSize));
            while (newData.Length > maxPayload && queue.Count > 1)
            {
                queue.RemoveAt(0);
                newData = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(queue, _jsonOptions));
            }

            WriteRegionDataUnlocked(OffsetCommands, CommandRegionSize, ref regionHeader, newData);
            _lastCommandSeq = regionHeader.SequenceNumber;
            _changeEvent.Set();
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"SendCommand: {ex.Message}");
        }
        finally
        {
            ReleaseMutexSafe(acquired);
        }
    }

    public void SendPlayCommand(string deckId) => SendCommand(new SyncCommand { Type = "play", TargetDeckId = deckId });
    public void SendPauseCommand(string deckId) => SendCommand(new SyncCommand { Type = "pause", TargetDeckId = deckId });

    public void SendSeekCommand(string deckId, double position) => SendCommand(new SyncCommand
    {
        Type = "seek",
        TargetDeckId = deckId,
        Payload = { ["position"] = position }
    });

    public void SendLoadTrackCommand(string deckId, string trackPath) => SendCommand(new SyncCommand
    {
        Type = "load",
        TargetDeckId = deckId,
        Payload = { ["trackPath"] = trackPath }
    });

    public void SendEffectCommand(string deckId, string effectId, bool enable, Dictionary<string, object>? parameters = null) => SendCommand(new SyncCommand
    {
        Type = enable ? "effect_on" : "effect_off",
        TargetDeckId = deckId,
        Payload =
        {
            ["effectId"] = effectId,
            ["parameters"] = parameters ?? new Dictionary<string, object>()
        }
    });

    public void SendSyncRequest() => SendCommand(new SyncCommand { Type = "sync_request" });

    // ── Polling protegido contra solapamiento y lecturas desgarradas ──
    private void PollChanges(object? state)
    {
        if (_disposed) return;
        if (Interlocked.Exchange(ref _isPolling, 1) == 1) return;

        SyncSettings? updatedSettings = null;
        List<DeckState>? updatedDecks = null;
        List<AudioFileIndex>? updatedAudio = null;
        List<SyncCommand>? incomingCommands = null;
        int? updatedInstanceCount = null;

        try
        {
            if (!TryAcquireMutex(out var acquired)) return;
            try
            {
                _accessor.Read(OffsetMetadata, out MetadataHeader meta);
                if (meta.Version == MetadataVersion && meta.InstanceCount != _cachedInstanceCount)
                {
                    _cachedInstanceCount = meta.InstanceCount;
                    updatedInstanceCount = meta.InstanceCount;
                }

                var settingsHeader = ReadRegionHeader(OffsetSettings);
                if (settingsHeader.SequenceNumber != _lastSettingsSeq && settingsHeader.DataLength > 0)
                {
                    _lastSettingsSeq = settingsHeader.SequenceNumber;
                    updatedSettings = ReadSettingsUnlocked();
                }

                var decksHeader = ReadRegionHeader(OffsetDecks);
                if (decksHeader.SequenceNumber != _lastDecksSeq && decksHeader.DataLength > 0)
                {
                    _lastDecksSeq = decksHeader.SequenceNumber;
                    updatedDecks = ReadDecksUnlocked();
                }

                var audioHeader = ReadRegionHeader(OffsetAudioIndex);
                if (audioHeader.SequenceNumber != _lastAudioSeq && audioHeader.DataLength > 0)
                {
                    _lastAudioSeq = audioHeader.SequenceNumber;
                    updatedAudio = ReadAudioIndexUnlocked();
                }

                incomingCommands = ReadAndMarkPendingCommandsUnlocked();
            }
            finally
            {
                ReleaseMutexSafe(acquired);
            }

            if (updatedInstanceCount.HasValue) InstanceCountChanged?.Invoke(updatedInstanceCount.Value);
            if (updatedSettings != null) SettingsChanged?.Invoke(updatedSettings);
            if (updatedDecks != null) DecksStateChanged?.Invoke(updatedDecks);
            if (updatedAudio != null) AudioIndexChanged?.Invoke(updatedAudio);
            if (incomingCommands != null)
            {
                foreach (var cmd in incomingCommands)
                {
                    CommandReceived?.Invoke(cmd);
                }
            }
        }
        catch (Exception ex)
        {
            ErrorOccurred?.Invoke($"PollChanges: {ex.Message}");
        }
        finally
        {
            Interlocked.Exchange(ref _isPolling, 0);
        }
    }

    private List<SyncCommand>? ReadAndMarkPendingCommandsUnlocked()
    {
        var regionHeader = ReadRegionHeader(OffsetCommands);
        if (regionHeader.SequenceNumber == _lastCommandSeq) return null;

        if (regionHeader.DataLength <= 0)
        {
            _lastCommandSeq = regionHeader.SequenceNumber;
            return null;
        }

        var data = ReadRegionDataUnlocked(OffsetCommands, CommandRegionSize, regionHeader);
        if (data.Length == 0)
        {
            _lastCommandSeq = regionHeader.SequenceNumber;
            return null;
        }

        var queue = JsonSerializer.Deserialize<List<SyncCommand>>(Encoding.UTF8.GetString(data), _jsonOptions);
        if (queue == null)
        {
            _lastCommandSeq = regionHeader.SequenceNumber;
            return null;
        }

        var toDispatch = new List<SyncCommand>();
        var modified = false;
        foreach (var cmd in queue)
        {
            if (!cmd.Processed && cmd.SourceInstanceId != _instanceId)
            {
                cmd.Processed = true;
                toDispatch.Add(cmd);
                modified = true;
            }
        }

        if (modified)
        {
            var newData = Encoding.UTF8.GetBytes(JsonSerializer.Serialize(queue, _jsonOptions));
            WriteRegionDataUnlocked(OffsetCommands, CommandRegionSize, ref regionHeader, newData);
        }

        _lastCommandSeq = regionHeader.SequenceNumber;
        return toDispatch.Count > 0 ? toDispatch : null;
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _pollTimer.Dispose();
        UnregisterInstance();
        _changeEvent.Dispose();
        _mutex.Dispose();
        _accessor.Dispose();
        _mmf.Dispose();
    }
}
