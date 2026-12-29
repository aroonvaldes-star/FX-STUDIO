using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using FXStudioWpf.Controls;
using FXStudioWpf.Models;
using FXStudioWpf.Services;

namespace FXStudioWpf.Views;

public partial class MicWindow : Window
{
    private readonly AudioEngineService _audio;
    private MicPresetModel _current;
    private bool _monitorOn = true;

    public MicWindow(AudioEngineService audio)
    {
        InitializeComponent();
        _audio = audio;

        // Daft Punk (Vocoder) preset por defecto
        _current = ClonePreset(StudioState.MicPresets[1]);

        foreach (var dev in AudioEngineService.GetMicDevices())
            MicDeviceCombo.Items.Add(dev);
        MicDeviceCombo.SelectedIndex = 0;

        UpdateMonitorButton();
        RenderPresets();
        RenderKnobs();

        _audio.MicLevelChanged += OnMicLevel;
        Closed += (_, _) =>
        {
            _audio.MicLevelChanged -= OnMicLevel;
            _audio.StopMic();
        };
    }

    private static MicPresetModel ClonePreset(MicPresetModel p) => new()
    {
        Id = p.Id,
        Name = p.Name,
        Description = p.Description,
        Gain = p.Gain,
        Mix = p.Mix,
        CarrierHz = p.CarrierHz,
        Drive = p.Drive,
        Echo = p.Echo,
        Reverb = p.Reverb,
        BandpassHz = p.BandpassHz,
        BandpassQ = p.BandpassQ,
        RingMod = p.RingMod
    };

    private void OnMicLevel(float level)
    {
        Dispatcher.BeginInvoke(() => VuBar.Value = Math.Clamp(level * 100.0, 0.0, 100.0));
    }

    private void RenderPresets()
    {
        PresetsGrid.Children.Clear();
        var activeBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#EC4899"));
        var cardBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        var border = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));

        foreach (var preset in StudioState.MicPresets)
        {
            bool active = _current.Id == preset.Id;
            var btn = new Button
            {
                Style = (Style)FindResource("DarkButtonStyle"),
                Margin = new Thickness(4),
                Padding = new Thickness(10, 10, 10, 10),
                Background = active ? new SolidColorBrush(Color.FromArgb(45, 236, 72, 153)) : cardBg,
                BorderBrush = active ? activeBrush : border,
                BorderThickness = new Thickness(active ? 2 : 1),
                HorizontalContentAlignment = HorizontalAlignment.Left,
                Content = new StackPanel
                {
                    Children =
                    {
                        new TextBlock
                        {
                            Text = preset.Name,
                            FontSize = 12,
                            FontWeight = FontWeights.Bold,
                            Foreground = active ? activeBrush : Brushes.White
                        },
                        new TextBlock
                        {
                            Text = preset.Description,
                            FontSize = 10.5,
                            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
                            Margin = new Thickness(0, 2, 0, 0)
                        }
                    }
                }
            };
            btn.Click += (_, _) =>
            {
                _current = ClonePreset(preset);
                _audio.UpdateMicParams(_current, _monitorOn);
                RenderPresets();
                RenderKnobs();
                MicStatusLabel.Text = $"Preset activo: {_current.Name} — {_current.Description}";
            };
            PresetsGrid.Children.Add(btn);
        }
    }

    private void RenderKnobs()
    {
        KnobsGrid.Children.Clear();
        var accent = (Color)ColorConverter.ConvertFromString("#EC4899");

        void AddKnob(string label, int val, int min, int max, int def, string suffix, Action<int> setter)
        {
            var k = new RotaryKnob(label, val, accent, min, max, def, suffix, dialSize: 48);
            k.ValueChanged += v =>
            {
                setter(v);
                _audio.UpdateMicParams(_current, _monitorOn);
            };
            KnobsGrid.Children.Add(k);
        }

        AddKnob("Gain", _current.Gain, 0, 100, 75, "%", v => _current.Gain = v);
        AddKnob("Mix FX", _current.Mix, 0, 100, 80, "%", v => _current.Mix = v);
        AddKnob("Carrier", _current.CarrierHz, 0, 500, 135, " Hz", v => _current.CarrierHz = v);
        AddKnob("Drive", _current.Drive, 0, 100, 20, "%", v => _current.Drive = v);
        AddKnob("Echo", _current.Echo, 0, 100, 25, "%", v => _current.Echo = v);
        AddKnob("Reverb", _current.Reverb, 0, 100, 25, "%", v => _current.Reverb = v);
    }

    private void UpdateMonitorButton()
    {
        MonitorToggleBtn.Content = _monitorOn ? "Monitor ON" : "Monitor OFF";
        MonitorToggleBtn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString(_monitorOn ? "#10B981" : "#0B0F17"));
        MonitorToggleBtn.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString(_monitorOn ? "#020617" : "#F8FAFC"));
    }

    private void OnMicToggleClick(object sender, RoutedEventArgs e)
    {
        if (_audio.IsMicActive)
        {
            _audio.StopMic();
            MicToggleBtn.Content = "Activar Micrófono";
            MicToggleBtn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#EC4899"));
            MicStatusLabel.Text = "Micrófono apagado.";
            return;
        }

        int devIdx = Math.Max(0, MicDeviceCombo.SelectedIndex);
        if (_audio.StartMic(devIdx, _current, _monitorOn, out var err))
        {
            MicToggleBtn.Content = "Detener Micrófono";
            MicToggleBtn.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#EF4444"));
            MicStatusLabel.Text = $"Micrófono ACTIVO · Preset: {_current.Name} (Monitor {(_monitorOn ? "ON" : "OFF")})";
        }
        else
        {
            MicStatusLabel.Text = $"No se pudo abrir el micrófono: {err}";
        }
    }

    private void OnMonitorToggleClick(object sender, RoutedEventArgs e)
    {
        _monitorOn = !_monitorOn;
        UpdateMonitorButton();
        _audio.UpdateMicParams(_current, _monitorOn);
    }
}
