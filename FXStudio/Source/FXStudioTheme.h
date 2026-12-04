#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <array>
#include <vector>

namespace fxstudio
{
struct ThemeColors
{
    juce::Colour bg       { 0xff05080d };
    juce::Colour panel    { 0xff0c121b };
    juce::Colour panel2   { 0xff121b28 };
    juce::Colour line     { 0xff223044 };
    juce::Colour txt      { 0xffeef4fc };
    juce::Colour dim      { 0xff8a9bb3 };
    std::array<juce::Colour, 4> decks {
        juce::Colour(0xff00e5ff), // Deck 1: Cian electrico
        juce::Colour(0xffff2a85), // Deck 2: Rojo / Magenta
        juce::Colour(0xffffd600), // Deck 3: Amarillo dorado
        juce::Colour(0xff00e676)  // Deck 4: Verde esmeralda
    };

    static ThemeColors neon() { return ThemeColors{}; }

    static ThemeColors gray()
    {
        ThemeColors t;
        t.bg     = juce::Colour(0xff121214);
        t.panel  = juce::Colour(0xff1a1a1d);
        t.panel2 = juce::Colour(0xff222226);
        t.line   = juce::Colour(0xff2e2e34);
        t.txt    = juce::Colour(0xffe4e4e7);
        t.dim    = juce::Colour(0xff8e8e98);
        t.decks  = {
            juce::Colour(0xffe4e4e7),
            juce::Colour(0xffa1a1aa),
            juce::Colour(0xffd4d4d8),
            juce::Colour(0xff71717a)
        };
        return t;
    }
};

class FXStudioLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FXStudioLookAndFeel() { applyTheme(ThemeColors::neon()); }

    void applyTheme(const ThemeColors& t)
    {
        theme = t;
        setColour(juce::ResizableWindow::backgroundColourId, t.bg);
        setColour(juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        setColour(juce::ComboBox::textColourId, t.txt);
        setColour(juce::ComboBox::arrowColourId, t.dim);
        setColour(juce::PopupMenu::backgroundColourId, t.panel2);
        setColour(juce::PopupMenu::textColourId, t.txt);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, t.line);
        setColour(juce::TextEditor::backgroundColourId, t.panel2);
        setColour(juce::TextEditor::outlineColourId, t.line);
        setColour(juce::TextEditor::textColourId, t.txt);
        setColour(juce::ScrollBar::thumbColourId, t.line);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&,
                              bool isHighlighted, bool isDown) override
    {
        auto bounds = b.getLocalBounds().toFloat().reduced(0.5f);
        auto accent = b.findColour(juce::TextButton::buttonOnColourId);
        bool hasCustomAccent = b.isColourSpecified(juce::TextButton::buttonOnColourId);
        bool isOn = b.getToggleState();

        if (b.getProperties().contains("solidAccent") && isOn)
        {
            g.setColour(hasCustomAccent ? accent : theme.decks[0]);
            g.fillRoundedRectangle(bounds, 5.0f);
            return;
        }

        if (b.getProperties().contains("solidBtn"))
        {
            g.setColour(hasCustomAccent ? accent : theme.decks[0]);
            g.fillRoundedRectangle(bounds, 5.0f);
            return;
        }

        juce::Colour bg = theme.panel2;
        if (isDown) bg = bg.brighter(0.15f);
        else if (isHighlighted) bg = bg.brighter(0.08f);

        g.setColour(bg);
        g.fillRoundedRectangle(bounds, 5.0f);

        juce::Colour border = isOn
            ? (hasCustomAccent ? accent : theme.decks[0])
            : (isHighlighted ? theme.line.brighter(0.3f) : theme.line);
        g.setColour(border);
        g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        auto accent = b.findColour(juce::TextButton::buttonOnColourId);
        bool hasCustomAccent = b.isColourSpecified(juce::TextButton::buttonOnColourId);
        auto textCol = b.findColour(juce::TextButton::textColourOffId);
        bool hasCustomText = b.isColourSpecified(juce::TextButton::textColourOffId);
        bool isOn = b.getToggleState();

        if ((b.getProperties().contains("solidAccent") && isOn) || b.getProperties().contains("solidBtn"))
            g.setColour(juce::Colour(0xff06101a));
        else if (isOn)
            g.setColour(hasCustomAccent ? accent : theme.decks[0]);
        else if (hasCustomText)
            g.setColour(textCol);
        else
            g.setColour(theme.txt);

        float fontSize = b.getProperties().contains("smallFont") ? 9.5f : 11.0f;
        bool bold = isOn || b.getProperties().contains("boldText");
        g.setFont(juce::FontOptions(fontSize, bold ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(4, 1), juce::Justification::centred, 1);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override
    {
        juce::ignoreUnused(width, height);
        juce::Path arrow;
        float cx = buttonX + buttonW * 0.5f;
        float cy = buttonY + buttonH * 0.5f;
        arrow.addTriangle(cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy + 2.5f);
        g.setColour(box.findColour(juce::ComboBox::arrowColourId));
        g.fillPath(arrow);
    }

    ThemeColors theme;
};

struct FXDef
{
    const char* name;
    std::vector<const char*> params;
};

inline const std::vector<FXDef>& getFXCatalog()
{
    static const std::vector<FXDef> catalog = {
        { "Reverb",             { "Decay", "Room Size", "Mix" } },
        { "Echo",               { "Beat", "Feedback", "Mix" } },
        { "Flanger",            { "Rate", "Depth", "Feedback" } },
        { "Phaser",             { "Stages", "Rate", "Resonance" } },
        { "Gater",              { "Beat", "Duty" } },
        { "Shimmer",            { "Pitch", "Decay", "Mix" } },
        { "Granular",           { "Grain", "Density", "Freeze" } },
        { "Vinyl",              { "Crackle", "Wow" } },
        { "Chorus",             { "Rate", "Depth" } },
        { "Tremolo",            { "Beat", "Depth" } },
        { "Bitcrusher",         { "Bits", "Rate" } },
        { "Tape Echo",          { "Time", "Feedback", "Wear" } },
        { "Freq Shifter",       { "Shift", "Mix" } },
        { "Vocoder",            { "Bands", "Mix" } },
        { "Stereo Width",       { "Width", "Mono Bass" } },
        { "Transient",          { "Attack", "Sustain" } },
        { "Saturation",         { "Drive", "Tone" } },
        { "Harmonizer",         { "Interval", "Mix" } },
        { "BFX-RollSlip",       { "Length", "Slip" } },
        { "BFX-DelayLowKill",   { "Beat", "Low Kill" } },
        { "BFX-DelayReverse",   { "Beat", "Feedback" } },
        { "BFX-EchoPingPong",   { "Beat", "Width" } },
        { "BFX-EchoPitchDown",  { "Beat", "Pitch" } },
        { "BFX-EchoPitchUp",    { "Beat", "Pitch" } },
        { "BFX-FlangerPan",     { "Rate", "Pan" } },
        { "BFX-GateEcho",       { "Gate", "Echo" } },
        { "BFX-Roll",           { "Length", "Mix" } },
        { "Amp Simulator",      { "Gain", "Cabinet", "Presence" } },
        { "Compressor",         { "Threshold", "Ratio", "Attack" } },
        { "De-Esser",           { "Freq", "Threshold" } },
        { "Exciter",            { "Harmonics", "Tune", "Mix" } },
        { "Limiter",            { "Ceiling", "Gain" } },
        { "Pitch Shifter",      { "Semitones", "Fine", "Mix" } },
        { "Preamp",             { "Drive", "Warmth" } },
        { "Vibrato",            { "Rate", "Depth" } },
        { "Vocal Proc",         { "De-Ess", "Air", "Comp" } },
        { "Expander",           { "Threshold", "Ratio" } }
    };
    return catalog;
}

class FXKnob : public juce::Component, public juce::SettableTooltipClient
{
public:
    FXKnob(const juce::String& labelText, juce::Colour accent, float initial = 0.0f)
        : label(labelText), accentColour(accent), value(initial), defaultVal(initial)
    {
        setTooltip(label + ": " + juce::String(juce::roundToInt(value * 100.0f)) + "%");
    }

    void setAccent(juce::Colour c) { accentColour = c; repaint(); }
    void setValue(float v)
    {
        value = juce::jlimit(0.0f, 1.0f, v);
        setTooltip(label + ": " + juce::String(juce::roundToInt(value * 100.0f)) + "%");
        repaint();
    }
    float getValue() const { return value; }
    void reset() { setValue(defaultVal); if (onChange) onChange(value); }

    std::function<void(float)> onChange;

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto labelArea = b.removeFromBottom(11.0f);
        auto knobArea = b.reduced(1.0f);
        float size = juce::jmin(knobArea.getWidth(), knobArea.getHeight());
        auto r = knobArea.withSizeKeepingCentre(size, size);
        auto c = r.getCentre();
        float radius = size * 0.42f;

        const float startA = -2.36f;
        const float endA = 2.36f;
        juce::Path bgArc;
        bgArc.addCentredArc(c.x, c.y, radius, radius, 0.0f, startA, endA, true);
        g.setColour(juce::Colour(0xff1e2a3a));
        g.strokePath(bgArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(juce::Colour(0xff0c131c));
        g.fillEllipse(c.x - radius * 0.78f, c.y - radius * 0.78f, radius * 1.56f, radius * 1.56f);
        g.setColour(juce::Colour(0xff26354a));
        g.drawEllipse(c.x - radius * 0.78f, c.y - radius * 0.78f, radius * 1.56f, radius * 1.56f, 1.3f);

        float curA = startA + (endA - startA) * value;
        if (value > 0.005f)
        {
            juce::Path valArc;
            valArc.addCentredArc(c.x, c.y, radius, radius, 0.0f, startA, curA, true);
            g.setColour(accentColour);
            g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        float px = c.x + std::sin(curA) * (radius * 0.65f);
        float py = c.y - std::cos(curA) * (radius * 0.65f);
        g.setColour(value > 0.005f ? juce::Colour(0xffe8eef6) : juce::Colour(0xff5b6a7e));
        g.drawLine(c.x, c.y, px, py, 1.8f);

        g.setColour(juce::Colour(0xff8a9bb3));
        g.setFont(juce::FontOptions(9.0f));
        g.drawText(label, labelArea, juce::Justification::centred, true);
    }

    void mouseDown(const juce::MouseEvent& e) override { dragStartY = e.y; dragStartVal = value; }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        float delta = static_cast<float>(dragStartY - e.y) / 140.0f;
        setValue(dragStartVal + delta);
        if (onChange) onChange(value);
    }

    void mouseDoubleClick(const juce::MouseEvent&) override { reset(); }

private:
    juce::String label;
    juce::Colour accentColour;
    float value = 0.0f;
    float defaultVal = 0.0f;
    int dragStartY = 0;
    float dragStartVal = 0.0f;
};
} // namespace fxstudio
