using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Windows;
using System.Windows.Media;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.Wpf;

namespace FXStudioWPF;

public partial class MainWindow : Window
{
    private const int Port = 8770;
    private const string VirtualHost = "fxstudio.local";
    private static readonly string StudioUrl = $"http://127.0.0.1:{Port}/studio";
    private Process? _bridgeProcess;
    private readonly string _distFolder;

    public MainWindow()
    {
        InitializeComponent();
        _distFolder = Path.Combine(AppContext.BaseDirectory, "dist");
        Loaded += OnWindowLoaded;
        Closed += OnWindowClosed;
    }

    private async void OnWindowLoaded(object sender, RoutedEventArgs e)
    {
        await EnsurePythonBridgeAsync();
        await StudioWebView.EnsureCoreWebView2Async();

        var core = StudioWebView.CoreWebView2;
        core.Settings.AreDevToolsEnabled = true;
        core.Settings.IsStatusBarEnabled = false;

        if (Directory.Exists(_distFolder))
        {
            core.SetVirtualHostNameToFolderMapping(
                VirtualHost,
                _distFolder,
                CoreWebView2HostResourceAccessKind.Allow);
        }

        // Abrir Piano, MIDI, Micrófono FX y Clásico VDJ en ventanas WPF nativas separadas
        core.NewWindowRequested += (s, args) =>
        {
            args.Handled = true;
            var targetUri = args.Uri;
            var childTitle = targetUri.Contains("piano") ? "FX Studio — Piano + Samples + Editor"
                : targetUri.Contains("midi") ? "FX Studio — MIDI C1–C6"
                : targetUri.Contains("mic") ? "FX Studio — Micrófono FX"
                : "FX Studio — Panel Clásico VirtualDJ";

            var childWin = CreateChildWebWindow(childTitle, targetUri);
            childWin.Show();
        };

        if (await IsServerReadyAsync())
        {
            StudioWebView.Source = new Uri(StudioUrl);
        }
        else if (File.Exists(Path.Combine(_distFolder, "panel_fx_studio.html")))
        {
            StudioWebView.Source = new Uri($"https://{VirtualHost}/panel_fx_studio.html");
        }
        else
        {
            StudioWebView.NavigateToString(
                "<body style='background:#0b0f17;color:#f8fafc;font-family:sans-serif;padding:24px'>" +
                "<h2>FX Studio</h2><p>No se encontró dist/panel_fx_studio.html ni el puente en http://127.0.0.1:8770.</p></body>");
        }
    }

    private Window CreateChildWebWindow(string title, string uri)
    {
        var wv = new WebView2();
        var win = new Window
        {
            Title = title,
            Width = 1260,
            Height = 820,
            Background = new SolidColorBrush(Color.FromRgb(11, 15, 23)),
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            Owner = this,
            Content = wv
        };

        win.Loaded += async (_, _) =>
        {
            await wv.EnsureCoreWebView2Async();
            if (Directory.Exists(_distFolder))
            {
                wv.CoreWebView2.SetVirtualHostNameToFolderMapping(
                    VirtualHost,
                    _distFolder,
                    CoreWebView2HostResourceAccessKind.Allow);
            }
            wv.Source = new Uri(uri);
        };
        return win;
    }

    private async Task<bool> IsServerReadyAsync()
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromMilliseconds(500) };
            var resp = await http.GetAsync(StudioUrl);
            return resp.IsSuccessStatusCode;
        }
        catch
        {
            return false;
        }
    }

    private async Task EnsurePythonBridgeAsync()
    {
        if (await IsServerReadyAsync()) return;

        var candidates = new[]
        {
            Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "PanelFX", "iniciar_panel_vdj.py")),
            Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "PanelFX", "iniciar_panel_vdj.py")),
        };
        var script = candidates.FirstOrDefault(File.Exists);
        if (script == null) return;

        try
        {
            _bridgeProcess = Process.Start(new ProcessStartInfo("python", $"\"{script}\" --port {Port} --no-browser")
            {
                UseShellExecute = false,
                CreateNoWindow = true,
                WorkingDirectory = Path.GetDirectoryName(script) ?? AppContext.BaseDirectory
            });
            for (var i = 0; i < 12; i++)
            {
                if (await IsServerReadyAsync()) break;
                await Task.Delay(250);
            }
        }
        catch
        {
            // Funciona 100% offline con https://fxstudio.local/ mapeado a dist/
        }
    }

    private void OnWindowClosed(object? sender, EventArgs e)
    {
        try
        {
            if (_bridgeProcess is { HasExited: false })
            {
                _bridgeProcess.Kill(true);
            }
        }
        catch
        {
            // Ignorar al cerrar
        }
    }
}
