#pragma once
// The sampler's sound engine: engine.js of the web app carried over to C++, function by function, in the same order.
// Plain C++, no JUCE. Nothing in here allocates or frees memory once it runs: strips, zones and samples are built elsewhere and
// handed over as shared pointers, and whoever built them keeps one pointer until the engine has let go of its own (see EngineHost).

#include "Dsp/Compressor.h"
#include "Dsp/Effects.h"
#include "Dsp/Rotary.h"
#include "Dsp/Shimmer.h"
#include "SampleData.h"
#include <array>
#include <bitset>
#include <cstdint>
#include <limits>
#include <memory>

namespace gab
{
constexpr int BLK = 128, MAXV = 128, POOL = MAXV + 50, FXN = 3, MAXPAIRS = 16, MAXSMOOTH = 64, MAXLFO = 32, MAXEG = 24, MAXPTS = 256, MAXFILT = 24;
constexpr double NONE = std::numeric_limits<double>::quiet_NaN();
inline bool given (double x) { return ! std::isnan (x); }

//====================================================================================================== what a strip is set to
struct HcParams { bool on = false; double f = 4500, slope = 6; };

struct PadParams { bool on = false, no5 = false; double fade = 1.5, fin = NONE, lv = NONE; }; // PAD HOLD: seconds from key to key and from silence, LEVEL

struct StripP
{
    bool inst = false, on = true, poly = true, rr = false, buzz = false, range = false, eqOn = true, hasComp = false, hasHc = false;
    int ch = 0, tr = 0, rs = 0, out = 0, choke = 0, rrn = 4, from = 21, to = 108;
    double bpm = 0, g = 1, pan = 0, f1 = 0, f2 = 0, f3 = 0, tune = 0, atk = .5, att = 0, rel = .16, cut = 20000, low = 0, ring = 0; // low: LOW CUT in Hz, 0 = off
    int fix = 0;                        // fixed velocity, 0 = off
    EqBand eq[4]; CompParams comp; HcParams hc; RotaryParams rot; HoldParams hold; PadParams pad; ShimmerParams sh;
};

// ---- SFZ modulation. A value is base + what is added at full velocity + controllers
struct Item { int c = 0; double amt = 0; int cu = 0; double sm = 0, st = 0; int si = -1; };
struct Val { double base = 0, vel = 0; std::vector<Item> items; };
enum Target { tP, tV, tA, tPan, tWid, tPos, tC1, tC2, tR1, tR2, tEq, tCount = tEq + 27 }; // tEq + 3 * (band - 1) + 0 g, 1 f, 2 w
struct To { int k = tP; Val v; };
struct Lfo { Val f, a, d; int w = 0; double ph = 0, n = 0, sc = 1, o = 0; std::vector<To> to; };
struct Pt { Val t, l; double k = 0; };
struct Adsr { double de = 0, st = 0, at = 0, ho = 0, dc = 0, su = 0, re = 0; };
struct AdsrV { Val de, st, at, ho, dc, su, re; };
struct Eg { bool points = false, main = false; int s = -1; AdsrV a; std::vector<Pt> p; std::vector<To> to; };
struct Rng { bool has = false; double a = 0, b = 0; };
struct CRange { int c = 0; double a = 0, b = 0; };
struct Xf { bool has = false, lin = false; Rng in, out; };
struct Xcc { int c = 0; double lo = 0, hi = 0; bool out = false, lin = false; };
enum class Trig { attack, release, releaseKey, first, legato, cc };

struct Mod
{
    Trig tr = Trig::attack;
    std::vector<CRange> ifs, oc;
    Rng ch, bd, bpm;
    bool hasSw = false; Rng swl; int swd = -1, swdn = -1, swup = -1, swpv = -1;
    bool vp = false, ns = false, mute = false, rev = false, dyn = false, f = false, hasEnv = false;
    int np = 0, po = 0, ct = 0;
    double ox = 0, end = NONE, dr = 0, ak = 0, akc = 60, ar = 0, pk = 0, pkc = 60, pvt = 0, pnr = 0, wd = 1, ps = 0, pv = 0, pr = 0, rd = 0;
    Val of, dl, vtc;
    std::vector<std::pair<double, double>> vc;
    Xf xk, xv; std::vector<Xcc> xc;
    AdsrV env;
    std::vector<std::pair<int, std::vector<Item>>> c;
    std::vector<Lfo> l; std::vector<Eg> e;
    bool after() const { return tr == Trig::release || tr == Trig::releaseKey; }
};

struct Curve { int k = 0; std::vector<std::pair<double, double>> p; };
struct SfzX
{
    std::vector<Mod> md; std::array<double, 128> cc; std::vector<Curve> cv; std::vector<std::pair<int, int>> sw; std::vector<int> on; bool rel = false;
    SfzX() { cc.fill (NONE); }
};

// ---- the samples of a strip
enum class Loop { unset, none, oneShot, cont, sustain };
struct ZFilter { int kind = 0, poles = 2, i = 0; double c = 0, r = 0, v = 0, k = 0, x = 0, kc = 60, g = 0; }; // kind: 0 unknown, 1 lpf, 2 hpf, 3 bpf, 4 brf, 5 lsh, 6 hsh, 7 peq
struct ZBand { int i = 1, t = 0; double f = 1000, g = 0, w = 1, vg = 0, vf = 0; };                               // t: 0 bell, 1 low shelf, 2 high shelf
struct Zone
{
    bool has = false, q = false;
    int smp = -1, sn = 0, sp = 0, mi = -1, xc = 0, om = 0; // om: 0 fast, 1 normal, 2 time
    double a = 1, b = 127, lo = 21, hi = 108, rt = 60, lv = 0, tn = 0, vt = NONE, kt = 1, r0 = NONE, r1 = 1, g = 0, ob = 0, ot = .006,
           xa = 0, xr = 0, of = 0, ls = NONE, le = NONE, pn = NONE, ds = 0, dh = 0, dd = 0, hk = 0, dk = 0, fc = 0, fq = 0;
    bool hasBw = false; double bw[3] { 200, -200, 0 };
    Loop lm = Loop::unset;
    std::vector<ZFilter> fi; std::vector<ZBand> pe;
};
struct LayerS { int smp = -1; double lv = 0, tn = 0; };
struct Layer { int a = 1, b = 127; std::vector<LayerS> s; Pair pr; };
struct ZoneSet
{
    std::vector<Zone> all; std::bitset<128> keys, offk; std::vector<Layer> layers;
    std::vector<int> used;              // its samples, in rising order
    mutable std::vector<int> seq; mutable std::vector<char> was; // per zone: whose turn it is, and what its controllers said last. Audio thread only
};

//====================================================================================================== inside
struct Cut { int n = 0; double c[8][7]; };
Cut velCut (const HcParams*, double vel, double sr);
int zoneFx (const Zone&, double key, double vel, double x, double sr, const double* T, Svf* out);

struct Ring { double f, ph, a, o[4], w, kh, kl, k, kw, e, ew, in, ai, l1, l2, h; Cut hc; };

// Everything a song plays through: three effects, their inputs, the sum of its strips and its master level (mg moves towards mt). When the song
// changes, the old set stays with the old strips until both are silent, and the new song gets a set of its own
struct EffectSet
{
    explicit EffectSet (double sr, double g = 1) : fx { Fx (sr), Fx (sr), Fx (sr) }, mg (g), mt (g) {}
    Fx fx[FXN]; float sL[FXN][BLK], sR[FXN][BLK], mL[BLK], mR[BLK]; double mg, mt; bool end = false, use = false;
};

struct Strip
{
    explicit Strip (int i, double sr, bool inst = true) : id (i), eq (sr), co (sr), ro (sr, inst) { held.reserve (256); rq.reserve (256); }
    int id; bool hasP = false, gone = false, fresh = true, idle = false, hasCut = false, hasLow = false;
    bool left = false;                  // it belongs to a song that was left, and only rings out
    StripP p; Eq eq; Comp co; Rotary ro; double b0 = 0, b1 = 0;
    std::shared_ptr<EffectSet> set;
    std::shared_ptr<Shimmer> shMem; bool shOn = false; // taken along with the first message that asks for it
    Shimmer* shm() const { return shOn ? shMem.get() : nullptr; }
    int pad = -1, pb = 0; bool no5 = false, hd = false; double padT = NONE; // PAD HOLD: the key that sounds, -1 = none; LOOP SUSTAIN as it was last
    size_t warm = 0;                    // how far its loops have been worked out ahead
    std::shared_ptr<const ZoneSet> z; std::shared_ptr<const SfzX> x;
    double lp[4] {}, hp[4] {}, cut = 0, low = 0, wb = 0, wm = NONE, gl = 0, gr = 0, s1 = 0, s2 = 0, s3 = 0, pk = 0, quiet = 0;
    struct RR { int a = 0, b = 0, last = -1, bn = 0, n = 0; int bag[4] {}; }; RR rr[64]; int rrN = 0, rrAt = 0;
    struct Held { int n, v, ch; }; std::vector<Held> held;
    struct Rec { bool has = false; int v = 0, ch = 0; double t = 0; }; Rec dn[128]; int dnN = 0;
    struct Rq { int n; Rec r; }; std::vector<Rq> rq;
    int seq[256], alt = 0; std::bitset<128> kd; int sw = -1, swp = -1, lastv = 100;
    Ring ring[5]; int rings = 0;
    void reseq() { std::fill (std::begin (seq), std::end (seq), -1); alt = 0; if (z) std::fill (z->seq.begin(), z->seq.end(), -1); }
};

struct Voice
{
    Strip* st = nullptr; std::shared_ptr<const Sample> s; const float *l = nullptr, *r = nullptr; int step = 1; bool stereo = false;
    std::shared_ptr<const ZoneSet> zs; const Zone* z = nullptr; std::shared_ptr<const SfzX> xs; const Mod* m = nullptr;
    int smp = -1, note = -1, ch = 0, i = -1, xc = 0, ct = 0, N = 0; int64_t eid = -1, age = 0;
    bool listen = false, once = false, rel = false, after = false, sus = false, dead = false, hasLe = false;
    // LOOP SUSTAIN, PAD HOLD and SHIMMER
    PadLoop* lp = nullptr; bool lpOff = false, go = false, soft = false; double qa, qb, za, zb, ya, yb, eg[3], pg, pi, pl, pt, bt; int pad = 0; shimmer::Glow* gw = nullptr;
    void enter (PadLoop* q) { leave(); lp = q; ++q->users; }
    void leave() { if (lp != nullptr) --lp->users; lp = nullptr; }
    double semi, g, pos, env, ai, bo, bk, rk, fd, fm, gl, gr, dg, dh, dm, df, dgl, dgr, wait, ed, wd, mp, end, xr, tl, tr, tg, ls, le; Loop lm;
    Cut hc;
    int fl = 0; Svf fc[MAXFILT]; double fs[MAXFILT][4];
    // modulation
    double vl, key, r1, t, ph[MAXLFO], T[tCount], pn, wd0, tail, x0, t0; int alt; double sm[MAXSMOOTH], shAt[MAXLFO], sh[MAXLFO], lv[MAXEG], l0[MAXEG];
    struct Env { bool points; int p0, np, s; Adsr a; } egs[MAXEG]; double pts[MAXPTS][3];
    void reset();
};

struct Hit { int strip, li, k, n, v, nz; int zs[16]; bool inst; };

class Engine
{
public:
    explicit Engine (double sampleRate);

    // ---- everything below is for the audio thread
    void sample (int id, std::shared_ptr<const Sample>);
    void freeSample (int id);
    // spare: an empty strip to use if this id is new; shimmer: memory for it, if it asks for one and may not have it yet
    void strip (int id, std::shared_ptr<Strip> spare, const StripP*, std::shared_ptr<const ZoneSet>, bool setX, std::shared_ptr<const SfzX>, std::shared_ptr<Shimmer> shimmer = nullptr);
    void drop (int id);
    // another song: what sounds stays with its strips and effects until it is silent, and the new song gets this set
    void swap (std::shared_ptr<EffectSet>);
    void padGo (double seconds);        // the held pads of songs that were left fade out
    void padHold (int id, int root, int oct, double fade); // root -1: ends; fade NONE: the pad's own time
    void effect (int i, const FxParams&);
    void tempo (double bpm);            // for delays that follow the tempo (FxParams::beats); 0: as the message says
    void master (double g);
    void on (bool inst, int n, int v, int only, int ch);
    void off (bool inst, int n, int only, int ch);
    void hit (int id, int v);
    void slot (int id, int i, int v);
    void slotOff() { hush (.25); }
    void sustain (bool on, int ch) { sus[ch] = on; lift(); }
    void controller (int n, int v, int ch);
    // the PITCH and MOD wheels on the screen belong to one instrument. x in half steps, mod 0 to 127; NONE: as it was
    void wheel (int id, double x, double mod);
    void aftertouch (int note, int v, int ch);
    void bender (double x, int ch) { bend[ch] = bendAny = x; }
    void panic (int ch, bool all = false);

    // out: 2 * pairs channel buffers. An output that is switched off is a null pointer: its strips go to the main output
    void process (float* const* out, int pairs, int n);

    // works out loops before they are needed, one at a time; once per audio buffer is enough
    void prepareLoops();

    // ---- what happened, for the lights
    std::vector<Hit> hits; double mpk = 0; int voices() const { return nv; } int ringing() const { return (int) sets.size() - 1; }
    const std::vector<std::shared_ptr<Strip>>& strips() const { return st; }
    double rate() const { return sr; }

    // Random numbers (mulberry32). A test can put the web app's own ones in their place
    void seed (uint32_t s) { rs = s; }
    double (*testRand)() = nullptr;

private:
    double sr; std::vector<std::shared_ptr<const Sample>> smp; std::vector<std::shared_ptr<Strip>> st;
    std::vector<std::unique_ptr<Voice>> pool; Voice* v[POOL]; Voice* spare[POOL]; int nv = 0, nspare = 0;
    std::vector<std::shared_ptr<EffectSet>> sets; EffectSet* cur; FxParams fxWant[FXN]; double hostBpm = 0;
    float fL[BLK], fR[BLK], bL[BLK], bR[BLK];
    double lastLoop = 0; std::vector<char> late; std::vector<int> lateList; // samples that were taken away while a song that was left may still need them
    int turn = 0, hu = 0, others = 0, newPad = 0; double padT = 1.5, pg0 = 1; bool soft = false; // hu: PANIC, samples until all is silent
    double lim = 1, time = 0, bend[17] {}, bendAny = 0, aft[17] {}, pa[128] {}, cc[17][128]; bool sus[17] {};
    int64_t eid = 0, age = 0; uint32_t rs = 0x9e3779b9u;

    struct Rec { int note, key, vl, alt, ch; double r1; };
    struct PlayO
    {
        double g = 1, semi = 0, atk = .5, vel = 0, ct = 0, tone = 0, lag = 0, off0 = 0, vl = 0, key = 60, ls = NONE, le = NONE; double base = NONE;
        bool drum = false, listen = false, once = false, after = false, rev = false, hasE = false; int note = -1, ch = 0, i = -1; int64_t eid = -1; Loop lm = Loop::unset;
        const std::shared_ptr<const ZoneSet>* zs = nullptr; const Zone* z = nullptr; const Mod* m = nullptr; Adsr E; double r1 = 0; int alt = 0;
    };

    double rand() { if (testRand != nullptr) return testRand(); rs += 0x6d2b79f5u; uint32_t t = rs; t = (t ^ (t >> 15)) * (t | 1u); t ^= t + (t ^ (t >> 7)) * (t | 61u); return (t ^ (t >> 14)) / 4294967296.0; }
    Strip* find (int id) { for (auto& s : st) if (s->id == id) return s.get(); return nullptr; }
    const std::shared_ptr<const Sample>* get (int id) const { return id >= 0 && id < (int) smp.size() && smp[(size_t) id] ? &smp[(size_t) id] : nullptr; }
    static double vel (double x, double e = 1.5) { return std::pow (x / 127, e); }
    static bool hears (const Strip& s, int ch) { return ch == 0 || s.p.ch == 0 || s.p.ch == ch; }
    bool pedal (const Strip&) const; void lift();
    double ctl (const Strip&, int n, const Voice*) const; static double curve (const Strip&, int k, double x);
    double item (const Strip&, Voice*, const Item&, int n); double val (const Strip&, Voice*, const Val&, int n = 0);
    Adsr values (const Strip&, Voice*, const AdsrV&);
    bool may (const Strip&, const Zone&, const Mod&, int ch, Trig);
    void ccStart (int n, int v, int ch);
    void inst (Strip&, int n, int v, int ch, Trig = Trig::attack, const Strip::Rec* = nullptr, int one = -1);
    void cutGroup (Strip&, double g, int64_t eid);
    void sfz (Strip&, const Zone&, const Mod&, int n, int k, int v, int ch, Trig, const Strip::Rec*, int64_t eid, int i, int alt);
    void release (Voice&); void hush (double t); void fade (Voice&, double t);
    void drum (Strip&, int vel); int next (Strip::RR&, int n);
    Voice* play (Strip&, const std::shared_ptr<const Sample>&, const PlayO&);
    void mod (Voice&, int n); void voice (Voice&, float*, float*, int n); double bent (const Voice&) const;
    Ring ringOf (const Sample&, const StripP&, double g, double up); void ringing (Strip&, float*, float*, int n);
    void block (float* const* out, int pairs, int o, int n); void jump (Strip&); void remove (int at); void sweep(); void sweepSamples(); bool needed (int smp) const; void empty(); void lose (size_t strip);
    template <class F> void removeVoices (F&& f) { int k = 0; for (int i = 0; i < nv; ++i) if (f (*v[i])) { v[i]->reset(); spare[nspare++] = v[i]; } else v[k++] = v[i]; nv = k; }
    void sustain (Strip&); void ease (Voice&, const PadLoop&, double d); void pad (Strip&, int root, int oct, double fade); void padNote (Strip&, int base, int i); void padFifth (Strip&); void padDown (Strip&, double T, int which = 0);
    void plan (Strip&); static int glowKey (const Voice&);
    void addHit (const Hit& h) { if (hits.size() < hits.capacity()) hits.push_back (h); }
    void sendFx (int i);
    Voice probe; // stands in for a voice while an SFZ note is being worked out
};
} // namespace gab
