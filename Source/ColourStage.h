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
// Intensity 100 runs the circuit three times in a row inside one oversampling pass: it sounds like
// three instances of GAB-2 1.1 at 100 stacked on one track. A drive protector eases the drive back
// on very hot material, so it saturates instead of falling apart.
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
constexpr double intensityDefault = 0.0;   // starts at 0: you choose how much colour

// GAB-2 EQ Beta (2.1): a gentler drive range. Analog: Intensity 50 = amount 1, 100 = amount 2
// (2.0 went up to 3.08). Most of the audible warmth now comes from the hidden tone curves.
inline double analogAmountFromIntensity (double k) { return k / 50.0; }

// Tube: 100 = drive 100 (amount 2); 2.0 went up to drive 133.
inline double tubeDriveFromIntensity (double k) { return k; }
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
    double classABias = 0.45;     // class A asymmetry: a warm, mostly-2nd colour; the 3rd stays low until Intensity ~75
    double classAFloor = 0.75;    // class A slope never below this: no choking on huge peaks
    double coreFreq = 90.0;       // flux filter corner (Hz): the core works hardest below this
    double coreLoss = 0.10;       // the core never takes more than this fraction of the bass (-0.9 dB)
    double coreKnee = 0.40;       // flux where the core starts to saturate (in driven units)
    double coreSmoothHz = 2500.0; // the core's distortion is smoothed by the winding (no grit)
    double topShelfHz = 16000.0, topShelfDbAt100 = -0.8; // softening of the very top (at Intensity 100)
    double levelRefPeak = 0.28;   // level match tuned for voice and mixes at normal levels
};

struct TubeVoicing
{
    double drive = 0.32;          // input drive per amount (Beta 2.1: 0.26; about 2 dB more 2nd harmonic)
    double bias = 0.50;           // triode asymmetry: mostly 2nd harmonic
    double floor = 0.0;           // no slope floor: the original Tube curve
    double levelRefPeak = 0.25;   // level match on total loudness
    double trimDbAt100 = 0.1;     // per pass (2.0: -0.2; Beta keeps the bass clean, so less 2nd-harmonic loudness). Its 2nd harmonic lines up with the music's own harmonics
                                  // and adds loudness a sine can't show: calibrated on voice and mixes
};

constexpr double dcBlockHz = 10.0;

// GAB-2 EQ Beta: the bass stays clean. The circuits are fed the audio with everything below this
// removed (12 dB/oct), so a loud bass note can neither distort itself nor "dirty" the mids and
// highs playing over it (that intermodulation was the crackle and low-mid grit at high Intensity).
// The bass itself still reaches the output untouched, through the dry path.
constexpr double cleanBassHz = 150.0;

// The circuit runs this many times in a row (inside one oversampling pass). GAB-2 EQ Beta: two
// passes (2.0 had three). Lower Intensity drives each pass proportionally less.
constexpr int numStages = 2;

// Drive protector: when the signal going in is hotter than this (peak envelope, linear; 0.6 =
// -4.4 dBFS), the drive is eased back in proportion, so the colour stops growing there instead of
// turning into grit (mastered material, big low boosts). Below it, nothing changes. The drive moves
// slowly (10 ms in, 300 ms out), so it never modulates the sound itself; the output level is not
// changed by it at all (the circuit divides by the same drive).
constexpr double driveProtectAbove = 0.45;
constexpr double driveProtectAttackMs = 10.0, driveProtectReleaseMs = 300.0;
constexpr int levelTableSize = 257;
constexpr double maxAnalogAmount = 2.0, maxTubeAmount = 2.0;

// Level match for one pass of a memoryless curve driven at D, measured on a sine of peak refPeak:
// either 1 / (gain of the fundamental), or 1 / (gain of the total loudness, harmonics included)
template <typename Curve>
inline double levelMatchFor (const Curve& curve, double D, double refPeak, bool totalLoudness)
{
    if (D < 1e-9) return 1.0;
    constexpr int n = 256;
    double sum = 0.0, energy = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double sn = std::sin (2.0 * pi * (i + 0.5) / n);
        const double v = D * refPeak * sn;
        const double out = (v + curve.added (v)) / D;
        sum += out * sn;
        energy += out * out;
    }
    if (totalLoudness)
    {
        double mean = 0.0;   // (DC is blocked, so it doesn't count)
        for (int i = 0; i < n; ++i) { const double v = D * refPeak * std::sin (2.0 * pi * (i + 0.5) / n); mean += (v + curve.added (v)) / D; }
        mean /= n;
        const double rms = std::sqrt (std::max (1e-30, energy / n - mean * mean));
        return (refPeak / std::sqrt (2.0)) / rms;
    }
    return refPeak / (2.0 * sum / n);
}

struct LevelTable
{
    std::array<double, levelTableSize> v {};
    double maxAmount = 1.0;

    template <typename Curve>
    void build (const Curve& curve, double drivePerAmount, double maxAmountIn, double refPeak, bool totalLoudness)
    {
        maxAmount = maxAmountIn;
        for (int i = 0; i < levelTableSize; ++i)
            v[(size_t) i] = levelMatchFor (curve, drivePerAmount * maxAmount * i / (levelTableSize - 1), refPeak, totalLoudness);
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

// Two DC blockers in a row (2nd order): also removes the slow, inaudible "breathing" of DC that
// asymmetric curves make as the music's level moves (it would only eat headroom)
struct DcBlocker2
{
    DcBlocker a, b;
    double process (double x, double r) noexcept { return b.process (a.process (x, r), r); }
    void reset() noexcept { a.reset(); b.reset(); }
    double tail (double r) noexcept
    {
        if (a.x1 == 0.0 && a.y1 == 0.0 && b.x1 == 0.0 && b.y1 == 0.0) return 0.0;
        const double y = b.process (a.process (0.0, r), r);
        if (std::abs (y) < 1e-15 && std::abs (a.y1) < 1e-15) { reset(); return 0.0; }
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
    struct Amounts { double analog = 0.0, tube = 0.0, protect = 1.0; };

    colour::Delay<double> dry;
    colour::Delay<Amounts> amounts;        // settings travel with the audio they belong to
    colour::Oversampler analogOs, tubeOs;
    colour::DcBlocker2 analogDc, tubeDc;
    std::array<double, colour::numStages> flux {}, coreOut {};   // per pass
    double envelope = 0.0;                                         // drive protector
    Svf bassSplit;                                                 // keeps the bass out of the circuits
    std::array<Svf, colour::numStages> topShelf;
    bool analogActive = false, tubeActive = false;

    void reset() noexcept
    {
        dry.reset();
        amounts.reset();
        envelope = 0.0;
        bassSplit.reset();
        resetAnalog();
        resetTube();
    }

    void resetAnalog() noexcept { analogOs.reset(); analogDc.reset(); clearAnalogPasses(); analogActive = false; }
    void clearAnalogPasses() noexcept { flux.fill (0.0); coreOut.fill (0.0); for (auto& f : topShelf) f.reset(); }
    void resetTube() noexcept   { tubeOs.reset(); tubeDc.reset(); tubeActive = false; }

    // A circuit has faded out completely (its amount glided to 0): clear what it held, but keep
    // the input history (fed while idle) and let the DC blocker's tail die away by itself
    void idleAnalog() noexcept { analogOs.clearOutputHistory(); clearAnalogPasses(); analogActive = false; }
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

    // stagesIn: how many passes of the circuit (2 in the plugin; 1 = GAB-2 1.1, used by the tests)
    void prepare (double sampleRate, const colour::AnalogVoicing& a, const colour::TubeVoicing& t, int stagesIn = colour::numStages)
    {
        stages = std::clamp (stagesIn, 1, colour::numStages);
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
        envAttack = 1.0 - std::exp (-1.0 / (colour::driveProtectAttackMs * 0.001 * sampleRate));
        envRelease = 1.0 - std::exp (-1.0 / (colour::driveProtectReleaseMs * 0.001 * sampleRate));

        // Level match: class A dominates the level above the deep bass; the core is bounded
        analogLevel.build (classA, a.drive, colour::maxAnalogAmount, a.levelRefPeak, false);
        tubeLevel.build (tubeCurve, t.drive, colour::maxTubeAmount, t.levelRefPeak, true);

        topShelfCoeffs = highShelfCoeffs (a.topShelfHz, a.topShelfDbAt100, butterworthQ, sampleRate);
        bassSplitCoeffs = highPassCoeffs (colour::cleanBassHz, butterworthQ, sampleRate);
    }

    // x: one sample of EQ'd audio. analogAmount: 0..2 (Intensity / 50). tubeAmount: 0..2.
    // Returns the coloured audio, delayed by exactly latencySamples. With both amounts at 0
    // (Digital) it is the input, delayed, bit for bit.
    double process (ColourChannel& ch, double x, double analogAmount, double tubeAmount) const noexcept
    {
        // What the circuits get: the audio without its bass (see colour::cleanBassHz)
        const double xc = ch.bassSplit.process (x, bassSplitCoeffs);

        // Drive protector (see colour::driveProtectAbove), on what the circuits actually get
        const double peak = std::abs (xc);
        ch.envelope += (peak > ch.envelope ? envAttack : envRelease) * (peak - ch.envelope);
        const double protect = ch.envelope > colour::driveProtectAbove ? colour::driveProtectAbove / ch.envelope : 1.0;

        const double dry = ch.dry.push (x);
        const auto late = ch.amounts.push ({ analogAmount, tubeAmount, protect }); // settings that belong to `dry`

        double y = dry;
        double level = 1.0;

        // --- Analog
        if (analogAmount > 0.0 || late.analog > 0.0)
        {
            ch.analogActive = true;
            const double D = analogV.drive * analogAmount * protect;
            const double invD = D > 1e-9 ? 1.0 / D : 0.0;

            const double added = ch.analogOs.process (xc, filter, [&] (double u)
            {
                if (invD == 0.0) return 0.0;
                double cur = u;
                for (int s = 0; s < stages; ++s)
                {
                    const double v = D * cur;
                    const double a = v + classA.added (v);                   // class A stage
                    ch.flux[(size_t) s] += fluxGain * (a - ch.flux[(size_t) s]);   // flux in the transformer core
                    ch.coreOut[(size_t) s] += coreSmoothGain * (core.added (ch.flux[(size_t) s]) - ch.coreOut[(size_t) s]);
                    cur += (a + ch.coreOut[(size_t) s] - v) * invD;          // core saturation
                }
                return cur - u;                                              // only what the circuits add
            });

            y += ch.analogDc.process (added, dcR);
            level *= std::pow (analogLevel.at (late.analog * late.protect), (double) stages);
        }
        else
        {
            if (ch.analogActive)
                ch.idleAnalog();
            ch.analogOs.feed (xc);
            y += ch.analogDc.tail (dcR);
        }

        // --- Tube
        if (tubeAmount > 0.0 || late.tube > 0.0)
        {
            ch.tubeActive = true;
            const double D = tubeV.drive * tubeAmount * protect;
            const double invD = D > 1e-9 ? 1.0 / D : 0.0;

            const double added = ch.tubeOs.process (xc, filter, [&] (double u)
            {
                if (invD == 0.0) return 0.0;
                double cur = u;
                for (int s = 0; s < stages; ++s)
                    cur += tubeCurve.added (D * cur) * invD;
                return cur - u;
            });

            y += ch.tubeDc.process (added, dcR);
            const double r = late.tube * late.protect / colour::maxTubeAmount;
            level *= std::pow (tubeLevel.at (late.tube * late.protect) * std::pow (10.0, tubeV.trimDbAt100 * r * r / 20.0),
                               (double) stages);
        }
        else
        {
            if (ch.tubeActive)
                ch.idleTube();
            ch.tubeOs.feed (xc);
            y += ch.tubeDc.tail (dcR);
        }

        y *= level;

        // --- Analog: gentle softening of the very top, in proportion to Intensity
        if (late.analog > 0.0)
            for (int s = 0; s < stages; ++s)
            {
                const double shelved = ch.topShelf[(size_t) s].process (y, topShelfCoeffs);
                y += 0.5 * late.analog * (shelved - y);
            }

        return y;
    }

    // Reference only (aliasing test): the same Analog / Tube circuits at the normal sample rate,
    // without oversampling. Returns what the circuit adds.
    double processPlain (ColourChannel& ch, double x, double amount, bool isTube) const noexcept
    {
        double cur = x;
        if (isTube)
        {
            const double D = tubeV.drive * amount;
            if (D <= 1e-9) return 0.0;
            for (int s = 0; s < stages; ++s)
                cur += tubeCurve.added (D * cur) / D;
            return cur - x;
        }
        const double D = analogV.drive * amount;
        if (D <= 1e-9) return 0.0;
        for (int s = 0; s < stages; ++s)
        {
            auto& flux = ch.flux[(size_t) s];
            auto& coreOut = ch.coreOut[(size_t) s];
            const double v = D * cur;
            const double a = v + classA.added (v);
            flux += std::min (1.0, fluxGain * colour::osRatio) * (a - flux);
            coreOut += std::min (1.0, coreSmoothGain * colour::osRatio) * (core.added (flux) - coreOut);
            cur += (a + coreOut - v) / D;
        }
        return cur - x;
    }

    int getStages() const noexcept { return stages; }

private:
    colour::AnalogVoicing analogV;
    colour::TubeVoicing tubeV;
    colour::SoftCurve classA;
    colour::TubeShape tubeCurve;
    colour::CoreCurve core;
    colour::OsFilter filter;
    colour::LevelTable analogLevel, tubeLevel;
    double fluxGain = 0.0, coreSmoothGain = 0.0, dcR = 0.0, envAttack = 0.0, envRelease = 0.0;
    int stages = colour::numStages;
    SvfCoeffs topShelfCoeffs, bassSplitCoeffs;
};

//==============================================================================
// Hidden tone curves for Analog and Tube. Never shown in the graph and never touching the five
// bands: a fixed set of gentle filters after the colour stage, scaled by Intensity (50 = exactly
// the curve below, 100 = every gain doubled, 0 = gone), with a level trim that keeps the loudness
// where it was.
//
// The trim is calibrated, not guessed: for each Intensity it comes from the curve's loudness gain,
// measured with K-weighting (the ITU-R BS.1770 / LUFS loudness filter) on typical long-term
// spectra of a voice, a bright mix and a dark mix. Tests render real voice-like and mix-like signals through
// it and check that the loudness stays within 0.5 dB.

namespace tone
{
    enum Shape { bell = 0, lowShelf = 1, highShelf = 2 };
    struct Band { int shape; double freq, gainDbAt50, q; };

    constexpr int maxBands = 5;
    // GAB-2 EQ Beta 2.3: Tube's high shelf 2.05 -> 1.4 dB; Analog gets a gentle 1 kHz cut (800-1400 Hz
    // sounded too present) and its 3.2 kHz bell moves up to 5 kHz (Beta 2.2 values in brackets)
    constexpr Band tubeBands[maxBands]   = { { bell, 134.0, 2.5, 1.10 },
                                             { bell, 466.0, 1.85, 0.92 },
                                             { highShelf, 4000.0, 1.4, 1.32 },    // (2.05)
                                             { bell, 1000.0, 0.0, 1.0 },
                                             { bell, 1000.0, 0.0, 1.0 } };
    constexpr int numTubeBands = 3;
    constexpr Band analogBands[maxBands] = { { lowShelf, 80.0, 1.7, 0.70 },
                                             { bell, 220.0, 1.4, 0.80 },
                                             { bell, 1000.0, -1.0, 0.90 },        // (new)
                                             { bell, 5000.0, 1.2, 1.00 },         // (3200 Hz +1.15)
                                             { highShelf, 12000.0, 1.15, 0.70 } };
    constexpr int numAnalogBands = 5;

    // amount: 0 = off, 1 = Intensity 50, 2 = Intensity 100
    inline SvfCoeffs bandCoeffs (const Band& b, double amount, double sampleRate)
    {
        const double g = b.gainDbAt50 * amount;
        return b.shape == lowShelf  ? lowShelfCoeffs (b.freq, g, b.q, sampleRate)
             : b.shape == highShelf ? highShelfCoeffs (b.freq, g, b.q, sampleRate)
                                    : bellCoeffs (b.freq, g, b.q, sampleRate);
    }

    // Long-term spectra (power per Hz) used for the calibration
    inline double hp4 (double f, double fc) { const double r = std::pow (f / fc, 4.0); return r / (1.0 + r); }
    inline double lp4 (double f, double fc) { const double r = std::pow (f / fc, 4.0); return 1.0 / (1.0 + r); }
    // Full mixes: between a bright one (pink, -3 dB/oct) and a dark one (-4.5 dB/oct above 100 Hz),
    // rolled off below 35 Hz
    inline double brightMixSpectrum (double f) { return hp4 (f, 35.0) * lp4 (f, 18000.0) / f; }
    inline double darkMixSpectrum (double f)   { return hp4 (f, 35.0) * lp4 (f, 16000.0) * std::pow (std::max (f, 100.0) / 1000.0, -1.5) / std::max (f, 100.0) * 100.0; }
    // Voice: from about 110 Hz, flat to 500 Hz, then about -8 dB/oct (long-term speech/singing spectrum)
    inline double voiceSpectrum (double f) { return hp4 (f, 110.0) * lp4 (f, 10000.0) * std::pow (std::max (f, 500.0) / 500.0, -8.0 / 3.0); }

    // K-weighting (BS.1770): +4 dB high shelf around 1.7 kHz and a high-pass at 38 Hz. |H|^2.
    inline double kWeight2 (double f, double sampleRate)
    {
        const double db = svfMagnitudeDb (highShelfCoeffs (1681.97, 3.99984, 0.7071752, sampleRate), f, sampleRate)
                        + svfMagnitudeDb (highPassCoeffs (38.13, 0.5003, sampleRate), f, sampleRate);
        return std::pow (10.0, db / 10.0);
    }

    // Loudness change (dB, K-weighted) of the curve at `amount` on a signal with spectrum S
    template <typename Spectrum>
    inline double loudnessGainDb (const Band* bands, int numBands, double amount, double sampleRate, Spectrum S)
    {
        if (amount == 0.0) return 0.0;
        SvfCoeffs c[maxBands];
        for (int i = 0; i < numBands; ++i) c[i] = bandCoeffs (bands[i], amount, sampleRate);
        double num = 0.0, den = 0.0;
        const double top = std::min (20000.0, 0.49 * sampleRate);
        for (double lf = std::log (20.0); lf < std::log (top); lf += 0.01)
        {
            const double f = std::exp (lf);
            const double w = S (f) * kWeight2 (f, sampleRate) * f;   // (d f = f d log f)
            double db = 0.0;
            for (int i = 0; i < numBands; ++i) db += svfMagnitudeDb (c[i], f, sampleRate);
            num += w * std::pow (10.0, db / 10.0);
            den += w;
        }
        return 10.0 * std::log10 (num / den);
    }

    // The trim that keeps voice, bright mixes and dark mixes all as close as possible to where they
    // were (it splits the difference between the one that gets loudest and the one that gets least loud)
    inline double calibratedTrimDb (const Band* bands, int numBands, double amount, double sampleRate)
    {
        const double v = loudnessGainDb (bands, numBands, amount, sampleRate, voiceSpectrum);
        const double b = loudnessGainDb (bands, numBands, amount, sampleRate, brightMixSpectrum);
        const double d = loudnessGainDb (bands, numBands, amount, sampleRate, darkMixSpectrum);
        return -0.5 * (std::max ({ v, b, d }) + std::min ({ v, b, d }));
    }

    constexpr double maxAmount = 2.0;
    constexpr int trimTableSize = 33;
}

// One hidden curve (Analog's or Tube's): its filters per channel, coefficients for the current amount
class ToneCurve
{
public:
    struct Channel
    {
        std::array<Svf, tone::maxBands> f;
        void reset() noexcept { for (auto& x : f) x.reset(); }
    };

    void prepare (const tone::Band* bandsIn, int numBandsIn, double sampleRateIn)
    {
        bands = bandsIn;
        numBands = numBandsIn;
        sampleRate = sampleRateIn;
        for (int i = 0; i < tone::trimTableSize; ++i)
            trimTable[(size_t) i] = tone::calibratedTrimDb (bands, numBands, tone::maxAmount * i / (tone::trimTableSize - 1), sampleRate);
        amount = -1.0;
        setAmount (0.0);
    }

    // Trim (dB) for an amount, from the calibration table (linear in between)
    double trimDbFor (double a) const noexcept
    {
        const double pos = std::clamp (a / tone::maxAmount, 0.0, 1.0) * (tone::trimTableSize - 1);
        const int i = std::min ((int) pos, tone::trimTableSize - 2);
        return trimTable[(size_t) i] + (pos - i) * (trimTable[(size_t) i + 1] - trimTable[(size_t) i]);
    }

    void setAmount (double a) noexcept
    {
        if (a == amount) return;
        amount = a;
        for (int i = 0; i < numBands; ++i)
            coeffs[(size_t) i] = tone::bandCoeffs (bands[i], a, sampleRate);
        trimGain = std::pow (10.0, trimDbFor (a) / 20.0);
    }

    // The filters always run (so they are warm when the curve fades in); at amount 0 the input
    // comes back untouched, bit for bit.
    double process (Channel& ch, double x) const noexcept
    {
        double y = x;
        for (int i = 0; i < numBands; ++i)
            y = ch.f[(size_t) i].process (y, coeffs[(size_t) i]);
        return amount > 0.0 ? y * trimGain : x;
    }

    double getAmount() const noexcept { return amount; }

private:
    const tone::Band* bands = tone::analogBands;
    int numBands = 0;
    double sampleRate = 48000.0, amount = 0.0, trimGain = 1.0;
    std::array<SvfCoeffs, tone::maxBands> coeffs {};
    std::array<double, tone::trimTableSize> trimTable {};
};

} // namespace gab1
