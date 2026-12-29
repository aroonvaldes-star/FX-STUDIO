using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using FXStudioWpf.Controls;
using FXStudioWpf.Models;
using FXStudioWpf.Services;
using Microsoft.Win32;

namespace FXStudioWpf.Views;

public partial class PianoWindow : Window
{
    private readonly StudioState _state;
    private readonly AudioEngineService _audio;
    private readonly VdjBridgeService _bridge;
    private readonly SyncedFxSidebar _fxSidebar;
    private readonly WaveformCanvas _waveform = new();

    private string _activeInstrumentId = "marimba";
    private float[]? _customInstrumentSamples;
    private int _customInstrumentRate = 44100;
    private int _customInstrumentChannels = 1;
    private string? _customInstrumentName;

    private bool _sustain;
    private int _baseOctave = 3; // C3..C5 for PC keyboard
    private int _selectedPadIndex;

    private readonly SamplePadModel[] _pads = new SamplePadModel[8];
    private readonly Dictionary<int, Border> _pianoKeyBorders = new();

    private static readonly string[] NoteNames = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    private static readonly Key[] LowerRowKeys = { Key.Z, Key.S, Key.X, Key.D, Key.C, Key.V, Key.G, Key.B, Key.H, Key.N, Key.J, Key.M };
    private static readonly Key[] UpperRowKeys = { Key.Q, Key.D2, Key.W, Key.D3, Key.E, Key.R, Key.D5, Key.T, Key.D6, Key.Y, Key.D7, Key.U, Key.I };

    public PianoWindow(StudioState state, AudioEngineService audio, VdjBridgeService bridge)
    {
        InitializeComponent();
        _state = state;
        _audio = audio;
        _bridge = bridge;

        for (int i = 0; i < 8; i++)
        {
            _pads[i] = new SamplePadModel
            {
                Index = i,
                Name = i switch
                {
                    0 => "Kick Punch",
                    1 => "Snare Snap",
                    2 => "HiHat Crisp",
                    3 => "Clap Club",
                    4 => "Perc Tom",
                    5 => "Rim Click",
                    6 => "FX Rise",
                    _ => "Sub Drop"
                },
                KeyHint = (i + 1).ToString()
            };
        }

        _fxSidebar = new SyncedFxSidebar(_state, _bridge, 6);
        FxSidebarHost.Content = _fxSidebar;

        WaveformHost.Content = _waveform;
        _waveform.RangeChanged += (start, end) =>
        {
            var pad = _pads[_selectedPadIndex];
            pad.StartRatio = start;
            pad.EndRatio = end;
            WavePadTitle.Text = $"Editor de Onda · Pad {_selectedPadIndex + 1} ({pad.Name}) · IN {(int)(start * 100)}% → OUT {(int)(end * 100)}%";
        };

        foreach (var d in _state.Decks)
            TargetDeckCombo.Items.Add(new ComboBoxItem { Content = d.Name, Tag = d.Id });
        TargetDeckCombo.SelectedIndex = 5;

        if (_audio.Instruments.Count > 0)
            _activeInstrumentId = _audio.Instruments[0].Id;

        RenderInstruments();
        BuildPianoKeyboard();
        RenderSamplePads();
        RefreshWaveformEditor();
    }

    private void RenderInstruments()
    {
        InstrumentsGrid.Children.Clear();
        var activeBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#FB923C"));
        var darkFg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617"));
        var cardBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        var border = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));

        foreach (var inst in _audio.Instruments)
        {
            bool selected = _customInstrumentSamples == null && _activeInstrumentId == inst.Id;
            var btn = new Button
            {
                Content = inst.Name,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(4, 5, 4, 5),
                FontSize = 11,
                Margin = new Thickness(2),
                Background = selected ? activeBg : cardBg,
                Foreground = selected ? darkFg : Brushes.White,
                BorderBrush = selected ? activeBg : border
            };
            btn.Click += (_, _) =>
            {
                _customInstrumentSamples = null;
                _customInstrumentName = null;
                ClearCustomInstBtn.Visibility = Visibility.Collapsed;
                _activeInstrumentId = inst.Id;
                ActiveInstBadge.Text = inst.Name;
                _audio.PlayNote(inst.Id, inst.BaseMidi, GetVolume(), 0.7f);
                RenderInstruments();
            };
            InstrumentsGrid.Children.Add(btn);
        }

        if (_customInstrumentName != null)
            ActiveInstBadge.Text = $"WAV Real: {_customInstrumentName}";
    }

    private void BuildPianoKeyboard()
    {
        PianoCanvas.Children.Clear();
        _pianoKeyBorders.Clear();

        const double whiteW = 30;
        const double whiteH = 144;
        const double blackW = 19;
        const double blackH = 90;

        // 49 keys: MIDI 24 (C1) to MIDI 72 (C5)
        var blackKeys = new List<(int Midi, double Left)>();
        double x = 4;

        for (int midi = 24; midi <= 72; midi++)
        {
            int semi = midi % 12;
            bool isBlack = semi is 1 or 3 or 6 or 8 or 10;
            if (!isBlack)
            {
                int note = midi;
                string label = $"{NoteNames[semi]}{(midi / 12) - 1}";
                var keyBorder = new Border
                {
                    Width = whiteW - 1,
                    Height = whiteH,
                    Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC")),
                    BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155")),
                    BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(0, 0, 5, 5),
                    Cursor = Cursors.Hand,
                    Child = new TextBlock
                    {
                        Text = semi == 0 ? label : NoteNames[semi],
                        FontSize = 9,
                        FontFamily = new FontFamily("Consolas"),
                        FontWeight = semi == 0 ? FontWeights.Bold : FontWeights.Normal,
                        Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155")),
                        HorizontalAlignment = HorizontalAlignment.Center,
                        VerticalAlignment = VerticalAlignment.Bottom,
                        Margin = new Thickness(0, 0, 0, 5)
                    }
                };
                keyBorder.MouseLeftButtonDown += (_, _) => TriggerPianoKey(note, isBlack: false);
                Canvas.SetLeft(keyBorder, x);
                Canvas.SetTop(keyBorder, 4);
                PianoCanvas.Children.Add(keyBorder);
                _pianoKeyBorders[note] = keyBorder;
                x += whiteW;
            }
            else
            {
                blackKeys.Add((midi, x - blackW / 2.0));
            }
        }

        foreach (var (midi, left) in blackKeys)
        {
            int note = midi;
            var keyBorder = new Border
            {
                Width = blackW,
                Height = blackH,
                Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0F172A")),
                BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#475569")),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(0, 0, 4, 4),
                Cursor = Cursors.Hand
            };
            keyBorder.MouseLeftButtonDown += (_, e) =>
            {
                TriggerPianoKey(note, isBlack: true);
                e.Handled = true;
            };
            Canvas.SetLeft(keyBorder, left);
            Canvas.SetTop(keyBorder, 4);
            Panel.SetZIndex(keyBorder, 5);
            PianoCanvas.Children.Add(keyBorder);
            _pianoKeyBorders[note] = keyBorder;
        }

        PianoCanvas.Width = x + 8;
    }

    private void TriggerPianoKey(int midiNote, bool isBlack)
    {
        float dur = _sustain ? 2.6f : 1.1f;
        _audio.PlayNote(
            _activeInstrumentId,
            midiNote,
            GetVolume(),
            dur,
            _customInstrumentSamples,
            _customInstrumentRate,
            _customInstrumentChannels);

        int deckId = GetTargetDeckId();
        _bridge.SendMidiNote(deckId == 6 ? 6 : deckId, midiNote, (int)(GetVolume() * 127));

        string noteLabel = $"{NoteNames[midiNote % 12]}{(midiNote / 12) - 1}";
        LastNoteLabel.Text = $"Nota: {noteLabel} (MIDI {midiNote}) · Instrumento: {ActiveInstBadge.Text}";

        if (_pianoKeyBorders.TryGetValue(midiNote, out var bd))
        {
            bd.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#FB923C"));
            var timer = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromMilliseconds(160) };
            timer.Tick += (_, _) =>
            {
                timer.Stop();
                bd.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString(isBlack ? "#0F172A" : "#F8FAFC"));
            };
            timer.Start();
        }
    }

    private void RenderSamplePads()
    {
        SamplesPadGrid.Children.Clear();
        var activeBorder = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8"));
        var normalBorder = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));
        var cardBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));

        for (int i = 0; i < _pads.Length; i++)
        {
            int idx = i;
            var pad = _pads[idx];
            bool selected = idx == _selectedPadIndex;

            var btn = new Button
            {
                Style = (Style)FindResource("DarkButtonStyle"),
                Height = 58,
                Margin = new Thickness(3),
                Background = cardBg,
                BorderBrush = selected ? activeBorder : normalBorder,
                BorderThickness = new Thickness(selected ? 2 : 1),
                Content = new StackPanel
                {
                    Children =
                    {
                        new TextBlock
                        {
                            Text = $"PAD {idx + 1}  [{pad.KeyHint}]",
                            FontFamily = new FontFamily("Consolas"),
                            FontSize = 10,
                            Foreground = selected ? activeBorder : new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
                            HorizontalAlignment = HorizontalAlignment.Center
                        },
                        new TextBlock
                        {
                            Text = pad.Name,
                            FontSize = 12,
                            FontWeight = FontWeights.Bold,
                            Foreground = Brushes.White,
                            HorizontalAlignment = HorizontalAlignment.Center,
                            TextTrimming = TextTrimming.CharacterEllipsis
                        }
                    }
                }
            };
            btn.Click += (_, _) =>
            {
                _selectedPadIndex = idx;
                _audio.PlaySamplePad(pad, GetVolume());
                RenderSamplePads();
                RefreshWaveformEditor();
            };
            SamplesPadGrid.Children.Add(btn);
        }
    }

    private void RefreshWaveformEditor()
    {
        var pad = _pads[_selectedPadIndex];
        WavePadTitle.Text = $"Editor de Onda · Pad {_selectedPadIndex + 1} ({pad.Name}) · IN {(int)(pad.StartRatio * 100)}% → OUT {(int)(pad.EndRatio * 100)}%";
        _waveform.SetWaveform(pad.AudioSamples, pad.Channels, pad.StartRatio, pad.EndRatio);
    }

    private float GetVolume() => (float)(VolumeSlider.Value / 100.0);

    private int GetTargetDeckId() =>
        TargetDeckCombo.SelectedItem is ComboBoxItem item && item.Tag is int id ? id : 6;

    private void OnTargetDeckChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!IsLoaded) return;
        int id = GetTargetDeckId();
        _fxSidebar.TargetDeckId = id;
        var d = _state.FindDeckById(id);
        DeckStatusBadge.Text = $"CH {id} · {d?.Name ?? "DECK 6 · PIANO"}";
    }

    private void OnVolumeChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (VolumeLabel != null)
            VolumeLabel.Text = $"{(int)Math.Round(e.NewValue)}%";
    }

    private void OnSustainToggle(object sender, RoutedEventArgs e)
    {
        _sustain = !_sustain;
        SustainBtn.Content = _sustain ? "Sustain ON" : "Sustain OFF";
        SustainBtn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString(_sustain ? "#FB923C" : "#0B0F17"));
        SustainBtn.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString(_sustain ? "#020617" : "#F8FAFC"));
    }

    private void OnOctaveDownClick(object sender, RoutedEventArgs e)
    {
        _baseOctave = Math.Max(1, _baseOctave - 1);
        OctaveRangeLabel.Text = $"C{_baseOctave}–C{_baseOctave + 2}";
    }

    private void OnOctaveUpClick(object sender, RoutedEventArgs e)
    {
        _baseOctave = Math.Min(3, _baseOctave + 1);
        OctaveRangeLabel.Text = $"C{_baseOctave}–C{_baseOctave + 2}";
    }

    private void OnWindowKeyDown(object sender, KeyEventArgs e)
    {
        if (e.IsRepeat) return;
        int idx = Array.IndexOf(LowerRowKeys, e.Key);
        if (idx >= 0)
        {
            int midi = (_baseOctave + 1) * 12 + idx;
            if (midi is >= 24 and <= 72)
                TriggerPianoKey(midi, (midi % 12) is 1 or 3 or 6 or 8 or 10);
            return;
        }
        int uIdx = Array.IndexOf(UpperRowKeys, e.Key);
        if (uIdx >= 0)
        {
            int midi = (_baseOctave + 2) * 12 + uIdx;
            if (midi is >= 24 and <= 72)
                TriggerPianoKey(midi, (midi % 12) is 1 or 3 or 6 or 8 or 10);
            return;
        }

        // Number keys 1..8 trigger Sample Pads
        if (e.Key >= Key.NumPad1 && e.Key <= Key.NumPad8)
        {
            int p = e.Key - Key.NumPad1;
            _selectedPadIndex = p;
            _audio.PlaySamplePad(_pads[p], GetVolume());
            RenderSamplePads();
            RefreshWaveformEditor();
        }
    }

    private void OnLoadCustomInstrumentClick(object sender, RoutedEventArgs e)
    {
        var ofd = new OpenFileDialog
        {
            Title = "Seleccionar grabación real para el Piano (WAV / MP3)",
            Filter = "Audio (*.wav;*.mp3;*.aiff)|*.wav;*.mp3;*.aiff|Todos (*.*)|*.*"
        };
        if (ofd.ShowDialog() != true) return;
        var loaded = _audio.LoadAudioFile(ofd.FileName);
        if (loaded == null)
        {
            MessageBox.Show("No se pudo decodificar el archivo de audio.", "FX Studio", MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }
        _customInstrumentSamples = loaded.Value.Samples;
        _customInstrumentRate = loaded.Value.SampleRate;
        _customInstrumentChannels = loaded.Value.Channels;
        _customInstrumentName = Path.GetFileNameWithoutExtension(ofd.FileName);
        ClearCustomInstBtn.Visibility = Visibility.Visible;
        RenderInstruments();
    }

    private void OnClearCustomInstrumentClick(object sender, RoutedEventArgs e)
    {
        _customInstrumentSamples = null;
        _customInstrumentName = null;
        ClearCustomInstBtn.Visibility = Visibility.Collapsed;
        RenderInstruments();
    }

    private void OnSliceSongClick(object sender, RoutedEventArgs e)
    {
        var ofd = new OpenFileDialog
        {
            Title = "Cargar canción para dividir en 8 pads",
            Filter = "Audio (*.wav;*.mp3)|*.wav;*.mp3|Todos (*.*)|*.*"
        };
        if (ofd.ShowDialog() != true) return;
        var loaded = _audio.LoadAudioFile(ofd.FileName);
        if (loaded == null) return;

        bool byPeaks = SliceModeCombo.SelectedIndex == 1;
        var slices = AudioEngineService.SliceAudio(loaded.Value.Samples, loaded.Value.Channels, byPeaks, 8);
        for (int i = 0; i < 8 && i < slices.Count; i++)
        {
            _pads[i].Name = slices[i].Name;
            _pads[i].FilePath = ofd.FileName;
            _pads[i].AudioSamples = loaded.Value.Samples;
            _pads[i].SampleRate = loaded.Value.SampleRate;
            _pads[i].Channels = loaded.Value.Channels;
            _pads[i].StartRatio = slices[i].Start;
            _pads[i].EndRatio = slices[i].End;
        }
        RenderSamplePads();
        RefreshWaveformEditor();
    }

    private void OnLoadPadSampleClick(object sender, RoutedEventArgs e)
    {
        var ofd = new OpenFileDialog
        {
            Title = $"Cargar sample en Pad {_selectedPadIndex + 1}",
            Filter = "Audio (*.wav;*.mp3)|*.wav;*.mp3|Todos (*.*)|*.*"
        };
        if (ofd.ShowDialog() != true) return;
        var loaded = _audio.LoadAudioFile(ofd.FileName);
        if (loaded == null) return;

        var pad = _pads[_selectedPadIndex];
        pad.Name = Path.GetFileNameWithoutExtension(ofd.FileName);
        pad.FilePath = ofd.FileName;
        pad.AudioSamples = loaded.Value.Samples;
        pad.SampleRate = loaded.Value.SampleRate;
        pad.Channels = loaded.Value.Channels;
        pad.StartRatio = 0f;
        pad.EndRatio = 1f;
        RenderSamplePads();
        RefreshWaveformEditor();
    }

    private void OnToggleWaveEditorClick(object sender, RoutedEventArgs e)
    {
        WaveEditorPanel.Visibility = WaveEditorPanel.Visibility == Visibility.Visible
            ? Visibility.Collapsed
            : Visibility.Visible;
    }

    private void OnPlaySelectedPadClick(object sender, RoutedEventArgs e)
    {
        _audio.PlaySamplePad(_pads[_selectedPadIndex], GetVolume());
    }
}
