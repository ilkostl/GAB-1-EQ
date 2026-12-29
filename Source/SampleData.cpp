#include "SampleData.h"
#include <cstdint>
#include <functional>
#include <numeric>

namespace gab
{
//======================================================================================================================
// Carried over from host.js of the web app: study(), character(), builtIn(), pairOf()

static void fft (std::vector<double>& re, std::vector<double>& im)
{
    const int n = (int) re.size();
    for (int i = 1, j = 0; i < n; ++i)
    {
        int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b;
        if (i < j) { std::swap (re[(size_t) i], re[(size_t) j]); std::swap (im[(size_t) i], im[(size_t) j]); }
    }
    for (int s = 2; s <= n; s *= 2)
        for (int k = 0; k < s / 2; ++k)
        {
            const double c = std::cos (2 * kPi * k / s), d = -std::sin (2 * kPi * k / s);
            for (int i = k; i < n; i += s)
            {
                const auto a = (size_t) i, b = (size_t) (i + s / 2);
                const double x = re[b] * c - im[b] * d, y = re[b] * d + im[b] * c;
                re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y;
            }
        }
}

static double pole (double f, double sr) { return 1 - std::exp (-2 * kPi * std::min (f, sr * .45) / sr); }

static double wirePower (double f, double lo, double hi, double sr)
{
    const double a = pole (lo, sr), b = pole (hi, sr), c = 2 - 2 * std::cos (2 * kPi * f / sr), l = b * b / (b * b + (1 - b) * c);
    return l * l * (1 - a) * (1 - a) * c / (a * a + (1 - a) * c);
}

static Character character (const std::function<double (int)>& m, int n, int on, double f0, double sr)
{
    // decay: a straight line through the level in dB, 10 ms at a time, from 20 ms after the hit down to 35 dB below it
    const int F = (int) jsRound (.01 * sr);
    std::vector<double> lo, hi;
    const double k = 1 - std::exp (-2 * kPi * 1000 / sr);
    double y = 0, y2 = 0;
    for (int i = on; i + F <= n && lo.size() < 400; i += F)
    {
        double a = 0, b = 0;
        for (int j = 0; j < F; ++j) { const double v = m (i + j); y += (v - y) * k; y2 += (y - y2) * k; a += y2 * y2; b += (v - y) * (v - y); }
        lo.push_back (10 * std::log10 (a / F + 1e-14)); hi.push_back (10 * std::log10 (b / F + 1e-14));
    }
    const auto t60 = [] (const std::vector<double>& e, double d)
    {
        if (e.size() < 3) return d;
        const double* s = e.data() + 2; const int len = (int) e.size() - 2;
        double top = -1e300; for (int i = 0; i < std::min (4, len); ++i) top = std::max (top, s[i]);
        int c = len; for (int i = 0; i < len; ++i) if (s[i] < top - 35) { c = i; break; }
        if (c < 4 || top < -100) return d;
        double X = 0, Y = 0, Q = 0, W = 0;
        for (int i = 0; i < c; ++i) { X += i; Y += s[i]; Q += (double) i * i; W += i * s[i]; }
        const double g = (c * W - X * Y) / (c * Q - X * X);
        return g < -.02 ? std::min (6.0, -.6 / g) : 6.0;
    };
    // average spectrum of 10 to 200 ms after the hit
    const int N = 4096; std::vector<double> P (N / 2);
    const int a0 = on + (int) jsRound (.01 * sr), a1 = std::min (n, on + (int) jsRound (.2 * sr));
    for (int a = a0; a == a0 || a + N / 2 < a1; a += N / 2)
    {
        std::vector<double> re (N), im (N);
        for (int i = 0; i < N && a + i < n; ++i) re[(size_t) i] = m (a + i) * (.5 - .5 * std::cos (2 * kPi * i / N));
        fft (re, im);
        for (size_t i = 1; i < N / 2; ++i) P[i] += re[i] * re[i] + im[i] * im[i];
    }
    const double hz = sr / N;
    const auto near_ = [&] (double f)
    {
        double p = 0;
        for (int i = std::max (1, (int) std::floor (f * .9 / hz)); i <= (int) std::ceil (f * 1.1 / hz) && i < N / 2; ++i) p = std::max (p, P[(size_t) i]);
        return std::sqrt (p);
    };
    Character c;
    double b = near_ (f0); if (b == 0) b = 1;
    const double ov[3] { 1.59, 2.14, 2.65 };
    for (int i = 0; i < 3; ++i) c.o[i] = std::min (1.2, near_ (f0 * ov[i]) / b);
    // the noise part: everything above 800 Hz
    const int i0 = (int) std::ceil (800 / hz);
    double all = 0, up = 0, cen = 0;
    for (int i = 1; i < N / 2; ++i) { const double p = P[(size_t) i]; all += p; if (i >= i0) { up += p; cen += p * i * hz; } }
    double cc = 0; int i = i0; while (i < N / 2 - 1 && (cc += P[(size_t) i]) < up * .1) ++i;
    const double low = std::min (5000.0, std::max (300.0, i * hz * .7));
    cen = up > 0 ? cen / up : 4000;
    // the top of the wire noise is set so that its brightness (average frequency) equals the sample's
    double u = 500, v = sr * .45;
    for (int q = 0; q < 14; ++q)
    {
        const double h = std::sqrt (u * v); double s = 0, w = 0;
        for (double f = 800; f < sr / 2; f += 100) { const double p = wirePower (f, low, h, sr); s += p; w += p * f; }
        if (w / s < cen) u = h; else v = h;
    }
    c.t = t60 (lo, 1.2); c.tw = t60 (hi, .8); c.lo = low; c.hi = u; c.noise = all > 0 ? up / all : 0;
    return c;
}

void study (Sample& x, double sr)
{
    const int n = x.n = (int) x.l.size(); const auto& l = x.l; const auto& r = x.r;
    const std::function<double (int)> m = [&] (int i) { return r.empty() ? (double) l[(size_t) i] : ((double) l[(size_t) i] + r[(size_t) i]) * .5; };
    double pk = 0; for (float v : l) pk = std::max (pk, std::abs ((double) v));
    // where the hit starts to be loud: used by the attack knob and to line up blended samples
    int st = 0; while (st < n && std::abs ((double) l[(size_t) st]) < pk * .02) ++st;
    const int end = std::min (n, st + (int) jsRound (.1 * sr));
    double top = 0; for (int i = st; i < end; ++i) top = std::max (top, std::abs ((double) l[(size_t) i]));
    int on = st; while (on < end && std::abs ((double) l[(size_t) on]) < top * .5) ++on;
    if (on >= n) on = 0;
    // strongest low tone, for the Ring knob
    double f0 = 180, best = 0;
    const int a = std::min (n, on + (int) jsRound (.02 * sr)), len = std::min (n - a, (int) jsRound (.2 * sr));
    if (len > 2000)
        for (int k = 0; k < 56; ++k)
        {
            const double f = 55 * p10 (k / 55.0), w = 2 * kPi * f * 6 / sr; double re = 0, im = 0;
            for (int i = 0, j = 0; i < len; i += 6, ++j) { const double v = m (a + i) * (1 - (double) i / len); re += v * std::cos (w * j); im += v * std::sin (w * j); }
            const double p = re * re + im * im; if (p > best) { best = p; f0 = f; }
        }
    x.on = on; x.f0 = f0; x.pk = pk; x.rg = character (m, n, on, f0, sr); x.hasCharacter = true;
    x.top = pk; for (float v : r) x.top = std::max (x.top, std::abs ((double) v));

    // for LOOP SUSTAIN: the picture of the sample, and the part of it that sounds steadily (between coming up to 3 dB below its loudest and falling 10 dB below)
    constexpr int wn = 300; x.wave.assign (wn, 0); float ev[wn]; double sm[wn], tp = 0;
    for (int k = 0; k < wn; ++k)
    {
        const int a0 = (int) ((int64_t) k * n / wn), b0 = std::max (a0 + 1, (int) ((int64_t) (k + 1) * n / wn)), q = std::max (1, (b0 - a0) >> 9); double p = 0, e = 0; int c = 0;
        for (int i = a0; i < b0 && i < n; i += q) { const double v = std::abs (m (i)); if (v > p) p = v; e += v * v; ++c; }
        x.wave[(size_t) k] = (float) p; ev[k] = (float) std::sqrt (e / c);
    }
    for (int k = 0; k < wn; ++k) { double s = 0; int c = 0; for (int j = std::max (0, k - 4); j <= std::min (wn - 1, k + 4); ++j) { s += ev[j]; ++c; } sm[k] = (double) (float) (s / c); tp = std::max (tp, sm[k]); }
    int s0 = -1; for (int k = 0; k < wn && s0 < 0; ++k) if (sm[k] >= tp * .7) s0 = k;
    int s1 = wn - 1; while (s1 > s0 && s1 >= 0 && sm[s1] < tp * .316) --s1;
    x.al[0] = (s0 + .3 * (s1 - s0)) / wn; x.al[1] = (s1 - .08 * (s1 - s0)) / wn; bandEnv (x, sr);
}

void bandEnv (Sample& x, double sr)
{
    const int n = (int) x.l.size(), N = (n + LG - 1) / LG; const double k = 1 - std::exp (-kTau * LSPLIT / sr); const float *l = x.l.data(), *r = x.r.data(); double a = 0, b = 0;
    for (auto& e : x.be) e.assign ((size_t) N, 0);
    for (int g = 0, i = 0; g < N; ++g)
    {
        double u = 0, v = 0; const int t = std::min (n, i + LG), c = t - i;
        for (; i < t; ++i) { a += (l[i] - a) * k; double h = l[i] - a; u += a * a; v += h * h; if (r != nullptr) { b += (r[i] - b) * k; h = r[i] - b; u += b * b; v += h * h; } }
        x.be[0][(size_t) g] = (float) (u / c); x.be[1][(size_t) g] = (float) (v / c);
    }
    x.loopSpace();
}

void Sample::loopSpace() { const auto k = l.size() / LG + 8; for (auto& p : loops) { p.gl.assign (k, 0); p.gh.assign (k, 0); } loopTmp.assign (2 * k, 0); }

//======================================================================================================================
static bool sameLoop (const PadLoop& p, const HoldParams& h, bool rev)
{
    return p.made && p.rev == rev && p.key.automatic == h.automatic && p.key.x == h.x && p.key.m == h.m && (h.automatic || (p.key.a == h.a && p.key.b == h.b));
}
bool padLoopReady (const Sample& x, const HoldParams& h) { for (const auto& p : x.loops) if (sameLoop (p, h, false)) return true; return x.loopTmp.empty(); }

PadLoop* padLoop (const Sample& x, const HoldParams& h, bool rev, double sr)
{
    PadLoop* o = nullptr;
    for (auto& p : x.loops) if (sameLoop (p, h, rev)) { p.age = ++x.loopAge; return &p; }
    for (auto& p : x.loops) if (p.users == 0 && (o == nullptr || p.age < o->age)) o = &p;
    if (o == nullptr) { o = &x.loops[0]; for (auto& p : x.loops) if (p.age < o->age) o = &p; } // four settings sound at once: the oldest gives way
    o->key = h; o->made = true; o->ok = false; o->rev = rev; o->age = ++x.loopAge; if (x.loopTmp.empty()) return o;

    const int n = x.n, step = rev ? -1 : 1; const float *l = x.l.data(), *r = x.r.empty() ? l : x.r.data(); if (rev) { l += n - 1; r += n - 1; }
    const double a = h.automatic ? x.al[0] : h.a, b = h.automatic ? x.al[1] : h.b, ma = h.m; const auto cl = [] (double v, double p, double q) { return clampd (v, p, q); };
    const int ls = (int) jsRound (cl (a, 0, .98) * n); int le = (int) jsRound (cl (std::max (b, a + .01), 0, 1) * (n - 3)); le = std::max (le, std::min (n - 3, ls + (int) jsRound (.05 * sr)));
    if (le - ls < .02 * sr) return o;
    const int W = std::min ({ (int) jsRound (.09 * sr), ls, le - ls }), M = std::min ((int) jsRound (.03 * sr), (le - ls) >> 2), st = std::max (1, W >> 7);
    const auto m = [=] (int i) { return (double) l[(std::ptrdiff_t) i * step] + r[(std::ptrdiff_t) i * step]; };
    // how alike the stretch before the end and the stretch before the start are, for an end moved by d
    const auto like = [&] (int d, int s) { double p = 0, q = 0, c = 0; for (int i = 1; i <= W; i += s) { const double u = m (le + d - i), v = m (ls - i); p += u * u; q += v * v; c += u * v; } return c / std::sqrt (p * q + 1e-20); };
    double best = -2; int D = 0;
    if (W > 16)
    {
        for (int d = -M; d <= 0; d += 3) { const double c = like (d, st); if (c > best) { best = c; D = d; } }
        const int c0 = D; for (int d = std::max (-M, c0 - 3); d <= std::min (0, c0 + 3); ++d) { const double c = like (d, st); if (c > best) { best = c; D = d; } }
    }
    le += D; const double X = std::max (1.0, std::min ({ jsRound (h.x * (le - ls)), (double) ls, (double) (le - ls) }));
    // the level around each point, over about a third of a second, or less in a short loop
    const int g0 = (int) std::floor ((ls - X) / LG), N = (le + LG - 1) / LG - g0 + 2, w = std::max (1, (int) std::min (jsRound (.17 * sr / LG), jsRound ((le - ls) / (double) LG / 4)));
    if ((size_t) N > o->gl.size() || (size_t) N * 2 > x.loopTmp.size()) return o;
    double *lo = x.loopTmp.data(), *hi = lo + N; auto *gl = o->gl.data(), *gh = o->gh.data();
    for (int t = 0; t < 2; ++t)
    {
        const auto& e = x.be[t]; double* to = t ? hi : lo;
        for (int i = 0; i < N; ++i) { double s = 0, c = 0; for (int d = -w; d <= w; ++d) { const int g = g0 + i + d; if (g < 0 || g >= (int) e.size()) continue; const double k = 1 - std::abs (d) / (w + 1.0); s += e[(size_t) g] * k; c += k; } to[i] = 10 * std::log10 (s / (c != 0 ? c : 1) + 1e-12); }
    }
    const auto at = [&] (const auto* L, double p) { const double q = clampd (p / LG - .5 - g0, 0, N - 1.001); const int i = (int) q; return L[i] + ((double) L[i + 1] - L[i]) * (q - i); };
    const double l0 = at (lo, ls), h0 = at (hi, ls);
    for (int i = 0; i < N; ++i) { const double u = clampd (l0 - lo[i], -24, 24), v = clampd (h0 - hi[i], -24, 24); gl[i] = (float) p10 (u * ma / 20); gh[i] = (float) p10 (clampd (v, u - 12, u + 12) * ma / 20); }
    // exactly 1 where the loop starts, so that nothing jumps when a note gets there
    const double u = at (gl, ls), v = at (gh, ls); for (int i = 0; i < N; ++i) { gl[i] = (float) (gl[i] / u); gh[i] = (float) (gh[i] / v); }
    // how fast the sample fades by itself, in dB for each of its samples: a straight line through the level of the loop
    const auto fall = [&] (const double* L)
    {
        const int p = std::max (0, ls / LG - g0), q = std::min (N - 1, le / LG - g0), c = q - p + 1; if (c < 4) return 0.0; double sx = 0, sy = 0, xx = 0, xy = 0;
        for (int i = p; i <= q; ++i) { sx += i; sy += L[i]; xx += (double) i * i; xy += i * L[i]; }
        return std::max (0.0, -(c * xy - sx * sy) / (c * xx - sx * sx) / LG);
    };
    o->ma = ma; o->ls = ls; o->le = le; o->X = X; o->c = clampd (best, 0, 1); o->g0 = g0; o->n = N; o->fl = fall (lo); o->fh = fall (hi); o->ok = true; return o;
}

Pair pairOf (const Sample& A, const Sample& B, double sr)
{
    const auto head = [sr] (const Sample& s) { return std::min (s.n, (int) jsRound (.2 * sr)); };
    const auto at = [] (const Sample& s, int len, int i) -> double
    {
        // like the web app, the first 200 ms are kept in single precision
        return i < 0 || i >= len ? 0 : (double) (float) (s.r.empty() ? (double) s.l[(size_t) i] : ((double) s.l[(size_t) i] + s.r[(size_t) i]) * .5);
    };
    const int ha = head (A), hb = head (B), Ao = (int) A.on, Bo = (int) B.on;
    const int w = (int) jsRound (.009 * sr), pre = (int) jsRound (.001 * sr), rg = (int) jsRound (.0015 * sr), base = Bo - Ao;
    double best = 0; int lag = base; double inv = 1;
    for (int d = -rg; d <= rg; ++d)
    {
        double s = 0; for (int i = -pre; i < w; ++i) s += at (A, ha, Ao + i) * at (B, hb, Bo + i + d);
        if (std::abs (s) > best) { best = std::abs (s); lag = base + d; inv = s < 0 ? -1 : 1; }
    }
    Pair p; p.lag = lag; p.inv = inv; p.has = true;
    for (int i = Ao; i < ha; ++i) { const double a = at (A, ha, i), q = inv * at (B, hb, Bo + i - Ao + lag - base); p.aa += a * a; p.bb += q * q; p.ab += a * q; }
    return p;
}

//======================================================================================================================
std::vector<float> builtIn (const std::string& k, double sr)
{
    int32_t h = 7; for (char c : k) h = (int32_t) ((uint32_t) h * 31u + (uint32_t) (unsigned char) c);
    uint32_t seed = (uint32_t) h; if (seed == 0) seed = 1;
    const auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed / 2147483648.0 - 1; };
    std::string part[3]; { size_t p = 0; for (auto& s : part) { const auto q = k.find ('.', p); s = k.substr (p, q == std::string::npos ? q : q - p); if (q == std::string::npos) break; p = q + 1; } }
    const auto& nm = part[0]; const auto& v = part[1]; const bool hard = v != "s";
    using Fn = std::function<double (double)>;
    const auto mk = [sr] (double t, const Fn& f)
    {
        const int n = (int) jsRound (t * sr); std::vector<float> o ((size_t) n); double p = 0;
        for (int i = 0; i < n; ++i) { o[(size_t) i] = (float) f (i / sr); p = std::max (p, std::abs ((double) o[(size_t) i])); }
        const double g = .8 / p; const int fd = (int) jsRound (.02 * sr);
        for (int i = 0; i < n; ++i) o[(size_t) i] = (float) (o[(size_t) i] * (g * (i > n - fd ? (double) (n - i) / fd : 1)));
        return o;
    };
    const auto lp = [sr] (double f) -> Fn { double y = 0; const double c = 1 - std::exp (-2 * kPi * f / sr); return [y, c] (double x) mutable { return y += (x - y) * c; }; };
    const auto hp = [&lp] (double f) -> Fn { return [l = lp (f)] (double x) { return x - l (x); }; };
    const auto sine = [] (double x) { return std::sin (2 * kPi * x); };
    const auto ex = [] (double x) { return std::exp (x); };
    const auto sweep = [sr, sine] (double f0, double f1, double d) -> Fn { double p = 0; return [=] (double t) mutable { p += (f1 + (f0 - f1) * std::exp (-t / d)) / sr; return sine (p); }; };
    static const double metal[8] { 1, 1.342, 1.231, 1.655, 1.946, 2.484, 2.93, 3.41 };
    const auto cy = [&] (double base, double dec, double t0)
    {
        auto h1 = hp (6500), h2 = hp (5200); double ph[8]; for (auto& p : ph) p = rnd();
        return mk (t0, [&, base, dec] (double t)
        {
            double s = 0; for (int j = 0; j < 8; ++j) { ph[j] += base * metal[j] / sr; s += std::fmod (ph[j], 1.0) < .5 ? 1 : -1; }
            return h2 (h1 (s * .09 + rnd() * .5)) * (std::exp (-t / dec) * .75 + std::exp (-t / (dec * .2)) * .45) * std::min (1.0, t / .0006);
        });
    };
    if (nm == "kick")
    {
        auto s = sweep (hard ? 190 : 140, 49, .028), b = lp (hard ? 5200 : 1800);
        return mk (.55, [&] (double t) { const double x = std::tanh (s (t) * (hard ? 1.7 : 1.1)) * ex (-t / .16); return x + b (rnd()) * ex (-t / .006) * (hard ? .9 : .25); });
    }
    if (nm == "snare")
    {
        const double d = v == "i" ? 1.02 : 1;
        auto a = sweep (260 * d, 188 * d, .02), b = sweep (420 * d, 332 * d, .015), h1 = hp (hard ? 1500 : 1100), l = lp (hard ? 11000 : 6000);
        return mk (.42, [&] (double t)
        {
            const double p = a (t) * ex (-t / .085), q = .55 * b (t) * ex (-t / .05);
            return (p + q) * .75 + l (h1 (rnd())) * (ex (-t / .11) * .75 + ex (-t / .012) * .7) * (hard ? 1.15 : .7);
        });
    }
    if (nm == "hhc") return cy (431, .035, .2);
    if (nm == "hho") return cy (431, .26, 1.1);
    if (nm == "crash")
    {
        auto c = cy (377, .75, 2.8); auto h1 = hp (2500);
        const auto e = mk (2.8, [&] (double t) { return h1 (rnd()) * ex (-t / .5) * std::min (1.0, t / .002); });
        for (size_t i = 0; i < c.size(); ++i) c[i] = (float) (c[i] * .6 + e[i] * .35);
        return c;
    }
    const double* T = nullptr; static const double t1[3] { 215, 158, .24 }, t2[3] { 178, 124, .29 }, t3[3] { 128, 86, .38 };
    if (nm == "tom1") T = t1; else if (nm == "tom2") T = t2; else if (nm == "floor") T = t3;
    if (T != nullptr)
    {
        auto s = sweep (T[0], T[1], .045), s2 = sweep (T[0] * 1.6, T[1] * 1.58, .03), b = lp (3800); const double D = T[2];
        return mk (D * 4.2, [&] (double t) { const double x = s (t) * ex (-t / D), y = .3 * s2 (t) * ex (-t / (D * .35)); return x + y + b (rnd()) * ex (-t / .009) * .7; });
    }
    const double r = part[2].empty() ? 60 : std::atof (part[2].c_str()), f = 440 * std::pow (2, (r - 69) / 12), dec = 2.6 * std::pow (2, (60 - r) / 30);
    return mk (std::min (5.0, dec * 2), [&] (double t)
    {
        const double m = sine (f * t), ti = sine (f * 14 * t) * (f * 14 < sr * .45 ? 1 : 0) * ex (-t / .09);
        return (sine (f * t + (hard ? .3 : .12) * m * ex (-t / (dec * .5))) + .22 * sine (f * t + (hard ? .12 : .05) * ti) + (hard ? .07 : .02) * ti) * ex (-t / dec) * std::min (1.0, t / .0012);
    });
}

//======================================================================================================================
// Windowed sinc, 48 zero crossings on each side, Kaiser window (about 110 dB). One filter per output phase where the two rates
// have a small common ratio (44.1 to 48 kHz: 160 phases), otherwise the nearest two of 2048 phases are blended.
static double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 60; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < s * 1e-17) break; } return s; }

std::vector<float> resample (const std::vector<float>& in, double from, double to)
{
    if (in.empty() || std::abs (from - to) < 1e-6) return in;
    const auto A = (int64_t) jsRound (from), B = (int64_t) jsRound (to), gd = std::gcd (A, B);
    const bool exact = std::abs (from - (double) A) < 1e-9 && std::abs (to - (double) B) < 1e-9 && B / gd <= 4096;
    const int64_t num = A / gd, den = B / gd; const int phases = exact ? (int) den : 2048;
    const double ratio = from / to, cut = std::min (1.0, to / from) * .97; // pass band up to 97 % of the lower Nyquist
    const int half = (int) std::ceil (48 / std::min (1.0, to / from)), taps = 2 * half; const double beta = 11, i0b = bessel0 (beta);
    std::vector<float> tab ((size_t) (phases + 1) * (size_t) taps);
    for (int p = 0; p <= phases; ++p)
    {
        double sum = 0; float* c = &tab[(size_t) p * (size_t) taps];
        for (int j = 0; j < taps; ++j)
        {
            const double x = j - half + 1 - (double) p / phases, u = x / half,
                         s = std::abs (x) < 1e-12 ? cut : std::sin (kPi * x * cut) / (kPi * x),
                         y = std::abs (u) >= 1 ? 0 : s * bessel0 (beta * std::sqrt (1 - u * u)) / i0b;
            c[j] = (float) y; sum += y;
        }
        for (int j = 0; j < taps; ++j) c[j] = (float) (c[j] / sum);
    }
    const auto n = (int64_t) in.size(), m = (int64_t) std::max (1.0, jsRound ((double) n / ratio));
    // silence before and after, so the filter can run over the ends
    std::vector<float> x ((size_t) (n + 2 * taps)); std::copy (in.begin(), in.end(), x.begin() + taps);
    std::vector<float> out ((size_t) m);
    const auto dot = [taps] (const float* a, const float* c)
    {
        float s[8] {}; int j = 0;
        for (; j + 8 <= taps; j += 8) for (int q = 0; q < 8; ++q) s[q] += a[j + q] * c[j + q];
        double t = 0; for (float q : s) t += q; for (; j < taps; ++j) t += (double) a[j] * c[j];
        return t;
    };
    for (int64_t i = 0; i < m; ++i)
    {
        int64_t ip; double y;
        if (exact)
        {
            const int64_t pos = i * num; ip = pos / den; if (ip >= n) break;
            y = dot (&x[(size_t) (ip - half + 1 + taps)], &tab[(size_t) (pos % den) * (size_t) taps]);
        }
        else
        {
            const double pos = (double) i * ratio; ip = (int64_t) pos; if (ip >= n) break;
            const double q = (pos - (double) ip) * phases; const auto p = (int64_t) q; const double f = q - (double) p; const float* a = &x[(size_t) (ip - half + 1 + taps)];
            y = dot (a, &tab[(size_t) p * (size_t) taps]) * (1 - f) + dot (a, &tab[(size_t) (p + 1) * (size_t) taps]) * f;
        }
        out[(size_t) i] = (float) y;
    }
    return out;
}
} // namespace gab
