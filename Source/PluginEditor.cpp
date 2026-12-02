// GAB-1 EQ - Parametric EQ by Elteko Sound Design

#include "PluginEditor.h"

using namespace gab1;

namespace
{
    constexpr int baseWidth = 1060, baseHeight = 700;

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

    selectNode (3);

    setResizable (true, true);
    setResizeLimits (880, 580, 1700, 1122);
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
}

void Gab1Editor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header
    auto header = headerArea.reduced (14, 0);
    g.setColour (colours::text);
    g.setFont (uiFont (22.0f, true));
    g.drawText ("GAB-1 EQ", header.removeFromLeft (118), juce::Justification::centredLeft);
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
    const int numColumns = numNodes + 1;
    const int columnWidth = (controls.getWidth() - gap * (numColumns - 1)) / numColumns;

    for (auto& s : strips)
    {
        s->setBounds (controls.removeFromLeft (columnWidth));
        controls.removeFromLeft (gap);
    }

    outputPanel = controls;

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
