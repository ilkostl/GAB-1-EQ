// Plays what record.js wrote down through the C++ engine and compares it with what the web app's engine played.
#include "../Source/EngineJson.h"
#include <cstdio>
#include <deque>
#include <fstream>
#include <map>

using namespace gab; using juce::var;
static std::deque<double> rnd; static long missing = 0;
static double nextRand() { if (rnd.empty()) { ++missing; return .5; } const double x = rnd.front(); rnd.pop_front(); return x; }

struct Player
{
    explicit Player (double rate) : sr (rate), e (rate) { e.testRand = nextRand; }
    double sr; Engine e; std::map<juce::String, int> smp, st; std::vector<std::shared_ptr<const void>> keep; std::vector<std::shared_ptr<Sample>> samples; double worst = 0, peak = 0, heard = 0; int out = 0; long at = -1, pos = 0, left = 0, voices = 0;
    int sid (const juce::String& k) { auto i = smp.find (k); return i != smp.end() ? i->second : (smp[k] = (int) smp.size()); }
    int tid (const juce::String& k) { if (k.isEmpty()) return -1; auto i = st.find (k); return i != st.end() ? i->second : (st[k] = (int) st.size()); }
    void msg (const var& m, const std::vector<float>& data)
    {
        const auto t = m["t"].toString(); const int ch = json::whole (m, "ch");
        if (t == "smp")
        {
            auto s = std::make_shared<Sample>(); const auto get = [&] (const var& r) { std::vector<float> o; if (r.isArray()) { const auto a = data.begin() + (std::ptrdiff_t) (juce::int64) r[0]; o.assign (a, a + (int) r[1]); } return o; };
            s->l = get (m["l"]); s->r = get (m["r"]); s->n = json::whole (m, "n"); s->on = json::num (m, "on"); s->f0 = json::num (m, "f0", 180); s->pk = json::num (m, "pk", 1); s->rt = json::num (m, "rt", 1); s->ls = json::num (m, "ls"); s->le = json::num (m, "le");
            if (const auto g = m["rg"]; g.isObject()) s->rg = { json::num (g, "t"), json::num (g, "tw"), json::num (g, "lo"), json::num (g, "hi"), { json::num (g["o"][0]), json::num (g["o"][1]), json::num (g["o"][2]) }, json::num (g, "noise") };
            if (m["al"].isArray()) { s->al[0] = m["al"][0]; s->al[1] = m["al"][1]; }
            bandEnv (*s, sr); s->slot = sid (m["id"].toString()); keep.push_back (s); samples.push_back (s); e.sample (s->slot, s);
        }
        else if (t == "al") { for (auto& k : samples) if (k->slot == sid (m["id"].toString())) { k->al[0] = m["al"][0]; k->al[1] = m["al"][1]; } }
        else if (t == "free") e.freeSample (sid (m["id"].toString()));
        else if (t == "strip")
        {
            auto z = m["z"]; const auto zs = json::zones (z, [this] (const juce::String& k) { return sid (k); }); auto fresh = std::make_shared<Strip> (tid (m["id"].toString()), sr); keep.push_back (fresh); keep.push_back (zs);
            StripP p; const bool has = m["p"].isObject(); if (has) p = json::strip (m["p"]);
            // the page scales offsets to the engine's rate itself; the plugin leaves that to the engine
            std::shared_ptr<Shimmer> sh; if (p.sh.on) { sh = std::make_shared<Shimmer> (sr); keep.push_back (sh); }
            const bool x = json::there (m["x"]) || m.getDynamicObject()->hasProperty ("x"); auto xs = json::sfz (m["x"]); keep.push_back (xs); e.strip (tid (m["id"].toString()), fresh, has ? &p : nullptr, zs, x, xs, sh);
        }
        else if (t == "drop") e.drop (tid (m["id"].toString()));
        else if (t == "fx") for (int i = 0; i < json::size (m["fx"]); ++i) { auto p = json::effect (m["fx"][i]); if (p.type == FxType::mod && ! json::there (m["fx"][i]["mode"])) p.mode = 0; e.effect (i, p); }
        else if (t == "master") e.master (json::num (m, "g"));
        else if (t == "on") e.on (m["lay"].toString() == "inst", json::whole (m, "n"), json::whole (m, "v"), tid (m["only"].toString()), ch);
        else if (t == "off") e.off (m["lay"].toString() == "inst", json::whole (m, "n"), tid (m["only"].toString()), ch);
        else if (t == "hit") e.hit (tid (m["id"].toString()), json::whole (m, "v"));
        else if (t == "slot") e.slot (tid (m["id"].toString()), json::whole (m, "i"), json::whole (m, "v"));
        else if (t == "slotoff") e.slotOff();
        else if (t == "sus") e.sustain (json::flag (m, "on"), ch);
        else if (t == "cc") e.controller (json::whole (m, "n"), json::whole (m, "v"), ch);
        else if (t == "wheel") e.wheel (tid (m["id"].toString()), json::num (m, "x", NONE), json::num (m, "mod", NONE));
        else if (t == "aft") e.aftertouch (json::whole (m, "n", -1), json::whole (m, "v"), ch);
        else if (t == "bend") e.bender (json::num (m, "x"), ch);
        else if (t == "panic") e.panic (ch, json::flag (m, "all"));
        else if (t == "swap") { auto s = std::make_shared<EffectSet> (sr, json::num (m, "g", 1)); keep.push_back (s); e.swap (s); }
        else if (t == "padgo") e.padGo (json::num (m, "T", 1));
        else if (t == "pad") e.padHold (tid (m["id"].toString()), json::whole (m, "root", -1), json::whole (m, "oct"), json::num (m, "T", NONE));
    }
};

// the built-in sounds, what is worked out about a sample, and how two samples are lined up
static std::map<juce::String, std::shared_ptr<Sample>> studied;
static bool analysis (const var& v, const std::vector<float>& data)
{
    const double sr = v["sr"]; const auto x = v["x"]; const auto near_ = [&] (const char* what, double a, double b) { const bool ok = std::abs (a - b) <= 1e-7 * std::max (1.0, std::abs (b)); if (! ok) printf ("  %s: %.10g, the web app has %.10g\n", what, a, b); return ok; };
    if (v["pair"].isArray()) { const auto p = pairOf (*studied[v["pair"][0].toString()], *studied[v["pair"][1].toString()], sr); return near_ ("lag", p.lag, x["lag"]) & near_ ("inv", p.inv, x["inv"]) & near_ ("aa", p.aa, x["aa"]) & near_ ("bb", p.bb, x["bb"]) & near_ ("ab", p.ab, x["ab"]); }
    auto s = std::make_shared<Sample>(); const auto get = [&] (const var& r) { std::vector<float> o; if (r.isArray()) { const auto a = data.begin() + (std::ptrdiff_t) (juce::int64) r[0]; o.assign (a, a + (int) r[1]); } return o; };
    bool ok = true; const auto name = json::there (v["b"]) ? v["b"].toString() : v["s"].toString(); s->l = get (v["l"]); s->r = get (v["r"]);
    if (json::there (v["b"])) { const auto mine = builtIn (name.toStdString(), sr); double d = mine.size() == s->l.size() ? 0 : 9; for (size_t i = 0; d < 9 && i < mine.size(); ++i) d = std::max (d, std::abs ((double) mine[i] - s->l[i])); ok = near_ (("sound of " + name).toRawUTF8(), d, 0); }
    study (*s, sr); studied[name] = s; const auto g = x["rg"];
    if (x["al"].isArray()) ok = ok & near_ ("loop start", s->al[0], x["al"][0]) & near_ ("loop end", s->al[1], x["al"][1]);
    return ok & near_ ("on", s->on, x["on"]) & near_ ("f0", s->f0, x["f0"]) & near_ ("pk", s->pk, x["pk"]) & near_ ("t", s->rg.t, g["t"]) & near_ ("tw", s->rg.tw, g["tw"]) & near_ ("lo", s->rg.lo, g["lo"]) & near_ ("hi", s->rg.hi, g["hi"]) & near_ ("noise", s->rg.noise, g["noise"])
         & near_ ("o1", s->rg.o[0], g["o"][0]) & near_ ("o2", s->rg.o[1], g["o"][1]) & near_ ("o3", s->rg.o[2], g["o"][2]);
}

int main (int c, char** a)
{
    int bad = 0, sounding = 0, engines = 0; double all = 0; long total = 0;
    for (int k = 1; k < c; ++k)
    {
        const std::string d (a[k]); const auto slurp = [] (const std::string& f, auto x) { std::vector<decltype (x)> v; std::ifstream i (f, std::ios::binary | std::ios::ate); v.resize ((size_t) i.tellg() / sizeof x); i.seekg (0); i.read ((char*) v.data(), (std::streamsize) (v.size() * sizeof x)); return v; };
        const auto data = slurp (d + "/samples.f32", 0.0f); const auto rs = slurp (d + "/rand.f64", 0.0); size_t rAt = 0; std::ifstream ev (d + "/events.jsonl"), au (d + "/audio.f32", std::ios::binary); std::string line;
        std::map<int, std::unique_ptr<Player>> e; std::vector<var> held; std::map<int, var> last;
        // the random numbers of a line come before it in the file
        while (std::getline (ev, line))
        {
            const auto v = juce::JSON::parse (juce::String::fromUTF8 (line.c_str())); const int id = v["e"];
            if (! json::there (v["e"])) { if (! analysis (v, data)) ++bad; continue; }
            if (json::there (v["new"])) { e[id] = std::make_unique<Player> ((double) v["new"]); continue; }
            auto& p = *e[id];
            if (json::there (v["r"])) { rnd.clear(); for (int i = 0; i < (int) v["r"]; ++i) rnd.push_back (rs[rAt++]); continue; }
            const long m0 = missing;
            if (json::there (v["p"]))
            {
                const int n = v["p"], ch = v["c"]; std::vector<std::vector<float>> want ((size_t) ch, std::vector<float> ((size_t) n)), got = want; std::vector<float*> o; for (auto& x : got) o.push_back (x.data());
                p.e.process (o.data(), ch / 2, n);
                for (int i = 0; i < ch; ++i) { au.read ((char*) want[(size_t) i].data(), n * 4); for (int j = 0; j < n; ++j) { const double x = std::abs ((double) want[(size_t) i][(size_t) j] - got[(size_t) i][(size_t) j]); p.peak = std::max (p.peak, std::abs ((double) want[(size_t) i][(size_t) j])); p.heard = std::max (p.heard, std::abs ((double) got[(size_t) i][(size_t) j])); if (! (x <= p.worst)) { p.worst = x; } if (p.at < 0 && x > 1e-5) { p.at = p.pos + j; p.out = i; } } }
                p.pos += n; total += n; if (p.e.voices() != (int) v["h"] && p.voices++ == 0 && getenv ("WHY")) printf ("  voices %d, the web app has %d, at sample %ld\n", p.e.voices(), (int) v["h"], p.pos);
            }
            else p.msg (v["m"], data);
            p.left += (long) rnd.size() + (missing - m0); rnd.clear();
        }
        for (auto& [id, p] : e)
        {
            ++engines; sounding += p->heard > .001 && p->peak > .001; all = std::max (all, p->worst / std::max (1e-3, p->peak)); const bool wrong = ! (p->worst <= 1e-4 * std::max (.1, p->peak)) || p->left || p->voices;
            if (wrong) { ++bad; if (bad < 25) printf ("%s engine %d: differs by %.2e (peak %.2f) from sample %ld in output %d, random numbers off by %ld, voice count differs in %ld blocks\n", d.c_str(), id, p->worst, p->peak, p->at, p->out, p->left, p->voices); }
        }
        printf ("%s: %d engines\n", d.c_str(), (int) e.size());
    }
    printf ("%d of %d engines differ, %d of them made sound on both sides. %.0f seconds of sound compared, largest difference %.1f dB below the peak\n", bad, engines, sounding, total / 48000.0, -20 * std::log10 (std::max (all, 1e-12)));
    return bad ? 1 : 0;
}
