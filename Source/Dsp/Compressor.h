#pragma once
// The drum compressor, from GAB-1 COMP (CompMath.h): stereo-linked peak detector, soft knee, and an envelope that works
// on the gain reduction itself. Ratio 4:1 and knee 6 dB are GAB-1 COMP's defaults. Plain C++, no JUCE.

#include "Filters.h"

namespace gab
{
inline double reductionDb (double level, double thr, double ratio = 4, double knee = 6)
{
    const double over = level - thr, slope = 1 - 1 / ratio;
    if (2 * over <= -knee) return 0;
    if (2 * over < knee) { const double t = over + .5 * knee; return slope * t * t / (2 * knee); }
    return slope * over;
}
inline double timeCoeff (double t, double sr) { return std::exp (-1 / (std::max (t, 1e-6) * sr)); }
// there is no output knob, so half of what a full-scale hit would lose is given back
inline double makeupDb (double thr) { return .5 * reductionDb (0, thr); }

struct CompParams { bool on = false; double thr = -18, att = .01, rel = .15, mix = 1; };

class Comp
{
public:
    explicit Comp (double rate) : sr (rate), k (1 - std::exp (-1 / (.008 * rate))) {}

    void set (const CompParams& q)
    {
        p = q; has = true; ac = timeCoeff (p.att, sr); rc = timeCoeff (p.rel, sr);
        if (! init) { init = true; w = p.on ? p.mix : 0; thr = p.thr; mk = makeupDb (p.thr); }
    }

    void run (float* L, float* R, int n)
    {
        if (! has) return;
        const double to = p.on ? p.mix : 0;
        if (! p.on && w < 1e-5) { w = 0; env = 0; thr = p.thr; mk = makeupDb (p.thr); return; }
        const double c = 2.302585092994046 / 20, mt = makeupDb (p.thr);
        for (int i = 0; i < n; ++i)
        {
            thr += (p.thr - thr) * k; mk += (mt - mk) * k; w += (to - w) * k;
            const double pk = std::max (std::abs ((double) L[i]), std::abs ((double) R[i])),
                         t = pk > 1e-6 ? reductionDb (8.685889638 * std::log (pk), thr) : 0;
            env = t + (t > env ? ac : rc) * (env - t);
            const double g = 1 + w * (std::exp ((mk - env) * c) - 1);
            L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g);
        }
    }

    void clear() { env = 0; }

private:
    CompParams p;
    double sr, k, ac = 0, rc = 0, env = 0, w = 0, thr = 0, mk = 0;
    bool init = false, has = false;
};
} // namespace gab
