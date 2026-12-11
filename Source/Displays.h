// GAB-1 COMP - displays: transfer curve, gain reduction history, meters

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "LookAndFeel.h"

namespace gabcomp
{

// Gain reduction scale: square-root, so the first few dB (where most of the
// work happens) get plenty of room. 0 dB at the top, 24 dB at the bottom.
constexpr float grScaleMaxDb = 24.0f;
inline float grToProportion (float db)
{
    return std::sqrt (juce::jlimit (0.0f, grScaleMaxDb, db) / grScaleMaxDb);
}

// Level meters: -60 dBFS at the bottom, 0 dBFS at the top
constexpr float levelFloorDb = -60.0f;
inline float levelToProportion (float db)
{
    return juce::jlimit (0.0f, 1.0f, (db - levelFloorDb) / -levelFloorDb);
}

//==============================================================================
// Input level -> output level, with the knee. The dot shows where the signal
// is right now and how much it's being turned down.
class TransferGraph : public juce::Component
{
public:
    explicit TransferGraph (CompProcessor& p) : proc (p) {}

    void paint (juce::Graphics&) override;

    // Called by the editor's timer
    void setLive (float detectorDb, float grDb, bool active);

private:
    CompProcessor& proc;
    float liveLevel = -100.0f, liveGr = 0.0f;
    bool live = false;
};

//==============================================================================
// Scrolling picture of the last few seconds of gain reduction
class GrHistory : public juce::Component
{
public:
    GrHistory();

    void paint (juce::Graphics&) override;
    void push (float grDb, float inputDb);

    static constexpr int numPoints = 300;   // 5 seconds at 60 frames per second

private:
    std::vector<float> gr, input;
    int writePos = 0;
};

//==============================================================================
// Vertical meter. Level meters fill from the bottom; the gain reduction meter
// fills from the top down, like a VU needle falling.
class Meter : public juce::Component
{
public:
    enum class Kind { level, reduction };

    Meter (Kind k, juce::String captionText, juce::Colour colour);

    void paint (juce::Graphics&) override;

    // Raw value from the audio thread for this frame; smoothing happens here
    void update (float rawDb, double frameSeconds);
    float getDisplayed() const { return displayed; }
    void showForTest (float v) { displayed = peakHold = readout = v; repaint(); }

private:
    Kind kind;
    juce::String caption;
    juce::Colour colour;

    float displayed = 0.0f;       // smoothed bar
    float peakHold = 0.0f;        // the thin peak-hold line
    double peakAge = 0.0;
    float readout = 0.0f;         // the number (updated a few times a second)
    double readoutAge = 0.0;
    float readoutPeak = 0.0f;
};

} // namespace gabcomp
