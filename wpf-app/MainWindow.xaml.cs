using System.Diagnostics;
using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Windows;
using System.Windows.Media;
using FXStudioWPF.Sync;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.Wpf;

namespace FXStudioWPF;

public partial class MainWindow : Window
{
    private const int Port = 8770;
    private const string VirtualHost = "fxstudio.local";
    private const string SyncInstanceName = "FXStudio_6Decks";
    private static readonly string StudioUrl = $"http://127.0.0.1:{Port}/studio";
    private static readonly HttpClient SharedHttp = new() { Timeout = TimeSpan.FromMilliseconds(500) };

    private Process? _bridgeProcess;
    private SyncManager? _syncManager;
    private readonly string _distFolder;
    private CoreWebView2Environment? _webViewEnv;
    private readonly List<Window> _childWindows = new();

    public MainWindow()
    {
        InitializeComponent();
        Title = "FX Studio — 6 Decks · Demucs IA · Versión Final";
        _distFolder = Path.Combine(AppContext.BaseDirectory, "dist");
        Loaded += OnWindowLoaded;
        Closed += OnWindowClosed;
    }

    private async void OnWindowLoaded(object sender, RoutedEventArgs e)
    {
        InitializeSyncManager();
        await EnsurePythonBridgeAsync();

        var userDataDir = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "FXStudio6Decks",
            "WebView2");
        Directory.CreateDirectory(userDataDir);
        var envOptions = new CoreWebView2EnvironmentOptions(
            "--renderer-process-limit=2 --js-flags=--max-old-space-size=256 --disable-gpu-shader-disk-cache --disable-background-networking --disable-component-update");
        _webViewEnv = await CoreWebView2Environment.CreateAsync(null, userDataDir, envOptions);
        await StudioWebView.EnsureCoreWebView2Async(_webViewEnv);

        ConfigureCoreWebView(StudioWebView.CoreWebView2);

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
                "<h2>FX Studio 6 Decks</h2><p>No se encontró dist/panel_fx_studio.html ni el puente en http://127.0.0.1:8770.</p></body>");
        }
    }

    private void InitializeSyncManager()
    {
        try
        {
            _syncManager = new SyncManager(SyncInstanceName);
            _syncManager.CommandReceived += OnMmfCommandReceived;
            _syncManager.DecksStateChanged += OnMmfDecksStateChanged;
        }
        catch
        {
            // Continuar sin MMF si el entorno restringe objetos nombrados de sesión
            _syncManager = null;
        }
    }

    private void OnMmfCommandReceived(MemoryMappedFileSync.SyncCommand command)
    {
        PostSyncEventToWebView("mmf_command", command);
    }

    private void OnMmfDecksStateChanged(List<MemoryMappedFileSync.DeckState> decks)
    {
        PostSyncEventToWebView("mmf_decks", decks);
    }

    private void PostSyncEventToWebView(string eventType, object payload)
    {
        try
        {
            var json = JsonSerializer.Serialize(new { type = eventType, payload });
            _ = Dispatcher.InvokeAsync(() =>
            {
                try
                {
                    StudioWebView.CoreWebView2?.PostWebMessageAsJson(json);
                }
                catch
                {
                }
            });
        }
        catch
        {
        }
    }

    private void HandleWebSyncMessage(string rawJson)
    {
        if (_syncManager == null || string.IsNullOrWhiteSpace(rawJson)) return;
        try
        {
            using var doc = JsonDocument.Parse(rawJson);
            if (!doc.RootElement.TryGetProperty("type", out var typeProp)) return;
            var msgType = typeProp.GetString();
            if (msgType == "mmf_set_playing" &&
                doc.RootElement.TryGetProperty("deckId", out var deckProp) &&
                doc.RootElement.TryGetProperty("playing", out var playingProp))
            {
                var deckId = deckProp.GetString();
                if (!string.IsNullOrEmpty(deckId))
                {
                    _syncManager.SetDeckPlaying(deckId, playingProp.GetBoolean());
                }
            }
            else if (msgType == "mmf_set_volume" &&
                     doc.RootElement.TryGetProperty("deckId", out var volDeckProp) &&
                     doc.RootElement.TryGetProperty("volume", out var volProp))
            {
                var deckId = volDeckProp.GetString();
                if (!string.IsNullOrEmpty(deckId))
                {
                    _syncManager.SetDeckVolume(deckId, volProp.GetDouble());
                }
            }
            else if (msgType == "mmf_request_state")
            {
                PostSyncEventToWebView("mmf_decks", _syncManager.GetAllDecksState());
            }
        }
        catch
        {
            // Ignorar mensajes que no pertenezcan al canal MMF
        }
    }

    private void ConfigureCoreWebView(CoreWebView2 core)
    {
        core.Settings.AreDevToolsEnabled = false;
        core.Settings.IsStatusBarEnabled = false;

        if (Directory.Exists(_distFolder))
        {
            core.SetVirtualHostNameToFolderMapping(
                VirtualHost,
                _distFolder,
                CoreWebView2HostResourceAccessKind.Allow);
        }

        core.WebMessageReceived += (_, msgArgs) =>
        {
            try
            {
                HandleWebSyncMessage(msgArgs.WebMessageAsJson);
            }
            catch
            {
            }
        };

        // Conceder automáticamente micrófono, MIDI y portapapeles para orígenes locales
        core.PermissionRequested += (_, permArgs) =>
        {
            if (permArgs.Uri.StartsWith("http://127.0.0.1", StringComparison.OrdinalIgnoreCase) ||
                permArgs.Uri.StartsWith("http://localhost", StringComparison.OrdinalIgnoreCase) ||
                permArgs.Uri.StartsWith($"https://{VirtualHost}", StringComparison.OrdinalIgnoreCase))
            {
                permArgs.State = CoreWebView2PermissionState.Allow;
            }
        };

        // Abrir pestañas internas como ventanas WPF nativas y enlaces externos (descargas GitHub) en el navegador del sistema
        core.NewWindowRequested += async (_, args) =>
        {
            var deferral = args.GetDeferral();
            try
            {
                args.Handled = true;
                var targetUri = args.Uri ?? "";
                var isLocal =
                    targetUri.StartsWith("http://127.0.0.1", StringComparison.OrdinalIgnoreCase) ||
                    targetUri.StartsWith("http://localhost", StringComparison.OrdinalIgnoreCase) ||
                    targetUri.StartsWith($"https://{VirtualHost}", StringComparison.OrdinalIgnoreCase);

                if (!isLocal && (targetUri.StartsWith("https://", StringComparison.OrdinalIgnoreCase) || targetUri.StartsWith("http://", StringComparison.OrdinalIgnoreCase)))
                {
                    Process.Start(new ProcessStartInfo(targetUri) { UseShellExecute = true });
                    return;
                }

                var (childTitle, w, h) = ResolveChildWindowMeta(targetUri);

                var wv = new WebView2();
                var win = new Window
                {
                    Title = childTitle,
                    Width = w,
                    Height = h,
                    Background = new SolidColorBrush(Color.FromRgb(11, 15, 23)),
                    WindowStartupLocation = WindowStartupLocation.CenterOwner,
                    Owner = this,
                    Content = wv
                };
                _childWindows.Add(win);
                win.Closed += (_, _) =>
                {
                    _childWindows.Remove(win);
                    try
                    {
                        win.Content = null;
                        wv.Dispose();
                    }
                    catch { }
                };
                win.Show();

                await wv.EnsureCoreWebView2Async(_webViewEnv);
                ConfigureCoreWebView(wv.CoreWebView2);
                args.NewWindow = wv.CoreWebView2;
            }
            catch
            {
                // Ignorar errores de apertura cancelada
            }
            finally
            {
                deferral.Complete();
            }
        };
    }

    private static (string title, double width, double height) ResolveChildWindowMeta(string uri)
    {
        var low = uri.ToLowerInvariant();
        if (low.Contains("piano")) return ("FX Studio — Piano + Samples + Editor", 1320, 860);
        if (low.Contains("midi")) return ("FX Studio — MIDI C1–C6 (Deck 5)", 1320, 860);
        if (low.Contains("microfono") || low.Contains("/mic")) return ("FX Studio — Micrófono FX en Vivo", 920, 680);
        if (low.Contains("demucs")) return ("FX Studio — Demucs IA (5 Stems)", 1280, 860);
        if (low.Contains("conectar")) return ("FX Studio — Conectar VirtualDJ / Mixxx / Android", 980, 720);
        if (low.Contains("barra")) return ("FX Studio — Barra Superior / Master", 960, 640);
        if (low.Contains("config")) return ("FX Studio — Configuración (6 Decks)", 980, 740);
        if (low.Contains("phone")) return ("FX Studio — Phone Live", 460, 820);
        return ("FX Studio — Panel Clásico VirtualDJ", 1380, 880);
    }

    private static async Task<bool> IsServerReadyAsync()
    {
        try
        {
            using var resp = await SharedHttp.GetAsync(StudioUrl);
            return resp.IsSuccessStatusCode;
        }
        catch
        {
            return false;
        }
    }

    private static void StopProcessSafe(ref Process? process)
    {
        if (process == null) return;
        try
        {
            if (!process.HasExited)
            {
                process.Kill(true);
            }
        }
        catch
        {
        }
        finally
        {
            try { process.Dispose(); } catch { }
            process = null;
        }
    }

    private async Task EnsurePythonBridgeAsync()
    {
        if (await IsServerReadyAsync()) return;

        var candidates = new[]
        {
            Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "PanelFX", "iniciar_panel_vdj.py")),
            Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "iniciar_panel_vdj.py")),
            Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "PanelFX", "iniciar_panel_vdj.py")),
        };
        var script = candidates.FirstOrDefault(File.Exists);
        if (script == null) return;

        foreach (var py in new[] { "python", "py" })
        {
            try
            {
                var argLine = py == "py"
                    ? $"-3 \"{script}\" --port {Port} --no-browser --no-auto-stems"
                    : $"\"{script}\" --port {Port} --no-browser --no-auto-stems";
                _bridgeProcess = Process.Start(new ProcessStartInfo(py, argLine)
                {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    WorkingDirectory = Path.GetDirectoryName(script) ?? AppContext.BaseDirectory
                });
                for (var i = 0; i < 16; i++)
                {
                    if (await IsServerReadyAsync()) return;
                    if (_bridgeProcess is { HasExited: true }) break;
                    await Task.Delay(250);
                }

                // Cerrar intento fallido para evitar procesos Python huérfanos antes de probar el siguiente intérprete
                StopProcessSafe(ref _bridgeProcess);
            }
            catch
            {
                StopProcessSafe(ref _bridgeProcess);
            }
        }
    }

    private void OnWindowClosed(object? sender, EventArgs e)
    {
        foreach (var child in _childWindows.ToArray())
        {
            try { child.Close(); } catch { }
        }

        if (_syncManager != null)
        {
            _syncManager.CommandReceived -= OnMmfCommandReceived;
            _syncManager.DecksStateChanged -= OnMmfDecksStateChanged;
            try { _syncManager.Dispose(); } catch { }
            _syncManager = null;
        }

        try { StudioWebView.Dispose(); } catch { }
        StopProcessSafe(ref _bridgeProcess);
    }
}
