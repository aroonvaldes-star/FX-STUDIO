using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;
using System.Windows.Threading;
using FXStudioWpf.Controls;
using FXStudioWpf.Models;
using FXStudioWpf.Services;

namespace FXStudioWpf.Views;

public partial class MainWindow : Window
{
    private readonly StudioState _state;
    private readonly AudioEngineService _audio;
    private readonly VdjBridgeService _bridge;

    private PianoWindow? _pianoWindow;
    private MidiWindow? _midiWindow;
    private MicWindow? _micWindow;

    private int _dragSourceIndex = -1;

    // Caja MIDI integrada (4 pistas x 16 pasos)
    private readonly string[] _miniTrackNames = { "Marimba (C4)", "Lead Saw (E4)", "Piano Clásico (G4)", "Sub Bass (C2)" };
    private readonly string[] _miniTrackInsts = { "marimba", "lead", "piano_clasico", "sub_bass" };
    private readonly int[] _miniTrackNotes = { 60, 64, 67, 36 };
    private readonly bool[,] _miniPattern = new bool[4, 16];
    private readonly Button[,] _miniStepButtons = new Button[4, 16];
    private readonly DispatcherTimer _miniTimer = new();
    private bool _miniPlaying;
    private int _miniStep;

    public MainWindow(StudioState state, AudioEngineService audio, VdjBridgeService bridge)
    {
        InitializeComponent();
        _state = state;
        _audio = audio;
        _bridge = bridge;

        SubtitleStatus.Text = $"{_audio.Instruments.Count} WAV FluidR3_GM cargados · Puente VirtualDJ {_bridge.Endpoint} · C# .NET 10 WPF";

        SeedDefaultMiniPattern();
        BuildMiniMidiGrid();

        _miniTimer.Interval = TimeSpan.FromMilliseconds(60000.0 / 124.0 / 4.0);
        _miniTimer.Tick += OnMiniMidiTick;

        _state.StateChanged += () => Dispatcher.Invoke(RefreshAll);
        _bridge.MidiNoteReceived += OnExternalMidiNote;

        RefreshAll();
    }

    private void SeedDefaultMiniPattern()
    {
        int[] marimbaSteps = { 0, 3, 6, 8, 11, 14 };
        int[] leadSteps = { 2, 10 };
        int[] pianoSteps = { 0, 4, 8, 12 };
        int[] bassSteps = { 0, 6, 8, 14 };

        foreach (int s in marimbaSteps) _miniPattern[0, s] = true;
        foreach (int s in leadSteps) _miniPattern[1, s] = true;
        foreach (int s in pianoSteps) _miniPattern[2, s] = true;
        foreach (int s in bassSteps) _miniPattern[3, s] = true;
    }

    private void OnExternalMidiNote(int channel, int note, int velocity)
    {
        Dispatcher.Invoke(() =>
        {
            if (channel is >= 1 and <= 4)
            {
                var deck = _state.FindDeckById(channel);
                if (deck != null)
                {
                    int col = Math.Abs(note) % 4;
                    int row = (Math.Abs(note) / 4) % 4;
                    var slot = deck.FxMatrix[col][row];
                    slot.IsActive = !slot.IsActive;
                    _bridge.SendDeckFx(deck.Id, slot.Name, slot.IsActive);
                    FooterStatus.Text = $"MIDI IN CH{channel} Nota {note} → {deck.Name}: {slot.Name} {(slot.IsActive ? "ON" : "OFF")}";
                    _state.NotifyChanged();
                }
            }
            else if (channel == 6)
            {
                _audio.PlayNote("marimba", note, velocity / 127f);
                FooterStatus.Text = $"MIDI IN CH6 → Piano Nota {note} (vel {velocity})";
            }
        });
    }

    private void RefreshAll()
    {
        var accentColor = (Color)ColorConverter.ConvertFromString(_state.ActiveAccentHex);
        BrandBadge.Background = new SolidColorBrush(accentColor);

        VdjStatusText.Text = _bridge.IsVdjConnected
            ? $"VDJ: Conectado ({_bridge.Endpoint})"
            : "VDJ: Offline (clic en Conectar VDJ)";
        VdjStatusText.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString(
            _bridge.IsVdjConnected ? "#10B981" : "#94A3B8"));

        MidiBoxPanel.Visibility = _state.ShowMidiBox ? Visibility.Visible : Visibility.Collapsed;
        MidiBoxToggle.IsChecked = _state.ShowMidiBox;

        RenderGlobalControls();
        RenderDecks();
        RefreshMiniGridVisuals();
    }

    private void RenderGlobalControls()
    {
        var accentBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString(_state.ActiveAccentHex));
        var darkFg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617"));
        var darkBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827"));
        var lightFg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#CBD5E1"));
        var borderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));

        // Modo FX buttons
        FxModePanel.Children.Clear();
        (string Label, FxSelectMode Mode)[] modes =
        {
            ("Multi", FxSelectMode.Multi),
            ("1/Col", FxSelectMode.OnePerCol),
            ("Solo 1", FxSelectMode.Single),
            ("Hold ⚡", FxSelectMode.Hold)
        };
        foreach (var (label, mode) in modes)
        {
            bool active = _state.FxMode == mode;
            var btn = new Button
            {
                Content = label,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(8, 3, 8, 3),
                FontSize = 11,
                Margin = new Thickness(0, 0, 4, 0),
                Background = active ? accentBrush : darkBg,
                Foreground = active ? darkFg : lightFg,
                BorderBrush = active ? accentBrush : borderBrush
            };
            btn.Click += (_, _) =>
            {
                _state.FxMode = mode;
                FooterStatus.Text = $"Modo FX cambiado a {label}";
                _state.NotifyChanged();
            };
            FxModePanel.Children.Add(btn);
        }

        // Visible Decks (1..6)
        VisibleDecksPanel.Children.Clear();
        for (int n = 1; n <= 6; n++)
        {
            int count = n;
            bool active = _state.VisibleDecks == count;
            var btn = new Button
            {
                Content = count.ToString(),
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(8, 3, 8, 3),
                FontSize = 11,
                FontFamily = new FontFamily("Consolas"),
                Margin = new Thickness(0, 0, 4, 0),
                Background = active ? accentBrush : darkBg,
                Foreground = active ? darkFg : lightFg,
                BorderBrush = active ? accentBrush : borderBrush
            };
            btn.Click += (_, _) =>
            {
                _state.VisibleDecks = count;
                FooterStatus.Text = $"Mostrando {count} deck(s)";
                _state.NotifyChanged();
            };
            VisibleDecksPanel.Children.Add(btn);
        }

        // Accent color dots
        AccentDotsPanel.Children.Clear();
        foreach (var kv in StudioState.AccentThemes)
        {
            string themeName = kv.Key;
            var c = (Color)ColorConverter.ConvertFromString(kv.Value);
            bool active = _state.ActiveAccentName == themeName;
            var dot = new Border
            {
                Width = 18,
                Height = 18,
                CornerRadius = new CornerRadius(9),
                Background = new SolidColorBrush(c),
                BorderBrush = active ? Brushes.White : borderBrush,
                BorderThickness = new Thickness(active ? 2 : 1),
                Margin = new Thickness(0, 0, 6, 0),
                Cursor = Cursors.Hand,
                ToolTip = $"Acento {themeName}"
            };
            dot.MouseLeftButtonDown += (_, _) =>
            {
                _state.ActiveAccentName = themeName;
                FooterStatus.Text = $"Tema de acento: {themeName}";
                _state.NotifyChanged();
            };
            AccentDotsPanel.Children.Add(dot);
        }
    }

    private void RenderDecks()
    {
        DecksGrid.Children.Clear();
        DecksGrid.Columns = _state.VisibleDecks == 1 ? 1 : 2;

        int visible = Math.Clamp(_state.VisibleDecks, 1, _state.Decks.Count);
        for (int i = 0; i < visible; i++)
        {
            DecksGrid.Children.Add(CreateDeckCard(_state.Decks[i], i, visible));
        }
    }

    private Border CreateDeckCard(DeckModel deck, int idx, int visibleCount)
    {
        var accentBrush = deck.AccentBrush;
        var cardBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827"));
        var subBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        var borderSub = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#1E293B"));
        var borderCtrl = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));
        var mutedFg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8"));
        var darkFg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617"));
        var errorBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#EF4444"));

        var card = new Border
        {
            Background = cardBg,
            BorderBrush = accentBrush,
            BorderThickness = new Thickness(deck.IsPlaying ? 2 : 1),
            CornerRadius = new CornerRadius(10),
            Margin = new Thickness(5),
            AllowDrop = true
        };

        // Drag-and-drop reordering across decks
        card.DragOver += (_, e) =>
        {
            if (_dragSourceIndex < 0 || _dragSourceIndex == idx) return;
            e.Effects = DragDropEffects.Move;
            e.Handled = true;
        };
        card.Drop += (_, e) =>
        {
            if (_dragSourceIndex < 0 || _dragSourceIndex == idx) return;
            var moved = _state.Decks[_dragSourceIndex];
            _state.Decks.RemoveAt(_dragSourceIndex);
            _state.Decks.Insert(idx, moved);
            _dragSourceIndex = -1;
            FooterStatus.Text = $"Deck {moved.Name} movido a posición {idx + 1}";
            _state.NotifyChanged();
        };

        var root = new StackPanel { Orientation = Orientation.Vertical };

        // 1. Header arrastrable
        var header = new Border
        {
            Background = deck.HeaderTintBrush,
            BorderBrush = borderSub,
            BorderThickness = new Thickness(0, 0, 0, 1),
            CornerRadius = new CornerRadius(9, 9, 0, 0),
            Padding = new Thickness(10, 7, 10, 7),
            Cursor = Cursors.SizeAll,
            ToolTip = "Arrastra este encabezado para reordenar el Deck"
        };
        header.MouseMove += (_, e) =>
        {
            if (e.LeftButton == MouseButtonState.Pressed && _dragSourceIndex == -1)
            {
                _dragSourceIndex = idx;
                DragDrop.DoDragDrop(card, idx.ToString(), DragDropEffects.Move);
                _dragSourceIndex = -1;
            }
        };

        var hdrDock = new DockPanel();
        var leftStack = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
        leftStack.Children.Add(new TextBlock
        {
            Text = "⋮⋮",
            FontFamily = new FontFamily("Consolas"),
            FontSize = 13,
            Foreground = mutedFg,
            Margin = new Thickness(0, 0, 7, 0),
            VerticalAlignment = VerticalAlignment.Center
        });
        leftStack.Children.Add(new Border
        {
            Background = accentBrush,
            CornerRadius = new CornerRadius(4),
            Padding = new Thickness(6, 1, 6, 1),
            Margin = new Thickness(0, 0, 8, 0),
            Child = new TextBlock
            {
                Text = deck.Letter,
                FontFamily = new FontFamily("Consolas"),
                FontWeight = FontWeights.Black,
                FontSize = 12,
                Foreground = darkFg
            }
        });
        leftStack.Children.Add(new TextBlock
        {
            Text = $"{deck.Name}  {deck.Bpm:0.0}",
            FontWeight = FontWeights.ExtraBold,
            FontSize = 14,
            Foreground = Brushes.White,
            VerticalAlignment = VerticalAlignment.Center
        });

        var reorderStack = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
        var leftBtn = new Button
        {
            Content = "◀",
            Style = (Style)FindResource("DarkButtonStyle"),
            Padding = new Thickness(6, 2, 6, 2),
            FontSize = 10,
            IsEnabled = idx > 0,
            Margin = new Thickness(0, 0, 4, 0)
        };
        leftBtn.Click += (_, _) =>
        {
            if (idx <= 0) return;
            (_state.Decks[idx - 1], _state.Decks[idx]) = (_state.Decks[idx], _state.Decks[idx - 1]);
            _state.NotifyChanged();
        };
        var rightBtn = new Button
        {
            Content = "▶",
            Style = (Style)FindResource("DarkButtonStyle"),
            Padding = new Thickness(6, 2, 6, 2),
            FontSize = 10,
            IsEnabled = idx < visibleCount - 1
        };
        rightBtn.Click += (_, _) =>
        {
            if (idx >= visibleCount - 1) return;
            (_state.Decks[idx + 1], _state.Decks[idx]) = (_state.Decks[idx], _state.Decks[idx + 1]);
            _state.NotifyChanged();
        };
        reorderStack.Children.Add(leftBtn);
        reorderStack.Children.Add(rightBtn);
        DockPanel.SetDock(reorderStack, Dock.Right);
        hdrDock.Children.Add(reorderStack);
        hdrDock.Children.Add(leftStack);
        header.Child = hdrDock;
        root.Children.Add(header);

        // 2. Song title bar
        root.Children.Add(new Border
        {
            BorderBrush = borderSub,
            BorderThickness = new Thickness(0, 0, 0, 1),
            Padding = new Thickness(10, 5, 10, 5),
            Child = new TextBlock
            {
                Text = $"🎵 {deck.SongTitle}",
                FontSize = 12.5,
                FontWeight = FontWeights.SemiBold,
                Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC")),
                TextTrimming = TextTrimming.CharacterEllipsis
            }
        });

        // 3. Transport row (6 buttons)
        var transportGrid = new UniformGrid { Columns = 6, Margin = new Thickness(8, 6, 8, 6) };
        Button MakeTransportBtn(string text, bool active, Action onClick)
        {
            var b = new Button
            {
                Content = text,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(4, 5, 4, 5),
                FontSize = 11,
                FontWeight = FontWeights.Bold,
                Margin = new Thickness(2, 0, 2, 0),
                Background = active ? accentBrush : subBg,
                Foreground = active ? darkFg : Brushes.White,
                BorderBrush = active ? accentBrush : borderCtrl
            };
            b.Click += (_, _) => onClick();
            return b;
        }

        bool anyFx = deck.AnyFxActive;
        transportGrid.Children.Add(MakeTransportBtn(anyFx ? "FX ON" : "FX OFF", anyFx, () =>
        {
            if (anyFx)
            {
                foreach (var c in deck.FxMatrix)
                    foreach (var s in c)
                        s.IsActive = false;
            }
            else
            {
                deck.FxMatrix[0][0].IsActive = true;
            }
            _bridge.SendDeckFx(deck.Id, deck.FxMatrix[0][0].Name, deck.FxMatrix[0][0].IsActive);
            _state.NotifyChanged();
        }));
        transportGrid.Children.Add(MakeTransportBtn(deck.IsPlaying ? "❚❚" : "▶", deck.IsPlaying, () =>
        {
            deck.IsPlaying = !deck.IsPlaying;
            _bridge.SendDeckPlay(deck.Id, deck.IsPlaying);
            FooterStatus.Text = $"{deck.Name}: {(deck.IsPlaying ? "PLAY" : "PAUSA")}";
            _state.NotifyChanged();
        }));
        transportGrid.Children.Add(MakeTransportBtn("■", false, () =>
        {
            deck.IsPlaying = false;
            _bridge.SendDeckPlay(deck.Id, false);
            _state.NotifyChanged();
        }));
        string loopLabel = $"{(deck.LoopActive ? "L" + deck.LoopSize : "LOOP")} {(deck.LoopStripOpen ? "▴" : "▾")}";
        transportGrid.Children.Add(MakeTransportBtn(loopLabel, deck.LoopActive, () =>
        {
            deck.LoopStripOpen = !deck.LoopStripOpen;
            _state.NotifyChanged();
        }));
        transportGrid.Children.Add(MakeTransportBtn("SYNC", false, () =>
        {
            _bridge.SendVdjCommand($"deck {deck.Id} sync");
            FooterStatus.Text = $"{deck.Name}: SYNC enviado";
        }));
        transportGrid.Children.Add(MakeTransportBtn("Demucs", false, () => OpenDemucsDialog(deck.Name)));

        root.Children.Add(new Border
        {
            BorderBrush = borderSub,
            BorderThickness = new Thickness(0, 0, 0, 1),
            Child = transportGrid
        });

        // 3b. Collapsible LOOP strip (1 | 2 | 4 | 8 | 16 | 32 | 64)
        if (deck.LoopStripOpen)
        {
            var loopBar = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            loopBar.Children.Add(new TextBlock
            {
                Text = "LOOPS:",
                FontSize = 10.5,
                FontWeight = FontWeights.Bold,
                Foreground = mutedFg,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(0, 0, 6, 0)
            });
            foreach (int sz in StudioState.LoopSizes)
            {
                int size = sz;
                bool active = deck.LoopActive && deck.LoopSize == size;
                var lb = new Button
                {
                    Content = size.ToString(),
                    Style = (Style)FindResource("DarkButtonStyle"),
                    Padding = new Thickness(8, 2, 8, 2),
                    FontSize = 11,
                    FontFamily = new FontFamily("Consolas"),
                    Margin = new Thickness(0, 0, 4, 0),
                    Background = active ? accentBrush : cardBg,
                    Foreground = active ? darkFg : Brushes.White,
                    BorderBrush = active ? accentBrush : borderCtrl
                };
                lb.Click += (_, _) =>
                {
                    if (deck.LoopActive && deck.LoopSize == size)
                        deck.LoopActive = false;
                    else
                    {
                        deck.LoopActive = true;
                        deck.LoopSize = size;
                    }
                    _bridge.SendVdjCommand($"deck {deck.Id} loop {(deck.LoopActive ? size.ToString() : "off")}");
                    _state.NotifyChanged();
                };
                loopBar.Children.Add(lb);
            }
            root.Children.Add(new Border
            {
                Background = subBg,
                BorderBrush = borderSub,
                BorderThickness = new Thickness(0, 0, 0, 1),
                Padding = new Thickness(10, 5, 10, 5),
                Child = loopBar
            });
        }

        // 4. Mixer EQ (BAJOS | MEDIOS | ALTOS) + Vol FX
        var eqContainer = new StackPanel { Orientation = Orientation.Vertical };
        var eqRow = new DockPanel();
        eqRow.Children.Add(new TextBlock
        {
            Text = "MIXER EQ",
            FontSize = 10.5,
            FontWeight = FontWeights.Bold,
            Foreground = mutedFg,
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(0, 0, 10, 0)
        });
        var eqKnobs = new UniformGrid { Columns = 3 };
        var lowKnob = new RotaryKnob("BAJOS", deck.EqLow, deck.AccentColor, dialSize: 34);
        lowKnob.ValueChanged += v => { deck.EqLow = v; _bridge.SendVdjCommand($"deck {deck.Id} eq_low {v}%"); };
        var midKnob = new RotaryKnob("MEDIOS", deck.EqMid, deck.AccentColor, dialSize: 34);
        midKnob.ValueChanged += v => { deck.EqMid = v; _bridge.SendVdjCommand($"deck {deck.Id} eq_mid {v}%"); };
        var highKnob = new RotaryKnob("ALTOS", deck.EqHigh, deck.AccentColor, dialSize: 34);
        highKnob.ValueChanged += v => { deck.EqHigh = v; _bridge.SendVdjCommand($"deck {deck.Id} eq_high {v}%"); };
        eqKnobs.Children.Add(lowKnob);
        eqKnobs.Children.Add(midKnob);
        eqKnobs.Children.Add(highKnob);
        eqRow.Children.Add(eqKnobs);
        eqContainer.Children.Add(eqRow);

        var volRow = new DockPanel { Margin = new Thickness(0, 6, 0, 0) };
        var volLbl = new TextBlock
        {
            Text = "VOL FX",
            FontSize = 10.5,
            FontWeight = FontWeights.Bold,
            Foreground = mutedFg,
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(0, 0, 8, 0)
        };
        var volVal = new TextBlock
        {
            Text = $"{deck.FxVolume}%",
            FontSize = 11,
            FontFamily = new FontFamily("Consolas"),
            FontWeight = FontWeights.Bold,
            Foreground = Brushes.White,
            Width = 38,
            TextAlignment = TextAlignment.Right,
            VerticalAlignment = VerticalAlignment.Center
        };
        var volSlider = new Slider
        {
            Minimum = 0,
            Maximum = 100,
            Value = deck.FxVolume,
            VerticalAlignment = VerticalAlignment.Center
        };
        volSlider.ValueChanged += (_, e) =>
        {
            deck.FxVolume = (int)Math.Round(e.NewValue);
            volVal.Text = $"{deck.FxVolume}%";
            _bridge.SendVdjCommand($"deck {deck.Id} effect_slider 1 {deck.FxVolume}%");
        };
        DockPanel.SetDock(volLbl, Dock.Left);
        DockPanel.SetDock(volVal, Dock.Right);
        volRow.Children.Add(volLbl);
        volRow.Children.Add(volVal);
        volRow.Children.Add(volSlider);

        eqContainer.Children.Add(new Border
        {
            BorderBrush = borderSub,
            BorderThickness = new Thickness(0, 1, 0, 0),
            Margin = new Thickness(0, 6, 0, 0),
            Padding = new Thickness(0, 4, 0, 0),
            Child = volRow
        });

        root.Children.Add(new Border
        {
            Background = subBg,
            BorderBrush = borderSub,
            BorderThickness = new Thickness(0, 0, 0, 1),
            Padding = new Thickness(10, 7, 10, 7),
            Child = eqContainer
        });

        // 5. FX STEMS + MUTE STEMS (VOZ | INST | BASS | KICK | HAT)
        var stemsStack = new StackPanel { Orientation = Orientation.Vertical };

        // FX Stems header + ALL button
        var fxStemHdr = new DockPanel { Margin = new Thickness(0, 0, 0, 4) };
        var allBtn = new Button
        {
            Content = "ALL",
            Style = (Style)FindResource("DarkButtonStyle"),
            Padding = new Thickness(6, 1, 6, 1),
            FontSize = 10,
            FontFamily = new FontFamily("Consolas"),
            BorderBrush = deck.FxStems.AnyActive ? borderCtrl : accentBrush,
            Foreground = deck.FxStems.AnyActive ? mutedFg : accentBrush
        };
        allBtn.Click += (_, _) =>
        {
            deck.FxStems.ClearAll();
            _state.NotifyChanged();
        };
        DockPanel.SetDock(allBtn, Dock.Right);
        fxStemHdr.Children.Add(allBtn);
        fxStemHdr.Children.Add(new TextBlock
        {
            Text = "FX STEMS",
            FontSize = 10.5,
            FontWeight = FontWeights.Bold,
            Foreground = mutedFg,
            VerticalAlignment = VerticalAlignment.Center
        });
        stemsStack.Children.Add(fxStemHdr);

        var fxStemsGrid = new UniformGrid { Columns = 5, Margin = new Thickness(0, 0, 0, 6) };
        foreach (var st in StudioState.StemKeys)
        {
            string stemKey = st;
            bool on = deck.FxStems.Get(stemKey);
            var b = new Button
            {
                Content = stemKey,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(2, 4, 2, 4),
                FontSize = 10.5,
                FontWeight = FontWeights.Bold,
                Margin = new Thickness(2, 0, 2, 0),
                Background = on ? accentBrush : subBg,
                Foreground = on ? darkFg : Brushes.White,
                BorderBrush = on ? accentBrush : borderCtrl
            };
            b.Click += (_, _) =>
            {
                deck.FxStems.Set(stemKey, !deck.FxStems.Get(stemKey));
                _state.NotifyChanged();
            };
            fxStemsGrid.Children.Add(b);
        }
        stemsStack.Children.Add(fxStemsGrid);

        // Mute Stems
        stemsStack.Children.Add(new TextBlock
        {
            Text = "MUTE STEMS",
            FontSize = 10.5,
            FontWeight = FontWeights.Bold,
            Foreground = mutedFg,
            Margin = new Thickness(0, 0, 0, 4)
        });
        var muteStemsGrid = new UniformGrid { Columns = 5 };
        foreach (var st in StudioState.StemKeys)
        {
            string stemKey = st;
            bool muted = deck.MuteStems.Get(stemKey);
            var b = new Button
            {
                Content = muted ? $"{stemKey} 0%" : stemKey,
                Style = (Style)FindResource("DarkButtonStyle"),
                Padding = new Thickness(2, 4, 2, 4),
                FontSize = 10.5,
                FontWeight = FontWeights.Bold,
                Margin = new Thickness(2, 0, 2, 0),
                Background = subBg,
                Foreground = muted ? errorBrush : Brushes.White,
                BorderBrush = muted ? errorBrush : borderCtrl
            };
            b.Click += (_, _) =>
            {
                bool next = !deck.MuteStems.Get(stemKey);
                deck.MuteStems.Set(stemKey, next);
                _bridge.SendDeckStemMute(deck.Id, stemKey, next);
                _state.NotifyChanged();
            };
            muteStemsGrid.Children.Add(b);
        }
        stemsStack.Children.Add(muteStemsGrid);

        root.Children.Add(new Border
        {
            BorderBrush = borderSub,
            BorderThickness = new Thickness(0, 0, 0, 1),
            Padding = new Thickness(8, 6, 8, 6),
            Child = stemsStack
        });

        // 6. Matriz 4x4 FX (4 columnas x 4 filas = 16 efectos por Deck)
        var fxColumnsGrid = new Grid { Margin = new Thickness(6) };
        for (int c = 0; c < 4; c++)
            fxColumnsGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });

        for (int c = 0; c < 4; c++)
        {
            int colIdx = c;
            var colStack = new StackPanel { Orientation = Orientation.Vertical, Margin = new Thickness(2, 0, 2, 0) };
            for (int r = 0; r < 4; r++)
            {
                var slot = deck.FxMatrix[colIdx][r];
                var slotBorder = new Border
                {
                    Background = cardBg,
                    BorderBrush = slot.IsActive ? accentBrush : borderCtrl,
                    BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(6),
                    Margin = new Thickness(0, 0, 0, 5)
                };

                var slotStack = new StackPanel { Orientation = Orientation.Vertical };
                var fxBtn = new Button
                {
                    Content = slot.Name,
                    ToolTip = slot.Name,
                    Padding = new Thickness(6, 5, 6, 5),
                    FontSize = 11,
                    FontWeight = FontWeights.SemiBold,
                    HorizontalContentAlignment = HorizontalAlignment.Left,
                    Background = slot.IsActive ? accentBrush : cardBg,
                    Foreground = slot.IsActive ? darkFg : Brushes.White,
                    BorderThickness = new Thickness(0),
                    Cursor = Cursors.Hand
                };

                if (_state.FxMode == FxSelectMode.Hold)
                {
                    fxBtn.PreviewMouseLeftButtonDown += (_, _) =>
                    {
                        slot.IsActive = true;
                        slotBorder.BorderBrush = accentBrush;
                        fxBtn.Background = accentBrush;
                        fxBtn.Foreground = darkFg;
                        _bridge.SendDeckFx(deck.Id, slot.Name, true);
                    };
                    fxBtn.PreviewMouseLeftButtonUp += (_, _) =>
                    {
                        slot.IsActive = false;
                        slotBorder.BorderBrush = borderCtrl;
                        fxBtn.Background = cardBg;
                        fxBtn.Foreground = Brushes.White;
                        _bridge.SendDeckFx(deck.Id, slot.Name, false);
                    };
                }
                else
                {
                    fxBtn.Click += (_, _) =>
                    {
                        bool willEnable = !slot.IsActive;
                        if (willEnable && _state.FxMode == FxSelectMode.OnePerCol)
                        {
                            foreach (var s in deck.FxMatrix[colIdx]) s.IsActive = false;
                        }
                        else if (willEnable && _state.FxMode == FxSelectMode.Single)
                        {
                            foreach (var colArr in deck.FxMatrix)
                                foreach (var s in colArr)
                                    s.IsActive = false;
                        }
                        slot.IsActive = willEnable;
                        _bridge.SendDeckFx(deck.Id, slot.Name, slot.IsActive);
                        FooterStatus.Text = $"{deck.Name} · {slot.Name}: {(slot.IsActive ? "ON" : "OFF")}";
                        _state.NotifyChanged();
                    };
                }

                slotStack.Children.Add(fxBtn);

                if (slot.IsActive)
                {
                    var knobsGrid = new UniformGrid
                    {
                        Columns = slot.ParamNames.Length,
                        Background = subBg,
                        Margin = new Thickness(0)
                    };
                    for (int k = 0; k < slot.ParamNames.Length; k++)
                    {
                        int kIdx = k;
                        var knob = new RotaryKnob(slot.ParamNames[kIdx], slot.ParamValues[kIdx], deck.AccentColor, dialSize: 28);
                        knob.ValueChanged += v =>
                        {
                            slot.ParamValues[kIdx] = v;
                            _bridge.SendVdjCommand($"deck {deck.Id} effect_slider '{slot.Name}' {kIdx + 1} {v}%");
                        };
                        knobsGrid.Children.Add(knob);
                    }
                    slotStack.Children.Add(new Border
                    {
                        BorderBrush = borderSub,
                        BorderThickness = new Thickness(0, 1, 0, 0),
                        Padding = new Thickness(2, 4, 2, 4),
                        Child = knobsGrid
                    });
                }

                slotBorder.Child = slotStack;
                colStack.Children.Add(slotBorder);
            }
            Grid.SetColumn(colStack, colIdx);
            fxColumnsGrid.Children.Add(colStack);
        }

        root.Children.Add(new Border
        {
            Background = subBg,
            CornerRadius = new CornerRadius(0, 0, 9, 9),
            Child = fxColumnsGrid
        });

        card.Child = root;
        return card;
    }

    // --- Caja MIDI de Melodías integrada ---
    private void BuildMiniMidiGrid()
    {
        MidiBoxTracksGrid.Children.Clear();
        MidiBoxTracksGrid.ColumnDefinitions.Clear();
        MidiBoxTracksGrid.RowDefinitions.Clear();

        MidiBoxTracksGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(145) });
        for (int s = 0; s < 16; s++)
            MidiBoxTracksGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });

        for (int r = 0; r < 4; r++)
        {
            MidiBoxTracksGrid.RowDefinitions.Add(new RowDefinition { Height = new GridLength(28) });
            int rowIdx = r;
            var lbl = new TextBlock
            {
                Text = _miniTrackNames[rowIdx],
                FontSize = 11,
                FontFamily = new FontFamily("Consolas"),
                Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#CBD5E1")),
                VerticalAlignment = VerticalAlignment.Center
            };
            Grid.SetRow(lbl, rowIdx);
            Grid.SetColumn(lbl, 0);
            MidiBoxTracksGrid.Children.Add(lbl);

            for (int s = 0; s < 16; s++)
            {
                int stepIdx = s;
                var b = new Button
                {
                    Margin = new Thickness(stepIdx % 4 == 0 ? 4 : 1.5, 2, 1.5, 2),
                    BorderThickness = new Thickness(1),
                    Cursor = Cursors.Hand
                };
                b.Click += (_, _) =>
                {
                    _miniPattern[rowIdx, stepIdx] = !_miniPattern[rowIdx, stepIdx];
                    if (_miniPattern[rowIdx, stepIdx])
                        _audio.PlayNote(_miniTrackInsts[rowIdx], _miniTrackNotes[rowIdx], 0.7f, 0.45f);
                    RefreshMiniGridVisuals();
                };
                Grid.SetRow(b, rowIdx);
                Grid.SetColumn(b, stepIdx + 1);
                _miniStepButtons[rowIdx, stepIdx] = b;
                MidiBoxTracksGrid.Children.Add(b);
            }
        }
    }

    private void RefreshMiniGridVisuals()
    {
        var accent = new SolidColorBrush((Color)ColorConverter.ConvertFromString(_state.ActiveAccentHex));
        var offBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        var playBorder = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC"));
        var normalBorder = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));

        for (int r = 0; r < 4; r++)
        {
            for (int s = 0; s < 16; s++)
            {
                var btn = _miniStepButtons[r, s];
                if (btn == null) continue;
                bool on = _miniPattern[r, s];
                bool cur = _miniPlaying && s == _miniStep;
                btn.Background = on ? accent : offBg;
                btn.BorderBrush = cur ? playBorder : normalBorder;
            }
        }
    }

    private void OnMiniMidiTick(object? sender, EventArgs e)
    {
        for (int r = 0; r < 4; r++)
        {
            if (_miniPattern[r, _miniStep])
            {
                _audio.PlayNote(_miniTrackInsts[r], _miniTrackNotes[r], 0.65f, 0.35f);
                _bridge.SendMidiNote(5, _miniTrackNotes[r], 100);
            }
        }
        RefreshMiniGridVisuals();
        _miniStep = (_miniStep + 1) % 16;
    }

    private void OnMidiBoxPlayClick(object sender, RoutedEventArgs e)
    {
        _miniPlaying = !_miniPlaying;
        if (_miniPlaying)
        {
            _miniStep = 0;
            _miniTimer.Start();
            MidiBoxPlayBtn.Content = "■ Detener Loop";
        }
        else
        {
            _miniTimer.Stop();
            MidiBoxPlayBtn.Content = "▶ Reproducir Loop";
        }
        RefreshMiniGridVisuals();
    }

    private void OnMidiBoxToggleChanged(object sender, RoutedEventArgs e)
    {
        if (!IsLoaded) return;
        _state.ShowMidiBox = MidiBoxToggle.IsChecked == true;
        MidiBoxPanel.Visibility = _state.ShowMidiBox ? Visibility.Visible : Visibility.Collapsed;
    }

    // --- Botones de ventanas ---
    private void OnOpenPianoClick(object sender, RoutedEventArgs e)
    {
        if (_pianoWindow == null || !_pianoWindow.IsLoaded)
        {
            _pianoWindow = new PianoWindow(_state, _audio, _bridge) { Owner = this };
            _pianoWindow.Show();
        }
        else
        {
            _pianoWindow.Activate();
        }
    }

    private void OnOpenMidiClick(object sender, RoutedEventArgs e)
    {
        if (_midiWindow == null || !_midiWindow.IsLoaded)
        {
            _midiWindow = new MidiWindow(_state, _audio, _bridge) { Owner = this };
            _midiWindow.Show();
        }
        else
        {
            _midiWindow.Activate();
        }
    }

    private void OnOpenMicClick(object sender, RoutedEventArgs e)
    {
        if (_micWindow == null || !_micWindow.IsLoaded)
        {
            _micWindow = new MicWindow(_audio) { Owner = this };
            _micWindow.Show();
        }
        else
        {
            _micWindow.Activate();
        }
    }

    private void OnOpenConnectClick(object sender, RoutedEventArgs e)
    {
        var dlg = new ConnectDialog(_state, _bridge) { Owner = this };
        dlg.ShowDialog();
        RefreshAll();
    }

    private void OnOpenDemucsGlobalClick(object sender, RoutedEventArgs e) => OpenDemucsDialog("DECK A");

    private void OpenDemucsDialog(string deckName)
    {
        var dlg = new DemucsDialog(deckName) { Owner = this };
        dlg.ShowDialog();
    }

    private void OnOpenConfigClick(object sender, RoutedEventArgs e)
    {
        var dlg = new ConfigDialog(_state, _bridge) { Owner = this };
        dlg.ShowDialog();
        RefreshAll();
    }

    private void OnKillAllFxClick(object sender, RoutedEventArgs e)
    {
        _state.KillAllFx();
        FooterStatus.Text = "Todos los FX de los 6 Decks han sido apagados.";
    }
}
