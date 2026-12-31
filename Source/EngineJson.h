#pragma once
// Turns the page's messages (the JSON that engine.js understands) into the engine's own structures. Message thread only.

#include "Engine.h"
#include <functional>
#include <juce_core/juce_core.h>

namespace gab::json
{
using juce::var;
inline bool there (const var& v) { return ! v.isVoid() && ! v.isUndefined(); }
inline double num (const var& v, double d = 0) { if (! there (v)) return d; const double x = v; return std::isfinite (x) ? x : d; }
inline double num (const var& o, const char* k, double d = 0) { return num (o[k], d); }
inline bool flag (const var& o, const char* k, bool d = false) { const auto v = o[k]; return there (v) ? (bool) v : d; }
inline int whole (const var& o, const char* k, int d = 0) { return (int) std::lround (juce::jlimit (-1.0e9, 1.0e9, num (o[k], d))); }
inline int size (const var& v) { return v.isArray() ? v.size() : 0; }
using Ids = std::function<int (const juce::String&)>; // sample name to its number in the engine

inline EqBand band (const var& v) { return { juce::jlimit (10.0, 24000.0, num (v, "f", 1000)), juce::jlimit (-40.0, 40.0, num (v, "g")), juce::jlimit (.05, 40.0, num (v, "q", .7)), flag (v, "b"), flag (v, "off") }; }

inline StripP strip (const var& p)
{
    StripP o; o.inst = p["lay"].toString() == "inst"; o.on = flag (p, "on", true); o.poly = flag (p, "poly", true); o.rr = flag (p, "rr"); o.buzz = flag (p, "buzz"); o.range = p["mode"].toString() == "range"; o.eqOn = flag (p, "eqOn");
    o.ch = juce::jlimit (0, 16, whole (p, "ch")); o.tr = juce::jlimit (-48, 48, whole (p, "tr")); o.rs = whole (p, "rs"); o.out = juce::jlimit (0, MAXPAIRS - 1, whole (p, "out")); o.choke = p["choke"].toString().getIntValue();
    o.rrn = juce::jlimit (2, 4, whole (p, "rrn", 4)); o.from = whole (p, "from", 21); o.to = whole (p, "to", 108); o.bpm = num (p, "bpm");
    o.g = juce::jlimit (0.0, 4.0, num (p, "g", 1)); o.pan = juce::jlimit (-1.0, 1.0, num (p, "pan")); o.f1 = juce::jlimit (0.0, 2.0, num (p, "f1")); o.f2 = juce::jlimit (0.0, 2.0, num (p, "f2")); o.f3 = juce::jlimit (0.0, 2.0, num (p, "f3"));
    o.tune = num (p, "tune"); o.atk = juce::jlimit (0.0, 1.0, num (p, "atk", .5)); o.att = std::max (0.0, num (p, "att")); o.rel = std::max (0.0, num (p, "rel", .16)); o.cut = juce::jlimit (10.0, 20000.0, num (p, "cut", 20000)); o.low = juce::jlimit (0.0, 20000.0, num (p, "low")); o.ring = num (p, "ring");
    for (int i = 0; i < 4 && i < size (p["eq"]); ++i) o.eq[i] = band (p["eq"][i]);
    if (const auto c = p["comp"]; c.isObject()) { o.hasComp = true; o.comp = { flag (c, "on"), num (c, "thr", -18), num (c, "att", .01), num (c, "rel", .15), num (c, "mix", 1) }; }
    if (const auto h = p["hc"]; h.isObject()) { o.hasHc = true; o.hc = { flag (h, "on"), juce::jlimit (20.0, 40000.0, num (h, "f", 4500)), juce::jlimit (1.0, 18.0, num (h, "slope", 6)) }; }
    o.fix = juce::jlimit (0, 127, whole (p, "fix"));
    if (const auto r = p["rot"]; r.isObject())
        o.rot = { true, flag (r, "on"), flag (r, "fast"), r["mode"].toString() == "A", juce::jlimit (0.0, 1.5, num (r, "drive")), juce::jlimit (1e-6, 20.0, num (r, "slow", .7)), juce::jlimit (1e-6, 20.0, num (r, "quick", 6.2)), juce::jlimit (.01, 30.0, num (r, "ramp", 1.5)), juce::jlimit (0.0, 1.0, num (r, "width", .8)), juce::jlimit (0.0, 1.0, num (r, "mix", 1)) };
    if (const auto h = p["hold"]; h.isObject()) o.hold = { flag (h, "on"), flag (h, "auto"), num (h, "a", .3), num (h, "b", .8), juce::jlimit (0.0, 1.0, num (h, "x", .6)), juce::jlimit (0.0, 1.0, num (h, "m", 1)), juce::jlimit (0.0, 20.0, num (h, "f")) };
    if (const auto d = p["pad"]; d.isObject()) o.pad = { true, flag (d, "no5"), juce::jlimit (0.0, 120.0, num (d, "fade", 1.5)), num (d, "fin", NONE), num (d, "lv", NONE) };
    if (const auto q = p["sh"]; q.isObject()) o.sh = { true, juce::jlimit (0.0, 1.0, num (q, "v", .5)), juce::jlimit (.05, 60.0, num (q, "t", 4)), juce::jlimit (0.0, 1.0, num (q, "tone", .5)), juce::jlimit (0.0, 1.0, num (q, "mo")), there (q["fi"]) ? juce::jlimit (0.0, 1.0, num (q, "fi")) : -1, std::max (0.0, num (q, "fo")) };
    return o;
}

inline FxParams effect (const var& p)
{
    FxParams o; const auto t = p["type"].toString();
    o.type = t == "hall" ? FxType::hall : t == "plate" ? FxType::plate : t == "delay" ? FxType::delay : t == "sdelay" ? FxType::sdelay : t == "mod" ? FxType::mod : FxType::room;
    o.level = juce::jlimit (0.0, 4.0, num (p, "level", 1)); o.low = juce::jlimit (0.0, 20000.0, num (p, "low")); o.tone = juce::jlimit (0.0, 1.5, num (p, "tone", .5));
    o.size = juce::jlimit (0.0, 1.0, num (p, "size", .5)); o.decay = juce::jlimit (.05, 30.0, num (p, "decay", 1)); o.thin = num (p, "thin", 1); o.pre = juce::jlimit (0.0, .35, num (p, "pre"));
    o.time = juce::jlimit (.001, 3.9, num (p, "time", .25)); o.right = juce::jlimit (0.0, 3.9, num (p, "right")); o.fb = juce::jlimit (0.0, 1.0, num (p, "fb", .35)); o.spread = juce::jlimit (0.0, 1.0, num (p, "spread"));
    o.beats = std::max (0.0, num (p, "beats")); o.beatsRight = std::max (0.0, num (p, "beatsRight"));
    o.mode = juce::jlimit (0, 2, whole (p, "mode")); o.rate = juce::jlimit (.01, 20.0, num (p, "rate", 1)); o.depth = juce::jlimit (0.0, 1.0, num (p, "depth", .5));
    return o;
}

//------------------------------------------------------------------------------------------------------ SFZ tables
struct Smooth { int n = 0; }; // hands out places for controllers that glide
inline std::vector<Item> items (const var& l, Smooth& s)
{
    std::vector<Item> o; for (int i = 0; i < size (l); ++i) { const auto q = l[i]; Item x { (int) num (q[0]), num (q[1]), (int) num (q[2]), num (q[3]), num (q[4]), -1 }; if (x.sm != 0 && s.n < MAXSMOOTH) x.si = s.n++; o.push_back (x); }
    return o;
}
inline Val val (const var& v, Smooth& s) { return v.isArray() ? Val { num (v[0]), num (v[1]), items (v[2], s) } : Val(); }
inline int target (const juce::String& k)
{
    static const char* const n[] { "p", "v", "a", "pan", "wid", "pos", "c1", "c2", "r1", "r2" };
    for (int i = 0; i < 10; ++i) if (k == n[i]) return i;
    if (k.length() == 3 && k[0] == 'e') { const int b = k[1] - '1', w = juce::String ("gfw").indexOfChar (k[2]); if (b >= 0 && b < 9 && w >= 0) return tEq + 3 * b + w; }
    return -1;
}
inline std::vector<To> targets (const var& o, Smooth& s)
{
    std::vector<To> l; if (auto* d = o.getDynamicObject()) for (const auto& p : d->getProperties()) if (const int k = target (p.name.toString()); k >= 0) l.push_back ({ k, val (p.value, s) });
    return l;
}
inline Rng rng (const var& v) { return v.isArray() ? Rng { true, num (v[0]), num (v[1]) } : Rng(); }
inline std::vector<CRange> ranges (const var& l) { std::vector<CRange> o; for (int i = 0; i < size (l); ++i) o.push_back ({ (int) num (l[i][0]), num (l[i][1]), num (l[i][2]) }); return o; }
inline Xf fade (const var& v) { return v.isArray() ? Xf { true, num (v[2]) != 0, rng (v[0]), rng (v[1]) } : Xf(); }
inline AdsrV env (const var& e, Smooth& s) { return { val (e["de"], s), val (e["st"], s), val (e["at"], s), val (e["ho"], s), val (e["dc"], s), val (e["su"], s), val (e["re"], s) }; }

inline Mod mod (const var& m)
{
    Mod o; Smooth s; const auto t = m["tr"].toString();
    o.tr = t == "release" ? Trig::release : t == "release_key" ? Trig::releaseKey : t == "first" ? Trig::first : t == "legato" ? Trig::legato : t == "cc" ? Trig::cc : Trig::attack;
    o.ifs = ranges (m["if"]); o.oc = ranges (m["oc"]); o.ch = rng (m["ch"]); o.bd = rng (m["bd"]); o.bpm = rng (m["bpm"]);
    if (const auto w = m["sw"]; w.isObject()) { o.hasSw = true; o.swl = rng (w["l"]); o.swd = whole (w, "d", -1); o.swdn = whole (w, "dn", -1); o.swup = whole (w, "up", -1); o.swpv = whole (w, "pv", -1); }
    o.vp = flag (m, "vp"); o.ns = flag (m, "ns"); o.mute = flag (m, "mute"); o.rev = flag (m, "rev"); o.dyn = flag (m, "dyn"); o.f = flag (m, "f"); o.np = whole (m, "np"); o.po = whole (m, "po"); o.ct = whole (m, "ct");
    o.ox = num (m, "ox"); o.end = num (m, "end", NONE); o.dr = num (m, "dr"); o.ak = num (m, "ak"); o.akc = num (m, "akc", 60); o.ar = num (m, "ar"); o.pk = num (m, "pk"); o.pkc = num (m, "pkc", 60); o.pvt = num (m, "pvt"); o.pnr = num (m, "pnr");
    o.wd = num (m, "wd", 1); o.ps = num (m, "ps"); o.pv = num (m, "pv"); o.pr = num (m, "pr"); o.rd = num (m, "rd");
    o.of = val (m["of"], s); o.dl = val (m["dl"], s); o.vtc = val (m["vtc"], s);
    for (int i = 0; i < size (m["vc"]); ++i) o.vc.push_back ({ num (m["vc"][i][0]), num (m["vc"][i][1]) });
    o.xk = fade (m["xk"]); o.xv = fade (m["xv"]);
    for (int i = 0; i < size (m["xc"]); ++i) { const auto q = m["xc"][i]; o.xc.push_back ({ (int) num (q[0]), num (q[1]), num (q[2]), num (q[3]) != 0, num (q[4]) != 0 }); }
    if (m["env"].isObject()) { o.hasEnv = true; o.env = env (m["env"], s); }
    for (int i = 0; i < size (m["c"]); ++i) if (const int k = target (m["c"][i][0].toString()); k >= 0) o.c.push_back ({ k, items (m["c"][i][1], s) });
    for (int i = 0; i < size (m["l"]) && i < MAXLFO; ++i) { const auto l = m["l"][i]; o.l.push_back ({ val (l["f"], s), val (l["a"], s), val (l["d"], s), whole (l, "w"), num (l, "ph"), num (l, "n"), num (l, "sc", 1), num (l, "o"), targets (l["to"], s) }); }
    for (int i = 0; i < size (m["e"]) && i < MAXEG; ++i)
    {
        const auto e = m["e"][i]; Eg g; g.points = e["p"].isArray(); g.main = flag (e, "main"); g.s = whole (e, "s", -1); g.to = targets (e["to"], s);
        if (g.points) for (int j = 0; j < size (e["p"]); ++j) { const auto q = e["p"][j]; g.p.push_back ({ val (q[0], s), val (q[1], s), num (q[2]) }); } else g.a = env (e, s);
        o.e.push_back (std::move (g));
    }
    return o;
}

inline std::shared_ptr<const SfzX> sfz (const var& x)
{
    if (! x.isObject()) return nullptr;
    auto o = std::make_shared<SfzX>(); for (int i = 0; i < size (x["md"]); ++i) o->md.push_back (mod (x["md"][i]));
    if (auto* d = x["cc"].getDynamicObject()) for (const auto& p : d->getProperties()) if (const int n = p.name.toString().getIntValue(); n >= 0 && n < 128) o->cc[(size_t) n] = num (p.value);
    if (auto* d = x["cv"].getDynamicObject()) for (const auto& p : d->getProperties()) { Curve c { p.name.toString().getIntValue(), {} }; for (int i = 0; i < size (p.value); ++i) c.p.push_back ({ num (p.value[i][0]), num (p.value[i][1]) }); if (! c.p.empty()) o->cv.push_back (std::move (c)); }
    for (int i = 0; i < size (x["sw"]); ++i) o->sw.push_back ({ (int) num (x["sw"][i][0]), (int) num (x["sw"][i][1]) });
    for (int i = 0; i < size (x["on"]); ++i) o->on.push_back ((int) num (x["on"][i]));
    o->rel = flag (x, "rel"); return o;
}

//------------------------------------------------------------------------------------------------------ samples of a strip
inline Zone zone (const var& z, const Ids& id)
{
    Zone o; if (! z.isObject() || z["id"].toString().isEmpty()) return o;
    o.has = true; o.smp = id (z["id"].toString()); o.a = num (z, "a", 1); o.b = num (z, "b", 127); o.lo = num (z, "lo", 21); o.hi = num (z, "hi", 108); o.rt = num (z, "rt", 60); o.lv = num (z, "lv"); o.tn = num (z, "tn");
    o.vt = num (z, "vt", NONE); o.kt = num (z, "kt", 1); o.r0 = num (z, "r0", NONE); o.r1 = num (z, "r1", 1); o.sn = whole (z, "sn"); o.sp = whole (z, "sp"); o.q = flag (z, "q"); o.mi = whole (z, "mi", -1); o.xc = whole (z, "xc");
    o.g = num (z, "g"); o.ob = num (z, "ob"); const auto om = z["om"].toString(); o.om = om == "normal" ? 1 : om == "time" ? 2 : 0; o.ot = num (z, "ot", .006); o.xa = num (z, "xa"); o.xr = num (z, "xr"); o.of = num (z, "of"); o.ls = num (z, "ls", NONE); o.le = num (z, "le", NONE); o.pn = num (z, "pn", NONE);
    o.ds = num (z, "ds"); o.dh = num (z, "dh"); o.dd = num (z, "dd"); o.hk = num (z, "hk"); o.dk = num (z, "dk"); o.fc = num (z, "fc"); o.fq = num (z, "fq");
    if (const auto b = z["bw"]; b.isArray()) { o.hasBw = true; for (int i = 0; i < 3; ++i) o.bw[i] = num (b[i]); }
    const auto lm = z["lm"].toString(); o.lm = lm.isEmpty() ? Loop::unset : lm == "one_shot" ? Loop::oneShot : lm == "loop_sustain" ? Loop::sustain : lm.startsWith ("loop") ? Loop::cont : Loop::none;
    for (int i = 0; i < size (z["fi"]); ++i)
    {
        const auto f = z["fi"][i]; const auto t = f["t"].toString(); static const char* const kinds[] { "lpf", "hpf", "bpf", "brf", "lsh", "hsh", "peq" }; ZFilter q;
        for (int k = 0; k < 7; ++k) if (t.startsWith (kinds[k])) q.kind = k + 1;
        q.poles = q.kind < 5 ? t.substring (4, 5).getIntValue() : 2; q.i = whole (f, "i"); q.c = num (f, "c"); q.r = num (f, "r"); q.v = num (f, "v"); q.k = num (f, "k"); q.x = num (f, "x"); q.kc = num (f, "kc", 60); q.g = num (f, "g"); o.fi.push_back (q);
    }
    for (int i = 0; i < size (z["pe"]); ++i) { const auto b = z["pe"][i]; const auto t = b["t"].toString(); o.pe.push_back ({ juce::jlimit (1, 9, whole (b, "i", 1)), t == "lshelf" ? 1 : t == "hshelf" ? 2 : 0, num (b, "f", 1000), num (b, "g"), num (b, "w", 1), num (b, "vg"), num (b, "vf") }); }
    return o;
}

inline std::shared_ptr<const ZoneSet> zones (const var& z, const Ids& id)
{
    if (! z.isObject()) return nullptr;
    auto o = std::make_shared<ZoneSet>();
    for (int i = 0; i < size (z["all"]); ++i) o->all.push_back (zone (z["all"][i], id));
    for (int i = 0; i < size (z["keys"]); ++i) if (const int k = (int) num (z["keys"][i]); k >= 0 && k < 128) o->keys.set ((size_t) k);
    for (int i = 0; i < size (z["off"]); ++i) if (const int k = (int) num (z["off"][i]); k >= 0 && k < 128) o->offk.set ((size_t) k);
    for (int i = 0; i < size (z["layers"]); ++i)
    {
        const auto l = z["layers"][i]; Layer y; y.a = whole (l, "a", 1); y.b = whole (l, "b", 127);
        for (int j = 0; j < size (l["s"]); ++j) y.s.push_back ({ id (l["s"][j]["id"].toString()), num (l["s"][j], "lv"), num (l["s"][j], "tn") });
        if (const auto p = l["pr"]; p.isObject()) { y.pr.lag = num (p, "lag"); y.pr.inv = num (p, "inv", 1); y.pr.has = there (p["ab"]); y.pr.aa = num (p, "aa"); y.pr.bb = num (p, "bb"); y.pr.ab = num (p, "ab"); }
        o->layers.push_back (std::move (y));
    }
    for (const auto& x : o->all) if (x.has) o->used.push_back (x.smp);
    std::sort (o->used.begin(), o->used.end()); o->used.erase (std::unique (o->used.begin(), o->used.end()), o->used.end());
    o->seq.assign (o->all.size(), -1); o->was.assign (o->all.size(), 0); return o;
}
} // namespace gab::json
