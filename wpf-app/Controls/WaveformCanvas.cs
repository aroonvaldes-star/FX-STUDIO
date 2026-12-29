using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;

namespace FXStudioWpf.Controls;

/// <summary>
/// Editor visual de forma de onda con marcadores interactivos de Inicio y Fin.
/// </summary>
public sealed class WaveformCanvas : Border
{
    private readonly Canvas _canvas;
    private float[] _samples = Array.Empty<float>();
    private int _channels = 1;
    private float _startRatio;
    private float _endRatio = 1f;
    private string _draggingHandle = string.Empty;

    public event Action<float, float>? RangeChanged;

    public WaveformCanvas()
    {
        Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#080C14"));
        BorderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));
        BorderThickness = new Thickness(1);
        CornerRadius = new CornerRadius(8);
        Height = 128;
        ClipToBounds = true;

        _canvas = new Canvas { Background = Brushes.Transparent };
        Child = _canvas;

        SizeChanged += (_, _) => Redraw();
        MouseLeftButtonDown += OnMouseDown;
        MouseMove += OnMouseMove;
        MouseLeftButtonUp += (_, _) =>
        {
            _draggingHandle = string.Empty;
            ReleaseMouseCapture();
        };
    }

    public void SetWaveform(float[]? samples, int channels, float startRatio, float endRatio)
    {
        _samples = samples ?? Array.Empty<float>();
        _channels = Math.Max(1, channels);
        _startRatio = Math.Clamp(startRatio, 0f, 0.98f);
        _endRatio = Math.Clamp(endRatio, _startRatio + 0.02f, 1f);
        Redraw();
    }

    public void SetRange(float startRatio, float endRatio)
    {
        _startRatio = Math.Clamp(startRatio, 0f, 0.98f);
        _endRatio = Math.Clamp(endRatio, _startRatio + 0.02f, 1f);
        Redraw();
    }

    private void OnMouseDown(object sender, MouseButtonEventArgs e)
    {
        if (ActualWidth <= 10) return;
        float r = (float)Math.Clamp(e.GetPosition(_canvas).X / ActualWidth, 0.0, 1.0);
        float distStart = Math.Abs(r - _startRatio);
        float distEnd = Math.Abs(r - _endRatio);
        _draggingHandle = distStart <= distEnd ? "start" : "end";
        CaptureMouse();
        ApplyDrag(r);
    }

    private void OnMouseMove(object sender, MouseEventArgs e)
    {
        if (string.IsNullOrEmpty(_draggingHandle) || ActualWidth <= 10) return;
        float r = (float)Math.Clamp(e.GetPosition(_canvas).X / ActualWidth, 0.0, 1.0);
        ApplyDrag(r);
    }

    private void ApplyDrag(float r)
    {
        if (_draggingHandle == "start")
            _startRatio = Math.Clamp(r, 0f, _endRatio - 0.02f);
        else
            _endRatio = Math.Clamp(r, _startRatio + 0.02f, 1f);

        Redraw();
        RangeChanged?.Invoke(_startRatio, _endRatio);
    }

    private void Redraw()
    {
        _canvas.Children.Clear();
        double w = ActualWidth > 10 ? ActualWidth : 640;
        double h = ActualHeight > 10 ? ActualHeight : 124;
        double mid = h / 2.0;

        // Center guide line
        _canvas.Children.Add(new Line
        {
            X1 = 0, Y1 = mid, X2 = w, Y2 = mid,
            Stroke = new SolidColorBrush(Color.FromArgb(60, 148, 163, 184)),
            StrokeThickness = 1
        });

        // Selected region highlight
        double sx = _startRatio * w;
        double ex = _endRatio * w;
        var selRect = new Rectangle
        {
            Width = Math.Max(2, ex - sx),
            Height = h,
            Fill = new SolidColorBrush(Color.FromArgb(40, 56, 189, 248))
        };
        Canvas.SetLeft(selRect, sx);
        _canvas.Children.Add(selRect);

        // Waveform bars
        int totalFrames = _samples.Length / _channels;
        if (totalFrames > 0)
        {
            int bars = Math.Min(260, (int)(w / 2.5));
            double barW = w / Math.Max(1, bars);
            var activeBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#38BDF8"));
            var dimBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));

            for (int b = 0; b < bars; b++)
            {
                int f0 = (int)((b / (double)bars) * totalFrames);
                int f1 = Math.Max(f0 + 1, (int)(((b + 1) / (double)bars) * totalFrames));
                int step = Math.Max(1, (f1 - f0) / 12);
                float peak = 0f;
                for (int f = f0; f < f1 && f < totalFrames; f += step)
                {
                    float a = Math.Abs(_samples[f * _channels]);
                    if (a > peak) peak = a;
                }

                double bh = Math.Max(2, peak * (h - 16));
                double x = b * barW;
                bool inside = x >= sx && x <= ex;
                var rect = new Rectangle
                {
                    Width = Math.Max(1.4, barW - 0.8),
                    Height = bh,
                    Fill = inside ? activeBrush : dimBrush
                };
                Canvas.SetLeft(rect, x);
                Canvas.SetTop(rect, mid - bh / 2.0);
                _canvas.Children.Add(rect);
            }
        }
        else
        {
            var hint = new TextBlock
            {
                Text = "Selecciona un pad o carga un archivo WAV/MP3 para editar su forma de onda (arrastra Inicio / Fin)",
                Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
                FontSize = 11,
                FontFamily = new FontFamily("Consolas")
            };
            Canvas.SetLeft(hint, 14);
            Canvas.SetTop(hint, mid - 8);
            _canvas.Children.Add(hint);
        }

        // Start & End handles
        AddMarker(sx, h, "#10B981", "IN");
        AddMarker(ex, h, "#F43F5E", "OUT");
    }

    private void AddMarker(double x, double h, string hex, string tag)
    {
        var brush = new SolidColorBrush((Color)ColorConverter.ConvertFromString(hex));
        _canvas.Children.Add(new Line
        {
            X1 = x, Y1 = 0, X2 = x, Y2 = h,
            Stroke = brush,
            StrokeThickness = 2
        });

        var badge = new Border
        {
            Background = brush,
            CornerRadius = new CornerRadius(3),
            Padding = new Thickness(4, 1, 4, 1),
            Child = new TextBlock
            {
                Text = tag,
                FontSize = 9,
                FontWeight = FontWeights.Bold,
                Foreground = Brushes.Black
            }
        };
        Canvas.SetLeft(badge, Math.Clamp(x - 12, 2, Math.Max(2, ActualWidth - 32)));
        Canvas.SetTop(badge, 4);
        _canvas.Children.Add(badge);
    }
}
