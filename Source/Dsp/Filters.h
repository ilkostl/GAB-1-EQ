#pragma once
// The sampler's filters. Plain C++, no JUCE, so they can be used in other plugins too.
// The equalizer is GAB-1 EQ's (EqMath.h): trapezoidal state-variable filters, matched bell, shelves.
// Line by line the same maths as engine.js of the web app; Tests/Parity compares the two.

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gab
{
constexpr double kPi = 3.14159265358979323846, kTau = 2.0 * kPi, kSqrt2 = 1.41421356237309504880;

inline double clampd (double x, double a, double b) { return x < a ? a : x > b ? b : x; }
inline double jsRound (double x) { return std::floor (x + 0.5); }
inline double p10 (double x) { return std::pow (10.0, x); }

inline double prewarp (double f, double sr) { return std::tan (kPi * clampd (f, 1.0, sr * .4999) / sr); }

struct Svf { double g = 0, k = 0, a1 = 0, a2 = 0, a3 = 0, m0 = 0, m1 = 0, m2 = 0; };

inline Svf makeSvf (double g, double k, double m0, double m1, double m2)
{
    const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1;
    return { g, k, a1, a2, g * a2, m0, m1, m2 };
}

inline Svf svfFromBiquad (double b0, double b1, double b2, double a1, double a2, double sumA)
{
    const double diffA = 1 - a1 + a2, g = std::sqrt (sumA / diffA), a0 = 4 / diffA, k = 2 * (1 - a2) / (diffA * g);
    const double n2 = (b0 - b1 + b2) * a0 * .25, n1 = (b0 - b2) * a0 / (2 * g), n0 = (b0 + b1 + b2) / sumA;
    return makeSvf (g, k, n2, n1 - n2 * k, n0 - n2);
}

inline Svf bell (double freq, double gainDb, double q, double sr)
{
    const double f = clampd (freq, 1, sr * .49), w0 = kTau * f / sr, A = p10 (gainDb / 40), R = A * A * A * A,
                 zeta = 1 / (2 * q * A), e = std::exp (-zeta * w0);
    double a1, sumA;
    if (zeta <= 1)
    {
        const double wd = w0 * std::sqrt (1 - zeta * zeta), s = std::sin (.5 * wd);
        a1 = -2 * e * std::cos (wd);
        sumA = (1 - e) * (1 - e) + 4 * e * s * s;
    }
    else
    {
        a1 = -2 * e * std::cosh (w0 * std::sqrt (zeta * zeta - 1));
        sumA = 1 + a1 + e * e;
    }
    const double a2 = e * e, diffA = 1 - a1 + a2, uN = kPi / w0, xN = (1 - uN * uN) * (1 - uN * uN),
                 HN2 = (xN + (A * uN / q) * (A * uN / q)) / (xN + (uN / (A * q)) * (uN / (A * q)));
    const double sh = std::sin (.5 * w0), phi1 = sh * sh, phi0 = 1 - phi1, A0 = sumA * sumA, A1 = diffA * diffA, A2 = -4 * a2;
    const double B2 = (R - 1) * A0 / (4 * phi1) + (R - HN2) * A1 / (4 * phi0) + R * A2, sB0 = sumA, sB1 = diffA * std::sqrt (HN2),
                 W = .5 * (sB0 + sB1);
    const double b0 = .5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
    return svfFromBiquad (b0, .5 * (sB0 - sB1), -B2 / (4 * b0), a1, a2, sumA);
}

inline Svf lowShelf (double f, double db, double q, double sr)
{
    const double A = p10 (db / 40), k = 1 / q;
    return makeSvf (prewarp (f, sr) / std::sqrt (A), k, 1, k * (A - 1), A * A - 1);
}
inline Svf highShelf (double f, double db, double q, double sr)
{
    const double A = p10 (db / 40), k = 1 / q;
    return makeSvf (prewarp (f, sr) * std::sqrt (A), k, A * A, k * (1 - A) * A, 1 - A * A);
}
inline Svf lowPass (double f, double q, double sr)  { return makeSvf (prewarp (f, sr), 1 / q, 0, 0, 1); }
inline Svf highPass (double f, double q, double sr) { return makeSvf (prewarp (f, sr), 1 / q, 1, -1 / q, -1); }
inline Svf bandPass (double f, double q, double sr) { return makeSvf (prewarp (f, sr), 1 / q, 0, 1 / q, 0); }
inline Svf bandStop (double f, double q, double sr) { return makeSvf (prewarp (f, sr), 1 / q, 1, -1 / q, 0); }
inline Svf onePole (double f, bool hi, double sr)   { return makeSvf (prewarp (f, sr), 2, hi ? 1 : 0, hi ? -1 : 1, hi ? -1 : 1); }

// band 0 = low shelf, 1 and 2 = bells, 3 = high shelf
inline Svf eqCoeffs (int i, double f, double db, double q, double sr)
{
    return i == 0 ? lowShelf (f, db, q, sr) : i == 3 ? highShelf (f, db, q, sr) : bell (f, db, q, sr);
}

inline void svfRun (const Svf& c, double* s, float* L, float* R, int o, int e)
{
    const double a1 = c.a1, a2 = c.a2, a3 = c.a3, m0 = c.m0, m1 = c.m1, m2 = c.m2;
    double p = s[0], q = s[1], r = s[2], t = s[3];
    for (int i = o; i < e; ++i)
    {
        double v0 = L[i], v3 = v0 - q, v1 = a1 * p + a2 * v3, v2 = q + a2 * p + a3 * v3;
        p = 2 * v1 - p; q = 2 * v2 - q; L[i] = (float) (m0 * v0 + m1 * v1 + m2 * v2);
        v0 = R[i]; v3 = v0 - t; v1 = a1 * r + a2 * v3; v2 = t + a2 * r + a3 * v3;
        r = 2 * v1 - r; t = 2 * v2 - t; R[i] = (float) (m0 * v0 + m1 * v1 + m2 * v2);
    }
    s[0] = p; s[1] = q; s[2] = r; s[3] = t;
}

// from l, r over to what is in L, R; m0, m1: how far it is at the start and at the end
inline void mixIn (float* L, float* R, const float* l, const float* r, int n, double m0, double m1)
{
    for (int i = 0; i < n; ++i) { const double m = m0 + (m1 - m0) * (i + 1) / n; L[i] = (float) (l[i] + ((double) L[i] - l[i]) * m); R[i] = (float) (r[i] + ((double) R[i] - r[i]) * m); }
}

struct EqBand { double f = 1000, g = 0, q = .7; bool bell = false, off = false; };

// Four-band stereo EQ with GAB-1's two-stage 8 ms smoothing. A band can be off, and the outer two can be bells: between shelf and bell
// the sound goes over within 32 ms, the old filter running on beside the new one, so it does not click
class Eq
{
public:
    explicit Eq (double rate) : sr (rate), k (1 - std::exp (-kStep / (.008 * rate))) {}

    void set (bool on, const EqBand* bands)
    {
        for (int i = 0; i < 4; ++i)
        {
            auto& x = b[i];
            const double t[3] { std::log (bands[i].f), on && ! bands[i].off ? bands[i].g : 0, std::log (bands[i].q) };
            x.w = bands[i].bell ? 1 : i;
            std::memcpy (x.t, t, sizeof t);
            if (! x.init) { std::memcpy (x.x, t, sizeof t); std::memcpy (x.y, t, sizeof t); x.mv = x.init = true; x.i = x.w; }
            if (t[0] != x.y[0] || t[1] != x.y[1] || t[2] != x.y[2])
            {
                x.mv = true;
                if (x.flat && t[1] != 0)
                {
                    x.flat = false; x.i = x.w; x.old = false;
                    std::memset (x.s, 0, sizeof x.s);
                    x.x[0] = x.y[0] = t[0]; x.x[1] = x.y[1] = 0; x.x[2] = x.y[2] = t[2];
                }
            }
        }
    }

    void run (float* L, float* R, int n)
    {
        for (int i = 0; i < 4; ++i)
        {
            auto& x = b[i]; x.mix.on = false; if (! x.init || (x.flat && ! x.mv)) continue;
            if (x.i != x.w && ! x.old)
            {
                if (! x.flat && x.has) { x.old = true; x.oi = x.i; x.at = 0; std::memcpy (x.os, x.s, sizeof x.s); std::memset (x.s, 0, sizeof x.s); ++x.turns; }
                x.i = x.w; x.mv = true;
            }
            if (x.old) over (x, L, R, n); else for (int o = 0; o < n; o += kStep) part (x, L, R, o, std::min (n, o + kStep));
        }
    }

    void clear() { for (auto& x : b) { std::memset (x.s, 0, sizeof x.s); x.old = false; } }

    // a band as it is set right now, or nothing if it is flat; and what its filter remembers
    const Svf* filter (int i) const { return ! b[i].flat && b[i].has ? &b[i].c : nullptr; }
    const double* state (int i) const { return b[i].s; }
    // while a band goes from shelf to bell or back: the old filter, and how far it is at the start and end of this block
    struct Mix { bool on = false; double m0 = 0, m1 = 0; Svf c; };
    const Mix* mixing (int i) const { return b[i].mix.on ? &b[i].mix : nullptr; }
    const Svf& now (int i) const { return b[i].c; }
    int turns (int i) const { return b[i].turns; }

private:
    static constexpr int kStep = 16, kMost = 128; // kMost: the engine's block
    struct Band { double t[3] {}, x[3] {}, y[3] {}, s[4] {}; Svf c; bool init = false, has = false, flat = true, mv = false, old = false; int i = 0, w = 0, oi = 0, turns = 0; double os[4] {}, at = 0; Mix mix; } b[4];
    double sr, k;

    Svf coeffs (const Band& x, int i) const { return eqCoeffs (i, std::exp (x.y[0]), x.y[1], std::exp (x.y[2]), sr); }

    void over (Band& x, float* L, float* R, int n)
    {
        float l[kMost], r[kMost]; std::memcpy (l, L, sizeof (float) * (size_t) n); std::memcpy (r, R, sizeof (float) * (size_t) n); const double len = .032 * sr; const Svf c = coeffs (x, x.oi);
        // the new one must have its settings before its first part, also when nothing else moves
        x.c = coeffs (x, x.i); for (int o = 0; o < n; o += kStep) part (x, L, R, o, std::min (n, o + kStep));
        svfRun (c, x.os, l, r, 0, n); x.mix = { true, std::min (1.0, x.at / len), std::min (1.0, (x.at + n) / len), c }; mixIn (L, R, l, r, n, x.mix.m0, x.mix.m1);
        x.at += n; if (x.at >= len) x.old = false;
    }

    void part (Band& x, float* L, float* R, int o, int e)
    {
        if (x.mv)
        {
            bool nearly = true;
            for (int j = 0; j < 3; ++j)
            {
                x.x[j] += (x.t[j] - x.x[j]) * k;
                x.y[j] += (x.x[j] - x.y[j]) * k;
                if (std::abs (x.t[j] - x.y[j]) > 1e-4) nearly = false;
            }
            if (nearly) { std::memcpy (x.x, x.t, sizeof x.t); std::memcpy (x.y, x.t, sizeof x.t); x.mv = false; }
            if (! x.mv && x.y[1] == 0) { x.flat = true; return; }
            x.flat = false; x.has = true;
            x.c = coeffs (x, x.i);
        }
        if (x.flat || ! x.has) return;
        svfRun (x.c, x.s, L, R, o, e);
    }
};
} // namespace gab
