using System.Windows;
using FXStudioWpf.Models;
using FXStudioWpf.Services;
using FXStudioWpf.Views;

namespace FXStudioWpf;

public partial class App : Application
{
    public StudioState StudioState { get; } = new();
    public AudioEngineService AudioEngine { get; } = new();
    public VdjBridgeService VdjBridge { get; } = new();

    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);
        var main = new MainWindow(StudioState, AudioEngine, VdjBridge);
        MainWindow = main;
        main.Show();
    }

    protected override void OnExit(ExitEventArgs e)
    {
        VdjBridge.Dispose();
        AudioEngine.Dispose();
        base.OnExit(e);
    }
}
