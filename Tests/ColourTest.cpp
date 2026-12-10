// Tests of the Analog / Tube colour stage on its own (plain C++, no JUCE).
// Build:  g++ -std=c++17 -O2 -ISource Tests/ColourTest.cpp -o ColourTest
// Prints the numbers it measures, and fails (exit code 1) if any check fails.
//
// Levels: 1.0 = 0 dBFS peak. "Intensity" is the knob (0..100).

#include "ColourStage.h"
#include <cstdio>
#include <complex>
#include <vector>
#include <string>
#include <functional>

using namespace gab1;

static int failures = 0;
static double fs = 48000.0;
static const int N = 65536;

static void check (const std::string& what, bool ok, const std::string& detail = {})
{
    std::printf ("%s %-70s %s\n", ok ? "  ok " : "FAIL ", what.c_str(), detail.c_str());
    if (! ok) ++failures;
}

static std::string num (double v, int digits = 1)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.*f", digits, v);
    return b;
}

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * pi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// Complex spectrum, amplitude-scaled; coherent test signals (whole number of cycles) need no window
static std::vector<std::complex<double>> cspectrum (const std::vector<double>& x)
{
    std::vector<std::complex<double>> a (x.begin(), x.end());
    fft (a);
    for (auto& v : a) v *= 2.0 / (double) x.size();
    return a;
}

static std::vector<double> spectrum (const std::vector<double>& x)
{
    const auto c = cspectrum (x);
    std::vector<double> m (x.size() / 2 + 1);
    for (size_t i = 0; i < m.size(); ++i) m[i] = std::abs (c[i]);
    return m;
}

static double db (double v) { return 20.0 * std::log10 (std::max (v, 1e-15)); }

static double rmsDb (const std::vector<double>& v)
{
    double s = 0; for (double x : v) s += x * x;
    return 10.0 * std::log10 (std::max (s / (double) v.size(), 1e-30));
}

enum class Which { analog, tube };
static const char* name (Which w) { return w == Which::analog ? "Analog" : "Tube"; }

static double amountFor (Which w, double intensity)
{
    return w == Which::analog ? analogAmountFromIntensity (intensity) : tubeAmountFromIntensity (intensity);
}

// Runs any signal through the stage (after a warm-up), returns N output samples
static std::vector<double> renderSignal (Which which, double intensity, const std::function<double (long)>& sig, bool naive = false)
{
    ColourStage stage;
    stage.prepare (fs);
    ColourChannel ch;
    const double amount = amountFor (which, intensity);
    const int warm = 24000;
    std::vector<double> out ((size_t) N);
    for (long i = 0; i < warm + N; ++i)
    {
        const double x = sig (i);
        double y;
        if (naive)
            y = x + stage.processPlain (ch, x, amount, which == Which::tube);
        else
            y = stage.process (ch, x, which == Which::analog ? amount : 0.0, which == Which::tube ? amount : 0.0);
        if (i >= warm) out[(size_t) (i - warm)] = y;
    }
    return out;
}

// Sine on FFT bin k (coherent), given peak level in dBFS
static std::vector<double> renderSine (Which which, double intensity, int k, double peakDb, bool naive = false)
{
    const double peak = std::pow (10.0, peakDb / 20.0);
    return renderSignal (which, intensity, [=] (long i) { return peak * std::sin (2.0 * pi * (double) k * (double) i / (double) N); }, naive);
}

static int binFor (double hz) { return (int) std::lround (hz / fs * N); }

struct Harmonics { double fundGainDb, hd2, hd3, hd5, high, thdPct, lowOrderShare; };

// Harmonic analysis of a coherent sine on bin k with known input peak
static Harmonics measure (const std::vector<double>& y, int k, double peakDb)
{
    const auto m = spectrum (y);
    Harmonics h {};
    const double f = m[(size_t) k];
    h.fundGainDb = db (f) - peakDb;
    auto rel = [&] (int n) { return n * k <= N / 2 ? m[(size_t) (n * k)] / f : 0.0; };
    h.hd2 = db (rel (2)); h.hd3 = db (rel (3)); h.hd5 = db (rel (5));
    double sum = 0, highest = 0;
    for (int n = 2; n * k < N / 2 && n * k * fs / N < 20000.0; ++n)
    {
        sum += rel (n) * rel (n);
        if (n >= 7) highest = std::max (highest, rel (n));
    }
    h.thdPct = 100.0 * std::sqrt (sum);
    h.high = db (highest);
    h.lowOrderShare = sum > 0 ? (rel (2) * rel (2) + rel (3) * rel (3)) / sum : 1.0;
    return h;
}

// Level of everything that is not a true harmonic of the sine (folded-back alias products),
// relative to the fundamental. Only the audible range (below 20 kHz) counts.
static double aliasLevelDb (const std::vector<double>& y, int k)
{
    const auto m = spectrum (y);
    std::vector<char> skip ((size_t) N / 2 + 1, 0);
    for (int n = 1; n * k <= N / 2; ++n)
        for (int d = -3; d <= 3; ++d)
        {
            const int b = n * k + d;
            if (b >= 0 && b <= N / 2) skip[(size_t) b] = 1;
        }
    for (int b = 0; b < 8; ++b) skip[(size_t) b] = 1; // DC area
    double worst = 0;
    const int lastAudible = (int) (20000.0 / fs * N);
    for (int b = 0; b <= lastAudible; ++b)
        if (! skip[(size_t) b]) worst = std::max (worst, m[(size_t) b]);
    return db (worst / m[(size_t) k]);
}

// A mix-like test signal: bass, chords, cymbal-like noise. Scaled to the given RMS (dBFS).
static std::vector<double> musicSignal (double rmsDbTarget, int length)
{
    std::vector<double> sig ((size_t) length);
    unsigned rng = 12345;
    double hp = 0, prev = 0;
    for (int i = 0; i < length; ++i)
    {
        double x = 0;
        for (double f0 : { 41.2, 82.41, 110.0, 146.83, 220.0, 329.63 })
            for (int h = 1; f0 * h < 18000.0; ++h)
                x += (f0 < 60 ? 2.0 : 1.0) / std::pow ((double) h, 1.3) * std::sin (2.0 * pi * f0 * h * i / fs + h * f0);
        rng = rng * 1664525u + 1013904223u;
        const double noise = ((rng >> 8) / 8388608.0 - 1.0);
        hp = 0.7 * (hp + noise - prev); prev = noise;   // bright noise
        x += 0.6 * hp;
        sig[(size_t) i] = x;
    }
    double s = 0; for (double v : sig) s += v * v;
    const double scale = std::pow (10.0, rmsDbTarget / 20.0) / std::sqrt (s / length);
    for (auto& v : sig) v *= scale;
    return sig;
}

// Runs a whole buffer through the stage (both channels identical), returns the output aligned to the input
static std::vector<double> processAligned (const std::vector<double>& in, double analogAmount, double tubeAmount)
{
    ColourStage stage;
    stage.prepare (fs);
    ColourChannel ch;
    std::vector<double> out (in.size());
    for (size_t i = 0; i < in.size() + (size_t) ColourStage::latencySamples; ++i)
    {
        const double y = stage.process (ch, i < in.size() ? in[i] : 0.0, analogAmount, tubeAmount);
        if (i >= (size_t) ColourStage::latencySamples) out[i - (size_t) ColourStage::latencySamples] = y;
    }
    return out;
}

// 4th-order Butterworth high-pass (used to look for grit/crackle above the music)
static std::vector<double> highPass (const std::vector<double>& v, double hz)
{
    Svf a, b;
    const auto c1 = highPassCoeffs (hz, butterworth4Q1, fs), c2 = highPassCoeffs (hz, butterworth4Q2, fs);
    std::vector<double> out (v.size());
    for (size_t i = 0; i < v.size(); ++i) out[i] = b.process (a.process (v[i], c1), c2);
    return out;
}

// K-weighted loudness (ITU-R BS.1770, as used for LUFS), in dB, of a mono signal
static double loudnessDb (const std::vector<double>& v, size_t from = 4800)
{
    Svf shelf, hp;
    const auto cs = highShelfCoeffs (1681.97, 3.99984, 0.7071752, fs);
    const auto ch = highPassCoeffs (38.13, 0.5003, fs);
    double sum = 0.0;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double y = hp.process (shelf.process (v[i], cs), ch);
        if (i >= from) sum += y * y;
    }
    return 10.0 * std::log10 (sum / (double) (v.size() - from));
}

// A voice-like test signal: a gliding glottal buzz (110-230 Hz) through changing vowel formants,
// with syllable-like level changes
static std::vector<double> voiceSignal (int length)
{
    std::vector<double> sig ((size_t) length);
    const double vowels[4][3] = { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
    Svf f1, f2, f3;
    double phase = 0.0;
    unsigned rng = 777;
    for (int i = 0; i < length; ++i)
    {
        const double t = i / fs;
        const double f0 = 165.0 + 55.0 * std::sin (2.0 * pi * 0.7 * t) + 10.0 * std::sin (2.0 * pi * 5.5 * t);
        phase += f0 / fs;
        phase -= std::floor (phase);
        double buzz = 0.0;                                   // band-limited sawtooth-ish glottal source
        for (int h = 1; h * f0 < 12000.0; ++h)
            buzz += std::sin (2.0 * pi * h * phase) / h;
        rng = rng * 1664525u + 1013904223u;
        buzz += 0.03 * ((rng >> 8) / 8388608.0 - 1.0);       // breath
        const auto& v = vowels[(i / 14400) % 4];
        const double y = f1.process (buzz, bellCoeffs (v[0], 14.0, 5.0, fs));
        const double z = f2.process (y, bellCoeffs (v[1], 10.0, 6.0, fs));
        const double w = f3.process (z, bellCoeffs (v[2], 8.0, 7.0, fs));
        const double syllable = 0.55 + 0.45 * std::sin (2.0 * pi * 3.0 * t);
        sig[(size_t) i] = 0.05 * w * syllable;
    }
    return sig;
}

// Pink noise (Paul Kellet's filter): the long-term spectrum of a typical full mix is close to it
static std::vector<double> pinkNoise (int length)
{
    std::vector<double> sig ((size_t) length);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    unsigned rng = 4242;
    for (int i = 0; i < length; ++i)
    {
        rng = rng * 1664525u + 1013904223u;
        const double w = ((rng >> 8) / 8388608.0 - 1.0);
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759;
        b2 = 0.96900 * b2 + w * 0.1538520; b3 = 0.86650 * b3 + w * 0.3104856;
        b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        sig[(size_t) i] = 0.05 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362);
        b6 = w * 0.115926;
    }
    return sig;
}

static std::vector<double> throughTone (const tone::Band* bands, int n, double amount, const std::vector<double>& in)
{
    ToneCurve curve;
    curve.prepare (bands, n, fs);
    curve.setAmount (amount);
    ToneCurve::Channel ch;
    std::vector<double> out (in.size());
    for (size_t i = 0; i < in.size(); ++i) out[i] = curve.process (ch, in[i]);
    return out;
}

int main()
{
    std::printf ("GAB-2 EQ colour stage tests (latency %d samples)\n\n", ColourStage::latencySamples);

    std::puts ("Knob mappings");
    {
        check ("Tube drive (Beta): knob 0 -> 0, 50 -> 50, 100 -> 100",
               std::abs (tubeDriveFromIntensity (0)) < 1e-12 && std::abs (tubeDriveFromIntensity (50) - 50) < 1e-9
                   && std::abs (tubeDriveFromIntensity (100) - 100.0) < 1e-9,
               num (tubeDriveFromIntensity (0)) + " / " + num (tubeDriveFromIntensity (75)) + " / " + num (tubeDriveFromIntensity (100)));
        bool monotonic = true;
        for (int k = 1; k <= 100; ++k) monotonic &= tubeDriveFromIntensity (k) > tubeDriveFromIntensity (k - 1);
        check ("Tube drive rises all the way (no dead zone, no reversal)", monotonic);
        check ("Analog (Beta): Intensity 50 = amount 1, 100 = amount 2",
               std::abs (analogAmountFromIntensity (50) - 1.0) < 1e-12 && std::abs (analogAmountFromIntensity (100) - 2.0) < 1e-12);
    }

    std::puts ("Timing: the music and the added colour line up exactly");
    {
        // Digital path (both amounts 0): input delayed by exactly the latency, bit for bit
        ColourStage stage; stage.prepare (fs);
        ColourChannel ch;
        std::vector<double> in (5000), out (5000);
        unsigned r = 1;
        for (auto& v : in) { r = r * 1664525u + 1013904223u; v = (r >> 8) / 8388608.0 - 1.0; }
        for (size_t i = 0; i < in.size(); ++i) out[i] = stage.process (ch, in[i], 0.0, 0.0);
        bool exact = true;
        for (size_t i = (size_t) ColourStage::latencySamples; i < in.size(); ++i)
            exact &= out[i] == in[i - (size_t) ColourStage::latencySamples];
        check ("amounts 0: output is the input, delayed " + std::to_string (ColourStage::latencySamples) + " samples, bit for bit", exact);

        // Heavy saturation: the fundamental that comes out must have exactly the input's phase
        // (after the reported latency). The old version was 0.4 ms off here.
        for (const Which w : { Which::analog, Which::tube })
            for (double hz : { 60.0, 1000.0, 8000.0 })
            {
                const int k = binFor (hz);
                const double peak = 1.0;
                std::vector<double> in ((size_t) N);
                for (int i = 0; i < N; ++i) in[(size_t) i] = peak * std::sin (2.0 * pi * k * i / N);
                std::vector<double> big (in.begin(), in.end());
                big.insert (big.end(), in.begin(), in.end()); // two periods of the coherent block
                const auto outAll = processAligned (big, w == Which::analog ? 2.0 : 0.0, w == Which::tube ? 2.4 : 0.0);
                std::vector<double> out (outAll.begin() + N, outAll.end());
                const auto ci = cspectrum (in), co = cspectrum (out);
                const double phaseErr = std::abs (std::arg (co[(size_t) k] / ci[(size_t) k])) * 180.0 / pi;
                // (Analog: the transformer core and the top softening have a few degrees of phase of
                // their own, like the real thing. Tube is memoryless, so it proves the timing exactly.)
                const double limit = w == Which::analog ? 6.0 : 2.0;
                check (std::string (name (w)) + " 100 at 0 dBFS, " + num (hz, 0) + " Hz: colour in phase with the music (< " + num (limit, 0) + " deg)",
                       phaseErr < limit, num (phaseErr, 2) + " deg");
            }
    }

    std::puts ("Intensity 0 adds nothing; tiny Intensity adds next to nothing");
    {
        ColourStage stage; stage.prepare (fs);
        ColourChannel ch;
        double worst = 0;
        std::vector<double> hist;
        for (int i = 0; i < 20000; ++i)
        {
            const double x = 0.5 * std::sin (0.05 * i);
            hist.push_back (x);
            const double y = stage.process (ch, x, 1e-6, 1e-6);
            if (i >= ColourStage::latencySamples)
                worst = std::max (worst, std::abs (y - hist[(size_t) (i - ColourStage::latencySamples)]));
        }
        check ("amount 1e-6: difference stays below -110 dB", db (worst) < -110.0, num (db (worst)) + " dB");
    }

    std::puts ("Harmonics: 1 kHz sine at -9 dBFS peak");
    {
        const int k = binFor (1000.0);
        std::printf ("       %-12s %8s %8s %8s %8s %9s %8s\n", "", "gain dB", "2nd dB", "3rd dB", "5th dB", "7th+ dB", "THD %");
        Harmonics r[2][3];
        for (const Which w : { Which::analog, Which::tube })
            for (int i = 0; i < 3; ++i)
            {
                const double intensity = i == 0 ? 25.0 : (i == 1 ? 50.0 : 100.0);
                const auto h = measure (renderSine (w, intensity, k, -9.0), k, -9.0);
                r[(int) w][i] = h;
                std::printf ("       %-6s %3d  %8.2f %8.1f %8.1f %8.1f %9.1f %8.2f\n", name (w), (int) intensity,
                             h.fundGainDb, h.hd2, h.hd3, h.hd5, h.high, h.thdPct);
            }
        const auto& a50 = r[0][1]; const auto& a100 = r[0][2]; const auto& t50 = r[1][1]; const auto& t100 = r[1][2];
        // (Intensity 100 = three GAB-2 1.1 instances at 100 stacked; 50 = about one and a half)
        check ("Analog 50: clearly coloured (THD 2 - 6 %)", a50.thdPct > 2.0 && a50.thdPct < 6.0, num (a50.thdPct, 2) + " %");
        check ("Analog 100: thicker (THD > 1.4x Analog 50, < 10 %)", a100.thdPct > 1.4 * a50.thdPct && a100.thdPct < 10.0, num (a100.thdPct, 2) + " %");
        check ("Analog: warm, 2nd-led colour (2nd > 15 dB above the 3rd)", a50.hd2 - a50.hd3 > 15.0,
               "2nd " + num (a50.hd2) + " dB, 3rd " + num (a50.hd3) + " dB");
        check ("Tube 50: warm (THD 4 - 12 %)", t50.thdPct > 4.0 && t50.thdPct < 12.0, num (t50.thdPct, 2) + " %");
        check ("Tube 100: stronger (THD > 1.5x Tube 50, < 20 %)", t100.thdPct > 1.5 * t50.thdPct && t100.thdPct < 20.0, num (t100.thdPct, 2) + " %");
        check ("Tube is mostly 2nd harmonic", t50.hd2 > t50.hd3 + 12.0, "2nd " + num (t50.hd2) + " dB, 3rd " + num (t50.hd3) + " dB");
        for (int w = 0; w < 2; ++w)
            for (int i = 1; i < 3; ++i)
            {
                const auto& h = r[w][i];
                const std::string label = std::string (w == 0 ? "Analog " : "Tube ") + (i == 1 ? "50" : "100");
                check (label + ": smooth, not gritty (2nd+3rd >= 90% of harmonic energy, 7th+ < -50 dB)",
                       h.lowOrderShare > 0.90 && h.high < -50.0, num (100.0 * h.lowOrderShare, 1) + " %, 7th+ " + num (h.high) + " dB");
            }
    }

    std::puts ("Harmonic distortion vs level (Analog 50, Analog 100, Tube 50), THD %");
    {
        const double levels[] = { -30, -18, -12, -9, -6, -3, 0, 6, 12 };
        for (double hz : { 100.0, 1000.0 })
        {
            const int k = binFor (hz);
            for (const auto& cfg : { std::pair<Which, double> { Which::analog, 50.0 }, { Which::analog, 100.0 }, { Which::tube, 50.0 } })
            {
                std::printf ("       %-6s %3d at %5.0f Hz:", name (cfg.first), (int) cfg.second, hz);
                double prev = 0, highest = 0; bool rising = true, smooth = true, bounded = true; double prevGain = 0;
                for (double lv : levels)
                {
                    const auto h = measure (renderSine (cfg.first, cfg.second, k, lv), k, lv);
                    std::printf (" %s:%.2f", num (lv, 0).c_str(), h.thdPct);
                    // Up to 0 dBFS it must keep rising; above that it may level off (the slope floor
                    // that keeps huge peaks from choking the mix) but must not fall back much
                    // (with the extended Intensity range, Analog 100 reaches its plateau a little before 0 dBFS)
                    if (lv <= -6.0 ? h.thdPct < prev * 0.98 : h.thdPct < 0.35 * highest) rising = false;
                    highest = std::max (highest, h.thdPct);
                    if (lv > -30 && h.thdPct > 0 && prev > 0 && h.thdPct > prev * 12.0) smooth = false; // no sudden jumps
                    if (h.fundGainDb < -6.0 || h.fundGainDb > 1.5 || ! std::isfinite (h.fundGainDb)) bounded = false;
                    prev = h.thdPct; prevGain = h.fundGainDb;
                }
                std::printf ("   (gain at +12: %+.2f dB)\n", prevGain);
                const std::string label = std::string (name (cfg.first)) + " " + num (cfg.second, 0) + " at " + num (hz, 0) + " Hz";
                check (label + ": distortion rises with level up to -6 dBFS, smoothly; levels off above", rising && smooth);
                check (label + ": up to +12 dBFS, level stays within -6 / +1.5 dB", bounded);
            }
        }
        const auto q = measure (renderSine (Which::analog, 50.0, binFor (1000.0), -30.0), binFor (1000.0), -30.0);
        check ("Analog 50 at -30 dBFS: only a trace of colour (THD < 0.6 %)", q.thdPct < 0.6, num (q.thdPct, 3) + " %");
    }

    std::puts ("Harmonic distortion vs frequency (Analog 50 at -9 dBFS): Beta keeps the bass clean");
    {
        std::printf ("       ");
        std::vector<double> thd;
        for (double hz : { 30.0, 60.0, 100.0, 200.0, 500.0, 1000.0, 5000.0 })
        {
            const int k = binFor (hz);
            const auto h = measure (renderSine (Which::analog, 50.0, k, -9.0), k, -9.0);
            std::printf ("%.0f Hz: %.2f%% (3rd %.0f dB)  ", hz, h.thdPct, h.hd3);
            thd.push_back (h.thdPct);
        }
        std::puts ("");
        check ("30 Hz: practically clean (< 0.1x of 1 kHz)", thd[0] < 0.1 * thd[5], num (thd[0], 2) + " vs " + num (thd[5], 2) + " %");
        check ("60 Hz: practically clean (< 0.1x of 1 kHz)", thd[1] < 0.1 * thd[5], num (thd[1], 2) + " vs " + num (thd[5], 2) + " %");
        check ("above ~500 Hz the class A stage sets the colour (within 1.5x)", thd[4] < 1.5 * thd[5] && thd[6] < 1.5 * thd[5] && thd[6] > thd[5] / 1.5);
    }

    std::puts ("Aliasing (folded-back products), sine at -3 dBFS peak, relative to the fundamental");
    {
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            fs = rate;
            for (double hz : { 5000.0, 9100.0, 15000.0 })
                for (const Which w : { Which::analog, Which::tube })
                {
                    const int k = binFor (hz);
                    const double aa = aliasLevelDb (renderSine (w, 100.0, k, -3.0), k);
                    const double naive = aliasLevelDb (renderSine (w, 100.0, k, -3.0, true), k);
                    const std::string label = std::string (name (w)) + " 100, " + num (hz / 1000.0, 1) + " kHz at " + num (rate / 1000.0, 1) + " kHz";
                    // (where the plain curve has no audible aliasing to begin with, there is nothing to beat)
                    // (a -3 dBFS sine at 15 kHz, at full Intensity, is far beyond real music: limit -65 dB there)
                    // (and three passes at full Intensity make more high harmonics: -55 dB there)
                    const double limit = hz > 12000.0 ? -55.0 : -80.0;
                    check (label + ": aliasing < " + num (limit, 0) + " dB (plain curve: " + num (naive, 0) + " dB)", aa < limit && (aa < naive - 6.0 || naive < -100.0), num (aa) + " dB");
                }
        }
        fs = 48000.0;
    }

    std::puts ("Mastered material: 0 dBFS song with +12 dB of low boost (bass peaks near +12 dBFS)");
    {
        // Loud mix-like signal, then a +12 dB low shelf at 100 Hz, exactly what the EQ would feed in
        auto sig = musicSignal (-9.0, 4 * N);
        double peak = 0; for (double v : sig) peak = std::max (peak, std::abs (v));
        for (auto& v : sig) v *= 0.98 / peak;   // normalised to about 0 dBFS like a mastered song
        Svf shelf;
        const auto sc = lowShelfCoeffs (100.0, 12.0, butterworthQ, fs);
        for (auto& v : sig) v = shelf.process (v, sc);
        double boostedPeak = 0; for (double v : sig) boostedPeak = std::max (boostedPeak, std::abs (v));
        std::printf ("       input peak after boost %+.1f dBFS\n", db (boostedPeak));

        const auto ref = std::vector<double> (sig.begin() + N, sig.end());
        for (const auto& cfg : { std::pair<Which, double> { Which::analog, 50.0 }, { Which::analog, 100.0 }, { Which::tube, 50.0 }, { Which::tube, 100.0 } })
        {
            const double amount = amountFor (cfg.first, cfg.second);
            const auto outAll = processAligned (sig, cfg.first == Which::analog ? amount : 0.0, cfg.first == Which::tube ? amount : 0.0);
            const std::vector<double> out (outAll.begin() + N, outAll.end());
            bool finite = true; double outPeak = 0;
            for (double v : out) { finite &= std::isfinite (v); outPeak = std::max (outPeak, std::abs (v)); }
            const double levelDb = rmsDb (out) - rmsDb (ref);

            // Crackle / snoring: anything new above 6 kHz, compared with the music's own content there
            std::vector<double> diff (out.size());
            for (size_t i = 0; i < out.size(); ++i) diff[i] = out[i] - ref[i];
            const double gritDb = rmsDb (highPass (diff, 6000.0)) - rmsDb (ref);
            // The music's own highs must not be pumped by the bass: measure the treble envelope
            const auto hiOut = highPass (out, 6000.0), hiRef = highPass (ref, 6000.0);
            // (peak-to-peak variation of the treble level, in 10 ms windows, relative to the input's treble)
            double hiMax = -1e9, hiMin = 1e9;
            const int win = 480;
            for (size_t s = 0; s + (size_t) win < hiOut.size(); s += (size_t) win)
            {
                double eo = 0, er = 0;
                for (int i = 0; i < win; ++i) { eo += hiOut[s + (size_t) i] * hiOut[s + (size_t) i]; er += hiRef[s + (size_t) i] * hiRef[s + (size_t) i]; }
                const double r = 10.0 * std::log10 (eo / er);
                hiMax = std::max (hiMax, r); hiMin = std::min (hiMin, r);
            }
            const double worstPump = hiMax - hiMin;
            // Limits: Analog must stay composed; Tube is allowed what the old Tube did at knob 50
            // (3.1 dB, measured with its timing fixed), and less than the old Tube did at 100 (5.4 dB)
            const bool isTube = cfg.first == Which::tube, is100 = cfg.second == 100.0;
            // Intensity 50 (default) must stay close to the original single-instance limits.
            // Intensity 100 is three stacked instances at full drive on +8 dBFS bass: it audibly
            // saturates, but must stay clearly better than the old broken Analog (grit -32 dB).
            const double gritLimit = is100 ? -34.0 : -40.0;
            // (Tube 100 now drives 133: a third beyond the old maximum, so a bit more movement is allowed)
            const double pumpLimit = isTube ? (is100 ? 8.0 : 4.5) : (is100 ? 3.5 : 2.0);
            const std::string label = std::string (name (cfg.first)) + " " + num (cfg.second, 0);
            std::printf ("       %-10s level %+.2f dB, peak %+.1f dBFS, added grit above 6 kHz %.1f dB, treble pumping %.2f dB\n",
                         label.c_str(), levelDb, db (outPeak), gritDb, worstPump);
            check (label + ": stable (finite, no runaway peaks)", finite && outPeak < 2.0 * boostedPeak);
            // (Analog compresses the +8 dBFS boosted bass: that's its saturation, not a collapse)
            const double minLevel = cfg.first == Which::analog ? (is100 ? -4.6 : -3.0) : -2.0;
            const double maxLevel = isTube ? (is100 ? 1.6 : 1.0) : 1.0;
            check (label + ": the boosted bass holds together (level within " + num (minLevel, 1) + " / +" + num (maxLevel, 1) + " dB)" + (isTube ? "" : "; old Analog 50: -4.7 dB"),
                   levelDb > minLevel && levelDb < maxLevel, num (levelDb, 2) + " dB");
            check (label + ": no crackle (added content above 6 kHz < " + num (gritLimit, 0) + " dB)" + (isTube ? "" : "; old Analog: -32 dB"), gritDb < gritLimit, num (gritDb) + " dB");
            check (label + ": treble barely modulated by the bass (< " + num (pumpLimit, 1) + " dB peak to peak)", worstPump < pumpLimit, num (worstPump, 2) + " dB");
        }
    }

    std::puts ("Pure loud bass must not crackle: 40/55/80 Hz chord at +12 dBFS peak, Analog 100");
    {
        std::vector<double> sig ((size_t) (2 * N));
        for (size_t i = 0; i < sig.size(); ++i)
            sig[i] = 4.0 / 3.0 * (std::sin (2 * pi * 40.0 * i / fs) + std::sin (2 * pi * 55.0 * i / fs + 1.0) + std::sin (2 * pi * 80.0 * i / fs + 2.0));
        const auto out = processAligned (sig, 2.0, 0.0);
        const std::vector<double> tail (out.begin() + N, out.end());
        const std::vector<double> inTail (sig.begin() + N, sig.end());
        const double hfDb = rmsDb (highPass (tail, 3000.0)) - rmsDb (inTail);
        check ("nothing above 3 kHz (< -65 dB; old version: -53 dB): no crackle, no grit", hfDb < -65.0, num (hfDb) + " dB");
    }

    std::puts ("Intensity 100 = two single-pass instances stacked (voice-like signal, peaks -5 dBFS)");
    {
        // A male-voice-like test signal: ~110 Hz glottal buzz with formants, syllable envelope
        const int len = 3 * N;
        std::vector<double> voice ((size_t) len);
        double phase = 0.0;
        for (int i = 0; i < len; ++i)
        {
            const double t = i / fs;
            const double f0 = 110.0 * (1.0 + 0.04 * std::sin (2.0 * pi * 0.7 * t));
            phase += 2.0 * pi * f0 / fs;
            double x = 0.0;
            for (int h = 1; h * f0 < 8000.0; ++h)
            {
                const double fh = h * f0;
                const double formant = 1.0 + 3.0 * std::exp (-std::pow ((fh - 600.0) / 250.0, 2.0))
                                           + 2.0 * std::exp (-std::pow ((fh - 1200.0) / 300.0, 2.0))
                                           + 1.0 * std::exp (-std::pow ((fh - 2600.0) / 400.0, 2.0));
                x += formant / h * std::sin (h * phase);
            }
            const double syllable = std::pow (std::max (0.0, std::sin (pi * 3.3 * t)), 1.5) * (0.6 + 0.4 * std::sin (2.0 * pi * 0.45 * t));
            voice[(size_t) i] = x * syllable;
        }
        double vpeak = 0; for (double v : voice) vpeak = std::max (vpeak, std::abs (v));
        for (auto& v : voice) v *= std::pow (10.0, -5.0 / 20.0) / vpeak;
        std::printf ("       voice: peak -5.0 dBFS, RMS %.1f dBFS\n", rmsDb (voice));

        for (const Which w : { Which::analog, Which::tube })
        {
            const double amount = amountFor (w, 100.0);
            const double aA = w == Which::analog ? amount : 0.0, tA = w == Which::tube ? amount : 0.0;

            // New: one instance (three passes inside)
            const auto single = processAligned (voice, aA, tA);

            // Reference: three single-pass instances in series, each with its own latency
            std::vector<double> stacked = voice;
            for (int inst = 0; inst < colour::numStages; ++inst)
            {
                ColourStage one; one.prepare (fs, colour::AnalogVoicing {}, colour::TubeVoicing {}, 1);
                ColourChannel ch;
                std::vector<double> out (stacked.size());
                for (size_t i = 0; i < stacked.size() + (size_t) ColourStage::latencySamples; ++i)
                {
                    const double y = one.process (ch, i < stacked.size() ? stacked[i] : 0.0, aA, tA);
                    if (i >= (size_t) ColourStage::latencySamples) out[i - (size_t) ColourStage::latencySamples] = y;
                }
                stacked = out;
            }

            double eAdded = 0, eErr = 0, eNew = 0;
            for (size_t i = (size_t) N; i < voice.size() - 200; ++i)
            {
                const double addStack = stacked[i] - voice[i], addNew = single[i] - voice[i];
                eAdded += addStack * addStack; eNew += addNew * addNew;
                eErr += (single[i] - stacked[i]) * (single[i] - stacked[i]);
            }
            const double colourDb = 10.0 * std::log10 (eAdded / std::pow (10.0, rmsDb (voice) / 10.0) / (double) (voice.size() - 200 - (size_t) N));
            const double strength = 10.0 * std::log10 (eNew / eAdded);
            const double mismatch = 10.0 * std::log10 (eErr / eAdded);
            std::vector<double> tailIn (voice.begin() + N, voice.end()), tailOut (single.begin() + N, single.end());
            const double voiceLevel = rmsDb (tailOut) - rmsDb (tailIn);
            std::printf ("       %-6s 100: colour of stacked is %.1f dB below the voice; new single instance: %+.2f dB vs stacked, difference %.1f dB, voice level %+.2f dB\n",
                         name (w), colourDb, strength, mismatch, voiceLevel);
            check (std::string (name (w)) + " 100: voice loudness unchanged (within 0.5 dB)", std::abs (voiceLevel) < 0.5, num (voiceLevel, 2) + " dB");
            check (std::string (name (w)) + " 100: as strong as stacked instances (within 1.5 dB)", std::abs (strength) < 1.5, num (strength, 2) + " dB");
            check (std::string (name (w)) + " 100: same colour as stacked instances (difference < -15 dB)", mismatch < -15.0, num (mismatch) + " dB");
        }
    }

    std::puts ("Level matching on music (so it can't sound better just by being louder)");
    {
        for (double rmsLevel : { -18.0, -10.0 })
        {
            const auto sig = musicSignal (rmsLevel, 2 * N);
            const std::vector<double> ref (sig.begin() + N, sig.end());
            for (const auto& cfg : { std::pair<Which, double> { Which::analog, 50.0 }, { Which::analog, 100.0 }, { Which::tube, 50.0 }, { Which::tube, 100.0 } })
            {
                const double amount = amountFor (cfg.first, cfg.second);
                const auto all = processAligned (sig, cfg.first == Which::analog ? amount : 0.0, cfg.first == Which::tube ? amount : 0.0);
                const std::vector<double> out (all.begin() + N, all.end());
                const double diff = rmsDb (out) - rmsDb (ref);
                const std::string label = std::string (name (cfg.first)) + " " + num (cfg.second, 0) + ", music at " + num (rmsLevel, 0) + " dBFS RMS";
                const bool hotOk = cfg.first == Which::tube && cfg.second == 100.0;
                // (very loud material, -10 dBFS RMS, is compressed by Analog: allowed down to -2.5 dB)
                const double low = rmsLevel > -12.0 && cfg.first == Which::analog ? -2.5 : (cfg.second == 100.0 ? -1.5 : -1.0);
                check (label + ": level within " + num (low, 1) + (hotOk ? " / +1 dB" : " / +0.5 dB"),
                       diff > low && diff < (hotOk ? 1.0 : 0.5), num (diff, 2) + " dB");
            }
        }
    }

    std::puts ("Analog top softening (the only linear colour), tiny signal");
    {
        auto responseDb = [&] (double freq, double intensity)
        {
            ColourStage stage; stage.prepare (fs);
            ColourChannel ch;
            double sIn = 0, sOut = 0;
            std::vector<double> hist;
            const double tiny = 1e-4;
            for (int i = 0; i < 40000; ++i)
            {
                const double x = tiny * std::sin (2.0 * pi * freq * i / fs);
                hist.push_back (x);
                const double y = stage.process (ch, x, analogAmountFromIntensity (intensity), 0.0);
                if (i > 20000) { sIn += x * x; sOut += y * y; }
            }
            return 10.0 * std::log10 (sOut / sIn);
        };
        const double hi50 = responseDb (18000.0, 50), hi100 = responseDb (18000.0, 100), mid = responseDb (1000.0, 100), lo = responseDb (40.0, 100);
        std::printf ("       18 kHz: %+.2f dB (50) %+.2f dB (100);  1 kHz %+.2f dB;  40 Hz %+.2f dB\n", hi50, hi100, mid, lo);
        // (relative to 1 kHz: the level match lifts all quiet signals a little, evenly)
        check ("very top gently softened (-0.5 to -3.5 dB at 18 kHz, relative to 1 kHz)", hi100 - mid < -0.5 && hi100 - mid > -3.5 && hi50 < hi100 + 2.0 && hi50 - mid > hi100 - mid,
               num (hi100 - mid, 2) + " dB");
        check ("lows and mids treated alike for small signals (40 Hz vs 1 kHz within 0.1 dB); quiet lift < 1.6 dB", std::abs (lo - mid) < 0.1 && mid < 1.6,
               num (mid, 3) + " / " + num (lo, 3) + " dB");
    }

    std::puts ("Switching: Digital / Analog / Tube and Intensity 0 / 100, every 0.1 s (smoothed like the plugin)");
    {
        ColourStage stage; stage.prepare (fs);
        ColourChannel ch;
        Smoother a, t;
        a.prepare (fs, 0.008); t.prepare (fs, 0.008);
        Svf f1, f2, f3, f4;
        const auto c1 = highPassCoeffs (3000.0, butterworth4Q1, fs), c2 = highPassCoeffs (3000.0, butterworth4Q2, fs);
        double hf = 0, peak = 0;
        for (int i = 0; i < 48000 * 4; ++i)
        {
            if (i % 5120 == 0)
            {
                const int step = i / 5120, mode = step % 3;
                const double k = (step / 3) % 2 == 0 ? 100.0 : (step % 2 == 0 ? 0.0 : 37.0);
                a.setTarget (mode == 1 ? analogAmountFromIntensity (k) : 0.0);
                t.setTarget (mode == 2 ? tubeAmountFromIntensity (k) : 0.0);
            }
            const double y = stage.process (ch, 0.5 * std::sin (2.0 * pi * 100.0 * i / fs), a.next(), t.next());
            const double h = f4.process (f3.process (f2.process (f1.process (y, c1), c2), c1), c2);
            if (i > 2000) { hf = std::max (hf, std::abs (h)); peak = std::max (peak, std::abs (y)); }
        }
        check ("100 Hz tone: no clicks (content above 3 kHz < -100 dB of peak)", db (hf / peak) < -100.0, num (db (hf / peak)) + " dB");
    }

    std::puts ("Hidden tone curves (Analog / Tube): shape, Intensity scaling, level trim");
    {
        struct Curve { const char* name; const tone::Band* bands; int n; double userTrimAt50; };
        const Curve curves[] = { { "Tube", tone::tubeBands, tone::numTubeBands, -1.2 }, { "Analog", tone::analogBands, tone::numAnalogBands, -2.0 } };

        // The curves at Intensity 50 are exactly as specified
        check ("Tube curve at 50 (Beta): bell 134 Hz +2.5 dB Q 1.10, bell 466 Hz +1.85 dB Q 0.92, high shelf 4 kHz +1.4 dB Q 1.32",
               tone::numTubeBands == 3
               && tone::tubeBands[0].shape == tone::bell && tone::tubeBands[0].freq == 134.0 && tone::tubeBands[0].gainDbAt50 == 2.5 && tone::tubeBands[0].q == 1.10
               && tone::tubeBands[1].shape == tone::bell && tone::tubeBands[1].freq == 466.0 && tone::tubeBands[1].gainDbAt50 == 1.85 && tone::tubeBands[1].q == 0.92
               && tone::tubeBands[2].shape == tone::highShelf && tone::tubeBands[2].freq == 4000.0 && tone::tubeBands[2].gainDbAt50 == 1.4 && tone::tubeBands[2].q == 1.32);
        check ("Analog curve at 50 (Beta 2.3): low shelf 80 Hz +1.7 Q 0.70, bells 220 Hz +1.4 Q 0.80 / 1 kHz -1.0 Q 0.90 / 5 kHz +1.2 Q 1.00, high shelf 12 kHz +1.15 Q 0.70",
               tone::numAnalogBands == 5
               && tone::analogBands[0].shape == tone::lowShelf && tone::analogBands[0].freq == 80.0 && tone::analogBands[0].gainDbAt50 == 1.7 && tone::analogBands[0].q == 0.70
               && tone::analogBands[1].shape == tone::bell && tone::analogBands[1].freq == 220.0 && tone::analogBands[1].gainDbAt50 == 1.4 && tone::analogBands[1].q == 0.80
               && tone::analogBands[2].shape == tone::bell && tone::analogBands[2].freq == 1000.0 && tone::analogBands[2].gainDbAt50 == -1.0 && tone::analogBands[2].q == 0.90
               && tone::analogBands[3].shape == tone::bell && tone::analogBands[3].freq == 5000.0 && tone::analogBands[3].gainDbAt50 == 1.2 && tone::analogBands[3].q == 1.00
               && tone::analogBands[4].shape == tone::highShelf && tone::analogBands[4].freq == 12000.0 && tone::analogBands[4].gainDbAt50 == 1.15 && tone::analogBands[4].q == 0.70);

        // Each band lands exactly at its gain (bells at the centre, shelves fully beyond their midpoint)
        // at 50, twice that at 100, nothing at 0
        for (const auto& c : curves)
        {
            double worst = 0.0;
            for (int b = 0; b < c.n; ++b)
                for (double amount : { 0.0, 1.0, 2.0 })
                {
                    const auto& band = c.bands[b];
                    const auto k = tone::bandCoeffs (band, amount, fs);
                    const double at = band.shape == tone::bell ? band.freq : band.shape == tone::lowShelf ? 22.0 : 21000.0;
                    const double want = band.gainDbAt50 * amount * (band.shape == tone::bell ? 1.0 : 1.0);
                    const double got = svfMagnitudeDb (k, at, fs);
                    // (a shelf only reaches its full gain far beyond its midpoint: allow for that)
                    worst = std::max (worst, std::abs (got - want) / (band.shape == tone::bell ? 1.0 : 6.0));
                }
            check (std::string (c.name) + ": gains as designed at 50, doubled at 100, gone at 0", worst < 0.02, num (worst, 3) + " dB");
        }

        // Measured through the real filters: a quiet sine at each band's frequency
        for (const auto& c : curves)
        {
            double worst = 0.0;
            for (double amount : { 0.5, 1.0, 2.0 })
                for (int b = 0; b < c.n; ++b)
                {
                    const double f = c.bands[b].freq;
                    const int k = binFor (std::min (f, 15000.0));
                    std::vector<double> in ((size_t) N);
                    for (int i = 0; i < N; ++i) in[(size_t) i] = 0.1 * std::sin (2.0 * pi * k * i / N);
                    const auto out = throughTone (c.bands, c.n, amount, in);
                    const double got = rmsDb (std::vector<double> (out.begin() + N / 2, out.end())) - rmsDb (std::vector<double> (in.begin() + N / 2, in.end()));
                    ToneCurve model; model.prepare (c.bands, c.n, fs); model.setAmount (amount);
                    double want = model.trimDbFor (amount);
                    for (int j = 0; j < c.n; ++j) want += svfMagnitudeDb (tone::bandCoeffs (c.bands[j], amount, fs), k * fs / N, fs);
                    worst = std::max (worst, std::abs (got - want));
                }
            check (std::string (c.name) + ": what you hear is exactly the curve plus its trim", worst < 0.01, num (worst, 4) + " dB");
        }

        // Amount 0: the input comes back untouched, bit for bit
        {
            const auto in = musicSignal (-18.0, 20000);
            const auto out = throughTone (tone::tubeBands, tone::numTubeBands, 0.0, in);
            check ("Intensity 0: the curve is gone (bit-identical)", out == in);
        }

        // Loudness: voice and mixes stay where they were, at every Intensity
        const auto voice = voiceSignal (48000 * 4);
        const auto pink = pinkNoise (48000 * 4);
        const auto music = musicSignal (-18.0, 48000 * 4);
        for (const auto& c : curves)
        {
            ToneCurve model; model.prepare (c.bands, c.n, fs);
            std::printf ("        %s trim: ", c.name);
            for (double k : { 0.0, 25.0, 50.0, 75.0, 100.0 })
                std::printf ("%g -> %+.2f dB   ", k, model.trimDbFor (k / 50.0));
            std::printf ("(suggested at 50: %+.1f dB)\n", c.userTrimAt50);

            double worst = 0.0;
            std::string detail;
            for (double k : { 10.0, 25.0, 50.0, 75.0, 100.0 })
            {
                const double a = k / 50.0;
                const double dv = loudnessDb (throughTone (c.bands, c.n, a, voice)) - loudnessDb (voice);
                const double dp = loudnessDb (throughTone (c.bands, c.n, a, pink)) - loudnessDb (pink);
                const double dm = loudnessDb (throughTone (c.bands, c.n, a, music)) - loudnessDb (music);
                // Beta 2.3: within 0.5 dB up to Intensity 50; 0.75 dB above (the curves now tilt a little
                // more towards the bass, so bass-heavy and voice-heavy material can't both be matched exactly)
                const double allowed = k <= 50.0 ? 0.5 : 0.75;
                worst = std::max ({ worst, std::abs (dv) / allowed * 0.5, std::abs (dp) / allowed * 0.5, std::abs (dm) / allowed * 0.5 });
                if (k == 50.0 || k == 100.0)
                    detail += "@" + num (k, 0) + ": voice " + num (dv, 2) + " mix " + num (dp, 2) + " music " + num (dm, 2) + "  ";
            }
            check (std::string (c.name) + ": loudness on voice and mixes within 0.5 dB up to Intensity 50, 0.75 dB above", worst <= 0.5, detail);
        }

        // Turning Intensity while the curve is on: smooth, no clicks
        {
            ToneCurve tubeC, anC; tubeC.prepare (tone::tubeBands, tone::numTubeBands, fs); anC.prepare (tone::analogBands, tone::numAnalogBands, fs);
            ToneCurve::Channel c1, c2;
            Smoother a, t; a.prepare (fs, 0.008); t.prepare (fs, 0.008);
            Svf f1, f2, f3, f4;
            const auto k1 = highPassCoeffs (3000.0, butterworth4Q1, fs), k2 = highPassCoeffs (3000.0, butterworth4Q2, fs);
            double hf = 0, peak = 0;
            for (int i = 0; i < 48000 * 3; ++i)
            {
                if (i % 4800 == 0) { const int step = i / 4800; a.setTarget (step % 2 ? 2.0 : 0.0); t.setTarget (step % 3 == 0 ? 2.0 : 0.0); }
                anC.setAmount (a.next()); tubeC.setAmount (t.next());
                const double y = tubeC.process (c2, anC.process (c1, 0.5 * std::sin (2.0 * pi * 100.0 * i / fs)));
                const double h = f4.process (f3.process (f2.process (f1.process (y, k1), k2), k1), k2);
                if (i > 2000) { hf = std::max (hf, std::abs (h)); peak = std::max (peak, std::abs (y)); }
            }
            check ("Intensity slammed 0 <-> 100: no clicks (content above 3 kHz < -100 dB of peak)", db (hf / peak) < -100.0, num (db (hf / peak)) + " dB");
        }
    }

    std::puts ("DC: the asymmetric curves make DC; it must be blocked");
    {
        for (const Which w : { Which::analog, Which::tube })
        {
            const auto out = renderSine (w, 100.0, binFor (100.0), 0.0);
            double mean = 0; for (double v : out) mean += v;
            mean /= (double) out.size();
            check (std::string (name (w)) + " 100 at 0 dBFS: DC offset below -80 dBFS", db (std::abs (mean)) < -80.0, num (db (std::abs (mean))) + " dBFS");
        }
    }

    std::printf ("\n%s (%d failures)\n", failures ? "COLOUR TESTS FAILED" : "ALL COLOUR TESTS PASSED", failures);
    return failures ? 1 : 0;
}
