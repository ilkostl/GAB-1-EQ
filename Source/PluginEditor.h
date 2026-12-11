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
    float textScale = 1.0f;

    SwitchButton (juce::Colour c, bool powerIcon) : colour (c), withIcon (powerIcon)
    {
        setClickingTogglesState (true);
    }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void setAccent (juce::Colour c) { if (c != colour) { colour = c; repaint(); } }

private:
    juce::Colour colour;
    bool withIcon;
};

// "Reset everything?" question that covers the window (same as GAB-2 EQ)
class ConfirmOverlay : public juce::Component
{
public:
    ConfirmOverlay();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override { cancel(); }

    // Shows the question; the same overlay is used for RESET and for deleting a preset
    void ask (const juce::String& title, const juce::String& body, const juce::String& confirmText,
              std::function<void()> action);

    std::function<void()> onConfirm;
    juce::TextButton resetButton { "Reset" }, cancelButton { "Cancel" };
    juce::String title { "Reset everything to defaults?" },
                 body { "All controls go back to how a new GAB-1 COMP starts. This can't be undone." };
    float textScale = 1.0f;

private:
    void cancel() { setVisible (false); }
    juce::Rectangle<int> panel;
};

//==============================================================================
// Drop-down style button: text on the left, a clean chevron on the right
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

class CompEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CompEditor (CompProcessor&);
    ~CompEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // For the test program: run the display updates without waiting for the timer
    void fillMetersForTest() { inMeter.showForTest (0.0f); outMeter.showForTest (0.0f); grMeter.showForTest (24.0f); }
    void showConfirmForTest() { confirm.setVisible (true); confirm.toFront (true); }
    void closeConfirmForTest() { confirm.setVisible (false); }
    void askDeleteForTest() { if (deleteButton.onClick) deleteButton.onClick(); }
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
    void updateHeader();
    void showPresetMenu();
    void showLookAheadMenu();
    void savePresetAs();
    void openPresetFile();

    CompProcessor& proc;
    std::unique_ptr<juce::FileChooser> chooser;
    gabcomp::CompLookAndFeel lookAndFeel;

    gabcomp::TransferGraph transfer;
    gabcomp::GrHistory history;
    gabcomp::Meter inMeter, grMeter, outMeter;

    KnobSlot threshold, ratio, knee, attack, release, hpf, lpf, makeup, mix;
    std::array<Panel, 4> panels;

    juce::TextButton resetButton { "RESET" };
    DropButton presetsButton { "Default" }, lookAheadButton { "None" };
    juce::TextButton saveButton { "Save" }, saveAsButton { "Save as..." }, deleteButton { "Delete" };
    juce::Rectangle<int> presetsTitle, lookTitle;
    ConfirmOverlay confirm;
    SwitchButton onButton { gabcomp::colours::curve, true };
    SwitchButton autoButton { gabcomp::accent::release, false };
    SwitchButton infButton { gabcomp::accent::ratio, false };
    SwitchButton extButton { gabcomp::accent::sidechain, false };
    SwitchButton listenButton { gabcomp::accent::sidechain, false };
    std::unique_ptr<APVTS::ButtonAttachment> autoAttachment, extAttachment, listenAttachment, infAttachment;

    juce::Rectangle<int> headerArea, hintArea, titleArea, bylineArea;
    float uiScale = 1.0f;
    int meterInset = 8;
    bool releaseDimmed = false, ratioDimmed = false, noSignal = false, pushing = false;
    double lastTick = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompEditor)
};
