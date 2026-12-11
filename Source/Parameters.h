// GAB-1 COMP - parameter IDs, ranges and text formatting

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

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
inline const juce::String scLpfId     = "sc_lpf";
inline const juce::String ratioInfId  = "ratio_inf";
inline const juce::String lookAheadId = "lookahead";

// LOOK-AHEAD choices (ms). 0 = None: no delay at all, safe for tracking and live playing.
constexpr std::array<int, 5> lookAheadMs { 0, 2, 5, 7, 10 };
constexpr int maxLookAheadMs = 10;
inline juce::String lookAheadName (int index)
{
    const int ms = lookAheadMs[(size_t) juce::jlimit (0, (int) lookAheadMs.size() - 1, index)];
    return ms == 0 ? juce::String ("None") : juce::String (ms) + " ms";
}

constexpr float minThresholdDb = -60.0f, maxThresholdDb = 0.0f;
constexpr float maxRatio = 20.0f;
constexpr double infiniteRatio = 1000.0;   // what the infinity button uses
constexpr float maxKneeDb = 12.0f;
constexpr float minHpf = 20.0f, maxHpf = 2000.0f;  // 20 Hz = off (mirror of the low-pass: 200 Hz to 20 kHz)
constexpr float minLpf = 200.0f, maxLpf = 20000.0f;  // 20 kHz = off
constexpr float minFilterGapOctaves = 1.0f;     // high-pass and low-pass never get closer than this
constexpr float maxAttackMs = 600.0f;
constexpr float maxMakeupDb = 48.0f;

inline bool hpfIsOff (float hz) { return hz <= minHpf + 0.5f; }
inline bool lpfIsOff (float hz) { return hz >= maxLpf - 500.0f; }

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
    if (ms < 999.5f)  return juce::String (juce::roundToInt (ms)) + " ms";
    return juce::String (ms / 1000.0f, 2) + " s";    // 1.00 s and up
}

// Attack: always in ms, all the way up to 600 ms
inline juce::String formatMsOnly (float ms)
{
    if (ms < 1.0f)  return juce::String (ms, 2) + " ms";
    if (ms < 10.0f) return juce::String (ms, 1) + " ms";
    return juce::String (juce::roundToInt (ms)) + " ms";
}

inline juce::String formatHpf (float hz)
{
    if (hpfIsOff (hz)) return "Off";
    if (hz >= 1000.0f) return juce::String (hz / 1000.0f, 2) + " kHz";
    return juce::String (juce::roundToInt (hz)) + " Hz";
}

inline juce::String formatLpf (float hz)
{
    if (lpfIsOff (hz)) return "Off";
    if (hz >= 1000.0f) return juce::String (hz / 1000.0f, 2) + " kHz";
    return juce::String (juce::roundToInt (hz)) + " Hz";
}

inline float parseNumber (const juce::String& text)
{
    return text.retainCharacters ("0123456789.-+").getFloatValue();
}

// Time typed by hand: "250", "250 ms" -> ms; "0.6 s", "1.2s" -> seconds
inline float parseMs (const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    const float v = parseNumber (t);
    return (t.endsWith ("s") && ! t.endsWith ("ms")) ? v * 1000.0f : v;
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
