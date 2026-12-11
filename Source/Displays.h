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

// Level meters (same scale as GAB-2 EQ): -48 dBFS at the bottom, +6 dBFS at the top, so overs show
constexpr float levelFloorDb = -48.0f, levelCeilDb = 6.0f;
inline float levelToProportion (float db)
{
    return juce::jlimit (0.0f, 1.0f, (db - levelFloorDb) / (levelCeilDb - levelFloorDb));
}

// The transfer curve keeps its own -60..0 dB range
constexpr float transferFloorDb = -60.0f;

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
    void update (float rawDb, double frameSeconds);                      // gain reduction
    void update (float rawLeftDb, float rawRightDb, double frameSeconds); // level: two pillars
    float getDisplayed() const { return displayed[0]; }
    void showForTest (float v) { displayed[0] = displayed[1] = peakHold[0] = peakHold[1] = readout = v; repaint(); }

private:
    Kind kind;
    juce::String caption;
    juce::Colour colour;

    void step (int ch, float rawDb, double dt);
    void finishFrame (double dt);

    float displayed[2] {};        // smoothed bars
    float peakHold[2] {};         // the thin peak-hold lines
    double peakAge[2] {};
    float readout = 0.0f;         // the number (updated a few times a second)
    double readoutAge = 0.0;
    float readoutPeak = 0.0f;
};

} // namespace gabcomp
