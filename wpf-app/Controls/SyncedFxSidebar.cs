using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Media;
using FXStudioWpf.Models;
using FXStudioWpf.Services;

namespace FXStudioWpf.Controls;

/// <summary>
/// Panel lateral derecho de Efectos Sincronizados con perillas reales (%) compartido por Piano y MIDI.
/// </summary>
public sealed class SyncedFxSidebar : Border
{
    private readonly StudioState _state;
    private readonly VdjBridgeService _bridge;
    private readonly StackPanel _listPanel;
    private readonly TextBlock _deckBadge;
    private int _targetDeckId = 6;

    public int TargetDeckId
    {
        get => _targetDeckId;
        set
        {
            _targetDeckId = value;
            Rebuild();
        }
    }

    public SyncedFxSidebar(StudioState state, VdjBridgeService bridge, int initialDeckId)
    {
        _state = state;
        _bridge = bridge;
        _targetDeckId = initialDeckId;

        Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827"));
        BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));
        BorderThickness = new Thickness(1);
        CornerRadius = new CornerRadius(12);
        Padding = new Thickness(12);

        var root = new DockPanel { LastChildFill = true };

        var header = new DockPanel { Margin = new Thickness(0, 0, 0, 8) };
        var title = new TextBlock
        {
            Text = "EFECTOS SINCRONIZADOS",
            FontWeight = FontWeights.Bold,
            FontSize = 12,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC")),
            VerticalAlignment = VerticalAlignment.Center
        };
        _deckBadge = new TextBlock
        {
            FontFamily = new FontFamily("Consolas"),
            FontSize = 11,
            FontWeight = FontWeights.Bold,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8")),
            VerticalAlignment = VerticalAlignment.Center
        };
        DockPanel.SetDock(_deckBadge, Dock.Right);
        header.Children.Add(_deckBadge);
        header.Children.Add(title);
        DockPanel.SetDock(header, Dock.Top);
        root.Children.Add(header);

        var sep = new Border
        {
            Height = 1,
            Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#1E293B")),
            Margin = new Thickness(0, 0, 0, 8)
        };
        DockPanel.SetDock(sep, Dock.Top);
        root.Children.Add(sep);

        _listPanel = new StackPanel { Orientation = Orientation.Vertical };
        var scroller = new ScrollViewer
        {
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            Content = _listPanel
        };
        root.Children.Add(scroller);
        Child = root;

        _state.StateChanged += () => Dispatcher.Invoke(Rebuild);
        Rebuild();
    }

    public void Rebuild()
    {
        _listPanel.Children.Clear();
        var deck = _state.FindDeckById(_targetDeckId) ?? _state.Decks.First();
        _deckBadge.Text = deck.Name;
        _deckBadge.Foreground = deck.AccentBrush;

        // Show first 8 primary FX slots (columns 0..3, rows 0..1) plus any other active slots
        var slots = new List<FxSlotModel>();
        for (int c = 0; c < deck.FxMatrix.Length; c++)
            for (int r = 0; r < deck.FxMatrix[c].Length; r++)
                if (r < 2 || deck.FxMatrix[c][r].IsActive)
                    slots.Add(deck.FxMatrix[c][r]);

        foreach (var slot in slots)
        {
            var card = new Border
            {
                Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17")),
                BorderBrush = slot.IsActive
                    ? deck.AccentBrush
                    : new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155")),
                BorderThickness = new Thickness(slot.IsActive ? 1.5 : 1),
                CornerRadius = new CornerRadius(8),
                Margin = new Thickness(0, 0, 0, 6),
                Padding = new Thickness(8, 6, 8, 6)
            };

            var stack = new StackPanel();
            var topRow = new DockPanel();
            var toggleBtn = new Button
            {
                Content = slot.IsActive ? "ON" : "OFF",
                Padding = new Thickness(8, 2, 8, 2),
                FontSize = 10,
                FontWeight = FontWeights.Bold,
                Background = slot.IsActive
                    ? deck.AccentBrush
                    : new SolidColorBrush((Color)ColorConverter.ConvertFromString("#1E293B")),
                Foreground = slot.IsActive
                    ? new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617"))
                    : new SolidColorBrush((Color)ColorConverter.ConvertFromString("#CBD5E1")),
                BorderThickness = new Thickness(0),
                Cursor = System.Windows.Input.Cursors.Hand
            };
            toggleBtn.Click += (_, _) =>
            {
                slot.IsActive = !slot.IsActive;
                _bridge.SendDeckFx(deck.Id, slot.Name, slot.IsActive);
                _state.NotifyChanged();
            };
            DockPanel.SetDock(toggleBtn, Dock.Right);
            topRow.Children.Add(toggleBtn);
            topRow.Children.Add(new TextBlock
            {
                Text = slot.Name,
                FontSize = 12,
                FontWeight = FontWeights.SemiBold,
                Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC")),
                VerticalAlignment = VerticalAlignment.Center
            });
            stack.Children.Add(topRow);

            if (slot.IsActive)
            {
                var knobs = new UniformGrid
                {
                    Columns = slot.ParamNames.Length,
                    Margin = new Thickness(0, 6, 0, 0)
                };
                for (int k = 0; k < slot.ParamNames.Length; k++)
                {
                    int kIdx = k;
                    var knob = new RotaryKnob(slot.ParamNames[kIdx], slot.ParamValues[kIdx], deck.AccentColor, dialSize: 32);
                    knob.ValueChanged += v =>
                    {
                        slot.ParamValues[kIdx] = v;
                        _bridge.SendVdjCommand($"deck {deck.Id} effect_slider '{slot.Name}' {kIdx + 1} {v}%");
                    };
                    knobs.Children.Add(knob);
                }
                stack.Children.Add(knobs);
            }

            card.Child = stack;
            _listPanel.Children.Add(card);
        }
    }
}
