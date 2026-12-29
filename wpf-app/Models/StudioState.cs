using System.Windows.Media;

namespace FXStudioWpf.Models;

public enum FxSelectMode
{
    Multi,
    OnePerCol,
    Single,
    Hold
}

public sealed class FxSlotModel
{
    public string Name { get; set; } = string.Empty;
    public string[] ParamNames { get; set; } = Array.Empty<string>();
    public int[] ParamValues { get; set; } = Array.Empty<int>();
    public bool IsActive { get; set; }
}

public sealed class StemState
{
    public bool Voz { get; set; }
    public bool Inst { get; set; }
    public bool Bass { get; set; }
    public bool Kick { get; set; }
    public bool Hat { get; set; }

    public bool AnyActive => Voz || Inst || Bass || Kick || Hat;

    public bool Get(string key) => key switch
    {
        "VOZ" => Voz,
        "INST" => Inst,
        "BASS" => Bass,
        "KICK" => Kick,
        "HAT" => Hat,
        _ => false
    };

    public void Set(string key, bool value)
    {
        switch (key)
        {
            case "VOZ": Voz = value; break;
            case "INST": Inst = value; break;
            case "BASS": Bass = value; break;
            case "KICK": Kick = value; break;
            case "HAT": Hat = value; break;
        }
    }

    public void ClearAll()
    {
        Voz = Inst = Bass = Kick = Hat = false;
    }
}

public sealed class DeckModel
{
    public int Id { get; set; }
    public string Letter { get; set; } = "A";
    public string Name { get; set; } = "DECK A";
    public string AccentHex { get; set; } = "#38BDF8";
    public double Bpm { get; set; } = 124.0;
    public string SongTitle { get; set; } = string.Empty;
    public bool IsPlaying { get; set; }
    public bool LoopStripOpen { get; set; }
    public int LoopSize { get; set; } = 4;
    public bool LoopActive { get; set; }

    public int EqLow { get; set; } = 50;
    public int EqMid { get; set; } = 50;
    public int EqHigh { get; set; } = 50;
    public int FxVolume { get; set; } = 75;

    public StemState FxStems { get; } = new();
    public StemState MuteStems { get; } = new();

    /// <summary>4 columns x 4 rows = 16 FX slots per deck.</summary>
    public FxSlotModel[][] FxMatrix { get; set; } = Array.Empty<FxSlotModel[]>();

    public bool AnyFxActive => FxMatrix.Any(col => col.Any(s => s.IsActive));

    public Color AccentColor => (Color)ColorConverter.ConvertFromString(AccentHex);

    public SolidColorBrush AccentBrush => new(AccentColor);

    public SolidColorBrush HeaderTintBrush
    {
        get
        {
            var c = AccentColor;
            return new SolidColorBrush(Color.FromArgb(42, c.R, c.G, c.B));
        }
    }
}

public sealed class InstrumentSampleInfo
{
    public string Id { get; set; } = string.Empty;
    public string Name { get; set; } = string.Empty;
    public string File { get; set; } = string.Empty;
    public int Program { get; set; }
    public int BaseMidi { get; set; } = 60;
    public string ColorHex { get; set; } = "#38BDF8";
}

public sealed class SamplePadModel
{
    public int Index { get; set; }
    public string Name { get; set; } = "Pad";
    public string KeyHint { get; set; } = "1";
    public string? FilePath { get; set; }
    public float StartRatio { get; set; } = 0f;
    public float EndRatio { get; set; } = 1f;
    public float[]? AudioSamples { get; set; }
    public int SampleRate { get; set; } = 44100;
    public int Channels { get; set; } = 1;
}

public sealed class MicPresetModel
{
    public string Id { get; set; } = string.Empty;
    public string Name { get; set; } = string.Empty;
    public string Description { get; set; } = string.Empty;
    public int Gain { get; set; } = 75;
    public int Mix { get; set; } = 80;
    public int CarrierHz { get; set; } = 135;
    public int Drive { get; set; } = 20;
    public int Echo { get; set; } = 20;
    public int Reverb { get; set; } = 20;
    public float BandpassHz { get; set; } = 0f;
    public float BandpassQ { get; set; } = 1f;
    public bool RingMod { get; set; }
}

public sealed class StudioState
{
    public static readonly string[] StemKeys = { "VOZ", "INST", "BASS", "KICK", "HAT" };
    public static readonly int[] LoopSizes = { 1, 2, 4, 8, 16, 32, 64 };

    public static readonly Dictionary<string, string> AccentThemes = new()
    {
        ["Cyber"] = "#38BDF8",
        ["Neon"] = "#EC4899",
        ["Amber"] = "#F59E0B",
        ["Emerald"] = "#10B981",
        ["Crimson"] = "#EF4444",
        ["Violet"] = "#A855F7"
    };

    public static readonly (string Name, string[] Params)[][] FxCatalog =
    {
        new[]
        {
            ("Low Cut Echo", new[] { "Strength", "Length", "Feedback" }),
            ("Ducking Echo", new[] { "Feedback", "Length", "Color" }),
            ("Reverb", new[] { "Strength", "Decay", "Room Size" }),
            ("Delay", new[] { "Strength", "Length", "Swing" })
        },
        new[]
        {
            ("Flanger", new[] { "Strength", "Speed", "Feedback" }),
            ("Enigma Jet", new[] { "Strength", "Speed" }),
            ("Mobius", new[] { "Strength", "Length", "Echo" }),
            ("Phaser", new[] { "Strength", "Speed", "Feedback" })
        },
        new[]
        {
            ("LFO Filter", new[] { "Strength", "Length", "Resonance" }),
            ("Noise", new[] { "Position", "Wet/Dry" }),
            ("Wahwah", new[] { "Strength", "Speed", "Frequency" }),
            ("Pitch", new[] { "Strength", "Pitch" })
        },
        new[]
        {
            ("Loop Roll", new[] { "Strength", "Length", "Duty" }),
            ("Cut", new[] { "Strength", "Length", "Duty" }),
            ("Choppa", new[] { "Strength", "Length", "Invert" }),
            ("Backspin", new[] { "Strength", "Length" })
        }
    };

    public static readonly MicPresetModel[] MicPresets =
    {
        new() { Id = "clean",    Name = "Normal (Limpio)",     Description = "Voz broadcast clara",    Gain = 65, Mix = 15, CarrierHz = 120, Drive = 0,  Echo = 8,  Reverb = 12, BandpassHz = 0,    BandpassQ = 1.0f, RingMod = false },
        new() { Id = "daftpunk", Name = "Daft Punk (Vocoder)", Description = "Robótico armónico",      Gain = 78, Mix = 90, CarrierHz = 135, Drive = 22, Echo = 26, Reverb = 28, BandpassHz = 1450, BandpassQ = 4.5f, RingMod = true },
        new() { Id = "talkbox",  Name = "Talkbox Funk",        Description = "Tubo vocal con drive",   Gain = 75, Mix = 82, CarrierHz = 195, Drive = 48, Echo = 14, Reverb = 18, BandpassHz = 1150, BandpassQ = 6.2f, RingMod = true },
        new() { Id = "radio",    Name = "Radio / Megáfono",    Description = "Banda estrecha crunch",  Gain = 78, Mix = 95, CarrierHz = 0,   Drive = 36, Echo = 0,  Reverb = 8,  BandpassHz = 1800, BandpassQ = 2.2f, RingMod = false },
        new() { Id = "robot",    Name = "Robot Ring-Mod",      Description = "Modulación metálica",    Gain = 75, Mix = 88, CarrierHz = 95,  Drive = 16, Echo = 22, Reverb = 20, BandpassHz = 0,    BandpassQ = 1.5f, RingMod = true },
        new() { Id = "chipmunk", Name = "Agudo / Chipmunk",    Description = "Formante brillante",     Gain = 72, Mix = 85, CarrierHz = 380, Drive = 8,  Echo = 12, Reverb = 14, BandpassHz = 2600, BandpassQ = 3.0f, RingMod = true },
        new() { Id = "demon",    Name = "Demonio / Grave",     Description = "Voz oscura profunda",    Gain = 80, Mix = 90, CarrierHz = 58,  Drive = 42, Echo = 30, Reverb = 48, BandpassHz = 420,  BandpassQ = 2.8f, RingMod = true },
        new() { Id = "stadium",  Name = "Eco / Estadio",       Description = "Reverb + delay gigante", Gain = 72, Mix = 78, CarrierHz = 0,   Drive = 5,  Echo = 64, Reverb = 72, BandpassHz = 0,    BandpassQ = 0.8f, RingMod = false }
    };

    public List<DeckModel> Decks { get; } = new();
    public int VisibleDecks { get; set; } = 6;
    public FxSelectMode FxMode { get; set; } = FxSelectMode.Multi;
    public string ActiveAccentName { get; set; } = "Cyber";
    public string ActiveAccentHex => AccentThemes.TryGetValue(ActiveAccentName, out var h) ? h : "#38BDF8";
    public bool ShowMidiBox { get; set; } = true;
    public bool PostFader { get; set; } = true;
    public bool ObsOverlayMode { get; set; }
    public string VdjEndpoint { get; set; } = "http://127.0.0.1:8088";
    public bool VdjConnected { get; set; }

    public event Action? StateChanged;

    public StudioState()
    {
        Decks.Add(new DeckModel { Id = 1, Letter = "A", AccentHex = "#38BDF8", Name = "DECK A",         Bpm = 138.0, SongTitle = "Phaxe & Caroline Harrison — Angels of Destruction", IsPlaying = true,  LoopSize = 4,  FxVolume = 80, FxMatrix = CreateDefaultMatrix(true) });
        Decks.Add(new DeckModel { Id = 2, Letter = "B", AccentHex = "#F43F5E", Name = "DECK B",         Bpm = 131.2, SongTitle = "Infected Mushroom — Ani Mevushal",                 IsPlaying = false, LoopSize = 8,  FxVolume = 75, FxMatrix = CreateDefaultMatrix(false) });
        Decks.Add(new DeckModel { Id = 3, Letter = "C", AccentHex = "#10B981", Name = "DECK C",         Bpm = 138.0, SongTitle = "Protonica — Codes",                                IsPlaying = false, LoopSize = 4,  FxVolume = 75, FxMatrix = CreateDefaultMatrix(false) });
        Decks.Add(new DeckModel { Id = 4, Letter = "D", AccentHex = "#F59E0B", Name = "DECK D",         Bpm = 124.0, SongTitle = "Daft Punk — Da Funk",                              IsPlaying = false, LoopSize = 16, FxVolume = 75, FxMatrix = CreateDefaultMatrix(false) });
        Decks.Add(new DeckModel { Id = 5, Letter = "5", AccentHex = "#A855F7", Name = "DECK 5 · MIDI",  Bpm = 124.0, SongTitle = "Canal MIDI dedicado (Secuenciador / CC)",          IsPlaying = false, LoopSize = 4,  FxVolume = 85, FxMatrix = CreateDefaultMatrix(false) });
        Decks.Add(new DeckModel { Id = 6, Letter = "6", AccentHex = "#FB923C", Name = "DECK 6 · PIANO", Bpm = 124.0, SongTitle = "Canal Piano dedicado (Teclado / Melodías)",        IsPlaying = false, LoopSize = 4,  FxVolume = 85, FxMatrix = CreateDefaultMatrix(false) });
    }

    public static FxSlotModel[][] CreateDefaultMatrix(bool activateFirst)
    {
        var matrix = new FxSlotModel[FxCatalog.Length][];
        for (int c = 0; c < FxCatalog.Length; c++)
        {
            matrix[c] = new FxSlotModel[FxCatalog[c].Length];
            for (int r = 0; r < FxCatalog[c].Length; r++)
            {
                var (name, parms) = FxCatalog[c][r];
                var vals = new int[parms.Length];
                for (int k = 0; k < parms.Length; k++)
                    vals[k] = k == 0 ? 65 : 50;

                matrix[c][r] = new FxSlotModel
                {
                    Name = name,
                    ParamNames = parms,
                    ParamValues = vals,
                    IsActive = activateFirst && c == 0 && r == 0
                };
            }
        }
        return matrix;
    }

    public DeckModel? FindDeckById(int id) => Decks.FirstOrDefault(d => d.Id == id);

    public void KillAllFx()
    {
        foreach (var d in Decks)
            foreach (var col in d.FxMatrix)
                foreach (var s in col)
                    s.IsActive = false;
        NotifyChanged();
    }

    public void NotifyChanged() => StateChanged?.Invoke();
}
