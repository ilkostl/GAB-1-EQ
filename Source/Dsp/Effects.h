#pragma once
// Room, hall and plate reverb, delay, stereo delay, and modulation (chorus, phaser, flanger).
// Plain C++, no JUCE, and it stands alone (only Filters.h), so the separate effect plugins can use it as it is.
// All memory is taken in the constructor; run() never allocates.

#include "Filters.h"
#include <vector>

namespace gab
{
enum class FxType { none, room, hall, plate, delay, sdelay, mod };

struct FxParams
{
    FxType type = FxType::room;
    double level = 1, low = 0, tone = .5;                       // all (level 0..1+ as gain, low cut in Hz, 0 = off)
    double size = .5, decay = 1, thin = 1, pre = 0;             // reverbs (pre-delay in seconds)
    double time = .25, right = 0, fb = .35, spread = 0;         // delays; right = 0: same time as the left
    double beats = 0, beatsRight = 0;                           // tempo sync: note length in beats, 0 = time is used
    int mode = -1;                                              // modulation: 0 chorus, 1 phaser, 2 flanger
    double rate = 1, depth = .5;
};

class Fx
{
public:
    explicit Fx (double rate) : sr (rate)
    {
        nDelay = pow2 (sr * 4.1); nMod = pow2 (sr * .06); nLine = pow2 (sr * .16); nPre = pow2 (sr * .45);
        bl.resize ((size_t) nDelay); br.resize ((size_t) nDelay);
        for (int j = 0; j < 8; ++j) { line[j].resize ((size_t) nLine); ap[j].resize ((size_t) nLine); }
        pl.resize ((size_t) nPre); pr.resize ((size_t) nPre);
    }

    void set (const FxParams& p) { want = p; has = true; if (type == FxType::none) load(); }
    const FxParams& params() const { return want; }
    bool isIdle() const { return idle; }
    // as good as new, with the same settings
    void reset() { lc = 0; std::memset (ls, 0, sizeof ls); g = quiet = 0; idle = true; hasLast = false; type = FxType::none; if (has) load(); }

    // adds the effect's output to outL and outR; L and R are used up
    void run (float* L, float* R, float* outL, float* outR, int n)
    {
        if (! has) return;
        double pk = 0;
        for (int i = 0; i < n; ++i) { const double a = std::abs ((double) L[i]) + std::abs ((double) R[i]); if (a > pk) pk = a; }
        if (idle) mode = want.mode;
        if (pk > 1e-6) { idle = false; quiet = 0; }
        if (type != want.type && (idle || g < .001)) { load(); idle = pk <= 1e-6; }
        if (idle) { lc = 0; std::memset (ls, 0, sizeof ls); return; }
        lowCut (want.low, L, R, n);
        const double to = type == want.type && mode == want.mode ? want.level : 0, g0 = g;
        g += (to - g) * (1 - std::exp (-n / (.012 * sr)));
        if (std::abs (to - g) < .001) g = to;
        const double o = isDelay (type) ? delay (L, R, outL, outR, n, g0)
                       : type == FxType::mod ? modulation (L, R, outL, outR, n, g0)
                                             : reverb (L, R, outL, outR, n, g0);
        if (o < 1e-6 && pk <= 1e-6) { quiet += n; if (quiet > sr * 4.2) idle = true; }
        else quiet = 0;
    }

private:
    static bool isDelay (FxType t) { return t == FxType::delay || t == FxType::sdelay; }
    static int pow2 (double x) { return 1 << (int) std::ceil (std::log2 (x)); }

    double sr, lc = 0, ls[4] {}, g = 0, quiet = 0;
    FxParams want, last;
    FxType type = FxType::none;
    bool has = false, hasLast = false, idle = true, first = true, hasPan = false, hasDep = false;
    int mode = -1, mask = 0, pm = 0, nDelay, nMod, nLine, nPre;
    long long w = 0;
    std::vector<float> bl, br, line[8], ap[8], pl, pr;
    double lp[2] {}, hp[2] {}, T = 0, U = 0, sp = 0, nearG = 0, farG = 0, ph = 0, aps[12] {}, fl = 0, fr = 0, dep = 0, mfb = 0, len[8] {}, fb[8] {}, d[8] {}, preN = 0;
    double T2 = 0, U2 = 0, len2[8] {}, pre2 = 0, xf = 0; // a new time or size crosses over: where it goes, and how far it is (0: it stands still)
    static constexpr double kCross = .05;                // seconds this takes

    static void zero (std::vector<float>& v, int n) { std::fill (v.begin(), v.begin() + n, 0.0f); }

    void load()
    {
        mode = want.mode; type = want.type; g = 0; idle = true; first = true; w = 0;
        lp[0] = lp[1] = hp[0] = hp[1] = 0; xf = 0;
        if (isDelay (type)) { hasPan = false; zero (bl, nDelay); zero (br, nDelay); mask = nDelay - 1; return; }
        if (type == FxType::mod) { zero (bl, nMod); zero (br, nMod); mask = nMod - 1; ph = 0; std::memset (aps, 0, sizeof aps); fl = fr = 0; return; }
        mask = nLine - 1; pm = nPre - 1; ph = 0; preN = 0;
        for (int j = 0; j < 8; ++j) { zero (line[j], nLine); zero (ap[j], nLine); len[j] = fb[j] = d[j] = 0; }
        zero (pl, nPre); zero (pr, nPre);
    }

    // low cut in front of the effect, 12 dB per octave; f = 0 is off
    void lowCut (double f, float* L, float* R, int n)
    {
        const double to = std::log (f != 0 ? f : 10);
        if (f == 0 && (lc == 0 || lc < std::log (11.0))) { lc = 0; return; }
        if (lc == 0) std::memset (ls, 0, sizeof ls);
        lc = lc != 0 ? lc + (to - lc) * (1 - std::exp (-n / (.02 * sr))) : to;
        svfRun (highPass (std::exp (lc), .7071, sr), ls, L, R, 0, n);
    }

    const FxParams& current()
    {
        if (want.type == type || ! hasLast) last = want;
        hasLast = true;
        return last;
    }

    // One delay in mono whose repeats go left, right, left ...: spread 0 keeps them in the middle, 1 puts them hard left and right.
    // The stereo delay keeps both sides apart, and spread makes the left repeat earlier and the right one later, by up to 12 % each.
    double delay (const float* L, const float* R, float* oL, float* oR, int n, double g0)
    {
        const auto& p = current();
        const bool wide = type == FxType::sdelay;
        const int m = mask;
        const double spr = p.spread;
        const double tT = clampd (p.time * sr * (wide ? 1 - .12 * spr : 1), 32, m - 8),
                     tU = clampd ((wide && p.right != 0 ? p.right : p.time) * sr * (wide ? 1 + .12 * spr : 1), 32, m - 8);
        if (first) { T = T2 = tT; U = U2 = tU; xf = 0; sp = spr; first = false; }
        // tone only darkens: 1 leaves the repeats as they are
        const double kl = 1 - std::exp (-kTau * std::min (.45 * sr, p.tone < 1 ? 300 * std::pow (15400.0 / 300, p.tone) : 16000) / sr),
                     kh = 1 - std::exp (-kTau * 30 / sr);
        sp += (spr - sp) * (1 - std::exp (-n / (.03 * sr)));
        const double an = (1 + (wide ? 0 : sp)) * kPi / 4, ne1 = kSqrt2 * std::sin (an), fa1 = std::max (0.0, kSqrt2 * std::cos (an));
        double ne = hasPan ? nearG : ne1, fa = hasPan ? farG : fa1;
        const double dn = (ne1 - ne) / n, df = (fa1 - fa) / n;
        nearG = ne1; farG = fa1; hasPan = true;
        const double xs = 1 / (kCross * sr), dg = (g - g0) / n;
        const auto rd = [m] (const std::vector<float>& x, double r) { const double ri = std::floor (r), f = r - ri; const auto i = (long long) ri; return x[(size_t) (i & m)] * (1 - f) + x[(size_t) ((i + 1) & m)] * f; };
        double gg = g0, pk = 0, lpl = lp[0], lpr = lp[1], hl = hp[0], hr = hp[1];
        for (int i = 0; i < n; ++i)
        {
            const double dw = (double) w; double a = rd (bl, dw - T), b = rd (br, dw - U);
            // a new time comes in by a short crossfade: gliding to it would bend the pitch of all repeats
            if (xf > 0) { a += (rd (bl, dw - T2) - a) * xf; b += (rd (br, dw - U2) - b) * xf; xf += xs; if (xf >= 1) { xf = 0; T = T2; U = U2; } }
            else if (T != tT || U != tU) { T2 = tT; U2 = tU; xf = xs; }
            lpl += (a - lpl) * kl; lpr += (b - lpr) * kl; hl += (lpl - hl) * kh; hr += (lpr - hr) * kh;
            a = lpl - hl; b = lpr - hr;
            if (wide) { bl[(size_t) (w & m)] = (float) (L[i] + a * p.fb); br[(size_t) (w & m)] = (float) (R[i] + b * p.fb); }
            else { bl[(size_t) (w & m)] = (float) (((double) L[i] + R[i]) * .5 + b * p.fb); br[(size_t) (w & m)] = (float) (a * p.fb); }
            ++w; gg += dg;
            double x = a, y = b;
            if (! wide) { ne += dn; fa += df; x = a * ne + b * fa; y = a * fa + b * ne; }
            oL[i] = (float) (oL[i] + x * gg); oR[i] = (float) (oR[i] + y * gg);
            const double z = std::abs (a) + std::abs (b); if (z > pk) pk = z;
        }
        lp[0] = lpl; lp[1] = lpr; hp[0] = hl; hp[1] = hr;
        return pk;
    }

    // 4-point interpolation: a straight line between two samples would dull the sound as the delay moves
    double at (const std::vector<float>& b, double r) const
    {
        const double fi = std::floor (r), f = r - fi; const long long i = (long long) fi; const int m = mask;
        const double A = b[(size_t) ((i - 1) & m)], B = b[(size_t) (i & m)], C = b[(size_t) ((i + 1) & m)], E = b[(size_t) ((i + 2) & m)];
        return ((.5 * (E - A) + 1.5 * (B - C)) * f + (A - 2.5 * B + 2 * C - .5 * E)) * f * f + .5 * (C - A) * f + B;
    }

    // Chorus, phaser or flanger. The strip itself stays in the mix, so what comes back here is only the moving part.
    // Chorus: three voices, left, middle and right, a third of a turn apart. Flanger: one short delay per side. Phaser: six stages per side.
    double modulation (const float* L, const float* R, float* oL, float* oR, int n, double g0)
    {
        const auto& p = current();
        // a new mode comes in once the old one and its feedback have faded out
        if (mode != p.mode && g < .001) { mode = p.mode; std::memset (aps, 0, sizeof aps); hasDep = false; mfb = 0; }
        static const double fbMax[3] { .5, .85, .92 };
        const double D = p.depth * (mode == 0 ? std::min (.0045, .03 / (kTau * p.rate)) : std::min (1.0, 1.5 / p.rate)),
                     F = mode == p.mode ? p.fb * fbMax[(int) clampd (mode, 0, 2)] : 0;
        if (first) { hasDep = false; mfb = F; first = false; }
        if (! hasDep) { dep = D; hasDep = true; }
        const int m = mask;
        const double kt = 1 - std::exp (-1 / (.03 * sr)), kl = p.tone < 1 ? 1 - std::exp (-kTau * std::min (.45 * sr, 500 * std::pow (36, p.tone)) / sr) : 1,
                     kh = 1 - std::exp (-kTau * 80 / sr), dp = p.rate / sr, dg = (g - g0) / n;
        double gg = g0, pk = 0, lpl = lp[0], lpr = lp[1], hl = hp[0], hr = hp[1];
        for (int i = 0; i < n; ++i)
        {
            dep += (D - dep) * kt; mfb += (F - mfb) * kt; ph += dp; gg += dg;
            hl += (fl - hl) * kh; hr += (fr - hr) * kh;
            const double x = L[i] + (fl - hl) * mfb, y = R[i] + (fr - hr) * mfb;
            double a, b;
            bl[(size_t) (w & m)] = (float) x; br[(size_t) (w & m)] = (float) y;
            const auto lfo = [this] (double s) { return std::sin (kTau * (ph + s)); };
            if (mode == 1)
            {
                const auto f = [&] (double s) { const double q = std::tan (kPi * std::min (.4, 750 * std::pow (4.5, dep * lfo (s)) / sr)); return (q - 1) / (q + 1); };
                const double c = f (0), e = f (.2);
                a = x; b = y;
                for (int j = 0; j < 6; ++j)
                {
                    double z = aps[j]; const double u = a - c * z; a = c * u + z; aps[j] = u;
                    z = aps[j + 6]; const double v = b - e * z; b = e * v + z; aps[j + 6] = v;
                }
                fl = a; fr = b;
                const double k = std::sqrt (1 - mfb * mfb); a *= k; b *= k;
            }
            else if (mode == 2)
            {
                const auto t = [&] (double s) { return (double) w - std::max (3.0, .0019 * std::pow (3.75, dep * lfo (s)) * sr); };
                a = fl = at (bl, t (0)); b = fr = at (br, t (.25));
                const double k = std::sqrt (1 - mfb * mfb); a *= k; b *= k;
            }
            else
            {
                const auto t = [&] (double o, double s) { return (double) w - (o + dep * lfo (s)) * sr; };
                const double q = t (.0135, 1.0 / 3), c = .55 * .5 * (at (bl, q) + at (br, q));
                fl = at (bl, t (.0105, 0)); fr = at (br, t (.0165, 2.0 / 3));
                a = .8 * fl + c; b = .8 * fr + c;
            }
            ++w; lpl += (a - lpl) * kl; lpr += (b - lpr) * kl;
            oL[i] = (float) (oL[i] + lpl * gg); oR[i] = (float) (oR[i] + lpr * gg);
            const double z = std::abs (a) + std::abs (b); if (z > pk) pk = z;
        }
        ph = std::fmod (ph, 1.0); lp[0] = lpl; lp[1] = lpr; hp[0] = hl; hp[1] = hr;
        return pk;
    }

    struct Rev { double l[8], s[2], pre[2], ap[4], ag, damp, cut, er, mod, gain; };
    static const Rev& rev (FxType t)
    {
        static const Rev room  { { 11.3, 13.7, 16.9, 19.1, 23.3, 27.1, 29.9, 34.3 }, { .35, 1.1 }, { 1, 9 }, { 2.3, 3.7, 5.3, 7.9 }, .55, 6500, 60, .55, 0, .46 },
                         hall  { { 37.1, 43.7, 51.1, 58.9, 66.3, 73.7, 82.1, 89.9 }, { .45, .95 }, { 8, 38 }, { 5.1, 8.3, 12.7, 17.9 }, .62, 5200, 70, .12, .22, .62 },
                         plate { { 14.3, 18.1, 21.7, 26.3, 30.1, 35.9, 40.7, 46.3 }, { .5, .9 }, { 0, 1 }, { 3.1, 4.9, 7.3, 10.7 }, .7, 12000, 130, 0, .12, .5 };
        return t == FxType::hall ? hall : t == FxType::plate ? plate : room;
    }

    // an 8-line feedback network
    double reverb (const float* L, const float* R, float* oL, float* oR, int n, double g0)
    {
        static const double ER[6][3] { { 4.3, .8, .2 }, { 7.9, .15, .75 }, { 12.7, .6, .35 }, { 18.1, .3, .55 }, { 24.9, .45, .2 }, { 31.7, .15, .4 } };
        const auto& c = rev (type); const auto& p = current();
        const double ms = sr / 1000; const int m = mask, q = pm;
        const double sc = c.s[0] + c.s[1] * p.size, tone = p.tone, T60 = p.decay * 1.2, ag = c.ag;
        const double pre = (c.pre[0] + (c.pre[1] - c.pre[0]) * p.size) * ms + p.pre * sr;
        if (first) { preN = pre2 = pre; for (int j = 0; j < 8; ++j) len[j] = len2[j] = c.l[j] * sc * ms; first = false; }
        // a new SIZE or PRE-DELAY crosses over, as in the delay: nothing in the tail is bent
        if (xf == 0 && (preN != pre || len[0] != c.l[0] * sc * ms)) { pre2 = pre; for (int j = 0; j < 8; ++j) len2[j] = c.l[j] * sc * ms; xf = 1e-9; }
        const double xs = 1 / (kCross * sr);
        const double kd = 1 - std::exp (-kTau * std::min (.45 * sr, c.damp * std::pow (5, (tone - .5) * 2)) / sr),
                     kl = 1 - std::exp (-kTau * std::min (.45 * sr, tone < .5 ? 1200 * std::pow (15, tone * 2) : 18000) / sr),
                     kh = 1 - std::exp (-kTau * c.cut * p.thin / sr);
        const double wet = c.gain * std::pow (T60, -.3), dg = (g - g0) / n, dp = kTau * .7 / sr;
        long long k[8], er[6];
        for (int j = 0; j < 8; ++j) fb[j] = p10 (-3 * len[j] / (T60 * sr));
        for (int j = 0; j < 8; ++j) k[j] = (long long) std::max (1.0, jsRound (c.ap[j >> 1] * ms * (j & 1 ? 1.09 : 1) * (.7 + .5 * p.size)));
        for (int e = 0; e < 6; ++e) er[e] = (long long) jsRound (ER[e][0] * sc * ms);
        double gg = g0, pk = 0, lpl = lp[0], lpr = lp[1], hl = hp[0], hr = hp[1];
        for (int i = 0; i < n; ++i)
        {
            pl[(size_t) (w & q)] = L[i]; pr[(size_t) (w & q)] = R[i];
            if (xf > 0 && (xf += xs) >= 1) { xf = 0; preN = pre2; std::memcpy (len, len2, sizeof len); for (int j = 0; j < 8; ++j) fb[j] = p10 (-3 * len[j] / (T60 * sr)); }
            const long long pi = w - (long long) jsRound (preN);
            double a = pl[(size_t) (pi & q)], b = pr[(size_t) (pi & q)], ea = 0, eb = 0;
            if (xf > 0) { const auto o = (size_t) ((w - (long long) jsRound (pre2)) & q); a += (pl[o] - a) * xf; b += (pr[o] - b) * xf; }
            if (c.er != 0)
                for (int e = 0; e < 6; ++e)
                {
                    const auto o = (size_t) ((pi - er[e]) & q);
                    const double x = (double) pl[o] + pr[o]; ea += x * ER[e][1]; eb += x * ER[e][2];
                }
            for (int j = 0; j < 8; j += 2)
            {
                double z = ap[j][(size_t) ((w - k[j]) & m)], y = a + z * ag; ap[j][(size_t) (w & m)] = (float) y; a = z - y * ag;
                z = ap[j + 1][(size_t) ((w - k[j + 1]) & m)]; y = b + z * ag; ap[j + 1][(size_t) (w & m)] = (float) y; b = z - y * ag;
            }
            ph += dp;
            const double mo = c.mod != 0 ? c.mod * ms * std::sin (ph) : 0;
            double sum = 0, sl = 0, s2 = 0;
            for (int j = 0; j < 8; ++j)
            {
                const double sway = j == 2 || j == 7 ? mo : j == 5 ? -mo : 0;
                const auto rd = [&] (double l) { const double r = (double) w - l - sway, ri = std::floor (r), f = r - ri; const auto o = (long long) ri; return line[j][(size_t) (o & m)] * (1 - f) + line[j][(size_t) ((o + 1) & m)] * f; };
                double x = rd (len[j]); if (xf > 0) x += (rd (len2[j]) - x) * xf;
                d[j] += (x * fb[j] - d[j]) * kd; sum += d[j];
                const double s = j & 2 ? -x : x; if (j & 1) s2 += s; else sl += s;
            }
            sum *= .25;
            for (int j = 0; j < 8; ++j) line[j][(size_t) (w & m)] = (float) (d[j] - sum + (j & 1 ? b : a) * (j & 4 ? -.5 : .5));
            ++w; a = sl + ea * c.er; b = s2 + eb * c.er;
            lpl += (a - lpl) * kl; lpr += (b - lpr) * kl; hl += (lpl - hl) * kh; hr += (lpr - hr) * kh;
            gg += dg; a = (lpl - hl) * wet; b = (lpr - hr) * wet;
            oL[i] = (float) (oL[i] + a * gg); oR[i] = (float) (oR[i] + b * gg);
            const double z = std::abs (a) + std::abs (b); if (z > pk) pk = z;
        }
        if (ph > kTau) ph -= kTau;
        lp[0] = lpl; lp[1] = lpr; hp[0] = hl; hp[1] = hr;
        return pk;
    }
};
} // namespace gab
