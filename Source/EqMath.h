// GAB-2 EQ - Parametric EQ by Elteko Sound Design
// EqMath.h : the filters. Plain C++ (no JUCE), so it can be tested on its own.
//
// All filters run as "topology-preserving" trapezoidal state-variable filters
// (Cytomic / Andrew Simper). Unlike classic direct-form biquads, these stay
// clean when their settings change on every sample, which is what lets GAB-2 EQ
// glide frequency, gain and Q smoothly with no zipper noise, pops or clicks.
//
// The bell bands use a "matched" design (after Martin Vicanek, "Matched Second
// Order Digital Filters", 2016): poles placed exactly where the analog filter's
// are, and the response matched to the ideal analog bell at DC, at the band's
// centre and at the top of the audio range. This removes the "cramping" that
// squeezes high bells in most digital EQs, with no oversampling and no latency.
// The resulting coefficients are mapped into the same smooth SVF structure.
//
// Processing runs in 64-bit floating point.

#pragma once

#include <algorithm>
#include <cmath>
#include <complex>

namespace gab1
{

constexpr double pi = 3.14159265358979323846;

// Node layout: 0 = low cut, 1..5 = bell bands, 6 = high cut
constexpr int numBells = 5;
constexpr int numNodes = numBells + 2;
constexpr int lowCutNode = 0;
constexpr int highCutNode = numNodes - 1;

inline bool isCutNode (int node) { return node == lowCutNode || node == highCutNode; }

// Cut slopes: 6, 12, 18, 24 dB/oct
constexpr int numSlopes = 4;
inline int slopeDbPerOct (int index) { return 6 * (std::clamp (index, 0, numSlopes - 1) + 1); }

// Butterworth section Q values
constexpr double butterworthQ   = 0.70710678118654752; // 12 dB/oct
constexpr double butterworth3Q  = 1.0;                 // 18 dB/oct (plus a 1st-order stage)
constexpr double butterworth4Q1 = 0.54119610014619698; // 24 dB/oct, section 1
constexpr double butterworth4Q2 = 1.30656296487637652; // 24 dB/oct, section 2

inline double prewarp (double freq, double sampleRate)
{
    const double f = std::clamp (freq, 1.0, sampleRate * 0.4999);
    return std::tan (pi * f / sampleRate);
}

//==============================================================================
// 2nd-order trapezoidal state-variable filter

struct SvfCoeffs
{
    double g = 0.0, k = 1.0;             // cutoff (prewarped), damping
    double a1 = 1.0, a2 = 0.0, a3 = 0.0; // update coefficients
    double m0 = 1.0, m1 = 0.0, m2 = 0.0; // output mix (input, band, low)
};

inline SvfCoeffs makeSvf (double g, double k, double m0, double m1, double m2)
{
    SvfCoeffs c;
    c.g = g;
    c.k = k;
    c.a1 = 1.0 / (1.0 + g * (g + k));
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    c.m0 = m0;
    c.m1 = m1;
    c.m2 = m2;
    return c;
}

struct Svf
{
    double ic1 = 0.0, ic2 = 0.0;

    inline double process (double v0, const SvfCoeffs& c) noexcept
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
    }

    void reset() noexcept { ic1 = ic2 = 0.0; }
};

// Exact magnitude of an SVF section at a frequency, in dB.
// The trapezoidal SVF equals the bilinear transform of its analog prototype,
// so evaluating the prototype at the prewarped frequency is exact.
inline double svfMagnitudeDb (const SvfCoeffs& c, double freq, double sampleRate)
{
    const double w = prewarp (freq, sampleRate) / c.g;
    const std::complex<double> s (0.0, w);
    const std::complex<double> den = s * s + c.k * s + 1.0;
    const std::complex<double> num = c.m0 * den + c.m1 * s + c.m2;
    const double mag = std::abs (num) / std::max (std::abs (den), 1e-30);
    return 20.0 * std::log10 (std::max (mag, 1e-9));
}

inline SvfCoeffs lowPassCoeffs (double freq, double q, double sampleRate)
{
    return makeSvf (prewarp (freq, sampleRate), 1.0 / q, 0.0, 0.0, 1.0);
}

inline SvfCoeffs highPassCoeffs (double freq, double q, double sampleRate)
{
    const double k = 1.0 / q;
    return makeSvf (prewarp (freq, sampleRate), k, 1.0, -k, -1.0);
}

//==============================================================================
// 1st-order trapezoidal filter (6 dB/oct stage)

struct OnePoleCoeffs
{
    double g = 0.0, G = 0.0;
    bool highPass = false;
};

inline OnePoleCoeffs onePoleCoeffs (double freq, double sampleRate, bool highPass)
{
    OnePoleCoeffs c;
    c.g = prewarp (freq, sampleRate);
    c.G = c.g / (1.0 + c.g);
    c.highPass = highPass;
    return c;
}

struct OnePole
{
    double s = 0.0;

    inline double process (double x, const OnePoleCoeffs& c) noexcept
    {
        const double v = (x - s) * c.G;
        const double lp = v + s;
        s = lp + v;
        return c.highPass ? x - lp : lp;
    }

    void reset() noexcept { s = 0.0; }
};

inline double onePoleMagnitudeDb (const OnePoleCoeffs& c, double freq, double sampleRate)
{
    const double w = prewarp (freq, sampleRate) / c.g;
    const double mag = c.highPass ? w / std::sqrt (1.0 + w * w) : 1.0 / std::sqrt (1.0 + w * w);
    return 20.0 * std::log10 (std::max (mag, 1e-9));
}

//==============================================================================
// Bell (peaking) bands

// Ideal analog bell, the reference the digital bell is matched to:
// H(s) = (s^2 + s*A/Q + 1) / (s^2 + s/(A*Q) + 1)
inline double bellAnalogMagnitudeDb (double centreFreq, double gainDb, double q, double freq)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double u = freq / centreFreq;
    const double x = (1.0 - u * u) * (1.0 - u * u);
    const double num = x + (A * u / q) * (A * u / q);
    const double den = x + (u / (A * q)) * (u / (A * q));
    return 10.0 * std::log10 (num / den);
}

// Classic bilinear bell (what most digital EQs do). Kept for comparison tests.
inline SvfCoeffs bellCoeffsBilinear (double freq, double gainDb, double q, double sampleRate)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double k = 1.0 / (q * A);
    return makeSvf (prewarp (freq, sampleRate), k, 1.0, k * (A * A - 1.0), 0.0);
}

// Maps any stable biquad  (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2)
// onto the SVF structure. sumA = 1 + a1 + a2 (passed in, computed accurately).
inline SvfCoeffs svfFromBiquad (double b0, double b1, double b2, double a1, double a2, double sumA)
{
    const double diffA = 1.0 - a1 + a2;
    const double g = std::sqrt (sumA / diffA);
    const double a0 = 4.0 / diffA;
    const double k = 2.0 * (1.0 - a2) / (diffA * g);

    const double n2 = (b0 - b1 + b2) * a0 * 0.25;   // s^2 coefficient
    const double n1 = (b0 - b2) * a0 / (2.0 * g);   // s coefficient
    const double n0 = (b0 + b1 + b2) / sumA;        // constant (DC gain)

    return makeSvf (g, k, n2, n1 - n2 * k, n0 - n2);
}

// Matched ("decramped") bell: follows the analog bell up to the top of the range.
inline SvfCoeffs bellCoeffs (double freq, double gainDb, double q, double sampleRate)
{
    const double f  = std::clamp (freq, 1.0, sampleRate * 0.49);
    const double w0 = 2.0 * pi * f / sampleRate;
    const double A  = std::pow (10.0, gainDb / 40.0);
    const double R  = A * A * A * A;                  // |H|^2 at the centre
    const double zeta = 1.0 / (2.0 * q * A);

    // Poles exactly where the analog filter has them (impulse invariance)
    const double e = std::exp (-zeta * w0);
    double a1, sumA;
    if (zeta <= 1.0)
    {
        const double wd = w0 * std::sqrt (1.0 - zeta * zeta);
        const double sinHalf = std::sin (0.5 * wd);
        a1 = -2.0 * e * std::cos (wd);
        sumA = (1.0 - e) * (1.0 - e) + 4.0 * e * sinHalf * sinHalf; // = 1 + a1 + a2, without cancellation
    }
    else
    {
        const double wd = w0 * std::sqrt (zeta * zeta - 1.0);
        const double ch = std::cosh (wd);
        a1 = -2.0 * e * ch;
        sumA = 1.0 + a1 + e * e;
    }
    const double a2 = e * e;
    const double diffA = 1.0 - a1 + a2;

    // Target |H|^2 of the analog bell at the top of the range (Nyquist)
    const double uN = pi / w0;
    const double xN = (1.0 - uN * uN) * (1.0 - uN * uN);
    const double HN2 = (xN + (A * uN / q) * (A * uN / q)) / (xN + (uN / (A * q)) * (uN / (A * q)));

    // Solve the numerator so |H|^2 matches at DC (1), centre (R) and Nyquist (HN2)
    const double phi1 = std::sin (0.5 * w0) * std::sin (0.5 * w0);
    const double phi0 = 1.0 - phi1;
    const double A0 = sumA * sumA, A1 = diffA * diffA, A2 = -4.0 * a2;

    // (B0 = A0 and B1 = A1 * HN2 are the DC and Nyquist terms; their square roots are used below)
    const double B2 = (R - 1.0) * A0 / (4.0 * phi1) + (R - HN2) * A1 / (4.0 * phi0) + R * A2;

    const double sB0 = sumA;            // sqrt (B0)
    const double sB1 = diffA * std::sqrt (HN2);
    const double W = 0.5 * (sB0 + sB1);
    const double b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
    const double b1 = 0.5 * (sB0 - sB1);
    const double b2 = -B2 / (4.0 * b0);

    return svfFromBiquad (b0, b1, b2, a1, a2, sumA);
}

//==============================================================================
// Shelves (band 1 = low shelf, band 5 = high shelf). The frequency is the shelf's
// midpoint (half the gain); Q 0.71 gives a smooth shelf, higher adds a small
// bump/dip at the corner, like classic console shelves.

inline SvfCoeffs lowShelfCoeffs (double freq, double gainDb, double q, double sampleRate)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double k = 1.0 / q;
    return makeSvf (prewarp (freq, sampleRate) / std::sqrt (A), k, 1.0, k * (A - 1.0), A * A - 1.0);
}

inline SvfCoeffs highShelfCoeffs (double freq, double gainDb, double q, double sampleRate)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double k = 1.0 / q;
    return makeSvf (prewarp (freq, sampleRate) * std::sqrt (A), k, A * A, k * (1.0 - A) * A, 1.0 - A * A);
}

constexpr int lowShelfNode = 1;
constexpr int highShelfNode = numBells;
inline bool canBeShelf (int node) { return node == lowShelfNode || node == highShelfNode; }

inline SvfCoeffs shelfCoeffs (int node, double freq, double gainDb, double q, double sampleRate)
{
    return node == lowShelfNode ? lowShelfCoeffs (freq, gainDb, q, sampleRate)
                                : highShelfCoeffs (freq, gainDb, q, sampleRate);
}

//==============================================================================
// Low cut / high cut: all four slopes are computed so switching can crossfade

struct CutCoeffs
{
    OnePoleCoeffs p6, p18;
    SvfCoeffs s12, s18, s24a, s24b;
};

inline CutCoeffs cutCoeffs (bool isLowCut, double freq, double q, double sampleRate)
{
    auto make = [&] (double sectionQ) { return isLowCut ? highPassCoeffs (freq, sectionQ, sampleRate)
                                                        : lowPassCoeffs  (freq, sectionQ, sampleRate); };
    // The resonant (highest-Q) section follows the user's Q; Q 0.707 = flat Butterworth
    const double qScale = q / butterworthQ;

    CutCoeffs c;
    c.p6   = onePoleCoeffs (freq, sampleRate, isLowCut);
    c.p18  = c.p6;
    c.s12  = make (q);
    c.s18  = make (butterworth3Q * qScale);
    c.s24a = make (butterworth4Q1);
    c.s24b = make (butterworth4Q2 * qScale);
    return c;
}

struct CutState
{
    OnePole p6, p18;
    Svf s12, s18, s24a, s24b;

    void reset() noexcept
    {
        p6.reset(); p18.reset();
        s12.reset(); s18.reset(); s24a.reset(); s24b.reset();
    }

    // Runs all four slopes and mixes them with the given weights
    inline double process (double x, const CutCoeffs& c, const double* weights) noexcept
    {
        const double y6  = p6.process (x, c.p6);
        const double y12 = s12.process (x, c.s12);
        const double y18 = s18.process (p18.process (x, c.p18), c.s18);
        const double y24 = s24b.process (s24a.process (x, c.s24a), c.s24b);
        return weights[0] * y6 + weights[1] * y12 + weights[2] * y18 + weights[3] * y24;
    }
};

inline double cutMagnitudeDb (const CutCoeffs& c, int slopeIndex, double freq, double sampleRate)
{
    switch (std::clamp (slopeIndex, 0, numSlopes - 1))
    {
        case 0:  return onePoleMagnitudeDb (c.p6, freq, sampleRate);
        case 1:  return svfMagnitudeDb (c.s12, freq, sampleRate);
        case 2:  return onePoleMagnitudeDb (c.p18, freq, sampleRate) + svfMagnitudeDb (c.s18, freq, sampleRate);
        default: return svfMagnitudeDb (c.s24a, freq, sampleRate) + svfMagnitudeDb (c.s24b, freq, sampleRate);
    }
}

//==============================================================================
// Two-pole (critically damped) parameter smoother.
// Both the value and its rate of change stay continuous, even when the target
// moves again mid-glide (knob turning, host automation). Linear ramps leave
// faint ticks where each ramp starts and stops; this does not.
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
        if (std::abs (v - target) > 0.0)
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
// Settings of one node as the user sees them

struct NodeSettings
{
    bool enabled = true;
    double freq = 1000.0;
    double gainDb = 0.0;   // bells only (already scaled by IMPACT where relevant)
    double q = 1.0;
    int slopeIndex = 1;    // cuts only: 0..3 = 6/12/18/24 dB/oct
    bool shelf = false;    // bands 1 and 5 only: shelf instead of bell
};

// Response of a whole node in dB (what the curve display draws).
inline double nodeMagnitudeDb (int node, const NodeSettings& s, double freq, double sampleRate)
{
    if (! s.enabled)
        return 0.0;

    if (canBeShelf (node) && s.shelf)
        return svfMagnitudeDb (shelfCoeffs (node, s.freq, s.gainDb, s.q, sampleRate), freq, sampleRate);

    if (! isCutNode (node))
        return svfMagnitudeDb (bellCoeffs (s.freq, s.gainDb, s.q, sampleRate), freq, sampleRate);

    return cutMagnitudeDb (cutCoeffs (node == lowCutNode, s.freq, s.q, sampleRate), s.slopeIndex, freq, sampleRate);
}

} // namespace gab1
