// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#include "PluginEditor.h"

using namespace gab1;

namespace
{
    constexpr int baseWidth = 1100, baseHeight = 780;   // (40 px wider than before: room for the level meter)

    // Above the base size knobs grow at half the rate of the window and value text at a quarter.
    // Below it, both shrink at the full rate (down to 70%), so the smallest window still fits.
    constexpr float minWindowScale = 0.7f;
    float knobScaleFor (float windowScale)  { return windowScale < 1.0f ? windowScale : 1.0f + 0.5f * (windowScale - 1.0f); }
    float textScaleFor (float windowScale)  { return windowScale < 1.0f ? windowScale : 1.0f + 0.25f * (windowScale - 1.0f); }
    float fixedScaleFor (float windowScale) { return juce::jmin (1.0f, windowScale); }

    // "35", "110", ".36", "1.6", "12" ...: numbers as on the classic EQ's front panel
    juce::String stepLabel (double hz, bool inKHz)
    {
        if (! inKHz)
            return juce::String (juce::roundToInt (hz));
        auto t = juce::String (hz / 1000.0, 2);
        while (t.containsChar ('.') && (t.endsWithChar ('0') || t.endsWithChar ('.')))
            t = t.dropLastCharacters (1);
        if (t.startsWith ("0."))
            t = t.substring (1);
        return t;
    }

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
    g.setFont (uiFont (12.0f * textScale, true));
    const bool narrow = bounds.getWidth() < 90.0f * textScale;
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

    // Bell and shelves alike in the band colour
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (juce::jmax (1.6f, bounds.getHeight() * 0.075f),
                                           juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
void TickBox::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const float box = juce::jmin (b.getHeight() * 0.55f, b.getWidth() * 0.45f);
    const auto square = juce::Rectangle<float> (box, box).withCentre ({ b.getX() + box * 0.5f + 0.5f, b.getCentreY() });

    g.setColour (on ? accent : colours::panelLight.brighter (highlighted ? 0.25f : 0.0f));
    g.fillRoundedRectangle (square, 2.5f);
    g.setColour (on ? accent.darker (0.4f) : colours::gridStrong.brighter (highlighted ? 0.4f : 0.15f));
    g.drawRoundedRectangle (square, 2.5f, 1.0f);

    if (on)
    {
        juce::Path tick;
        const auto r = square.reduced (box * 0.22f);
        tick.startNewSubPath (r.getX(), r.getCentreY());
        tick.lineTo (r.getX() + r.getWidth() * 0.38f, r.getBottom());
        tick.lineTo (r.getRight(), r.getY());
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.strokePath (tick, juce::PathStrokeType (juce::jmax (1.3f, box * 0.14f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (on ? colours::text : colours::textDim.brighter (highlighted ? 0.3f : 0.0f));
    g.setFont (labelFont (b.getHeight()));
    g.drawText (getButtonText(), b.withTrimmedLeft (box + juce::jmax (2.0f, box * 0.25f)), juce::Justification::centredLeft, false);
}

//==============================================================================
LevelMeter::LevelMeter (Gab1Processor& p) : proc (p)
{
    for (auto* b : { &inButton, &outButton })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, colours::text);
        b->setColour (juce::TextButton::textColourOnId, colours::background);
        addAndMakeVisible (*b);
    }
    inButton.setTooltip ("Meter: the level going into the EQ (after INPUT)");
    outButton.setTooltip ("Meter: the level leaving GAB-2");
    inButton.onClick = [this] { setSource (true); };
    outButton.onClick = [this] { setSource (false); };
    setSource (proc.apvts.state.getProperty ("meterSource", "out").toString() == "in");
    startTimerHz (30);
}

void LevelMeter::setSource (bool input)
{
    inButton.setToggleState (input, juce::dontSendNotification);
    outButton.setToggleState (! input, juce::dontSendNotification);
    proc.apvts.state.setProperty ("meterSource", input ? "in" : "out", nullptr);
    for (int ch = 0; ch < 2; ++ch)
    {
        proc.takeMeterPeak (input, ch);   // start fresh
        levelDb[(size_t) ch] = holdDb[(size_t) ch] = minDb;
    }
    repaint();
}

void LevelMeter::timerCallback()
{
    // Fast up, falling about 20 dB a second; the peak line holds for a second
    const bool input = showsInput();
    const int numCh = juce::jmax (1, proc.getTotalNumOutputChannels());
    for (int ch = 0; ch < 2; ++ch)
    {
        const float peak = proc.takeMeterPeak (input, juce::jmin (ch, numCh - 1));
        const float db = juce::jlimit (minDb, maxDb + 6.0f, juce::Decibels::gainToDecibels (peak, minDb));
        auto& l = levelDb[(size_t) ch];
        l = db > l ? db : juce::jmax (db, l - 20.0f / 30.0f);
        if (db >= holdDb[(size_t) ch]) { holdDb[(size_t) ch] = db; holdTicks[(size_t) ch] = 30; }
        else if (--holdTicks[(size_t) ch] <= 0) holdDb[(size_t) ch] = juce::jmax (minDb, holdDb[(size_t) ch] - 1.0f);
    }
    repaint (pillars);
}

void LevelMeter::resized()
{
    auto b = getLocalBounds();
    const int buttonH = juce::roundToInt (16.0f * textScale);
    outButton.setBounds (b.removeFromBottom (buttonH));
    b.removeFromBottom (juce::roundToInt (3.0f * textScale));
    inButton.setBounds (b.removeFromBottom (buttonH));
    b.removeFromBottom (juce::roundToInt (8.0f * textScale));
    pillars = b;
}

void LevelMeter::paint (juce::Graphics& g)
{
    // Two slim pillars of small "lights": green, then amber from -12 dB, red from -3 dB
    const auto area = pillars.toFloat();
    const float gap = juce::jmax (3.0f, area.getWidth() * 0.14f);
    const float pillarW = juce::jmin (9.0f * textScale + 1.0f, (area.getWidth() - gap) * 0.5f);
    const float x0 = area.getCentreX() - gap * 0.5f - pillarW;
    const int segments = juce::jmax (12, juce::roundToInt (area.getHeight() / (5.0f * juce::jmax (0.7f, textScale))));
    const float segH = area.getHeight() / (float) segments;
    auto toY = [&] (float db) { return area.getBottom() - area.getHeight() * (db - minDb) / (maxDb - minDb); };

    for (int ch = 0; ch < 2; ++ch)
    {
        const float x = x0 + ch * (pillarW + gap);
        g.setColour (colours::panel.darker (0.35f));
        g.fillRoundedRectangle (x - 1.0f, area.getY() - 1.0f, pillarW + 2.0f, area.getHeight() + 2.0f, 2.0f);
        for (int i = 0; i < segments; ++i)
        {
            const float segTopDb = minDb + (maxDb - minDb) * (float) (i + 1) / (float) segments;
            const float segMidDb = minDb + (maxDb - minDb) * ((float) i + 0.5f) / (float) segments;
            const auto colour = segMidDb >= -3.0f ? juce::Colour (0xffff5a4e) : segMidDb >= -12.0f ? juce::Colour (0xfff2c14e) : juce::Colour (0xff5ad17a);
            const bool lit = levelDb[(size_t) ch] >= segTopDb - (maxDb - minDb) / (float) segments * 0.5f;
            const auto r = juce::Rectangle<float> (x, area.getBottom() - (float) (i + 1) * segH, pillarW, segH).reduced (0.0f, juce::jmin (0.8f, segH * 0.18f));
            g.setColour (lit ? colour : colour.withAlpha (0.10f));
            g.fillRect (r);
        }
        if (holdDb[(size_t) ch] > minDb + 1.0f)
        {
            const float hy = juce::jmax (area.getY(), toY (holdDb[(size_t) ch]));
            g.setColour (colours::text.withAlpha (0.8f));
            g.fillRect (x, hy - 0.75f, pillarW, 1.5f);
        }
    }

    // 0 dB mark
    g.setColour (colours::textDim);
    const float y0 = toY (0.0f);
    g.drawLine (x0 - 3.0f, y0, x0 - 1.0f, y0, 1.0f);
    g.drawLine (x0 + 2.0f * pillarW + gap + 1.0f, y0, x0 + 2.0f * pillarW + gap + 3.0f, y0, 1.0f);
}

//==============================================================================
ConfirmOverlay::ConfirmOverlay()
{
    setWantsKeyboardFocus (true);
    resetButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffc8504a));
    resetButton.setColour (juce::TextButton::textColourOffId, colours::text);
    resetButton.onClick = [this] { setVisible (false); if (onConfirm) onConfirm(); };
    cancelButton.onClick = [this] { cancel(); };
    addAndMakeVisible (resetButton);
    addAndMakeVisible (cancelButton);
}

void ConfirmOverlay::ask (const juce::String& t, const juce::String& b, const juce::String& confirmText,
                          std::function<void()> action)
{
    title = t;
    body = b;
    resetButton.setButtonText (confirmText);
    onConfirm = std::move (action);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    repaint();
}

bool ConfirmOverlay::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { cancel(); return true; }
    if (k == juce::KeyPress::returnKey) { resetButton.triggerClick(); return true; }
    return false;
}

void ConfirmOverlay::resized()
{
    const float s = textScale;
    panel = getLocalBounds().withSizeKeepingCentre (juce::roundToInt (380.0f * s), juce::roundToInt (150.0f * s));
    auto row = panel.reduced (juce::roundToInt (18.0f * s)).removeFromBottom (juce::roundToInt (28.0f * s));
    const int w = juce::roundToInt (100.0f * s);
    resetButton.setBounds (row.removeFromRight (w));
    row.removeFromRight (juce::roundToInt (10.0f * s));
    cancelButton.setBounds (row.removeFromRight (w));
}

void ConfirmOverlay::paint (juce::Graphics& g)
{
    const float s = textScale;
    g.fillAll (juce::Colours::black.withAlpha (0.55f));
    g.setColour (colours::panelLight);
    g.fillRoundedRectangle (panel.toFloat(), 8.0f);
    g.setColour (colours::gridStrong);
    g.drawRoundedRectangle (panel.toFloat(), 8.0f, 1.0f);
    auto text = panel.reduced (juce::roundToInt (18.0f * s));
    g.setColour (colours::text);
    g.setFont (uiFont (15.0f * s, true));
    g.drawText (title, text.removeFromTop (juce::roundToInt (24.0f * s)), juce::Justification::centredLeft);
    g.setColour (colours::textDim);
    g.setFont (uiFont (11.5f * s));
    g.drawFittedText (body,
                      text.removeFromTop (juce::roundToInt (52.0f * s)), juce::Justification::topLeft, 3);
}

//==============================================================================
juce::Point<int> Gab1Editor::defaultSize()
{
    const int w = juce::roundToInt (baseWidth * minWindowScale * 1.15f);
    return { w, juce::roundToInt ((float) w * baseHeight / baseWidth) };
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

    // 73 / PT: knob values stay on the classic EQ's positions and ranges
    for (auto* k : { &freq, &gain, &q, &slope })
    {
        const juce::String name = k == &freq ? "freq" : k == &gain ? "gain" : k == &q ? "q" : "slope";
        k->snapper = [this, name] (double v) { return (double) proc.snapParamValue (node, name, (float) v); };
    }

    // 73 / PT: the frequency as a stepped knob, like SLOPE (hidden until a tick needs it)
    styleKnob (freqSteps, nodeColour (node), false);
    freqSteps.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    freqSteps.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    freqSteps.onValueChange = [this] { setFreqFromStep(); };
    addChildComponent (freqSteps);

    // Clicking anywhere in the strip (including on its knobs) selects the band
    addMouseListener (this, true);
    refresh();
}

NodeStrip::~NodeStrip()
{
    removeMouseListener (this);
}

void NodeStrip::setupKnob (GabKnob& s, const juce::String& name, bool bipolar,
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

    // The stepped frequency knob follows the parameter (automation, the graph, session recall)
    if (freqSteps.isVisible() && ! rule.freqs.empty())
    {
        const int idx = gab1::classic::nearestIndex (rule.freqs, s.freq);
        if (juce::roundToInt (freqSteps.getValue()) != idx && ! freqSteps.isMouseButtonDown())
            freqSteps.setValue (idx, juce::dontSendNotification);
    }

    if (on == enabled && qUsed == qActive)
        return;

    enabled = on;
    qActive = qUsed;
    applyStates();
}

// Dims switched-off knobs, and with a 73 / PT tick locks what the classic EQ doesn't let you change
void NodeStrip::applyStates()
{
    const bool usedHere = classicModel == classicNone || rule.used;
    const bool hasModel = classicModel != classicNone && rule.used;
    const bool freqLocked = hasModel && (rule.followsBand1 || rule.freqs.size() == 1);
    const bool qLocked = hasModel && rule.fixedQ != 0.0;
    const bool slopeLocked = hasModel && rule.slopeIndex >= 0;

    const float alpha = enabled ? 1.0f : 0.4f;
    auto set = [&] (juce::Component& c, bool locked, float a)
    {
        c.setEnabled (! locked);
        c.setAlpha (locked ? juce::jmin (a, 0.45f) : a);
    };
    set (freq, freqLocked, alpha);
    set (freqSteps, false, alpha);
    set (gain, false, alpha);
    set (slope, slopeLocked, alpha);
    set (q, qLocked, qActive ? alpha : 0.25f);
    if (shapeButton != nullptr)
        set (*shapeButton, hasModel, 1.0f);

    // A band the classic EQ doesn't have: the whole strip is greyed out and can't be changed
    setEnabled (usedHere);
    setAlpha (usedHere ? 1.0f : 0.35f);
    repaint();
}

void NodeStrip::setClassicModel (int model)
{
    if (model == classicModel)
        return;

    classicModel = model;
    rule = gab1::classic::rule (model, node);
    const bool stepped = model != classicNone && rule.used && rule.freqs.size() > 1;

    if (stepped)
    {
        // Numbers in Hz or kHz, like the front panel; the caption says which
        const bool inKHz = rule.freqs.front() >= 300.0 && rule.freqs.back() >= 1000.0;
        juce::StringArray labels;
        for (double f : rule.freqs)
            labels.add (stepLabel (f, inKHz));
        freqSteps.getProperties().set ("stepLabels", labels.joinIntoString (","));
        freqStepsCaption = inKHz ? "FREQ  kHz" : "FREQ  Hz";
        const auto callback = std::move (freqSteps.onValueChange);
        freqSteps.onValueChange = nullptr;   // (setting it up must not change the parameter)
        freqSteps.setRange (0.0, (double) rule.freqs.size() - 1.0, 1.0);
        freqSteps.setValue (gab1::classic::nearestIndex (rule.freqs, proc.getNodeSettings (node).freq), juce::dontSendNotification);
        freqSteps.onValueChange = callback;
    }

    freq.setVisible (! stepped);
    freqSteps.setVisible (stepped);
    enabled = proc.getNodeSettings (node).enabled;
    applyStates();
    resized();
}

void NodeStrip::setFreqFromStep()
{
    if (rule.freqs.empty())
        return;
    const int idx = juce::jlimit (0, (int) rule.freqs.size() - 1, juce::roundToInt (freqSteps.getValue()));
    if (auto* p = proc.apvts.getParameter (paramId (node, "freq")))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) rule.freqs[(size_t) idx]));
        p->endChangeGesture();
    }
}

void NodeStrip::setKnobSizes (int knobDiameter, int valueTextHeight, float textScale)
{
    knobD = knobDiameter;
    valueH = valueTextHeight;
    textS = textScale;
    power.textScale = textScale;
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

    g.setFont (uiFont (10.5f * textS, true));
    g.setColour (enabled ? colours::textDim : colours::textDim.withAlpha (0.5f));
    for (const auto& [area, text] : captions)
        g.drawText (text, area, juce::Justification::centred);
}

void NodeStrip::resized()
{
    captions.clear();

    auto area = getLocalBounds().reduced (juce::roundToInt (6.0f * textS));
    auto header = area.removeFromTop (juce::jmax (juce::roundToInt (22.0f * textS), juce::roundToInt (getHeight() * 0.075f)));
    headerBounds = header;
    if (shapeButton != nullptr)
    {
        shapeButton->setBounds (header.removeFromRight (juce::roundToInt (header.getHeight() * 1.2f)));
        header.removeFromRight (2);
    }
    power.setBounds (header);
    area.removeFromTop (4);

    const int rowHeight = area.getHeight() / 3;
    const int captionHeight = juce::roundToInt (14.0f * textS);

    // Each row: caption, knob, value - as one block, centred in its third of the strip.
    // The knob keeps its own size (set by the editor) instead of filling the row.
    auto layoutRow = [&] (juce::Slider& c, const juce::String& caption, bool stepped)
    {
        auto row = area.removeFromTop (rowHeight);
        // (73 / PT frequency knobs have numbers right at the top too: they sit a little lower and
        // smaller, so those numbers stay clear of the caption)
        const int labelRoom = (&c == &freqSteps) ? juce::roundToInt (13.0f * textS) : 0;
        const int d = juce::jmin (knobD, row.getHeight() - captionHeight - valueH - 6, row.getWidth() - juce::roundToInt ((stepped ? 40.0f : 8.0f) * textS)) - labelRoom;
        const int knobH = d + labelRoom + 4 + valueH;   // same block for the stepped knob, so all rings line up
        auto block = row.withSizeKeepingCentre (row.getWidth(), captionHeight + knobH);
        captions.push_back ({ block.removeFromTop (captionHeight), caption });
        if (stepped)
            c.setBounds (block.withSizeKeepingCentre (row.getWidth(), d + juce::roundToInt (18.0f * textS))
                              .withY (block.getY() - juce::roundToInt (6.0f * textS) + labelRoom));
        else
        {
            c.setTextBoxStyle (juce::Slider::TextBoxBelow, false, row.getWidth(), valueH);
            c.setBounds (block);
        }
    };

    // Bands 1-5: GAIN, FREQ, Q. Low / High Cut: FREQ, SLOPE, Q.
    // (73 / PT: the stepped frequency knob takes the FREQ knob's place)
    const bool steppedFreq = freqSteps.isVisible();
    auto layoutFreq = [&]
    {
        if (steppedFreq) layoutRow (freqSteps, freqStepsCaption, true);
        else             layoutRow (freq, "FREQ", false);
    };

    if (isCutNode (node))
    {
        layoutFreq();
        layoutRow (slope, "SLOPE  dB/oct", true);
    }
    else
    {
        layoutRow (gain, "GAIN", false);
        layoutFreq();
    }

    layoutRow (q, "Q", false);
}


//==============================================================================
namespace
{
    // MODE colours (buttons and the INTENSITY ring): Digital green (the hue of its picture's glow),
    // Analog blue, Tube orange, all 15 percent less saturated
    const juce::Colour modeAccent[numModes] = { juce::Colour (0xff75cd9a), juce::Colour (0xff5aaaea), juce::Colour (0xfff2a95a) };

    using juce::ColourGradient;
    using juce::Colour;
    namespace Colours = juce::Colours;

    using juce::Rectangle;
    using juce::Point;
    using juce::Path;

    // The three MODE pictures are drawn in a 560 x 430 design grid, centred on (0, 0), measured
    // from the GAB-2 mockup ("MODE icons, zoomed x2.4"), then scaled to the picture's size.

    Rectangle<float> centred (float x0, float y0, float x1, float y1) { return { x0, y0, x1 - x0, y1 - y0 }; }

    // Soft glow, as measured in the mockup: brightness 1 - smoothstep(d), where d is the distance
    // from the middle in a rounded-rectangle shape (superellipse, power 4) reaching 270 x 205
    // design units. Colour runs from the background through a darker edge tone to the peak colour.
    juce::Image makeGlow (int width, int height, float scale, Colour edge, Colour peak)
    {
        juce::Image img (juce::Image::ARGB, juce::jmax (1, width), juce::jmax (1, height), true);
        juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
        const float cx = (float) width * 0.5f, cy = (float) height * 0.5f;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const float dx = std::abs (((float) x + 0.5f - cx) / scale) / 270.0f;
                const float dy = std::abs (((float) y + 0.5f - cy) / scale) / 205.0f;
                const float d = std::pow (dx * dx * dx * dx + dy * dy * dy * dy, 0.25f);
                if (d >= 1.0f)
                    continue;                                           // fully faded: transparent
                const float brightness = 1.0f - d * d * (3.0f - 2.0f * d);
                const auto c = brightness < 0.3f ? edge.withAlpha (brightness / 0.3f)
                                                 : edge.interpolatedWith (peak, (brightness - 0.3f) / 0.7f);
                px.setPixelColour (x, y, c);
            }
        return img;
    }

    void drawChip (juce::Graphics& g)
    {
        g.setColour (Colour (0xff9aa3ae));
        for (const float y : { -74.5f, -36.5f, 1.5f, 39.5f, 77.5f })
        {
            g.fillRect (centred (-139.0f, y - 5.0f, -104.0f, y + 5.0f));
            g.fillRect (centred (104.0f, y - 5.0f, 141.0f, y + 5.0f));
        }
        const auto body = centred (-104.0f, -115.0f, 104.0f, 115.0f);
        g.setColour (Colour (0xff121418));
        g.fillRoundedRectangle (body, 16.0f);
        g.setColour (Colour (0xff5c636e));
        g.drawRoundedRectangle (body, 16.0f, 4.5f);
        g.setColour (Colour (0xff8a919b));
        g.fillEllipse (centred (-78.5f, -88.5f, -62.5f, -72.5f));
        g.setColour (Colour (0xffa9b1bb));
        g.setFont (uiFont (52.0f, true));
        g.drawText ("DSP", centred (-104.0f, -40.0f, 104.0f, 52.0f), juce::Justification::centred);
    }

    void drawConsoleKnob (juce::Graphics& g, float cx, Colour cap)
    {
        const float cy = -3.0f;
        g.setColour (Colour (0xff222327));
        g.fillEllipse (centred (cx - 56.0f, cy - 56.0f, cx + 56.0f, cy + 56.0f));
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawEllipse (centred (cx - 56.0f, cy - 56.0f, cx + 56.0f, cy + 56.0f), 2.5f);
        g.setColour (Colour (0xff8d939c));
        for (int i = 0; i < 16; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 16.0f;
            const float x = cx + std::sin (a) * 46.0f, y = cy - std::cos (a) * 46.0f;
            g.fillEllipse (centred (x - 3.5f, y - 3.5f, x + 3.5f, y + 3.5f));
        }
        ColourGradient c (cap.brighter (0.25f), cx - 15.0f, cy - 20.0f, cap.darker (0.35f), cx + 25.0f, cy + 30.0f, true);
        g.setGradientFill (c);
        g.fillEllipse (centred (cx - 36.0f, cy - 36.0f, cx + 36.0f, cy + 36.0f));

        // pointer bar at 12 o'clock, longer than the cap, with a white line on its upper half
        const auto bar = centred (cx - 12.0f, cy - 62.0f, cx + 12.0f, cy + 62.0f);
        ColourGradient b (cap.brighter (0.1f), bar.getX(), 0.0f, cap.darker (0.45f), bar.getRight(), 0.0f, false);
        g.setGradientFill (b);
        g.fillRoundedRectangle (bar, 12.0f);
        g.setColour (Colour (0xff141416));
        g.drawRoundedRectangle (bar, 12.0f, 3.0f);
        g.setColour (Colour (0xffeeeeee));
        g.fillRoundedRectangle (centred (cx - 3.0f, cy - 54.0f, cx + 3.0f, cy - 9.0f), 3.0f);
    }

    void drawTransformer (juce::Graphics& g)
    {
        // base (behind the frame) and its pins
        g.setColour (Colour (0xffb8bec7));
        for (const float x : { -90.0f, -46.0f, 44.0f, 88.0f })
            g.fillRoundedRectangle (centred (x - 5.0f, 95.0f, x + 5.0f, 125.0f), 2.0f);
        const auto base = centred (-127.0f, 58.0f, 127.0f, 100.0f);
        g.setColour (Colour (0xff18191d));
        g.fillRoundedRectangle (base, 10.0f);
        g.setColour (Colour (0xff3b3e45));
        g.drawRoundedRectangle (base, 10.0f, 2.5f);

        // silver frame
        const auto frame = centred (-112.0f, -124.0f, 112.0f, 68.0f);
        ColourGradient metal (Colour (0xffd9dde2), 0.0f, frame.getY(), Colour (0xff878e98), 0.0f, frame.getBottom(), false);
        metal.addColour (0.08, Colour (0xffd1d5db));
        g.setGradientFill (metal);
        g.fillRoundedRectangle (frame, 12.0f);
        g.setColour (Colour (0xff60656e));
        g.drawRoundedRectangle (frame, 12.0f, 2.5f);

        // window, bobbin ends, copper winding with its light centre band
        g.setColour (Colour (0xff121214));
        g.fillRoundedRectangle (centred (-78.0f, -87.0f, 78.0f, 60.0f), 6.0f);
        g.setColour (Colour (0xffe1d4bd));
        g.fillRoundedRectangle (centred (-70.0f, -77.0f, -56.0f, 50.0f), 2.0f);
        g.fillRoundedRectangle (centred (56.0f, -77.0f, 70.0f, 50.0f), 2.0f);
        const auto coil = centred (-54.0f, -65.0f, 54.0f, 37.0f);
        ColourGradient cu (Colour (0xffb05a28), coil.getX(), 0.0f, Colour (0xffa9552a), coil.getRight(), 0.0f, false);
        cu.addColour (0.3, Colour (0xffe08a4c));
        cu.addColour (0.7, Colour (0xffcf7a40));
        g.setGradientFill (cu);
        g.fillRoundedRectangle (coil, 14.0f);
        g.setColour (Colour (0xff7a3a16).withAlpha (0.55f));
        for (float x = -46.0f; x < 50.0f; x += 9.0f)
            if (std::abs (x) > 8.0f)
                g.drawLine (x, -63.0f, x + 2.0f, 35.0f, 1.4f);
        g.setColour (Colour (0xffe6d4bd));
        g.fillRect (centred (-5.0f, -65.0f, 6.0f, 37.0f));

        // mounting holes
        for (const float x : { -95.0f, 95.0f })
        {
            g.setColour (Colour (0xff16181c));
            g.fillEllipse (centred (x - 10.0f, 27.0f, x + 10.0f, 47.0f));
            g.setColour (Colour (0xff5a5f68));
            g.drawEllipse (centred (x - 10.0f, 27.0f, x + 10.0f, 47.0f), 2.0f);
        }
    }

    void drawValve (juce::Graphics& g, float cx, float glow)
    {
        // pins and base
        g.setColour (Colour (0xffc3c8cf));
        for (const float x : { -36.0f, -13.0f, 11.0f, 35.0f })
            g.fillRect (centred (cx + x - 4.0f, 112.0f, cx + x + 4.0f, 140.0f));
        const auto base = centred (cx - 61.0f, 84.0f, cx + 61.0f, 118.0f);
        g.setColour (Colour (0xff111114));
        g.fillRoundedRectangle (base, 8.0f);
        g.setColour (Colours::black);
        g.drawRoundedRectangle (base, 8.0f, 2.5f);
        g.setColour (Colour (0xff4a4a50));
        g.drawLine (cx - 55.0f, 88.0f, cx + 55.0f, 88.0f, 2.0f);

        // glass envelope with a domed top
        Path glass;
        glass.startNewSubPath (cx - 57.0f, 86.0f);
        glass.lineTo (cx - 57.0f, -83.0f);
        glass.addArc (cx - 57.0f, -140.0f, 114.0f, 114.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
        glass.lineTo (cx + 57.0f, 86.0f);
        glass.closeSubPath();
        ColourGradient gl (Colour (0xff6a4535).withAlpha (0.55f), cx, -140.0f, Colour (0xff3a2a24).withAlpha (0.55f), cx, 86.0f, false);
        g.setGradientFill (gl);
        g.fillPath (glass);
        g.setColour (Colour (0xffb59585).withAlpha (0.85f));
        g.strokePath (glass, juce::PathStrokeType (3.0f));
        g.setColour (Colour (0xffb79c90));
        g.fillEllipse (centred (cx - 7.0f, -135.0f, cx + 7.0f, -121.0f));

        // plate window: blue-grey, warmed by the filament
        const auto plate = centred (cx - 34.0f, -71.0f, cx + 35.0f, 50.0f);
        ColourGradient pl (Colour (0xff4f5d70), cx, plate.getY(), Colour (0xff3c4656), cx, plate.getBottom(), false);
        g.setGradientFill (pl);
        g.fillRoundedRectangle (plate, 8.0f);
        ColourGradient warm (Colour (0xffffa850).withAlpha (0.6f + 0.35f * glow), cx, -10.0f,
                             Colour (0xffd07030).withAlpha (0.0f), cx + 40.0f, -10.0f, true);
        g.setGradientFill (warm);
        g.fillRoundedRectangle (plate, 8.0f);
        g.setColour (Colour (0xff2f3742));
        g.drawRoundedRectangle (plate, 8.0f, 3.0f);

        // filament
        g.setColour (Colour (0xffffd494).withAlpha (0.75f + 0.25f * glow));
        g.fillRoundedRectangle (centred (cx - 4.0f, -55.0f, cx + 4.0f, 34.0f), 4.0f);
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
    const auto b = getLocalBounds().toFloat();
    const float scale = juce::jmin (b.getWidth() / 560.0f, b.getHeight() / 430.0f);

    // The glow, computed once per size / mode / brightness, at twice the resolution for sharp screens
    const int key = mode * 1000 + juce::roundToInt (glow * 20.0f) + getWidth() * 100000 + getHeight() * 37;
    if (key != glowKey)
    {
        glowKey = key;
        const Colour edge = mode == modeDigital ? Colour (0xff1c2b24) : mode == modeAnalog ? Colour (0xff1e2530) : Colour (0xff3a1a14);
        const Colour peak = mode == modeDigital ? Colour (0xff416f56)
                          : mode == modeAnalog  ? Colour (0xff435b70)
                                                : Colour (0xff6a2e1a).interpolatedWith (Colour (0xffac6336), 0.4f + 0.6f * glow);
        glowImage = makeGlow (getWidth() * 2, getHeight() * 2, scale * 2.0f, edge, peak);
    }
    g.drawImage (glowImage, b);

    juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (scale).translated (b.getCentreX(), b.getCentreY()));

    if (mode == modeDigital)
    {
        drawChip (g);
    }
    else if (mode == modeAnalog)
    {
        drawConsoleKnob (g, -187.0f, Colour (0xff8a3d35));
        drawConsoleKnob (g, 187.0f, Colour (0xff4a78bd));
        drawTransformer (g);
    }
    else
    {
        drawValve (g, -82.0f, glow);
        drawValve (g, 82.0f, glow);
    }
}

//==============================================================================
Gab1Editor::Gab1Editor (Gab1Processor& p)
    : AudioProcessorEditor (&p), proc (p), graph (p), meter (p)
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

    // INPUT: level into the EQ (and the colour circuits)
    styleKnob (inputKnob, colours::curve, true);
    addAndMakeVisible (inputKnob);
    inputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, inputGainId, inputKnob);
    setDoubleClickToDefault (inputKnob, proc.apvts.getParameter (inputGainId));

    addAndMakeVisible (meter);

    // RESET (asks first)
    resetButton.setTooltip ("Reset everything to defaults (asks first)");
    resetButton.onClick = [this]
    {
        confirm.ask ("Reset everything to defaults?",
                     "All bands, Mode, Intensity, 73 / PT, INPUT, IMPACT and OUTPUT go back to how a new GAB-2 EQ starts. This can't be undone.",
                     "Reset", [this]
                     {
                         proc.resetToDefaults();
                         meter.setSource (false);
                         setDisplayRange (proc.getDisplayRangeDb());
                         timerCallback();
                     });
    };
    addAndMakeVisible (resetButton);

    // PRESET: the name box is the list; Save, Save as, Delete next to it (as in GAB-1 COMP)
    presetsButton.setTooltip ("Pick a preset");
    presetsButton.onClick = [this] { showPresetMenu(); };
    saveButton.setTooltip ("Save over the current preset (asks for a name and folder if it's new)");
    saveButton.onClick = [this]
    {
        const auto f = proc.getPresetFile();
        if (f.existsAsFile()) proc.savePreset (f);
        else                  savePresetAs();
        updateHeader();
    };
    saveAsButton.setTooltip ("Save as a new preset (choose a name and folder)");
    saveAsButton.onClick = [this] { savePresetAs(); };
    deleteButton.setTooltip ("Delete the current preset (asks first)");
    deleteButton.onClick = [this]
    {
        if (! proc.getPresetFile().existsAsFile()) return;
        confirm.ask ("Delete preset \"" + proc.getPresetName() + "\"?",
                     "The preset file goes to the Trash (Recycle Bin on Windows). The controls stay as they are.",
                     "Delete", [this] { proc.deleteCurrentPreset(); updateHeader(); });
    };
    for (auto* b : { (juce::TextButton*) &presetsButton, &saveButton, &saveAsButton, &deleteButton })
    {
        b->setColour (juce::TextButton::buttonColourId, resetButton.findColour (juce::TextButton::buttonColourId));
        b->setColour (juce::TextButton::textColourOffId, resetButton.findColour (juce::TextButton::textColourOffId));
        addAndMakeVisible (*b);
    }
    addChildComponent (confirm);
    updateHeader();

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
            b.onClick = [this, i]
            {
                const bool changed = proc.getMode() != i;
                modeAttachment->setValueAsCompleteGesture ((float) i);
                if (changed && i != modeDigital)
                    startIntensityHint();
            };
            addAndMakeVisible (b);
        }
    }

    // 73 / PT ticks beside Analog / Tube: the EQ behaves like a Neve 1073 / Pultec EQP-1A
    tick73.setTooltip ("73: the EQ works like a Neve 1073's EQ section (untick to get your own settings back)");
    tickPT.setTooltip ("PT: the EQ works like a Pultec EQP-1A (untick to get your own settings back)");
    tick73.onClick = [this] { proc.setClassicModel (proc.getClassicModel() == classic73 ? classicNone : classic73); updateClassicTicks(); };
    tickPT.onClick = [this] { proc.setClassicModel (proc.getClassicModel() == classicPultec ? classicNone : classicPultec); updateClassicTicks(); };
    addAndMakeVisible (tick73);
    addAndMakeVisible (tickPT);

    addAndMakeVisible (modeIcon);

    styleKnob (intensityKnob, colours::curve, false);
    intensityKnob.getProperties().set ("vintage", true);   // its own, more vintage-looking knob
    addAndMakeVisible (intensityKnob);
    intensityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, intensityId, intensityKnob);
    setDoubleClickToDefault (intensityKnob, proc.apvts.getParameter (intensityId));
    updateColourControls();
    updateClassicTicks();

    selectNode (3);

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (baseWidth * minWindowScale), juce::roundToInt (baseHeight * minWindowScale),
                     juce::roundToInt (baseWidth * 1.8f), juce::roundToInt (baseHeight * 1.8f));   // 70% .. 180% of 1100 x 780
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (defaultSize().x, defaultSize().y);

    startTimerHz (15);
}

Gab1Editor::~Gab1Editor()
{
    stopTimer();
    hintAnimator.stopTimer();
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

// Ticks and band strips follow the 73 / PT setting (also when the DAW restores a session)
void Gab1Editor::updateClassicTicks()
{
    const int model = proc.getClassicModel();
    tick73.setToggleState (model == classic73, juce::dontSendNotification);
    tickPT.setToggleState (model == classicPultec, juce::dontSendNotification);
    if (model != shownClassic)
    {
        shownClassic = model;
        for (auto& st : strips)
            st->setClassicModel (model);
        graph.refresh();
        graph.repaint();
    }
}

// The ring (not the knob, not the sound) sweeps up to 100 and back in about a second
void Gab1Editor::startIntensityHint()
{
    hintStartMs = juce::Time::getMillisecondCounterHiRes();
    hintAnimator.tick = [this]
    {
        const double t = (juce::Time::getMillisecondCounterHiRes() - hintStartMs) / 1000.0;
        constexpr double up = 0.40, hold = 0.15, down = 0.55;
        double pos = 0.0;
        if (t < up)                  { const double u = t / up; pos = 1.0 - (1.0 - u) * (1.0 - u); }          // ease out
        else if (t < up + hold)      pos = 1.0;
        else if (t < up + hold + down) { const double u = (t - up - hold) / down; pos = 1.0 - u * u * (3.0 - 2.0 * u); }
        else                         { hintAnimator.stopTimer(); pos = 0.0; }
        intensityKnob.getProperties().set ("hintPos", pos);
        intensityKnob.repaint();
    };
    hintAnimator.startTimerHz (60);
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
    updateClassicTicks();
    updateHeader();
}

void Gab1Editor::updateHeader()
{
    const auto name = proc.getPresetName();
    if (presetsButton.getButtonText() != name)
        presetsButton.setButtonText (name);
    const bool canDelete = proc.getPresetFile().existsAsFile();
    if (deleteButton.isEnabled() != canDelete)
        deleteButton.setEnabled (canDelete);
}

void Gab1Editor::afterPresetLoad()
{
    setDisplayRange (proc.getDisplayRangeDb());
    timerCallback();
}

void Gab1Editor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto files = proc.listPresets();
    const auto current = proc.getPresetFile();
    int id = 1;
    for (const auto& f : files)
        menu.addItem (id++, f.getFileNameWithoutExtension(), true, f == current);
    if (files.isEmpty())
        menu.addItem (-1, "No presets in this folder yet", false, false);
    menu.addSeparator();
    menu.addItem (1000, "Open a preset from another folder...");
    menu.addItem (1001, "Show the presets folder");

    juce::Component::SafePointer<Gab1Editor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsButton)
                                                  .withMinimumWidth (presetsButton.getWidth()),
                        [safe, files] (int result)
                        {
                            if (safe == nullptr || result == 0) return;
                            if (result == 1000) { safe->openPresetFile(); return; }
                            if (result == 1001)
                            {
                                auto folder = safe->proc.getPresetFolder();
                                folder.createDirectory();
                                folder.revealToUser();
                                return;
                            }
                            if (result >= 1 && result <= files.size() && safe->proc.loadPreset (files[result - 1]))
                                safe->afterPresetLoad();
                            safe->updateHeader();
                        });
}

void Gab1Editor::savePresetAs()
{
    auto folder = proc.getPresetFolder();
    folder.createDirectory();
    const auto name = proc.getPresetFile().existsAsFile() ? proc.getPresetName() + " copy" : juce::String ("My preset");
    chooser = std::make_unique<juce::FileChooser> ("Save GAB-2 EQ preset",
                                                   folder.getChildFile (name + Gab1Processor::presetExtension),
                                                   juce::String ("*") + Gab1Processor::presetExtension);
    juce::Component::SafePointer<Gab1Editor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f == juce::File()) return;
                              if (safe->proc.savePreset (f))
                                  safe->proc.setPresetFolder (f.getParentDirectory());
                              safe->updateHeader();
                          });
}

void Gab1Editor::openPresetFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Open GAB-2 EQ preset", proc.getPresetFolder(),
                                                   juce::String ("*") + Gab1Processor::presetExtension);
    juce::Component::SafePointer<Gab1Editor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && safe->proc.loadPreset (f))
                              {
                                  safe->proc.setPresetFolder (f.getParentDirectory());
                                  safe->afterPresetLoad();
                              }
                              safe->updateHeader();
                          });
}

void Gab1Editor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header
    const float fs = uiScale;
    // Title, moved up a little, with "by Elteko Sound Design" below it
    g.setColour (colours::text);
    g.setFont (titleFont (fs));
    g.drawText ("GAB-2 EQ", titleArea, juce::Justification::centredLeft);
    g.setColour (colours::textDim);
    g.setFont (bylineFont (fs));
    g.drawText (bylineText, bylineArea, juce::Justification::centredLeft);

    // PRESET and DISPLAY labels: the same type, each sized to its text
    g.setFont (headerLabelFont (fs));
    g.drawText ("PRESET", presetsTitle.withWidth (presetsTitle.getWidth() + 4), juce::Justification::centredLeft, false);
    g.drawText ("DISPLAY", rangeLabelArea.withWidth (rangeLabelArea.getWidth() + 4), juce::Justification::centredLeft, false);

    // MODE column (left) and IMPACT / OUTPUT (right): no boxes, straight on the background
    g.setColour (colours::textDim);
    g.setFont (uiFont (10.5f * fs, true));
    g.drawText ("MODE", modeCaption, juce::Justification::centred);
    g.setColour (proc.getMode() == modeDigital ? colours::textDim.withAlpha (0.45f) : colours::textDim);
    g.drawText ("INTENSITY", intensityCaption, juce::Justification::centred);
    g.setColour (colours::textDim);
    g.drawText ("IMPACT", impactCaption, juce::Justification::centred);
    g.drawText ("INPUT", inputCaption, juce::Justification::centred);
    g.drawText ("OUTPUT", outputCaption, juce::Justification::centred);
}

void Gab1Editor::resized()
{
    // Fixed-size parts (header, captions, buttons) keep their size above the base window size and
    // shrink with the window below it
    const float windowScale = (float) getWidth() / (float) baseWidth;
    const float fs = uiScale = fixedScaleFor (windowScale);
    lookAndFeel.smallScale = fs;
    auto px = [fs] (float v) { return juce::roundToInt (v * fs); };

    auto area = getLocalBounds().reduced (px (12.0f));

    headerArea = area.removeFromTop (px (34.0f));
    area.removeFromTop (px (6.0f));

    // Header, four groups: RESET | PRESET ... Delete | DISPLAY ... +/-24 dB | EQ ON, with equal gaps
    // between them. All buttons are as tall as before and lined up.
    const auto header = headerArea.reduced (px (2.0f), px (5.0f));
    const int btnY = header.getY(), btnH = header.getHeight();
    const int sp = px (4.0f);                    // between buttons inside a group
    const int labelGap = px (8.0f);              // label to its first button

    // Left: the title with the byline under it
    {
        auto left = headerArea.withTrimmedLeft (px (14.0f));
        titleArea = juce::Rectangle<int> (left.getX(), left.getY() - px (6.0f), px (118.0f), px (26.0f));
        const int bylineW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (bylineFont (fs), bylineText)) + 2;
        bylineArea = juce::Rectangle<int> (left.getX(), titleArea.getBottom() - px (2.0f), bylineW, px (13.0f));
    }

    // EQ ON: its right edge where the rounded top-right corner of the graph box below ends
    // (the graph box has the header's right edge and an 8 px corner)
    const int eqOnW = px (92.0f);
    eqOnButton.setBounds (headerArea.getRight() - 8 - eqOnW, btnY, eqOnW, btnH);
    eqOnButton.textScale = fs;

    // RESET: where it was in 2.3 (centred between "...Design" and the old hint text), 15 px further left
    const int resetW = px (66.0f);
    {
        const int oldEqOnX = header.getRight() - 4 * px (54.0f) - 3 * px (4.0f) - px (8.0f) - px (56.0f) - px (18.0f) - px (92.0f);
        const int from = juce::jmax (titleArea.getRight(), bylineArea.getRight());
        const int oldHintW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (gab1::uiFont (11.0f * fs),
                                 "Drag: freq & gain    Wheel: Q    Double-click: on/off    Shift: fine")) + 2;
        const int oldGap = juce::jmax (px (8.0f), (oldEqOnX - px (10.0f) - from - resetW - oldHintW) / 3);
        resetButton.setBounds (from + oldGap - px (15.0f), btnY, resetW, btnH);
    }

    // Group widths (labels sized to their real text, so they're never cut off)
    const int wPreset = juce::roundToInt (juce::GlyphArrangement::getStringWidth (headerLabelFont (fs), "PRESET")) + 1;
    const int wDisplay = juce::roundToInt (juce::GlyphArrangement::getStringWidth (headerLabelFont (fs), "DISPLAY")) + 1;
    const int nameW = px (126.0f);               // GAB-1 COMP's 90 px, 40% wider (no LOOK-AHEAD here)
    const int saveW = px (44.0f), saveAsW = px (66.0f), deleteW = px (48.0f), rangeW = px (54.0f);
    const int presetGroupW = wPreset + labelGap + nameW + sp + saveW + sp + saveAsW + sp + deleteW;
    const int displayGroupW = wDisplay + labelGap + 4 * rangeW + 3 * sp;
    const int free = eqOnButton.getX() - resetButton.getRight() - presetGroupW - displayGroupW;
    const int groupGap = juce::jmax (px (8.0f), free / 3);

    int x = resetButton.getRight() + groupGap;
    presetsTitle = { x, btnY, wPreset, btnH };
    x += wPreset + labelGap;
    presetsButton.setBounds (x, btnY, nameW, btnH);   x += nameW + sp;
    saveButton.setBounds (x, btnY, saveW, btnH);      x += saveW + sp;
    saveAsButton.setBounds (x, btnY, saveAsW, btnH);  x += saveAsW + sp;
    deleteButton.setBounds (x, btnY, deleteW, btnH);  x += deleteW;

    // DISPLAY: centred so the gaps on both sides are equal (rounding goes evenly)
    x = eqOnButton.getX() - groupGap - displayGroupW - (free - 3 * groupGap) / 2;
    x = juce::jmax (x, deleteButton.getRight() + groupGap);
    rangeLabelArea = { x, btnY, wDisplay, btnH };
    x += wDisplay + labelGap;
    for (auto& b : rangeButtons)
    {
        b.setBounds (x, btnY, rangeW, btnH);
        x += rangeW + sp;
    }
    confirm.textScale = fs;
    confirm.setBounds (getLocalBounds());

    auto controls = area.removeFromBottom (juce::roundToInt (area.getHeight() * 0.44f));
    area.removeFromBottom (px (10.0f));
    graph.setBounds (area);
    graph.setLineScale (juce::jmax (1.0f, windowScale / minWindowScale));   // curve lines grow with the window

    // Sizes that follow the window: above the base size knobs at half the window's rate and value
    // text at a quarter; below it both at the full rate
    const float knobScale = knobScaleFor (windowScale);
    lookAndFeel.valueFontScale = textScaleFor (windowScale);
    const int valueH = juce::roundToInt (16.0f * lookAndFeel.valueFontScale);
    const int captionH = px (14.0f);

    // MODE column on the far left; IMPACT / INPUT / OUTPUT and the level meter on the far right;
    // the 7 band strips centred between
    const int sideW = juce::roundToInt (controls.getWidth() * 0.104f);
    const int sideGap = juce::roundToInt (10.0f * windowScale);
    const int meterW = juce::roundToInt (34.0f * fs);
    colourPanel = controls.removeFromLeft (sideW);
    controls.removeFromLeft (sideGap);
    controls.removeFromRight (px (14.0f));   // (keeps the meter clear of the resize corner)
    auto meterArea = controls.removeFromRight (meterW);
    controls.removeFromRight (juce::roundToInt (4.0f * windowScale));
    outputPanel = controls.removeFromRight (sideW);
    controls.removeFromRight (sideGap);

    const int gap = juce::roundToInt (8.0f * windowScale);
    const int stripW = (controls.getWidth() - gap * (numNodes - 1)) / numNodes;
    auto stripArea = controls.withSizeKeepingCentre (stripW * numNodes + gap * (numNodes - 1), controls.getHeight());
    const int stripKnob = juce::roundToInt (50.0f * knobScale);
    for (auto& s : strips)
    {
        s->setBounds (stripArea.removeFromLeft (stripW));
        s->setKnobSizes (stripKnob, valueH, fs);
        stripArea.removeFromLeft (gap);
    }

    // Lines to match in the strips: the BAND header (middle) and the bottom of the Q value
    auto& ref = *strips[1];
    const int headerMidY = ref.getY() + ref.getHeaderBounds().getCentreY();
    const int qValueBottom = ref.getY() + ref.getLastValueBottom();

    auto placeKnob = [&] (int captionTop, int knobD, juce::Rectangle<int>& caption, juce::Slider& knob, juce::Rectangle<int> column)
    {
        caption = juce::Rectangle<int> (column.getX(), captionTop, column.getWidth(), captionH);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, column.getWidth(), valueH);
        knob.setBounds (column.getX(), captionTop + captionH, column.getWidth(), knobD + 4 + valueH);
    };

    // IMPACT: its caption on the BAND headers' line. OUTPUT: its value on the Q values' line.
    // INPUT in the middle. The three knobs are a little smaller than before, to fit.
    const int impactTop = headerMidY - captionH / 2;
    const int span = qValueBottom - impactTop;
    const int sideKnob = juce::jmax (20, juce::jmin (juce::roundToInt (56.0f * knobScale), sideW - 8,
                                                     (span - 3 * (captionH + 4 + valueH) - 2 * px (6.0f)) / 3));
    const int blockH = captionH + sideKnob + 4 + valueH;
    placeKnob (impactTop, sideKnob, impactCaption, impactKnob, outputPanel);
    placeKnob (qValueBottom - blockH, sideKnob, outputCaption, outputKnob, outputPanel);
    placeKnob (impactTop + (span - blockH) / 2, sideKnob, inputCaption, inputKnob, outputPanel);

    // The meter: from the IMPACT caption down to the OUTPUT value, IN / OUT at the bottom
    meter.setTextScale (fs);
    meter.setBounds (meterArea.getX(), impactTop + captionH / 2, meterArea.getWidth(), qValueBottom - impactTop - captionH / 2);

    // INTENSITY keeps its bigger knob; its value lines up with OUTPUT's (and the Q values)
    const int bigKnob = juce::jmin (juce::roundToInt (70.0f * knobScale), sideW - 8);
    const int bigBlockH = captionH + bigKnob + 4 + valueH;
    auto placeBlock = [&] (juce::Rectangle<int> half, juce::Rectangle<int>& caption, juce::Slider& knob)
    {
        placeKnob (qValueBottom - bigBlockH, bigKnob, caption, knob, half);
    };

    // MODE: caption, three slim buttons, the picture; INTENSITY lines up exactly with OUTPUT
    {
        placeBlock (colourPanel, intensityCaption, intensityKnob);

        auto col = colourPanel;
        col.removeFromTop (juce::roundToInt (4.0f * windowScale));
        modeCaption = col.removeFromTop (captionH);
        col.removeFromTop (3);
        const int buttonW = juce::jmin (col.getWidth() - 12, juce::roundToInt (76.0f * knobScale));
        const int buttonH = juce::roundToInt (19.0f * knobScale);
        // The three buttons stay together and the same width; the small 73 / PT ticks sit in the
        // space to their right (the buttons move left just enough to make room)
        // (box + small gap + the label's own width: as compact as it can be)
        const float box = buttonH * 0.55f;
        const int tickW = juce::roundToInt (box + juce::jmax (2.0f, box * 0.25f) + 1.0f
                                            + juce::GlyphArrangement::getStringWidth (TickBox::labelFont ((float) buttonH), "PT"));
        const int tickGap = juce::jmax (2, juce::roundToInt (3.0f * knobScale));
        // The ticks may use the gap between the MODE column and the band strips, not the strips
        const int freeRight = (col.getWidth() - buttonW) / 2 + sideGap - juce::jmax (2, sideGap / 3);
        const int shiftLeft = juce::jmax (0, tickW + tickGap - freeRight);
        for (size_t i = 0; i < modeButtons.size(); ++i)
        {
            auto row = col.removeFromTop (buttonH);
            const auto bounds = row.withSizeKeepingCentre (buttonW, buttonH).translated (-shiftLeft, 0);
            modeButtons[i].setBounds (bounds);
            if (i > 0)
                (i == 1 ? (juce::Component&) tick73 : (juce::Component&) tickPT)
                    .setBounds (bounds.getRight() + tickGap, row.getY(), tickW, buttonH);
            col.removeFromTop (3);
        }

        // (the glow fades to nothing at its edges, so the picture may use the column's full width
        // and a few pixels beyond, as in the mockup)
        auto iconSpace = col.withBottom (intensityCaption.getY()).reduced (0, 2);
        const int iconW = juce::jmin (col.getWidth() + 8, juce::roundToInt (iconSpace.getHeight() / 0.768f));
        const int iconH = juce::jmin (iconSpace.getHeight(), juce::roundToInt (iconW * 0.768f));
        modeIcon.setBounds (iconSpace.withSizeKeepingCentre (iconW, iconH));
    }
}
