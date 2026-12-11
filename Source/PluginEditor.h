// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "EqGraph.h"
#include "LookAndFeel.h"

// Every knob: Shift-drag and Shift + mouse wheel move it about 10x finer. An optional snapper
// keeps values on the classic EQ's positions / ranges (73 / PT ticks).
class GabKnob : public juce::Slider
{
public:
    static constexpr float fineFactor = 0.1f;

    std::function<double (double)> snapper;

    double snapValue (double attempted, DragMode) override { return snapper ? snapper (attempted) : attempted; }

    // The drag follows a "virtual" mouse that moves 10x less while Shift is held. Switching
    // Shift on or off in the middle of a drag never makes the knob jump.
    void mouseDown (const juce::MouseEvent& e) override
    {
        virtualPos = lastPos = e.position;
        juce::Slider::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        virtualPos += (e.position - lastPos) * (e.mods.isShiftDown() ? fineFactor : 1.0f);
        lastPos = e.position;
        juce::Slider::mouseDrag (e.withNewPosition (virtualPos));
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (! e.mods.isShiftDown())
            return juce::Slider::mouseWheelMove (e, wheel);

        // (macOS turns Shift + wheel into a sideways scroll: take whichever direction it arrives in)
        auto fine = wheel;
        fine.deltaY = (std::abs (wheel.deltaY) >= std::abs (wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * fineFactor;
        fine.deltaX = 0.0f;
        juce::Slider::mouseWheelMove (e, fine);
    }

private:
    juce::Point<float> virtualPos, lastPos;
};

// The band's name panel: click to switch the band on (coloured) or off (grey)
class BandButton : public juce::TextButton
{
public:
    explicit BandButton (juce::Colour bandColour) : colour (bandColour)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    float textScale = 1.0f;   // follows the window below the base size

private:
    juce::Colour colour;
};

// The small "73" / "PT" tick beside the Analog / Tube button
class TickBox : public juce::Button
{
public:
    TickBox (const juce::String& label, juce::Colour accentIn) : juce::Button (label), accent (accentIn)
    {
        setClickingTogglesState (false);
    }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    static juce::Font labelFont (float height) { return gab1::uiFont (juce::jmax (7.0f, height * 0.58f), true); }

private:
    juce::Colour accent;
};

// Small toggle beside the band name on bands 1 and 5: bell or shelf
class ShapeButton : public juce::Button
{
public:
    ShapeButton (juce::Colour bandColour, bool lowShelf)
        : juce::Button ("shape"), colour (bandColour), isLow (lowShelf)
    {
        setClickingTogglesState (true);
        setTooltip (lowShelf ? "Bell / low shelf" : "Bell / high shelf");
    }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Colour colour;
    bool isLow;
};

// One column of controls: on/off panel plus knobs for a single band
class NodeStrip : public juce::Component
{
public:
    NodeStrip (Gab1Processor&, int node);
    ~NodeStrip() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    void setSelected (bool shouldBeSelected);
    void refresh();

    // Knob size (grows at half the window's rate) and value text height, set by the editor;
    // textScale: captions and labels (shrink with the window below the base size)
    void setKnobSizes (int knobDiameter, int valueTextHeight, float textScale);

    // For lining up the right-hand column: the header panel, and the bottom of the last value text
    juce::Rectangle<int> getHeaderBounds() const { return headerBounds; }
    int getLastValueBottom() const { return q.getBottom(); }

    // 73 / PT: which controls the classic EQ has (the others are locked or the strip greyed out)
    void setClassicModel (int model);

    std::function<void (int)> onSelect;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    void setupKnob (GabKnob&, const juce::String& name, bool bipolar,
                    std::unique_ptr<APVTS::SliderAttachment>& attachment);
    void applyStates();
    void setFreqFromStep();

    Gab1Processor& proc;
    const int node;
    bool selected = false;
    bool enabled = true;
    bool qActive = true;
    int knobD = 50, valueH = 16;
    juce::Rectangle<int> headerBounds;
    float textS = 1.0f;
    int classicModel = 0;
    gab1::classic::BandRule rule;   // of the current classic model (rule.used false = none / unused)

    BandButton power;
    std::unique_ptr<ShapeButton> shapeButton;                       // bands 1 and 5
    std::unique_ptr<APVTS::ButtonAttachment> shapeAttachment;
    GabKnob slope;   // cuts: 4-position slope knob
    GabKnob freq, gain, q;
    GabKnob freqSteps;   // 73 / PT: the frequency as a stepped knob with the classic positions
    juce::String freqStepsCaption = "FREQ";

    std::unique_ptr<APVTS::ButtonAttachment> powerAttachment;
    std::unique_ptr<APVTS::SliderAttachment> slopeAttachment;
    std::unique_ptr<APVTS::SliderAttachment> freqAttachment, gainAttachment, qAttachment;

    std::vector<std::pair<juce::Rectangle<int>, juce::String>> captions;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NodeStrip)
};

// Picture of the selected mode's gear, drawn as vector paths in a rounded, softly lit box:
// a DSP chip (Digital), a transformer between two console knobs (Analog), two glowing valves (Tube)
class ModeIcon : public juce::Component
{
public:
    void setMode (int newMode, float newGlow);
    void paint (juce::Graphics&) override;

private:
    int mode = 0;
    float glow = 0.5f;
    juce::Image glowImage;
    int glowKey = -1;
};

//==============================================================================
// Two light pillars (left / right) with IN / OUT buttons below: the level going into the EQ
// (after INPUT) or leaving the plugin
class LevelMeter : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeter (Gab1Processor&);
    ~LevelMeter() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void setTextScale (float s) { textScale = s; resized(); }

    static constexpr float minDb = -48.0f, maxDb = 6.0f;
    bool showsInput() const { return inButton.getToggleState(); }
    void setSource (bool input);
    juce::Button& getButton (bool input) { return input ? (juce::Button&) inButton : (juce::Button&) outButton; }
    void poll() { timerCallback(); }   // (tests)
    float getLevelDb (int ch) const { return levelDb[(size_t) ch]; }

private:
    void timerCallback() override;

    Gab1Processor& proc;
    juce::TextButton inButton { "IN" }, outButton { "OUT" };
    juce::Rectangle<int> pillars;
    std::array<float, 2> levelDb { minDb, minDb }, holdDb { minDb, minDb };
    std::array<int, 2> holdTicks { 0, 0 };
    float textScale = 1.0f;
};

// "Reset everything to defaults?" asked inside the window (Reset / Cancel)
class ConfirmOverlay : public juce::Component
{
public:
    ConfirmOverlay();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override { cancel(); }

    // Shows a question; the same overlay is used for RESET and for deleting a preset
    void ask (const juce::String& title, const juce::String& body, const juce::String& confirmText,
              std::function<void()> action);

    std::function<void()> onConfirm;
    juce::TextButton resetButton { "Reset" }, cancelButton { "Cancel" };
    juce::String title { "Reset everything to defaults?" },
                 body { "All bands, Mode, Intensity, 73 / PT, INPUT, IMPACT and OUTPUT go back to how a new GAB-2 EQ starts. This can't be undone." };
    float textScale = 1.0f;

private:
    void cancel() { setVisible (false); }
    juce::Rectangle<int> panel;
};

// Drop-down style button (as in GAB-1 COMP): text on the left, a clean chevron on the right
class DropButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        getLookAndFeel().drawButtonBackground (g, *this, findColour (buttonColourId), over, down);
        auto r = getLocalBounds().toFloat();
        const float h = r.getHeight();
        g.setColour (findColour (textColourOffId));
        g.setFont (getLookAndFeel().getTextButtonFont (*this, getHeight()));
        g.drawFittedText (getButtonText(), r.withTrimmedLeft (h * 0.38f).withTrimmedRight (h * 1.05f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.78f);
        const float cx = r.getRight() - h * 0.62f, cy = r.getCentreY() + h * 0.02f, w = h * 0.17f;
        juce::Path t;
        t.addTriangle (cx - w, cy - w * 0.6f, cx + w, cy - w * 0.6f, cx, cy + w * 0.8f);
        g.fillPath (t);
    }
};

class Gab1Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Gab1Editor (Gab1Processor&);
    ~Gab1Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    EqGraph& getGraph() { return graph; }
    void updateColourControls();   // picture + Intensity follow the Mode
    void setDisplayRange (int db);

    // (for the tests)
    juce::Button& getEqOnButton() { return eqOnButton; }
    juce::Button& getClassicTick (int model) { return model == gab1::classic73 ? (juce::Button&) tick73 : (juce::Button&) tickPT; }
    GabKnob& getOutputKnob() { return outputKnob; }
    juce::Button& getResetButton() { return resetButton; }
    ConfirmOverlay& getConfirm() { return confirm; }
    LevelMeter& getMeter() { return meter; }
    GabKnob& getIntensityKnob() { return intensityKnob; }
    GabKnob& getImpactKnob() { return impactKnob; }
    GabKnob& getInputKnob() { return inputKnob; }
    NodeStrip& getStrip (int node) { return *strips[(size_t) node]; }
    juce::Button& getModeButton (int mode) { return modeButtons[(size_t) mode]; }
    // The size a new GAB-2 window opens at: the smallest size, 15% wider (same shape)
    static juce::Point<int> defaultSize();
    void syncNow() { timerCallback(); }
    juce::Button& getPresetsButton() { return presetsButton; }
    juce::Button& getSaveButton() { return saveButton; }
    juce::Button& getSaveAsButton() { return saveAsButton; }
    juce::Button& getDeleteButton() { return deleteButton; }
    juce::Rectangle<int> getPresetsTitle() const { return presetsTitle; }
    juce::Rectangle<int> getRangeLabelArea() const { return rangeLabelArea; }
    juce::Rectangle<int> getLastRangeButtonBounds() const { return rangeButtons.back().getBounds(); }
    void updateHeader();   // preset name, Delete on/off

private:
    void timerCallback() override;
    void selectNode (int node);
    void updateRangeButtons();
    void updateEqOnButton();
    void updateClassicTicks();
    void startIntensityHint();

    Gab1Processor& proc;
    gab1::Gab1LookAndFeel lookAndFeel;

    EqGraph graph;
    std::array<std::unique_ptr<NodeStrip>, gab1::numNodes> strips;

    std::array<juce::TextButton, 4> rangeButtons; // +/-6, 12, 18, 24 dB
    BandButton eqOnButton { gab1::colours::curve };
    GabKnob outputKnob, impactKnob, inputKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAttachment, impactAttachment, inputAttachment;
    juce::Rectangle<int> headerArea, outputPanel, rangeLabelArea, impactCaption, outputCaption, inputCaption, impactValue, outputValue;
    LevelMeter meter;
    juce::TextButton resetButton { "RESET" };
    juce::Rectangle<int> titleArea, bylineArea;
    inline static const juce::String bylineText { "by Elteko Sound Design" };
    static juce::Font titleFont (float fs)  { return gab1::uiFont (22.0f * fs, true); }
    static juce::Font bylineFont (float fs) { return gab1::uiFont (10.5f * fs); }
    static juce::Font headerLabelFont (float fs) { return gab1::uiFont (10.5f * fs, true); }   // PRESET, DISPLAY

    // PRESET: the name box is the list; Save, Save as, Delete next to it (as in GAB-1 COMP)
    DropButton presetsButton { "Default" };
    juce::TextButton saveButton { "Save" }, saveAsButton { "Save as..." }, deleteButton { "Delete" };
    juce::Rectangle<int> presetsTitle;
    std::unique_ptr<juce::FileChooser> chooser;
    void showPresetMenu();
    void savePresetAs();
    void openPresetFile();
    void afterPresetLoad();
    // (for the tests)
public:
    juce::Rectangle<int> getTitleArea() const { return titleArea; }
    juce::Rectangle<int> getBylineArea() const { return bylineArea; }
    juce::Rectangle<int> getRangeButtonBounds() const { return rangeButtons[0].getBounds(); }
private:
    ConfirmOverlay confirm;

    // Picking Analog or Tube: Intensity's ring sweeps up to 100 and back, as a hint (sound unchanged)
    struct Animator : juce::Timer { std::function<void()> tick; void timerCallback() override { if (tick) tick(); } };
    Animator hintAnimator;
    double hintStartMs = 0.0;

    // Colour section: Mode drop-down, picture of the gear, Intensity knob
    std::array<juce::TextButton, 3> modeButtons;   // Digital | Analog | Tube (plain buttons: no pop-up menu)
    ModeIcon modeIcon;
    GabKnob intensityKnob;
    TickBox tick73 { "73", juce::Colour (0xff5aaaea) }, tickPT { "PT", juce::Colour (0xfff2a95a) };
    int shownClassic = -1;
    float uiScale = 1.0f;   // fixed-size text and boxes: follow the window below the base size only
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> intensityAttachment;
    juce::Rectangle<int> colourPanel, modeCaption, intensityCaption, intensityValue;
    int shownMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Gab1Editor)
};
