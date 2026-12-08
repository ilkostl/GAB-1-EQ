// GAB-2 EQ - colours, knobs and buttons

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gab1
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

class Gab1LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Gab1LookAndFeel()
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

    // Knob value text: grows a little with the window (a quarter of the window's growth),
    // shrinks with it at the full rate below the base size
    float valueFontScale = 1.0f;
    // Small text (button labels, stepped-knob numbers): follows the window below the base size only
    float smallScale = 1.0f;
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

        const float ts = smallScale;
        g.setFont (uiFont ((n > 4 ? 9.0f : 10.0f) * ts, true));
        for (int i = 0; i < n; ++i)
        {
            const float a = startAngle + (float) i / (float) (n - 1) * (endAngle - startAngle);
            const bool on = (i == current);

            // All steps in the same grey: the pointer shows which one is selected
            juce::ignoreUnused (on, accent);
            g.setColour (colours::gridStrong.brighter (0.3f));
            g.drawLine (Line<float> (centre.getPointOnCircumference (radius - 1.0f, a),
                                     centre.getPointOnCircumference (radius + 2.5f * ts, a)), 1.5f);

            g.setColour (colours::textDim);
            g.drawText (labels[i], Rectangle<float> (24.0f * ts, 12.0f * ts).withCentre (centre.getPointOnCircumference (radius + 7.5f * ts, a)),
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

    // A vintage knob, after the ones on the Analog picture but with a calmer edge: a skirt with a
    // ring of small dots and a gently fluted rim, a raised cap, and a white pointer line.
    static void drawVintageKnob (juce::Graphics& g, juce::Point<float> centre, float r, float angle)
    {
        using namespace juce;

        // Shadow
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (centre.translated (0.0f, r * 0.06f)));

        // Skirt with a shallow, many-sided flute (straight facets rather than round scallops)
        Path skirt;
        constexpr int flutes = 28;
        for (int i = 0; i <= flutes * 2; ++i)
        {
            const float a = MathConstants<float>::twoPi * (float) i / (float) (flutes * 2);
            const float rr = (i % 2 == 0) ? r : r * 0.965f;
            const auto p = centre.getPointOnCircumference (rr, a);
            if (i == 0) skirt.startNewSubPath (p); else skirt.lineTo (p);
        }
        skirt.closeSubPath();
        g.setGradientFill (ColourGradient (colours::panelLight.brighter (0.12f), centre.x, centre.y - r,
                                           colours::panel.darker (0.55f), centre.x, centre.y + r, false));
        g.fillPath (skirt);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.strokePath (skirt, PathStrokeType (1.0f));

        // Ring of small dots on the skirt
        const float dotR = jmax (0.7f, r * 0.028f);
        g.setColour (colours::textDim.withAlpha (0.55f));
        for (int i = 0; i < 24; ++i)
        {
            const auto p = centre.getPointOnCircumference (r * 0.86f, MathConstants<float>::twoPi * (float) i / 24.0f);
            g.fillEllipse (p.x - dotR, p.y - dotR, dotR * 2.0f, dotR * 2.0f);
        }

        // Raised cap with a soft chamfer
        const float capR = r * 0.70f;
        const auto cap = Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre);
        g.setGradientFill (ColourGradient (colours::panel.darker (0.6f), centre.x, centre.y - capR,
                                           colours::panelLight.brighter (0.2f), centre.x, centre.y + capR, false));
        g.fillEllipse (cap.expanded (r * 0.05f));
        g.setGradientFill (ColourGradient (colours::panelLight.brighter (0.32f), centre.x - capR * 0.3f, centre.y - capR,
                                           colours::panel.darker (0.25f), centre.x + capR * 0.3f, centre.y + capR, false));
        g.fillEllipse (cap);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawEllipse (cap, 1.0f);

        // Pointer: a white line from the cap's middle out over the skirt, like the picture's knobs
        g.setColour (colours::text);
        g.drawLine (Line<float> (centre.getPointOnCircumference (capR * 0.15f, angle),
                                 centre.getPointOnCircumference (r * 0.93f, angle)),
                    jmax (2.0f, r * 0.085f));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        using namespace juce;

        const auto stepLabels = StringArray::fromTokens (slider.getProperties()["stepLabels"].toString(), ",", "");
        const bool stepped = stepLabels.size() > 1;
        const auto bounds = Rectangle<int> (x, y, width, height).toFloat().reduced (stepped ? 9.0f * smallScale : 2.0f);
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

        // Hint: the ring alone sweeping ahead of the knob (Intensity, when Analog / Tube is picked)
        const float hint = props.contains ("hintPos") ? (float) (double) props["hintPos"] : 0.0f;
        if (hint > sliderPos + 0.002f && slider.isEnabled())
        {
            Path h;
            h.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, angle, startAngle + hint * (endAngle - startAngle), true);
            g.setColour (accent.withAlpha (0.75f));
            g.strokePath (h, stroke);
        }

        if (std::abs (angle - from) > 0.01f)
        {
            Path value;
            value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (from, angle), jmax (from, angle), true);
            g.setColour (accent);
            g.strokePath (value, stroke);
        }

        const float bodyR = arcR - lineW * 1.7f;

        if ((bool) props["vintage"])
        {
            drawVintageKnob (g, centre, bodyR, angle);
            return;
        }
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

} // namespace gab1
