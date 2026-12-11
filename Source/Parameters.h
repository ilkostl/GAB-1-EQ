// GAB-1 COMP - parameter IDs, ranges and text formatting

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace gabcomp
{

inline const juce::String thresholdId = "threshold";
inline const juce::String ratioId     = "ratio";
inline const juce::String kneeId      = "knee";
inline const juce::String attackId    = "attack";
inline const juce::String releaseId   = "release";
inline const juce::String autoRelId   = "auto_release";
inline const juce::String scHpfId     = "sc_hpf";
inline const juce::String makeupId    = "makeup";
inline const juce::String mixId       = "mix";
inline const juce::String bypassId    = "bypass";
inline const juce::String scExtId     = "sc_ext";
inline const juce::String scListenId  = "sc_listen";

constexpr float minThresholdDb = -60.0f, maxThresholdDb = 0.0f;
constexpr float maxRatio = 10.0f;
constexpr float maxKneeDb = 12.0f;
constexpr float minHpf = 20.0f, maxHpf = 500.0f;  // 20 Hz = off
constexpr float maxMakeupDb = 24.0f;

inline bool hpfIsOff (float hz) { return hz <= minHpf + 0.5f; }

// Knob colours, from the GAB-1 EQ band colours
namespace accent
{
    const juce::Colour threshold { 0xffff6b6b };
    const juce::Colour ratio     { 0xffffa94d };
    const juce::Colour knee      { 0xffffd43b };
    const juce::Colour attack    { 0xff69db7c };
    const juce::Colour release   { 0xff4dabf7 };
    const juce::Colour sidechain { 0xffb197fc };
    const juce::Colour output    { 0xfff3f5f7 };
    const juce::Colour reduction { 0xffffa94d };   // gain reduction meter
}

inline juce::String formatDb (float db, int decimals = 1)
{
    if (std::abs (db) < 0.05f) db = 0.0f;
    return (db > 0.0f ? "+" : "") + juce::String (db, decimals) + " dB";
}

inline juce::String formatRatio (float r)
{
    return juce::String (r, r < 9.95f ? 1 : 0) + ":1";
}

inline juce::String formatMs (float ms)
{
    if (ms < 1.0f)    return juce::String (ms, 2) + " ms";
    if (ms < 10.0f)   return juce::String (ms, 1) + " ms";
    if (ms < 1000.0f) return juce::String (juce::roundToInt (ms)) + " ms";
    return juce::String (ms / 1000.0f, 2) + " s";
}

inline juce::String formatHpf (float hz)
{
    if (hpfIsOff (hz)) return "Off";
    return juce::String (juce::roundToInt (hz)) + " Hz";
}

inline float parseNumber (const juce::String& text)
{
    return text.retainCharacters ("0123456789.-+").getFloatValue();
}

// Logarithmic range: knob travel feels even across the range
inline juce::NormalisableRange<float> logRange (float start, float end)
{
    return { start, end,
             [] (float s, float e, float n) { return s * std::pow (e / s, n); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
}

} // namespace gabcomp
