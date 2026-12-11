// GAB-1 COMP - the compressor maths: gain curve with knee, timing, sidechain filter

#pragma once
#include <vector>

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


// LOOK-AHEAD: the audio waits in this delay line while the detector already hears it.
// When the delay changes, the old and new taps crossfade (about 10 ms), so there is no click.
class LookAheadDelay
{
public:
    void prepare (int maxDelaySamples, int channels, double sampleRate)
    {
        size = maxDelaySamples + 2;
        buffers.assign ((size_t) channels, std::vector<double> ((size_t) size, 0.0));
        fadeStep = 1.0 / std::max (1.0, 0.010 * sampleRate);
        write = 0; delay = oldDelay = 0; fade = 1.0;
    }
    void reset()
    {
        for (auto& b : buffers) std::fill (b.begin(), b.end(), 0.0);
        write = 0; oldDelay = delay; fade = 1.0;
    }
    void setDelay (int d)
    {
        d = std::clamp (d, 0, size - 2);
        if (d == delay) return;
        oldDelay = delay; delay = d; fade = 0.0;
    }
    int getDelay() const { return delay; }

    // Call once per sample: store each channel's input, then read the delayed values
    void push (int ch, double x) { buffers[(size_t) ch][(size_t) write] = x; }
    double read (int ch) const
    {
        const auto& b = buffers[(size_t) ch];
        const double now = b[(size_t) ((write - delay + size) % size)];
        if (fade >= 1.0) return now;
        const double before = b[(size_t) ((write - oldDelay + size) % size)];
        return before + fade * (now - before);
    }
    void advance()
    {
        write = (write + 1) % size;
        if (fade < 1.0) fade = std::min (1.0, fade + fadeStep);
    }

private:
    std::vector<std::vector<double>> buffers;
    int size = 2, write = 0, delay = 0, oldDelay = 0;
    double fade = 1.0, fadeStep = 0.01;
};

// Highest value over the last `window` samples (so with LOOK-AHEAD the gain reduction
// holds until the loud part has actually passed through the delay)
class RunningMax
{
public:
    void prepare (int maxWindow) { cap = maxWindow + 2; vals.assign ((size_t) cap, 0.0); idx.assign ((size_t) cap, 0); reset(); }
    void reset() { head = tail = 0; count = 0; n = 0; }
    double process (double v, int window)
    {
        while (count > 0 && vals[(size_t) back()] <= v) { tail = back(); --count; }
        vals[(size_t) tail] = v; idx[(size_t) tail] = n; tail = (tail + 1) % cap; ++count;
        while (count > 0 && idx[(size_t) head] < n - window) { head = (head + 1) % cap; --count; }
        ++n;
        return vals[(size_t) head];
    }
private:
    int back() const { return (tail - 1 + cap) % cap; }
    std::vector<double> vals;
    std::vector<long long> idx;
    int cap = 2, head = 0, tail = 0, count = 0;
    long long n = 0;
};
} // namespace gabcomp
