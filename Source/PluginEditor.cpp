// GAB-1 COMP - Compressor by Elteko Sound Design

#include "PluginEditor.h"

using namespace gabcomp;

namespace
{
    constexpr int baseWidth = 1000, baseHeight = 640;
    const juce::Colour offPanel { 0xff2c3038 };
}

//==============================================================================
void SwitchButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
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
    const float h = bounds.getHeight();
    auto textArea = bounds;

    if (withIcon)
    {
        const auto iconArea = bounds.withWidth (h).reduced (h * 0.28f);
        const auto c = iconArea.getCentre();
        const float r = iconArea.getWidth() * 0.5f;
        juce::Path icon;
        icon.addCentredArc (c.x, c.y, r, r, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.7f, true);
        g.setColour (ink);
        g.strokePath (icon, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (c.x, c.y - r - 1.0f, c.x, c.y - r * 0.05f, 1.6f);
        textArea = bounds.withTrimmedLeft (h * 0.85f).withTrimmedRight (h * 0.35f);
    }

    g.setColour (ink);
    g.setFont (uiFont (12.0f, true));
    g.drawText (getButtonText(), textArea, juce::Justification::centred);
}

//==============================================================================
CompEditor::CompEditor (CompProcessor& p)
    : AudioProcessorEditor (&p), proc (p), transfer (p),
      inMeter (Meter::Kind::level, "IN", colours::textDim.brighter (0.4f)),
      grMeter (Meter::Kind::reduction, "GR", accent::reduction),
      outMeter (Meter::Kind::level, "OUT", colours::textDim.brighter (0.4f))
{
    setLookAndFeel (&lookAndFeel);

    for (auto* c : std::initializer_list<juce::Component*> { &transfer, &history, &inMeter, &grMeter, &outMeter })
        addAndMakeVisible (c);

    setupKnob (threshold, thresholdId, "THRESHOLD", accent::threshold, 1.0f); // arc fills from the right (0 dB)
    setupKnob (ratio,     ratioId,     "RATIO",     accent::ratio);
    setupKnob (knee,      kneeId,      "KNEE",      accent::knee);
    setupKnob (attack,    attackId,    "ATTACK",    accent::attack);
    setupKnob (release,   releaseId,   "RELEASE",   accent::release);
    setupKnob (hpf,       scHpfId,     "HIGH-PASS", accent::sidechain);
    setupKnob (makeup,    makeupId,    "MAKEUP",    accent::output);
    setupKnob (mix,       mixId,       "MIX",       accent::output);

    panels[0] = { "COMPRESSION", {}, {}, { &threshold, &ratio, &knee } };
    panels[1] = { "TIMING",      {}, {}, { &attack, &release } };
    panels[2] = { "SIDECHAIN",   {}, {}, { &hpf } };
    panels[3] = { "OUTPUT",      {}, {}, { &makeup, &mix } };

    autoButton.setButtonText ("AUTO");
    autoButton.setTooltip ("Auto release: adapts to the music (fast after short peaks, slower under steady compression)");
    addAndMakeVisible (autoButton);
    autoAttachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, autoRelId, autoButton);

    // Compressor on/off (the same switch as the DAW's bypass)
    onButton.setTooltip ("Switch the compressor on or off to compare");
    onButton.onClick = [this]
    {
        if (auto* bypass = proc.apvts.getParameter (bypassId))
        {
            bypass->beginChangeGesture();
            bypass->setValueNotifyingHost (onButton.getToggleState() ? 0.0f : 1.0f);
            bypass->endChangeGesture();
        }
        updateOnButton();
    };
    addAndMakeVisible (onButton);
    updateOnButton();
    updateReleaseState();

    setResizable (true, true);
    setResizeLimits (800, 512, 1700, 1088);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (baseWidth, baseHeight);

    lastTick = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

CompEditor::~CompEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void CompEditor::setupKnob (KnobSlot& slot, const juce::String& paramId, const juce::String& caption,
                            juce::Colour colour, float arcOrigin)
{
    auto& s = slot.knob;
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 16);
    s.setColour (juce::Slider::rotarySliderFillColourId, colour);
    s.setColour (juce::Slider::textBoxTextColourId, colours::text);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    s.getProperties().set ("arcOrigin", arcOrigin);
    s.setScrollWheelEnabled (true);
    addAndMakeVisible (s);

    slot.caption = caption;
    slot.attachment = std::make_unique<APVTS::SliderAttachment> (proc.apvts, paramId, s);

    if (auto* prm = proc.apvts.getParameter (paramId))
        s.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
}

void CompEditor::updateOnButton()
{
    const bool on = ! proc.isCompBypassed();
    onButton.setToggleState (on, juce::dontSendNotification);
    onButton.setButtonText (on ? "COMP ON" : "COMP OFF");
}

void CompEditor::updateReleaseState()
{
    // With AUTO on, the release knob is not used: shown dimmed
    const bool dim = autoButton.getToggleState();
    if (dim != releaseDimmed)
    {
        releaseDimmed = dim;
        release.knob.setAlpha (dim ? 0.35f : 1.0f);
        repaint();
    }
}

void CompEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double dt = juce::jlimit (0.005, 0.1, (now - lastTick) * 0.001);
    lastTick = now;

    const float gr  = proc.meterGainReduction.take (0.0f);
    const float in  = proc.meterInput.take (-100.0f);
    const float out = proc.meterOutput.take (-100.0f);
    const float det = proc.meterDetector.take (-100.0f);

    inMeter.update (in, dt);
    grMeter.update (gr, dt);
    outMeter.update (out, dt);

    history.push (grMeter.getDisplayed(), in);
    transfer.setLive (det, gr, det > -99.0f);

    updateOnButton();      // follows the DAW's bypass too
    updateReleaseState();
}

void CompEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header
    auto header = headerArea.reduced (14, 0);
    g.setColour (colours::text);
    g.setFont (uiFont (22.0f, true));
    g.drawText ("GAB-1 COMP", header.removeFromLeft (148), juce::Justification::centredLeft);
    g.setColour (colours::textDim);
    g.setFont (uiFont (11.0f));
    g.drawText ("ELTEKO SOUND DESIGN", header.removeFromLeft (150), juce::Justification::centredLeft);

    g.drawText ("Double-click: default    Shift-drag: fine    Click a value: type it",
                hintArea, juce::Justification::centred);

    // Meter panel behind IN / GR / OUT
    const auto meterPanel = inMeter.getBounds().getUnion (outMeter.getBounds()).expanded (8).toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (meterPanel, 7.0f);

    // Control panels
    for (const auto& panel : panels)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (panel.bounds.toFloat().reduced (0.5f), 7.0f);

        g.setColour (colours::text.withAlpha (0.85f));
        g.setFont (uiFont (11.5f, true));
        g.drawText (panel.title, panel.titleArea, juce::Justification::centred);
        g.setColour (colours::grid);
        g.drawHorizontalLine (panel.titleArea.getBottom() + 2, (float) panel.bounds.getX() + 14.0f,
                              (float) panel.bounds.getRight() - 14.0f);

        g.setFont (uiFont (10.5f, true));
        for (auto* slot : panel.slots)
        {
            const bool dim = (slot == &release) && releaseDimmed;
            g.setColour (colours::textDim.withAlpha (dim ? 0.45f : 1.0f));
            g.drawText (slot->caption, slot->captionArea, juce::Justification::centred);
        }
    }
}

void CompEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseWidth;
    auto area = getLocalBounds().reduced (12);

    headerArea = area.removeFromTop (34);
    area.removeFromTop (8);

    auto header = headerArea.reduced (2, 5);
    onButton.setBounds (header.removeFromRight (juce::roundToInt (104 * juce::jmin (1.0f, scale))));
    hintArea = header.withTrimmedLeft (300).withTrimmedRight (16);

    // Top: transfer curve | gain reduction history | meters
    auto top = area.removeFromTop (juce::roundToInt (area.getHeight() * 0.52f));
    area.removeFromTop (10);

    const int gap = 10;
    auto meters = top.removeFromRight (juce::roundToInt (196 * scale)).reduced (8);
    top.removeFromRight (gap);
    transfer.setBounds (top.removeFromLeft (top.getHeight()));
    top.removeFromLeft (gap);
    history.setBounds (top);

    const int levelW = meters.getWidth() / 4;
    inMeter.setBounds (meters.removeFromLeft (levelW));
    outMeter.setBounds (meters.removeFromRight (levelW));
    grMeter.setBounds (meters.reduced (4, 0));

    // Bottom: control panels, width by number of knobs
    const int totalSlots = 8;
    const int panelGap = 8;
    const int slotWidth = (area.getWidth() - panelGap * ((int) panels.size() - 1)) / totalSlots;

    for (size_t i = 0; i < panels.size(); ++i)
    {
        auto& panel = panels[i];
        const int w = (i == panels.size() - 1) ? area.getWidth() : slotWidth * (int) panel.slots.size();
        panel.bounds = area.removeFromLeft (w);
        area.removeFromLeft (panelGap);

        auto inner = panel.bounds.reduced (8);
        panel.titleArea = inner.removeFromTop (18);
        inner.removeFromTop (8);

        // Room under every knob for the AUTO button, so all knobs line up
        auto buttonRow = inner.removeFromBottom (26);
        inner.removeFromBottom (4);

        const int colW = inner.getWidth() / (int) panel.slots.size();
        for (auto* slot : panel.slots)
        {
            auto col = inner.removeFromLeft (colW);
            slot->captionArea = col.removeFromTop (14);
            col.removeFromTop (4);

            // Knob plus its value just below it, kept together near the caption
            const int textH = 18;
            const int size = juce::jlimit (48, juce::roundToInt (104 * scale), juce::jmin (col.getWidth() - 16, slotWidth - 34, col.getHeight() - textH));
            const int x = col.getCentreX() - (size + 20) / 2;
            const int y = col.getY() + (col.getHeight() - size - textH) / 2;
            slot->knob.setBounds (x, y, size + 20, size + textH);

            if (slot == &release)
            {
                const auto b = buttonRow.withX (col.getX()).withWidth (col.getWidth());
                autoButton.setBounds (b.withSizeKeepingCentre (juce::jmin (76, b.getWidth() - 10), 24));
            }
        }
    }
}
