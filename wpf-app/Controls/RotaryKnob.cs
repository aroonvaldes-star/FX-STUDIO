using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;

namespace FXStudioWpf.Controls;

/// <summary>
/// Perilla rotatoria nativa de WPF (arrastre vertical, rueda del ratón y doble clic para centrar).
/// </summary>
public sealed class RotaryKnob : StackPanel
{
    private readonly Border _dial;
    private readonly Line _needle;
    private readonly RotateTransform _rotate;
    private readonly TextBlock _labelText;
    private readonly TextBlock _valueText;

    private double _min;
    private double _max;
    private double _defaultValue;
    private double _value;
    private string _suffix;
    private bool _dragging;
    private Point _dragStart;
    private double _dragStartVal;

    public event Action<int>? ValueChanged;

    public int Value
    {
        get => (int)Math.Round(_value);
        set => SetValueInternal(value, notify: false);
    }

    public RotaryKnob(
        string label,
        int initialValue,
        Color accentColor,
        int min = 0,
        int max = 100,
        int defaultValue = 50,
        string suffix = "%",
        double dialSize = 36)
    {
        _min = min;
        _max = max;
        _defaultValue = defaultValue;
        _suffix = suffix;

        Orientation = Orientation.Vertical;
        HorizontalAlignment = HorizontalAlignment.Center;
        Margin = new Thickness(2);

        var accentBrush = new SolidColorBrush(accentColor);
        var borderBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#334155"));
        var bgBrush = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#0B0F17"));

        var canvas = new Canvas
        {
            Width = dialSize,
            Height = dialSize
        };

        var outerRing = new Ellipse
        {
            Width = dialSize,
            Height = dialSize,
            Fill = bgBrush,
            Stroke = borderBrush,
            StrokeThickness = 2
        };
        canvas.Children.Add(outerRing);

        double center = dialSize / 2.0;
        _rotate = new RotateTransform(0, center, center);
        _needle = new Line
        {
            X1 = center,
            Y1 = 5,
            X2 = center,
            Y2 = center - 2,
            Stroke = accentBrush,
            StrokeThickness = 2.5,
            StrokeStartLineCap = PenLineCap.Round,
            StrokeEndLineCap = PenLineCap.Round,
            RenderTransform = _rotate
        };
        canvas.Children.Add(_needle);

        var hub = new Ellipse
        {
            Width = 5,
            Height = 5,
            Fill = accentBrush
        };
        Canvas.SetLeft(hub, center - 2.5);
        Canvas.SetTop(hub, center - 2.5);
        canvas.Children.Add(hub);

        _dial = new Border
        {
            Child = canvas,
            Width = dialSize,
            Height = dialSize,
            Background = Brushes.Transparent,
            Cursor = Cursors.SizeNS,
            ToolTip = $"{label} (arrastra arriba/abajo o doble clic para centrar)"
        };

        _dial.MouseEnter += (_, _) => outerRing.Stroke = accentBrush;
        _dial.MouseLeave += (_, _) => { if (!_dragging) outerRing.Stroke = borderBrush; };

        _dial.MouseLeftButtonDown += (_, e) =>
        {
            if (e.ClickCount == 2)
            {
                SetValueInternal(_defaultValue, notify: true);
                e.Handled = true;
                return;
            }
            _dragging = true;
            _dragStart = e.GetPosition(this);
            _dragStartVal = _value;
            _dial.CaptureMouse();
            outerRing.Stroke = accentBrush;
            e.Handled = true;
        };

        _dial.MouseMove += (_, e) =>
        {
            if (!_dragging) return;
            var pos = e.GetPosition(this);
            double dy = _dragStart.Y - pos.Y;
            double scale = (_max - _min) / 140.0;
            SetValueInternal(_dragStartVal + dy * scale, notify: true);
        };

        _dial.MouseLeftButtonUp += (_, e) =>
        {
            if (!_dragging) return;
            _dragging = false;
            _dial.ReleaseMouseCapture();
            outerRing.Stroke = _dial.IsMouseOver ? accentBrush : borderBrush;
            e.Handled = true;
        };

        _dial.MouseWheel += (_, e) =>
        {
            double step = Math.Max(1, (_max - _min) / 25.0);
            SetValueInternal(_value + (e.Delta > 0 ? step : -step), notify: true);
            e.Handled = true;
        };

        _labelText = new TextBlock
        {
            Text = label,
            FontSize = 10,
            FontWeight = FontWeights.SemiBold,
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#F8FAFC")),
            HorizontalAlignment = HorizontalAlignment.Center,
            Margin = new Thickness(0, 2, 0, 0),
            TextTrimming = TextTrimming.CharacterEllipsis,
            MaxWidth = 68
        };

        _valueText = new TextBlock
        {
            FontSize = 10,
            FontFamily = new FontFamily("Consolas"),
            Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#94A3B8")),
            HorizontalAlignment = HorizontalAlignment.Center
        };

        Children.Add(_dial);
        Children.Add(_labelText);
        Children.Add(_valueText);

        SetValueInternal(initialValue, notify: false);
    }

    private void SetValueInternal(double v, bool notify)
    {
        double clamped = Math.Clamp(Math.Round(v), _min, _max);
        bool changed = Math.Abs(clamped - _value) > 0.001;
        _value = clamped;

        double norm = (_max > _min) ? (_value - _min) / (_max - _min) : 0.5;
        _rotate.Angle = -135.0 + norm * 270.0;
        _valueText.Text = $"{(int)_value}{_suffix}";

        if (notify && changed)
            ValueChanged?.Invoke((int)_value);
    }
}
