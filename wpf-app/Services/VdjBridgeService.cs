using System.Net.Http;
using NAudio.Midi;

namespace FXStudioWpf.Services;

public sealed class VdjBridgeService : IDisposable
{
    private readonly HttpClient _http = new() { Timeout = TimeSpan.FromMilliseconds(900) };
    private MidiIn? _midiIn;
    private MidiOut? _midiOut;

    public string Endpoint { get; set; } = "http://127.0.0.1:8088";
    public bool IsVdjConnected { get; private set; }
    public event Action<string>? MidiLog;
    public event Action<int, int, int>? MidiNoteReceived;

    public async Task<(bool Ok, string Message)> PingVirtualDjAsync()
    {
        try
        {
            var url = $"{Endpoint.TrimEnd('/')}/query?script=get_bpm";
            using var resp = await _http.GetAsync(url);
            IsVdjConnected = resp.IsSuccessStatusCode;
            var body = (await resp.Content.ReadAsStringAsync()).Trim();
            return IsVdjConnected
                ? (true, $"VirtualDJ conectado en {Endpoint} (BPM: {(string.IsNullOrEmpty(body) ? "OK" : body)})")
                : (false, $"VirtualDJ respondió HTTP {(int)resp.StatusCode} en {Endpoint}");
        }
        catch (Exception ex)
        {
            IsVdjConnected = false;
            return (false, $"VirtualDJ no detectado en {Endpoint} ({ex.GetType().Name})");
        }
    }

    public async void SendVdjCommand(string script)
    {
        if (!IsVdjConnected || string.IsNullOrWhiteSpace(script)) return;
        try
        {
            var encoded = Uri.EscapeDataString(script);
            _ = await _http.GetAsync($"{Endpoint.TrimEnd('/')}/execute?script={encoded}");
        }
        catch
        {
            // Non-blocking in live DJ workflow
        }
    }

    public void SendDeckPlay(int deckId, bool play)
    {
        if (deckId is < 1 or > 4) return;
        SendVdjCommand($"deck {deckId} {(play ? "play" : "pause")}");
    }

    public void SendDeckFx(int deckId, string fxName, bool active)
    {
        if (deckId is < 1 or > 4) return;
        SendVdjCommand($"deck {deckId} effect_active '{fxName}' {(active ? "on" : "off")}");
    }

    public void SendDeckStemMute(int deckId, string stem, bool muted)
    {
        if (deckId is < 1 or > 4) return;
        var vdjStem = stem switch
        {
            "VOZ" => "vocal",
            "INST" => "instru",
            "BASS" => "bass",
            "KICK" => "kick",
            "HAT" => "hihat",
            _ => stem.ToLowerInvariant()
        };
        SendVdjCommand($"deck {deckId} stem '{vdjStem}' {(muted ? "0%" : "100%")}");
    }

    public static List<string> GetMidiInDevices()
    {
        var list = new List<string>();
        try
        {
            for (int i = 0; i < MidiIn.NumberOfDevices; i++)
                list.Add($"{i}: {MidiIn.DeviceInfo(i).ProductName}");
        }
        catch { }
        return list;
    }

    public static List<string> GetMidiOutDevices()
    {
        var list = new List<string>();
        try
        {
            for (int i = 0; i < MidiOut.NumberOfDevices; i++)
                list.Add($"{i}: {MidiOut.DeviceInfo(i).ProductName}");
        }
        catch { }
        return list;
    }

    public bool OpenMidiIn(int deviceIndex, out string status)
    {
        CloseMidiIn();
        try
        {
            _midiIn = new MidiIn(deviceIndex);
            _midiIn.MessageReceived += (_, e) =>
            {
                if (e.MidiEvent is NoteOnEvent noteOn && noteOn.Velocity > 0)
                {
                    MidiNoteReceived?.Invoke(noteOn.Channel, noteOn.NoteNumber, noteOn.Velocity);
                    MidiLog?.Invoke($"IN CH{noteOn.Channel} NoteOn {noteOn.NoteName} ({noteOn.NoteNumber}) vel={noteOn.Velocity}");
                }
                else if (e.MidiEvent is ControlChangeEvent cc)
                {
                    MidiLog?.Invoke($"IN CH{cc.Channel} CC{(int)cc.Controller}={cc.ControllerValue}");
                }
            };
            _midiIn.Start();
            status = $"Entrada MIDI abierta: {MidiIn.DeviceInfo(deviceIndex).ProductName}";
            MidiLog?.Invoke(status);
            return true;
        }
        catch (Exception ex)
        {
            status = $"Error al abrir entrada MIDI: {ex.Message}";
            return false;
        }
    }

    public bool OpenMidiOut(int deviceIndex, out string status)
    {
        CloseMidiOut();
        try
        {
            _midiOut = new MidiOut(deviceIndex);
            status = $"Salida MIDI abierta: {MidiOut.DeviceInfo(deviceIndex).ProductName}";
            MidiLog?.Invoke(status);
            return true;
        }
        catch (Exception ex)
        {
            status = $"Error al abrir salida MIDI: {ex.Message}";
            return false;
        }
    }

    public void SendMidiNote(int channel, int noteNumber, int velocity = 110)
    {
        if (_midiOut == null) return;
        try
        {
            int ch = Math.Clamp(channel, 1, 16);
            int note = Math.Clamp(noteNumber, 0, 127);
            int vel = Math.Clamp(velocity, 0, 127);
            _midiOut.Send(MidiMessage.StartNote(note, vel, ch).RawData);
            MidiLog?.Invoke($"OUT CH{ch} Note {note} vel={vel}");
        }
        catch { }
    }

    public void CloseMidiIn()
    {
        if (_midiIn == null) return;
        try { _midiIn.Stop(); } catch { }
        _midiIn.Dispose();
        _midiIn = null;
    }

    public void CloseMidiOut()
    {
        _midiOut?.Dispose();
        _midiOut = null;
    }

    public void Dispose()
    {
        CloseMidiIn();
        CloseMidiOut();
        _http.Dispose();
    }
}
