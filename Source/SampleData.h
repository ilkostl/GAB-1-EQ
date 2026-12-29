#pragma once
// One sample in memory, and everything the engine wants to know about it. Plain C++, no JUCE.

#include "Dsp/Filters.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace gab
{
// what the RING knob copies from a sample: how fast its body (t) and its wires (tw) die away, how bright its noise is (lo to hi),
// its overtones and how much of it is noise
struct Character { double t = 1.2, tw = .8, lo = 1000, hi = 9000, o[3] { .8, .5, .2 }, noise = .6; };

// gains worked out so far that even out tuning and tone (see evenGain in Engine.cpp)
struct Even { int semi = 0, ct = 0, tg = 0, q = 0, f = 0, slope = 0; double g = 1; };

// One side of a sample. Copies share the same memory, so several plugins that play the same file need it only once.
class Audio
{
public:
    Audio() = default;
    Audio (std::vector<float> v) : p (v.empty() ? nullptr : std::make_shared<const std::vector<float>> (std::move (v))) {}
    const float* data() const { return p ? p->data() : nullptr; }
    size_t size() const { return p ? p->size() : 0; }
    bool empty() const { return p == nullptr; }
    float operator[] (size_t i) const { return (*p)[i]; }
    const float* begin() const { return data(); }
    const float* end() const { return data() + size(); }

private:
    std::shared_ptr<const std::vector<float>> p;
};

// LOOP SUSTAIN. a, b: start and end, as a part of the sample, or automatic; x: crossfade, as a part of the loop; m: LEVEL MATCH, 0 to 1;
// f: FADE OUT, 0 = none, 1 = as fast as the sample itself fades
struct HoldParams { bool on = false, automatic = true; double a = .3, b = .8, x = .6, m = 1, f = 0; };

// The middle of a sample goes round with a long crossfade. LEVEL MATCH follows the level all through the loop, lows and highs apart, because a piano
// gets darker as it fades, and holds both where they were at the start
constexpr int LG = 512, LSPLIT = 900;
struct PadLoop
{
    HoldParams key; bool made = false, ok = false, rev = false; int users = 0; unsigned age = 0;
    double ma = 1, ls = 0, le = 0, X = 1, c = 0, fl = 0, fh = 0; int g0 = 0, n = 0; std::vector<float> gl, gh;
    // what lows or highs are multiplied by at a place in the loop
    double gain (const std::vector<float>& a, double p) const { const double u = std::max (0.0, std::min (n - 1.001, p / LG - .5 - g0)); const auto i = (size_t) u; return a[i] + ((double) a[i + 1] - a[i]) * (u - (double) i); }
};

struct Sample
{
    int slot = -1;                   // its place in the engine's table
    mutable std::array<Even, 128> even; mutable int evenN = 0; // audio thread only
    std::string id;
    Audio l, r;                      // r is empty for mono
    int n = 0;
    double on = 0, f0 = 180, pk = 1; // where the hit gets loud, strongest low tone, peak
    double rt = 1;                   // this rate / the file's own rate
    double ls = 0, le = 0;           // loop of the file, in samples as they are here; le = 0: no loop
    bool hasCharacter = false;
    Character rg;
    double al[2] { .3, .8 };         // the part that sounds steadily, for the automatic loop
    std::vector<float> wave;         // the picture of it
    double top = 0;                  // the loudest moment of both sides
    std::vector<float> be[2];        // energy of its lows and highs in steps of 512 samples
    // Loops worked out so far, for four different settings at once. Audio thread only, in memory taken by loopSpace()
    mutable std::array<PadLoop, 4> loops; mutable std::vector<double> loopTmp; mutable unsigned loopAge = 0;
    void loopSpace();
    size_t bytes() const { return (l.size() + r.size()) * sizeof (float); }
};

// fills in on, f0, pk, the character and what LOOP SUSTAIN needs
void study (Sample&, double sr);
void bandEnv (Sample&, double sr);

// the loop of a sample for these settings; worked out the first time they are asked for. Never null; users counts the voices in it
PadLoop* padLoop (const Sample&, const HoldParams&, bool reversed, double sr);
bool padLoopReady (const Sample&, const HoldParams&);

// the sounds that need no files: kick.h, snare.s, ep.h.60 ...
std::vector<float> builtIn (const std::string& name, double sr);

// high-quality sample rate conversion (windowed sinc), for the moment a sample is loaded
std::vector<float> resample (const std::vector<float>& in, double from, double to);

// two samples blended in one hit: how far to shift the second so both peaks land together, whether to flip it, and their energies
struct Pair { double lag = 0, inv = 1, aa = 0, bb = 0, ab = 0; bool has = false; };
Pair pairOf (const Sample& a, const Sample& b, double sr);
} // namespace gab
