// GAB-2 EQ - parameter IDs, ranges and text formatting

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EqMath.h"
#include "ColourStage.h"
#include "ClassicEq.h"

namespace gab1
{

constexpr float maxBandGainDb = 18.0f;
constexpr float maxOutputGainDb = 24.0f;   // INPUT and OUTPUT: +/-24 dB
constexpr float minFreq = 20.0f, maxFreq = 20000.0f;

// "lc_freq", "b3_gain", "hc_slope", ...
inline juce::String paramId (int node, const juce::String& name)
{
    if (node == lowCutNode)  return "lc_" + name;
    if (node == highCutNode) return "hc_" + name;
    return "b" + juce::String (node) + "_" + name;
}

inline const juce::String outputGainId = "out_gain";
inline const juce::String impactId = "impact";
inline const juce::String bypassId = "bypass";
inline const juce::String modeId = "mode";
inline const juce::String intensityId = "intensity";
inline const juce::String inputGainId = "input";
inline const juce::String classicId = "classic";   // 73 / PT ticks: 0 none, 1 Neve 1073, 2 Pultec EQP-1A

inline juce::String nodeName (int node)
{
    if (node == lowCutNode)  return "Low Cut";
    if (node == highCutNode) return "High Cut";
    return "Band " + juce::String (node);
}

inline juce::String nodeShortName (int node)
{
    if (node == lowCutNode)  return "LC";
    if (node == highCutNode) return "HC";
    return juce::String (node);
}

inline juce::Colour nodeColour (int node)
{
    // Bands 1-5: the GAB-1 colours with 15% less saturation (HSL).
    // Low Cut: dark brown, 15% less saturated. High Cut: purple, 25% less saturated, 10% darker.
    // The graph's node dots use the same colours.
    static const juce::uint32 colours[numNodes] = {
        0xff855f42, // low cut
        0xfff47676, 0xfff2a95a, 0xfff0cc4a, 0xff72d282, 0xff5aaaea,
        0xff9c82e9  // high cut
    };
    return juce::Colour (colours[juce::jlimit (0, numNodes - 1, node)]);
}

inline juce::String formatFreq (float hz)
{
    if (hz < 100.0f)   return juce::String (hz, 1) + " Hz";
    if (hz < 1000.0f)  return juce::String (juce::roundToInt (hz)) + " Hz";
    if (hz < 10000.0f) return juce::String (hz / 1000.0f, 2) + " kHz";
    return juce::String (hz / 1000.0f, 1) + " kHz";
}

inline juce::String formatGain (float db)
{
    return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
}

// Logarithmic range: knob travel and automation feel even across the range
inline juce::NormalisableRange<float> logRange (float start, float end)
{
    return { start, end,
             [] (float s, float e, float n) { return s * std::pow (e / s, n); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
}

inline float parseFreq (const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    auto v = t.getFloatValue();
    if (t.containsChar ('k'))
        v *= 1000.0f;
    return v;
}

} // namespace gab1
