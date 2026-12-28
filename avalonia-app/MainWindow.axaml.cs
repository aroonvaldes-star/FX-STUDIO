using System.Diagnostics;
using Avalonia.Controls;
using Avalonia.Interactivity;

namespace FXStudioAvalonia;

public partial class MainWindow : Window
{
    private const string BaseUrl = "http://127.0.0.1:8770";

    public MainWindow()
    {
        InitializeComponent();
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
            var script = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "../../../../iniciar_panel_vdj.py"));
            if (!File.Exists(script))
            {
                script = "/home/aroonvaldes/Escritorio/FX studio/PanelFX/PanelFX-dev/iniciar_panel_vdj.py";
            }
            Process.Start(new ProcessStartInfo("python3", $"\"{script}\" --port 8770 --no-browser")
            {
                UseShellExecute = false,
                CreateNoWindow = true
            });
            StatusText.Text = "Puente Python iniciado en http://127.0.0.1:8770";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Error al iniciar puente: {ex.Message}";
        }
    }

    private void OnOpenStudio(object? sender, RoutedEventArgs e) => OpenUrl("/studio");
    private void OnOpenPiano(object? sender, RoutedEventArgs e) => OpenUrl("/piano");
    private void OnOpenMidi(object? sender, RoutedEventArgs e) => OpenUrl("/midi");
    private void OnOpenMic(object? sender, RoutedEventArgs e) => OpenUrl("/mic");
    private void OnOpenClassic(object? sender, RoutedEventArgs e) => OpenUrl("/panel_efectos_dj.html");
}
