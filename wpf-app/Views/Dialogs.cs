using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using FXStudioWpf.Models;
using FXStudioWpf.Services;
using Microsoft.Win32;

namespace FXStudioWpf.Views;

/// <summary>Diálogo nativo para conectar VirtualDJ (127.0.0.1:8088) y Mixxx MIDI.</summary>
public sealed class ConnectDialog : Window
{
    public ConnectDialog(StudioState state, VdjBridgeService bridge)
    {
        Title = "Conectar VirtualDJ / Mixxx";
        Width = 500;
        Height = 320;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        ResizeMode = ResizeMode.NoResize;
        Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        Foreground = Brushes.White;

        var stack = new StackPanel { Margin = new Thickness(18) };
        stack.Children.Add(new TextBlock
        {
            Text = "CONEXIÓN VIRTUALDJ (NETWORK CONTROL) Y MIXXX MIDI",
            FontWeight = FontWeights.Bold,
            FontSize = 13,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8")),
            Margin = new Thickness(0, 0, 0, 12)
        });

        var epRow = new DockPanel { Margin = new Thickness(0, 0, 0, 10) };
        epRow.Children.Add(new TextBlock
        {
            Text = "Endpoint VDJ:",
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(0, 0, 8, 0),
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#CBD5E1"))
        });
        var epBox = new TextBox
        {
            Text = bridge.Endpoint,
            Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827")),
            Foreground = Brushes.White,
            BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155")),
            Padding = new Thickness(8, 5, 8, 5),
            FontFamily = new FontFamily("Consolas")
        };
        epRow.Children.Add(epBox);
        stack.Children.Add(epRow);

        var statusBox = new TextBlock
        {
            Text = bridge.IsVdjConnected
                ? $"Conectado a {bridge.Endpoint}"
                : "Pulsa 'Probar conexión VirtualDJ' para verificar PanelFXBridge / Network Control.",
            TextWrapping = TextWrapping.Wrap,
            FontFamily = new FontFamily("Consolas"),
            FontSize = 11,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
            Margin = new Thickness(0, 6, 0, 14)
        };

        var btnRow = new WrapPanel { Margin = new Thickness(0, 0, 0, 10) };
        var vdjBtn = new Button
        {
            Content = "Probar conexión VirtualDJ",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8")),
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617")),
            BorderThickness = new Thickness(0),
            FontWeight = FontWeights.Bold,
            Margin = new Thickness(0, 0, 8, 6)
        };
        vdjBtn.Click += async (_, _) =>
        {
            bridge.Endpoint = epBox.Text.Trim();
            state.VdjEndpoint = bridge.Endpoint;
            statusBox.Text = "Conectando con VirtualDJ…";
            var (ok, msg) = await bridge.PingVirtualDjAsync();
            state.VdjConnected = ok;
            statusBox.Text = msg;
            statusBox.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString(ok ? "#10B981" : "#F59E0B"));
        };

        var mixxxBtn = new Button
        {
            Content = "Detectar puertos Mixxx MIDI",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            Margin = new Thickness(0, 0, 8, 6)
        };
        mixxxBtn.Click += (_, _) =>
        {
            var outs = VdjBridgeService.GetMidiOutDevices();
            if (outs.Count == 0)
            {
                statusBox.Text = "No se detectaron puertos MIDI OUT (instala loopMIDI con puerto 'FX MASTER' para Mixxx).";
                statusBox.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F59E0B"));
            }
            else
            {
                bridge.OpenMidiOut(0, out var st);
                statusBox.Text = $"{st} · {outs.Count} puerto(s) MIDI OUT detectados.";
                statusBox.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#10B981"));
            }
        };

        btnRow.Children.Add(vdjBtn);
        btnRow.Children.Add(mixxxBtn);
        stack.Children.Add(btnRow);
        stack.Children.Add(statusBox);

        var closeBtn = new Button
        {
            Content = "Cerrar",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            HorizontalAlignment = HorizontalAlignment.Right,
            Width = 90
        };
        closeBtn.Click += (_, _) => Close();
        stack.Children.Add(closeBtn);

        Content = stack;
    }
}

/// <summary>Diálogo nativo para separación Demucs (5 Stems: VOZ, INST, BASS, KICK, HAT).</summary>
public sealed class DemucsDialog : Window
{
    public DemucsDialog(string deckName)
    {
        Title = $"Demucs 5 Stems — {deckName}";
        Width = 560;
        Height = 360;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        ResizeMode = ResizeMode.NoResize;
        Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        Foreground = Brushes.White;

        var stack = new StackPanel { Margin = new Thickness(18) };
        stack.Children.Add(new TextBlock
        {
            Text = $"SEPARADOR DEMUCS 5 STEMS · {deckName}",
            FontWeight = FontWeights.Bold,
            FontSize = 13,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8")),
            Margin = new Thickness(0, 0, 0, 8)
        });
        stack.Children.Add(new TextBlock
        {
            Text = "Separa cualquier canción (MP3/WAV/FLAC) en 5 pistas independientes: VOZ, INST, BASS, KICK (<=200 Hz) y HAT (>200 Hz).",
            TextWrapping = TextWrapping.Wrap,
            FontSize = 11.5,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#CBD5E1")),
            Margin = new Thickness(0, 0, 0, 12)
        });

        string? selectedTrack = null;
        var fileLabel = new TextBlock
        {
            Text = "Ningún archivo seleccionado.",
            FontFamily = new FontFamily("Consolas"),
            FontSize = 11,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
            Margin = new Thickness(0, 0, 0, 10)
        };

        var outputBox = new TextBox
        {
            IsReadOnly = true,
            AcceptsReturn = true,
            Height = 135,
            Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#111827")),
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#10B981")),
            BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155")),
            FontFamily = new FontFamily("Consolas"),
            FontSize = 11,
            Padding = new Thickness(8),
            Text = "Listo para separar 5 stems (htdemucs_ft):\n • 01_voz.wav\n • 02_inst.wav\n • 03_bass.wav\n • 04_kick.wav (<=200 Hz)\n • 05_hat.wav (>200 Hz)"
        };

        var btnRow = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 0, 0, 10) };
        var pickBtn = new Button
        {
            Content = "Elegir canción…",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            Margin = new Thickness(0, 0, 8, 0)
        };
        pickBtn.Click += (_, _) =>
        {
            var ofd = new OpenFileDialog { Filter = "Audio (*.mp3;*.wav;*.flac;*.ogg)|*.mp3;*.wav;*.flac;*.ogg|Todos (*.*)|*.*" };
            if (ofd.ShowDialog() == true)
            {
                selectedTrack = ofd.FileName;
                fileLabel.Text = selectedTrack;
            }
        };

        var runBtn = new Button
        {
            Content = "Separar en 5 Stems",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8")),
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#020617")),
            BorderThickness = new Thickness(0),
            FontWeight = FontWeights.Bold
        };
        runBtn.Click += (_, _) =>
        {
            if (string.IsNullOrWhiteSpace(selectedTrack))
            {
                outputBox.Text = "Selecciona primero una canción para ejecutar Demucs.";
                return;
            }
            var scriptPath = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "scripts", "run_stems.py"));
            if (File.Exists(scriptPath))
            {
                try
                {
                    Process.Start(new ProcessStartInfo("python", $"\"{scriptPath}\" \"{selectedTrack}\"")
                    {
                        UseShellExecute = false,
                        CreateNoWindow = false
                    });
                    outputBox.Text = $"Ejecutando Demucs con scripts/run_stems.py sobre:\n{selectedTrack}";
                    return;
                }
                catch { }
            }
            string trackName = Path.GetFileNameWithoutExtension(selectedTrack);
            outputBox.Text =
                $"Plan de separación listo para '{trackName}' (requiere Python + demucs en PATH):\n" +
                $"VOZ  · stems/{trackName}/01_voz.wav\n" +
                $"INST · stems/{trackName}/02_inst.wav\n" +
                $"BASS · stems/{trackName}/03_bass.wav\n" +
                $"KICK · stems/{trackName}/04_kick.wav (<=200 Hz)\n" +
                $"HAT  · stems/{trackName}/05_hat.wav (>200 Hz)";
        };

        btnRow.Children.Add(pickBtn);
        btnRow.Children.Add(runBtn);

        stack.Children.Add(btnRow);
        stack.Children.Add(fileLabel);
        stack.Children.Add(outputBox);

        var closeBtn = new Button
        {
            Content = "Cerrar",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            HorizontalAlignment = HorizontalAlignment.Right,
            Margin = new Thickness(0, 10, 0, 0),
            Width = 90
        };
        closeBtn.Click += (_, _) => Close();
        stack.Children.Add(closeBtn);

        Content = stack;
    }
}

/// <summary>Diálogo nativo de Configuración (Post-Fader, OBS, Exportar/Importar JSON, Reset).</summary>
public sealed class ConfigDialog : Window
{
    public ConfigDialog(StudioState state, VdjBridgeService bridge)
    {
        Title = "Configuración — FX Studio WPF";
        Width = 480;
        Height = 350;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        ResizeMode = ResizeMode.NoResize;
        Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));
        Foreground = Brushes.White;

        var stack = new StackPanel { Margin = new Thickness(18) };
        stack.Children.Add(new TextBlock
        {
            Text = "CONFIGURACIÓN GENERAL",
            FontWeight = FontWeights.Bold,
            FontSize = 13,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8")),
            Margin = new Thickness(0, 0, 0, 12)
        });

        var postFaderChk = new CheckBox { Content = "Post-Fader FX activo", IsChecked = state.PostFader, Margin = new Thickness(0, 0, 0, 8) };
        postFaderChk.Checked += (_, _) => state.PostFader = true;
        postFaderChk.Unchecked += (_, _) => state.PostFader = false;

        var obsChk = new CheckBox { Content = "Modo Overlay OBS (siempre visible arriba)", IsChecked = state.ObsOverlayMode, Margin = new Thickness(0, 0, 0, 8) };
        obsChk.Checked += (_, _) => { state.ObsOverlayMode = true; if (Owner != null) Owner.Topmost = true; };
        obsChk.Unchecked += (_, _) => { state.ObsOverlayMode = false; if (Owner != null) Owner.Topmost = false; };

        var midiBoxChk = new CheckBox { Content = "Mostrar Caja MIDI de Melodías", IsChecked = state.ShowMidiBox, Margin = new Thickness(0, 0, 0, 14) };
        midiBoxChk.Checked += (_, _) => { state.ShowMidiBox = true; state.NotifyChanged(); };
        midiBoxChk.Unchecked += (_, _) => { state.ShowMidiBox = false; state.NotifyChanged(); };

        stack.Children.Add(postFaderChk);
        stack.Children.Add(obsChk);
        stack.Children.Add(midiBoxChk);

        var statusLbl = new TextBlock
        {
            Text = "Puedes exportar o importar tus ajustes de Decks, EQ y FX en JSON.",
            FontFamily = new FontFamily("Consolas"),
            FontSize = 11,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
            TextWrapping = TextWrapping.Wrap,
            Margin = new Thickness(0, 0, 0, 12)
        };

        var actions = new WrapPanel { Margin = new Thickness(0, 0, 0, 12) };
        var exportBtn = new Button
        {
            Content = "Exportar Preset JSON",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            Margin = new Thickness(0, 0, 8, 6)
        };
        exportBtn.Click += (_, _) =>
        {
            var sfd = new SaveFileDialog { Filter = "JSON (*.json)|*.json", FileName = "fxstudio_preset.json" };
            if (sfd.ShowDialog() != true) return;
            var json = JsonSerializer.Serialize(new
            {
                state.VisibleDecks,
                state.ActiveAccentName,
                state.PostFader,
                state.ShowMidiBox,
                Decks = state.Decks.Select(d => new { d.Id, d.Name, d.Bpm, d.EqLow, d.EqMid, d.EqHigh, d.FxVolume })
            }, new JsonSerializerOptions { WriteIndented = true });
            File.WriteAllText(sfd.FileName, json);
            statusLbl.Text = $"Preset exportado en: {sfd.FileName}";
        };

        var resetEqBtn = new Button
        {
            Content = "Centrar todos los EQ (50%)",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            Margin = new Thickness(0, 0, 8, 6)
        };
        resetEqBtn.Click += (_, _) =>
        {
            foreach (var d in state.Decks) { d.EqLow = 50; d.EqMid = 50; d.EqHigh = 50; }
            state.NotifyChanged();
            statusLbl.Text = "Todos los EQ de los 6 Decks centrados al 50%.";
        };

        var killFxBtn = new Button
        {
            Content = "Apagar todos los FX",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#EF4444")),
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#EF4444")),
            Margin = new Thickness(0, 0, 8, 6)
        };
        killFxBtn.Click += (_, _) =>
        {
            state.KillAllFx();
            statusLbl.Text = "Todos los efectos apagados.";
        };

        actions.Children.Add(exportBtn);
        actions.Children.Add(resetEqBtn);
        actions.Children.Add(killFxBtn);
        stack.Children.Add(actions);
        stack.Children.Add(statusLbl);

        var closeBtn = new Button
        {
            Content = "Cerrar",
            Style = (Style)Application.Current.FindResource("DarkButtonStyle"),
            HorizontalAlignment = HorizontalAlignment.Right,
            Width = 90
        };
        closeBtn.Click += (_, _) => Close();
        stack.Children.Add(closeBtn);

        Content = stack;
    }
}
