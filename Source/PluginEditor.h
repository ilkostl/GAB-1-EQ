// GAB-1 COMP - Compressor by Elteko Sound Design

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Displays.h"
#include "LookAndFeel.h"

// Rotary knob. Hold Shift when you click for fine adjustment.
class Knob : public juce::Slider
{
public:
    void mouseDown (const juce::MouseEvent& e) override
    {
        setMouseDragSensitivity (e.mods.isShiftDown() ? 1250 : 250);
        juce::Slider::mouseDown (e);
    }
};

// Coloured switch panel (as on GAB-1 EQ): coloured when on, grey when off.
// With a power symbol for the main ON/OFF switch.
class SwitchButton : public juce::TextButton
{
public:
    SwitchButton (juce::Colour c, bool powerIcon) : colour (c), withIcon (powerIcon)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Colour colour;
    bool withIcon;
};

//==============================================================================
class CompEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CompEditor (CompProcessor&);
    ~CompEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // For the test program: run the display updates without waiting for the timer
    void tickForTest (int frames) { for (int i = 0; i < frames; ++i) timerCallback(); }

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct KnobSlot
    {
        Knob knob;
        juce::String caption;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
        juce::Rectangle<int> captionArea;
    };

    struct Panel
    {
        juce::String title;
        juce::Rectangle<int> bounds, titleArea;
        std::vector<KnobSlot*> slots;
    };

    void timerCallback() override;
    void setupKnob (KnobSlot&, const juce::String& paramId, const juce::String& caption,
                    juce::Colour colour, float arcOrigin = 0.0f);
    void updateOnButton();
    void updateReleaseState();

    CompProcessor& proc;
    gabcomp::CompLookAndFeel lookAndFeel;

    gabcomp::TransferGraph transfer;
    gabcomp::GrHistory history;
    gabcomp::Meter inMeter, grMeter, outMeter;

    KnobSlot threshold, ratio, knee, attack, release, hpf, makeup, mix;
    std::array<Panel, 4> panels;

    SwitchButton onButton { gabcomp::colours::curve, true };
    SwitchButton autoButton { gabcomp::accent::release, false };
    std::unique_ptr<APVTS::ButtonAttachment> autoAttachment;

    juce::Rectangle<int> headerArea, hintArea;
    bool releaseDimmed = false;
    double lastTick = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompEditor)
};
