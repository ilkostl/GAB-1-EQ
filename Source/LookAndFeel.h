// GAB-1 COMP - colours, knobs and buttons

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gabcomp
{

namespace colours
{
    const juce::Colour background { 0xff15171c };
    const juce::Colour panel      { 0xff1d2027 };
    const juce::Colour panelLight { 0xff272b34 };
    const juce::Colour grid       { 0xff2a2f38 };
    const juce::Colour gridStrong { 0xff3a404b };
    const juce::Colour text       { 0xffd9dee6 };
    const juce::Colour textDim    { 0xff7c8592 };
    const juce::Colour curve      { 0xfff3f5f7 };
}

inline juce::Font uiFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

class CompLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CompLookAndFeel()
    {
        using namespace juce;

        setColour (ResizableWindow::backgroundColourId, colours::background);

        setColour (Slider::textBoxTextColourId,       colours::text);
        setColour (Slider::textBoxOutlineColourId,    Colours::transparentBlack);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::textBoxHighlightColourId,  Colour (0xff4dabf7).withAlpha (0.4f));

        setColour (ComboBox::backgroundColourId, colours::panelLight);
        setColour (ComboBox::outlineColourId,    colours::gridStrong);
        setColour (ComboBox::textColourId,       colours::text);
        setColour (ComboBox::arrowColourId,      colours::textDim);

        setColour (PopupMenu::backgroundColourId,            colours::panel);
        setColour (PopupMenu::textColourId,                  colours::text);
        setColour (PopupMenu::highlightedBackgroundColourId, colours::panelLight.brighter (0.2f));
        setColour (PopupMenu::highlightedTextColourId,       Colours::white);

        setColour (TextButton::buttonColourId,   colours::panelLight);
        setColour (TextButton::buttonOnColourId, colours::panelLight);
        setColour (TextButton::textColourOffId,  colours::textDim);
        setColour (TextButton::textColourOnId,   Colours::black);

        setColour (TextEditor::backgroundColourId,     colours::panelLight);
        setColour (TextEditor::textColourId,           colours::text);
        setColour (TextEditor::highlightColourId,      Colour (0xff4dabf7).withAlpha (0.4f));
        setColour (TextEditor::outlineColourId,        Colours::transparentBlack);
        setColour (TextEditor::focusedOutlineColourId, colours::gridStrong);
        setColour (CaretComponent::caretColourId,      colours::text);

        setColour (Label::textColourId, colours::text);
    }

    // Same text-size rules as GAB-2 EQ: below the base window size the text shrinks with the window
    float valueFontScale = 1.0f;   // knob value text
    float smallScale = 1.0f;       // button labels
    juce::Font getLabelFont (juce::Label&) override                   { return uiFont (12.0f * valueFontScale); }
    juce::Font getComboBoxFont (juce::ComboBox&) override             { return uiFont (12.0f); }
    juce::Font getPopupMenuFont() override                            { return uiFont (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override    { return uiFont (12.0f * smallScale, true); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& background,
                               bool highlighted, bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto colour = button.getToggleState() ? button.findColour (juce::TextButton::buttonOnColourId) : background;

        if (down)             colour = colour.darker (0.15f);
        else if (highlighted) colour = colour.brighter (0.08f);

        g.setColour (colour);
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
    }

    // Selector knob: no ring, a tick and a number at each position, the pointer
    // aims straight at the selected one
    void drawSteppedKnob (juce::Graphics& g, juce::Point<float> centre, float radius, float angle,
                          float startAngle, float endAngle, juce::Colour accent,
                          const juce::StringArray& labels, float sliderPos)
    {
        using namespace juce;

        const int n = labels.size();
        const int current = roundToInt (sliderPos * (float) (n - 1));

        g.setFont (uiFont (10.0f, true));
        for (int i = 0; i < n; ++i)
        {
            const float a = startAngle + (float) i / (float) (n - 1) * (endAngle - startAngle);
            const bool on = (i == current);

            g.setColour (on ? accent : colours::gridStrong.brighter (0.3f));
            g.drawLine (Line<float> (centre.getPointOnCircumference (radius - 1.0f, a),
                                     centre.getPointOnCircumference (radius + 2.5f, a)), on ? 2.0f : 1.5f);

            g.setColour (on ? accent : colours::textDim);
            g.drawText (labels[i], Rectangle<float> (22.0f, 12.0f).withCentre (centre.getPointOnCircumference (radius + 7.5f, a)),
                        Justification::centred);
        }

        const float bodyR = radius - 4.0f;
        const auto body = Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
        g.setGradientFill (ColourGradient (colours::panelLight.brighter (0.25f), centre.x, centre.y - bodyR,
                                           colours::panel.darker (0.3f), centre.x, centre.y + bodyR, false));
        g.fillEllipse (body);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.drawEllipse (body, 1.0f);

        g.setColour (colours::text);
        g.drawLine (Line<float> (centre.getPointOnCircumference (bodyR * 0.25f, angle),
                                 centre.getPointOnCircumference (bodyR * 0.9f, angle)), 2.2f);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        using namespace juce;

        const auto stepLabels = StringArray::fromTokens (slider.getProperties()["stepLabels"].toString(), ",", "");
        const bool stepped = stepLabels.size() > 1;
        const auto bounds = Rectangle<int> (x, y, width, height).toFloat().reduced (stepped ? 9.0f : 2.0f);
        const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        if (radius < 6.0f)
            return;

        const auto centre = bounds.getCentre();
        const float lineW = jmax (2.0f, radius * 0.11f);
        const float arcR = radius - lineW * 0.5f;
        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        const auto accent = slider.findColour (Slider::rotarySliderFillColourId);
        const PathStrokeType stroke (lineW, PathStrokeType::curved, PathStrokeType::rounded);

        if (stepped)
        {
            drawSteppedKnob (g, centre, radius, angle, startAngle, endAngle, accent, stepLabels, sliderPos);
            return;
        }

        Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (colours::grid);
        g.strokePath (track, stroke);

        // Where the value arc starts: "arcOrigin" (0..1 of the travel), else centre for bipolar knobs
        const auto& props = slider.getProperties();
        const bool bipolar = (bool) props["bipolar"];
        const float origin = props.contains ("arcOrigin") ? (float) (double) props["arcOrigin"] : (bipolar ? 0.5f : 0.0f);
        const float from = startAngle + origin * (endAngle - startAngle);

        if (std::abs (angle - from) > 0.01f)
        {
            Path value;
            value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (from, angle), jmax (from, angle), true);
            g.setColour (accent);
            g.strokePath (value, stroke);
        }

        const float bodyR = arcR - lineW * 1.7f;
        const auto body = Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
        g.setGradientFill (ColourGradient (colours::panelLight.brighter (0.25f), centre.x, centre.y - bodyR,
                                           colours::panel.darker (0.3f), centre.x, centre.y + bodyR, false));
        g.fillEllipse (body);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.drawEllipse (body, 1.0f);

        g.setColour (colours::text);
        g.drawLine (Line<float> (centre.getPointOnCircumference (bodyR * 0.30f, angle),
                                 centre.getPointOnCircumference (bodyR * 0.88f, angle)),
                    jmax (1.5f, lineW * 0.7f));
    }
};

} // namespace gabcomp
