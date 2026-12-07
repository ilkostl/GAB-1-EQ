// GAB-2 EQ - the Analog / Tube colour stage. Plain C++ (no JUCE), so it can be tested on its own.
//
// Signal flow (after the EQ, before the output level), per channel:
//
//     x ──► delay (L samples) ─────────────────────────────┬──► + ──► level match ──► top softening ──► out
//     │                                                     │    ▲
//     └──► 4x up ──► circuit model (adds only what the ─► 4x down ──► DC block ─┘
//                    circuit adds: harmonics + compression)
//
// The music itself only goes through a plain delay of L whole samples, so it is never filtered.
// Everything the circuit adds is computed 4x oversampled (no aliasing) and arrives exactly
// L samples late as well, so the two line up sample for sample. (The previous version added
// the harmonics about 19 samples late *without* delaying the music: on loud bass the
// compression part then fought the music instead of following it, which caused the crackle,
// the "snoring" and the collapsing +12 dB low boost.)
//
// L = (taps - 1) / 4 = 24 samples at every sample rate. The plugin reports it to the host,
// and Digital is delayed by the same 24 samples, so latency never changes with the mode.
//
// Analog: modelled on a Neve 1073-style channel (transformer-coupled, class A):
//   - class A gain stage: smooth, slightly asymmetric soft curve -> 2nd and 3rd harmonics,
//     rising with level. Its slope never drops below 0.75, so even huge peaks never "gate"
//     the rest of the music (that gating is what makes cheap saturation crackle on bass).
//   - transformer core: the magnetic flux is the integral of the voltage, so the core
//     saturates from the bass. Modelled as a one-pole "flux" filter feeding a smooth, bounded
//     curve: odd (mostly 3rd) harmonics that rise below ~100 Hz and with level, and at most
//     2.5 dB of bass compression, however hard it is hit. Its distortion is smoothed (no grit).
//   - gentle softening of the very top (a small high shelf), DC blocking.
// Tube: 12AX7-style triode: biased soft curve -> mostly 2nd harmonic.
//
// Intensity works as input drive: everything above is driven by D = drive x amount, and the
// output is divided by D again. Small signals therefore come out exactly as they went in;
// loud ones saturate. A level match (calculated per drive setting) keeps the loudness where
// it was, so a mode never sounds "better" just by being louder.
//
// Processing is in 64-bit floating point. Left and right use identical code and settings.

#pragma once

#include "EqMath.h"
#include <array>

namespace gab1
{

enum ColourMode { modeDigital = 0, modeAnalog = 1, modeTube = 2 };
constexpr int numModes = 3;

// Intensity knob, 0..100, default 50
constexpr double intensityDefault = 50.0;

// Analog: Intensity is input drive, in proportion: 0 = clean, 50 = standard (1), 100 = double (2)
inline double analogAmountFromIntensity (double k) { return k / 50.0; }

// Tube: knob k (0..100) -> drive on the original 0..100 Intensity scale:
// drive = 1.6 k - 0.004 k^2, so 0 -> 0, 50 -> 70, 100 -> 120. Returned as an amount (drive / 50).
inline double tubeDriveFromIntensity (double k) { return 1.6 * k - 0.004 * k * k; }
inline double tubeAmountFromIntensity (double k) { return tubeDriveFromIntensity (k) / 50.0; }

namespace colour
{

//------------------------------------------------------------------------------
// 4x oversampling filter: Kaiser-windowed sinc, 97 taps (stored padded to 100), ~85 dB rejection.
// Passband to about 0.35 x the sample rate (16.7 kHz at 48 kHz). Only the colour goes through it.

constexpr int osRatio = 4;
constexpr int osTaps = 97;                         // odd: symmetric around tap 48
constexpr int osTapsPadded = 100;                  // multiple of osRatio (taps 97..99 are zero)
constexpr int osPerPhase = osTapsPadded / osRatio; // 25

// Total delay of up + down, in samples at the normal rate. A whole number on purpose.
constexpr int latencySamples = (osTaps - 1) / osRatio; // 24
static_assert ((osTaps - 1) % osRatio == 0, "oversampler delay must be a whole number of samples");

struct OsFilter
{
    std::array<double, osTapsPadded> h {};

    void design()
    {
        auto besselI0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 60; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };

        constexpr double beta = 8.6;              // about 85 dB stopband
        // Cut-off a little below the original Nyquist, so that everything the circuit creates
        // above about 1.15x the original Nyquist is removed before it could fold back
        const double cutoff = 0.46 / osRatio;
        double total = 0.0;
        h.fill (0.0);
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

// Per-channel oversampler memory. process() takes one normal-rate sample, runs `circuit`
// on the 4 high-rate samples and returns one normal-rate sample, delayed by exactly latencySamples.
struct Oversampler
{
    std::array<double, osPerPhase> upHistory {};
    std::array<double, 2 * osTapsPadded> downHistory {};
    int downPos = 0;

    void reset() noexcept
    {
        upHistory.fill (0.0);
        downHistory.fill (0.0);
        downPos = 0;
    }

    // While the circuit is idle: only keep the input history up to date (cheap), so that it
    // starts from the real signal - not from silence - when it fades in again.
    void feed (double x) noexcept
    {
        for (int m = osPerPhase - 1; m > 0; --m)
            upHistory[(size_t) m] = upHistory[(size_t) m - 1];
        upHistory[0] = x;
    }

    void clearOutputHistory() noexcept { downHistory.fill (0.0); downPos = 0; }

    template <typename Circuit>
    double process (double x, const OsFilter& f, Circuit&& circuit) noexcept
    {
        for (int m = osPerPhase - 1; m > 0; --m)
            upHistory[(size_t) m] = upHistory[(size_t) m - 1];
        upHistory[0] = x;

        double out = 0.0;
        for (int j = 0; j < osRatio; ++j)
        {
            // 4x up, polyphase: only the 25 taps that matter for this phase
            double up = 0.0;
            for (int m = 0; m < osPerPhase; ++m)
                up += f.h[(size_t) (osRatio * m + j)] * upHistory[(size_t) m];
            up *= osRatio;

            const double y = circuit (up);

            downPos = downPos == 0 ? osTapsPadded - 1 : downPos - 1;
            downHistory[(size_t) downPos] = downHistory[(size_t) (downPos + osTapsPadded)] = y;

            // Down: one output per 4 high-rate samples, taken at phase 0 so the total
            // delay is exactly (taps - 1) / 4 normal-rate samples
            if (j == 0)
                for (int k = 0; k < osTapsPadded; ++k)
                    out += f.h[(size_t) k] * downHistory[(size_t) (downPos + k)];
        }
        return out;
    }
};

//------------------------------------------------------------------------------
// Circuit curves. All have slope exactly 1 at zero, so small signals pass unchanged.

// Soft, optionally asymmetric curve with a floor on its slope:
// s(v) = r v + (1 - r) (tanh(v + b) - tanh(b)) / sech^2(b)
// b > 0: even harmonics (single-ended stage). r: the slope never falls below r.
struct SoftCurve
{
    SoftCurve (double biasIn = 0.0, double floorIn = 0.0)
        : bias (biasIn), floor (floorIn), t (std::tanh (biasIn)) {}

    double bias, floor, t;

    // s(v) - v: what the curve adds to a straight line.
    // Uses the exact identity (tanh(v + b) - tanh(b)) / sech^2(b) = tanh(v) / (1 + tanh(v) tanh(b)),
    // which has no subtraction of nearly equal numbers, so it stays precise for tiny v
    // (important while Intensity glides to or from 0).
    double added (double v) const noexcept
    {
        const double tv = std::tanh (v);
        return (1.0 - floor) * (tv / (1.0 + tv * t) - v);
    }
    double s (double v) const noexcept { return v + added (v); }
};

// Transformer core: f(phi) = -c (phi - k tanh(phi / k)).
// Small flux: a pure 3rd-order term, c phi^3 / (3 k^2). Large flux: the deviation grows no
// faster than the flux itself, so the core can never take away more than a fraction c of the
// bass, however hard it is hit (the "+12 dB low boost on a mastered song" case).
struct CoreCurve
{
    double c = 0.0, knee = 1.0;
    double added (double phi) const noexcept { return -c * (phi - knee * std::tanh (phi / knee)); }
};

// The tube curve keeps its small-signal colour exactly as in earlier versions (same 2nd harmonic
// for the same drive), but gets a floor on its slope for very loud peaks, so high drive (up to
// 120) stays musical on loud bass instead of choking the rest of the mix:
// s(v) = r v + (1 - r)^2 T(v / (1 - r)), T = the biased tanh curve.
struct TubeShape
{
    TubeShape (double bias = 0.0, double floorIn = 0.0) : curve (bias, floorIn), floor (floorIn) {}
    SoftCurve curve;
    double floor;
    double added (double v) const noexcept { return (1.0 - floor) * curve.added (v / (1.0 - floor)); }
};

//------------------------------------------------------------------------------
// How each circuit is voiced. Calibrated with Tests/ColourTest.cpp.

struct AnalogVoicing
{
    double drive = 1.25;          // input drive at Intensity 50 (amount 1)
    double classABias = 0.05;     // class A asymmetry -> 2nd harmonic about as strong as the 3rd
    double classAFloor = 0.75;    // class A slope never below this: no choking on huge peaks
    double coreFreq = 90.0;       // flux filter corner (Hz): the core works hardest below this
    double coreLoss = 0.25;       // the core never takes more than this fraction of the bass (-2.5 dB)
    double coreKnee = 0.40;       // flux where the core starts to saturate (in driven units)
    double coreSmoothHz = 2500.0; // the core's distortion is smoothed by the winding (no grit)
    double topShelfHz = 16000.0, topShelfDbAt100 = -0.8; // softening of the very top (at Intensity 100)
};

struct TubeVoicing
{
    double drive = 0.26;          // input drive per amount (old Intensity 50 = amount 1)
    double bias = 0.50;           // triode asymmetry: mostly 2nd harmonic
    double floor = 0.35;          // slope floor for very loud peaks (small signals unchanged)
};

constexpr double dcBlockHz = 5.0;
constexpr double levelMatchRefPeak = 0.25;  // level match is exact for a -12 dBFS peak sine
constexpr int levelTableSize = 257;
constexpr double maxAnalogAmount = 2.0, maxTubeAmount = 2.4;

// 1 / (fundamental gain) of a memoryless curve driven at D, for a sine of the reference peak
template <typename Curve>
inline double levelMatchFor (const Curve& curve, double D)
{
    if (D < 1e-9) return 1.0;
    constexpr int n = 256;
    double sum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double sn = std::sin (2.0 * pi * (i + 0.5) / n);
        const double v = D * levelMatchRefPeak * sn;
        sum += (v + curve.added (v)) / D * sn;
    }
    const double fundamental = 2.0 * sum / n;
    return levelMatchRefPeak / fundamental;
}

struct LevelTable
{
    std::array<double, levelTableSize> v {};
    double maxAmount = 1.0;

    template <typename Curve>
    void build (const Curve& curve, double drivePerAmount, double maxAmountIn)
    {
        maxAmount = maxAmountIn;
        for (int i = 0; i < levelTableSize; ++i)
            v[(size_t) i] = levelMatchFor (curve, drivePerAmount * maxAmount * i / (levelTableSize - 1));
    }

    double at (double amount) const noexcept
    {
        const double pos = std::clamp (amount / maxAmount, 0.0, 1.0) * (levelTableSize - 1);
        const int i = std::min ((int) pos, levelTableSize - 2);
        const double frac = pos - i;
        return v[(size_t) i] + frac * (v[(size_t) i + 1] - v[(size_t) i]);
    }
};

struct DcBlocker
{
    double x1 = 0.0, y1 = 0.0;
    double process (double x, double r) noexcept { const double y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
    void reset() noexcept { x1 = y1 = 0.0; }

    // Lets a leftover tail die away smoothly after its circuit went idle (cutting it off would
    // be a tiny step). Returns 0 exactly once it has died away.
    double tail (double r) noexcept
    {
        if (x1 == 0.0 && y1 == 0.0) return 0.0;
        const double y = process (0.0, r);
        if (std::abs (y) < 1e-15) { reset(); return 0.0; }
        return y;
    }
};

// Fixed delay of latencySamples (the dry path)
template <typename T>
struct Delay
{
    static constexpr int size = 32;  // power of two > latencySamples
    static_assert (size > latencySamples, "delay too short");
    std::array<T, size> buf {};
    int pos = 0;

    T push (T x) noexcept
    {
        buf[(size_t) pos] = x;
        const T out = buf[(size_t) ((pos - latencySamples) & (size - 1))];
        pos = (pos + 1) & (size - 1);
        return out;
    }

    void reset (T value = T {}) noexcept { buf.fill (value); pos = 0; }
};

} // namespace colour

//==============================================================================
// Everything the colour stage keeps for one channel

struct ColourChannel
{
    struct Amounts { double analog = 0.0, tube = 0.0; };

    colour::Delay<double> dry;
    colour::Delay<Amounts> amounts;        // settings travel with the audio they belong to
    colour::Oversampler analogOs, tubeOs;
    colour::DcBlocker analogDc, tubeDc;
    double flux = 0.0, coreOut = 0.0;
    Svf topShelf;
    bool analogActive = false, tubeActive = false;

    void reset() noexcept
    {
        dry.reset();
        amounts.reset();
        resetAnalog();
        resetTube();
    }

    void resetAnalog() noexcept { analogOs.reset(); analogDc.reset(); flux = coreOut = 0.0; topShelf.reset(); analogActive = false; }
    void resetTube() noexcept   { tubeOs.reset(); tubeDc.reset(); tubeActive = false; }

    // A circuit has faded out completely (its amount glided to 0): clear what it held, but keep
    // the input history (fed while idle) and let the DC blocker's tail die away by itself
    void idleAnalog() noexcept { analogOs.clearOutputHistory(); flux = coreOut = 0.0; topShelf.reset(); analogActive = false; }
    void idleTube() noexcept   { tubeOs.clearOutputHistory(); tubeActive = false; }
};

class ColourStage
{
public:
    static constexpr int latencySamples = colour::latencySamples;

    void prepare (double sampleRate)
    {
        prepare (sampleRate, colour::AnalogVoicing {}, colour::TubeVoicing {});
    }

    void prepare (double sampleRate, const colour::AnalogVoicing& a, const colour::TubeVoicing& t)
    {
        analogV = a;
        tubeV = t;
        filter.design();

        classA = colour::SoftCurve (a.classABias, a.classAFloor);
        core = { a.coreLoss, a.coreKnee };
        tubeCurve = colour::TubeShape (t.bias, t.floor);

        const double highRate = sampleRate * colour::osRatio;
        fluxGain = 1.0 - std::exp (-2.0 * pi * a.coreFreq / highRate);
        coreSmoothGain = 1.0 - std::exp (-2.0 * pi * a.coreSmoothHz / highRate);
        dcR = std::exp (-2.0 * pi * colour::dcBlockHz / sampleRate);

        // Level match: class A dominates the level above the deep bass; the core is bounded
        analogLevel.build (classA, a.drive, colour::maxAnalogAmount);
        tubeLevel.build (tubeCurve, t.drive, colour::maxTubeAmount);

        topShelfCoeffs = highShelfCoeffs (a.topShelfHz, a.topShelfDbAt100, butterworthQ, sampleRate);
    }

    // x: one sample of EQ'd audio. analogAmount: 0..2 (Intensity / 50). tubeAmount: 0..2.4.
    // Returns the coloured audio, delayed by exactly latencySamples. With both amounts at 0
    // (Digital) it is the input, delayed, bit for bit.
    double process (ColourChannel& ch, double x, double analogAmount, double tubeAmount) const noexcept
    {
        const double dry = ch.dry.push (x);
        const auto late = ch.amounts.push ({ analogAmount, tubeAmount }); // amounts that belong to `dry`

        double y = dry;
        double level = 1.0;

        // --- Analog
        if (analogAmount > 0.0 || late.analog > 0.0)
        {
            ch.analogActive = true;
            const double D = analogV.drive * analogAmount;
            const double invD = D > 1e-9 ? 1.0 / D : 0.0;

            const double added = ch.analogOs.process (x, filter, [&] (double u)
            {
                if (invD == 0.0) return 0.0;
                const double v = D * u;
                const double a = v + classA.added (v);           // class A stage
                ch.flux += fluxGain * (a - ch.flux);             // flux in the transformer core
                ch.coreOut += coreSmoothGain * (core.added (ch.flux) - ch.coreOut);
                const double t = a + ch.coreOut;                 // core saturation
                return (t - v) * invD;                           // only what the circuit adds
            });

            y += ch.analogDc.process (added, dcR);
            level *= analogLevel.at (late.analog);
        }
        else
        {
            if (ch.analogActive)
                ch.idleAnalog();
            ch.analogOs.feed (x);
            y += ch.analogDc.tail (dcR);
        }

        // --- Tube
        if (tubeAmount > 0.0 || late.tube > 0.0)
        {
            ch.tubeActive = true;
            const double D = tubeV.drive * tubeAmount;
            const double invD = D > 1e-9 ? 1.0 / D : 0.0;

            const double added = ch.tubeOs.process (x, filter, [&] (double u)
            {
                return invD == 0.0 ? 0.0 : tubeCurve.added (D * u) * invD;
            });

            y += ch.tubeDc.process (added, dcR);
            level *= tubeLevel.at (late.tube);
        }
        else
        {
            if (ch.tubeActive)
                ch.idleTube();
            ch.tubeOs.feed (x);
            y += ch.tubeDc.tail (dcR);
        }

        y *= level;

        // --- Analog: gentle softening of the very top, in proportion to Intensity
        if (late.analog > 0.0)
        {
            const double shelved = ch.topShelf.process (y, topShelfCoeffs);
            y += 0.5 * late.analog * (shelved - y);
        }

        return y;
    }

    // Reference only (aliasing test): the same Analog / Tube circuits at the normal sample rate,
    // without oversampling. Returns what the circuit adds.
    double processPlain (ColourChannel& ch, double x, double amount, bool isTube) const noexcept
    {
        if (isTube)
        {
            const double D = tubeV.drive * amount;
            return D > 1e-9 ? tubeCurve.added (D * x) / D : 0.0;
        }
        const double D = analogV.drive * amount;
        if (D <= 1e-9) return 0.0;
        const double v = D * x;
        const double a = v + classA.added (v);
        ch.flux += std::min (1.0, fluxGain * colour::osRatio) * (a - ch.flux);
        ch.coreOut += std::min (1.0, coreSmoothGain * colour::osRatio) * (core.added (ch.flux) - ch.coreOut);
        return (a + ch.coreOut - v) / D;
    }

    double analogLevelMatch (double amount) const noexcept { return analogLevel.at (amount); }
    double tubeLevelMatch (double amount) const noexcept   { return tubeLevel.at (amount); }

private:
    colour::AnalogVoicing analogV;
    colour::TubeVoicing tubeV;
    colour::SoftCurve classA;
    colour::TubeShape tubeCurve;
    colour::CoreCurve core;
    colour::OsFilter filter;
    colour::LevelTable analogLevel, tubeLevel;
    double fluxGain = 0.0, coreSmoothGain = 0.0, dcR = 0.0;
    SvfCoeffs topShelfCoeffs;
};

} // namespace gab1
