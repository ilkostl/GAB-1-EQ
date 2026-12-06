// Tests of the Analog / Tube colour stage on its own (plain C++, no JUCE).
// Build:  g++ -std=c++17 -O2 -ISource Tests/ColourTest.cpp -o ColourTest
// Prints the numbers it measures, and fails (exit code 1) if any check fails.

#include "ColourStage.h"
#include <cstdio>
#include <complex>
#include <vector>
#include <string>

using namespace gab1;

static int failures = 0;
static const double fs = 48000.0;
static const int N = 65536;

static void check (const char* what, bool ok, const std::string& detail = {})
{
    std::printf ("%s %-64s %s\n", ok ? "  ok " : "FAIL ", what, detail.c_str());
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

// Magnitude spectrum (linear, amplitude-scaled) of N samples; coherent signals need no window
static std::vector<double> spectrum (const std::vector<double>& x)
{
    std::vector<std::complex<double>> a (x.begin(), x.end());
    fft (a);
    std::vector<double> m (N / 2 + 1);
    for (int i = 0; i <= N / 2; ++i)
        m[(size_t) i] = 2.0 * std::abs (a[(size_t) i]) / N;
    return m;
}

static double db (double v) { return 20.0 * std::log10 (std::max (v, 1e-15)); }

enum class Which { analog, tube };

// Runs a sine (coherent: bin k) through the colour stage. Returns the output (input + colour).
static std::vector<double> render (Which which, double amount, int k, double peak, bool naive = false,
                                   double* rmsIn = nullptr, double* rmsOut = nullptr)
{
    ColourStage stage;
    stage.prepare (fs);
    ColourChannel ch;
    colour::Saturator naiveState;
    const int warm = 16384;
    std::vector<double> out ((size_t) N);
    double sIn = 0, sOut = 0;

    for (int i = 0; i < warm + N; ++i)
    {
        const double x = peak * std::sin (2.0 * pi * (double) k * (double) i / (double) N);
        double y;
        if (naive)
            y = x + stage.processPlain (naiveState, x, amount, which == Which::tube);
        else
            y = stage.process (ch, x, which == Which::analog ? amount : 0.0, which == Which::tube ? amount : 0.0);

        if (i >= warm)
        {
            out[(size_t) (i - warm)] = y;
            sIn += x * x;
            sOut += y * y;
        }
    }
    if (rmsIn)  *rmsIn  = 10.0 * std::log10 (sIn / N);
    if (rmsOut) *rmsOut = 10.0 * std::log10 (sOut / N);
    return out;
}

struct Harmonics { double fund, hd2, hd3, thdPct; };

static Harmonics measure (const std::vector<double>& y, int k)
{
    const auto m = spectrum (y);
    Harmonics h {};
    h.fund = m[(size_t) k];
    h.hd2 = db (m[(size_t) (2 * k)] / h.fund);
    h.hd3 = db (m[(size_t) (3 * k)] / h.fund);
    double sum = 0;
    for (int n = 2; n * k < N / 2; ++n)
        sum += m[(size_t) (n * k)] * m[(size_t) (n * k)];
    h.thdPct = 100.0 * std::sqrt (sum) / h.fund;
    return h;
}

// Level of everything that is not a true harmonic of the sine (i.e. folded-back alias products),
// relative to the fundamental. Bins next to true harmonics are skipped. Only the audible range
// (below 20 kHz) counts: anything above that cannot be heard.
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
    skip[0] = 1; skip[1] = 1; skip[2] = 1; // DC area
    double worst = 0;
    const int lastAudible = (int) (20000.0 / fs * N);
    for (int b = 0; b <= lastAudible; ++b)
        if (! skip[(size_t) b]) worst = std::max (worst, m[(size_t) b]);
    return db (worst / m[(size_t) k]);
}

int main()
{
    const int k1k = 1365;   // 999.8 Hz
    const double peak9 = std::pow (10.0, -9.0 / 20.0);

    std::puts ("Amount 0 adds nothing");
    {
        ColourStage stage;
        stage.prepare (fs);
        // The caller skips the stage at 0; if it were called with tiny amounts it must be tiny too
        ColourChannel ch;
        double worst = 0;
        for (int i = 0; i < 20000; ++i)
        {
            const double x = 0.5 * std::sin (0.05 * i);
            const double y = stage.process (ch, x, 1e-6, 1e-6);
            worst = std::max (worst, std::abs (y - x));
        }
        check ("amount 1e-6: difference stays below -110 dB", db (worst) < -110.0, num (db (worst)) + " dB");
    }

    std::puts ("Harmonics, 1 kHz sine at -9 dBFS peak");
    Harmonics an50, an100, tu50, tu100;
    {
        an50 = measure (render (Which::analog, 1.0, k1k, peak9), k1k);
        an100 = measure (render (Which::analog, 2.0, k1k, peak9), k1k);
        tu50 = measure (render (Which::tube, 1.0, k1k, peak9), k1k);
        tu100 = measure (render (Which::tube, 2.0, k1k, peak9), k1k);
        std::printf ("       Analog 50:  2nd %6.1f dB  3rd %6.1f dB  THD %.2f %%\n", an50.hd2, an50.hd3, an50.thdPct);
        std::printf ("       Analog 100: 2nd %6.1f dB  3rd %6.1f dB  THD %.2f %%\n", an100.hd2, an100.hd3, an100.thdPct);
        std::printf ("       Tube   50:  2nd %6.1f dB  3rd %6.1f dB  THD %.2f %%\n", tu50.hd2, tu50.hd3, tu50.thdPct);
        std::printf ("       Tube   100: 2nd %6.1f dB  3rd %6.1f dB  THD %.2f %%\n", tu100.hd2, tu100.hd3, tu100.thdPct);

        check ("Analog 50: warm but clean (THD 0.3 - 1.0 %)", an50.thdPct > 0.3 && an50.thdPct < 1.0, num (an50.thdPct, 2) + " %");
        check ("Analog 100: stronger, still not distortion (THD < 3.5 %)", an100.thdPct > an50.thdPct * 1.8 && an100.thdPct < 3.5, num (an100.thdPct, 2) + " %");
        check ("Tube 50: warm (THD 1 - 2.5 %)", tu50.thdPct > 1.0 && tu50.thdPct < 2.5, num (tu50.thdPct, 2) + " %");
        check ("Tube 100: stronger, still not distortion (THD < 5.5 %)", tu100.thdPct > tu50.thdPct * 1.8 && tu100.thdPct < 5.5, num (tu100.thdPct, 2) + " %");
        check ("Tube is mostly 2nd harmonic", tu50.hd2 > tu50.hd3 + 15.0, "2nd " + num (tu50.hd2) + " dB, 3rd " + num (tu50.hd3) + " dB");
        check ("Analog is mostly 3rd harmonic", an50.hd3 > an50.hd2 + 3.0, "3rd " + num (an50.hd3) + " dB, 2nd " + num (an50.hd2) + " dB");
        check ("fundamental barely moves at 100 (Analog < 0.6 dB, Tube < 0.1 dB)",
               std::abs (db (an100.fund / peak9)) < 0.6 && std::abs (db (tu100.fund / peak9)) < 0.1,
               num (db (an100.fund / peak9), 3) + " / " + num (db (tu100.fund / peak9), 3) + " dB");
    }

    std::puts ("Level dependence (quiet signals stay clean)");
    {
        const auto quiet = measure (render (Which::tube, 1.0, k1k, std::pow (10.0, -30.0 / 20.0)), k1k);
        const auto loud = measure (render (Which::tube, 1.0, k1k, std::pow (10.0, -3.0 / 20.0)), k1k);
        std::printf ("       Tube 50: THD %.3f %% at -30 dBFS, %.2f %% at -9 dBFS, %.2f %% at -3 dBFS\n",
                     quiet.thdPct, tu50.thdPct, loud.thdPct);
        check ("quiet signal is much cleaner than loud", quiet.thdPct < tu50.thdPct * 0.15);
        check ("-3 dBFS still musical (THD < 5 %)", loud.thdPct < 5.0, num (loud.thdPct, 2) + " %");
    }

    std::puts ("Bass saturates more than treble (transformer behaviour), Analog 50 at -9 dBFS");
    {
        const int k60 = 82;     // 60.1 Hz
        const int k5k = 6827;   // 5.0 kHz
        const auto low = measure (render (Which::analog, 1.0, k60, peak9), k60);
        const auto high = measure (render (Which::analog, 1.0, 1365, peak9), 1365);
        std::printf ("       3rd harmonic: %.1f dB at 60 Hz, %.1f dB at 1 kHz\n", low.hd3, high.hd3);
        (void) k5k;
        check ("60 Hz makes clearly more 3rd harmonic than 1 kHz", low.hd3 > high.hd3 + 6.0);
    }

    std::puts ("Aliasing (folded-back products), peak -9 dBFS, relative to the fundamental");
    {
        for (const auto& t : { std::pair<const char*, int> { "9.1 kHz", 12424 }, { "15 kHz", 20480 } })
            for (const auto which : { Which::analog, Which::tube })
            {
                const double aa = aliasLevelDb (render (which, 2.0, t.second, peak9), t.second);
                const double naive = aliasLevelDb (render (which, 2.0, t.second, peak9, true), t.second);
                const std::string label = std::string (which == Which::analog ? "Analog 100" : "Tube 100") + ", " + t.first;
                std::printf ("       %-22s  oversampled %7.1f dB    plain curve %7.1f dB\n", label.c_str(), aa, naive);
                check ((label + ": alias products below -75 dB (audible range)").c_str(), aa < -75.0, num (aa) + " dB");
                check ((label + ": oversampling clearly better than plain curve").c_str(), aa < naive - 6.0);
            }
    }

    std::puts ("Level matching (music level must not change, so it can't just sound better because it is louder)");
    {
        // A chord-like signal at about -18 dBFS RMS, through each mode at 50 and 100
        std::vector<double> sig ((size_t) N);
        const double notes[] = { 82.41, 110.0, 146.83, 220.0, 329.63 };
        for (int i = 0; i < N; ++i)
        {
            double x = 0;
            for (double f0 : notes)
                for (int h = 1; f0 * h < 18000.0; ++h)
                    x += 1.0 / std::pow ((double) h, 1.3) * std::sin (2.0 * pi * f0 * h * i / fs + h * f0);
            sig[(size_t) i] = x;
        }
        double sum = 0;
        for (double v : sig) sum += v * v;
        const double scale = std::pow (10.0, -18.0 / 20.0) / std::sqrt (sum / N);
        for (auto& v : sig) v *= scale;

        for (const auto which : { Which::analog, Which::tube })
            for (double amount : { 1.0, 2.0 })
            {
                ColourStage stage;
                stage.prepare (fs);
                ColourChannel ch;
                double sIn = 0, sOut = 0;
                for (int pass = 0; pass < 2; ++pass)
                    for (int i = 0; i < N; ++i)
                    {
                        const double y = stage.process (ch, sig[(size_t) i], which == Which::analog ? amount : 0.0,
                                                        which == Which::tube ? amount : 0.0);
                        if (pass == 1) { sIn += sig[(size_t) i] * sig[(size_t) i]; sOut += y * y; }
                    }
                const double diff = 10.0 * std::log10 (sOut / sIn);
                const std::string label = std::string (which == Which::analog ? "Analog " : "Tube ") + (amount == 1.0 ? "50" : "100");
                check ((label + ": RMS level change within 1 dB, never louder").c_str(), diff < 0.2 && diff > -1.0, num (diff, 2) + " dB");
            }
    }

    std::puts ("Analog tilt (the only linear colour): frequency response at Intensity 50 and 100");
    {
        ColourStage stage;
        stage.prepare (fs);
        auto responseDb = [&] (double freq, double amount)
        {
            ColourChannel ch;
            double sIn = 0, sOut = 0;
            const double tiny = 1e-4; // far below any saturation
            for (int i = 0; i < 40000; ++i)
            {
                const double x = tiny * std::sin (2.0 * pi * freq * i / fs);
                const double y = stage.process (ch, x, amount, 0.0);
                if (i > 20000) { sIn += x * x; sOut += y * y; }
            }
            return 10.0 * std::log10 (sOut / sIn);
        };
        const double lo50 = responseDb (40.0, 1.0), hi50 = responseDb (18000.0, 1.0);
        const double lo100 = responseDb (40.0, 2.0), hi100 = responseDb (18000.0, 2.0);
        std::printf ("       at 40 Hz: %+.2f dB / %+.2f dB     at 18 kHz: %+.2f dB / %+.2f dB   (50 / 100)\n", lo50, lo100, hi50, hi100);
        check ("tilt is subtle (all within +/- 2 dB)", std::abs (lo100) < 2.0 && std::abs (hi100) < 2.0);
        check ("100 is double of 50", std::abs (lo100 - 2 * lo50) < 0.15 && std::abs (hi100 - 2 * hi50) < 0.15);
        check ("midrange (1 kHz) untouched", std::abs (responseDb (1000.0, 2.0)) < 0.1, num (responseDb (1000.0, 2.0), 3) + " dB");
    }

    std::printf ("\n%s (%d failures)\n", failures ? "COLOUR TESTS FAILED" : "ALL COLOUR TESTS PASSED", failures);
    return failures ? 1 : 0;
}
