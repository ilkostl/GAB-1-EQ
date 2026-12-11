// GAB-1 COMP - the compressor maths: gain curve with knee, timing, sidechain filter

#pragma once

#include <cmath>
#include <algorithm>
#include <juce_core/juce_core.h>

namespace gabcomp
{

constexpr double pi = 3.14159265358979323846;

//==============================================================================
// Static gain curve: how many dB of gain reduction a level (in dBFS) gets.
// Soft knee: a smooth quadratic blend that spreads the change from 1:1 to the
// full ratio over kneeDb, centred on the threshold. kneeDb = 0 is a hard knee.
inline double gainReductionDb (double levelDb, double thresholdDb, double ratio, double kneeDb) noexcept
{
    const double over = levelDb - thresholdDb;
    const double slope = 1.0 - 1.0 / std::max (1.0, ratio);

    if (kneeDb > 1.0e-6)
    {
        if (2.0 * over <= -kneeDb)
            return 0.0;

        if (2.0 * over < kneeDb)
        {
            const double t = over + 0.5 * kneeDb;
            return slope * t * t / (2.0 * kneeDb);
        }
    }
    else if (over <= 0.0)
    {
        return 0.0;
    }

    return slope * over;
}

// Output level (dB) for a steady input level (dB): what the curve display draws
inline double staticOutputDb (double levelDb, double thresholdDb, double ratio, double kneeDb) noexcept
{
    return levelDb - gainReductionDb (levelDb, thresholdDb, ratio, kneeDb);
}

// One-pole coefficient for a time constant (seconds)
inline double timeCoeff (double seconds, double sampleRate) noexcept
{
    return std::exp (-1.0 / (std::max (seconds, 1.0e-6) * sampleRate));
}

//==============================================================================
// Gain reduction envelope (dB): rises with the attack time, falls with the
// release time. Works on the reduction itself, so the gain moves smoothly.
struct Envelope
{
    double value = 0.0;

    inline double process (double target, double attackCoeff, double releaseCoeff) noexcept
    {
        const double c = target > value ? attackCoeff : releaseCoeff;
        value = target + c * (value - target);
        return value;
    }

    void reset() noexcept { value = 0.0; }
};

// Auto release, program dependent (the classic dual time-constant design):
//  - a fast envelope uses your attack and a quick 50 ms release, so short peaks
//    let go quickly and don't pump
//  - a slow envelope builds up only under longer compression (it needs about
//    300 ms to charge) and lets go over about a second, so sustained material
//    doesn't pump either
// The gain follows whichever of the two is holding more reduction.
struct AutoRelease
{
    static constexpr double fastRelease = 0.050;
    static constexpr double slowAttack  = 0.300;
    static constexpr double slowRelease = 1.000;

    Envelope fast, slow;

    inline double process (double target, double attackCoeff, double fastRelCoeff,
                           double slowAttCoeff, double slowRelCoeff) noexcept
    {
        const double f = fast.process (target, attackCoeff, fastRelCoeff);
        const double s = slow.process (target, slowAttCoeff, slowRelCoeff);
        return std::max (f, s);
    }

    void reset() noexcept { fast.reset(); slow.reset(); }
};

//==============================================================================
// Two-stage smoother for settings (same design as GAB-1 EQ): no sudden changes
// in level or direction, so moving a knob never clicks.
class Smoother
{
public:
    void prepare (double sampleRate, double timeConstantSeconds)
    {
        coeff = std::exp (-1.0 / (timeConstantSeconds * sampleRate));
    }

    void snapTo (double v)
    {
        target = y1 = y2 = v;
        settled = true;
    }

    void setTarget (double v)
    {
        if (v != target)
        {
            target = v;
            settled = false;
        }
    }

    bool isSmoothing() const noexcept { return ! settled; }
    double current() const noexcept { return y2; }

    double next() noexcept
    {
        if (settled)
            return y2;

        y1 = target + coeff * (y1 - target);
        y2 = y1 + coeff * (y2 - y1);

        if (std::abs (y1 - target) < 1e-9 && std::abs (y2 - target) < 1e-9)
        {
            y1 = y2 = target;
            settled = true;
        }
        return y2;
    }

private:
    double coeff = 0.0, target = 0.0, y1 = 0.0, y2 = 0.0;
    bool settled = true;
};

//==============================================================================
// Sidechain high-pass: 12 dB/oct trapezoidal state-variable filter (Cytomic/Simper),
// clean while its frequency moves. Only the detector hears it, never the audio.
struct HighPass
{
    double g = 0.0, k = std::sqrt (2.0);
    double a1 = 1.0, a2 = 0.0, a3 = 0.0;

    void set (double freq, double sampleRate) noexcept
    {
        g = std::tan (pi * std::min (freq, 0.45 * sampleRate) / sampleRate);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
};

struct HighPassState
{
    double ic1 = 0.0, ic2 = 0.0;

    inline double process (double v0, const HighPass& c) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v0 - c.k * v1 - v2;
    }

    void reset() noexcept { ic1 = ic2 = 0.0; }
};

// Same filter, low-pass output (sidechain low-pass)
struct LowPassState
{
    double ic1 = 0.0, ic2 = 0.0;

    inline double process (double v0, const HighPass& c) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }

    void reset() noexcept { ic1 = ic2 = 0.0; }
};

inline double gainToDb (double g) noexcept   { return 20.0 * std::log10 (std::max (g, 1.0e-10)); }
inline double dbToGain (double db) noexcept  { return std::pow (10.0, db / 20.0); }

} // namespace gabcomp
