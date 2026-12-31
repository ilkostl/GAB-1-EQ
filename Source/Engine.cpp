#include "Engine.h"

namespace gab
{
//======================================================================================================================
// Small automatic changes for one-sample round robin: cents, dB, tone % (the first hit is the original).
// Ilko's limits: 20 cents, 0.5 dB, 10 %. Tuned up goes with a darker tone and tuned down with a brighter one, because tuning a sample
// up also brightens it, so the two balance out. The last number is how much of the RING knob the hit gets.
static constexpr double HITS[4][4] { { 0, 0, 0, 80 }, { 20, -.5, -10, 120 }, { -20, .5, 10, 100 }, { -10, -.4, 8, 90 } };
static constexpr double MIX[5][4] { {}, {}, { 100, 0 }, { 100, 0, 50 }, { 100, 0, 70, 30 } };
static constexpr double KT = .28, EGK = 8; // decay and release fall by exp(-8) in their time, as measured in ARIA

// tuning and tone alone also make a drum a little louder or softer. This finds the gain that evens it out, from the first 200 ms
static double energy (const Sample& x, double semi, double tg, const Cut& cut)
{
    const double inc = std::pow (2, semi / 12); const int n = x.n; const float *l = x.l.data(), *r = x.r.empty() ? l : x.r.data();
    double pos = x.on, y = 0, e = 0; Cut hc = cut;
    for (int i = 0; i < 9600; ++i, pos += inc)
    {
        const int p = (int) pos; if (p + 2 >= n) break;
        const double f = pos - p; const int q = p ? p - 1 : 0;
        const double a = (double) l[q] + r[q], b = (double) l[p] + r[p], c = (double) l[p + 1] + r[p + 1], d = (double) l[p + 2] + r[p + 2];
        double v = ((.5 * (d - a) + 1.5 * (b - c)) * f + (a - 2.5 * b + 2 * c - .5 * d)) * f * f + .5 * (c - a) * f + b;
        y += (v - y) * KT; v = y + (v - y) * tg;
        for (int k = 0; k < hc.n; ++k) { auto& z = hc.c[k]; const double u = z[0] * v + z[1] * z[3] + z[2] * z[4]; z[3] = v; z[4] = v = u; }
        e += v * v;
    }
    return e;
}

static double evenGain (const Sample& x, double semi, double ct, double tg, const HcParams* h, double vel, double sr)
{
    // with the velocity high cut on, in sixteen steps of velocity
    const int q = h != nullptr && h->on && vel > 0 && vel < 127 ? ((int) vel >> 3) * 8 + 4 : 0;
    const Cut cut = q ? velCut (h, q, sr) : Cut();
    const Even key { (int) std::lround (semi * 100), (int) ct, (int) std::lround (tg * 1000), q, q ? (int) std::lround (h->f) : 0, q ? (int) std::lround (h->slope * 10) : 0, 0 };
    for (int i = 0; i < x.evenN; ++i) { const auto& e = x.even[(size_t) i]; if (e.semi == key.semi && e.ct == key.ct && e.tg == key.tg && e.q == key.q && e.f == key.f && e.slope == key.slope) return e.g; }
    const double e = energy (x, semi + ct / 100, tg, cut), g = e > 0 ? clampd (std::sqrt (energy (x, semi, 1, cut) / e), .5, 2) : 1;
    if (x.evenN == (int) x.even.size()) x.evenN = 0;
    auto& o = x.even[(size_t) x.evenN++]; o = key; o.g = g;
    return g;
}

// Velocity high cut: the softest hit is cut from f upwards, harder ones from higher up, a full hit not at all. The slope can be anything
// from 3 to 15 dB per octave: every 6 dB is one plain low-pass stage, and what is left over comes from gentle steps two octaves apart
Cut velCut (const HcParams* h, double vel, double sr)
{
    Cut l; if (h == nullptr || ! h->on || vel >= 127) return l;
    const double f = h->f * std::pow (40000 / h->f, (std::max (1.0, vel) - 1) / 126), o = h->slope / 6; const int m = (int) std::floor (o + 1e-6); const double r = o - m;
    const auto stage = [&] (double p, double z)
    {
        if (l.n >= 8) return;
        const double e = std::exp (-kTau * p / sr), q = sr / 2, G = std::sqrt ((1 + (z != 0 ? (q / z) * (q / z) : 0)) / (1 + (q / p) * (q / p))), a = 1 - e, b = G * (1 + e);
        auto& c = l.c[l.n++]; c[0] = (a + b) / 2; c[1] = (a - b) / 2; c[2] = e; c[3] = c[4] = c[5] = c[6] = 0;
    };
    for (int i = 0; i < m; ++i) stage (f, 0);
    if (r > .01) for (double p = f; p < 60000; p *= 4) stage (p, p * std::pow (4, r));
    return l;
}

// A zone's own filters and EQ for one note. Velocity and key move the cutoff evenly in cents: velocity 127 by the full amount.
// x = a random number 0..1, T = what is moving right now (then the list always has the same length)
int zoneFx (const Zone& z, double key, double vel, double x, double sr, const double* T, Svf* out)
{
    int n = 0; const double top = std::min (20000.0, sr * .45), v = vel / 127;
    const auto put = [&] (const Svf& s) { if (n < MAXFILT) out[n++] = s; };
    if (z.fc != 0 && z.fc < sr * .45) put (lowPass (z.fc, .7071 * p10 (z.fq / 20), sr));
    int at = 0;
    for (const auto& f : z.fi)
    {
        const int j = f.i ? f.i : at + 1; ++at; const double tc = T != nullptr && j < 3 ? T[tC1 + j - 1] : 0, tr = T != nullptr && j < 3 ? T[tR1 + j - 1] : 0;
        const double c = f.c * std::pow (2, (f.v * v + f.k * (key - f.kc) + f.x * x + tc) / 1200), h = clampd (c, 10, top), r = p10 (clampd (f.r + tr, 0, 40) / 20), q = .7071 * r;
        if (f.kind >= 5) { put (f.kind == 5 ? lowShelf (h, f.g, .7071, sr) : f.kind == 6 ? highShelf (h, f.g, .7071, sr) : bell (h, f.g, std::max (.1, q), sr)); continue; }
        if (f.kind == 0) continue;
        if (T == nullptr && ((f.kind == 1 && c >= top) || (f.kind == 2 && c <= 10))) continue;
        if (f.poles == 1 && f.kind < 3) put (onePole (h, f.kind == 2, sr));
        else if (f.kind == 3) put (bandPass (h, q, sr));
        else if (f.kind == 4) put (bandStop (h, q, sr));
        else
        {
            static const double s4[] { .5412, 1.3066 }, s6[] { .5176, .7071, 1.9319 }, s2[] { .7071 };
            const double* l = f.poles == 4 ? s4 : f.poles == 6 ? s6 : s2; const int m = f.poles == 4 ? 2 : f.poles == 6 ? 3 : 1;
            for (int i = 0; i < m; ++i) { const double k = i == m - 1 ? l[i] * r : l[i]; put (f.kind == 1 ? lowPass (h, k, sr) : highPass (h, k, sr)); }
        }
    }
    for (const auto& b : z.pe)
    {
        const double* e = T != nullptr ? T + tEq + 3 * (b.i - 1) : nullptr;
        const double f = clampd (b.f + b.vf * v + (e ? e[1] : 0), 10, top), g = clampd (b.g + b.vg * v + (e ? e[0] : 0), -96, 24);
        if (T == nullptr && std::abs (g) < .01) continue;
        // bandwidth in octaves, between the points of half the gain
        put (b.t == 1 ? lowShelf (f, g, .7071, sr) : b.t == 2 ? highShelf (f, g, .7071, sr) : bell (f, g, 1 / (2 * std::sinh (std::log (2.0) / 2 * clampd (b.w + (e ? e[2] : 0), .001, 4))), sr));
    }
    return n;
}

static double wave (int w, double p)
{
    p -= std::floor (p); const auto sq = [p] (double d) { return p < d ? 1.0 : -1.0; };
    switch (w)
    {
        case 0: return p < .25 ? 4 * p : p < .75 ? 2 - 4 * p : 4 * p - 4;
        case 2: return sq (.75); case 3: return sq (.5); case 4: return sq (.25); case 5: return sq (.125);
        case 6: return 2 * p - 1; case 7: return 1 - 2 * p;
        default: return std::sin (kTau * p);
    }
}
// hold-type envelope: level at t seconds, or tr seconds after the key was let go at level l0
static double adsr (const Adsr& e, double t, double tr, double l0)
{
    if (given (tr)) return e.re > .001 ? l0 * std::exp (-EGK * tr / e.re) : 0;
    if ((t -= e.de) < 0) return e.st;
    if (t < e.at) return e.st + (1 - e.st) * t / e.at;
    t -= e.at + e.ho; return t <= 0 ? 1 : e.dc > .001 ? std::max (e.su, std::exp (-EGK * t / e.dc)) : e.su;
}
// envelope of points: from point a on, starting at level l0; stops at the sustain point b until the key is let go
static double flex (const double (*p)[3], int n, double t, int a, double l0, int b)
{
    double l = l0;
    for (int i = a; i < n; ++i)
    {
        const double d = p[i][0], v = p[i][1], k = p[i][2];
        if (t < d) { const double u = t / d; return l + (v - l) * (k != 0 ? (k > 0 ? std::pow (u, 1 + k) : 1 - std::pow (1 - u, 1 - k)) : u); }
        t -= d; l = v; if (i == b) break;
    }
    return l;
}
// crossfade position between two values: 0 to 1, equal power unless the file asks for a straight line
static double xpos (double v, double lo, double hi, bool out, bool lin)
{
    double x = hi > lo ? clampd ((v - lo) / (hi - lo), 0, 1) : v >= (out ? hi + .5 : lo) ? 1 : 0;
    if (out) x = 1 - x;
    return lin ? x : std::sqrt (x);
}

void Voice::reset()
{
    leave(); lpOff = go = soft = false; qa = qb = 1; za = zb = ya = yb = pi = bt = 0; eg[0] = eg[1] = 1; eg[2] = 0; pg = 1; pl = pt = NONE; pad = 0; gw = nullptr;
    st = nullptr; s.reset(); zs.reset(); xs.reset(); z = nullptr; m = nullptr; l = r = nullptr; step = 1; stereo = false;
    smp = note = i = -1; ch = xc = ct = N = 0; eid = -1; age = 0;
    listen = once = rel = after = sus = dead = hasLe = false;
    semi = 0; g = 0; pos = 0; env = 1; ai = 0; bo = 0; bk = 1; rk = 1; fd = 0; fm = 1; gl = gr = 1; dg = 1; dh = 0; dm = df = 1; dgl = dgr = 0; wait = ed = 0;
    wd = 1; mp = 0; end = 0; xr = 0; tl = tr = 0; tg = 1; ls = le = 0; lm = Loop::unset; hc.n = 0; fl = 0; std::memset (fs, 0, sizeof fs);
    vl = key = r1 = t = pn = 0; wd0 = 1; tail = 0; x0 = t0 = NONE; alt = 0; std::fill (std::begin (sm), std::end (sm), NONE); std::fill (std::begin (shAt), std::end (shAt), NONE);
    std::memset (lv, 0, sizeof lv); std::memset (l0, 0, sizeof l0); std::memset (T, 0, sizeof T);
}

//======================================================================================================================
Engine::Engine (double sampleRate) : sr (sampleRate), smp (65536), late (65536)
{
    st.reserve (1024); lateList.reserve (65536); sets.reserve (64); sets.push_back (std::make_shared<EffectSet> (sr)); cur = sets[0].get(); hits.reserve (256);
    for (int i = 0; i < POOL; ++i) { pool.push_back (std::make_unique<Voice>()); pool.back()->reset(); spare[nspare++] = pool.back().get(); }
    probe.reset();
    for (auto& a : cc) for (auto& x : a) x = NONE;
}

void Engine::remove (int at)
{
    Voice* x = v[at]; for (int i = at; i < nv - 1; ++i) v[i] = v[i + 1];
    --nv; x->reset(); spare[nspare++] = x;
}
void Engine::sweep() { removeVoices ([] (const Voice& w) { return w.dead; }); }

void Engine::sample (int id, std::shared_ptr<const Sample> s) { if (id >= 0 && id < (int) smp.size()) { late[(size_t) id] = 0; smp[(size_t) id] = std::move (s); } }
// A sample is taken away, but songs that were left may still need it, for instance for the sound of a key that is let go
void Engine::freeSample (int id)
{
    if (id < 0 || id >= (int) smp.size()) return;
    removeVoices ([id] (const Voice& w) { return w.smp == id && ! w.st->left; });
    if (! needed (id)) { sample (id, nullptr); return; }
    if (! late[(size_t) id] && lateList.size() < lateList.capacity()) { late[(size_t) id] = 1; lateList.push_back (id); }
}
bool Engine::needed (int id) const { for (const auto& s : st) if (s->left && s->z && std::binary_search (s->z->used.begin(), s->z->used.end(), id)) return true; return false; }
void Engine::sweepSamples()
{
    size_t k = 0; for (const int id : lateList) { if (! late[(size_t) id]) continue; if (needed (id)) lateList[k++] = id; else sample (id, nullptr); }
    lateList.resize (k);
}
// a strip goes, and its place in the list
void Engine::lose (size_t j) { const auto* s = st[j].get(); removeVoices ([s] (const Voice& w) { return w.st == s; }); st.erase (st.begin() + (std::ptrdiff_t) j); }

void Engine::swap (std::shared_ptr<EffectSet> set)
{
    if (! set || sets.size() == sets.capacity()) return;
    for (auto& s : st) s->left = true;
    cur = set.get(); sets.push_back (std::move (set)); for (auto& p : fxWant) p = {};
    // at most three old songs ring on; the oldest one then fades out quickly
    int n = 0; EffectSet* o = nullptr; for (auto& x : sets) if (x.get() != cur && ! x->end) { if (o == nullptr) o = x.get(); ++n; }
    if (n > 3) { o->end = true; o->mt = 0; for (int i = 0; i < nv; ++i) if (v[i]->st->set.get() == o) fade (*v[i], .05); }
}
// what still rings from older songs follows the knob, from the level it has
void Engine::master (double g) { const double a = cur->mt; for (auto& x : sets) if (x.get() != cur && ! x->end) x->mt = a > 1e-6 ? x->mt * g / a : x->mt; cur->mt = g; }
void Engine::padGo (double T) { for (auto& s : st) if (s->left && s->pad >= 0) { s->pad = -1; padDown (*s, T); } }

void Engine::drop (int id) { if (auto* s = find (id)) { for (int i = 0; i < nv; ++i) if (v[i]->st == s) fade (*v[i], .02); s->gone = true; } }

void Engine::sendFx (int i)
{
    FxParams p = fxWant[i];
    if (hostBpm > 0) { if (p.beats > 0) p.time = std::min (3.9, p.beats * 60 / hostBpm); if (p.beatsRight > 0) p.right = std::min (3.9, p.beatsRight * 60 / hostBpm); }
    cur->fx[i].set (p);
}
void Engine::effect (int i, const FxParams& p) { if (i >= 0 && i < FXN) { fxWant[i] = p; sendFx (i); } }
void Engine::tempo (double bpm)
{
    if (bpm == hostBpm) return;
    hostBpm = bpm; for (int i = 0; i < FXN; ++i) if (fxWant[i].beats > 0) sendFx (i);
}

void Engine::hit (int id, int x) { if (auto* s = find (id)) if (s->hasP) drum (*s, x); }

void Engine::slot (int id, int i, int x)
{
    auto* s = find (id); const Zone* z = s != nullptr && s->z && i >= 0 && i < (int) s->z->all.size() && s->z->all[(size_t) i].has ? &s->z->all[(size_t) i] : nullptr;
    const auto* m = z != nullptr ? get (z->smp) : nullptr; hush (.012); if (m == nullptr) return;
    PlayO o; o.g = vel (x) * p10 (z->lv / 20); o.semi = z->tn; o.atk = s->p.atk; o.listen = o.once = true; o.drum = ! s->p.inst; o.off0 = z->of * (*m)->rt;
    if (s->p.inst) { o.zs = &s->z; o.z = z; o.key = z->rt; o.vl = x; }
    play (*s, *m, o);
}

void Engine::controller (int n, int x, int ch) { cc[ch][n] = x; cc[0][n] = x; if (n == 1) for (auto& s : st) s->wm = NONE; ccStart (n, x, ch); }
void Engine::wheel (int id, double x, double mod) { if (auto* s = find (id)) { if (given (x)) s->wb = x; if (given (mod)) { s->wm = mod; ccStart (1, (int) jsRound (mod), 0); } } }
void Engine::aftertouch (int note, int x, int ch) { if (note < 0) aft[ch] = aft[0] = x; else pa[note] = x; }

// all: the PANIC button. Everything goes down in 30 ms, echoes and reverbs too, and is then empty
void Engine::panic (int ch, bool all)
{
    if (all && hu == 0) hu = (int) jsRound (.03 * sr);
    const auto mine = [ch] (const Strip& s) { return ! s.hasP || hears (s, ch); };
    for (int i = 0; i < nv; ++i) if (mine (*v[i]->st)) fade (*v[i], .02);
    if (ch) sus[ch] = false; else std::fill (std::begin (sus), std::end (sus), false);
    const double q = std::exp (-6.9 / (.05 * sr));
    for (auto& s : st)
    {
        if (! mine (*s)) continue;
        s->pad = -1; s->held.clear(); for (auto& d : s->dn) d.has = false; s->dnN = 0; s->kd.reset(); s->rq.clear();
        for (int i = 0; i < s->rings; ++i) s->ring[i].k = s->ring[i].kw = q;
    }
}

void Engine::strip (int id, std::shared_ptr<Strip> fresh, const StripP* p, std::shared_ptr<const ZoneSet> z, bool setX, std::shared_ptr<const SfzX> x, std::shared_ptr<Shimmer> shimmer)
{
    size_t at = 0; while (at < st.size() && st[at]->id != id) ++at;
    // the one with this id belongs to a song that was left: it rings on under another name, behind the others
    if (at < st.size() && st[at]->left)
    {
        if (! fresh || st.size() == st.capacity()) return;
        auto old = std::move (st[at]); st.erase (st.begin() + (std::ptrdiff_t) at); old->id = --others - 1; st.push_back (std::move (old)); at = st.size();
    }
    if (at == st.size())
    {
        if (! fresh || st.size() == st.capacity()) return;
        for (const auto& e : sets) if (e.get() == cur) fresh->set = e;
        st.push_back (std::move (fresh)); st.back()->reseq();
    }
    auto* s = st[at].get(); s->gone = false; if (shimmer && ! s->shMem) s->shMem = std::move (shimmer);
    if (p != nullptr)
    {
        s->p = *p; s->hasP = true; s->eq.set (p->eqOn, p->eq); if (p->hasComp) s->co.set (p->comp);
        if (s->pad >= 0) { if (p->pad.on) padFifth (*s); else pad (*s, -1, 0, NONE); }
        sustain (*s); lift(); s->warm = 0;
    }
    if (z)
    {
        // turns that were counted go on after a change
        if (s->z) { for (size_t i = 0; i < std::min (s->z->seq.size(), z->seq.size()); ++i) z->seq[i] = s->z->seq[i]; for (size_t i = 0; i < std::min (s->z->was.size(), z->was.size()); ++i) z->was[i] = s->z->was[i]; }
        s->z = std::move (z); s->warm = 0;
    }
    if (setX) { s->x = std::move (x); s->sw = s->swp = -1; s->reseq(); }
}

bool Engine::pedal (const Strip& s) const
{
    if (s.p.ch) return sus[s.p.ch] || sus[0];
    for (bool x : sus) if (x) return true;
    return false;
}
void Engine::lift()
{
    for (int i = 0; i < nv; ++i) if (v[i]->sus && ! pedal (*v[i]->st)) { v[i]->sus = false; release (*v[i]); }
    for (auto& s : st)
        if (! s->rq.empty() && ! pedal (*s))
        {
            for (size_t i = 0; i < s->rq.size(); ++i) { const auto a = s->rq[i]; inst (*s, a.n, a.r.v, a.r.ch, Trig::release, &a.r); }
            s->rq.clear();
        }
}

void Engine::on (bool in, int n, int x, int only, int ch)
{
    for (size_t j = 0; j < st.size(); ++j)
    {
        auto& s = *st[j]; if (s.gone || s.left || ! s.hasP || ! s.z || s.p.inst != in || (only >= 0 && s.id != only) || ! hears (s, ch) || s.p.pad.on) continue;
        // key switches of an SFZ file choose between its sounds; they may lie outside the instrument's range
        if (in) { s.kd.set ((size_t) n); if (s.x) for (const auto& a : s.x->sw) if (n >= a.first && n <= a.second) s.sw = n; }
        if (! in) { if (s.p.range ? n >= s.p.from && n <= s.p.to : s.z->keys[(size_t) n]) drum (s, x); }
        else if (n >= s.p.from && n <= s.p.to && ! s.z->offk[(size_t) n])
        {
            // fixed velocity, for organs: the same for every key press of this instrument
            const int u = s.p.fix ? s.p.fix : x;
            if (! s.p.poly)
            {
                s.held.erase (std::remove_if (s.held.begin(), s.held.end(), [n] (const Strip::Held& h) { return h.n == n; }), s.held.end()); s.held.push_back ({ n, u, ch });
                for (int i = 0; i < nv; ++i) if (v[i]->st == &s && ! v[i]->pad) fade (*v[i], .012);
            }
            else for (int i = 0; i < nv; ++i) if (v[i]->st == &s && v[i]->note == n && ! v[i]->after && ! v[i]->pad) release (*v[i]);
            inst (s, n, u, ch);
            auto& d = s.dn[n]; if (! d.has) ++s.dnN; d = { true, u, ch, time }; s.swp = n; s.lastv = u;
        }
    }
}

// LOOP SUSTAIN switched while notes sound: they join the loop, or leave it and play on to their end. Level and tone stay where they are:
// qa and qb are what lows and highs are multiplied by on top of the loop's own correction
void Engine::sustain (Strip& s)
{
    const bool h = s.p.hold.on; if (h == s.hd) return;
    s.hd = h;
    for (int i = 0; i < nv; ++i)
    {
        auto& w = *v[i]; if (w.st != &s || w.pad || w.note < 0) continue;
        w.lpOff = ! h && w.lp != nullptr; if (! h || w.lp != nullptr || w.hasLe || w.once || w.after || w.rel) continue;
        auto* q = padLoop (*w.s, s.p.hold, w.step < 0, sr); if (q->ok && q->le < w.N && w.pos < q->le - q->X) { w.enter (q); if (w.pos > q->ls) ease (w, *q, -1); }
    }
}
// LOOP SUSTAIN switched while a note sounds: the note keeps its level at that moment, and within half a second goes to where the sample's slow
// fade would have it. So a moment that happened to be soft or loud does not stay for good. d: 1 leaving the loop, -1 going in
void Engine::ease (Voice& w, const PadLoop& q, double d)
{
    const double N = jsRound (.5 * sr); const auto f = [&] (const std::vector<float>& L, double F, double& now, double& each)
    {
        const double g = q.gain (L, w.pos), t = p10 (F * (w.pos - q.ls) * q.ma / 20); now *= std::pow (g, d); each = std::pow (t / g, d / N);
    };
    f (q.gl, q.fl, w.qa, w.eg[0]); f (q.gh, q.fh, w.qb, w.eg[1]); w.eg[2] = N;
}

// PAD HOLD: root, fifth and octave of one key, held until another key (they cross over) or none (they fade out). from: another time than the pad's
// own CROSSFADE, for a change of song. p.pad.no5 leaves the fifth out
void Engine::padHold (int id, int root, int oct, double from) { if (auto* s = find (id)) pad (*s, root, oct, from); }
void Engine::padDown (Strip& s, double T, int which) { for (int i = 0; i < nv; ++i) if (auto& w = *v[i]; w.st == &s && (which ? w.pad == which : w.pad != 0)) w.pi = -1 / (std::max (.02, T) * sr); }
void Engine::pad (Strip& s, int root, int oct, double from)
{
    // from silence it comes in with FADE IN, slowly at first; CROSSFADE is for going from key to key and for the end
    const auto& p = s.p.pad; const double fin = s.pad < 0 && root >= 0 && ! given (from) && p.on ? p.fin : NONE, T = padT = given (from) ? from : p.on ? p.fade : given (s.padT) ? s.padT : 1.5;
    if (! given (from)) s.padT = T;
    padDown (s, T); s.pad = p.on ? root : -1; if (root < 0 || ! p.on || ! s.z) return;
    // the octave asked for, or the nearest one in which the instrument has samples
    const auto fit = [&] (int b) { int c = 0; for (int i : { 0, 7, 12 }) for (const auto& z : s.z->all) if (z.has && b + i + s.p.tr >= z.lo && b + i + s.p.tr <= z.hi) { ++c; break; } return c; };
    int b = 0, best = -1; for (int o : { 0, 12, -12, 24, -24, 36 }) { const int a = 48 + root + 12 * oct + o, c = fit (a); if (c > best) { best = c; b = a; } }
    s.pb = b; s.no5 = p.no5; if (given (fin)) padT = fin;
    soft = given (fin); padNote (s, b, 0); if (! s.no5) padNote (s, b, 7); padNote (s, b, 12); soft = false;
}
void Engine::padNote (Strip& s, int b, int i) { if (b + i < 0 || b + i > 250) return; newPad = i + 1; pg0 = i ? .8 : 1; inst (s, b + i, 96, 0); newPad = 0; }
// the fifth switched off or on while the pad sounds: only the fifth fades out or in
void Engine::padFifth (Strip& s) { const bool n = s.p.pad.no5; if (n == s.no5) return; s.no5 = n; padT = s.p.pad.fade; if (n) padDown (s, padT, 8); else padNote (s, s.pb, 7); }

// Loops for LOOP SUSTAIN and PAD HOLD are worked out ahead, one at a time and not in every buffer, so that a chord does not have to wait for them
void Engine::prepareLoops()
{
    if (time - lastLoop < 512) return;
    for (auto& s : st)
    {
        if (s->left || s->gone || ! s->hasP || ! s->p.inst || ! s->z || ! (s->p.hold.on || s->p.pad.on) || s->warm >= s->z->all.size()) continue;
        for (int i = 0; i < 64 && s->warm < s->z->all.size(); ++i)
        {
            const auto& z = s->z->all[s->warm]; const auto* x = z.has ? get (z.smp) : nullptr;
            if (x != nullptr && ! padLoopReady (**x, s->p.hold)) { padLoop (**x, s->p.hold, false, sr); lastLoop = time; return; }
            ++s->warm;
        }
        return;
    }
}

// the state of a controller, 0 to 1. From 128 on they are not MIDI controllers
double Engine::ctl (const Strip& s, int n, const Voice* x) const
{
    const int c = s.p.ch;
    switch (n)
    {
        case 128: return ((c ? bend[c] : bendAny) + s.wb) / 2; case 129: return aft[c] / 127; case 130: return x != nullptr && x->note >= 0 && x->note < 128 ? pa[x->note] / 127 : 0;
        case 131: return x ? x->vl / 127 : 0; case 133: return x ? x->key / 127 : 0; case 135: return x ? x->r1 : 0; case 136: return x ? 2 * x->r1 - 1 : 0; case 137: return x ? x->alt : 0;
        default: break;
    }
    if (n < 0 || n > 127) return 0;
    if (n == 1 && given (s.wm)) return s.wm / 127;
    const double a = cc[c][n], b = given (a) ? a : s.x ? s.x->cc[(size_t) n] : NONE;
    return (given (b) ? b : n == 7 ? 100 : n == 10 ? 64 : n == 11 ? 127 : 0) / 127;
}
double Engine::curve (const Strip& s, int k, double x)
{
    if (s.x) for (const auto& c : s.x->cv) if (c.k == k)
    {
        const double q = x * 127; auto a = c.p[0];
        for (const auto& b : c.p) { if (b.first >= q) return b.first == a.first ? b.second : a.second + (b.second - a.second) * (q - a.first) / (b.first - a.first); a = b; }
        return a.second;
    }
    switch (k) { case 1: return 2 * x - 1; case 2: return 1 - x; case 3: return 1 - 2 * x; case 4: return x * x; case 5: return std::sqrt (x); case 6: return std::sqrt (1 - x); default: return x; }
}
double Engine::item (const Strip& s, Voice* x, const Item& q, int n)
{
    double y = curve (s, q.cu, ctl (s, q.c, x));
    if (q.st != 0) y = jsRound (y * std::abs (q.amt) / q.st) * q.st / std::abs (q.amt != 0 ? q.amt : 1);
    if (q.sm != 0 && x != nullptr && n > 0 && q.si >= 0) { const double o = x->sm[q.si]; y = ! given (o) ? y : o + (y - o) * (1 - std::exp (-n / (q.sm * .001 * sr))); x->sm[q.si] = y; }
    return y * q.amt;
}
double Engine::val (const Strip& s, Voice* x, const Val& V, int n)
{
    double y = V.base + V.vel * (x ? x->vl / 127 : 0); for (const auto& q : V.items) y += item (s, x, q, n);
    return y;
}
Adsr Engine::values (const Strip& s, Voice* x, const AdsrV& e) { return { val (s, x, e.de), val (s, x, e.st), val (s, x, e.at), val (s, x, e.ho), val (s, x, e.dc), val (s, x, e.su), val (s, x, e.re) }; }

// may this zone play now?
bool Engine::may (const Strip& s, const Zone&, const Mod& m, int ch, Trig trig)
{
    const auto in = [] (double x, const Rng& r) { return x >= r.a && x <= r.b; };
    if (m.tr != trig && ! (trig == Trig::attack && (m.tr == Trig::first ? s.dnN == 0 : m.tr == Trig::legato ? s.dnN > 0 : false))) return false;
    for (const auto& c : m.ifs) { const double x = ctl (s, c.c, nullptr) * 127; if (x < c.a - .001 || x > c.b + .001) return false; }
    if ((m.ch.has && ! in (ch ? ch : 1, m.ch)) || (m.bd.has && ! in (ctl (s, 128, nullptr) * 8192, m.bd)) || (m.bpm.has && ! in (hostBpm > 0 ? hostBpm : s.p.bpm > 0 ? s.p.bpm : 120, m.bpm))) return false;
    if (m.hasSw)
    {
        if (m.swl.has && ! in (s.sw >= 0 ? s.sw : m.swd, m.swl)) return false;
        const auto down = [&s] (int k) { return k < 128 && s.kd[(size_t) k]; };
        if (m.swdn >= 0 && ! down (m.swdn)) return false;
        if (m.swup >= 0 && down (m.swup)) return false;
        if (m.swpv >= 0 && s.swp != m.swpv) return false;
    }
    return true;
}

// regions that a controller starts
void Engine::ccStart (int n, int x, int ch)
{
    for (size_t j = 0; j < st.size(); ++j)
    {
        auto& s = *st[j]; if (s.gone || s.left || ! s.hasP || ! s.z || ! s.x || s.x->on.empty() || ! hears (s, ch)) continue;
        for (int i : s.x->on)
        {
            if (i < 0 || i >= (int) s.z->all.size()) continue;
            const auto& z = s.z->all[(size_t) i]; if (! z.has || z.mi < 0 || z.mi >= (int) s.x->md.size() || s.x->md[(size_t) z.mi].oc.empty()) continue;
            const auto& oc = s.x->md[(size_t) z.mi].oc; bool now = true, mine = false;
            for (const auto& c : oc) { const double y = ctl (s, c.c, nullptr) * 127; now = now && y >= c.a - .001 && y <= c.b + .001; mine = mine || c.c == n; }
            if (now && ! s.z->was[(size_t) i] && mine) inst (s, (int) z.rt, std::max (1, x), ch, Trig::cc, nullptr, i);
            s.z->was[(size_t) i] = now;
        }
    }
}

void Engine::inst (Strip& s, int n, int x, int ch, Trig trig, const Strip::Rec* rec, int one)
{
    if (! s.z) return;
    // transpose: key n plays what key k plays otherwise, samples and all. The instrument's own key range is about the keys pressed
    const double r = rand(); const int k = trig == Trig::cc ? n : n + s.p.tr; const int64_t id = ++eid; const int q0 = trig == Trig::attack ? ++s.seq[n] : 0;
    Hit h { s.id, 0, 0, n, x, 0, {}, true }; int count = 0;
    for (int i = 0; i < (int) s.z->all.size(); ++i)
    {
        const auto& z = s.z->all[(size_t) i]; if (! z.has || (one >= 0 ? i != one : k < z.lo || k > z.hi || x < z.a || x > z.b)) continue;
        const Mod* m = z.mi >= 0 && s.x && z.mi < (int) s.x->md.size() ? &s.x->md[(size_t) z.mi] : nullptr;
        if (m != nullptr ? ! may (s, z, *m, ch, trig) : trig != Trig::attack) continue;
        // SFZ counts turns for each region, everything else for each key
        const int q = z.sn > 1 && z.q ? ++s.z->seq[(size_t) i] : q0;
        if (z.sn > 1 && q % z.sn != z.sp - 1) continue;
        if (given (z.r0) && (r < z.r0 || r >= z.r1)) continue;
        if (z.g != 0) cutGroup (s, z.g, id);
        const auto* w = get (z.smp); if (w == nullptr || (m != nullptr && m->mute)) continue;
        if (trig == Trig::attack) { ++count; if (h.nz < 16) h.zs[h.nz++] = i; }
        if (m != nullptr) { s.alt += count < 2; sfz (s, z, *m, n, k, m->vp && trig == Trig::attack ? s.lastv : x, ch, trig, rec, id, i, s.alt % 2); continue; }
        // a SoundFont group in which only one sound may play at a time, such as closed and open hi-hat
        if (z.xc) for (int j = 0; j < nv; ++j) if (v[j]->st == &s && v[j]->xc == z.xc && v[j]->note != n) fade (*v[j], .012);
        PlayO o; o.g = (! given (z.vt) ? vel (x) : z.vt < 0 ? -z.vt * (1 - vel (x, 2)) : 1 - z.vt + z.vt * vel (x, 2)) * p10 (z.lv / 20);
        o.semi = (k - z.rt) * z.kt + z.tn; o.note = n; o.key = k; o.ch = ch; o.off0 = z.of * (*w)->rt; o.lm = z.lm; o.ls = z.ls; o.le = z.le; o.zs = &s.z; o.z = &z; o.vl = x; o.eid = id; o.i = i;
        play (s, *w, o);
    }
    if (count) addHit (h);
}

// SFZ groups: a region that starts in a group stops the voices that name this group in off_by, but not those of the same stroke
void Engine::cutGroup (Strip& s, double g, int64_t id)
{
    for (int i = 0; i < nv; ++i) { auto& w = *v[i]; if (w.st == &s && w.z != nullptr && w.z->ob == g && w.eid != id && w.fd == 0) { if (w.z->om == 1) release (w); else fade (w, w.z->om == 2 ? std::max (.001, w.z->ot) : .006); } }
}

// a zone with modulation or conditions: everything that is settled when the note starts
void Engine::sfz (Strip& s, const Zone& z, const Mod& m, int n, int k, int x, int ch, Trig trig, const Strip::Rec* rec, int64_t id, int i, int alt)
{
    const auto& w = *get (z.smp); const double rt = w->rt; auto& t = probe; t.note = n; t.key = k; t.vl = x; t.r1 = rand(); t.alt = alt;
    const auto V = [&] (const Val& a) { return val (s, &t, a); }; const auto rnd = [this] { return rand() * 2 - 1; }; const bool after = m.after();
    double c = (x / 127.0) * (x / 127.0);
    if (! m.vc.empty()) { std::pair<double, double> a { 0, 0 }; for (const auto& b : m.vc) { if (b.first >= x) { const double d = b.first - a.first; c = a.second + (b.second - a.second) * (x - a.first) / (d != 0 ? d : 1); break; } a = b; c = b.second; } }
    const double vt = clampd ((given (z.vt) ? z.vt : 1) + V (m.vtc) / 100, -1, 1); double db = z.lv + (m.ak != 0 ? m.ak * (k - m.akc) : 0); if (m.ar != 0) db += m.ar * rnd();
    if (after && m.rd != 0 && rec != nullptr) db -= m.rd * (time - rec->t) / sr;
    double g = (vt < 0 ? -vt * (1 - c) : 1 - vt + vt * c) * p10 (db / 20);
    for (const auto& [q, at] : { std::pair<const Xf&, double> (m.xk, k - s.p.rs), std::pair<const Xf&, double> (m.xv, x) })
    {
        if (! q.has) continue;
        if (q.in.has) g *= xpos (at, q.in.a, q.in.b, false, q.lin);
        if (q.out.has) g *= xpos (at, q.out.a, q.out.b, true, q.lin);
    }
    if (g < 1e-6 && m.c.empty() && m.xc.empty()) return;
    double semi = (k - z.rt) * z.kt + z.tn + (m.pv != 0 ? m.pv * x / 127 / 100 : 0); if (m.pr != 0) semi += m.pr * rnd() / 100;
    if (m.np || m.po)
    {
        Voice *l[POOL], *nl[POOL]; int a = 0, b = 0;
        for (int j = 0; j < nv; ++j) { auto* u = v[j]; if (u->st == &s && u->fd == 0 && u->eid != id && (z.g != 0 ? u->z != nullptr && u->z->g == z.g : u->i == i)) { l[a++] = u; if (u->note == n) nl[b++] = u; } }
        if (m.np) for (int j = 0; j < b - m.np + 1; ++j) fade (*nl[j], .012);
        if (m.po) for (int j = 0; j < a - m.po + 1; ++j) fade (*l[j], .012);
    }
    PlayO o; o.hasE = m.hasEnv; if (m.hasEnv) o.E = values (s, &t, m.env);
    double ox = m.ox != 0 ? m.ox * rand() : 0; o.off0 = z.of * rt + (ox + std::max (0.0, V (m.of))) * rt;
    o.g = g; o.semi = semi; o.note = n; o.key = k; o.ch = ch; o.lm = after || m.ct || trig == Trig::cc ? Loop::oneShot : z.lm; o.ls = z.ls; o.le = z.le; o.zs = &s.z; o.z = &z; o.vl = x; o.eid = id; o.i = i;
    o.m = &m; o.after = after; o.rev = m.rev; o.r1 = t.r1; o.alt = alt;
    play (s, w, o);
}

// instruments of both kinds of message: a key that is let go ends the note even if it was played in the other layout, or in a song that was left
void Engine::off (bool, int n, int only, int ch)
{
    for (size_t j = 0; j < st.size(); ++j)
    {
        auto& s = *st[j]; if (! s.hasP || ! s.p.inst || (only >= 0 && s.id != only && ! s.left)) continue;
        // the channel a note came in on also ends it, even if the instrument was switched to another channel meanwhile
        const auto mine = [&] (int c) { return ch == 0 || s.p.ch == 0 || c == 0 || c == ch; };
        s.kd.reset ((size_t) n);
        if (! s.p.poly)
        {
            const bool any = ! s.held.empty(); const auto top = any ? s.held.back() : Strip::Held { -1, 0, 0 };
            s.held.erase (std::remove_if (s.held.begin(), s.held.end(), [&] (const Strip::Held& h) { return h.n == n && mine (h.ch); }), s.held.end());
            if (any && top.n == n && mine (top.ch) && ! s.held.empty())
            {
                for (int i = 0; i < nv; ++i) if (v[i]->st == &s && ! v[i]->pad) fade (*v[i], .012);
                const auto h = s.held.back(); inst (s, h.n, h.v, h.ch); continue;
            }
        }
        const auto rec = s.dn[n];
        if (rec.has && mine (rec.ch))
        {
            s.dn[n].has = false; --s.dnN;
            if (s.x && s.x->rel)
            {
                inst (s, n, rec.v, rec.ch, Trig::releaseKey, &rec);
                if (pedal (s)) { s.rq.erase (std::remove_if (s.rq.begin(), s.rq.end(), [n] (const Strip::Rq& a) { return a.n == n; }), s.rq.end()); s.rq.push_back ({ n, rec }); }
                else inst (s, n, rec.v, rec.ch, Trig::release, &rec);
            }
        }
        for (int i = 0; i < nv; ++i)
        {
            auto& w = *v[i];
            if (w.st == &s && w.note == n && mine (w.ch) && ! w.rel && ! w.once && ! w.pad) { if (w.wait > 0) { w.dead = true; continue; } if (pedal (s) && ! (w.m != nullptr && w.m->ns)) w.sus = true; else release (w); }
        }
    }
}

void Engine::release (Voice& x)
{
    if (x.rel) return;
    x.rel = true; x.rk = std::exp (-6.9 / (std::max (.004, x.st->p.rel + x.xr) * sr));
    // an envelope of points that shapes the volume has its own ending
    if (x.tail > 0) { x.rk = 1; x.end = x.tail * sr; }
}
// LISTEN: one sample at a time, until the button is let go
void Engine::hush (double t) { for (int i = 0; i < nv; ++i) if (v[i]->listen) fade (*v[i], t); }
void Engine::fade (Voice& x, double t) { const double d = 1 / (t * sr); if (x.fd == 0 || d > x.fd) x.fd = d; }

//======================================================================================================================
void Engine::drum (Strip& s, int vl)
{
    if (! s.z) return;
    const auto& c = s.p;
    if (c.choke)
    {
        for (int i = 0; i < nv; ++i) if (v[i]->st != &s && v[i]->st->p.choke == c.choke && ! v[i]->st->p.inst) fade (*v[i], .012);
        for (auto& o : st) if (o.get() != &s && o->hasP && o->p.choke == c.choke) o->rings = 0;
    }
    int mine = 0; for (int i = nv; i--;) if (v[i]->st == &s && ++mine >= 8) fade (*v[i], .03);
    bool any = false; const HcParams* hc = c.hasHc ? &c.hc : nullptr;
    for (int li = 0; li < (int) s.z->layers.size(); ++li)
    {
        const auto& l = s.z->layers[(size_t) li]; if (vl < l.a || vl > l.b) continue;
        const LayerS* z[16]; int n = 0; for (const auto& x : l.s) if (n < 16 && get (x.smp) != nullptr) z[n++] = &x;
        if (n == 0) continue;
        any = true; const double g = vel (vl);
        Strip::RR* rr = nullptr; for (int i = 0; i < s.rrN; ++i) if (s.rr[i].a == l.a && s.rr[i].b == l.b) rr = &s.rr[i];
        if (rr == nullptr) { if (s.rrN < 64) rr = &s.rr[s.rrN++]; else { rr = &s.rr[s.rrAt]; s.rrAt = (s.rrAt + 1) % 64; } *rr = {}; rr->a = l.a; rr->b = l.b; }
        const auto one = [&] (const LayerS& x, double og = 1, double ct = 0, double tone = 0, double lag = 0, double base = NONE)
        {
            PlayO o; o.g = g * p10 (x.lv / 20) * og; o.semi = x.tn + ct / 100; o.atk = c.atk; o.drum = true; o.vel = vl; o.ct = ct; o.tone = tone; o.lag = lag; o.base = base;
            play (s, *get (x.smp), o);
        };
        int k;
        if (n > 2 || ! c.rr) { k = (rr->last + 1) % n; one (*z[k]); }
        else
        {
            const int rrn = (int) clampd (c.rrn, 2, 4); k = next (*rr, rrn); const double* h = HITS[k]; const bool plain = n == 2 && k < 2;
            if (n == 1) one (*z[0], p10 (h[1] / 20), h[0], h[2]);
            else
            {
                const double a = MIX[rrn][k] / 100; const double* j = k > 1 ? h : HITS[0]; double G = p10 (j[1] / 20);
                if (a == 1) one (*z[0]);
                else if (a == 0) one (*z[1]);
                else
                {
                    const auto& pr = l.pr;
                    // two different sounds partly cancel when mixed: bring the mix back to a loudness between the two
                    if (pr.has)
                    {
                        const double p = a * p10 (z[0]->lv / 20), q = (1 - a) * p10 (z[1]->lv / 20), e = p * p * pr.aa + q * q * pr.bb + 2 * p * q * pr.ab;
                        if (e > 0) G *= clampd (std::sqrt ((p * p * pr.aa / a + q * q * pr.bb / (1 - a)) / e), .5, 2);
                    }
                    one (*z[0], a * G, j[0], j[2]); one (*z[1], (1 - a) * G * pr.inv, j[0], j[2], pr.lag, (*get (z[0]->smp))->on);
                }
            }
            // the ring only adds: the drum itself is never turned down for it
            if (c.ring > 0)
            {
                const int w = n == 2 && MIX[rrn][k] < 50 ? 1 : 0;
                s.ring[s.rings] = ringOf (**get (z[w]->smp), c, g * c.ring * h[3] / 100 * p10 (z[w]->lv / 20), std::pow (2, (c.tune + z[w]->tn + (plain ? 0 : h[0] / 100)) / 12)); s.ring[s.rings].hc = velCut (hc, vl, sr);
                if (++s.rings > 4) { for (int i = 0; i < 4; ++i) s.ring[i] = s.ring[i + 1]; s.rings = 4; }
            }
        }
        rr->last = k; addHit ({ s.id, li, k, 0, vl, 0, {}, false });
    }
    if (! any) addHit ({ s.id, -1, 0, 0, vl, 0, {}, false });
}

// every variation once in random order, then again in a new order, never the same twice in a row
int Engine::next (Strip::RR& b, int n)
{
    const auto fill = [&] { b.n = b.bn = n; for (int i = 0; i < n; ++i) b.bag[i] = i; };
    if (b.bn == 0 || b.n != n || (b.bn == 1 && b.bag[0] == b.last)) fill();
    int l[4], m = 0; for (int i = 0; i < b.bn; ++i) if (b.bag[i] != b.last) l[m++] = b.bag[i];
    const int k = b.last < 0 ? 0 : l[(int) std::floor (rand() * m)];
    int w = 0; for (int i = 0; i < b.bn; ++i) if (b.bag[i] != k) b.bag[w++] = b.bag[i];
    b.bn = w; return k;
}

Voice* Engine::play (Strip& s, const std::shared_ptr<const Sample>& x, const PlayO& o)
{
    if (nv >= POOL - 1) remove (0);
    Voice& w = *spare[--nspare]; w.reset(); w.st = &s; w.s = x; w.stereo = ! x->r.empty(); w.l = x->l.data(); w.r = w.stereo ? x->r.data() : w.l;
    if (x->n < 1) { spare[nspare++] = &w; w.reset(); return nullptr; }
    if (o.rev) { w.l += x->n - 1; w.r += x->n - 1; w.step = -1; }
    w.smp = x->slot; w.listen = o.listen; w.note = o.note; w.ch = o.ch; w.once = o.once || o.lm == Loop::oneShot; w.semi = o.semi; w.g = o.g; w.pos = o.off0; w.N = x->n;
    if (o.zs != nullptr) w.zs = *o.zs;
    w.z = o.z; w.eid = o.eid; w.i = o.i; w.after = o.after; w.age = age++; w.bt = time;
    if (newPad) { w.pad = newPad; w.pg = 0; w.pi = 1 / (std::max (.02, padT) * sr); w.soft = soft; }
    if (o.drum)
    {
        const double a = (o.atk - .5) * 2; double skip = 0;
        if (a < 0) { skip = -a * (given (o.base) ? o.base : x->on); w.bo = -a * .5; w.bk = std::exp (-1 / (.012 * sr)); }
        if (a > 0) { w.env = 0; w.ai = 1 / (std::max (.0005, .1 * a * a) * sr); } else if (skip > 1) { w.env = 0; w.ai = 1 / (.0003 * sr); }
        w.pos += skip + o.lag;
    }
    else
    {
        const double t = o.once ? 0 : s.p.att + (o.z ? o.z->xa : 0); if (t > .0005) { w.env = 0; w.ai = 1 / (t * sr); }
        const Loop lm = o.lm != Loop::unset ? o.lm : x->le > 0 ? Loop::cont : Loop::unset;
        if ((lm == Loop::cont || lm == Loop::sustain) && ! o.once)
        {
            const double r = x->rt, ls = given (o.ls) ? o.ls * r : x->ls, le = given (o.le) ? (o.le + 1) * r : x->le > 0 ? x->le : x->n;
            if (le - ls > 8 && le <= x->n + 1) { w.lm = lm; w.ls = ls; w.le = std::min (le, (double) x->n); w.hasLe = true; }
        }
    }
    if (w.pad) w.g *= pg0;
    if (! o.drum && ! o.listen && ! w.hasLe && (s.p.hold.on || w.pad) && (! w.once || w.pad) && ! o.after)
        if (auto* q = padLoop (*x, s.p.hold, o.rev, sr); q->ok && q->le < w.N && w.pos < q->le) { w.enter (q); w.once = false; }
    if (const auto* z = o.z)
    {
        // what SoundFont and SFZ files set per sample: pan, level after the attack (hold, decay, sustain) and a filter of its own
        if (given (z->pn)) { const double a = (z->pn + 1) * kPi / 4; w.gl = kSqrt2 * std::cos (a); w.gr = kSqrt2 * std::sin (a); }
        if (z->ds > 0 && ! o.listen)
        {
            const auto k = [&] (double c) { return std::pow (2, (60 - o.key) * c / 1200); };
            w.dh = jsRound (z->dh * k (z->hk) * sr); w.dm = p10 (-5 / (std::max (.001, z->dd * k (z->dk)) * sr)); w.df = p10 (-z->ds / 20);
        }
        if (z->fc != 0 || ! z->fi.empty() || ! z->pe.empty()) { const double r = rand(); w.fl = zoneFx (*z, o.key, o.vl != 0 ? o.vl : 100, r, sr, nullptr, w.fc); }
        w.xc = o.listen ? 0 : z->xc; w.xr = z->xr;
    }
    if (const auto* m = o.m)
    {
        const auto& z = *o.z; w.m = m; w.xs = s.x; w.vl = o.vl; w.key = o.key; w.r1 = o.r1; w.alt = o.alt; w.t = 0;
        for (size_t i = 0; i < std::min (m->l.size(), (size_t) MAXLFO); ++i) w.ph[i] = m->l[i].ph;
        double dl = std::max (0.0, val (s, &w, m->dl)); if (m->dr != 0) dl += m->dr * rand(); w.wait = jsRound (dl * sr);
        double pn = (given (z.pn) ? z.pn : 0) + (m->pk != 0 ? m->pk * (w.key - m->pkc) / 100 : 0) + (m->pvt != 0 ? m->pvt * w.vl / 12700 : 0); if (m->pnr != 0) pn += m->pnr * (rand() * 2 - 1) / 100; w.pn = clampd (pn, -1, 1);
        if (given (m->end)) w.N = (int) std::min ((double) x->n, std::max (1.0, (m->end + 1) * x->rt));
        if (w.le > w.N) { w.le = 0; w.hasLe = false; }
        if (w.lp != nullptr && w.lp->le > w.N) w.leave();
        w.ct = m->ct; w.wd0 = m->wd;
        if (o.hasE)
        {
            const auto& E = o.E; const double at = std::max (0.0, (o.once ? 0 : s.p.att + z.xa) + E.at), q = clampd (E.st / 100, 0, 1);
            w.env = at > .0005 || E.de > 0 ? q : 1; w.ai = w.env < 1 ? (1 - q) / (std::max (.0005, at) * sr) : 0; w.ed = std::max (0.0, jsRound (E.de * sr));
            const double su = clampd (E.su, 0, 100) / 100; w.df = std::max (1e-5, su); w.dg = 1; w.dh = std::max (0.0, jsRound (E.ho * sr)); w.dm = su < 1 ? std::exp (-EGK / (std::max (.001, E.dc) * sr)) : 1; w.xr = z.xr + E.re;
        }
        int np = 0; const int ne = (int) std::min (m->e.size(), (size_t) MAXEG);
        for (int i = 0; i < ne; ++i)
        {
            const auto& e = m->e[(size_t) i]; auto& g = w.egs[i]; g.points = e.points; g.s = e.s; g.p0 = np; g.np = 0;
            if (e.points) for (const auto& p : e.p) { if (np >= MAXPTS) break; w.pts[np][0] = std::max (0.0, val (s, &w, p.t)); w.pts[np][1] = val (s, &w, p.l); w.pts[np][2] = p.k; ++np; ++g.np; }
            else
            {
                const auto a = values (s, &w, e.a); const auto c = [] (double y) { return std::max (0.0, y); };
                g.a = { c (a.de), std::min (1.0, c (a.st) * .01), c (a.at), c (a.ho), c (a.dc), std::min (1.0, c (a.su) * .01), c (a.re) };
            }
            if (g.points && g.np == 0) { g.points = false; g.a = {}; }
        }
        for (int i = 0; i < ne; ++i)
            if (m->e[(size_t) i].main && w.egs[i].points)
            {
                const auto& g = w.egs[i]; const auto sum = [&] (int from) { double y = 0; for (int q = from; q < g.np; ++q) y += w.pts[g.p0 + q][0]; return y; };
                w.tail = std::max (.01, sum ((g.s >= 0 ? g.s : g.np - 1) + 1));
                if (g.s < 0) { w.once = true; w.env = 1; w.end = sum (0) * sr; w.rel = true; w.rk = 1; }
            }
        mod (w, 0);
    }
    if (o.tone != 0) w.tg = p10 (o.tone * .3 / 20);
    const HcParams* hc = s.p.hasHc ? &s.p.hc : nullptr;
    if (o.ct != 0) w.g *= evenGain (*x, w.semi - o.ct / 100 + s.p.tune, o.ct, w.tg, hc, o.vel, sr);
    if (o.vel != 0 && hc != nullptr) w.hc = velCut (hc, o.vel, sr);
    v[nv++] = &w;
    if (nv > MAXV)
    {
        Voice* old = nullptr; for (int i = 0; i < nv; ++i) { auto* u = v[i]; if (u->fd == 0 && ! u->pad && (old == nullptr || (u->rel && ! old->rel) || (u->rel == old->rel && u->age < old->age))) old = u; }
        if (old != nullptr) fade (*old, .01);
    }
    if (nv > MAXV + 48) remove (0);
    return &w;
}

// controllers, LFOs and envelopes of a voice, once per block; volume and pan glide to their new values within it
void Engine::mod (Voice& w, int n)
{
    const auto& m = *w.m; const auto& s = *w.st; auto* T = w.T; std::fill (T, T + tCount, 0.0); double a = 1; const double dt = n / sr; w.t += dt;
    const auto add = [&] (const std::vector<To>& to, double y, bool eg)
    {
        for (const auto& q : to) { const double d = val (s, &w, q.v, n); if (q.k == tA) a *= eg ? 1 - std::min (1.0, std::abs (d) / 100) + d / 100 * y : 1 + d / 100 * y; else T[q.k] += d * y; }
    };
    for (const auto& c : m.c) for (const auto& q : c.second) { if (c.first == tA) a *= item (s, &w, q, n) / 100; else T[c.first] += item (s, &w, q, n); }
    for (const auto& c : m.xc) a *= xpos (ctl (s, c.c, &w) * 127, c.lo, c.hi, c.out, c.lin);
    for (int i = 0; i < (int) std::min (m.l.size(), (size_t) MAXLFO); ++i)
    {
        const auto& l = m.l[(size_t) i]; const double t = w.t - std::max (0.0, val (s, &w, l.d)); if (t < 0) continue;
        w.ph[i] += std::max (0.0, val (s, &w, l.f, n)) * dt; const double p = w.ph[i]; double q;
        if (l.n != 0 && p - l.ph >= l.n) q = 0;
        else if (l.w == 12) { const double c = std::floor (p); if (w.shAt[i] != c) { w.shAt[i] = c; w.sh[i] = rand() * 2 - 1; } q = w.sh[i]; }
        else q = wave (l.w, p);
        const double fa = std::max (0.0, val (s, &w, l.a)); add (l.to, (q * l.sc + l.o) * (fa > 0 ? std::min (1.0, t / fa) : 1), false);
    }
    if (w.rel && ! given (w.t0)) { w.t0 = w.t; std::memcpy (w.l0, w.lv, sizeof w.lv); }
    const double tr = given (w.t0) && ! w.once ? w.t - w.t0 : NONE;
    for (int i = 0; i < (int) std::min (m.e.size(), (size_t) MAXEG); ++i)
    {
        const auto& q = w.egs[i]; const auto* p = w.pts + q.p0;
        const double y = q.points ? (given (tr) && q.s >= 0 ? flex (p, q.np, tr, q.s + 1, w.l0[i], -1) : flex (p, q.np, w.t, 0, p[0][0] != 0 ? 0 : p[0][1], q.s)) : adsr (q.a, w.t, tr, w.l0[i]);
        add (m.e[(size_t) i].to, y, true); w.lv[i] = y;
    }
    const double g = a * p10 (T[tV] / 20), pn = clampd (w.pn + T[tPan] / 100, -1, 1), ps = clampd (m.ps + T[tPos] / 100, -1, 1), A = (pn + 1) * kPi / 4, B = (ps + 1) * kPi / 4,
                 gl = g * 2 * std::cos (A) * std::cos (B), gr = g * 2 * std::sin (A) * std::sin (B);
    if (n) { w.dgl = (gl - w.gl) / n; w.dgr = (gr - w.gr) / n; } else { w.gl = gl; w.gr = gr; }
    w.mp = T[tP] / 100; w.wd = w.wd0 + T[tWid] / 100;
    if (m.f && (! w.z->fi.empty() || ! w.z->pe.empty())) { if (! given (w.x0)) w.x0 = rand(); w.fl = zoneFx (*w.z, w.key, w.vl, w.x0, sr, T, w.fc); }
}

void Engine::voice (Voice& w, float* L, float* R, int n)
{
    // LOOP SUSTAIN was switched off: outside the crossfade the note leaves the loop, at the level and tone it has reached
    if (w.lpOff && w.pos <= w.lp->le - w.lp->X) { if (w.pos > w.lp->ls) ease (w, *w.lp, 1); w.leave(); w.lpOff = false; }
    // FADE OUT: once a note goes round, its lows and highs fall at the sample's own rate times the knob. A sound that does not fade by itself gets
    // a gentle rate instead, faster for higher notes
    double fa = 1, fb = 1;
    if (w.lp != nullptr && w.pos > w.lp->ls)
    {
        w.go = true;
        if (const double f = w.pad ? 0 : w.st->p.hold.f; f != 0)
        {
            const double c = std::pow (2, (w.semi + w.st->p.tune) / 12), a = std::max (w.lp->fl * sr * c, 1.5 * std::pow (2, ((w.m != nullptr ? w.key : w.note) - 60) / 18)), b = clampd (w.lp->fh * sr * c, a, a * 2.5);
            fa = p10 (-a * f / 20 / sr); fb = p10 (-b * f / 20 / sr);
        }
    }
    if (w.eg[2] > 0) { const double k = std::min (1.0, w.eg[2] / n); fa *= std::pow (w.eg[0], k); fb *= std::pow (w.eg[1], k); w.eg[2] -= n; }
    const auto* lp = w.lp; const bool shaped = w.go || w.eg[2] > 0, soft1 = w.soft; const double KS = lp != nullptr || shaped || w.qa != 1 ? 1 - std::exp (-kTau * LSPLIT / sr) : 0, pi = w.pi;
    double qa = w.qa, qb = w.qb, za = w.za, zb = w.zb, ya = w.ya, yb = w.yb, pg = w.pg, pl = 1, dl = 0;
    // the pad's own LEVEL, also while it sounds
    if (w.pad) { const auto& P = w.st->p.pad; const double to = P.on && given (P.lv) ? P.lv : given (w.pt) ? w.pt : 1; w.pt = to; pl = given (w.pl) ? w.pl : to; w.pl = std::abs (to - pl) < 1e-4 ? to : pl + (to - pl) * (1 - std::exp (-n / (.03 * sr))); dl = (w.pl - pl) / n; }

    const float *l = w.l, *r = w.r; const std::ptrdiff_t sp = w.step; const int N = w.N; const double inc = std::pow (2, (w.semi + w.mp + w.st->p.tune + (w.note >= 0 ? bent (w) : 0)) / 12);
    double pos = w.pos, env = w.env, ai = w.ai, bo = w.bo, fm = w.fm, tl = w.tl, tr = w.tr, dg = w.dg, dh = w.dh, gl = w.gl, gr = w.gr, ed = w.ed;
    const double bk = w.bk, dm = w.dm, df = w.df, dgl = w.dgl, dgr = w.dgr, wd = w.wd, fd = w.fd, rk = w.rk, g = w.g, tg = w.tg, ls = w.ls, le = w.le;
    const bool rel = w.rel, loop = w.hasLe && ! (w.lm == Loop::sustain && rel), stereo = w.stereo; auto& hc = w.hc;
    int i = 0; if (w.wait > 0) { i = (int) std::min ((double) n, w.wait); w.wait -= i; }
    for (; i < n; ++i)
    {
        if (pos < 0) { pos += inc; continue; }
        if (loop && pos >= le) pos = ls + std::fmod (pos - le, le - ls);
        if (lp != nullptr && pos >= lp->le) { pos -= lp->le - lp->ls; za = ya; zb = yb; }
        int p = pos >= N ? N : (int) pos;
        if (p >= N) { if (w.ct > 1) { --w.ct; pos -= N; p = (int) std::min (pos, (double) N); if (p >= N) { p = 0; pos = 0; } } else { w.dead = true; break; } }
        const double f = pos - p; const std::ptrdiff_t i0 = p ? p - 1 : 0, i2 = p + 1 < N ? p + 1 : p, i3 = p + 2 < N ? p + 2 : i2; const double at = p + 2 >= N && ! loop ? 0 : 1;
        // 4-point, 3rd-order Hermite interpolation; exact when the pitch is unchanged
        double a = l[i0 * sp], b = l[p * sp], c = l[i2 * sp], d = l[i3 * sp], y = ((.5 * (d - a) + 1.5 * (b - c)) * f + (a - 2.5 * b + 2 * c - .5 * d)) * f * f + .5 * (c - a) * f + b, z = y;
        if (stereo) { a = r[i0 * sp]; b = r[p * sp]; c = r[i2 * sp]; d = r[i3 * sp]; z = ((.5 * (d - a) + 1.5 * (b - c)) * f + (a - 2.5 * b + 2 * c - .5 * d)) * f * f + .5 * (c - a) * f + b; }
        if (lp != nullptr && pos > lp->ls)
        {
            const double ga = lp->gain (lp->gl, pos), gb = lp->gain (lp->gh, pos); za += (y - za) * KS; zb += (z - zb) * KS; y = za * ga * qa + (y - za) * gb * qb; z = zb * ga * qa + (z - zb) * gb * qb;
            if (const double t = (pos - lp->le + lp->X) / lp->X; t > 0)
            {
                // the long crossfade: what comes before the start fades in under the end. How alike they are decides the level in between
                const double si = std::sin (t * kPi / 2), co = std::cos (t * kPi / 2), q = 1 / std::sqrt (1 + 2 * lp->c * si * co), P = pos - (lp->le - lp->ls), jf = std::floor (P), u = P - jf, G = lp->gain (lp->gl, P), H = lp->gain (lp->gh, P);
                const auto j = (std::ptrdiff_t) jf; const auto ip = [=] (const float* e) { const double A = j > 0 ? e[(j - 1) * sp] : 0, B = e[j * sp], C = e[(j + 1) * sp], D = e[(j + 2) * sp]; return ((.5 * (D - A) + 1.5 * (B - C)) * u + (A - 2.5 * B + 2 * C - .5 * D)) * u * u + .5 * (C - A) * u + B; };
                double e = ip (l), h = stereo ? ip (r) : e; ya += (e - ya) * KS; yb += (h - yb) * KS; e = ya * G * qa + (e - ya) * H * qb; h = yb * G * qa + (h - yb) * H * qb; y = (y * co + e * si) * q; z = (z * co + h * si) * q;
            }
            qa *= fa; qb *= fb;
        }
        else if (shaped || qa != 1) { za += (y - za) * KS; zb += (z - zb) * KS; y = za * qa + (y - za) * qb; z = zb * qa + (z - zb) * qb; qa *= fa; qb *= fb; }
        if (wd != 1) { const double e = (y + z) * .5, h = (y - z) * .5 * wd; y = e + h; z = e - h; }
        if (tg != 1) { tl += (y - tl) * KT; tr += (z - tr) * KT; y = tl + (y - tl) * tg; z = tr + (z - tr) * tg; }
        for (int k = 0; k < hc.n; ++k) { auto& q = hc.c[k]; double u = q[0] * y + q[1] * q[3] + q[2] * q[4]; q[3] = y; q[4] = y = u; u = q[0] * z + q[1] * q[5] + q[2] * q[6]; q[5] = z; q[6] = z = u; }
        if (ed > 0 && ! rel) --ed; else if (ai != 0 && ! rel) { env += ai; if (env >= 1) { env = 1; ai = 0; } } else if (rel) env *= rk;
        if (dg > df && ai == 0 && ! rel) { if (dh > 0) --dh; else if ((dg *= dm) < df) dg = df; }
        double e = env * g * at * dg; if (bo != 0) { e *= 1 + bo; bo *= bk; if (bo < 1e-4) bo = 0; }
        if (pi != 0) { pg += pi; if (pg >= 1) pg = 1; else if (pg <= 0) { w.dead = true; break; } }
        if (pg < 1) { const double q = std::sin (pg * kPi / 2); e *= soft1 ? q * q : q; }
        if (pl != 1 || dl != 0) { e *= pl; pl += dl; }
        if (fd != 0) { fm -= fd; if (fm <= 0) { w.dead = true; break; } e *= fm; }
        L[i] = (float) (L[i] + y * e * gl); R[i] = (float) (R[i] + z * e * gr); gl += dgl; gr += dgr; pos += inc;
    }
    if (w.end > 0 && (w.end -= n) <= 0) fade (w, .005);
    if ((rel && env < 1e-4) || dg < 2e-5 || qa < 3e-5) w.dead = true;
    w.qa = qa; w.qb = qb; w.za = za; w.zb = zb; w.ya = ya; w.yb = yb; w.pg = pg; if (pg >= 1 && pi > 0) { w.pi = 0; w.soft = false; }
    w.pos = pos; w.gl = gl; w.gr = gr; w.ed = ed; w.dg = dg; w.dh = dh; w.env = env; w.ai = ai; w.bo = bo; w.fm = fm; w.tl = tl; w.tr = tr;
}

// pitch wheel in half steps: two each way unless an SFZ file says otherwise
double Engine::bent (const Voice& w) const
{
    const int c = w.st->p.ch; const double x = (c ? bend[c] : bendAny) + w.st->wb; if (w.z == nullptr || ! w.z->hasBw) return x;
    const auto* b = w.z->bw; double y = x > 0 ? x / 2 * b[0] : -x / 2 * b[1]; if (b[2] != 0) y = std::trunc (y / b[2]) * b[2];
    return y / 100;
}

// a ring in the character of its sample (see SampleData.cpp): same tone, brightness and noise share, dying away half as fast as the
// drum itself so that it can be heard behind it. up = how far the drum is tuned
Ring Engine::ringOf (const Sample& m, const StripP& c, double g, double up)
{
    const auto& r = m.rg; const double w = c.buzz ? std::sqrt (clampd (r.noise, .4, .95)) : 0;
    const auto t = [up] (double x) { return clampd (2 * x / up, .5, 5); }; const auto pole = [&] (double f) { return 1 - std::exp (-kTau * std::min (.45, f * up / sr)); };
    const double kh = pole (r.lo), kl = pole (r.hi);
    // overtones: at least a little, or a low drum's ring would hide under the drum
    double o[3], p = .12; static const double least[3] { .5, .35, 0 }; for (int i = 0; i < 3; ++i) { o[i] = std::max (r.o[i], least[i]); p += o[i] * o[i]; }
    const double T = .68 * std::sqrt (1 - w * w) / std::sqrt (p);
    // the wire noise is brought to the same strength whatever its colour
    double e = 0; for (int i = 1; i < 64; ++i) { const double q = 2 - 2 * std::cos (kPi * i / 64), l = kl * kl / (kl * kl + (1 - kl) * q); e += l * l * (1 - kh) * (1 - kh) * q / (kh * kh + (1 - kh) * q); }
    return { m.f0 * up, 0, g * m.pk * 1.15, { (c.buzz ? 0 : .35) * T, o[0] * T, o[1] * T, o[2] * T }, w * .48 * std::sqrt (3 * 63 / (e != 0 ? e : 1)), kh, kl,
             std::exp (-6.9 / (t (r.t) * sr)), std::exp (-6.9 / (t (r.tw) * sr)), 1, 1, 0, 1 / ((c.buzz ? .015 : .03) * sr), 0, 0, 0, {} };
}
void Engine::ringing (Strip& s, float* L, float* R, int n)
{
    int keep = 0;
    for (int j = 0; j < s.rings; ++j)
    {
        auto& q = s.ring[j]; const double w = kTau * q.f / sr;
        for (int i = 0; i < n; ++i)
        {
            if (q.in < 1) q.in += q.ai;
            q.ph += w; const double p = q.ph;
            double y = (q.o[0] * std::sin (p) + q.o[1] * std::sin (p * 1.59) + q.o[2] * std::sin (p * 2.14) + q.o[3] * std::sin (p * 2.65)) * q.e;
            if (q.w != 0) { const double x = rand() * 2 - 1; q.l1 += (x - q.l1) * q.kl; q.l2 += (q.l1 - q.l2) * q.kl; q.h += (q.l2 - q.h) * q.kh; y += (q.l2 - q.h) * q.w * q.ew; q.ew *= q.kw; }
            for (int k = 0; k < q.hc.n; ++k) { auto& c = q.hc.c[k]; const double z = c[0] * y + c[1] * c[3] + c[2] * c[4]; c[3] = y; c[4] = y = z; }
            y *= q.a * q.in; q.e *= q.k; L[i] = (float) (L[i] + y); R[i] = (float) (R[i] + y);
        }
        if (q.ph > 1e4) q.ph = std::fmod (q.ph, kTau * 100);
        if (q.a * std::max (q.e, q.w != 0 ? q.ew : 0) > 1e-5) { if (keep != j) s.ring[keep] = q; ++keep; }
    }
    s.rings = keep;
}

//======================================================================================================================
void Engine::process (float* const* out, int pairs, int n) { for (int o = 0; o < n; o += BLK) block (out, pairs, o, std::min (BLK, n - o)); }

void Engine::block (float* const* out, int pairs, int o, int n)
{
    const double sm = 1 - std::exp (-n / (.006 * sr)), dec = std::exp (-n / (.18 * sr)); const size_t bytes = sizeof (float) * (size_t) n;
    time += n; for (auto& e : sets) { std::memset (e->mL, 0, bytes); std::memset (e->mR, 0, bytes); e->use = false; for (int i = 0; i < FXN; ++i) { std::memset (e->sL[i], 0, bytes); std::memset (e->sR[i], 0, bytes); } }
    for (int c = 0; c < pairs * 2; ++c) if (out[c] != nullptr) std::memset (out[c] + o, 0, bytes);
    for (size_t j = 0; j < st.size(); ++j)
    {
        auto& s = *st[j]; auto& set = *s.set; set.use = true; if (! s.hasP) continue;
        float *mL = set.mL, *mR = set.mR; auto &sL = set.sL, &sR = set.sR;
        bool live = s.rings > 0; for (int i = 0; i < nv && ! live; ++i) live = v[i]->st == &s;
        if (live) s.quiet = 0;
        else if (s.quiet > sr * .4)
        {
            s.pk *= dec;
            if (s.gone || s.left) { lose (j--); if (! lateList.empty()) sweepSamples(); continue; }
            if (! s.idle) { s.idle = true; s.eq.clear(); s.ro.clear(); s.shOn = false; s.co.clear(); std::memset (s.lp, 0, sizeof s.lp); std::memset (s.hp, 0, sizeof s.hp); }
            jump (s); s.ro.rest (s.p.rot, n); if (s.shMem) s.shMem->tidy();
            continue;
        }
        s.idle = false; std::memset (bL, 0, bytes); std::memset (bR, 0, bytes); const bool rot = s.p.rot.has && s.p.rot.on;
        if (s.p.sh.on && ! s.shOn && s.shMem) { s.shMem->reset(); s.shOn = true; static constexpr int order[8] { 0, 4, 2, 6, 1, 5, 3, 7 }; s.shMem->turn = testRand != nullptr ? 0 : order[turn++ & 7]; }
        auto* sh = s.shm(); if (sh != nullptr) { sh->tidy(); plan (s); if (sh->many) for (int i = 0; i < sh->count(); ++i) { std::memset (sh->get (i)->L, 0, bytes); std::memset (sh->get (i)->R, 0, bytes); } }
        if (live)
        {
            for (int i = 0; i < nv; ++i)
            {
                auto& w = *v[i]; if (w.st != &s) continue;
                if (w.m != nullptr && w.m->dyn && ! (w.wait > n)) mod (w, n);
                const bool own = sh != nullptr && sh->many && w.gw != nullptr; float *X = own ? w.gw->L : bL, *Y = own ? w.gw->R : bR;
                if (w.fl == 0) voice (w, X, Y, n);
                else
                {
                    std::memset (fL, 0, bytes); std::memset (fR, 0, bytes); voice (w, fL, fR, n);
                    for (int k = 0; k < w.fl; ++k) svfRun (w.fc[k], w.fs[k], fL, fR, 0, n);
                    for (int k = 0; k < n; ++k) { X[k] += fL[k]; Y[k] += fR[k]; }
                }
                if (sh != nullptr && w.dead && w.gw != nullptr && ! w.rel && w.fd == 0 && w.note >= 0 && ! w.pad) w.gw->gone.set (glowKey (w), w.bt);
            }
            if (sh != nullptr && sh->many) for (int i = 0; i < sh->count(); ++i) { const auto& g = *sh->get (i); for (int k = 0; k < n; ++k) { bL[k] += g.L[k]; bR[k] += g.R[k]; } }
            if (s.rings) ringing (s, bL, bR, n);
        }
        Svf high, below; const Svf *cut = nullptr, *low = nullptr;
        if (s.p.inst)
        {
            const double to = std::log (s.p.cut); s.cut = s.hasCut ? s.cut + (to - s.cut) * sm : to; s.hasCut = true; const double f = std::exp (s.cut);
            if (f < 19500) { high = lowPass (f, .7071, sr); cut = &high; svfRun (high, s.lp, bL, bR, 0, n); } else std::memset (s.lp, 0, sizeof s.lp);
        }
        // LOW CUT: 12 dB per octave, as the high cut. Off, nothing at all happens here
        if (s.p.low != 0 || (s.hasLow && s.low != 0))
        {
            const double f = s.p.low, ten = std::log (10.0), to = std::log (f != 0 ? f : 10.0), was = s.low != 0 ? s.low : ten;
            s.low = ! s.hasLow ? (f != 0 ? to : 0) : was + (to - was) * sm; if (f == 0 && s.low < std::log (10.5)) s.low = 0;
            if (s.low != 0) { below = highPass (std::exp (s.low), .7071, sr); low = &below; svfRun (below, s.hp, bL, bR, 0, n); }
            else
            {
                // its last block goes over into the plain sound, so that switching it off does not click
                std::memcpy (fL, bL, bytes); std::memcpy (fR, bR, bytes); svfRun (highPass (10.5, .7071, sr), s.hp, bL, bR, 0, n);
                for (int i = 0; i < n; ++i) { const double k = (double) (i + 1) / n; bL[i] = (float) (bL[i] + ((double) fL[i] - bL[i]) * k); bR[i] = (float) (bR[i] + ((double) fR[i] - bR[i]) * k); }
                std::memset (s.hp, 0, sizeof s.hp);
            }
        }
        else s.low = 0;
        s.hasLow = true;
        const auto power = [&] { double e = 0; for (int i = 0; i < n; ++i) e += (double) bL[i] * bL[i] + (double) bR[i] * bR[i]; return e; };
        const double e0 = rot ? power() : 0; s.eq.run (bL, bR, n);
        // what the equalizer adds, over about a second
        if (rot) { const double e1 = power(), k = 1 - std::exp (-n / (1 * sr)); s.b0 += (e0 - s.b0) * k; s.b1 += (e1 - s.b1) * k; }
        s.co.run (bL, bR, n); s.ro.run (bL, bR, n, s.p.rot, s.b0 > 1e-7 ? clampd (std::sqrt (s.b1 / s.b0), .1, 10) : 1);
        // with the Rotary on, the sound of all notes together goes through it, so the newest shimmer gets everything
        if (sh != nullptr) { if (sh->many && ! rot) sh->filter (cut, low, s.eq, n); sh->run (bL, bR, n, s.p.sh, rot); }
        if (s.fresh) jump (s);
        const auto& p = s.p; const double g = p.on && ! s.gone ? p.g : 0, a = (p.pan + 1) * kPi / 4, tl = g * std::min (1.0, kSqrt2 * std::cos (a)), tr = g * std::min (1.0, kSqrt2 * std::sin (a));
        const double l0 = s.gl, r0 = s.gr, p0 = s.s1, q0 = s.s2, r3 = s.s3; s.gl += (tl - l0) * sm; s.gr += (tr - r0) * sm; s.s1 += (p.f1 - p0) * sm; s.s2 += (p.f2 - q0) * sm; s.s3 += (p.f3 - r3) * sm;
        const double dl = (s.gl - l0) / n, dr = (s.gr - r0) / n, d1 = (s.s1 - p0) / n, d2 = (s.s2 - q0) / n, d3 = (s.s3 - r3) / n;
        const int pr = p.out > 0 && p.out < pairs && out[p.out * 2] != nullptr && out[p.out * 2 + 1] != nullptr ? p.out : 0;
        float *oL = pr ? out[pr * 2] + o : mL, *oR = pr ? out[pr * 2 + 1] + o : mR; const bool send = p0 > 1e-5 || s.s1 > 1e-5 || q0 > 1e-5 || s.s2 > 1e-5 || r3 > 1e-5 || s.s3 > 1e-5;
        double pk = 0;
        for (int i = 0; i < n; ++i)
        {
            const double x = bL[i] * (l0 + dl * i), y = bR[i] * (r0 + dr * i); oL[i] = (float) (oL[i] + x); oR[i] = (float) (oR[i] + y); const double m = std::max (std::abs (x), std::abs (y)); if (m > pk) pk = m;
            if (send)
            {
                const double u = p0 + d1 * i, w = q0 + d2 * i, z = r3 + d3 * i;
                sL[0][i] = (float) (sL[0][i] + x * u); sR[0][i] = (float) (sR[0][i] + y * u); sL[1][i] = (float) (sL[1][i] + x * w); sR[1][i] = (float) (sR[1][i] + y * w); sL[2][i] = (float) (sL[2][i] + x * z); sR[2][i] = (float) (sR[2][i] + y * z);
            }
        }
        s.pk = std::max (pk, s.pk * dec); if (! live) { if (pk < 1e-5) s.quiet += n; else s.quiet = 0; }
    }
    sweep();
    // each song's effects and master level, then a safety limiter that does nothing below 0 dB
    float *mL = bL, *mR = bR; std::memset (mL, 0, bytes); std::memset (mR, 0, bytes);
    for (auto& e : sets)
    {
        for (int i = 0; i < FXN; ++i) e->fx[i].run (e->sL[i], e->sR[i], e->mL, e->mR, n);
        const double g0 = e->mg; e->mg += (e->mt - g0) * sm; const double dg = (e->mg - g0) / n; for (int i = 0; i < n; ++i) { const double g = g0 + dg * i; mL[i] = (float) (mL[i] + e->mL[i] * g); mR[i] = (float) (mR[i] + e->mR[i] * g); }
    }
    if (sets.size() > 1)
    {
        size_t k = 0;
        for (size_t i = 0; i < sets.size(); ++i)
        {
            auto* e = sets[i].get(); bool stays = e == cur || e->use; if (! stays) for (const auto& f : e->fx) stays = stays || ! f.isIdle();
            if (e != cur && e->end && e->mg < 1e-5) { for (size_t j = st.size(); j-- > 0;) if (st[j]->set.get() == e) lose (j); if (! lateList.empty()) sweepSamples(); stays = false; }
            if (stays) { if (k != i) sets[k] = std::move (sets[i]); ++k; } else sets[i].reset();
        }
        sets.resize (k);
    }
    if (hu > 0)
    {
        const double N = .03 * sr; for (int i = 0; i < n; ++i) { const double g = std::max (0.0, (hu - i) / N); mL[i] = (float) (mL[i] * g); mR[i] = (float) (mR[i] * g); }
        hu = std::max (0, hu - n); if (hu == 0) empty();
    }
    const double up = 1 - std::exp (-1 / (.12 * sr)); double pk = 0, lm = lim; float *A = out[0] + o, *B = out[1] + o;
    for (int i = 0; i < n; ++i)
    {
        const double x = mL[i], y = mR[i], m = std::max (std::abs (x), std::abs (y)); if (m > pk) pk = m;
        const double w = m > .985 ? .985 / m : 1; lm = w < lm ? w : lm + (w - lm) * up; A[i] = (float) (x * lm); B[i] = (float) (y * lm);
    }
    lim = lm; mpk = std::max (pk, mpk * dec);
}
// after PANIC: nothing rings anywhere
void Engine::empty()
{
    for (size_t j = st.size(); j-- > 0;) if (st[j]->left) lose (j);
    for (auto& s : st) { s->eq.clear(); s->ro.clear(); s->shOn = false; std::memset (s->lp, 0, sizeof s->lp); std::memset (s->hp, 0, sizeof s->hp); s->rings = 0; }
    removeVoices ([] (const Voice& w) { return w.fd != 0; }); for (int i = 0; i < nv; ++i) v[i]->gw = nullptr;
    for (auto& e : sets) if (e.get() == cur && e != sets[0]) std::swap (e, sets[0]);
    sets.resize (1); for (auto& f : cur->fx) f.reset();
    sweepSamples();
}

// SHIMMER: before each block, which notes go into which one. A new chord gets one of its own, also while the old one is still held. When a chord is let
// go, its shimmer goes into the tail. When at least half of it is let go and newer notes are held, that is a change of chord as well: what is still held
// goes over to the new one
int Engine::glowKey (const Voice& w) { return (w.pad ? 256 : 0) + (w.note < 0 ? 255 : std::min (w.note, 254)); }
void Engine::plan (Strip& s)
{
    using namespace shimmer; auto& h = *s.shMem; if (! s.p.sh.on) return;
    if (h.left == 0) { h.clear(); h.left = 1; }
    h.planned = true;
    Voice* mine[POOL]; int n = 0; for (int i = 0; i < nv; ++i) if (v[i]->st == &s) mine[n++] = v[i];
    const auto up = [] (const Voice& w) { return w.rel || w.fd != 0 || w.pi < 0 || w.dead || w.after; };
    // nothing to do as long as no note came, was let go or ended
    const auto sig = [&] { double x = s.dnN * 1e6 + (h.tail != nullptr ? 5e5 : 0) + h.nh * 1e5; for (int i = 0; i < n; ++i) x += mine[i]->gw == nullptr || ! mine[i]->gw->on ? .5 : up (*mine[i]) ? 257 : 1; return x; };
    if (! h.wait && h.hasSig && sig() == h.sig) return;
    h.wait = false; const double t = time, dt = .08 * sr; // keys pressed within this time are one chord
    for (int i = 0; i < n; ++i)
    {
        auto& w = *mine[i]; if (w.gw != nullptr && w.gw->on) continue;
        Glow* g = h.nh ? h.held[h.nh - 1] : nullptr;
        if (up (w)) { if (h.tail != nullptr) g = h.tail; } else if (g == nullptr || (t - g->t > dt && h.nh < 2)) g = h.fresh (t);
        if (g == nullptr) g = h.fresh (t);
        g->on = true; w.gw = g; g->all.set (glowKey (w), w.bt);
    }
    // what is held now: notes that sound and were not let go, and keys that are down although their sample has ended
    struct Now { Glow* g; Notes m; } now[3]; int k = 0; const auto of = [&] (const Glow* g) -> Notes* { for (int i = 0; i < k; ++i) if (now[i].g == g) return &now[i].m; return nullptr; };
    for (int i = 0; i < h.nh; ++i) { now[k].g = h.held[i]; ++k; }
    for (int i = 0; i < n; ++i) if (! up (*mine[i])) if (auto* m = of (mine[i]->gw)) m->set (glowKey (*mine[i]), mine[i]->bt);
    for (int i = 0; i < k; ++i) { auto& gone = now[i].g->gone; if (gone.n) for (int q = 0; q < 128; ++q) if (gone.has (q)) { if (s.dn[q].has && s.dn[q].t == gone.at[q]) now[i].m.set (q, gone.at[q]); else gone.remove (q); } }
    Glow* list[2] { h.held[0], h.held[1] }; const int ln = h.nh;
    for (int i = 0; i < ln; ++i)
    {
        auto* g = list[i]; const auto& m = *of (g); if (g->all.n == 0) continue;
        if (h.tail != nullptr && (h.tail->P.busy() || g->P.busy())) { h.wait = true; continue; } // two are only put together when neither is at work on a picture
        if (m.n > 0)
        {
            double last = -1; for (int q = 0; q < kKeys; ++q) if (g->all.has (q) && ! m.has (q) && g->all.at[q] > last) last = g->all.at[q];
            if (last < 0 || (g->all.n - m.n) * 2 < g->all.n) continue;
            bool newer = false; for (int j = 0; j < k && ! newer; ++j) for (int q = 0; q < kKeys; ++q) if (now[j].m.has (q) && now[j].m.at[q] > last + dt) { newer = true; break; }
            if (! newer) continue;
            Glow* o = nullptr; for (int j = 0; j < h.nh; ++j) if (h.held[j] != g) o = h.held[j];
            if (o == nullptr) { o = h.fresh (t); o->on = true; now[k++].g = o; }
            auto& om = *of (o); for (int j = 0; j < n; ++j) if (auto& w = *mine[j]; w.gw == g && ! up (w)) { w.gw = o; o->all.set (glowKey (w), w.bt); om.set (glowKey (w), w.bt); }
            if (g->gone.n) for (int q = 0; q < 128; ++q) if (g->gone.has (q) && m.has (q)) { const double b = g->gone.at[q]; o->gone.set (q, b); o->all.set (q, b); om.set (q, b); }
        }
        if (h.drop (g)) for (int j = 0; j < n; ++j) if (mine[j]->gw == g) mine[j]->gw = h.tail;
    }
    const bool many = h.count() > 1;
    if (many && ! h.many) for (int i = 0; i < h.count(); ++i) if (auto* g = h.get (i); g == h.sole) { std::memcpy (g->lp, s.lp, sizeof g->lp); std::memcpy (g->hp, s.hp, sizeof g->hp); for (int j = 0; j < 4; ++j) std::memcpy (g->eq[j], s.eq.state (j), sizeof g->eq[j]); }
    // the tail stays as long as notes that were let go still sound
    h.busy = false; if (h.tail != nullptr) for (int i = 0; i < n; ++i) h.busy = h.busy || mine[i]->gw == h.tail;
    h.many = many; h.sole = many ? nullptr : h.get (0); h.sig = sig(); h.hasSig = true;
}

void Engine::jump (Strip& s)
{
    const auto& p = s.p; const double g = p.on ? p.g : 0, a = (p.pan + 1) * kPi / 4; s.gl = g * std::min (1.0, kSqrt2 * std::cos (a)); s.gr = g * std::min (1.0, kSqrt2 * std::sin (a));
    s.s1 = p.f1; s.s2 = p.f2; s.s3 = p.f3; s.hasCut = s.hasLow = false; s.fresh = false;
}
} // namespace gab
