// GAB-1 COMP - Compressor by Elteko Sound Design

#include "PluginEditor.h"

using namespace gabcomp;

namespace
{
    constexpr int baseWidth = 1000, baseHeight = 533;
    constexpr float minWindowScale = 0.8f;            // 800 x 444: also the size it opens at
    // Text follows GAB-2 EQ's rules, calibrated so that at the opening size every font matches the
    // EQ's opening size (its text is 0.8045 of full size there)
    constexpr float fontRefWidth = 800.0f / 0.8045f;
    float fixedScaleFor (float ws) { return juce::jmin (1.0f, ws); }
    float textScaleFor (float ws)  { return ws < 1.0f ? ws : 1.0f + 0.25f * (ws - 1.0f); }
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
    const auto text = getButtonText();
    if (text.startsWithChar ((juce::juce_wchar) 0x221e))
    {
        // "∞ : 1" with the infinity sign drawn larger, so it isn't tiny next to the 1
        const auto big = uiFont (19.0f * textScale, true), small = uiFont (12.0f * textScale, true);
        const auto rest = text.substring (1);
        const float wBig = juce::GlyphArrangement::getStringWidth (big, text.substring (0, 1));
        const float wRest = juce::GlyphArrangement::getStringWidth (small, rest);
        const float x0 = textArea.getCentreX() - (wBig + wRest) * 0.5f;
        g.setFont (big);
        g.drawText (text.substring (0, 1), juce::Rectangle<float> (x0, textArea.getY() - 1.5f * textScale, wBig + 2.0f, textArea.getHeight()),
                    juce::Justification::centredLeft);
        g.setFont (small);
        g.drawText (rest, juce::Rectangle<float> (x0 + wBig, textArea.getY(), wRest + 2.0f, textArea.getHeight()),
                    juce::Justification::centredLeft);
    }
    else
    {
        g.setFont (uiFont (12.0f * textScale, true));
        g.drawText (text, textArea, juce::Justification::centred);
    }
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
    setupKnob (lpf,       scLpfId,     "LOW-PASS",  accent::sidechain, 1.0f);   // arc fills from the right (Off = 20 kHz)
    setupKnob (makeup,    makeupId,    "MAKEUP",    accent::output);
    setupKnob (mix,       mixId,       "MIX",       accent::output);

    panels[0] = { "COMPRESSION", {}, {}, { &threshold, &ratio, &knee } };
    panels[1] = { "TIMING",      {}, {}, { &attack, &release } };
    panels[2] = { "SIDECHAIN",   {}, {}, { &hpf, &lpf } };
    panels[3] = { "OUTPUT",      {}, {}, { &makeup, &mix } };

    autoButton.setButtonText ("AUTO");
    autoButton.setTooltip ("Auto release: adapts to the music (fast after short peaks, slower under steady compression)");
    addAndMakeVisible (autoButton);
    infButton.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e : 1")));
    infButton.setTooltip ("Infinite ratio: the compressor becomes a limiter (set a fast attack)");
    addAndMakeVisible (infButton);
    infAttachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, ratioInfId, infButton);

    // The two sidechain filters push each other: never closer than an octave
    auto pushFilters = [this] (bool fromHighPass)
    {
        if (pushing) return;
        pushing = true;
        const double h = hpf.knob.getValue(), l = lpf.knob.getValue();
        const double gap = std::pow (2.0, (double) minFilterGapOctaves);
        if (! lpfIsOff ((float) l))
        {
            if (fromHighPass && l < h * gap)
                lpf.knob.setValue (juce::jmin ((double) maxLpf, h * gap), juce::sendNotificationSync);
            else if (! fromHighPass && h * gap > l)
                hpf.knob.setValue (juce::jmax ((double) minHpf, l / gap), juce::sendNotificationSync);
        }
        pushing = false;
    };
    hpf.knob.onValueChange = [pushFilters] { pushFilters (true); };
    lpf.knob.onValueChange = [pushFilters] { pushFilters (false); };

    extButton.setButtonText ("EXT");
    extButton.setTooltip ("EXT: the compressor listens to the sidechain input (another track routed to it in your DAW) instead of its own signal");
    listenButton.setButtonText ("LISTEN");
    listenButton.setTooltip ("Hear what the compressor is listening to (after the high-pass)");
    addAndMakeVisible (extButton);
    addAndMakeVisible (listenButton);
    extAttachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, scExtId, extButton);
    listenAttachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, scListenId, listenButton);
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
    // RESET (asks first)
    resetButton.setTooltip ("Reset everything to defaults (asks first)");
    resetButton.onClick = [this]
    {
        confirm.ask ("Reset everything to defaults?",
                     "All controls go back to how a new GAB-1 COMP starts. This can't be undone.",
                     "Reset", [this] { proc.resetToDefaults(); });
    };
    addAndMakeVisible (resetButton);

    // PRESET: the name box is the list; Save, Save as, Delete next to it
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
        const auto f = proc.getPresetFile();
        if (! f.existsAsFile()) return;
        confirm.ask ("Delete preset \"" + proc.getPresetName() + "\"?",
                     "The preset file goes to the Trash (Recycle Bin on Windows). The controls stay as they are.",
                     "Delete", [this] { proc.deleteCurrentPreset(); updateHeader(); });
    };

    // LOOK-AHEAD: None, 2, 5, 7, 10 ms
    lookAheadButton.setTooltip ("Look-ahead: the compressor hears the audio a few ms early. Adds that much delay, so keep it on None while tracking or playing live");
    lookAheadButton.onClick = [this] { showLookAheadMenu(); };
    for (auto* b : { (juce::TextButton*) &presetsButton, (juce::TextButton*) &lookAheadButton, &saveButton, &saveAsButton, &deleteButton })
    {
        b->setColour (juce::TextButton::buttonColourId, resetButton.findColour (juce::TextButton::buttonColourId));
        b->setColour (juce::TextButton::textColourOffId, resetButton.findColour (juce::TextButton::textColourOffId));
        addAndMakeVisible (*b);
    }
    addChildComponent (confirm);
    updateHeader();

    updateOnButton();
    updateReleaseState();

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (baseWidth * minWindowScale), juce::roundToInt (baseHeight * minWindowScale),
                     juce::roundToInt (baseWidth * 1.7f), juce::roundToInt (baseHeight * 1.7f));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (juce::roundToInt (baseWidth * minWindowScale), juce::roundToInt (baseHeight * minWindowScale));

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
    // With AUTO on, the release knob is not used; with infinity on, the ratio knob is not used: shown dimmed
    const bool dim = autoButton.getToggleState();
    if (dim != releaseDimmed)
    {
        releaseDimmed = dim;
        release.knob.setAlpha (dim ? 0.35f : 1.0f);
        repaint();
    }

    const bool infOn = infButton.getToggleState();
    if (infOn != ratioDimmed)
    {
        ratioDimmed = infOn;
        ratio.knob.setAlpha (infOn ? 0.35f : 1.0f);
        repaint();
    }

    // EXT hint: external sidechain is on, but nothing has come in for a few seconds
    const bool hint = extButton.getToggleState() && proc.scNoSignal.load();
    if (hint != noSignal)
    {
        noSignal = hint;
        extButton.setAccent (hint ? juce::Colour (0xffffa94d) : accent::sidechain);
        repaint();
    }
}

void CompEditor::updateHeader()
{
    const auto name = proc.getPresetName();
    if (presetsButton.getButtonText() != name)
        presetsButton.setButtonText (name);
    const auto look = lookAheadName (proc.getLookAheadIndex());
    if (lookAheadButton.getButtonText() != look)
        lookAheadButton.setButtonText (look);
    const bool canDelete = proc.getPresetFile().existsAsFile();
    if (deleteButton.isEnabled() != canDelete)
        deleteButton.setEnabled (canDelete);
}

void CompEditor::showPresetMenu()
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

    juce::Component::SafePointer<CompEditor> safe (this);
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
                            if (result >= 1 && result <= files.size())
                                safe->proc.loadPreset (files[result - 1]);
                            safe->updateHeader();
                        });
}

void CompEditor::savePresetAs()
{
    auto folder = proc.getPresetFolder();
    folder.createDirectory();
    const auto name = proc.getPresetFile().existsAsFile() ? proc.getPresetName() + " copy" : juce::String ("My preset");
    chooser = std::make_unique<juce::FileChooser> ("Save GAB-1 COMP preset",
                                                   folder.getChildFile (name + CompProcessor::presetExtension),
                                                   juce::String ("*") + CompProcessor::presetExtension);
    juce::Component::SafePointer<CompEditor> safe (this);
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

void CompEditor::openPresetFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Open GAB-1 COMP preset", proc.getPresetFolder(),
                                                   juce::String ("*") + CompProcessor::presetExtension);
    juce::Component::SafePointer<CompEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && safe->proc.loadPreset (f))
                                  safe->proc.setPresetFolder (f.getParentDirectory());
                              safe->updateHeader();
                          });
}

void CompEditor::showLookAheadMenu()
{
    juce::PopupMenu menu;
    const int current = proc.getLookAheadIndex();
    for (int i = 0; i < (int) lookAheadMs.size(); ++i)
        menu.addItem (i + 1, lookAheadName (i), true, i == current);

    juce::Component::SafePointer<CompEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&lookAheadButton)
                                                  .withMinimumWidth (lookAheadButton.getWidth()),
                        [safe] (int result)
                        {
                            if (safe == nullptr || result == 0) return;
                            if (auto* prm = safe->proc.apvts.getParameter (lookAheadId))
                            {
                                prm->beginChangeGesture();
                                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (result - 1)));
                                prm->endChangeGesture();
                            }
                            safe->updateHeader();
                        });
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

    inMeter.update (in, proc.meterInputR.take (-100.0f), dt);
    grMeter.update (gr, dt);
    outMeter.update (out, proc.meterOutputR.take (-100.0f), dt);

    history.push (grMeter.getDisplayed(), in);
    transfer.setLive (det, gr, det > -99.0f);

    updateOnButton();      // follows the DAW's bypass too
    updateReleaseState();
    updateHeader();
}

void CompEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header: same type sizes as GAB-2 EQ
    const float fs = uiScale;
    g.setColour (colours::text);
    g.setFont (uiFont (22.0f * fs, true));
    g.drawText ("GAB-1 COMP", titleArea, juce::Justification::centredLeft);
    g.setColour (colours::textDim);
    g.setFont (uiFont (11.0f * fs, true));
    g.drawText ("PRESET", presetsTitle.withWidth (presetsTitle.getWidth() + 4), juce::Justification::centredLeft, false);
    g.drawText ("LOOK-AHEAD", lookTitle.withLeft (lookTitle.getX() - 4), juce::Justification::centredRight, false);
    g.setFont (uiFont (10.5f * fs));
    g.drawText ("by Elteko Sound Design", bylineArea, juce::Justification::centredLeft);

    // Meter panel behind IN / GR / OUT
    const auto meterPanel = inMeter.getBounds().getUnion (outMeter.getBounds()).expanded (meterInset).toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (meterPanel, 7.0f);

    // Control panels
    for (const auto& panel : panels)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (panel.bounds.toFloat().reduced (0.5f), 7.0f);

        // Box title: same font and size as TRANSFER / GAIN REDUCTION
        const auto titleFont = uiFont (10.5f, true);
        const auto captionFont = uiFont (10.5f * fs, true);
        g.setColour (colours::textDim);
        g.setFont (titleFont);
        g.drawText (panel.title, panel.titleArea, juce::Justification::centred);

        // Divider exactly midway between the bottom of the title letters and the top of the knob captions
        auto inkBounds = [] (const juce::Font& f, const juce::String& t, juce::Rectangle<int> box)
        {
            juce::GlyphArrangement ga;
            ga.addFittedText (f, t, (float) box.getX(), (float) box.getY(), (float) box.getWidth(), (float) box.getHeight(),
                              juce::Justification::centred, 1);
            return ga.getBoundingBox (0, -1, true);
        };
        const float titleBottom = inkBounds (titleFont, panel.title, panel.titleArea).getBottom();
        const float captionTop = inkBounds (captionFont, panel.slots.front()->caption, panel.slots.front()->captionArea).getY();
        g.setColour (colours::grid);
        g.drawHorizontalLine (juce::roundToInt ((titleBottom + captionTop) * 0.5f - 0.5f), (float) panel.bounds.getX() + 12.0f,
                              (float) panel.bounds.getRight() - 12.0f);

        if (&panel == &panels[2] && noSignal)
        {
            // Hint: EXT is on but nothing is arriving on the sidechain input
            g.setColour (juce::Colour (0xffffa94d));
            g.setFont (uiFont (9.5f * fs, true));
            g.drawText ("NO SIGNAL", panel.titleArea.withTrimmedRight (6).removeFromRight (juce::roundToInt (72.0f * fs)),
                        juce::Justification::centredRight);
        }

        g.setFont (captionFont);
        for (auto* slot : panel.slots)
        {
            const bool dim = ((slot == &release) && releaseDimmed) || ((slot == &ratio) && ratioDimmed);
            g.setColour (colours::textDim.withAlpha (dim ? 0.45f : 1.0f));
            g.drawText (slot->caption, slot->captionArea, juce::Justification::centred);
        }
    }
}

void CompEditor::resized()
{
    const float s = (float) getWidth() / (float) baseWidth;          // layout scale
    const float ws = (float) getWidth() / fontRefWidth;              // text scale basis
    const float fs = uiScale = fixedScaleFor (ws);
    lookAndFeel.smallScale = fs;
    lookAndFeel.valueFontScale = textScaleFor (ws);
    onButton.textScale = fs;
    autoButton.textScale = fs;
    extButton.textScale = fs;
    infButton.textScale = fs;
    listenButton.textScale = fs;
    auto px = [s] (float v) { return juce::roundToInt (v * s); };

    const int gap = px (8.0f);          // the gap GAB-2 EQ keeps between its band strips
    auto area = getLocalBounds().reduced (px (12.0f));

    headerArea = area.removeFromTop (px (34.0f));
    area.removeFromTop (gap);

    // COMP ON and RESET sit exactly midway between the top edge of the window and the top edge of the boxes
    const int boxesTop = area.getY();
    const int btnH = px (24.0f);
    const int btnY = (boxesTop - btnH) / 2;
    onButton.setBounds (getWidth() - px (12.0f) - px (104.0f), btnY, px (104.0f), btnH);
    {
        auto left = headerArea.withTrimmedLeft (px (14.0f));
        titleArea = { left.getX(), left.getY() - px (6.0f), px (150.0f), px (26.0f) };
        const int bylineW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (uiFont (10.5f * fs), "by Elteko Sound Design")) + 2;
        bylineArea = { left.getX(), titleArea.getBottom() - px (2.0f), bylineW, px (13.0f) };

        // RESET: centred between the end of the "GAB-1 COMP" text and the right edge of the TRANSFER box
        const int titleEnd = titleArea.getX() + juce::roundToInt (juce::GlyphArrangement::getStringWidth (uiFont (22.0f * fs, true), "GAB-1 COMP"));
        const int transferRight = area.getX() + px (290.0f);   // the transfer box is square, as tall as the top row
        const int resetW = px (66.0f);
        resetButton.setBounds ((titleEnd + transferRight - resetW) / 2, btnY, resetW, btnH);

        // everything sits inside the width of the GAIN REDUCTION box
        const int sp = px (4.0f);
        const int grLeft = area.getX() + px (290.0f) + gap, grRight = grLeft + px (472.0f);
        // Labels sized to their real text width, so they're never cut off on any computer.
        // The row starts and ends where the rounded corners of the GAIN REDUCTION box end (7 px radius).
        const auto labelFont = uiFont (11.0f * fs, true);
        const int wPreset = juce::roundToInt (juce::GlyphArrangement::getStringWidth (labelFont, "PRESET")) + 1;
        const int wLook   = juce::roundToInt (juce::GlyphArrangement::getStringWidth (labelFont, "LOOK-AHEAD")) + 1;
        const int cornerInset = 7;
        // Label-to-button gap: the average of the old PRESET gap and the old LOOK-AHEAD gap
        const int labelGap = ((px (44.0f) + sp - wPreset) + sp) / 2;
        presetsTitle = { grLeft + cornerInset, btnY, wPreset, btnH };
        presetsButton.setBounds (presetsTitle.getRight() + labelGap, btnY, px (90.0f), btnH);
        saveButton.setBounds (presetsButton.getRight() + sp, btnY, px (44.0f), btnH);
        saveAsButton.setBounds (saveButton.getRight() + sp, btnY, px (66.0f), btnH);
        deleteButton.setBounds (saveAsButton.getRight() + sp, btnY, px (48.0f), btnH);
        lookAheadButton.setBounds (grRight - cornerInset - px (60.0f), btnY, px (60.0f), btnH);
        lookTitle = { lookAheadButton.getX() - labelGap - wLook, btnY, wLook, btnH };
        const int hintFrom = resetButton.getRight(), hintTo = onButton.getX();
        hintArea = { hintFrom + px (10.0f), headerArea.getY(), juce::jmax (0, hintTo - hintFrom - px (20.0f)), headerArea.getHeight() };
        confirm.textScale = fs;
        confirm.setBounds (getLocalBounds());
    }

    // Top: transfer curve | gain reduction history | meters (same size as before)
    auto top = area.removeFromTop (px (290.0f));
    area.removeFromTop (gap);

    meterInset = juce::jmax (4, px (8.0f));
    auto meters = top.removeFromRight (px (196.0f)).reduced (meterInset);
    top.removeFromRight (gap);
    transfer.setBounds (top.removeFromLeft (top.getHeight()));
    top.removeFromLeft (gap);
    history.setBounds (top);

    const int levelW = meters.getWidth() / 4;
    inMeter.setBounds (meters.removeFromLeft (levelW));
    outMeter.setBounds (meters.removeFromRight (levelW));
    grMeter.setBounds (meters.reduced (4, 0));

    // Bottom: control panels, another 20% shorter. AUTO sits in the TIMING title row; the SIDECHAIN
    // box is two slots wide: the filter knob and the EXT / LISTEN buttons beside it
    const int slotsPerPanel[4] = { 3, 2, 2, 2 };
    const int totalSlots = 9;
    const int slotWidth = (area.getWidth() - gap * 3) / totalSlots;
    const int knobSize = juce::roundToInt (0.8f * (float) ((area.getWidth() - gap * 3) / 8 - 34));
    const int textH = juce::roundToInt (16.0f * lookAndFeel.valueFontScale) + 2;

    for (size_t i = 0; i < panels.size(); ++i)
    {
        auto& panel = panels[i];
        const int w = (i == panels.size() - 1) ? area.getWidth() : slotWidth * slotsPerPanel[i];
        panel.bounds = area.removeFromLeft (w);
        area.removeFromLeft (gap);

        auto inner = panel.bounds.reduced (px (6.0f));
        panel.titleArea = inner.removeFromTop (px (21.0f));   // 5 px taller for the bigger titles
        inner.removeFromTop (px (6.5f));   // captions sit a few pixels below the divider line

        // Small buttons along the bottom of the box (AUTO under RELEASE; EXT and LISTEN under the knob)
        const int btnW = px (52.0f), btnH = px (20.0f);
        auto knobsArea = inner;
        auto buttonRow = knobsArea.removeFromBottom (btnH + px (3.0f)).withTrimmedBottom (px (3.0f));

        if (i == 2)
        {
            const int colW2 = knobsArea.getWidth() / 2;   // the two knob columns
            const int cx = knobsArea.getX() + colW2;     // midway between the two knobs
            const int half = px (12.0f);                 // gap: 3x the old one, plus 5 px
            extButton.setBounds (cx - half - btnW, buttonRow.getY(), btnW, btnH);
            listenButton.setBounds (cx + half, buttonRow.getY(), btnW, btnH);
        }

        const int colW = knobsArea.getWidth() / (int) panel.slots.size();
        for (auto* slot : panel.slots)
        {
            auto col = knobsArea.removeFromLeft (colW);
            slot->captionArea = col.removeFromTop (px (14.0f));
            col.removeFromTop (px (6.0f));     // knobs a little further below their captions

            const int size = juce::jmin (knobSize, col.getHeight() - textH);
            const int bw = size + 20;
            slot->knob.setBounds (col.getCentreX() - bw / 2, col.getY(), bw, size + textH);
            slot->knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, bw + 10, textH);

            if (slot == &ratio)
                infButton.setBounds (col.getCentreX() - btnW / 2, buttonRow.getY(), btnW, btnH);

            if (slot == &release)
                autoButton.setBounds (col.getCentreX() - btnW / 2, buttonRow.getY(), btnW, btnH);
        }
    }
}
