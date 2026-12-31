#pragma once
// SHIMMER: the sound goes into a slowly drifting reverb, comes out an octave higher, then with the fifth above it and two octaves up as well,
// and is blurred by a second reverb. Line by line the same maths as engine.js of the web app (which got the reverb from GAB REVERB's Lush mode).
// Plain C++, no JUCE; it stands alone (Filters.h). All memory is taken in the constructors; run() never allocates.

#include "Filters.h"
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace gab
{
namespace shimmer
{
constexpr int kBlock = 128, kKeys = 512; // a key: a note, or 256 + a note of PAD HOLD
constexpr double kLn = 6.9078;

// One piece of memory for everything in a Glow, so that it can be wiped a little at a time while it is not in use
struct Arena
{
    std::vector<double> mem; size_t at = 0;
    void add (size_t doubles) { at += doubles; }
    void take() { mem.assign (at, 0.0); at = 0; }
    double* doubles (size_t n) { auto* p = mem.data() + at; at += n; return p; }
    float* floats (size_t n) { return reinterpret_cast<float*> (doubles ((n + 1) / 2)); }
};

inline int pow2 (double x) { return 1 << (int) std::ceil (std::log2 (x)); }

//======================================================================================================================
struct TankParams { double size, t60, pre, damp, mod, thin; };

class Tank
{
public:
    explicit Tank (double rate) : sr (rate), n (pow2 (rate * .17)), o (pow2 (rate * .1)) {}
    size_t need() const { return (size_t) n * 8 + (size_t) o; }
    void place (Arena& m) { for (int j = 0; j < 8; ++j) { line[j] = m.floats ((size_t) n); ap[j] = m.floats ((size_t) n); } pl = m.floats ((size_t) o); pr = m.floats ((size_t) o); }
    // the lines themselves are wiped from outside
    void clear() { std::memset (d, 0, sizeof d); w = 0; for (int j = 0; j < 8; ++j) { mp[j] = j * 2.399; wp[j] = j * 1.3; } hp[0] = hp[1] = 0; hasX = false; }
    // starts in step with another tank, so that the two can be put together later
    void like (const Tank& t) { w = t.w; std::memcpy (mp, t.mp, sizeof mp); std::memcpy (wp, t.wp, sizeof wp); std::memcpy (x, t.x, sizeof x); hasX = t.hasX; }
    // takes in what rings in another tank that runs in step with it; k: how loud its own part still is
    void add (const Tank& t, double k)
    {
        const auto z = [&] (float* a, const float* b, double ms, int m) { long long i = (long long) std::ceil (ms * sr / 1000) + 4; for (long long r = w - i; i >= 0; --i, ++r) a[r & m] = (float) (a[r & m] * k + b[r & m]); };
        for (int j = 0; j < 8; ++j) { z (line[j], t.line[j], 120, n - 1); z (ap[j], t.ap[j], 30, n - 1); d[j] = d[j] * k + t.d[j]; }
        z (pl, t.pl, 45, o - 1); z (pr, t.pr, 45, o - 1); for (int i = 0; i < 2; ++i) hp[i] = hp[i] * k + t.hp[i];
    }

    // replaces what is in oL, oR. pre in samples, damp in Hz
    void run (const TankParams& p, const float* L, const float* R, float* oL, float* oR, int len)
    {
        static const double ls[8] { 41.3, 47.9, 55.7, 63.1, 71.9, 79.3, 87.7, 97.1 }, as[4] { 5.9, 9.1, 13.9, 19.3 };
        const double ms = sr / 1000, sc = .5 + .9 * p.size, ag = .64, kd = 1 - std::exp (-kTau * std::min (.45 * sr, p.damp) / sr), kh = 1 - std::exp (-kTau * 70 * p.thin / sr), wet = .6 * std::pow (p.t60, -.3), depth = p.mod * 1.1 * ms, rate = .35 + .75 * p.mod;
        const int m = n - 1, q = o - 1; long long k[8]; double fb[8], x1[8];
        // every line drifts at its own speed, with a second slower drift on top. Worked out once a block, straight in between
        for (int j = 0; j < 8; ++j)
        {
            const double l = ls[j] * sc * ms; fb[j] = p10 (-3 * l / (p.t60 * sr)); k[j] = (long long) std::max (1.0, jsRound (as[j >> 1] * ms * (j & 1 ? 1.09 : 1) * (.7 + .5 * p.size)));
            mp[j] = std::fmod (mp[j] + kTau * rate * (.71 + .093 * j) * len / sr, kTau); wp[j] = std::fmod (wp[j] + kTau * (.11 + .017 * j) * len / sr, kTau);
            x1[j] = l + depth * (.75 * std::sin (mp[j]) + .25 * std::sin (wp[j]));
        }
        if (! hasX) std::memcpy (x, x1, sizeof x);
        const auto pre = (long long) jsRound (p.pre); double hl = hp[0], hr = hp[1];
        for (int i = 0; i < len; ++i)
        {
            const auto wm = w & m; const double dw = (double) w, u = (i + 1.0) / len; pl[w & q] = L[i]; pr[w & q] = R[i]; double a = pl[(w - pre) & q], b = pr[(w - pre) & q];
            for (int j = 0; j < 8; j += 2)
            {
                double z = ap[j][(w - k[j]) & m], y = a + z * ag; ap[j][wm] = (float) y; a = z - y * ag;
                z = ap[j + 1][(w - k[j + 1]) & m]; y = b + z * ag; ap[j + 1][wm] = (float) y; b = z - y * ag;
            }
            double sum = 0, sl = 0, s2 = 0;
            for (int j = 0; j < 8; ++j)
            {
                const double r = dw - (x[j] + (x1[j] - x[j]) * u), ri = std::floor (r), f = r - ri; const auto e = (long long) ri; const double v = line[j][e & m] * (1 - f) + line[j][(e + 1) & m] * f;
                d[j] += (v * fb[j] - d[j]) * kd; sum += d[j]; const double s = j & 2 ? -v : v; if (j & 1) s2 += s; else sl += s;
            }
            sum *= .25; for (int j = 0; j < 8; ++j) line[j][wm] = (float) (d[j] - sum + (j & 1 ? b : a) * (j & 4 ? -.5 : .5));
            ++w; hl += (sl - hl) * kh; hr += (s2 - hr) * kh; oL[i] = (float) ((sl - hl) * wet); oR[i] = (float) ((s2 - hr) * wet);
        }
        std::memcpy (x, x1, sizeof x); hasX = true; hp[0] = hl; hp[1] = hr;
    }

private:
    double sr; int n, o; float *line[8] {}, *ap[8] {}, *pl = nullptr, *pr = nullptr; double d[8] {}, mp[8] {}, wp[8] {}, hp[2] {}, x[8] {}; long long w = 0; bool hasX = false;
};

//======================================================================================================================
// The octave above, the fifth above that and two octaves up, exactly in tune. The spectrum of a stretch of sound is taken four times in that time.
// Every partial, a peak with what lies around it, is moved as a whole to its new place: by whole steps of the spectrum, and what is left over by
// turning its phase on from picture to picture. Both sides together, so that left and right keep their relation. The work is spread over two blocks.
// Two steps at a time, with the factors of each in a row, so that the inner loops take several values at once
struct Fourier
{
    explicit Fourier (int size) : N (size)
    {
        int q = 0; while ((1 << q) < N) ++q;
        for (int i = 0; i < N; ++i) { int x = i, y = 0; for (int k = 0; k < q; ++k) { y = y << 1 | (x & 1); x >>= 1; } if (i < y) { change.push_back (i); change.push_back (y); } }
        first = q & 1 ? 2 : 4;
        for (int h = first; h < N; h *= 4) for (int j : { 1, 2, 3 }) for (int half = 0; half < 2; ++half) for (int k = 0; k < h; ++k) w.push_back (half ? std::sin (kTau * k * j / (4.0 * h)) : std::cos (kTau * k * j / (4.0 * h)));
    }
    void run (double* __restrict a, double* __restrict b, bool inverse) const
    {
        for (size_t i = 0; i < change.size(); i += 2) { const int x = change[i], y = change[i + 1]; const double p = a[x], q = b[x]; a[x] = a[y]; b[x] = b[y]; a[y] = p; b[y] = q; }
        // the way back is the way there with the two halves changed over
        if (inverse) std::swap (a, b);
        if (first == 2) for (int i = 0; i < N; i += 2) { const double x = a[i + 1], y = b[i + 1]; a[i + 1] = a[i] - x; b[i + 1] = b[i] - y; a[i] += x; b[i] += y; }
        else for (int i = 0; i < N; i += 4)
        {
            const double p = a[i] + a[i + 1], q = b[i] + b[i + 1], r = a[i] - a[i + 1], s = b[i] - b[i + 1], t = a[i + 2] + a[i + 3], u = b[i + 2] + b[i + 3], v = a[i + 2] - a[i + 3], x = b[i + 2] - b[i + 3];
            a[i] = p + t; b[i] = q + u; a[i + 2] = p - t; b[i + 2] = q - u; a[i + 1] = r + x; b[i + 1] = s - v; a[i + 3] = r - x; b[i + 3] = s + v;
        }
        const double* f = w.data(); for (int h = first; h < N; h *= 4) { for (int i = 0; i < N; i += 4 * h) four (a + i, b + i, h, f); f += 6 * h; }
    }
    static void four (double* __restrict a, double* __restrict b, int h, const double* __restrict w)
    {
        // the second quarter is the odd half of the first half: after the reversed order it takes the factor with 2
        double *__restrict a1 = a + h, *__restrict b1 = b + h, *__restrict a2 = a + 2 * h, *__restrict b2 = b + 2 * h, *__restrict a3 = a + 3 * h, *__restrict b3 = b + 3 * h;
        const double *__restrict c1 = w, *__restrict s1 = w + h, *__restrict c2 = w + 2 * h, *__restrict s2 = w + 3 * h, *__restrict c3 = w + 4 * h, *__restrict s3 = w + 5 * h;
        for (int k = 0; k < h; ++k)
        {
            const double x1 = a1[k] * c2[k] + b1[k] * s2[k], y1 = b1[k] * c2[k] - a1[k] * s2[k], x2 = a2[k] * c1[k] + b2[k] * s1[k], y2 = b2[k] * c1[k] - a2[k] * s1[k], x3 = a3[k] * c3[k] + b3[k] * s3[k], y3 = b3[k] * c3[k] - a3[k] * s3[k];
            const double p = a[k] + x1, q = b[k] + y1, r = a[k] - x1, s = b[k] - y1, t = x2 + x3, u = y2 + y3, v = x2 - x3, z = y2 - y3;
            a[k] = p + t; b[k] = q + u; a2[k] = p - t; b2[k] = q - u; a1[k] = r + z; b1[k] = s - v; a3[k] = r - z; b3[k] = s + v;
        }
    }
    int N, first = 4; std::vector<double> w; std::vector<int> change; // change: pairs of places that swap

    // one for each length, for everybody. Not for the audio thread
    static std::shared_ptr<const Fourier> of (int size)
    {
        static std::mutex m; static std::map<int, std::shared_ptr<const Fourier>> all; const std::lock_guard<std::mutex> l (m);
        auto& f = all[size]; if (! f) f = std::make_shared<Fourier> (size); return f;
    }
};

constexpr int kLag = 7 * kBlock; // samples until a picture is heard, enough for three of them to take turns
constexpr double kSplit = 1017;  // Hz, between two notes; each partial belongs to one of the two halves

class Shifter
{
public:
    // sr, N, S: sample rate, length of a picture and of its last part that is played; ph: when it is taken, so that the two halves never work in the
    // same block; from, to: its partials in Hz
    Shifter (double rate, int size, int part, int phase, int delay, double lowest, double highest, bool thinned)
        : sr (rate), N (size), S (part), H (part / 4), ph (phase), lag (delay), from (lowest), to (highest), thin (thinned), ft (Fourier::of (size)), win ((size_t) size), out ((size_t) size), pk ((size_t) size / 2)
    {
        const int up = N - S / 2;
        for (int i = 0; i < N; ++i)
        {
            const double v = win[(size_t) i] = i < up ? .5 - .5 * std::cos (kPi * i / up) : .5 + .5 * std::cos (kPi * (i - up) / (S / 2)), y = .5 - .5 * std::cos (kTau * (i - N + S) / S);
            out[(size_t) i] = i <= N - S ? 0 : y * y / v;
        }
    }
    size_t need() const { return (size_t) N * 8 + (size_t) (N / 2 + 1) * 19; }
    void place (Arena& m)
    {
        const auto n = (size_t) N, h = n / 2 + 1; il = m.doubles (n); ir = m.doubles (n); ol = m.doubles (2 * n); orr = m.doubles (2 * n); re = m.doubles (n); im = m.doubles (n);
        for (auto*& a : p) a = m.doubles (h);
        for (auto*& a : x) a = m.doubles (h);
        for (auto*& a : x2) a = m.doubles (h);
        mg = m.doubles (h); for (auto*& a : rot) a = m.doubles (h); for (auto*& a : nr) a = m.doubles (h);
    }
    void clear() { w = 0; job = 0; at = 0; wait = 0; top = 0; }
    void later (int samples) { w = samples; } // right after clear(): its pictures come that much earlier
    void like (const Shifter& t) { w = t.w; job = t.job; at = t.at; wait = t.wait; } // re and im are empty in a fresh one
    bool busy() const { return job != 0; }

    // L, R in, oL, oR out; W: how much of each of the three. turn: which block of the round is this one's, so that several do not all work in the same one
    void run (const float* L, const float* R, float* oL, float* oR, int n, const double* W, int turn)
    {
        const int m = N - 1, q = 2 * N - 1;
        if (job && --wait <= 0) { if (job == 1) { look(); job = 2; } else { make (W); job = 0; } }
        for (int i = 0; i < n; ++i)
        {
            il[w & m] = L[i]; ir[w & m] = R[i]; const auto o = w & q; oL[i] = (float) ol[o]; oR[i] = (float) orr[o]; ol[o] = orr[o] = 0; ++w;
            if ((w + H - ph) % H == 0)
            {
                if (job) { if (job == 1) look(); make (W); job = 0; }
                const auto r = (int) (w & m); for (int j = 0, k = r; j < N; ++j, k = (k + 1) & m) { re[j] = il[k] * win[(size_t) j]; im[j] = ir[k] * win[(size_t) j]; }
                at = w + lag - N + S; job = 1; wait = 1 + turn * 2;
            }
        }
    }
    // takes in another one that runs in step with it; k: how loud its own part still is
    void add (const Shifter& t, double k)
    {
        const auto z = [k] (double* a, const double* b, int n) { for (int i = 0; i < n; ++i) a[i] = a[i] * k + b[i]; };
        double e = 0, f = 0; for (int i = 0; i < N; i += 7) { e += (il[i] * k) * (il[i] * k); f += t.il[i] * t.il[i]; }
        z (il, t.il, N); z (ir, t.ir, N); z (ol, t.ol, 2 * N); z (orr, t.orr, 2 * N); for (int i = 0; i < 4; ++i) z (p[i], t.p[i], N / 2 + 1);
        if (f > e) for (int i = 0; i < 3; ++i) std::memcpy (rot[i], t.rot[i], sizeof (double) * (size_t) (N / 2 + 1));
    }

private:
    double sr; int N, S, H, ph, lag; double from, to; bool thin; std::shared_ptr<const Fourier> ft; std::vector<double> win, out; std::vector<int> pk;
    double *il = nullptr, *ir = nullptr, *ol = nullptr, *orr = nullptr, *re = nullptr, *im = nullptr, *p[4] {}, *x[4] {}, *x2[4] {}, *mg = nullptr, *rot[3] {}, *nr[3] {}, top = 0; long long w = 0, at = 0; int job = 0, wait = 0;

    void look()
    {
        const int M = N / 2; double *a = x[0], *b = x[1], *c = x[2], *d = x[3]; ft->run (re, im, false); top = 0;
        for (int k = 0; k <= M; ++k)
        {
            const int j = (N - k) % N; const double y = re[k], z = im[k], u = re[j], v = im[j]; a[k] = (y + u) / 2; b[k] = (z - v) / 2; c[k] = (z + v) / 2; d[k] = (u - y) / 2;
            const double g = mg[k] = a[k] * a[k] + b[k] * b[k] + c[k] * c[k] + d[k] * d[k]; if (g > top) top = g;
        }
    }
    // what the straight lines between the samples of the lower half take away towards its top
    static double even (double v) { const double y = kPi * std::min (.45, v); if (y < 1e-3) return 1; const double z = y / std::sin (y); return z * z; }
    void make (const double* W)
    {
        static const double ratio[3] { 2, std::pow (2, 19.0 / 12), 4 }, cut[3] { 7000, 6000, 4500 }; // how far up, and from where the original gets softer
        const int M = N / 2; const double *a = x[0], *b = x[1], *c = x[2], *d = x[3], *pa = p[0], *pb = p[1], *pc = p[2], *pd = p[3];
        std::memset (re, 0, sizeof (double) * (size_t) N); std::memset (im, 0, sizeof (double) * (size_t) N);
        if (top > 1e-9)
        {
            int np = 0; const double least = std::max (1e-9, top * 1e-9), st = kTau / N;
            for (int k = 2; k < M - 2; ++k) { const double g = mg[k]; if (g > least && g > mg[k - 1] && g >= mg[k + 1] && g > mg[k - 2] && g >= mg[k + 2]) pk[(size_t) np++] = k; }
            // the two sides are put together one after the other and joined at the end
            double *__restrict lr = x2[0], *__restrict li = x2[1], *__restrict rr = x2[2], *__restrict ri = x2[3]; for (auto* v : x2) std::memset (v, 0, sizeof (double) * (size_t) (M + 1));
            int lo = 1;
            for (int j = 0; j < np; ++j)
            {
                const int k = pk[(size_t) j]; int hi = M; if (j < np - 1) { hi = k + 1; double v = mg[hi]; const int end = pk[(size_t) j + 1]; for (int i = k + 2; i < end; ++i) if (mg[i] < v) { v = mg[i]; hi = i; } }
                // the exact frequency, from how far the phase has moved since the last picture
                double t = std::atan2 (b[k] * pa[k] - a[k] * pb[k] + d[k] * pc[k] - c[k] * pd[k], a[k] * pa[k] + b[k] * pb[k] + c[k] * pc[k] + d[k] * pd[k]) - st * k * H; t -= kTau * jsRound (t / kTau);
                const double f = st * k + t / H, hz = f * sr / kTau; const bool mine = hz >= from && hz < to;
                for (int q = 0; q < 3; ++q)
                {
                    const double r = ratio[q], y = (r - 1) * f; const int sh = (int) jsRound (y / st);
                    double z = rot[q][k] + y * H; z -= kTau * std::trunc (z / kTau); std::fill (nr[q] + lo, nr[q] + hi, z); if (! mine || k + sh >= M) continue;
                    const double g = W[q] / (1 + (hz / cut[q]) * (hz / cut[q])) * (thin ? even (r * hz / sr) : 1); if (g < 1e-6) continue;
                    const double u = g * std::cos (z), v = g * std::sin (z); const int end = std::min (hi, M - sh);
                    for (int i = lo; i < end; ++i) { lr[i + sh] += a[i] * u - b[i] * v; li[i + sh] += a[i] * v + b[i] * u; rr[i + sh] += c[i] * u - d[i] * v; ri[i + sh] += c[i] * v + d[i] * u; }
                }
                lo = hi;
            }
            for (int o = 1; o < M; ++o) { re[o] = lr[o] - ri[o]; im[o] = li[o] + rr[o]; } for (int o = 1; o < M; ++o) { re[N - o] = lr[o] + ri[o]; im[N - o] = rr[o] - li[o]; }
            if (np) for (int q = 0; q < 3; ++q) std::swap (nr[q], rot[q]);
            ft->run (re, im, true); const int q = 2 * N - 1; const double s = 1.0 / N / 1.5; for (int i = N - S; i < N; ++i) { const auto o = (at + i) & q; const double y = out[(size_t) i] * s; ol[o] += re[i] * y; orr[o] += im[i] * y; }
        }
        for (int i = 0; i < 4; ++i) std::swap (p[i], x[i]);
    }
};

// Two tones closer together than about 20 Hz look like one partial in 0.17 s. So everything below 1 kHz is looked at for four times as long, at a
// quarter of the sample rate; the look back in time is lopsided, and only its last half is played
class Pitch
{
public:
    explicit Pitch (double rate) : Pitch (rate, 1 << (int) jsRound (std::log2 (rate * .16))) {}
    size_t need() const { return hi.need() + lo.need(); }
    void place (Arena& m) { hi.place (m); lo.place (m); }
    void clear() { hi.clear(); lo.clear(); std::memset (dz, 0, sizeof dz); std::memset (uz, 0, sizeof uz); std::memset (z, 0, sizeof z); t = 0; }
    void later (int blocks) { hi.later (blocks * kBlock); lo.later (blocks * kBlock / 4); }
    void like (const Pitch& o) { hi.like (o.hi); lo.like (o.lo); t = o.t; }
    bool busy() const { return hi.busy() || lo.busy(); }
    void run (const float* L, const float* R, float* oL, float* oR, int n, const double* W, int turn)
    {
        float a[kBlock], b[kBlock], c[kBlock], d[kBlock], e[kBlock], f[kBlock]; hi.run (L, R, oL, oR, n, W, turn);
        std::memcpy (a, L, sizeof (float) * (size_t) n); std::memcpy (b, R, sizeof (float) * (size_t) n); for (int i = 0; i < 3; ++i) svfRun (dn[i], dz[i], a, b, 0, n);
        // every fourth sample goes in; what comes out is joined by straight lines and smoothed
        int m = 0; for (int i = 0; i < n; ++i) if (! ((t + i) & 3)) { c[m] = a[i]; d[m++] = b[i]; }
        if (m) lo.run (c, d, e, f, m, W, turn);
        for (int i = 0, j = 0; i < n; ++i) { const int k = t + i; if (! (k & 3)) { z[0] = z[1]; z[2] = z[3]; z[1] = e[j]; z[3] = f[j++]; } const double u = (k & 3) * .25; a[i] = (float) (z[0] + (z[1] - z[0]) * u); b[i] = (float) (z[2] + (z[3] - z[2]) * u); }
        t = (t + n) & 3; for (int i = 0; i < 2; ++i) svfRun (up[i], uz[i], a, b, 0, n);
        for (int i = 0; i < n; ++i) { oL[i] += a[i]; oR[i] += b[i]; }
    }
    void add (const Pitch& o, double k)
    {
        hi.add (o.hi, k); lo.add (o.lo, k);
        for (int i = 0; i < 4; ++i) { z[i] = z[i] * k + o.z[i]; for (int j = 0; j < 3; ++j) dz[j][i] = dz[j][i] * k + o.dz[j][i]; for (int j = 0; j < 2; ++j) uz[j][i] = uz[j][i] * k + o.uz[j][i]; }
    }

private:
    Pitch (double sr, int N) : hi (sr, N, N, 0, kLag, kSplit, 1e9, false), lo (sr / 4, N, N / 2, N / 32, kLag / 4, 0, kSplit, true)
    {
        static const double a[3] { .5176, .7071, 1.9319 }, b[2] { .5412, 1.3066 }; for (int i = 0; i < 3; ++i) dn[i] = lowPass (2200, a[i], sr); for (int i = 0; i < 2; ++i) up[i] = lowPass (5000, b[i], sr);
    }
    Shifter hi, lo; Svf dn[3], up[2]; double dz[3][4] {}, uz[2][4] {}, z[4] {}; int t = 0;
};

// which notes sound in a shimmer, or have ended there although their key is still down: when each began, in samples
struct Notes
{
    double at[kKeys]; int n = 0;
    Notes() { clear(); }
    void clear() { std::fill (std::begin (at), std::end (at), -1.0); n = 0; }
    bool has (int k) const { return at[k] >= 0; }
    void set (int k, double t) { if (at[k] < 0) ++n; at[k] = t; }
    void remove (int k) { if (at[k] >= 0) --n; at[k] = -1; }
};

// The shimmer of notes that belong together: a reverb, the octaves made from it, a second reverb. in: the notes that go into it, when there are
// more than one of them
struct Glow
{
    explicit Glow (double sr) : A (sr), B (sr), P (sr) { mem.add (A.need() + B.need() + P.need() + 32); mem.take(); A.place (mem); B.place (mem); P.place (mem); used(); wiped = mem.mem.size(); }
    Tank A, B; Pitch P; Arena mem; double z[4], g = 1, lp[4], hp[4], eq[4][4], eo[4][4], t = 0; bool old[4]; int turns[4] {}; float L[kBlock], R[kBlock]; Notes all, gone; bool on = false, out = false; size_t wiped = 0;

    void used() { std::memset (z, 0, sizeof z); std::memset (lp, 0, sizeof lp); std::memset (hp, 0, sizeof hp); std::memset (eq, 0, sizeof eq); std::fill (std::begin (old), std::end (old), false); std::memset (L, 0, sizeof L); std::memset (R, 0, sizeof R); A.clear(); B.clear(); P.clear(); g = 1; all.clear(); gone.clear(); }
    void wipe (size_t doubles) { const auto n = std::min (doubles, mem.mem.size() - wiped); std::memset (mem.mem.data() + wiped, 0, n * sizeof (double)); wiped += n; }
    void clear (const Glow* o, int turn) { wipe (mem.mem.size()); wiped = 0; used(); if (o != nullptr) { A.like (o->A); B.like (o->B); P.like (o->P); } else P.later (turn); }
    void add (const Glow& o)
    {
        const double k = g; A.add (o.A, k); B.add (o.B, k); P.add (o.P, k); for (int i = 0; i < 4; ++i) z[i] = z[i] * k + o.z[i];
        // the filters in front of it carry on with the sound itself, which does not fade
        for (int i = 0; i < 4; ++i) { lp[i] += o.lp[i]; hp[i] += o.hp[i]; for (int j = 0; j < 4; ++j) eq[j][i] += o.eq[j][i]; }
        g = 1;
    }
};
} // namespace shimmer

//======================================================================================================================
// v SHIMMER, t GLOW in seconds to fade by 60 dB, tone 0 warm to 1 airy, mo MOTION, fi FIFTH (below 0: it follows v and tone), fo FADE OUT in seconds (0: none)
struct ShimmerParams { bool on = false; double v = .5, t = 4.24, tone = .5, mo = 0, fi = -1, fo = 0; };

// A strip has up to two for held notes and one, the tail, that takes in the shimmer of everything that was let go and fades out
class Shimmer
{
public:
    using Glow = shimmer::Glow;
    explicit Shimmer (double rate) : sr (rate) { for (auto& g : own) g = std::make_unique<Glow> (sr); }

    // as good as new
    void reset() { clear(); planned = many = wait = busy = hasSig = false; sole = nullptr; std::memset (W, 0, sizeof W); g = left = mt = mo = 0; std::memset (mx, 0, sizeof mx); }

    int count() const { return nh + (tail != nullptr); }
    Glow* get (int i) const { return i < nh ? held[i] : tail; }
    Glow* newest() const { return nh ? held[nh - 1] : tail; }
    // a new chord. t: when, in samples
    Glow* fresh (double t)
    {
        Glow* n = nullptr; for (auto& x : own) if (! x->out && (n == nullptr || x->wiped > n->wiped)) n = x.get();
        if (n == nullptr || nh == 2) return newest();
        n->clear (nh ? held[0] : tail, turn); n->t = t; n->out = true; held[nh++] = n; return n;
    }
    void putBack (Glow* x) { x->on = x->out = false; x->wiped = 0; }
    // a held one goes into the tail. True if its notes have to move there as well
    bool drop (Glow* x)
    {
        int n = 0; for (int i = 0; i < nh; ++i) if (held[i] != x) held[n++] = held[i];
        nh = n; x->all.clear(); x->gone.clear(); if (tail == nullptr) { tail = x; return false; }
        tail->add (*x); putBack (x); return true;
    }
    void clear() { while (nh) putBack (held[--nh]); if (tail != nullptr) putBack (tail); tail = nullptr; many = false; mt = 0; std::memset (mz, 0, sizeof mz); }

    // while a Glow is not in use it is emptied bit by bit, so that a new chord does not have to do it all at once
    void tidy() { for (auto& x : own) if (! x->out && x->wiped < x->mem.mem.size()) { x->wipe (8192); return; } }

    // the same filter and equalizer for each one's own notes as for the whole strip
    void filter (const Svf* cut, const Svf* low, const Eq& eq, int n)
    {
        for (int i = 0; i < count(); ++i)
        {
            auto& x = *get (i); if (cut != nullptr) svfRun (*cut, x.lp, x.L, x.R, 0, n); else std::memset (x.lp, 0, sizeof x.lp);
            if (low != nullptr) svfRun (*low, x.hp, x.L, x.R, 0, n); else std::memset (x.hp, 0, sizeof x.hp);
            for (int j = 0; j < 4; ++j)
            {
                if (const auto* m = eq.mixing (j))
                {
                    if (! x.old[j] || x.turns[j] != eq.turns (j)) { std::memcpy (x.eo[j], x.eq[j], sizeof x.eq[j]); std::memset (x.eq[j], 0, sizeof x.eq[j]); x.old[j] = true; x.turns[j] = eq.turns (j); }
                    float l[shimmer::kBlock], r[shimmer::kBlock]; std::memcpy (l, x.L, sizeof (float) * (size_t) n); std::memcpy (r, x.R, sizeof (float) * (size_t) n);
                    svfRun (eq.now (j), x.eq[j], x.L, x.R, 0, n); svfRun (m->c, x.eo[j], l, r, 0, n); mixIn (x.L, x.R, l, r, n, m->m0, m->m1); continue;
                }
                x.old[j] = false; if (const auto* c = eq.filter (j)) svfRun (*c, x.eq[j], x.L, x.R, 0, n); else std::memset (x.eq[j], 0, sizeof x.eq[j]);
            }
        }
    }

    // L, R: the strip's sound; the shimmer is added to it. whole: everything goes into the newest one
    void run (float* L, float* R, int n, const ShimmerParams& q, bool whole)
    {
        using namespace shimmer;
        if (q.on) { if (left == 0) clear(); p = q; left = sr * q.t * 1.6; if (nh == 0 && tail == nullptr && ! planned) if (auto* f = fresh (0)) f->on = true; } else if (left == 0) return; else left = std::max (0.0, left - n);
        float iL[kBlock], iR[kBlock], a[kBlock], b[kBlock], xl[kBlock], xr[kBlock], sl[kBlock] {}, so[kBlock] {}, yl[kBlock], yr[kBlock];
        const double t60 = p.t, tn = p.tone, v = p.v, hz = 1500 * std::pow (8, clampd (tn + .2 * mx[0], -.3, 1.3)), g0 = g, to = q.on ? 1 : 0; g += (to - g) * (1 - std::exp (-n / (.05 * sr))); const double dg = (g - g0) / n;
        static const double MOT[3][2] { { 5.2, .4 }, { 5.7, 4 }, { 6.1, 7.6 } }; // length of a cycle and when it sets in, in seconds: tone, level, side to side
        mt += n / sr; mo += ((q.on ? q.mo : 0) * 2 * to - mo) * (1 - std::exp (-n / (.15 * sr))); const double depth = mo < 1e-4 ? 0 : mo, m0[3] { mx[0], mx[1], mx[2] };
        for (int i = 0; i < 3; ++i) { const double u = mt - MOT[i][1]; mx[i] = u <= 0 ? 0 : depth * std::min (1.0, u / 1.5) * std::sin (kTau * u / MOT[i][0]); }
        // the octave first, then two octaves; TONE opens the top and lets more of the upper one in
        const double w[3] { 1, p.fi >= 0 ? p.fi : fifthOf (v, tn), clampd (v * 2 - .9, 0, 1) * (.15 + .85 * tn) }, amp = 2.1 * std::pow (v, 1.1) * .635, kt = 1 - std::exp (-kTau * std::min (.45 * sr, hz) / sr), kw = 1 - std::exp (-.0005 * n);
        for (int j = 0; j < 3; ++j) W[j] += (w[j] * amp * .5 - W[j]) * kw;
        const Glow* last = newest(); static constexpr double kDrift = .3, past[2] { .3, .15 };
        for (int c = 0; c < count(); ++c)
        {
            auto& x = *get (c); const bool split = many && ! whole, mute = whole && &x != last; const float *X = split ? x.L : L, *Y = split ? x.R : R;
            // switched off, it takes in nothing new and rings out
            for (int i = 0; i < n; ++i) { const double k = mute ? 0 : g0 + dg * i; iL[i] = (float) (X[i] * k); iR[i] = (float) (Y[i] * k); }
            x.A.run ({ .75, std::min (6.0, t60 * .8), .02 * sr, 6000, kDrift, 1 }, iL, iR, a, b, n);
            for (int i = 0; i < n; ++i) { a[i] = (float) (a[i] + iL[i] * past[0]); b[i] = (float) (b[i] + iR[i] * past[0]); }
            x.P.run (a, b, yl, yr, n, W, c); auto* z = x.z;
            for (int i = 0; i < n; ++i) { z[0] += (yl[i] - z[0]) * kt; z[1] += (z[0] - z[1]) * kt; z[2] += (yr[i] - z[2]) * kt; z[3] += (z[2] - z[3]) * kt; xl[i] = (float) z[1]; xr[i] = (float) z[3]; }
            x.B.run ({ .75, t60, .02 * sr, std::max (6000.0, hz), kDrift, 2.5 }, xl, xr, a, b, n);
            // FADE OUT: the time in which the tail falls by 60 dB
            const double k = &x == tail && p.fo > 0 ? std::exp (-kLn / (p.fo * sr)) : 1; double h = x.g;
            for (int i = 0; i < n; ++i) { sl[i] = (float) (sl[i] + (a[i] * 1.1 + xl[i] * past[1]) * h); so[i] = (float) (so[i] + (b[i] * 1.1 + xr[i] * past[1]) * h); h *= k; }
            x.g = h;
        }
        if (tail != nullptr && tail->g < 3e-5 && ! busy) { putBack (tail); tail = nullptr; }
        if (depth == 0) { for (int i = 0; i < n; ++i) { L[i] += sl[i]; R[i] += so[i]; } return; }
        const double kl = 1 - std::exp (-kTau * 250 / sr), kh = 1 - std::exp (-kTau * 1500 / sr), dB = .115; auto* z = mz;
        for (int i = 0; i < n; ++i)
        {
            const double u = (double) i / n, t = m0[0] + (mx[0] - m0[0]) * u, l = (m0[1] + (mx[1] - m0[1]) * u) * dB, s = (m0[2] + (mx[2] - m0[2]) * u) * dB * 2;
            // the sound itself: its lows stay, its highs get lighter and darker
            const double hi = t * .13, gl = l * .5 - s * .35, gr = l * .5 + s * .35; z[0] += (L[i] - z[0]) * kl; z[1] += (R[i] - z[1]) * kl; z[2] += (L[i] - z[2]) * kh; z[3] += (R[i] - z[3]) * kh;
            L[i] = (float) (L[i] + ((L[i] - z[2]) * hi + (L[i] - z[0]) * gl + sl[i] * std::max (0.0, 1 + l - s))); R[i] = (float) (R[i] + ((R[i] - z[3]) * hi + (R[i] - z[1]) * gr + so[i] * std::max (0.0, 1 + l + s)));
        }
    }

    // how much of the fifth came with SHIMMER and TONE before it had a knob
    static double fifthOf (double v, double tone) { return clampd (v * 1.7 - .45, 0, 1) * (.25 + .75 * tone); }

    // for whoever decides which notes go where (Engine::plan)
    Glow* held[2] {}; Glow* tail = nullptr; int nh = 0, turn = 0; // turn: in which block it works out its pictures, so that several instruments do not all do it in the same one
    const Glow* sole = nullptr; bool planned = false, many = false, wait = false, busy = false, hasSig = false; double left = 0, sig = 0;

private:
    double sr; std::unique_ptr<Glow> own[3]; ShimmerParams p; double W[3] {}, g = 0, mt = 0, mo = 0, mx[3] {}, mz[4] {};
};
} // namespace gab
