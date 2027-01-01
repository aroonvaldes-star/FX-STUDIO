using System.Diagnostics;
using System.Runtime.InteropServices;
using Avalonia.Controls;
using Avalonia.Interactivity;

namespace FXStudioAvalonia;

public partial class MainWindow : Window
{
    private const string BaseUrl = "http://127.0.0.1:8770";
    private Process? _bridgeProcess;

    public MainWindow()
    {
        InitializeComponent();
        Closed += OnWindowClosed;
    }

    private void OpenUrl(string path)
    {
        var url = $"{BaseUrl}{path}";
        try
        {
            Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
            StatusText.Text = $"Abriendo: {url}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"No se pudo abrir {url}: {ex.Message}";
        }
    }

    private void OnStartBridgeClick(object? sender, RoutedEventArgs e)
    {
        try
        {
            if (_bridgeProcess is { HasExited: false })
            {
                StatusText.Text = "El puente Python + Demucs ya está activo en http://127.0.0.1:8770";
                return;
            }

            var candidates = new[]
            {
                Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "PanelFX", "iniciar_panel_vdj.py")),
                Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "PanelFX", "iniciar_panel_vdj.py")),
                Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "PanelFX", "iniciar_panel_vdj.py")),
            };
            var script = candidates.FirstOrDefault(File.Exists);
            if (script == null)
            {
                StatusText.Text = "No se encontró PanelFX/iniciar_panel_vdj.py";
                return;
            }

            var interpreters = RuntimeInformation.IsOSPlatform(OSPlatform.Windows)
                ? new[] { ("python", $"\"{script}\" --port 8770 --no-browser --no-auto-stems"), ("py", $"-3 \"{script}\" --port 8770 --no-browser --no-auto-stems") }
                : new[] { ("python3", $"\"{script}\" --port 8770 --no-browser --no-auto-stems"), ("python", $"\"{script}\" --port 8770 --no-browser --no-auto-stems") };

            Exception? lastError = null;
            foreach (var (exe, args) in interpreters)
            {
                try
                {
                    _bridgeProcess = Process.Start(new ProcessStartInfo(exe, args)
                    {
                        UseShellExecute = false,
                        CreateNoWindow = true,
                        WorkingDirectory = Path.GetDirectoryName(script) ?? AppContext.BaseDirectory
                    });
                    if (_bridgeProcess != null)
                    {
                        StatusText.Text = "Puente Python + Demucs iniciado en http://127.0.0.1:8770";
                        return;
                    }
                }
                catch (Exception ex)
                {
                    lastError = ex;
                }
            }

            StatusText.Text = $"Error al iniciar puente: {lastError?.Message ?? "Python no encontrado"}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Error al iniciar puente: {ex.Message}";
        }
    }

    private void OnWindowClosed(object? sender, EventArgs e)
    {
        if (_bridgeProcess == null) return;
        try
        {
            if (!_bridgeProcess.HasExited)
            {
                _bridgeProcess.Kill(true);
            }
        }
        catch
        {
        }
        finally
        {
            try { _bridgeProcess.Dispose(); } catch { }
            _bridgeProcess = null;
        }
    }

    private void OnOpenStudio(object? sender, RoutedEventArgs e) => OpenUrl("/studio");
    private void OnOpenPiano(object? sender, RoutedEventArgs e) => OpenUrl("/piano");
    private void OnOpenMidi(object? sender, RoutedEventArgs e) => OpenUrl("/midi");
    private void OnOpenMic(object? sender, RoutedEventArgs e) => OpenUrl("/mic");
    private void OnOpenDemucs(object? sender, RoutedEventArgs e) => OpenUrl("/demucs");
    private void OnOpenStream(object? sender, RoutedEventArgs e) => OpenUrl("/stream");
    private void OnOpenConnect(object? sender, RoutedEventArgs e) => OpenUrl("/conectar");
    private void OnOpenBarra(object? sender, RoutedEventArgs e) => OpenUrl("/barra");
    private void OnOpenConfig(object? sender, RoutedEventArgs e) => OpenUrl("/config");
    private void OnOpenClassic(object? sender, RoutedEventArgs e) => OpenUrl("/panel_efectos_dj.html");
}
