#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include <cmath>

namespace ardesy::ui
{

// Refined Matte Studio Hardware Palette (anti-glare, zero neon bloom)
struct Palette
{
    static inline const juce::Colour bgDark        { 0xFF141619 };
    static inline const juce::Colour panelBg       { 0xFF1B1E23 };
    static inline const juce::Colour panelRaised   { 0xFF242830 };
    static inline const juce::Colour panelHeader   { 0xFF20242B };
    static inline const juce::Colour panelBorder   { 0xFF303640 };
    static inline const juce::Colour purple        { 0xFF7B64B0 }; // Matte slate violet
    static inline const juce::Colour purpleBright  { 0xFF9882C9 }; // Matte lavender
    static inline const juce::Colour yellow        { 0xFFC49A45 }; // Matte ochre gold
    static inline const juce::Colour yellowGlow    { 0xFFD9B464 }; // Matte warm sand
    static inline const juce::Colour cyan          { 0xFF4E94A3 }; // Matte steel teal
    static inline const juce::Colour dangerRed     { 0xFFBF5460 }; // Matte terracotta red
    static inline const juce::Colour mintGreen     { 0xFF529E7D }; // Matte sage green
    static inline const juce::Colour textMain      { 0xFFE2E5EC };
    static inline const juce::Colour textMuted     { 0xFF8B919E };
};

class ArdesyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ArdesyLookAndFeel()
    {
        regularTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::CarlitoRegular_ttf, BinaryData::CarlitoRegular_ttfSize);
        boldTypeface = juce::Typeface::createSystemTypefaceFor(
            BinaryData::CarlitoBold_ttf, BinaryData::CarlitoBold_ttfSize);

        if (regularTypeface != nullptr)
            setDefaultSansSerifTypeface(regularTypeface);

        setColour(juce::ResizableWindow::backgroundColourId, Palette::bgDark);
        setColour(juce::Label::textColourId, Palette::textMain);
        setColour(juce::Label::backgroundWhenEditingColourId, juce::Colour(0xFF101216));
        setColour(juce::Label::textWhenEditingColourId, juce::Colour(0xFFF6F8FC));
        setColour(juce::Label::outlineWhenEditingColourId, Palette::yellow);

        // High-contrast TextEditors & Slider TextBoxes
        setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFF101216));
        setColour(juce::TextEditor::textColourId, juce::Colour(0xFFF6F8FC));
        setColour(juce::TextEditor::highlightColourId, Palette::purple);
        setColour(juce::TextEditor::highlightedTextColourId, juce::Colour(0xFFFFFFFF));
        setColour(juce::TextEditor::outlineColourId, Palette::panelBorder);
        setColour(juce::TextEditor::focusedOutlineColourId, Palette::yellow);
        setColour(juce::CaretComponent::caretColourId, Palette::yellowGlow);

        // High-contrast ComboBoxes, PopupMenus & Lists
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF1D2028));
        setColour(juce::ComboBox::outlineColourId, Palette::panelBorder.brighter(0.15f));
        setColour(juce::ComboBox::textColourId, juce::Colour(0xFFF4F6FA));
        setColour(juce::ComboBox::arrowColourId, Palette::yellowGlow);
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF161920));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Palette::purple);
        setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFF4F6FA));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xFFFFFFFF));
        setColour(juce::PopupMenu::headerTextColourId, Palette::yellowGlow);
        setColour(juce::ListBox::backgroundColourId, juce::Colour(0xFF161920));
        setColour(juce::ListBox::textColourId, juce::Colour(0xFFF4F6FA));

        // High-contrast Slider value boxes & Tooltips
        setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xFFF2F4F8));
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xFF101216));
        setColour(juce::Slider::textBoxHighlightColourId, Palette::purple);
        setColour(juce::Slider::textBoxOutlineColourId, Palette::panelBorder.brighter(0.12f));
        setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xFF181B22));
        setColour(juce::TooltipWindow::textColourId, juce::Colour(0xFFF4F6FA));
        setColour(juce::TooltipWindow::outlineColourId, Palette::yellow);

        setColour(juce::TextButton::buttonColourId, Palette::panelRaised);
        setColour(juce::TextButton::buttonOnColourId, Palette::purple);
        setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFEAEDF4));
        setColour(juce::TextButton::textColourOnId, juce::Colour(0xFFFFFFFF));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(2.5f);
        const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        if (radius < 6.0f)
            return;

        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        const bool isBipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
        juce::Colour accent = slider.findColour(juce::Slider::rotarySliderFillColourId).isTransparent()
                                  ? Palette::purple
                                  : slider.findColour(juce::Slider::rotarySliderFillColourId);

        if (isBipolar && slider.getName() == "colorFilter")
            accent = (sliderPos < 0.49f) ? Palette::cyan : (sliderPos > 0.51f ? Palette::yellow : Palette::textMuted);

        const float arcRadius = radius - 2.5f;
        const float strokeW = juce::jlimit(2.4f, 3.6f, radius * 0.13f);

        // Matte recessed track arc
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colour(0xFF282D36));
        g.strokePath(bgArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float zeroProportion = isBipolar
            ? static_cast<float>(juce::jlimit(0.0, 1.0, slider.valueToProportionOfLength(0.0)))
            : 0.0f;
        const float zeroAngle = rotaryStartAngle + zeroProportion * (rotaryEndAngle - rotaryStartAngle);

        // Zero detent notch for bipolar knobs
        if (isBipolar)
        {
            const float tx0 = cx + (arcRadius + 2.2f) * std::sin(zeroAngle);
            const float ty0 = cy - (arcRadius + 2.2f) * std::cos(zeroAngle);
            const float tx1 = cx + (arcRadius - 2.2f) * std::sin(zeroAngle);
            const float ty1 = cy - (arcRadius - 2.2f) * std::cos(zeroAngle);
            g.setColour(Palette::textMuted.withAlpha(0.8f));
            g.drawLine(tx0, ty0, tx1, ty1, 1.4f);
        }

        // Crisp matte active arc (no neon halo)
        juce::Path valArc;
        if (isBipolar)
        {
            if (std::abs(angle - zeroAngle) > 0.015f)
                valArc.addCentredArc(cx, cy, arcRadius, arcRadius, 0.0f, std::min(zeroAngle, angle), std::max(zeroAngle, angle), true);
        }
        else
        {
            valArc.addCentredArc(cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
        }

        if (!valArc.isEmpty())
        {
            g.setColour(accent);
            g.strokePath(valArc, juce::PathStrokeType(strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Flat matte anodized knob cap
        const float knobR = radius * 0.70f;
        g.setColour(juce::Colour(0xFF252931));
        g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        g.setColour(slider.isMouseOverOrDragging() ? accent : juce::Colour(0xFF3A404D));
        g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.2f);

        // Matte indicator notch
        juce::Path pointer;
        const float pW = juce::jlimit(2.2f, 3.2f, knobR * 0.16f);
        const float pLen = knobR * 0.60f;
        pointer.addRoundedRectangle(-pW * 0.5f, -knobR + 2.2f, pW, pLen, 1.2f);
        pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour(Palette::textMain);
        g.fillPath(pointer);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float,
                          const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        const bool isVert = (style == juce::Slider::LinearVertical);
        const juce::Colour accent = slider.findColour(juce::Slider::trackColourId).isTransparent()
                                        ? Palette::yellow
                                        : slider.findColour(juce::Slider::trackColourId);

        if (isVert)
        {
            const float trackX = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
            const float topY = static_cast<float>(y) + 8.0f;
            const float botY = static_cast<float>(y + height) - 8.0f;

            g.setColour(Palette::panelBorder);
            for (int i = 0; i <= 8; ++i)
            {
                const float ty = juce::jmap(static_cast<float>(i), 0.0f, 8.0f, topY, botY);
                const float len = (i == 0 || i == 4 || i == 8) ? 11.0f : 7.5f;
                g.drawHorizontalLine(static_cast<int>(ty), trackX - len, trackX - 4.5f);
                g.drawHorizontalLine(static_cast<int>(ty), trackX + 4.5f, trackX + len);
            }

            g.setColour(juce::Colour(0xFF101216));
            g.fillRoundedRectangle(trackX - 2.5f, topY, 5.0f, std::max(1.0f, botY - topY), 2.5f);

            g.setColour(accent);
            g.fillRoundedRectangle(trackX - 2.0f, sliderPos, 4.0f, std::max(0.0f, botY - sliderPos), 2.0f);

            // Matte DJ fader cap
            const juce::Rectangle<float> cap(trackX - 13.0f, sliderPos - 7.0f, 26.0f, 14.0f);
            g.setColour(juce::Colour(0xFF2D323B));
            g.fillRoundedRectangle(cap, 3.0f);
            g.setColour(slider.isMouseOverOrDragging() ? accent : juce::Colour(0xFF474E5C));
            g.drawRoundedRectangle(cap, 3.0f, 1.0f);
            g.setColour(accent);
            g.fillRect(cap.getX() + 3.0f, cap.getCentreY() - 1.0f, cap.getWidth() - 6.0f, 2.0f);
        }
        else
        {
            const float trackY = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
            const float leftX = static_cast<float>(x) + 6.0f;
            const float trackW = std::max(1.0f, static_cast<float>(width) - 12.0f);

            g.setColour(juce::Colour(0xFF101216));
            g.fillRoundedRectangle(leftX, trackY - 3.0f, trackW, 6.0f, 3.0f);

            g.setColour(accent);
            g.fillRoundedRectangle(leftX, trackY - 2.0f, std::max(0.0f, sliderPos - leftX), 4.0f, 2.0f);

            const juce::Rectangle<float> cap(sliderPos - 6.5f, trackY - 8.5f, 13.0f, 17.0f);
            g.setColour(juce::Colour(0xFF2D323B));
            g.fillRoundedRectangle(cap, 3.0f);
            g.setColour(slider.isMouseOverOrDragging() ? accent : Palette::panelBorder.brighter(0.2f));
            g.drawRoundedRectangle(cap, 3.0f, 1.0f);
            g.setColour(accent);
            g.fillRect(cap.getCentreX() - 1.0f, cap.getY() + 3.0f, 2.0f, cap.getHeight() - 6.0f);
        }
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        const bool isOn = button.getToggleState();

        juce::Colour base = isOn ? button.findColour(juce::TextButton::buttonOnColourId)
                                 : backgroundColour;

        if (shouldDrawButtonAsDown)
            base = base.brighter(0.10f);
        else if (shouldDrawButtonAsHighlighted)
            base = base.brighter(0.05f);

        // Clean flat matte fill (no glossy sheen)
        g.setColour(base);
        g.fillRoundedRectangle(bounds, 4.5f);

        g.setColour(isOn ? base.brighter(0.25f) : Palette::panelBorder);
        g.drawRoundedRectangle(bounds, 4.5f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool, bool) override
    {
        const auto font = getTextButtonFont(button, button.getHeight());
        g.setFont(font);

        const bool isOn = button.getToggleState();
        const juce::Colour rawBg = isOn ? button.findColour(juce::TextButton::buttonOnColourId)
                                        : button.findColour(juce::TextButton::buttonColourId);
        const juce::Colour bg = Palette::panelBg.interpolatedWith(rawBg.withAlpha(1.0f), rawBg.getFloatAlpha());
        const bool needsDarkText = bg.getPerceivedBrightness() > 0.50f;
        const juce::Colour textCol = needsDarkText ? juce::Colour(0xFF111317) : juce::Colour(0xFFF4F6FA);

        g.setColour(textCol.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.45f));
        const int yIndent = juce::jmin(4, button.proportionOfHeight(0.3f));
        const int leftIndent = 4;
        const int rightIndent = 4;
        const int textWidth = button.getWidth() - leftIndent - rightIndent;
        if (textWidth > 0)
            g.drawFittedText(button.getButtonText(), leftIndent, yIndent, textWidth,
                             button.getHeight() - yIndent * 2, juce::Justification::centred, 2);
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        auto* l = juce::LookAndFeel_V4::createSliderTextBox(slider);
        l->setFont(juce::FontOptions(10.5f, juce::Font::bold));
        l->setBorderSize(juce::BorderSize<int>(1, 2, 1, 2));
        return l;
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool,
                      int, int, int, int, juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(1.0f);
        g.setColour(Palette::panelRaised);
        g.fillRoundedRectangle(bounds, 4.5f);
        g.setColour(box.isMouseOver() ? Palette::purpleBright : Palette::panelBorder);
        g.drawRoundedRectangle(bounds, 4.5f, 1.0f);

        const float cx = bounds.getRight() - 12.0f;
        const float cy = bounds.getCentreY();
        juce::Path arrow;
        arrow.startNewSubPath(cx - 3.8f, cy - 1.8f);
        arrow.lineTo(cx, cy + 2.2f);
        arrow.lineTo(cx + 3.8f, cy - 1.8f);
        g.setColour(Palette::yellow);
        g.strokePath(arrow, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override
    {
        return juce::Font(juce::FontOptions(juce::jlimit(9.5f, 12.0f, static_cast<float>(buttonHeight) * 0.44f), juce::Font::bold));
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override
    {
        return juce::Font(juce::FontOptions(11.0f, juce::Font::bold));
    }

    juce::Typeface::Ptr getTypefaceForFont(const juce::Font& f) override
    {
        if (f.isBold() && boldTypeface != nullptr)
            return boldTypeface;
        if (regularTypeface != nullptr)
            return regularTypeface;
        return juce::LookAndFeel_V4::getTypefaceForFont(f);
    }

private:
    juce::Typeface::Ptr regularTypeface;
    juce::Typeface::Ptr boldTypeface;
};

} // namespace ardesy::ui
