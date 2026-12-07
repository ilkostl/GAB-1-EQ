// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#include "PluginEditor.h"

using namespace gab1;

namespace
{
    constexpr int baseWidth = 1060, baseHeight = 780;

    // Knobs grow or shrink at half the rate of the window; value text at a quarter
    float knobScaleFor (float windowScale)  { return 1.0f + 0.5f * (windowScale - 1.0f); }
    float textScaleFor (float windowScale)  { return 1.0f + 0.25f * (windowScale - 1.0f); }

    const juce::Colour offPanel { 0xff2c3038 };

    juce::String plusMinus (int db)
    {
        return juce::String::fromUTF8 ("\xc2\xb1") + juce::String (db) + " dB";
    }

    void styleKnob (juce::Slider& s, juce::Colour accent, bool bipolar)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 16);
        s.setColour (juce::Slider::rotarySliderFillColourId, accent);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxTextColourId, colours::text);
        s.getProperties().set ("bipolar", bipolar);
        s.setScrollWheelEnabled (true);
    }

    void setDoubleClickToDefault (juce::Slider& s, juce::RangedAudioParameter* p)
    {
        if (p != nullptr)
            s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
}

//==============================================================================
void BandButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();

    auto fill = on ? colour : offPanel;
    if (down)             fill = fill.darker (0.15f);
    else if (highlighted) fill = fill.brighter (on ? 0.12f : 0.25f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (on ? juce::Colours::black.withAlpha (0.35f) : colour.withAlpha (0.30f));
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    const auto ink = on ? juce::Colours::black.withAlpha (0.85f) : colours::textDim.withAlpha (0.8f);

    // Power symbol on the left
    const float h = bounds.getHeight();
    const auto iconArea = bounds.withWidth (h).reduced (h * 0.28f);
    const auto c = iconArea.getCentre();
    const float r = iconArea.getWidth() * 0.5f;
    juce::Path icon;
    icon.addCentredArc (c.x, c.y, r, r, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
    g.setColour (ink);
    g.strokePath (icon, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine (c.x, c.y - r - 1.0f, c.x, c.y - r * 0.05f, 1.6f);

    // Name, centred
    // (narrow panels, next to a shape button: the name squeezes slightly instead of being cut off)
    g.setFont (uiFont (12.0f, true));
    const bool narrow = bounds.getWidth() < 90.0f;
    const float rightPad = narrow ? 2.0f : h * 0.85f;
    g.drawFittedText (getButtonText(), bounds.withTrimmedLeft (h * (narrow ? 0.78f : 0.85f)).withTrimmedRight (rightPad).toNearestInt(),
                      juce::Justification::centred, 1, 0.75f);
}

//==============================================================================
void ShapeButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    const bool shelf = getToggleState();

    auto fill = colours::panelLight;
    if (down)             fill = fill.darker (0.15f);
    else if (highlighted) fill = fill.brighter (0.15f);
    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (colour.withAlpha (0.45f));
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    // Symbol, drawn two-way (up and down) and squashed vertically, with the same curves as GAB-1:
    // low shelf forks on the left, high shelf forks on the right, bell is a lens shape
    const auto r = bounds.reduced (bounds.getWidth() * 0.16f, bounds.getHeight() * 0.27f);
    const float w = r.getWidth(), cx = r.getCentreX(), mid = r.getCentreY();
    juce::Path p;

    if (! shelf)
    {
        // Lens: a short lead in, the bell's rise above and its mirror below, a short lead out
        const float x0 = r.getX() + w * 0.18f, x1 = r.getRight() - w * 0.18f, cw = (x1 - x0) * 0.5f;
        p.startNewSubPath (r.getX(), mid);
        p.lineTo (x0, mid);
        for (const float edge : { r.getY(), r.getBottom() })
        {
            p.startNewSubPath (x0, mid);
            p.cubicTo (x0 + cw * 0.70f, mid, cx - cw * 0.36f, edge, cx, edge);
            p.cubicTo (cx + cw * 0.36f, edge, x1 - cw * 0.70f, mid, x1, mid);
        }
        p.startNewSubPath (x1, mid);
        p.lineTo (r.getRight(), mid);
    }
    else
    {
        // Shelf fork: two levels (top and bottom) joining into one middle line.
        // Low shelf: the two levels are on the left. High shelf: on the right.
        const float a = cx - w * 0.22f, b = cx + w * 0.22f;
        for (const float edge : { r.getY(), r.getBottom() })
        {
            if (isLow)
            {
                p.startNewSubPath (r.getX(), edge);
                p.lineTo (a, edge);
                p.cubicTo (cx, edge, cx, mid, b, mid);
                p.lineTo (r.getRight(), mid);
            }
            else
            {
                p.startNewSubPath (r.getX(), mid);
                p.lineTo (a, mid);
                p.cubicTo (cx, mid, cx, edge, b, edge);
                p.lineTo (r.getRight(), edge);
            }
        }
    }

    // Bell in white, shelves in the band colour
    g.setColour (shelf ? colour : colours::text);
    g.strokePath (p, juce::PathStrokeType (juce::jmax (1.6f, bounds.getHeight() * 0.075f),
                                           juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
NodeStrip::NodeStrip (Gab1Processor& p, int n) : proc (p), node (n), power (nodeColour (n))
{
    power.setButtonText (isCutNode (node) ? nodeName (node).toUpperCase() : "BAND " + juce::String (node));
    addAndMakeVisible (power);
    powerAttachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, paramId (node, "on"), power);

    if (canBeShelf (node))
    {
        shapeButton = std::make_unique<ShapeButton> (nodeColour (node), node == lowShelfNode);
        addAndMakeVisible (*shapeButton);
        shapeAttachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, paramId (node, "type"), *shapeButton);
    }

    setupKnob (freq, "freq", false, freqAttachment);
    setupKnob (q, "q", false, qAttachment);

    if (isCutNode (node))
    {
        // 4-position stepped knob: 6 / 12 / 18 / 24 dB/oct, a quarter turn apart
        styleKnob (slope, nodeColour (node), false);
        slope.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slope.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slope.getProperties().set ("stepLabels", "6,12,18,24");
        addAndMakeVisible (slope);
        slopeAttachment = std::make_unique<APVTS::SliderAttachment> (proc.apvts, paramId (node, "slope"), slope);
        setDoubleClickToDefault (slope, proc.apvts.getParameter (paramId (node, "slope")));
    }
    else
    {
        setupKnob (gain, "gain", true, gainAttachment);
    }

    // Clicking anywhere in the strip (including on its knobs) selects the band
    addMouseListener (this, true);
    refresh();
}

NodeStrip::~NodeStrip()
{
    removeMouseListener (this);
}

void NodeStrip::setupKnob (juce::Slider& s, const juce::String& name, bool bipolar,
                           std::unique_ptr<APVTS::SliderAttachment>& attachment)
{
    styleKnob (s, nodeColour (node), bipolar);
    addAndMakeVisible (s);
    attachment = std::make_unique<APVTS::SliderAttachment> (proc.apvts, paramId (node, name), s);
    setDoubleClickToDefault (s, proc.apvts.getParameter (paramId (node, name)));
}

void NodeStrip::mouseDown (const juce::MouseEvent&)
{
    if (onSelect)
        onSelect (node);
}

void NodeStrip::setSelected (bool shouldBeSelected)
{
    if (selected != shouldBeSelected)
    {
        selected = shouldBeSelected;
        repaint();
    }
}

void NodeStrip::refresh()
{
    const auto s = proc.getNodeSettings (node);
    const bool on = s.enabled;
    const bool qUsed = ! (isCutNode (node) && s.slopeIndex == 0); // a 6 dB/oct slope has no Q

    if (on == enabled && qUsed == qActive)
        return;

    enabled = on;
    qActive = qUsed;
    const float alpha = on ? 1.0f : 0.4f;
    for (auto* c : { (juce::Component*) &freq, (juce::Component*) &gain, (juce::Component*) &slope })
        c->setAlpha (alpha);
    q.setAlpha (qUsed ? alpha : 0.25f);
    repaint();
}

void NodeStrip::setKnobSizes (int knobDiameter, int valueTextHeight)
{
    knobD = knobDiameter;
    valueH = valueTextHeight;
    resized();
}

void NodeStrip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (enabled ? colours::panel : colours::panel.darker (0.25f));
    g.fillRoundedRectangle (bounds, 7.0f);

    if (selected)
    {
        g.setColour (nodeColour (node).withAlpha (enabled ? 0.9f : 0.45f));
        g.drawRoundedRectangle (bounds, 7.0f, 1.5f);
    }

    g.setFont (uiFont (10.5f, true));
    g.setColour (enabled ? colours::textDim : colours::textDim.withAlpha (0.5f));
    for (const auto& [area, text] : captions)
        g.drawText (text, area, juce::Justification::centred);
}

void NodeStrip::resized()
{
    captions.clear();

    auto area = getLocalBounds().reduced (6);
    auto header = area.removeFromTop (juce::jmax (22, juce::roundToInt (getHeight() * 0.075f)));
    if (shapeButton != nullptr)
    {
        shapeButton->setBounds (header.removeFromRight (juce::roundToInt (header.getHeight() * 1.2f)));
        header.removeFromRight (2);
    }
    power.setBounds (header);
    area.removeFromTop (4);

    const int rowHeight = area.getHeight() / 3;
    const int captionHeight = 14;

    // Each row: caption, knob, value - as one block, centred in its third of the strip.
    // The knob keeps its own size (set by the editor) instead of filling the row.
    auto layoutRow = [&] (juce::Slider& c, const juce::String& caption, bool stepped)
    {
        auto row = area.removeFromTop (rowHeight);
        const int d = juce::jmin (knobD, row.getHeight() - captionHeight - valueH - 6, row.getWidth() - (stepped ? 40 : 8));
        const int knobH = d + 4 + valueH;   // same block for the stepped knob, so all rings line up
        auto block = row.withSizeKeepingCentre (row.getWidth(), captionHeight + knobH);
        captions.push_back ({ block.removeFromTop (captionHeight), caption });
        if (stepped)
            c.setBounds (block.withSizeKeepingCentre (row.getWidth(), d + 18).withY (block.getY() - 6));
        else
        {
            c.setTextBoxStyle (juce::Slider::TextBoxBelow, false, row.getWidth(), valueH);
            c.setBounds (block);
        }
    };

    // Bands 1-5: GAIN, FREQ, Q. Low / High Cut: FREQ, SLOPE, Q.
    if (isCutNode (node))
    {
        layoutRow (freq, "FREQ", false);
        layoutRow (slope, "SLOPE  dB/oct", true);
    }
    else
    {
        layoutRow (gain, "GAIN", false);
        layoutRow (freq, "FREQ", false);
    }

    layoutRow (q, "Q", false);
}


//==============================================================================
namespace
{
    const juce::Colour modeAccent[numModes] = { juce::Colour (0xff4dabf7), juce::Colour (0xff9fc3ea), juce::Colour (0xffffa94d) };

    using juce::ColourGradient;
    using juce::Colour;
    namespace Colours = juce::Colours;

    using juce::Rectangle;
    using juce::Point;
    using juce::Path;

    // DSP chip: dark package with pins on both sides, a pin-1 dot and "DSP"
    void drawChip (juce::Graphics& g, Rectangle<float> box)
    {
        const float size = box.getHeight() * 0.64f;
        const auto body = Rectangle<float> (size, size).withCentre (box.getCentre());
        const float pinLen = size * 0.17f, pinH = size * 0.055f;
        const auto pinColour = Colour (0xff8f97a3);

        g.setColour (pinColour);
        for (int i = 0; i < 5; ++i)
        {
            const float y = body.getY() + size * (0.16f + 0.17f * (float) i);
            g.fillRect (body.getX() - pinLen, y - pinH * 0.5f, pinLen, pinH);
            g.fillRect (body.getRight(), y - pinH * 0.5f, pinLen, pinH);
        }

        const float corner = size * 0.07f;
        g.setColour (Colour (0xff111215));
        g.fillRoundedRectangle (body, corner);
        g.setColour (Colour (0xff626a76));
        g.drawRoundedRectangle (body, corner, juce::jmax (1.2f, size * 0.035f));

        g.setColour (Colour (0xff6d7581));
        const float dot = size * 0.075f;
        g.fillEllipse (body.getX() + size * 0.12f, body.getY() + size * 0.12f, dot, dot);

        g.setColour (Colour (0xffb7bec8));
        g.setFont (uiFont (size * 0.30f, true));
        g.drawText ("DSP", body, juce::Justification::centred);
    }

    // Front view of a transformer: silver frame, copper winding in its window, mounting holes,
    // a dark base with four pins
    void drawTransformerFront (juce::Graphics& g, Rectangle<float> r)
    {
        const float w = r.getWidth(), h = r.getHeight(), cx = r.getCentreX();
        const auto frame = r.withHeight (h * 0.78f);
        const float corner = w * 0.05f;

        // frame
        ColourGradient metal (Colour (0xffe6e9ee), 0.0f, frame.getY(), Colour (0xff8e959f), 0.0f, frame.getBottom(), false);
        g.setGradientFill (metal);
        g.fillRoundedRectangle (frame, corner);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (frame, corner, 0.9f);

        // window with the winding
        const auto window = Rectangle<float> (w * 0.66f, frame.getHeight() * 0.64f).withCentre ({ cx, frame.getCentreY() + frame.getHeight() * 0.03f });
        g.setColour (Colour (0xff0d0d10));
        g.fillRoundedRectangle (window, corner * 0.6f);
        const auto inside = window.reduced (window.getWidth() * 0.06f, window.getHeight() * 0.08f);
        const float bobbinW = inside.getWidth() * 0.08f;
        const auto coil = inside.reduced (bobbinW * 1.2f, 0.0f);
        ColourGradient cu (Colour (0xffb5521f), coil.getX(), 0.0f, Colour (0xffb5521f), coil.getRight(), 0.0f, false);
        cu.addColour (0.3, Colour (0xffe9904e));
        cu.addColour (0.7, Colour (0xffd2763a));
        g.setGradientFill (cu);
        g.fillRoundedRectangle (coil, coil.getWidth() * 0.12f);
        g.setColour (Colour (0xff6e2c10).withAlpha (0.55f));
        for (float x = coil.getX() + 2.0f; x < coil.getRight() - 1.0f; x += juce::jmax (1.6f, coil.getWidth() / 14.0f))
            g.drawVerticalLine ((int) x, coil.getY() + 1.0f, coil.getBottom() - 1.0f);
        g.setColour (Colour (0xfff3dcc0).withAlpha (0.75f));   // light centre band
        g.fillRect (Rectangle<float> (coil.getWidth() * 0.06f, coil.getHeight()).withCentre (coil.getCentre()));
        g.setColour (Colour (0xffe8dcc6));                     // bobbin edges
        g.fillRoundedRectangle (inside.withWidth (bobbinW), 1.0f);
        g.fillRoundedRectangle (inside.withTrimmedLeft (inside.getWidth() - bobbinW), 1.0f);

        // mounting holes
        g.setColour (Colour (0xff17181c));
        const float hole = w * 0.075f;
        for (int side = -1; side <= 1; side += 2)
            g.fillEllipse (Rectangle<float> (hole, hole).withCentre ({ cx + side * w * 0.42f, window.getBottom() - hole * 0.6f }));

        // base and pins
        const auto base = Rectangle<float> (w * 1.06f, h * 0.10f).withCentre ({ cx, frame.getBottom() + h * 0.04f });
        g.setColour (Colour (0xff1b1c21));
        g.fillRoundedRectangle (base, base.getHeight() * 0.3f);
        g.setColour (Colour (0xff4a4d55));
        g.drawRoundedRectangle (base, base.getHeight() * 0.3f, 0.8f);
        g.setColour (Colour (0xffbfc4cc));
        for (const float px : { -0.33f, -0.17f, 0.17f, 0.33f })
            g.fillRect (Rectangle<float> (w * 0.035f, r.getBottom() - base.getBottom()).withPosition (cx + px * w - w * 0.0175f, base.getBottom()));
    }

    // 1073-style pointer knob at 12 o'clock: dotted black skirt, coloured cap, long pointer bar
    void drawPointerKnob (juce::Graphics& g, Point<float> c, float radius, Colour colour)
    {
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillEllipse (c.x - radius, c.y - radius + radius * 0.08f, radius * 2.0f, radius * 2.0f);
        g.setColour (Colour (0xff1c1d21));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (Colour (0xff3a3d44));
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, 0.8f);

        g.setColour (Colour (0xff7d838d));
        for (int i = 0; i < 16; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 16.0f;
            const auto p = c.getPointOnCircumference (radius * 0.84f, a);
            g.fillEllipse (p.x - radius * 0.05f, p.y - radius * 0.05f, radius * 0.1f, radius * 0.1f);
        }

        const float capR = radius * 0.64f;
        ColourGradient cap (colour.brighter (0.45f), c.x - capR * 0.5f, c.y - capR * 0.6f, colour.darker (0.55f), c.x + capR * 0.6f, c.y + capR * 0.8f, true);
        g.setGradientFill (cap);
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);

        // pointer bar, vertical (12 o'clock), longer than the cap
        const auto bar = Rectangle<float> (radius * 0.36f, radius * 1.9f).withCentre (c);
        ColourGradient barFill (colour.darker (0.15f), bar.getX(), 0.0f, colour.darker (0.6f), bar.getRight(), 0.0f, false);
        g.setGradientFill (barFill);
        g.fillRoundedRectangle (bar, bar.getWidth() * 0.5f);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.drawRoundedRectangle (bar, bar.getWidth() * 0.5f, 0.7f);
        g.setColour (Colours::white.withAlpha (0.9f));
        g.fillRoundedRectangle (Rectangle<float> (bar.getWidth() * 0.32f, bar.getHeight() * 0.4f)
                                    .withCentre ({ c.x, bar.getY() + bar.getHeight() * 0.26f }), bar.getWidth() * 0.16f);
    }

    // A glass valve with a glowing filament seen through the plate's window
    void drawValve (juce::Graphics& g, Rectangle<float> r, float glow)
    {
        const float w = r.getWidth(), cx = r.getCentreX();
        const auto base = Rectangle<float> (w * 1.06f, r.getHeight() * 0.11f).withCentre ({ cx, r.getBottom() - r.getHeight() * 0.13f });
        const auto glass = r.withBottom (base.getY() + 1.0f);

        Path env;
        env.startNewSubPath (glass.getX(), glass.getBottom());
        env.lineTo (glass.getX(), glass.getY() + w * 0.5f);
        env.addArc (glass.getX(), glass.getY(), w, w, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
        env.lineTo (glass.getRight(), glass.getBottom());
        env.closeSubPath();

        // amber glass, lit from the filament
        ColourGradient gl (Colour (0xff3b1e10).withAlpha (0.85f), glass.getX(), 0.0f, Colour (0xff3b1e10).withAlpha (0.85f), glass.getRight(), 0.0f, false);
        gl.addColour (0.5, Colour (0xff8a4a22).withAlpha (0.55f + 0.3f * glow));
        g.setGradientFill (gl);
        g.fillPath (env);
        g.setColour (Colour (0xffd9a07a).withAlpha (0.55f));
        g.strokePath (env, juce::PathStrokeType (juce::jmax (0.9f, w * 0.03f)));

        // getter dot at the top
        g.setColour (Colour (0xffb8bcc4).withAlpha (0.8f));
        const float dot = w * 0.11f;
        g.fillEllipse (Rectangle<float> (dot, dot).withCentre ({ cx, glass.getY() + w * 0.1f }));

        // plate with a window
        const auto plate = Rectangle<float> (w * 0.6f, glass.getHeight() * 0.42f).withCentre ({ cx, glass.getY() + glass.getHeight() * 0.56f });
        g.setColour (Colour (0xff283240));
        g.fillRoundedRectangle (plate, w * 0.06f);
        g.setColour (Colour (0xff6d7f96));
        g.drawRoundedRectangle (plate, w * 0.06f, juce::jmax (0.9f, w * 0.03f));

        // filament: bright core and a glow that grows with Intensity
        const auto fil = Rectangle<float> (w * 0.07f, plate.getHeight() * 0.68f).withCentre (plate.getCentre());
        ColourGradient halo (Colour (0xffff9a3c).withAlpha (0.35f + 0.5f * glow), cx, plate.getCentreY(),
                             Colour (0xffff9a3c).withAlpha (0.0f), cx + plate.getWidth() * 0.55f, plate.getCentreY(), true);
        g.setGradientFill (halo);
        g.fillRoundedRectangle (plate.reduced (1.0f), w * 0.06f);
        g.setColour (Colour (0xffffd889).withAlpha (0.7f + 0.3f * glow));
        g.fillRoundedRectangle (fil, fil.getWidth() * 0.5f);

        // black base with four pins
        g.setColour (Colour (0xff0c0c0e));
        g.fillRoundedRectangle (base, base.getHeight() * 0.25f);
        g.setColour (Colour (0xff4c4c54));
        g.drawHorizontalLine ((int) base.getY() + 1, base.getX() + 1.0f, base.getRight() - 1.0f);
        g.setColour (Colour (0xffb7bcc4));
        for (int i = 0; i < 4; ++i)
            g.fillRect (Rectangle<float> (w * 0.07f, r.getBottom() - base.getBottom())
                            .withPosition (base.getX() + base.getWidth() * (0.2f + 0.2f * (float) i) - w * 0.035f, base.getBottom()));
    }
}

void ModeIcon::setMode (int newMode, float newGlow)
{
    newMode = juce::jlimit (0, numModes - 1, newMode);
    newGlow = juce::jlimit (0.0f, 1.0f, newGlow);
    if (newMode != mode || std::abs (newGlow - glow) > 0.02f)
    {
        mode = newMode;
        glow = newGlow;
        repaint();
    }
}

void ModeIcon::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (1.0f);

    // No box: a soft coloured glow behind the gear that fades into the background (as in the mockup)
    const Colour tint = mode == modeDigital ? Colour (0xff1f4a32)               // dark green
                      : mode == modeAnalog  ? Colour (0xff3e5268)               // blue-grey
                                            : Colour (0xff6a2a12).interpolatedWith (Colour (0xff8a3a16), glow); // red-brown
    {
        juce::Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (1.0f, b.getHeight() / b.getWidth(), b.getCentreX(), b.getCentreY()));
        ColourGradient bg (tint.withAlpha (0.95f), b.getCentreX(), b.getCentreY(),
                           tint.withAlpha (0.0f), b.getCentreX() + b.getWidth() * 0.5f, b.getCentreY(), true);
        bg.addColour (0.55, tint.withAlpha (0.6f));
        g.setGradientFill (bg);
        g.fillEllipse (juce::Rectangle<float> (b.getWidth(), b.getWidth()).withCentre (b.getCentre()));
    }

    const auto inner = b.reduced (b.getWidth() * 0.06f, b.getHeight() * 0.12f);

    if (mode == modeDigital)
    {
        drawChip (g, inner);
    }
    else if (mode == modeAnalog)
    {
        // Transformer in the middle; each knob halfway between the box edge and the transformer,
        // centred vertically
        const float th = inner.getHeight() * 0.92f, tw = th * 0.95f;
        const auto t = Rectangle<float> (tw, th).withCentre (inner.getCentre());
        drawTransformerFront (g, t);
        const float kr = juce::jmin (inner.getHeight() * 0.22f, (t.getX() - b.getX()) * 0.42f);
        drawPointerKnob (g, { (b.getX() + t.getX()) * 0.5f, b.getCentreY() }, kr, Colour (0xffb3342b));
        drawPointerKnob (g, { (t.getRight() + b.getRight()) * 0.5f, b.getCentreY() }, kr, Colour (0xff3c6fc0));
    }
    else
    {
        const float vh = inner.getHeight() * 1.02f, vw = vh * 0.42f;
        for (int i = -1; i <= 1; i += 2)
            drawValve (g, Rectangle<float> (vw, vh).withCentre ({ inner.getCentreX() + (float) i * vw * 0.72f, inner.getCentreY() }), glow);
    }
}

//==============================================================================
Gab1Editor::Gab1Editor (Gab1Processor& p)
    : AudioProcessorEditor (&p), proc (p), graph (p)
{
    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (graph);
    graph.onNodeSelected = [this] (int n) { selectNode (n); };

    for (int n = 0; n < numNodes; ++n)
    {
        auto strip = std::make_unique<NodeStrip> (proc, n);
        strip->onSelect = [this] (int sel) { selectNode (sel); };
        addAndMakeVisible (*strip);
        strips[(size_t) n] = std::move (strip);
    }

    // Display range selector: +/-6, 12, 18, 24 dB. Only the graph's scale; never limits GAIN.
    for (size_t i = 0; i < rangeButtons.size(); ++i)
    {
        auto& b = rangeButtons[i];
        const int db = Gab1Processor::displayRanges[i];
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonOnColourId, colours::text);
        b.setButtonText (plusMinus (db));
        b.onClick = [this, db] { setDisplayRange (db); };
        addAndMakeVisible (b);
    }
    updateRangeButtons();

    // EQ on/off for the whole plugin (the same switch as the DAW's bypass)
    eqOnButton.setButtonText ("EQ");
    eqOnButton.setTooltip ("Switch the whole EQ on or off to compare");
    eqOnButton.onClick = [this]
    {
        if (auto* bypass = proc.apvts.getParameter (bypassId))
        {
            bypass->beginChangeGesture();
            bypass->setValueNotifyingHost (eqOnButton.getToggleState() ? 0.0f : 1.0f);
            bypass->endChangeGesture();
        }
        updateEqOnButton();
    };
    addAndMakeVisible (eqOnButton);
    updateEqOnButton();

    // IMPACT: scales all bell gains together. 0% (12 o'clock) = as set, +100% = double,
    // -100% = flat, -200% = mirror image
    styleKnob (impactKnob, colours::curve, true); // 12 o'clock = 0% = your settings as made
    addAndMakeVisible (impactKnob);
    impactAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, impactId, impactKnob);
    setDoubleClickToDefault (impactKnob, proc.apvts.getParameter (impactId));

    styleKnob (outputKnob, colours::curve, true);
    addAndMakeVisible (outputKnob);
    outputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, outputGainId, outputKnob);
    setDoubleClickToDefault (outputKnob, proc.apvts.getParameter (outputGainId));

    // Colour: Mode drop-down, picture of the selected gear, Intensity knob
    modeAttachment = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter (modeId),
                                                                  [this] (float) { updateColourControls(); });
    {
        const char* names[3] = { "Digital", "Analog", "Tube" };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = modeButtons[(size_t) i];
            b.setButtonText (names[i]);
            b.setClickingTogglesState (false);
            b.setColour (juce::TextButton::buttonOnColourId, modeAccent[i]);
            b.setTooltip (i == 0 ? "The EQ exactly as it is" : i == 1 ? "Transformer / transistor colour" : "Valve warmth");
            b.onClick = [this, i] { modeAttachment->setValueAsCompleteGesture ((float) i); };
            addAndMakeVisible (b);
        }
    }

    addAndMakeVisible (modeIcon);

    styleKnob (intensityKnob, colours::curve, false);
    addAndMakeVisible (intensityKnob);
    intensityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, intensityId, intensityKnob);
    setDoubleClickToDefault (intensityKnob, proc.apvts.getParameter (intensityId));
    updateColourControls();

    selectNode (3);

    setResizable (true, true);
    setResizeLimits (954, 702, 1908, 1404);   // 90% .. 180% of 1060 x 780
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (baseWidth, baseHeight);

    startTimerHz (15);
}

Gab1Editor::~Gab1Editor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void Gab1Editor::selectNode (int node)
{
    graph.setSelectedNode (node);
    for (int n = 0; n < numNodes; ++n)
        strips[(size_t) n]->setSelected (n == node);
}

void Gab1Editor::setDisplayRange (int db)
{
    proc.setDisplayRangeDb (db);
    updateRangeButtons();
    graph.refresh();
}

void Gab1Editor::updateEqOnButton()
{
    const bool on = ! proc.isEqBypassed();
    eqOnButton.setToggleState (on, juce::dontSendNotification);
    eqOnButton.setButtonText (on ? "EQ ON" : "EQ OFF");
}

// Follows the Mode (also when it is automated or restored by the DAW)
void Gab1Editor::updateColourControls()
{
    const int mode = proc.getMode();
    const float glow = (float) (proc.apvts.getRawParameterValue (intensityId)->load() / 100.0);

    modeIcon.setMode (mode, mode == modeDigital ? 0.5f : 0.25f + 0.75f * glow);

    if (mode != shownMode)
    {
        shownMode = mode;
        for (int i = 0; i < 3; ++i)
            modeButtons[(size_t) i].setToggleState (i == mode, juce::dontSendNotification);
        const bool active = mode != modeDigital;
        intensityKnob.setEnabled (active);        // greyed out in Digital
        intensityKnob.setAlpha (active ? 1.0f : 0.3f);
        intensityKnob.setColour (juce::Slider::rotarySliderFillColourId, active ? juce::Colour (modeAccent[mode]) : colours::textDim);
        repaint (colourPanel);
    }
}

void Gab1Editor::updateRangeButtons()
{
    const int range = proc.getDisplayRangeDb();
    for (size_t i = 0; i < rangeButtons.size(); ++i)
        rangeButtons[i].setToggleState (range == Gab1Processor::displayRanges[i], juce::dontSendNotification);
}

void Gab1Editor::timerCallback()
{
    for (auto& s : strips)
        s->refresh();

    updateRangeButtons(); // follows session recall too
    updateEqOnButton();   // follows the DAW's bypass too
    updateColourControls();
}

void Gab1Editor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header
    auto header = headerArea.reduced (14, 0);
    g.setColour (colours::text);
    g.setFont (uiFont (22.0f, true));
    g.drawText ("GAB-2 EQ", header.removeFromLeft (118), juce::Justification::centredLeft);
    g.setColour (colours::textDim);
    g.setFont (uiFont (11.0f));
    g.drawText ("ELTEKO SOUND DESIGN", header.removeFromLeft (150), juce::Justification::centredLeft);

    const auto hintArea = header.withRight (eqOnButton.getX() - 10);
    g.setFont (uiFont (11.0f));
    g.drawText ("Drag: freq & gain    Wheel: Q    Double-click: on/off    Shift: fine",
                hintArea, juce::Justification::centred);

    g.setFont (uiFont (10.5f, true));
    g.drawText ("DISPLAY", rangeLabelArea, juce::Justification::centredRight);

    // MODE column (left) and IMPACT / OUTPUT (right): no boxes, straight on the background
    g.setColour (colours::textDim);
    g.setFont (uiFont (10.5f, true));
    g.drawText ("MODE", modeCaption, juce::Justification::centred);
    g.setColour (proc.getMode() == modeDigital ? colours::textDim.withAlpha (0.45f) : colours::textDim);
    g.drawText ("INTENSITY", intensityCaption, juce::Justification::centred);
    g.setColour (colours::textDim);
    g.drawText ("IMPACT", impactCaption, juce::Justification::centred);
    g.drawText ("OUTPUT", outputCaption, juce::Justification::centred);
}

void Gab1Editor::resized()
{
    auto area = getLocalBounds().reduced (12);

    headerArea = area.removeFromTop (34);
    area.removeFromTop (6);

    // Range buttons at the right of the header
    auto header = headerArea.reduced (2, 5);
    // (54 px each: about 13% narrower than the old 62 px, so four fit)
    for (int i = (int) rangeButtons.size() - 1; i >= 0; --i)
    {
        rangeButtons[(size_t) i].setBounds (header.removeFromRight (54));
        header.removeFromRight (i > 0 ? 4 : 8);
    }
    rangeLabelArea = header.removeFromRight (56);
    header.removeFromRight (18);
    eqOnButton.setBounds (header.removeFromRight (92));

    auto controls = area.removeFromBottom (juce::roundToInt (area.getHeight() * 0.44f));
    area.removeFromBottom (10);
    graph.setBounds (area);

    // Sizes that follow the window: knobs at half the window's rate, value text at a quarter
    const float windowScale = (float) getWidth() / (float) baseWidth;
    const float knobScale = knobScaleFor (windowScale);
    lookAndFeel.valueFontScale = textScaleFor (windowScale);
    const int valueH = juce::roundToInt (16.0f * lookAndFeel.valueFontScale);
    const int captionH = 14;

    // MODE column on the far left, IMPACT / OUTPUT on the far right, the 7 band strips centred between
    const int sideW = juce::roundToInt (controls.getWidth() * 0.112f);
    const int sideGap = juce::roundToInt (10.0f * windowScale);
    colourPanel = controls.removeFromLeft (sideW);
    controls.removeFromLeft (sideGap);
    outputPanel = controls.removeFromRight (sideW);
    controls.removeFromRight (sideGap);

    const int gap = juce::roundToInt (8.0f * windowScale);
    const int stripW = (controls.getWidth() - gap * (numNodes - 1)) / numNodes;
    auto stripArea = controls.withSizeKeepingCentre (stripW * numNodes + gap * (numNodes - 1), controls.getHeight());
    const int stripKnob = juce::roundToInt (50.0f * knobScale);
    for (auto& s : strips)
    {
        s->setBounds (stripArea.removeFromLeft (stripW));
        s->setKnobSizes (stripKnob, valueH);
        stripArea.removeFromLeft (gap);
    }

    // Caption, knob and value as one tight block (caption close to the ring, value close below)
    const int sideKnob = juce::jmin (juce::roundToInt (70.0f * knobScale), sideW - 8);
    const int blockH = captionH + sideKnob + 4 + valueH;
    auto placeBlock = [&] (juce::Rectangle<int> half, juce::Rectangle<int>& caption, juce::Slider& knob)
    {
        auto block = half.withSizeKeepingCentre (half.getWidth(), blockH);
        caption = block.removeFromTop (captionH);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, half.getWidth(), valueH);
        knob.setBounds (block);
    };

    // IMPACT in the upper half, OUTPUT in the lower half
    auto upper = outputPanel.withHeight (outputPanel.getHeight() / 2);
    auto lower = outputPanel.withTrimmedTop (outputPanel.getHeight() / 2);
    placeBlock (upper, impactCaption, impactKnob);
    placeBlock (lower, outputCaption, outputKnob);

    // MODE: caption, three slim buttons, the picture; INTENSITY lines up exactly with OUTPUT
    {
        const auto lowerLeft = colourPanel.withTrimmedTop (colourPanel.getHeight() / 2);
        placeBlock (lowerLeft, intensityCaption, intensityKnob);

        auto col = colourPanel;
        col.removeFromTop (juce::roundToInt (4.0f * windowScale));
        modeCaption = col.removeFromTop (captionH);
        col.removeFromTop (3);
        const int buttonW = juce::jmin (col.getWidth() - 12, juce::roundToInt (76.0f * knobScale));
        const int buttonH = juce::roundToInt (19.0f * knobScale);
        for (auto& b : modeButtons)
        {
            b.setBounds (col.removeFromTop (buttonH).withSizeKeepingCentre (buttonW, buttonH));
            col.removeFromTop (3);
        }

        auto iconSpace = col.withBottom (intensityCaption.getY()).reduced (0, 5);
        const int iconW = juce::jmin (col.getWidth() - 10, juce::roundToInt (iconSpace.getHeight() / 0.78f));
        const int iconH = juce::jmin (iconSpace.getHeight(), juce::roundToInt (iconW * 0.78f));
        modeIcon.setBounds (iconSpace.withSizeKeepingCentre (iconW, iconH));
    }
}
