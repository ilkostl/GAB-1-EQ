// GAB-2 EQ - the Analog / Tube colour stage. Plain C++ (no JUCE), so it can be tested on its own.
//
// The stage sits after the EQ and before the output level. It works as an *addition* to the
// signal, never a replacement:
//
//     out = in + colour(in)
//
// "colour" holds only what the circuit adds: harmonics (and, for Analog, a tiny tonal tilt).
// The straight signal path is never touched, so
//   - Intensity 0 adds exactly nothing (and the stage is skipped entirely),
//   - the music itself gets no filtering, no phase shift and no latency,
//   - the level of the music stays where it was (no "louder = better" trap).
//
// Saturation curve: a soft tanh curve with a small bias, normalised so its slope at zero is
// exactly 1. Bias = even harmonics (tube, class A), no bias = odd harmonics (transformer).
//
// Aliasing: harmonics of high notes would fold back below the Nyquist frequency as inharmonic
// "digital grit". So the curve runs at 4x the sample rate, between a pair of linear-phase
// low-pass filters. Only the added harmonics travel through this oversampler (the music does
// not), so the filter delay (about 0.4 ms) shifts nothing but the harmonics, and the plugin
// reports no latency. Processing is in 64-bit floating point.

#pragma once

#include "EqMath.h"
#include <array>

namespace gab1
{

enum ColourMode { modeDigital = 0, modeAnalog = 1, modeTube = 2 };
constexpr int numModes = 3;

// Intensity knob (0..100): 50 is the standard amount, 100 is double, 0 is nothing
constexpr double intensityDefault = 50.0;
inline double intensityToAmount (double intensity) { return intensity / intensityDefault; }

namespace colour
{

// s(u) = (tanh(u + b) - tanh(b)) / sech^2(b)      slope at 0 is exactly 1
// e(u) = s(u) - u                                 what the curve adds to a straight line
struct Curve
{
    explicit Curve (double biasIn = 0.0)
        : bias (biasIn), t (std::tanh (biasIn)), invS (std::cosh (biasIn) * std::cosh (biasIn)) {}

    double bias, t, invS;

    double s (double u) const noexcept { return (std::tanh (u + bias) - t) * invS; }
    double e (double u) const noexcept { return s (u) - u; }
};

// How one saturating circuit is voiced
struct Voicing
{
    double bias = 0.0;     // curve asymmetry: even harmonics
    double drive = 1.0;    // input drive at Intensity 50
    double lfBoost = 0.0;  // transformers saturate more in the bass: extra drive below lfFreq
    double lfFreq = 120.0;
};

//------------------------------------------------------------------------------
// 4x oversampling filter: Kaiser-windowed sinc, 80 taps, about 80 dB of rejection.
// Passband to about 18 kHz at 48 kHz, stopband from about 30 kHz.

constexpr int osRatio = 4;
constexpr int osTaps = 80;
constexpr int osPerPhase = osTaps / osRatio;

struct OsFilter
{
    std::array<double, osTaps> h {};

    void design()
    {
        auto besselI0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 50; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };

        constexpr double beta = 7.857;           // about 80 dB stopband
        const double cutoff = 0.5 / osRatio;     // the original Nyquist frequency, as a fraction of the high rate
        double total = 0.0;
        for (int i = 0; i < osTaps; ++i)
        {
            const double n = i - 0.5 * (osTaps - 1);
            const double sinc = std::abs (n) < 1e-12 ? 2.0 * cutoff
                                                     : std::sin (2.0 * pi * cutoff * n) / (pi * n);
            const double r = 2.0 * i / (osTaps - 1) - 1.0;
            const double window = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            h[(size_t) i] = sinc * window;
            total += h[(size_t) i];
        }
        for (auto& v : h) v /= total; // exactly 1.0 gain at DC
    }
};

// Delay of the whole oversampler (up + down), in samples at the normal rate
constexpr double osDelaySamples = (double) (osTaps - 1) / osRatio;

//------------------------------------------------------------------------------
// Per-channel state of one saturating circuit
struct Saturator
{
    std::array<double, osPerPhase> upHistory {};
    std::array<double, 2 * osTaps> downHistory {};
    int downPos = 0;
    double lp = 0.0, dc = 0.0;
    bool active = false;

    void reset() noexcept
    {
        upHistory.fill (0.0);
        downHistory.fill (0.0);
        downPos = 0;
        lp = dc = 0.0;
    }

    // Not needed right now: clear the memory so the next start is clean
    void deactivate() noexcept
    {
        if (active)
        {
            reset();
            active = false;
        }
    }

    // Returns the harmonic content the circuit adds for input x at the given amount (0..2)
    double process (double x, double amount, const Voicing& v, const Curve& curve, const OsFilter& f,
                    double lpGain, double dcGain) noexcept
    {
        active = true;

        double drivenInput = x;
        if (v.lfBoost > 0.0)
        {
            lp += lpGain * (x - lp);
            drivenInput = x + v.lfBoost * lp;
        }

        // 4x up: polyphase, so only the 16 taps that matter for each new sample are used
        for (int m = osPerPhase - 1; m > 0; --m)
            upHistory[(size_t) m] = upHistory[(size_t) m - 1];
        upHistory[0] = drivenInput;

        const double drive = v.drive * amount;
        const double invDrive = drive > 1e-9 ? 1.0 / drive : 0.0;

        for (int j = 0; j < osRatio; ++j)
        {
            double up = 0.0;
            for (int m = 0; m < osPerPhase; ++m)
                up += f.h[(size_t) (osRatio * m + j)] * upHistory[(size_t) m];
            up *= osRatio;

            const double added = curve.e (drive * up) * invDrive;

            downPos = downPos == 0 ? osTaps - 1 : downPos - 1;
            downHistory[(size_t) downPos] = downHistory[(size_t) (downPos + osTaps)] = added;
        }

        // ...and 1 of every 4 output samples of the low-pass filter back down
        double down = 0.0;
        for (int k = 0; k < osTaps; ++k)
            down += f.h[(size_t) k] * downHistory[(size_t) (downPos + k)];

        // The asymmetric curve also creates a tiny DC shift; remove it (like a coupling capacitor)
        dc += dcGain * (down - dc);
        return down - dc;
    }
};

} // namespace colour

//==============================================================================
// The voicings. Calibrated with Tests/ColourTest.cpp (1 kHz sine at -9 dBFS peak).

namespace voicing
{
    // Analog: transformer + class A transistor stage, in the spirit of the Neve 1073 channel:
    // mostly 3rd harmonic with a little 2nd, rising as the level or the bass rises.
    inline colour::Voicing analog() { return { 0.015, 0.62, 2.0, 120.0 }; }

    // Tube: 12AX7-style triode stage: mostly 2nd harmonic, soft.
    inline colour::Voicing tube() { return { 0.50, 0.26, 0.0, 120.0 }; }

    // Analog also carries a very small transformer-style tonal tilt: a touch of weight in the
    // bass and a touch of softness at the very top. At Intensity 50: +0.8 dB / -0.4 dB.
    constexpr double analogLowShelfHz = 90.0,  analogLowShelfDb = 0.8;
    constexpr double analogHighShelfHz = 16000.0, analogHighShelfDb = -0.5;
}

//==============================================================================
// Everything the colour stage needs for one channel, plus the shared (per sample-rate) constants

struct ColourChannel
{
    colour::Saturator analog, tube;
    Svf tiltLow, tiltHigh;

    void reset() noexcept
    {
        analog.reset(); tube.reset();
        tiltLow.reset(); tiltHigh.reset();
    }

    // Cheap, called every sample while the stage is off
    void idle() noexcept
    {
        analog.deactivate(); tube.deactivate();
        tiltLow.reset(); tiltHigh.reset();
    }
};

class ColourStage
{
public:
    void prepare (double sampleRate)
    {
        analogVoicing = voicing::analog();
        tubeVoicing = voicing::tube();
        analogCurve = colour::Curve (analogVoicing.bias);
        tubeCurve = colour::Curve (tubeVoicing.bias);
        filter.design();

        lpGain = 1.0 - std::exp (-2.0 * pi * analogVoicing.lfFreq / sampleRate);
        dcGain = 1.0 - std::exp (-2.0 * pi * 8.0 / sampleRate);

        tiltLowCoeffs  = lowShelfCoeffs (voicing::analogLowShelfHz, voicing::analogLowShelfDb, butterworthQ, sampleRate);
        tiltHighCoeffs = highShelfCoeffs (voicing::analogHighShelfHz, voicing::analogHighShelfDb, butterworthQ, sampleRate);
    }

    // analogAmount / tubeAmount: 0 = nothing, 1 = standard (Intensity 50), 2 = double (Intensity 100).
    // The caller skips the stage entirely while both are 0.
    double process (ColourChannel& ch, double x, double analogAmount, double tubeAmount) const noexcept
    {
        double y = x;

        if (analogAmount > 0.0)
        {
            y += ch.analog.process (x, analogAmount, analogVoicing, analogCurve, filter, lpGain, dcGain);
            const double tilted = ch.tiltHigh.process (ch.tiltLow.process (x, tiltLowCoeffs), tiltHighCoeffs);
            y += analogAmount * (tilted - x);
        }
        else
        {
            ch.analog.deactivate();
            ch.tiltLow.reset();
            ch.tiltHigh.reset();
        }

        if (tubeAmount > 0.0)
            y += ch.tube.process (x, tubeAmount, tubeVoicing, tubeCurve, filter, lpGain, dcGain);
        else
            ch.tube.deactivate();

        return y;
    }

    // Reference only (used by the aliasing test): the same curve at the normal sample rate,
    // with no oversampling, to show what the oversampling buys
    double processPlain (colour::Saturator& s, double x, double amount, bool isTube) const noexcept
    {
        const auto& v = isTube ? tubeVoicing : analogVoicing;
        const auto& curve = isTube ? tubeCurve : analogCurve;

        double driven = x;
        if (v.lfBoost > 0.0)
        {
            s.lp += lpGain * (x - s.lp);
            driven = x + v.lfBoost * s.lp;
        }
        const double drive = v.drive * amount;
        const double added = drive > 1e-9 ? curve.e (drive * driven) / drive : 0.0;
        s.dc += dcGain * (added - s.dc);
        return added - s.dc;
    }

private:
    colour::Voicing analogVoicing, tubeVoicing;
    colour::Curve analogCurve, tubeCurve;
    colour::OsFilter filter;
    double lpGain = 0.0, dcGain = 0.0;
    SvfCoeffs tiltLowCoeffs, tiltHighCoeffs;
};

} // namespace gab1
