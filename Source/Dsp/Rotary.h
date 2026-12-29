#pragma once
// A rotating-speaker cabinet: drive, then a split at 800 Hz into a horn and a drum that turn in opposite directions, each with its own
// weight, and two microphones. Line by line the same maths as engine.js of the web app. Plain C++, no JUCE; it stands alone (Filters.h).
// All memory is taken in the constructor; run() never allocates.

#include "Filters.h"
#include <vector>

namespace gab
{
// drive 0 to 1, slow and quick in Hz (horn), ramp in seconds. Mode A is the newer of the two cabinets
struct RotaryParams { bool has = false, on = false, fast = false, modeA = false; double drive = 0, slow = .7, quick = 6.2, ramp = 1.5, width = .8, mix = 1; };

class Rotary
{
public:
    // without memory it can only pass the sound through (drums have no Rotary)
    Rotary (double rate, bool withMemory) : sr (rate)
    {
        static const double room[4] { 17.3, 23.9, 31.1, 41.7 }; // a small, soft room: four delays in ms that feed each other
        for (int i = 0; i < 4; ++i) { rd[i] = (long long) jsRound (room[i] * sr / 1000); rg[i] = p10 (-3 * (double) rd[i] / (.55 * sr)); }
        if (! withMemory) return;
        const int n = 1 << (int) std::ceil (std::log2 (sr * .05)); mask = n - 1; mem.assign ((size_t) n * 7, 0.0f);
        float** const p[7] { &h, &d, &q, &rm[0], &rm[1], &rm[2], &rm[3] }; for (int i = 0; i < 7; ++i) *p[i] = mem.data() + (size_t) n * (size_t) i;
    }

    void clear()
    {
        std::fill (mem.begin(), mem.end(), 0.0f); std::memset (s, 0, sizeof s); std::memset (rz, 0, sizeof rz); std::memset (t, 0, sizeof t); std::memset (E, 0, sizeof E); hasU = false; dc = 0;
    }

    // while nothing sounds the rotors keep their speed changes going
    void rest (const RotaryParams& p, int n) { on = p.has && p.on ? 1 : 0; hasX = false; turn (p, n); }

    // boost: how much the equalizer in front adds, as a factor. DRIVE takes most of it back before the curve and gives it back behind it;
    // it also follows the level itself, slowly and only in part
    void run (float* L, float* R, int n, const RotaryParams& p, double boost)
    {
        // the other mode: fades to the plain sound, changes over, waits until the echoes of the old mode are gone, and fades in again
        const bool want = p.has ? p.modeA : modeA; bool go = p.has && p.on;
        if (want != modeA) { if (on < 5e-4) { modeA = want; hasWd = false; wt = go && on != 0 ? .06 * sr : 0; } else go = false; }
        const bool waits = go && wt > 0; if (waits) { wt -= n; go = false; } else wt = 0;
        if (! p.has || mem.empty() || (! go && on < 1e-4 && ! waits)) { if (on != 0) { on = 0; clear(); } turn (p, n); return; }

        const double k = 1 - std::exp (-n / (.02 * sr)), a0 = hasV ? va : 0, b0 = hasV ? vb : 0; turn (p, n);
        if (! hasX) { X = { p.drive, p.width, p.mix }; hasX = true; }
        const double mx0 = X.mx, on0 = on; X.dr += (p.drive - X.dr) * k; X.wi += (p.width - X.wi) * k; X.mx += (p.mix - X.mx) * k; on += ((go ? 1 : 0) - on0) * k; if (go && on > .9999) on = 1;
        const auto& M = model (modeA); if (std::abs (p.width - X.wi) < 1e-4) X.wi = p.width;
        const double wa = (1 - std::pow (1 - X.wi, 1.5)) * kPi / 2, sw = .5 * M.wide * X.wi; if (! hasWd || wd != wa) ways (wa);

        // drive: a round, slightly uneven curve, worked out from its integral, which keeps harsh aliasing away; loudness is held at a
        // usual playing level. At 0 it is a straight wire. The more drive, the more the highs are held back before and behind the curve
        double ee = 0; for (int i = 0; i < n; ++i) { const double x = ((double) L[i] + R[i]) * .5; ee += x * x; } ee /= n;
        if (ee > 1e-5) lv += (clampd (std::log (std::sqrt (ee) / boost / .1), -2, 2) - lv) * (1 - std::exp (-n / (3 * sr)));
        const double cp = std::exp (-.75 * std::log (boost) - .35 * clampd (lv, -1, 1)), ci = 1 / cp, dry = 1 - std::min (1.0, X.dr / .06), dr = X.dr, g = .15 + 9 * std::pow (dr, 1.7), bias = .54 * std::min (1.2, dr), tb = std::tanh (bias),
                     G = .3 / std::tanh (g * .3), kd = 1 - std::exp (-kTau * 12 / sr), kw = 1 - std::exp (-kTau * 1800 / sr), wm = .28 * std::min (1.0, dr * 1.5), kr = 1 - std::exp (-kTau * std::min (.45 * sr, 5200.0) / sr), rn = .55 * std::min (1.0, dr * 1.2);
        double v0 = hasU ? u : bias, F = lnCosh (v0), c0 = dc; float lo[kBlock], hi[kBlock];
        for (int i = 0; i < n; ++i)
        {
            const double x0 = ((double) L[i] + R[i]) * .5; double x = x0 * cp; E[0] += (x - E[0]) * kw; x = E[0] + (x - E[0]) * (1 - wm);
            const double v = x * g + bias, Fv = lnCosh (v), e = v - v0; double y = (std::abs (e) > 1e-4 ? (Fv - F) / e : std::tanh ((v + v0) * .5)) - tb;
            v0 = v; F = Fv; c0 += (y - c0) * kd; y = (y - c0) * G; E[1] += (y - E[1]) * kr; y = (y + (E[1] - y) * rn) * ci; lo[i] = hi[i] = (float) (y + (x0 - y) * dry);
        }
        u = v0; hasU = true; dc = c0;
        const Svf l800 = lowPass (800, .7071, sr), h800 = highPass (800, .7071, sr); mono (l800, s[0], lo, n); mono (l800, s[1], lo, n); mono (h800, s[2], hi, n); mono (h800, s[3], hi, n);

        const int m = mask; const auto at = [m] (const float* b, double x)
        {
            const double fi = std::floor (x), f = x - fi; const auto i = (long long) fi; const double a = b[(i - 1) & m], c = b[i & m], e = b[(i + 1) & m], z = b[(i + 2) & m];
            return ((.5 * (z - a) + 1.5 * (c - e)) * f + (a - 2.5 * c + 2 * e - .5 * z)) * f * f + .5 * (e - a) * f + c;
        };
        const double da = (va - (a0 != 0 ? a0 : va)) / n, db = (vb - (b0 != 0 ? b0 : vb)) / n, K1 = 1 - std::exp (-kTau * 2600 / sr), KS = 1 - std::exp (-kTau * 1500 / sr), HG = M.hg, DG = M.dg, sg = M.still[0],
                     s0 = (M.still[1] - X.wi * M.still[2]) * sr / 1000, s1 = (M.still[1] + X.wi * M.still[2]) * sr / 1000, kz = 1 - std::exp (-kTau * 3200 / sr), kb = 1 - std::exp (-kTau * 220 / sr), rw = std::min (1.0, X.wi) * kRoom;
        const int nh = M.nh, nd = M.nd; double fa = a0 != 0 ? a0 : va, fb = b0 != 0 ? b0 : vb, A = aa, B = bb;
        for (int i = 0; i < n; ++i)
        {
            const double mx = (mx0 + (X.mx - mx0) * i / n) * (on0 + (on - on0) * i / n), dw = (double) w; const auto p0 = w & m;
            fa += da; fb += db; A += kTau * fa / sr; B -= kTau * fb / sr; h[p0] = hi[i]; d[p0] = lo[i]; t[2] += (hi[i] - t[2]) * KS; q[p0] = (float) ((hi[i] - t[2]) * sg);
            const double ca = std::cos (A), sa = std::sin (A), cb = std::cos (B), sb = std::sin (B); double y[2], hs = 0; const double* k0 = K;
            for (int c = 0; c < 2; ++c)
            {
                double j = at (q, dw - (c ? s1 : s0));
                for (int r = 0; r < nh; ++r, k0 += 6)
                {
                    const double x = ca * k0[2] - sa * k0[3]; double v = at (h, dw - k0[4] + k0[5] * x);
                    if (r == 0) { t[c] += (v - t[c]) * K1; v = t[c] + (v - t[c]) * (.65 + .35 * x); } // the direct way is also duller when the horn points away
                    j += v * (k0[0] + k0[1] * x);
                }
                j *= HG; hs += c ? -j : j;
                for (int r = 0; r < nd; ++r, k0 += 6) { const double x = cb * k0[2] - sb * k0[3]; j += DG * at (d, dw - k0[4] + k0[5] * x) * (k0[0] + k0[1] * x); }
                y[c] = j;
            }
            const double a = rz[0] += (rm[0][(w - rd[0]) & m] * rg[0] - rz[0]) * kz, b = rz[1] += (rm[1][(w - rd[1]) & m] * rg[1] - rz[1]) * kz, c = rz[2] += (rm[2][(w - rd[2]) & m] * rg[2] - rz[2]) * kz, e = rz[3] += (rm[3][(w - rd[3]) & m] * rg[3] - rz[3]) * kz,
                         sm = (a + b + c + e) * .5, mid = (y[0] + y[1]) * .5; rz[4] += (mid - rz[4]) * kb; const double v = mid - rz[4];
            rm[0][p0] = (float) (v + a - sm); rm[1][p0] = (float) (v + b - sm); rm[2][p0] = (float) (v + c - sm); rm[3][p0] = (float) (v + e - sm);
            const double MM = (a + b + c + e) * kRoom, S = (a - b + c - e) * rw, side = hs * sw; y[0] += side; y[1] -= side; y[0] += MM + S; y[1] += MM - S;
            ++w; L[i] = (float) (L[i] + (y[0] - L[i]) * mx); R[i] = (float) (R[i] + (y[1] - R[i]) * mx);
        }
        aa = std::fmod (A, kTau); bb = std::fmod (B, kTau);
    }

private:
    static constexpr int kBlock = 128; static constexpr double kRoom = .06;
    // the ways the sound takes from a rotor to a microphone: strength, how much it depends on where the rotor points, its angle, how the angle and
    // the time differ between the microphones, its time and its swing in ms. still: highs that reach the microphone without the horn's movement
    struct Model { int nh, nd; double horn[5][7], drum[5][7], still[3], hg, dg, wide, steady; bool a; };
    static const Model& model (bool a)
    {
        static constexpr double N = .62; // reflections and room are kept back a little against the direct sound: close microphones
        static const Model A { 5, 5,
            { { 1, 0.647, 0, 0, 1.3, 0, 0.407 }, { 0.299, 0.637, 1.28, 0.018, 1.927, 0.052, 0.337 }, { 0.853, 0.761, -1.278, 0.219, 2.956, -0.013, 0.311 }, { 0.612, 0.412, -2.347, 0.108, 4.998, 0.208, 0.519 }, { 0.253, 0.819, 0.659, -0.46, 4.815, -0.054, 0.139 } },
            { { 1, 0.454, 0, 0, 1.6, 0, 0.467 }, { 0.872, 0.915, 1.633, 1.0, 2.133, 0.6, 0.51 }, { 0.546, 0.0, -1.578, 0.522, 2.523, -0.599, 0.6 }, { 0.265, 0.622, 2.108, -0.642, 5.789, -0.12, 0.348 }, { 0.163, 1.0, -1.845, -0.871, 9.223, 0.099, 0.6 } },
            { 0.223, 3.400, 0.107 }, 1, .73, 0, 1, true },
        B { 5, 4,
            { { 1, 0.822, 0, 0, 1.3, 0, 0.447 }, { 0.759 * N, 0.83, 0.068, 0.964, 1.749, 0.144, 0.454 }, { 0.542 * N, 0.674, -3.025, -0.249, 2.946, 0.153, 0.297 }, { 0.253 * N, 0.758, 0.195, 0.639, 4.694, -0.187, 0.163 }, { 0.284 * N, 0.303, -1.53, -0.98, 6.05, -0.343, 0.508 } },
            { { 1, 0.289, 0, 0, 1.6, 0, 0.46 }, { 0.789 * N, 0.329, -1.323, 0.337, 3.54, 0.46, 0.03 }, { 0.485 * N, 0.704, -2.741, -0.16, 3.252, 0.438, 0.471 }, { 0.654 * N, 0.547, -1.842, -0.446, 7.279, 0.596, 0.557 }, {} },
            { 0.716, 2.586, 0.388 }, .98, 1.1, .3, .93, false };
        return a ? A : B;
    }

    double sr, rg[4], rz[5] {}, s[4][4] {}, t[3] {}, E[2] {}, K[2 * 10 * 6] {}, wd = 0, wt = 0, u = 0, dc = 0, va = 0, vb = 0, aa = 0, bb = .3, lv = 0, on = 0;
    struct { double dr, wi, mx; } X {}; bool hasX = false, hasU = false, hasV = false, hasWd = false, modeA = false;
    std::vector<float> mem; float *h = nullptr, *d = nullptr, *q = nullptr, *rm[4] {}; long long rd[4], w = 0; int mask = 0;

    static double lnCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2 * a)) - 0.693147180559945309417; }
    static void mono (const Svf& c, double* z, float* L, int n)
    {
        double p = z[0], r = z[1];
        for (int i = 0; i < n; ++i) { const double v0 = L[i], v3 = v0 - r, v1 = c.a1 * p + c.a2 * v3, v2 = r + c.a2 * p + c.a3 * v3; p = 2 * v1 - p; r = 2 * v2 - r; L[i] = (float) (c.m0 * v0 + c.m1 * v1 + c.m2 * v2); }
        z[0] = p; z[1] = r;
    }
    void turn (const RotaryParams& p, int n)
    {
        if (! p.has) return;
        const double f = p.fast ? p.quick : p.slow, g = f * (modeA ? (p.fast ? 1.01 : .85) : .96); if (! hasV) { va = f; vb = g; hasV = true; }
        const bool up = f > va; const double r = std::max (.05, p.ramp) / 2.3; const auto k = [&] (double x) { return 1 - std::exp (-n / (x * sr)); };
        va += (f - va) * k (up ? r : r * 1.35); vb += (g - vb) * k (g > vb ? r * 3.4 : r * 4);
    }
    // everything that depends on WIDTH only. The microphones stand opposite each other at the top; in mode A the drum's follow only near 0
    void ways (double W)
    {
        wd = W; hasWd = true; const double ms = sr / 1000; const auto& M = model (modeA); double* o = K;
        for (int c = -1; c < 2; c += 2)
            for (int part = 0; part < 2; ++part)
                for (int i = 0; i < (part ? M.nd : M.nh); ++i, o += 6)
                {
                    const double* x = part ? M.drum[i] : M.horn[i]; const double y = part && M.a ? std::min (1.0, W / (kPi / 4)) * kPi * .45 : W, a = c * y * (1 + x[3]) + x[2];
                    o[0] = x[0] * (1 - x[1] * .5); o[1] = x[0] * x[1] * .5; o[2] = std::cos (a); o[3] = std::sin (a); o[4] = (x[4] + c * y / (kPi / 2) * x[5]) * ms; o[5] = x[6] * ms * M.steady;
                }
    }
};
} // namespace gab
