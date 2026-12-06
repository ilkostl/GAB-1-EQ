// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#include "PluginEditor.h"

using namespace gab1;

namespace
{
    constexpr int baseWidth = 1180, baseHeight = 700;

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
    g.setFont (uiFont (12.0f, true));
    const float rightPad = bounds.getWidth() > 90.0f ? h * 0.85f : 4.0f;
    g.drawText (getButtonText(), bounds.withTrimmedLeft (h * 0.85f).withTrimmedRight (rightPad), juce::Justification::centred);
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

    // Icon: the curve shape currently selected
    const auto r = bounds.reduced (5.0f, 7.0f);
    juce::Path p;
    if (! shelf)
    {
        p.startNewSubPath (r.getX(), r.getBottom());
        p.cubicTo (r.getCentreX() - r.getWidth() * 0.15f, r.getBottom(),
                   r.getCentreX() - r.getWidth() * 0.18f, r.getY(), r.getCentreX(), r.getY());
        p.cubicTo (r.getCentreX() + r.getWidth() * 0.18f, r.getY(),
                   r.getCentreX() + r.getWidth() * 0.15f, r.getBottom(), r.getRight(), r.getBottom());
    }
    else
    {
        const float yHigh = r.getY(), yLow = r.getBottom();
        const float y0 = isLow ? yHigh : yLow, y1 = isLow ? yLow : yHigh;
        p.startNewSubPath (r.getX(), y0);
        p.lineTo (r.getCentreX() - r.getWidth() * 0.22f, y0);
        p.cubicTo (r.getCentreX(), y0, r.getCentreX(), y1, r.getCentreX() + r.getWidth() * 0.22f, y1);
        p.lineTo (r.getRight(), y1);
    }

    g.setColour (shelf ? colour : colours::text);
    g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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

    auto area = getLocalBounds().reduced (8);
    auto header = area.removeFromTop (26);
    if (shapeButton != nullptr)
    {
        shapeButton->setBounds (header.removeFromRight (32));
        header.removeFromRight (4);
    }
    power.setBounds (header);
    area.removeFromTop (6);

    const int rowHeight = area.getHeight() / 3;
    const int captionHeight = 14;

    auto layoutRow = [&] (juce::Component& c, const juce::String& caption, bool isCombo)
    {
        auto row = area.removeFromTop (rowHeight).withTrimmedBottom (4);
        captions.push_back ({ row.removeFromTop (captionHeight), caption });

        if (isCombo)
            c.setBounds (row.withSizeKeepingCentre (juce::jmin (row.getWidth(), 100), 24));
        else
            c.setBounds (row);
    };

    layoutRow (freq, "FREQ", false);

    if (isCutNode (node))
        layoutRow (slope, "SLOPE  dB/oct", false);
    else
        layoutRow (gain, "GAIN", false);

    layoutRow (q, "Q", false);
}


//==============================================================================
namespace
{
    const juce::Colour modeAccent[numModes] = { juce::Colour (0xff4dabf7), juce::Colour (0xffe3d6a8), juce::Colour (0xffffa94d) };

    // One glass valve standing in the given area, glowing from its filament
    void drawTube (juce::Graphics& g, juce::Rectangle<float> r, float glow)
    {
        const float w = r.getWidth(), cx = r.getCentreX();
        const float baseH = r.getHeight() * 0.16f;
        const auto glass = r.withTrimmedBottom (baseH * 0.9f);

        // Envelope: straight sides with a round top
        juce::Path env;
        const float rad = w * 0.5f;
        env.startNewSubPath (glass.getX(), glass.getBottom());
        env.lineTo (glass.getX(), glass.getY() + rad);
        env.addArc (glass.getX(), glass.getY(), w, w, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
        env.lineTo (glass.getRight(), glass.getBottom());
        env.closeSubPath();

        juce::ColourGradient halo (juce::Colour (0xffffb454).withAlpha (0.25f + 0.55f * glow), cx, glass.getCentreY() + glass.getHeight() * 0.1f,
                                   juce::Colour (0xff3a2210).withAlpha (0.55f), cx, glass.getY(), true);
        halo.addColour (0.55, juce::Colour (0xffc9702a).withAlpha (0.20f + 0.25f * glow));
        g.setGradientFill (halo);
        g.fillPath (env);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.strokePath (env, juce::PathStrokeType (1.2f));

        // Glass highlight
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawLine (glass.getX() + w * 0.2f, glass.getY() + rad * 0.9f, glass.getX() + w * 0.2f, glass.getBottom() - glass.getHeight() * 0.2f, 1.4f);

        // Plate (metal box) and filament
        const auto plate = juce::Rectangle<float> (w * 0.5f, glass.getHeight() * 0.5f).withCentre ({ cx, glass.getCentreY() + glass.getHeight() * 0.08f });
        g.setColour (juce::Colour (0xff8d939c).withAlpha (0.85f));
        g.drawRoundedRectangle (plate, 1.5f, 1.2f);
        g.setColour (juce::Colour (0xffffd9a0).withAlpha (0.55f + 0.45f * glow));
        g.drawLine (cx, plate.getY() + 2.0f, cx, plate.getBottom() - 2.0f, 1.6f);
        g.drawLine (cx - w * 0.12f, plate.getCentreY(), cx + w * 0.12f, plate.getCentreY(), 1.0f);

        // Base and pins
        const auto base = juce::Rectangle<float> (w * 1.05f, baseH).withCentre ({ cx, r.getBottom() - baseH * 0.5f - 2.0f });
        g.setColour (juce::Colour (0xff23262c));
        g.fillRoundedRectangle (base, 2.0f);
        g.setColour (juce::Colour (0xff555b66));
        g.drawRoundedRectangle (base, 2.0f, 1.0f);
        g.setColour (juce::Colour (0xffb0b6c0));
        for (int i = -1; i <= 1; ++i)
            g.drawLine (cx + i * w * 0.25f, base.getBottom(), cx + i * w * 0.25f, base.getBottom() + 2.0f, 1.2f);
    }

    // Transformer: the schematic symbol (two coils on an iron core)
    void drawTransformer (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour ink)
    {
        const float cx = r.getCentreX();
        const int bumps = 4;
        const float step = r.getHeight() / (float) bumps;
        const float rad = step * 0.5f;
        const float gap = r.getWidth() * 0.17f;

        g.setColour (ink);
        for (int side = -1; side <= 1; side += 2)
        {
            const float x = cx + side * (gap + rad * 0.2f);
            juce::Path coil;
            for (int i = 0; i < bumps; ++i)
            {
                const float y0 = r.getY() + i * step;
                // half circles bulging away from the core
                coil.addCentredArc (x, y0 + rad, rad, rad, 0.0f, side < 0 ? juce::MathConstants<float>::pi : 0.0f,
                                    side < 0 ? juce::MathConstants<float>::twoPi : juce::MathConstants<float>::pi, i == 0);
            }
            g.strokePath (coil, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (x, r.getY() - 3.0f, x, r.getY(), 1.4f);
            g.drawLine (x, r.getBottom(), x, r.getBottom() + 3.0f, 1.4f);
        }
        g.drawLine (cx - 1.8f, r.getY() - 1.0f, cx - 1.8f, r.getBottom() + 1.0f, 1.3f);
        g.drawLine (cx + 1.8f, r.getY() - 1.0f, cx + 1.8f, r.getBottom() + 1.0f, 1.3f);
    }

    void drawKnob (juce::Graphics& g, juce::Point<float> c, float radius, float angle, juce::Colour cap)
    {
        g.setColour (juce::Colour (0xff0d0f12));
        g.fillEllipse (c.x - radius - 1.5f, c.y - radius - 1.5f, 2.0f * radius + 3.0f, 2.0f * radius + 3.0f);
        juce::ColourGradient grad (cap.brighter (0.35f), c.x - radius * 0.4f, c.y - radius * 0.5f, cap.darker (0.5f), c.x + radius * 0.6f, c.y + radius * 0.7f, false);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - radius, c.y - radius, 2.0f * radius, 2.0f * radius);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawLine (c.x, c.y, c.x + std::sin (angle) * radius * 0.9f, c.y - std::cos (angle) * radius * 0.9f, 1.5f);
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
    const auto b = getLocalBounds().toFloat().reduced (0.5f);
    const auto accent = modeAccent[mode];

    juce::ColourGradient bg (juce::Colour (0xff23272f), b.getX(), b.getY(), juce::Colour (0xff14161b), b.getX(), b.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (colours::gridStrong);
    g.drawRoundedRectangle (b, 5.0f, 1.0f);

    // Four small screws, like a faceplate
    g.setColour (juce::Colour (0xff5b626e));
    for (auto p : { b.getTopLeft().translated (5.0f, 5.0f), b.getTopRight().translated (-5.0f, 5.0f),
                    b.getBottomLeft().translated (5.0f, -5.0f), b.getBottomRight().translated (-5.0f, -5.0f) })
        g.fillEllipse (p.x - 1.6f, p.y - 1.6f, 3.2f, 3.2f);

    auto inner = b.reduced (10.0f, 7.0f);

    if (mode == modeDigital)
    {
        // Small LCD with a sampled (stepped) sine wave
        auto lcd = inner;
        g.setColour (juce::Colour (0xff0b1620));
        g.fillRoundedRectangle (lcd, 3.0f);
        g.setColour (accent.withAlpha (0.12f));
        for (int i = 1; i < 4; ++i)
            g.drawHorizontalLine ((int) (lcd.getY() + lcd.getHeight() * i / 4.0f), lcd.getX() + 2.0f, lcd.getRight() - 2.0f);

        auto wave = lcd.reduced (5.0f, 6.0f);
        juce::Path steps;
        const int n = 16;
        for (int i = 0; i < n; ++i)
        {
            const float x0 = wave.getX() + wave.getWidth() * i / (float) n;
            const float x1 = wave.getX() + wave.getWidth() * (i + 1) / (float) n;
            const float v = std::sin ((i + 0.5f) / (float) n * juce::MathConstants<float>::twoPi * 1.5f);
            const float y = wave.getCentreY() - v * wave.getHeight() * 0.5f;
            if (i == 0) steps.startNewSubPath (x0, y); else steps.lineTo (x0, y);
            steps.lineTo (x1, y);
        }
        g.setColour (accent.withAlpha (0.35f));
        g.strokePath (steps, juce::PathStrokeType (3.4f));
        g.setColour (accent);
        g.strokePath (steps, juce::PathStrokeType (1.5f));
    }
    else if (mode == modeAnalog)
    {
        // Vintage module: two knobs and a transformer
        const auto left = inner.removeFromLeft (inner.getWidth() * 0.58f);
        const auto kr = juce::jmin (left.getHeight() * 0.27f, left.getWidth() * 0.19f);
        drawKnob (g, { left.getX() + left.getWidth() * 0.27f, left.getCentreY() }, kr, -0.7f, juce::Colour (0xff7d8794));
        drawKnob (g, { left.getX() + left.getWidth() * 0.75f, left.getCentreY() }, kr, 0.9f, juce::Colour (0xffb9423a));

        g.setColour (juce::Colour (0xff3a404b));
        g.drawVerticalLine ((int) inner.getX() - 2, inner.getY() + 2.0f, inner.getBottom() - 2.0f);
        drawTransformer (g, inner.reduced (inner.getWidth() * 0.08f, inner.getHeight() * 0.18f),
                         accent.withAlpha (0.55f + 0.4f * glow));
    }
    else
    {
        // Two glowing tubes
        const float tubeW = inner.getHeight() * 0.62f;
        const float spacing = tubeW * 1.45f;
        const auto c = inner.getCentre();
        for (int i = -1; i <= 1; i += 2)
            drawTube (g, juce::Rectangle<float> (tubeW, inner.getHeight()).withCentre ({ c.x + i * spacing * 0.5f, c.y }), glow);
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

    // Display range selector
    for (auto* b : { &range6Button, &range18Button })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, colours::text);
        addAndMakeVisible (*b);
    }
    range6Button.setButtonText (plusMinus (6));
    range18Button.setButtonText (plusMinus (18));
    range6Button.onClick  = [this] { setDisplayRange (6); };
    range18Button.onClick = [this] { setDisplayRange (18); };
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
    setResizeLimits (980, 581, 1900, 1146);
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
    range6Button.setToggleState (range == 6, juce::dontSendNotification);
    range18Button.setToggleState (range == 18, juce::dontSendNotification);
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

    // Output panel
    const auto panel = outputPanel.toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (panel, 7.0f);
    g.setColour (colours::textDim);
    g.setFont (uiFont (10.5f, true));
    const auto colourBox = colourPanel.toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (colourBox, 7.0f);
    g.setColour (colours::textDim);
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
    range18Button.setBounds (header.removeFromRight (62));
    header.removeFromRight (4);
    range6Button.setBounds (header.removeFromRight (62));
    header.removeFromRight (8);
    rangeLabelArea = header.removeFromRight (56);
    header.removeFromRight (18);
    eqOnButton.setBounds (header.removeFromRight (92));

    auto controls = area.removeFromBottom (juce::roundToInt (area.getHeight() * 0.44f));
    area.removeFromBottom (10);
    graph.setBounds (area);

    const int gap = 8;
    const int numColumns = numNodes + 2;
    const int columnWidth = (controls.getWidth() - gap * (numColumns - 1)) / numColumns;

    for (auto& s : strips)
    {
        s->setBounds (controls.removeFromLeft (columnWidth));
        controls.removeFromLeft (gap);
    }

    colourPanel = controls.removeFromLeft (columnWidth);
    controls.removeFromLeft (gap);
    outputPanel = controls;

    // COLOUR: Mode drop-down on top, picture of the gear, Intensity below
    {
        auto col = colourPanel.reduced (8);
        modeCaption = col.removeFromTop (16);
        for (auto& b : modeButtons)
        {
            b.setBounds (col.removeFromTop (21));
            col.removeFromTop (2);
        }
        col.removeFromTop (6);
        const int iconH = juce::jlimit (36, 56, col.getHeight() / 4);
        modeIcon.setBounds (col.removeFromTop (iconH));
        col.removeFromTop (6);
        intensityCaption = col.removeFromTop (16);
        const int knob = juce::jmin (col.getWidth() - 8, col.getHeight() - 22, 86);
        intensityKnob.setBounds (col.withSizeKeepingCentre (knob + 24, knob + 20));
    }

    // IMPACT on top, OUTPUT below
    auto column = outputPanel.reduced (8);
    auto upper = column.removeFromTop (column.getHeight() / 2);
    auto lower = column;
    impactCaption = upper.removeFromTop (16);
    outputCaption = lower.removeFromTop (16);
    const int knobSize = juce::jmin (outputPanel.getWidth() - 40, upper.getHeight() - 22, 86);
    impactKnob.setBounds (upper.withSizeKeepingCentre (knobSize + 24, knobSize + 20));
    outputKnob.setBounds (lower.withSizeKeepingCentre (knobSize + 24, knobSize + 20));
}
