// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "EqGraph.h"
#include "LookAndFeel.h"

// The band's name panel: click to switch the band on (coloured) or off (grey)
class BandButton : public juce::TextButton
{
public:
    explicit BandButton (juce::Colour bandColour) : colour (bandColour)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Colour colour;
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

    // Knob size (grows at half the window's rate) and value text height, set by the editor
    void setKnobSizes (int knobDiameter, int valueTextHeight);

    std::function<void (int)> onSelect;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    void setupKnob (juce::Slider&, const juce::String& name, bool bipolar,
                    std::unique_ptr<APVTS::SliderAttachment>& attachment);

    Gab1Processor& proc;
    const int node;
    bool selected = false;
    bool enabled = true;
    bool qActive = true;
    int knobD = 50, valueH = 16;

    BandButton power;
    std::unique_ptr<ShapeButton> shapeButton;                       // bands 1 and 5
    std::unique_ptr<APVTS::ButtonAttachment> shapeAttachment;
    juce::Slider slope;   // cuts: 4-position slope knob
    juce::Slider freq, gain, q;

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

private:
    void timerCallback() override;
    void selectNode (int node);
    void updateRangeButtons();
    void updateEqOnButton();

    Gab1Processor& proc;
    gab1::Gab1LookAndFeel lookAndFeel;

    EqGraph graph;
    std::array<std::unique_ptr<NodeStrip>, gab1::numNodes> strips;

    std::array<juce::TextButton, 4> rangeButtons; // +/-6, 12, 18, 24 dB
    BandButton eqOnButton { gab1::colours::curve };
    juce::Slider outputKnob, impactKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAttachment, impactAttachment;
    juce::Rectangle<int> headerArea, outputPanel, rangeLabelArea, impactCaption, outputCaption, impactValue, outputValue;

    // Colour section: Mode drop-down, picture of the gear, Intensity knob
    std::array<juce::TextButton, 3> modeButtons;   // Digital | Analog | Tube (plain buttons: no pop-up menu)
    ModeIcon modeIcon;
    juce::Slider intensityKnob;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> intensityAttachment;
    juce::Rectangle<int> colourPanel, modeCaption, intensityCaption, intensityValue;
    int shownMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Gab1Editor)
};
