using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;
using FXStudioWpf.Controls;
using FXStudioWpf.Models;
using FXStudioWpf.Services;

namespace FXStudioWpf.Views;

public partial class MidiWindow : Window
{
    private readonly StudioState _state;
    private readonly AudioEngineService _audio;
    private readonly VdjBridgeService _bridge;
    private readonly SyncedFxSidebar _fxSidebar;

    private readonly DispatcherTimer _timer = new();
    private bool _isPlaying;
    private int _stepCount = 32;
    private int _currentStep;
    private bool _includeSharps;

    private readonly HashSet<string> _selectedInsts = new();
    private readonly Dictionary<(int Midi, int Step), List<string>> _cells = new();
    private readonly Dictionary<(int Midi, int Step), Button> _cellButtons = new();
    private List<int> _visibleMidiRows = new();

    private static readonly string[] NoteNames = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    public MidiWindow(StudioState state, AudioEngineService audio, VdjBridgeService bridge)
    {
        InitializeComponent();
        _state = state;
        _audio = audio;
        _bridge = bridge;

        _fxSidebar = new SyncedFxSidebar(_state, _bridge, 5);
        FxSidebarHost.Content = _fxSidebar;

        foreach (var d in _state.Decks)
            TargetDeckCombo.Items.Add(new ComboBoxItem { Content = d.Name, Tag = d.Id });
        TargetDeckCombo.SelectedIndex = 4;

        string defaultInst = _audio.Instruments.FirstOrDefault()?.Id ?? "marimba";
        _selectedInsts.Add(defaultInst);

        BuildScaleButtons();
        RenderInstrumentButtons();
        SeedMarimbaPreset();
        RebuildRoll();
        ScanMidiPorts();

        _timer.Tick += OnStepTick;
        UpdateTimerInterval();

        _bridge.MidiLog += msg => Dispatcher.Invoke(() => MidiLogLabel.Text = msg);
        Closed += (_, _) => _timer.Stop();
    }

    private void BuildScaleButtons()
    {
        ScaleButtonsPanel.Children.Clear();
        (string Label, int Semi)[] roots = { ("C", 0), ("D", 2), ("E", 4), ("F", 5), ("G", 7), ("A", 9), ("B", 11) };
        foreach (var (lbl, semi) in roots)
        {
            int rootSemi = semi;
            var btn = new Button
            {
                Content = lbl,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(7, 2, 7, 2),
                FontFamily = new FontFamily("Consolas"),
                FontSize = 11,
                Margin = new Thickness(0, 0, 4, 0)
            };
            btn.Click += (_, _) => InsertScale(rootSemi);
            ScaleButtonsPanel.Children.Add(btn);
        }
    }

    private void RenderInstrumentButtons()
    {
        MultiInstGrid.Children.Clear();
        var cardBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827"));
        var border = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));
        var darkFg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617"));

        foreach (var inst in _audio.Instruments)
        {
            bool active = _selectedInsts.Contains(inst.Id);
            var cBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString(inst.ColorHex));
            var btn = new Button
            {
                Content = inst.Name,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(3, 4, 3, 4),
                FontSize = 10.5,
                Margin = new Thickness(1.5),
                Background = active ? cBrush : cardBg,
                Foreground = active ? darkFg : Brushes.White,
                BorderBrush = active ? cBrush : border
            };
            btn.Click += (_, _) =>
            {
                if (CombineChk.IsChecked == true)
                {
                    if (!_selectedInsts.Remove(inst.Id))
                        _selectedInsts.Add(inst.Id);
                    if (_selectedInsts.Count == 0)
                        _selectedInsts.Add(inst.Id);
                }
                else
                {
                    _selectedInsts.Clear();
                    _selectedInsts.Add(inst.Id);
                }
                _audio.PlayNote(inst.Id, inst.BaseMidi, GetVolume(), 0.5f);
                UpdateActiveInstLabel();
                RenderInstrumentButtons();
            };
            MultiInstGrid.Children.Add(btn);
        }
        UpdateActiveInstLabel();
    }

    private void UpdateActiveInstLabel()
    {
        var names = _selectedInsts
            .Select(id => _audio.Instruments.FirstOrDefault(i => i.Id == id)?.Name ?? id)
            .ToList();
        ActiveInstsLabel.Text = $"{names.Count} activo(s): {string.Join(" + ", names.Take(3))}{(names.Count > 3 ? "…" : "")}";
    }

    private void RebuildRoll()
    {
        PianoRollGrid.Children.Clear();
        PianoRollGrid.RowDefinitions.Clear();
        PianoRollGrid.ColumnDefinitions.Clear();
        _cellButtons.Clear();

        _visibleMidiRows.Clear();
        // C6 (84) down to C1 (24)
        for (int midi = 84; midi >= 24; midi--)
        {
            int semi = midi % 12;
            bool sharp = semi is 1 or 3 or 6 or 8 or 10;
            if (!_includeSharps && sharp) continue;
            _visibleMidiRows.Add(midi);
        }

        PianoRollGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(56) });
        for (int s = 0; s < _stepCount; s++)
            PianoRollGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(26) });

        // Header step numbers row
        PianoRollGrid.RowDefinitions.Add(new RowDefinition { Height = new GridLength(22) });
        for (int s = 0; s < _stepCount; s++)
        {
            var tb = new TextBlock
            {
                Text = (s + 1).ToString(),
                FontSize = 9.5,
                FontFamily = new FontFamily("Consolas"),
                Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString(s % 4 == 0 ? "#38BDF8" : "#64748B")),
                HorizontalAlignment = HorizontalAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center
            };
            Grid.SetRow(tb, 0);
            Grid.SetColumn(tb, s + 1);
            PianoRollGrid.Children.Add(tb);
        }

        var rowLabelBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827"));
        var sharpLabelBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));

        for (int r = 0; r < _visibleMidiRows.Count; r++)
        {
            int midi = _visibleMidiRows[r];
            int semi = midi % 12;
            bool sharp = semi is 1 or 3 or 6 or 8 or 10;
            string noteName = $"{NoteNames[semi]}{(midi / 12) - 1}";

            PianoRollGrid.RowDefinitions.Add(new RowDefinition { Height = new GridLength(22) });

            var lblBtn = new Button
            {
                Content = noteName,
                FontFamily = new FontFamily("Consolas"),
                FontSize = 10,
                FontWeight = semi == 0 ? FontWeights.Bold : FontWeights.Normal,
                Background = sharp ? sharpLabelBg : rowLabelBg,
                Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString(semi == 0 ? "#38BDF8" : "#CBD5E1")),
                BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#1E293B")),
                BorderThickness = new Thickness(0, 0, 1, 1),
                Cursor = Cursors.Hand
            };
            lblBtn.Click += (_, _) => PlayInstSet(midi, _selectedInsts);
            Grid.SetRow(lblBtn, r + 1);
            Grid.SetColumn(lblBtn, 0);
            PianoRollGrid.Children.Add(lblBtn);

            for (int s = 0; s < _stepCount; s++)
            {
                int step = s;
                var cell = new Button
                {
                    Margin = new Thickness(step % 4 == 0 ? 1.5 : 0.5, 0.5, 0.5, 0.5),
                    BorderThickness = new Thickness(1),
                    Cursor = Cursors.Hand
                };
                cell.Click += (_, _) => ToggleCell(midi, step);
                Grid.SetRow(cell, r + 1);
                Grid.SetColumn(cell, step + 1);
                PianoRollGrid.Children.Add(cell);
                _cellButtons[(midi, step)] = cell;
            }
        }

        SeqTitleLabel.Text = $"PIANO ROLL C1–C6 · {_stepCount} PASOS";
        RefreshCellVisuals();
    }

    private void ToggleCell(int midi, int step)
    {
        var key = (midi, step);
        if (_cells.ContainsKey(key))
        {
            _cells.Remove(key);
        }
        else
        {
            var list = _selectedInsts.ToList();
            _cells[key] = list;
            PlayInstSet(midi, list);
        }
        RefreshCellVisuals();
    }

    private void RefreshCellVisuals()
    {
        var emptyBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        var emptyBarBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0F172A"));
        var borderNormal = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#1E293B"));
        var playBorder = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC"));

        foreach (var kv in _cellButtons)
        {
            var (midi, step) = kv.Key;
            var btn = kv.Value;
            bool isHead = _isPlaying && step == _currentStep;
            if (_cells.TryGetValue((midi, step), out var insts) && insts.Count > 0)
            {
                var first = _audio.Instruments.FirstOrDefault(i => i.Id == insts[0]);
                btn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString(first?.ColorHex ?? "#A855F7"));
                btn.ToolTip = string.Join(" + ", insts);
            }
            else
            {
                btn.Background = (step / 4) % 2 == 0 ? emptyBg : emptyBarBg;
                btn.ToolTip = null;
            }
            btn.BorderBrush = isHead ? playBorder : borderNormal;
        }
    }

    private void PlayInstSet(int midi, IEnumerable<string> insts)
    {
        float vol = GetVolume();
        foreach (var id in insts)
            _audio.PlayNote(id, midi, vol, 0.45f);
        int deckId = TargetDeckCombo.SelectedItem is ComboBoxItem ci && ci.Tag is int dId ? dId : 5;
        _bridge.SendMidiNote(deckId, midi, (int)(vol * 127));
    }

    private void OnStepTick(object? sender, EventArgs e)
    {
        foreach (var midi in _visibleMidiRows)
        {
            if (_cells.TryGetValue((midi, _currentStep), out var insts))
                PlayInstSet(midi, insts);
        }
        RefreshCellVisuals();
        _currentStep = (_currentStep + 1) % _stepCount;
    }

    private void UpdateTimerInterval()
    {
        if (!double.TryParse(BpmTextBox.Text, out double bpm)) bpm = 124;
        bpm = Math.Clamp(bpm, 60, 200);
        _timer.Interval = TimeSpan.FromMilliseconds(60000.0 / bpm / 4.0);
    }

    private float GetVolume() => (float)(VolSlider.Value / 100.0);

    private void SeedMarimbaPreset()
    {
        _cells.Clear();
        int[] notes = { 60, 64, 67, 72, 67, 64, 62, 67 };
        for (int i = 0; i < notes.Length; i++)
            _cells[(notes[i], i * 2)] = new List<string> { "marimba" };
    }

    private void InsertScale(int rootSemi)
    {
        bool minor = ScaleModeCombo.SelectedIndex == 1;
        int oct = ScaleOctCombo.SelectedItem is ComboBoxItem ci && int.TryParse(ci.Tag?.ToString(), out int o) ? o : 4;
        int[] intervals = minor ? new[] { 0, 2, 3, 5, 7, 8, 10, 12 } : new[] { 0, 2, 4, 5, 7, 9, 11, 12 };
        int baseMidi = (oct + 1) * 12 + rootSemi;
        for (int i = 0; i < intervals.Length && i * 2 < _stepCount; i++)
        {
            int midi = Math.Clamp(baseMidi + intervals[i], 24, 84);
            _cells[(midi, i * 2)] = _selectedInsts.ToList();
        }
        if (minor && !_includeSharps)
        {
            _includeSharps = true;
            ToggleSharpsBtn.Content = "Vista: Cromática (#)";
            RebuildRoll();
        }
        else
        {
            RefreshCellVisuals();
        }
    }

    private void ScanMidiPorts()
    {
        MidiInCombo.Items.Clear();
        MidiInCombo.Items.Add("Entrada MIDI: (sin conectar)");
        foreach (var d in VdjBridgeService.GetMidiInDevices())
            MidiInCombo.Items.Add(d);
        MidiInCombo.SelectedIndex = 0;

        MidiOutCombo.Items.Clear();
        MidiOutCombo.Items.Add("Salida MIDI: (sin conectar)");
        foreach (var d in VdjBridgeService.GetMidiOutDevices())
            MidiOutCombo.Items.Add(d);
        MidiOutCombo.SelectedIndex = 0;
    }

    private void OnPlayStopClick(object sender, RoutedEventArgs e)
    {
        _isPlaying = !_isPlaying;
        if (_isPlaying)
        {
            _currentStep = 0;
            UpdateTimerInterval();
            _timer.Start();
            PlayStopBtn.Content = "■ STOP";
            PlayStopBtn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F43F5E"));
        }
        else
        {
            _timer.Stop();
            PlayStopBtn.Content = "▶ PLAY";
            PlayStopBtn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8"));
        }
        RefreshCellVisuals();
    }

    private void OnBpmChanged(object sender, TextChangedEventArgs e)
    {
        if (IsLoaded) UpdateTimerInterval();
    }

    private void OnTargetDeckChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!IsLoaded) return;
        if (TargetDeckCombo.SelectedItem is ComboBoxItem ci && ci.Tag is int id)
            _fxSidebar.TargetDeckId = id;
    }

    private void OnToggleSharpsClick(object sender, RoutedEventArgs e)
    {
        _includeSharps = !_includeSharps;
        ToggleSharpsBtn.Content = _includeSharps ? "Vista: Cromática (#)" : "Vista: C–B";
        RebuildRoll();
    }

    private void OnAdd16Click(object sender, RoutedEventArgs e)
    {
        _stepCount = Math.Min(128, _stepCount + 16);
        RebuildRoll();
    }

    private void OnTrim16Click(object sender, RoutedEventArgs e)
    {
        _stepCount = Math.Max(16, _stepCount - 16);
        RebuildRoll();
    }

    private void OnPresetMarimbaClick(object sender, RoutedEventArgs e) { SeedMarimbaPreset(); RefreshCellVisuals(); }

    private void OnPresetArpClick(object sender, RoutedEventArgs e)
    {
        _cells.Clear();
        int[] notes = { 60, 64, 67, 72, 76, 72, 67, 64 };
        for (int i = 0; i < 16; i++)
            _cells[(notes[i % notes.Length], i)] = new List<string> { "lead" };
        RefreshCellVisuals();
    }

    private void OnPresetBassClick(object sender, RoutedEventArgs e)
    {
        _cells.Clear();
        int[] steps = { 0, 3, 6, 8, 12, 14 };
        int[] notes = { 36, 36, 41, 36, 43, 41 };
        for (int i = 0; i < steps.Length; i++)
            _cells[(notes[i], steps[i])] = new List<string> { "sub_bass" };
        RefreshCellVisuals();
    }

    private void OnClearSeqClick(object sender, RoutedEventArgs e) { _cells.Clear(); RefreshCellVisuals(); }

    private void OnScanMidiClick(object sender, RoutedEventArgs e)
    {
        ScanMidiPorts();
        MidiLogLabel.Text = $"Puertos escaneados: {MidiInCombo.Items.Count - 1} IN, {MidiOutCombo.Items.Count - 1} OUT.";
    }

    private void OnMidiInChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!IsLoaded) return;
        if (MidiInCombo.SelectedIndex <= 0) { _bridge.CloseMidiIn(); return; }
        _bridge.OpenMidiIn(MidiInCombo.SelectedIndex - 1, out var st);
        MidiLogLabel.Text = st;
    }

    private void OnMidiOutChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!IsLoaded) return;
        if (MidiOutCombo.SelectedIndex <= 0) { _bridge.CloseMidiOut(); return; }
        _bridge.OpenMidiOut(MidiOutCombo.SelectedIndex - 1, out var st);
        MidiLogLabel.Text = st;
    }
}
