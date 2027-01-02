#include "Core.h"
#include "Sha1.h"

namespace gab
{
using namespace juce;

static bool isBuiltIn (const String& id) { return id.startsWith ("b:"); }
static var object() { return new DynamicObject(); }
static void set (const var& o, const Identifier& k, const var& v) { if (auto* d = o.getDynamicObject()) d->setProperty (k, v); }

static String sha1 (const void* d, size_t n) { Sha1 h; h.add (d, n); return h.hex(); }
static String sha1 (InputStream& in)
{
    Sha1 h; HeapBlock<char> b (1 << 18);
    for (;;) { const int n = in.read (b, 1 << 18); if (n <= 0) break; h.add (b, (size_t) n); }
    return h.hex();
}
static String sha1 (const File& f) { FileInputStream in (f); return in.openedOk() ? sha1 (in) : String(); }
static String stamp (const File& f) { return f.getFullPathName() + "|" + String (f.getSize()) + "|" + String (f.getLastModificationTime().toMilliseconds()); }

// Where a sample is: the path of its file; or a part of a preset file, "path \n first byte \n number of bytes"; or "\n name" when it is only in memory
struct Place
{
    explicit Place (const String& p) : ram (p.startsWithChar ('\n')) { const auto l = StringArray::fromLines (p); if (ram) { path = l[1]; return; } path = l[0]; if (l.size() > 2) { at = l[1].getLargeIntValue(); size = l[2].getLargeIntValue(); } }
    String path; int64 at = 0, size = -1; bool ram;
    bool part() const { return size >= 0; }
};
static bool isSha (const String& id) { return id.length() == 40 && id.containsOnly ("0123456789abcdef"); }
static bool own (const String& p) { return p.isNotEmpty() && ! p.startsWithChar ('\n'); } // worth remembering for the next start

File Core::folder()
{
    // a test can have a folder of its own
    if (const auto t = SystemStats::getEnvironmentVariable ("GAB_SAMPLER_FOLDER", {}); t.isNotEmpty()) return File (t);
    const auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    return base.getChildFile ("Application Support/Elteko Sound Design/Sampler");
   #else
    return base.getChildFile ("Elteko Sound Design/Sampler");
   #endif
}

Core::Core() : q (QN)
{
    for (auto& a : linked) for (auto& b : a) for (auto& c : b) c = 0;
    for (auto& k : padKeys) k = 0;
    if (! JUCEApplicationBase::isStandaloneApp()) { width = 960; height = 600; } // a DAW has other windows to show
    formats.registerBasicFormats();
    fx = Array<var>();
    setCopyFolder (misc ("copy")["dir"].toString());
    getLinks();
    startTimerHz (40);
}

Core::~Core()
{
    *alive = false;
    stopTimer();
    closing = true;
    while (loading.load() > 0 || jobs.load() > 0) Thread::sleep (2); // a file that is being read is read to its end
    const SpinLock::ScopedLockType e (engineLock);
    engine.reset();
}

//====================================================================================================== queue to the audio thread
void Core::push (Cmd&& c)
{
    if (! ready) return; // prepare() sends everything once there is an engine
    const ScopedLock l (lock);
    if (keep.size() > keepNext) collect();
    while (qw.load() - qr.load (std::memory_order_acquire) >= QN) if (! drainMyself()) Thread::sleep (1);
    const auto w = qw.load();
    q[w % QN] = std::move (c);
    qw.store (w + 1, std::memory_order_release);
    drainMyself();
}
void Core::collect()
{
    // letting go of one object can leave another with no other owner (a strip holds its samples' zones): that one goes next time
    keep.erase (std::remove_if (keep.begin(), keep.end(), [] (const auto& p) { return p.use_count() == 1; }), keep.end());
    keepNext = keep.size() * 2 + 256;
}
// while no sound is being asked for (some hosts stop asking when the transport stops), changes are taken over here
bool Core::drainMyself()
{
    if (Time::getMillisecondCounter() - lastBlock.load() < 500) return false;
    const SpinLock::ScopedTryLockType e (engineLock);
    if (! e.isLocked()) return false;
    drain();
    return true;
}
void Core::drain()
{
    while (qr.load() != qw.load (std::memory_order_acquire))
    {
        auto& c = q[qr.load() % QN];
        if (engine) run (c);
        c.s.reset(); c.st.reset(); c.p.reset(); c.z.reset(); c.sfz.reset(); c.sh.reset(); c.set.reset();
        qr.fetch_add (1, std::memory_order_release);
    }
}
void Core::run (Cmd& c)
{
    auto& e = *engine;
    switch (c.t)
    {
        case Cmd::sample:  e.sample (c.id, std::move (c.s)); break;
        case Cmd::unload:  e.freeSample (c.id); break;
        case Cmd::strip:   e.strip (c.id, std::move (c.st), c.p.get(), std::move (c.z), c.flag, std::move (c.sfz), std::move (c.sh)); break;
        case Cmd::drop:    e.drop (c.id); break;
        case Cmd::fx:      e.effect (c.id, c.f); break;
        case Cmd::master:  e.master (c.x); break;
        case Cmd::on:      e.on (c.flag, c.n, c.v, c.id, c.ch); break;
        case Cmd::off:     e.off (c.flag, c.n, c.id, c.ch); break;
        case Cmd::hit:     e.hit (c.id, c.v); break;
        case Cmd::slot:    e.slot (c.id, c.n, c.v); break;
        case Cmd::slotOff: e.slotOff(); break;
        case Cmd::sus:     e.sustain (c.flag, c.ch); break;
        case Cmd::cc:      e.controller (c.n, c.v, c.ch); break;
        case Cmd::aft:     e.aftertouch (c.n, c.v, c.ch); break;
        case Cmd::bend:    e.bender (c.x, c.ch); break;
        case Cmd::panic:   e.panic (c.ch, c.flag); break;
        case Cmd::swap:    e.swap (std::move (c.set)); break;
        case Cmd::padGo:   e.padGo (c.x); break;
        case Cmd::pad:     e.padHold (c.id, c.n, c.v, c.x); break;
        case Cmd::wheel:   e.wheel (c.id, c.x, c.y); break;
    }
}

//====================================================================================================== audio
void Core::prepare (double rate)
{
    const ScopedLock l (lock);
    if (rate <= 0 || (ready && rate == sr.load())) return;
    auto e = std::make_unique<Engine> (rate);
    e->seed ((uint32_t) Time::getHighResolutionTicks());
    {
        const SpinLock::ScopedLockType x (engineLock);
        drain(); // for the old one, so that nothing meant for it is left
        std::swap (engine, e);
        sr = rate;
        ready = true;
    }
    e.reset();
    pairs.clear();
    // samples are kept at the rate they are played at, so they have to be read again
    for (auto& s : src) s.second.s = nullptr;
    for (auto& s : strips) s.second.made = s.second.glow = false;
    sendAll();
    for (auto& s : strips) if (s.second.pad >= 0) { Cmd c; c.t = Cmd::pad; c.id = s.second.sid; c.n = s.second.pad; c.v = s.second.oct; c.x = NONE; push (std::move (c)); }
    for (auto& s : src) if (s.second.wanted) queue (s.first, {});
}

// a message as the page and control() want it
static bool plain (const MidiMessage& m, uint8_t (&o)[3])
{
    const auto* d = m.getRawData();
    const int size = m.getRawDataSize();
    if (size < 2 || size > 3 || d[0] < 0x80 || (d[0] & 0xf0) == 0xf0) return false;
    o[0] = d[0]; o[1] = (uint8_t) (d[1] & 127); o[2] = (uint8_t) (size > 2 ? d[2] & 127 : 0);
    return true;
}
// a controller that is linked to a knob or button moves that and nothing else, and so does one that is just being learnt, or the key of a pad
bool Core::forControl (int s, int c, int a, int b) const
{
    const bool in = layInst.load();
    const int kind = s == 0xb0 && a != 64 && a < 120 ? 0 : s == 0x90 || s == 0x80 ? 1 : -1, learn = learning.load();
    if (kind < 0) return false;
    const auto k = linked[kind][c][a].load();
    return (k & 2) || ((k & 1) && in) || ((k & 4) && ! in) || (kind == 0 && (learn == 1 || learn == 2)) || (kind == 1 && learn == 2)
        || (in && s == 0x90 && b > 0 && (padKeys[a].load() >> c & 1));
}
void Core::fromDevice (const String& device, const MidiMessage& m, const std::function<void (const MidiMessage&)>& play)
{
    Raw r {};
    if (! plain (m, r.d)) return;
    const ScopedLock l (deviceLock);
    r.dev = (int16_t) devices.indexOf (device);
    if (r.dev < 0) { r.dev = (int16_t) devices.size(); devices.add (device); }
    { const auto w = midiQ.write (1); if (w.blockSize1) raw[(size_t) w.startIndex1] = r; }
    if (! forControl (r.d[0] & 0xf0, r.d[0] & 15, r.d[1], r.d[2]) && ! muted.contains (device)) play (m);
}
void Core::setMuted (const StringArray& l) { const ScopedLock x (deviceLock); muted = l; }

void Core::midi (const MidiMessage& m)
{
    Raw r { {}, -1 };
    if (! plain (m, r.d)) return;
    const int s = r.d[0] & 0xf0, c = r.d[0] & 15, a = r.d[1], b = r.d[2];
    const bool in = layInst.load();
    if (! byDevice)
    {
        { const auto w = midiQ.write (1); if (w.blockSize1) raw[(size_t) w.startIndex1] = r; }
        if (forControl (s, c, a, b)) return;
    }

    auto& e = *engine;
    const int ch = c + 1;
    switch (s)
    {
        case 0x90: if (b) { e.on (in, a, b, -1, ch); break; } [[fallthrough]];
        case 0x80: e.off (true, a, -1, ch); break; // drums play to their end
        case 0xb0:
            if (a == 120 || a == 123) e.panic (ch);
            else if (a < 120) { e.controller (a, b, ch); if (a == 64) e.sustain (b >= 64, ch); }
            break;
        case 0xd0: e.aftertouch (-1, a, ch); break;
        case 0xa0: e.aftertouch (a, b, ch); break;
        case 0xe0: e.bender (((b << 7 | a) - 8192) / 8192.0 * 2, ch); break;
        default: break;
    }
}

void Core::process (float* const* out, int pairsN, int n, const MidiBuffer& in, double bpm, bool offline)
{
    // When a track is written to a file nobody is waiting in real time, so the samples may take the time they need. The queue is
    // emptied meanwhile, because a loader may be waiting for room in it
    if (offline)
        for (int i = 0; i < 120000 && loading.load() > 0; ++i)
        {
            { const SpinLock::ScopedTryLockType l (engineLock); if (l.isLocked()) drain(); }
            Thread::sleep (1);
        }
    lastBlock = Time::getMillisecondCounter();
    hostBpm = bpm;
    const SpinLock::ScopedTryLockType l (engineLock);
    if (! l.isLocked() || ! engine)
    {
        for (int i = 0; i < pairsN * 2; ++i) if (out[i] != nullptr) FloatVectorOperations::clear (out[i], n);
        return;
    }
    drain();
    engine->tempo (bpm);
    engine->prepareLoops();
    int at = 0;
    float* o[MAXPAIRS * 2];
    const auto play = [&] (int to)
    {
        if (to <= at) return;
        for (int i = 0; i < pairsN * 2; ++i) o[i] = out[i] != nullptr ? out[i] + at : nullptr;
        engine->process (o, pairsN, to - at);
        at = to;
    };
    for (const auto e : in) { play (jlimit (0, n, e.samplePosition)); midi (e.getMessage()); }
    play (n);
    sinceReport += n;
    if (sinceReport > sr.load() * .02) { sinceReport = 0; report(); }
}
void Core::report()
{
    {
        const auto w = peakQ.write (1);
        if (w.blockSize1)
        {
            auto& p = peaks[(size_t) w.startIndex1];
            p.n = 0; p.master = (float) engine->mpk; p.voices = engine->voices();
            for (const auto& s : engine->strips()) if (s->pk > 1e-4 && p.n < 128) { p.id[p.n] = s->id; p.pk[p.n++] = (float) s->pk; }
        }
    }
    for (const auto& h : engine->hits) { const auto w = hitQ.write (1); if (w.blockSize1) hits[(size_t) w.startIndex1] = h; }
    engine->hits.clear();
}

void Core::timerCallback()
{
    const bool page = pageReady && toPage != nullptr;

    // lights and meters
    const int got = peakQ.getNumReady();
    const var m = object();
    Array<var> h;
    double k = 0;
    int voices = 0;
    {
        const ScopedLock l (lock);
        peakQ.read (got).forEach ([&] (int i)
        {
            const auto& p = peaks[(size_t) i];
            k = jmax (k, (double) p.master); voices = p.voices;
            for (int j = 0; j < p.n; ++j)
                if (const auto u = uids.find (p.id[j]); u != uids.end()) set (m, u->second, jmax ((double) m[Identifier (u->second)], (double) p.pk[j]));
        });
        hitQ.read (hitQ.getNumReady()).forEach ([&] (int i)
        {
            const auto& x = hits[(size_t) i];
            const auto u = uids.find (x.strip);
            if (u == uids.end()) return;
            Array<var> a { u->second, x.li, x.k };
            if (x.inst) { Array<var> z; for (int j = 0; j < x.nz; ++j) z.add (x.zs[j]); a.add (z); a.add (x.n); a.add (x.v); }
            h.add (a);
        });
        if (Time::getMillisecondCounter() - lastCollect > 2000) { lastCollect = Time::getMillisecondCounter(); collect(); }
    }
    const bool still = voices == 0 && k < 1e-4 && m.getDynamicObject()->getProperties().isEmpty();
    if (page && got > 0 && (! still || ! quiet || h.size() > 0))
    {
        quiet = still;
        const var r = object();
        set (r, "m", m); set (r, "k", k); set (r, "h", h); set (r, "n", voices);
        toPage ("report", r);
    }

    // MIDI: the page lights the keys, learns, and moves linked controls. Without it, linked controls are moved here
    Array<var> l;
    midiQ.read (midiQ.getNumReady()).forEach ([&] (int i)
    {
        const auto& r = raw[(size_t) i];
        if (! page) { control (r); return; }
        Array<var> m { (int) r.d[0], (int) r.d[1], (int) r.d[2] };
        if (r.dev >= 0) { const ScopedLock x (deviceLock); m.add (devices[r.dev]); }
        l.add (m);
    });
    if (l.size() > 0) toPage ("midi", l);
    if (linksDirty.exchange (false)) writeLinks();
    if (closedDirty.exchange (false))
    {
        { const ScopedLock x (lock); if (closed.isObject()) session = JSON::toString (closed, true); }
        if (changed) changed();
    }
}

//====================================================================================================== what is set
void Core::sendStrip (const String& uid, bool p, bool z, bool x)
{
    if (! ready) return;
    auto& s = strips[uid];
    Cmd c; c.t = Cmd::strip; c.id = s.sid;
    if (p && s.p.isObject()) c.p = hold (std::make_shared<const StripP> (json::strip (s.p)));
    if (z && s.z.isObject())
    {
        const auto o = std::const_pointer_cast<ZoneSet> (json::zones (s.z, [this] (const String& id) { return slotOf (id); }));
        addPairs (*o, s.z);
        c.z = hold (std::shared_ptr<const ZoneSet> (o));
    }
    if (x) { c.flag = true; c.sfz = hold (json::sfz (s.x)); }
    // both take a good deal of memory, so they are only made when they are needed
    if (! s.made) { c.st = hold (std::make_shared<Strip> (s.sid, sr.load(), s.p["lay"].toString() != "drum")); s.made = true; }
    if (! s.glow && s.p["sh"].isObject()) { c.sh = hold (std::make_shared<Shimmer> (sr.load())); s.glow = true; }
    push (std::move (c));
}
void Core::sendFx()
{
    if (! ready) return;
    for (int i = 0; i < jmin (FXN, json::size (fx)); ++i) { Cmd c; c.t = Cmd::fx; c.id = i; c.f = json::effect (fx[i]); push (std::move (c)); }
    Cmd c; c.t = Cmd::master; c.x = masterG; push (std::move (c));
}
void Core::sendAll()
{
    for (auto& s : strips) sendStrip (s.first, true, true, true);
    sendFx();
}
void Core::dropStrip (const String& uid)
{
    const auto i = strips.find (uid);
    if (i == strips.end()) return;
    Cmd c; c.t = Cmd::drop; c.id = i->second.sid;
    push (std::move (c));
    uids.erase (i->second.sid);
    strips.erase (i);
}

static bool same (const var& a, const var& b) { return a.isObject() == b.isObject() && (! a.isObject() || JSON::toString (a, true) == JSON::toString (b, true)); }

static int octave (const var& p) { return jlimit (-4, 4, json::whole (p, "oct")); }
void Core::messages (const Array<var>& a) { const ScopedLock l (lock); for (const auto& m : a) message (m); }
var Core::pads() const
{
    const ScopedLock l (lock);
    const var o = object();
    for (const auto& s : strips) if (s.second.pad >= 0) set (o, s.first, s.second.pad);
    return o;
}

void Core::message (const var& m)
{
    const ScopedLock l (lock);
    const auto t = m["t"].toString();
    if (pageStale && t != "begin" && t != "closed") return;
    Cmd c;
    c.ch = jlimit (0, 16, json::whole (m, "ch")); c.n = json::whole (m, "n"); c.v = jlimit (0, 127, json::whole (m, "v")); c.flag = m["lay"].toString() == "inst";
    const auto sid = [&] (const var& id) { const auto i = strips.find (id.toString()); return i == strips.end() ? -1 : i->second.sid; };
    const auto go = [&] (Cmd::T k) { c.t = k; push (std::move (c)); };
    const bool key = c.n >= 0 && c.n < 128;

    if (t == "strip")
    {
        const auto id = m["id"].toString();
        if (id.isEmpty()) return;
        if (strips.find (id) == strips.end()) { StripM s; s.sid = nextSid++; strips[id] = s; uids[s.sid] = id; }
        auto& s = strips[id];
        s.seen = true;
        // A page that has just opened sends everything, also what is playing already. Only what is new goes on, so that a key switch
        // that was chosen before stays chosen
        const bool p = m["p"].isObject() && ! same (m["p"], s.p), x = m.hasProperty ("x") && ! same (m["x"], s.x), z = m["z"].isObject() && (x || ! same (m["z"], s.z));
        if (p) s.p = m["p"];
        if (z) s.z = m["z"];
        if (x) s.x = m["x"];
        if (p || z || x) sendStrip (id, p, z, x);
    }
    else if (t == "drop") dropStrip (m["id"].toString());
    else if (t == "fx") { fx = m["fx"]; sendFx(); }
    else if (t == "master") { masterG = jlimit (0.0, 4.0, json::num (m, "g", 1)); c.x = masterG; go (Cmd::master); }
    else if (t == "free") { const auto i = src.find (m["id"].toString()); if (i != src.end()) unload (i->second); }
    else if (t == "on" || t == "off")
    {
        const auto only = m["only"].toString();
        c.id = only.isEmpty() ? -1 : sid (only);
        if (key && (only.isEmpty() || c.id >= 0)) go (t == "on" ? Cmd::on : Cmd::off);
    }
    else if (t == "hit") { c.id = sid (m["id"]); go (Cmd::hit); }
    else if (t == "slot") { c.id = sid (m["id"]); c.n = json::whole (m, "i"); go (Cmd::slot); }
    else if (t == "slotoff") go (Cmd::slotOff);
    else if (t == "sus") { c.flag = json::flag (m, "on"); go (Cmd::sus); }
    else if (t == "cc") { if (key) go (Cmd::cc); }
    else if (t == "aft") { c.n = json::whole (m, "n", -1); if (c.n < 128) go (Cmd::aft); }
    else if (t == "bend") { c.x = json::num (m, "x"); go (Cmd::bend); }
    else if (t == "wheel")
    {
        c.id = sid (m["id"]);
        c.x = m["x"].isVoid() ? NONE : jlimit (-24.0, 24.0, json::num (m, "x")); c.y = m["mod"].isVoid() ? NONE : jlimit (0.0, 127.0, json::num (m, "mod"));
        if (c.id >= 0) go (Cmd::wheel);
    }
    else if (t == "panic")
    {
        c.flag = json::flag (m, "all");
        for (auto& s : strips) if (const int ch = json::whole (s.second.p, "ch"); c.flag || c.ch == 0 || ch == 0 || ch == c.ch) s.second.pad = -1;
        go (Cmd::panic);
    }
    else if (t == "swap") // everything that sounds stays as it is; what comes next is new, whatever its name
    {
        masterG = jlimit (0.0, 4.0, json::num (m, "g", 1));
        strips.clear(); uids.clear();
        if (ready) c.set = hold (std::make_shared<EffectSet> (sr.load(), masterG));
        go (Cmd::swap);
    }
    else if (t == "padgo") { c.x = jlimit (0.0, 60.0, json::num (m, "T", 1)); go (Cmd::padGo); }
    else if (t == "pad")
    {
        const auto i = strips.find (m["id"].toString());
        if (i == strips.end()) return;
        i->second.pad = m["root"].isInt() || m["root"].isDouble() ? jlimit (0, 11, json::whole (m, "root")) : -1;
        i->second.oct = octave (m);
        c.id = i->second.sid; c.n = i->second.pad; c.v = i->second.oct; c.x = m["T"].isVoid() ? NONE : jlimit (0.0, 60.0, json::num (m, "T"));
        go (Cmd::pad);
    }
    else if (t == "lay")
    {
        layInst = c.flag;
        const int d = json::whole (m, "d");
        if (instCount != c.n || drumCount != d) { instCount = c.n; drumCount = d; readLinks(); }
        if (m.hasProperty ("pads")) { zones = m["pads"]; readZones(); }
    }
    else if (t == "learning") learning = c.n;
    else if (t == "begin") { for (auto& s : strips) s.second.seen = false; pageHere = true; pageReady = pageStale = false; learning = 0; }
    else if (t == "end")
    {
        StringArray gone;
        for (auto& s : strips) if (! s.second.seen) gone.add (s.first);
        for (const auto& id : gone) dropStrip (id);
        pageReady = true; quiet = false;
    }
    else if (t == "closed") { pageHere = pageReady = pageStale = false; learning = 0; }
}

void Core::putSession (const String& s)
{
    { const ScopedLock l (lock); if (pageStale || s == session) return; session = s; closed = var(); }
    if (changed) changed();
}

//====================================================================================================== samples
Core::Src& Core::source (const String& id)
{
    auto& s = src[id];
    if (s.slot < 0) s.slot = nextSlot++;
    return s;
}

// Samples that are in memory for one plugin are there for the others too
struct Shared
{
    std::mutex m;
    std::map<String, std::weak_ptr<const Sample>> all;
    static Shared& get() { static Shared s; return s; }
};

// A whole file, or the whole of a sample inside a preset file, fetched in large pieces: asking for a few kilobytes at a time is slow on
// many external drives. Nothing when it is too large for that; then it is read bit by bit
static std::shared_ptr<MemoryBlock> fetch (InputStream& in)
{
    const auto n = in.getTotalLength();
    if (n < 1 || n > (int64) 1 << 28) return nullptr;
    auto b = std::make_shared<MemoryBlock> ((size_t) n);
    for (int64 at = 0; at < n;)
    {
        const int k = in.read (static_cast<char*> (b->getData()) + at, (int) jmin (n - at, (int64) 1 << 22));
        if (k <= 0) return nullptr;
        at += k;
    }
    return b;
}
struct Held final : MemoryInputStream { explicit Held (std::shared_ptr<MemoryBlock> b) : MemoryInputStream (*b, false), keep (std::move (b)) {} std::shared_ptr<MemoryBlock> keep; };

static std::shared_ptr<Sample> readFile (AudioFormatManager& formats, const File& f, std::unique_ptr<InputStream> in, double rate, const std::shared_ptr<MemoryBlock>& bytes)
{
    std::unique_ptr<AudioFormatReader> r;
    if (f != File() && bytes == nullptr) r.reset (formats.createReaderFor (f));
    else if (f != File()) for (auto* k : formats) if (r == nullptr && k->canHandleFile (f)) r.reset (k->createReaderFor (new Held (bytes), true)); // as createReaderFor (File) does it
    if (bytes != nullptr) in = std::make_unique<Held> (bytes);
    if (r == nullptr && in != nullptr) r.reset (formats.createReaderFor (std::move (in))); // a wrong ending, or not a file of its own
    if (r == nullptr || r->lengthInSamples < 1 || r->sampleRate < 1000 || r->lengthInSamples > (int64) 1 << 29) return nullptr;
    const int n = (int) r->lengthInSamples;
    AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), n);
    b.clear();
    if (! r->read (&b, 0, n, 0, true, true)) return nullptr;
    const auto conv = [&] (int c) { return resample (std::vector<float> (b.getReadPointer (c), b.getReadPointer (c) + n), r->sampleRate, rate); };
    auto s = std::make_shared<Sample>();
    s->l = conv (0);
    // a file with the same sound on both sides is mono
    if (b.getNumChannels() > 1 && std::memcmp (b.getReadPointer (0), b.getReadPointer (1), sizeof (float) * (size_t) n) != 0) s->r = conv (1);
    s->rt = rate / r->sampleRate;
    const auto& md = r->metadataValues;
    if (r->getFormatName().containsIgnoreCase ("wav") && md.getValue ("NumSampleLoops", "0").getIntValue() > 0)
    {
        const double a = md.getValue ("Loop0Start", "0").getDoubleValue(), e = md.getValue ("Loop0End", "0").getDoubleValue() + 1;
        if (e > a + 1) { s->ls = a * s->rt; s->le = jmin ((double) s->l.size(), e * s->rt); }
    }
    return s;
}

std::shared_ptr<const Sample> Core::read (const String& id, const String& path, double rate, std::shared_ptr<MemoryBlock> bytes)
{
    if (! isBuiltIn (id) && ! there (path)) return nullptr;
    const Place at (isBuiltIn (id) ? String() : path); const File f (at.ram || at.path.isEmpty() ? String() : at.path);
    const auto key = (isBuiltIn (id) ? id : at.ram ? path : path + "|" + String (f.getSize()) + "|" + String (f.getLastModificationTime().toMilliseconds())) + "|" + String (rate);
    auto& all = Shared::get();
    std::shared_ptr<const Sample> one;
    { const std::lock_guard<std::mutex> g (all.m); if (const auto i = all.all.find (key); i != all.all.end()) one = i->second.lock(); }
    if (one == nullptr)
    {
        std::shared_ptr<Sample> s;
        if (isBuiltIn (id)) { s = std::make_shared<Sample>(); s->l = builtIn (id.substring (2).toStdString(), rate); } else { if (bytes == nullptr) if (const auto in = direct (path)) bytes = fetch (*in); s = readFile (formats, at.part() ? File() : f, bytes ? nullptr : open (path), rate, bytes); bytes = nullptr; }
        if (s == nullptr) return nullptr;
        study (*s, rate);
        one = s;
        const std::lock_guard<std::mutex> g (all.m);
        for (auto i = all.all.begin(); i != all.all.end();) if (i->second.expired()) i = all.all.erase (i); else ++i;
        all.all[key] = one;
    }
    // a copy with its own notes, but the same memory; it keeps the shared one alive
    struct Own { Sample s; std::shared_ptr<const Sample> of; };
    const auto own = std::make_shared<Own> (Own { *one, one });
    own->s.id = id.toStdString();
    return std::shared_ptr<Sample> (own, &own->s);
}

var Core::meta (const String& id, const Sample& s) const
{
    const var o = object();
    set (o, "id", id); set (o, "n", s.n); set (o, "bytes", (double) s.bytes()); set (o, "top", s.top); set (o, "al", Array<var> { s.al[0], s.al[1] });
    // the picture for LOOP SUSTAIN, two hex digits a point, its highest point 255
    float top = 1e-9f; for (const auto x : s.wave) top = jmax (top, x);
    String w; w.preallocateBytes (s.wave.size() * 2 + 1);
    for (const auto x : s.wave) w << String::toHexString (roundToInt (x / top * 255)).paddedLeft ('0', 2);
    set (o, "wv", w);
    return o;
}
void Core::answer (Done d, var v)
{
    if (d) MessageManager::callAsync ([d = std::move (d), v = std::move (v), a = std::weak_ptr<bool> (alive)] { if (const auto x = a.lock(); x && *x) d (v); });
}

void Core::queue (const String& id, Done d)
{
    const ScopedLock l (lock);
    auto& s = source (id);
    s.wanted = true;
    if (s.s) { answer (std::move (d), meta (id, *s.s)); return; }
    if (d) s.waiting.push_back (std::move (d));
    if (s.running || ! ready) return; // before the first prepare() the rate is not known; it starts what is wanted
    s.running = true;
    ++loading;
    loader->pool.addJob ([this, id] { loadJob (id); });
}
// how LOOP SUSTAIN is set on the first strip that uses this sample, or as a new instrument has it
HoldParams Core::holdFor (const String& id)
{
    HoldParams h; h.x = .62;
    const ScopedLock l (lock);
    for (const auto& s : strips)
    {
        const auto all = s.second.z["all"];
        for (int i = 0; i < json::size (all); ++i) if (all[i].isObject() && all[i]["id"].toString() == id) return s.second.p["hold"].isObject() ? json::strip (s.second.p).hold : h;
    }
    return h;
}
void Core::loadJob (const String& id)
{
    for (;;)
    {
        if (closing) { --loading; return; }
        String path; double rate; bool wanted;
        { const ScopedLock l (lock); auto& s = source (id); path = s.path; rate = sr.load(); wanted = s.wanted; }
        std::shared_ptr<const Sample> x; std::shared_ptr<MemoryBlock> bytes;
        const auto place = isBuiltIn (id) ? String() : find (id); // asks the disk, with nothing locked
        // a preset file that was replaced by another one of the same name would give something else
        if (wanted && place.isNotEmpty() && Place (place).part() && isSha (id))
        {
            if (const auto in = direct (place)) bytes = fetch (*in);
            String h; if (bytes) h = sha1 (bytes->getData(), bytes->getSize()); else if (const auto in = open (place)) h = sha1 (*in);
            if (h != id)
            {
                const ScopedLock l (lock);
                auto& s = source (id);
                if (s.path == place) s.path.clear();
                s.more.removeString (place);
                continue;
            }
        }
        if (place.isNotEmpty() && place != path) { const ScopedLock l (lock); if (source (id).path == path) source (id).path = path = place; }
        if (wanted) { try { x = read (id, path, rate, std::move (bytes)); } catch (const std::exception&) {} } // out of memory, most likely
        const bool unreadable = x == nullptr && (isBuiltIn (id) || place.isNotEmpty());
        if (x) { const auto h = holdFor (id); padLoop (*x, h, false, rate); } // the loop for LOOP SUSTAIN, so that the audio thread finds it ready
        const ScopedLock l (lock);
        auto& s = source (id);
        if (s.wanted && (! wanted || rate != sr.load() || path != s.path)) continue; // things changed meanwhile: once more
        s.running = false;
        const auto w = std::move (s.waiting);
        s.waiting.clear();
        if (x && s.wanted)
        {
            std::const_pointer_cast<Sample> (x)->slot = s.slot;
            s.s = hold (x);
            Cmd c; c.t = Cmd::sample; c.id = s.slot; c.s = s.s;
            push (std::move (c));
            loaded (id);
        }
        var bad = object();
        if (! x) { if (unreadable) set (bad, "bad", true); else set (bad, "missing", Place (path).path); }
        for (const auto& f : w) answer (f, x ? meta (id, *x) : bad);
        --loading;
        return;
    }
}
void Core::unload (Src& s)
{
    s.wanted = false;
    if (! s.s) return;
    s.s = nullptr;
    Cmd c; c.t = Cmd::unload; c.id = s.slot;
    push (std::move (c));
}

void Core::ensure (const String& id, Done d) { queue (id, std::move (d)); } // loadJob() finds out where it is
bool Core::there (const String& p) const
{
    if (p.isEmpty()) return false;
    const Place x (p);
    if (x.ram) { const ScopedLock l (lock); return memory.find (x.path) != memory.end(); }
    const File f (x.path);
    return f.existsAsFile() && (! x.part() || f.getSize() >= x.at + x.size);
}
int64 Core::bytesOf (const String& p) const
{
    const Place x (p);
    if (x.ram) { const ScopedLock l (lock); const auto i = memory.find (x.path); return i == memory.end() ? -1 : (int64) i->second->getSize(); }
    return x.part() ? x.size : File (x.path).getSize();
}
// for reading all of it in large pieces. What is only in memory needs no fetching
std::unique_ptr<InputStream> Core::direct (const String& p) const
{
    const Place x (p);
    if (x.ram || x.path.isEmpty()) return nullptr;
    auto f = std::make_unique<FileInputStream> (File (x.path));
    if (! f->openedOk()) return nullptr;
    if (! x.part()) return f;
    return std::make_unique<SubregionStream> (f.release(), x.at, x.size, true);
}
std::unique_ptr<InputStream> Core::open (const String& p) const
{
    const Place x (p);
    if (x.ram)
    {
        struct Mem final : MemoryInputStream { explicit Mem (std::shared_ptr<MemoryBlock> b) : MemoryInputStream (*b, false), keep (std::move (b)) {} std::shared_ptr<MemoryBlock> keep; };
        const ScopedLock l (lock); const auto i = memory.find (x.path); return i == memory.end() ? nullptr : std::make_unique<Mem> (i->second);
    }
    auto f = std::make_unique<FileInputStream> (File (x.path));
    if (! f->openedOk()) return nullptr;
    if (! x.part()) return f;
    return std::make_unique<BufferedInputStream> (new SubregionStream (f.release(), x.at, x.size, true), 1 << 16, true);
}
void Core::setPath (const String& id, const String& p)
{
    const ScopedLock l (lock);
    auto& s = source (id);
    if (s.path == p) return;
    if (own (s.path)) { s.more.removeString (s.path); s.more.insert (0, s.path); while (s.more.size() > 6) s.more.remove (6); }
    s.path = p;
}
File Core::samplesFolder (Keep k) const { const ScopedLock l (lock); return k == Keep::copy && copyFolder.isNotEmpty() ? File (copyFolder) : folder().getChildFile ("Samples"); }
void Core::setCopyFolder (const String& p) { const ScopedLock l (lock); copyFolder = File::isAbsolutePath (p) ? p : String(); }
// what is in the app's own folders can be found by its name alone
String Core::ownFile (const String& id)
{
    const File d[2] { samplesFolder (Keep::own), samplesFolder (Keep::copy) };
    const ScopedLock l (ownLock);
    if (const Time t[2] { d[0].getLastModificationTime(), d[1].getLastModificationTime() }; t[0] != ownSeen[0] || t[1] != ownSeen[1] || ownSeenFolder != d[1].getFullPathName())
    {
        ownSeen[0] = t[0]; ownSeen[1] = t[1]; ownSeenFolder = d[1].getFullPathName(); ownFiles.clear();
        for (int i = d[0] == d[1] ? 1 : 0; i < 2; ++i)
            for (const auto& f : d[i].findChildFiles (File::findFiles, false, "*")) if (! f.hasFileExtension ("part")) ownFiles[f.getFileNameWithoutExtension()] = f.getFullPathName();
    }
    const auto i = ownFiles.find (id);
    return i == ownFiles.end() || ! File (i->second).existsAsFile() ? String() : i->second;
}
String Core::find (const String& id)
{
    StringArray l;
    { const ScopedLock x (lock); const auto i = src.find (id); if (i != src.end()) { l = i->second.more; l.insert (0, i->second.path); } }
    for (const auto& p : l) if (there (p)) return p;
    const auto p = ownFile (id);
    if (p.isNotEmpty()) setPath (id, p);
    return p;
}
void Core::background (std::function<void()> f) { ++jobs; loader->pool.addJob ([this, f = std::move (f)] { if (! closing) f(); --jobs; }); }

String Core::shaOf (const MemoryBlock& b) { return sha1 (b.getData(), b.getSize()); }
void Core::shaOf (const File& f, Done d)
{
    const auto k = stamp (f);
    { const ScopedLock l (lock); if (const auto i = shas.find (k); i != shas.end()) { answer (std::move (d), i->second); return; } }
    background ([this, f, k, d] { const auto h = sha1 (f); if (h.isNotEmpty()) { const ScopedLock l (lock); shas[k] = h; } answer (d, h); });
}
void Core::addFile (const File& f, Done d)
{
    const auto take = [this, f, d] (const String& id)
    {
        if (id.isEmpty()) { const var o = object(); set (o, "bad", true); answer (d, o); return; }
        if (! own (find (id))) setPath (id, f.getFullPathName());
        queue (id, d);
    };
    const auto k = stamp (f);
    String have;
    { const ScopedLock l (lock); if (const auto i = shas.find (k); i != shas.end()) have = i->second; }
    if (have.isNotEmpty()) { background ([have, take] { take (have); }); return; }
    background ([this, f, k, take] { const auto h = sha1 (f); if (h.isNotEmpty()) { const ScopedLock l (lock); shas[k] = h; } take (h); });
}

// a sample's file in the app's own folder. The ending is taken from what is in it; which one it is does not matter much
File Core::store (const File& to, const String& id, const MemoryBlock& b) const
{
    const auto at = [&] (size_t i) { return b.getSize() >= i + 4 ? String (CharPointer_ASCII (static_cast<const char*> (b.getData()) + i), 4) : String(); };
    const auto t = at (0);
    const bool mp3 = t.startsWith ("ID3") || (b.getSize() > 1 && (uint8) b[0] == 0xff && ((uint8) b[1] & 0xe0) == 0xe0);
    return to.getChildFile (id + (t == "RIFF" ? ".wav" : t == "FORM" ? ".aif" : t == "fLaC" ? ".flac" : t == "OggS" ? ".ogg" : mp3 ? ".mp3" : at (4) == "ftyp" ? ".m4a" : ".audio"));
}
// samples that came without a place on the disk: taken out of a SoundFont, or dropped on the page
void Core::addBytes (const String&, const MemoryBlock& b, Done d, const String& as, Keep k)
{
    const auto sha = sha1 (b.getData(), b.getSize()), id = as.isEmpty() ? sha : as;
    background ([this, sha, id, as, k, d, b = std::make_shared<MemoryBlock> (b)]
    {
        double copied = 0;
        if (k == Keep::memory)
        {
            const auto have = find (sha);
            { const ScopedLock l (lock); if (have.isEmpty()) memory[sha] = b; }
            for (const auto& x : { sha, id }) if (find (x).isEmpty()) setPath (x, have.isEmpty() ? "\n" + sha : have);
        }
        else
        {
            const auto f = store (samplesFolder (k), sha, *b);
            if (f.getSize() != (int64) b->getSize())
            {
                if (! (f.getParentDirectory().createDirectory() && f.replaceWithData (b->getData(), b->getSize()))) { const var o = object(); set (o, "bad", true); set (o, "disk", true); answer (d, o); return; }
                copied = (double) b->getSize();
            }
            for (const auto& x : { sha, id }) if (! own (find (x))) setPath (x, f.getFullPathName());
        }
        // how much was written to the disk, so that the page can say so
        const auto done = [d, copied] (const var& v) { set (v, "copied", copied); if (d) d (v); };
        if (as.isEmpty()) queue (id, done); else { const var o = object(); set (o, "id", id); answer (done, o); }
    });
}
void Core::keepAll (const Array<var>& ids, Done d)
{
    background ([this, ids, d]
    {
        int n = 0, bad = 0; double bytes = 0;
        for (const auto& i : ids)
        {
            const auto id = i.toString(), p = find (id);
            if (p.isEmpty() || (own (p) && ! Place (p).part())) continue;
            MemoryBlock b; if (auto in = open (p)) in->readIntoMemoryBlock (b);
            const auto f = store (samplesFolder (Keep::copy), id, b);
            if (b.getSize() == 0 || ! f.getParentDirectory().createDirectory() || ! f.replaceWithData (b.getData(), b.getSize())) { ++bad; continue; }
            setPath (id, f.getFullPathName()); ++n; bytes += (double) b.getSize();
        }
        const var o = object(); set (o, "n", n); set (o, "b", bytes); set (o, "bad", bad); answer (d, o);
    });
}
void Core::relink (const String& id, const File& f) { if (! isBuiltIn (id) && f.existsAsFile()) setPath (id, f.getFullPathName()); }
void Core::forget (const String& id)
{
    const auto a = samplesFolder (Keep::own), b = samplesFolder (Keep::copy);
    String p;
    {
        const ScopedLock l (lock);
        const auto i = src.find (id);
        if (i == src.end()) return;
        unload (i->second);
        p = i->second.path;
        i->second.path.clear(); i->second.more.clear(); memory.erase (id);
    }
    if (const Place x (p); own (p) && ! x.part()) if (const File f (x.path); f.getParentDirectory() == a || f.getParentDirectory() == b) f.deleteFile();
    const ScopedLock l (ownLock); ownFiles.erase (id);
}
void Core::sizes (const Array<var>& ids, Done d)
{
    background ([this, ids, d]
    {
        Array<var> o;
        for (const auto& i : ids) { const auto p = find (i.toString()); o.add (p.isEmpty() ? -1.0 : (double) bytesOf (p)); }
        answer (d, o);
    });
}
void Core::known (Done d)
{
    background ([this, d]
    {
        StringArray ids; Array<var> o;
        { const ScopedLock l (lock); for (const auto& s : src) if (! isBuiltIn (s.first)) ids.add (s.first); }
        ownFile ({});
        { const ScopedLock l (ownLock); for (const auto& f : ownFiles) if (! ids.contains (f.first)) o.add (f.first); }
        for (const auto& i : ids) if (find (i).isNotEmpty()) o.add (i);
        answer (d, o);
    });
}
void Core::modern (const Array<var>& ids, Done d)
{
    background ([this, ids, d]
    {
        const var o = object();
        for (const auto& i : ids)
        {
            const auto p = find (i.toString());
            const auto in = p.isEmpty() ? nullptr : open (p);
            const auto h = in == nullptr ? String() : sha1 (*in);
            if (h.isEmpty()) continue;
            set (o, i.toString(), h);
            if (find (h).isEmpty()) setPath (h, p);
        }
        answer (d, o);
    });
}

//====================================================================================================== preset and backup files
void Core::unpack (const File& from, int64 at, int64 size, const String& id, bool copy, Done d)
{
    background ([this, from, at, size, id, copy, d]
    {
        FileInputStream in (from);
        MemoryBlock head;
        if (! in.openedOk() || ! in.setPosition (at) || in.readIntoMemoryBlock (head, (ssize_t) jmin (size, (int64) 16)) != (size_t) jmin (size, (int64) 16)) { answer (d, "damaged"); return; }
        const auto f = store (samplesFolder (Keep::copy), id, head), part = f.getSiblingFile (id + ".part");
        String wrong;
        if (! copy) // it plays from where it is, inside the preset file, once it is known to be whole
        {
            const auto p = from.getFullPathName() + "\n" + String (at) + "\n" + String (size); const auto s = there (p) ? open (p) : nullptr;
            if (s == nullptr || (isSha (id) && sha1 (*s) != id)) wrong = "damaged"; else if (find (id).isEmpty()) setPath (id, p);
            answer (d, wrong); return;
        }
        f.getParentDirectory().createDirectory();
        part.deleteFile();
        {
            FileOutputStream out (part);
            if (! out.openedOk()) { answer (d, "full"); return; }
            Sha1 h; HeapBlock<char> b (1 << 18);
            in.setPosition (at);
            for (int64 left = size; left > 0 && wrong.isEmpty();)
            {
                const int n = in.read (b, (int) jmin (left, (int64) 1 << 18));
                if (n <= 0) wrong = "damaged"; else { h.add (b, (size_t) n); if (! out.write (b, (size_t) n)) wrong = "full"; left -= n; }
            }
            out.flush();
            if (wrong.isEmpty() && out.getStatus().failed()) wrong = "full";
            if (wrong.isEmpty() && id.length() == 40 && id.containsOnly ("0123456789abcdef") && String (h.hex()) != id) wrong = "damaged";
        }
        if (wrong.isEmpty() && ! part.moveFileTo (f)) wrong = "full";
        if (wrong.isNotEmpty()) part.deleteFile();
        else if (find (id).isEmpty()) setPath (id, f.getFullPathName());
        answer (d, wrong);
    });
}
void Core::writePack (const File& to, const String& head, const Array<var>& ids, Done d)
{
    background ([this, to, head, ids, d]
    {
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        const var o = object();
        String wrong; int64 size = 0;
        { // samples that play out of this very file would be gone, or be other ones
            const ScopedLock l (lock); const auto t = to.getFullPathName(); const auto in = [&] (const String& p) { const Place x (p); return x.part() && x.path == t; };
            for (const auto& s : src) if (in (s.second.path)) { set (o, "error", "used"); answer (d, o); return; }
        }
        part.deleteFile();
        {
            FileOutputStream out (part);
            if (! out.openedOk()) { set (o, "error", "disk"); answer (d, o); return; }
            const auto n = head.getNumBytesAsUTF8();
            bool ok = out.write ("SNDCRATE", 8) && out.writeInt (1) && out.writeInt ((int) n) && out.write (head.toRawUTF8(), n);
            HeapBlock<char> b (1 << 18);
            for (const auto& i : ids)
            {
                if (! ok || wrong.isNotEmpty() || closing) break;
                const auto id = i.toString();
                const auto p = find (id);
                const auto in = p.isEmpty() ? nullptr : open (p);
                Sha1 h;
                if (in == nullptr) { wrong = p.isEmpty() ? id : Place (p).path; break; }
                for (;;) { const int k = in->read (b, 1 << 18); if (k <= 0) break; h.add (b, (size_t) k); if (! out.write (b, (size_t) k)) { ok = false; break; } }
                if (ok && id.length() == 40 && String (h.hex()) != id) wrong = Place (p).path; // changed on the disk since it was loaded: nobody could open the file
            }
            out.flush();
            ok = ok && out.getStatus().wasOk();
            size = out.getPosition();
            if (! ok || closing) set (o, "error", "disk"); else if (wrong.isNotEmpty()) { set (o, "error", "sample"); set (o, "path", wrong); }
        }
        if (! o.hasProperty ("error") && ! part.moveFileTo (to)) set (o, "error", "disk");
        if (o.hasProperty ("error")) part.deleteFile(); else set (o, "size", (double) size);
        answer (d, o);
    });
}

static File miscFile (const String& k) { return Core::folder().getChildFile (k == "io" ? "midi-setup.json" : k == "sets" ? "set-lists.json" : k == "library" ? "library.json" : k == "copy" ? "sample-copies.json" : "view.json"); }
var Core::misc (const String& k) { return JSON::parse (miscFile (k)); }
bool Core::putMisc (const String& k, const var& v) { const auto f = miscFile (k); return f.getParentDirectory().createDirectory() && f.replaceWithText (JSON::toString (v)); }

// two samples that are blended have to be lined up, which needs both of them in memory
void Core::addPairs (ZoneSet& z, const var& v)
{
    for (size_t i = 0; i < z.layers.size(); ++i)
    {
        auto& y = z.layers[i];
        if (y.s.size() != 2) continue;
        const auto s = v["layers"][(int) i]["s"];
        const auto a = s[0]["id"].toString(), b = s[1]["id"].toString(), k = a + "|" + b;
        if (pairs.find (k) == pairs.end())
        {
            const auto A = source (a).s, B = source (b).s;
            if (! A || ! B) { y.pr = {}; continue; }
            pairs[k] = pairOf (*A, *B, sr.load());
        }
        y.pr = pairs[k];
    }
}
void Core::loaded (const String& id)
{
    for (auto& s : strips)
    {
        bool mine = false;
        const auto l = s.second.z["layers"];
        for (int i = 0; i < json::size (l) && ! mine; ++i)
            if (const auto t = l[i]["s"]; json::size (t) == 2) mine = t[0]["id"].toString() == id || t[1]["id"].toString() == id;
        if (mine) sendStrip (s.first, false, true, false);
    }
}

//====================================================================================================== kits
static File kitFile (const String& key)
{
    const auto name = File::createLegalFileName (key.fromFirstOccurrenceOf ("|", false, false)).substring (0, 80);
    return Core::folder().getChildFile ("Kits").getChildFile ((key.startsWith ("inst|") ? "Preset - " : "Kit - ") + name + " " + String::toHexString ((int) key.hashCode()) + ".gabkit");
}
var Core::kits()
{
    Array<var> o;
    for (const auto& f : folder().getChildFile ("Kits").findChildFiles (File::findFiles, false, "*.gabkit"))
    {
        const auto k = JSON::parse (f);
        if (k["key"].toString().isEmpty() || k["data"].toString().isEmpty()) continue;
        if (auto* p = k["files"].getDynamicObject())
        {
            const ScopedLock l (lock);
            for (const auto& x : p->getProperties()) { auto& s = source (x.name.toString()); const auto q = x.value.toString(); if (! own (q)) continue; if (s.path.isEmpty()) s.path = q; else if (s.path != q) s.more.addIfNotAlreadyThere (q); }
        }
        k.getDynamicObject()->removeProperty ("files");
        o.add (k);
    }
    return o;
}
bool Core::putKit (const var& k)
{
    const auto key = k["key"].toString();
    if (key.isEmpty()) return false;
    const var v = object(), files = object();
    for (const char* p : { "key", "lay", "name", "data" }) set (v, p, k[p]);
    set (v, "files", files);
    const auto list = JSON::parse (k["data"].toString())["strips"];
    {
        const ScopedLock l (lock);
        for (int i = 0; i < json::size (list); ++i)
            for (int j = 0; j < json::size (list[i]["slots"]); ++j)
                if (const auto id = list[i]["slots"][j]["id"].toString(); id.isNotEmpty() && ! isBuiltIn (id) && own (source (id).path)) set (files, id, source (id).path);
    }
    const auto file = kitFile (key);
    return file.getParentDirectory().createDirectory() && file.replaceWithText (JSON::toString (v));
}
void Core::deleteKit (const String& key) { const auto f = kitFile (key); if (f.existsAsFile() && ! f.moveToTrash()) f.deleteFile(); }

//====================================================================================================== MIDI links
static File linkFile() { return Core::folder().getChildFile ("midi-links.json"); }
var Core::getLinks()
{
    const ScopedLock l (lock);
    links = JSON::parse (linkFile());
    if (! links.isObject()) links = object();
    readLinks();
    return links;
}
void Core::putLinks (const var& v)
{
    if (! v.isObject()) return;
    { const ScopedLock l (lock); links = v; readLinks(); }
    writeLinks();
}
void Core::writeLinks()
{
    String t;
    { const ScopedLock l (lock); t = JSON::toString (links); }
    linkFile().getParentDirectory().createDirectory();
    linkFile().replaceWithText (t);
}
void Core::readLinks()
{
    uint8_t t[2][16][128] {};
    if (auto* o = links.getDynamicObject())
        for (const auto& p : o->getProperties())
        {
            const auto& l = p.value;
            const auto id = p.name.toString();
            const int k = l["t"].toString() == "n" ? 1 : 0, c = json::whole (l, "c"), n = json::whole (l, "n");
            const bool all = id.startsWithChar ('m') || id.startsWithChar ('s') || id.startsWithChar ('x'), drum = id.startsWithChar ('d');
            // a link to a strip that is not there now leaves its controller to the instruments
            if (c >= 0 && c < 16 && n >= 0 && n < 128 && (all || (drum ? id.substring (1).getIntValue() < drumCount : id.getIntValue() < instCount))) t[k][c][n] = (uint8_t) (t[k][c][n] | (all ? 2 : drum ? 4 : 1));
        }
    for (int k = 0; k < 2; ++k) for (int c = 0; c < 16; ++c) for (int n = 0; n < 128; ++n) linked[k][c][n] = t[k][c][n];
}
static var item (const var& l, int i) { return i >= 0 && i < json::size (l) ? l[i] : var(); }
void Core::readZones()
{
    uint32 t[128] {};
    for (int i = 0; i < json::size (zones); ++i)
    {
        const int ch = json::num (item (zones[i], 2)) > 0 ? jlimit (1, 16, (int) json::num (item (zones[i], 2))) : 0;
        for (int n = jmax (0, (int) json::num (item (zones[i], 0))); n <= jmin (127, (int) json::num (item (zones[i], 1))); ++n) t[n] |= ch > 0 ? 1u << (ch - 1) : 0xffffu;
    }
    for (int n = 0; n < 128; ++n) padKeys[n] = t[n];
}

//------------------------------------------------------------------------------------------------------ linked controls without the window
// What the page does when a linked control moves (control() and push() in ui.js), for when there is no window: the new value goes into
// the session, so the window shows it when it opens, and to the engine. Scenes need the window.
void Core::control (const Raw& r)
{
    const int s = r.d[0] & 0xf0, c = r.d[0] & 15, k = s == 0xb0 && r.d[1] != 64 && r.d[1] < 120 ? 0 : s == 0x90 || s == 0x80 ? 1 : -1, n = r.d[1];
    if (k < 0) return;
    const ScopedLock l (lock);
    if (linked[k][c][n].load() != 0)
    {
        if (auto* o = links.getDynamicObject())
            for (const auto& p : NamedValueSet (o->getProperties()))
                if ((p.value["t"].toString() == "n") == (k == 1) && json::whole (p.value, "c") == c && json::whole (p.value, "n") == n) apply (p.name.toString(), p.value, s == 0x80 ? 0 : r.d[2], k == 1);
    }
    else if (s == 0x90 && r.d[2] > 0 && layInst.load() && (padKeys[n].load() >> c & 1))
    {
        if (! closed.isObject()) closed = JSON::parse (session);
        const auto list = closed["st"]["inst"];
        for (int i = 0; i < json::size (list); ++i)
        {
            const auto p = list[i]["pad"]; const auto z = p["keys"].toString(); const int ch = json::whole (list[i], "mch");
            if (json::flag (p, "on") && (ch == 0 || ch == c + 1) && ((z == "low" && n >= 21 && n <= 35) || (z == "c1" && n >= 36 && n <= 47))) padPress (i, n % 12);
        }
    }
}

static double faderGain (double v) { return v <= .005 ? 0 : std::pow (10, (v >= .75 ? (v - .75) * 24 : v >= .25 ? (v - .75) * 48 : -24 - (.25 - v) * 144) / 20); }
static double at (const var& l, int i, double d = 0) { return i < json::size (l) ? json::num (l[i], d) : d; }
static double lowCut (double v) { return v < .01 ? 0 : 20 * std::pow (50, v); }
static var fields (std::initializer_list<std::pair<const char*, var>> l) { const var o = object(); for (const auto& p : l) set (o, p.first, p.second); return o; }

// what the engine is told about these parts of a strip: the same sums as in push() in ui.js
static var rotOf (const var& r)
{
    const auto v = r["v"];
    return fields ({ { "mode", r["mode"] }, { "on", r["on"] }, { "fast", r["fast"] }, { "drive", std::pow (at (v, 0), 1.737) / .72 }, { "slow", .3 * std::pow (2 / .3, at (v, 1)) }, { "quick", 4 * std::pow (3, at (v, 2)) },
                     { "ramp", .2 * std::pow (40, at (v, 3)) }, { "width", at (v, 4) }, { "mix", at (v, 5) } });
}
static var holdOf (const var& h)
{
    const auto v = h["v"]; const double f = at (v, 4);
    return fields ({ { "on", h["on"] }, { "auto", h["auto"] }, { "a", at (v, 0) }, { "b", at (v, 1) }, { "x", .05 + .95 * at (v, 2) }, { "m", at (v, 3) }, { "f", f < .01 ? 0.0 : .25 * std::pow (16, f) } });
}
static var padOf (const var& p) { const auto v = p["v"]; return fields ({ { "fade", .1 * std::pow (100, at (v, 0)) }, { "fin", .1 * std::pow (100, at (v, 1)) }, { "lv", std::pow (at (v, 2), 1.5) }, { "no5", p["no5"] } }); }
static var glowOf (const var& s)
{
    const auto v = s["v"];
    return fields ({ { "v", at (v, 0) }, { "t", 1.5 * std::pow (8, at (v, 1)) }, { "tone", at (v, 2) }, { "mo", at (v, 3) }, { "fi", at (v, 4) }, { "fo", .3 * std::pow (40, at (v, 5)) } });
}
static var compOf (const var& d) { const auto v = d["v"]; return fields ({ { "on", d["on"] }, { "thr", at (v, 0) * 60 - 60 }, { "att", 1e-4 * std::pow (1000, at (v, 1)) }, { "rel", .02 * std::pow (50, at (v, 2)) }, { "mix", at (v, 3) } }); }
static var highCutOf (const var& h) { const auto v = h["v"]; return fields ({ { "on", h["on"] }, { "f", 500 * std::pow (40, at (v, 0)) }, { "slope", jsRound ((3 + 12 * at (v, 1)) * 10) / 10 } }); }

static const char* const DELAY_KEYS[] { "time", "feedback", "highcut", "level", "spread", "lowcut", "scale" };
static const char* const STEREO_KEYS[] { "time", "feedback", "highcut", "level", "spread", "lowcut", "right", "scale" };
static const char* const REVERB_KEYS[] { "size", "decay", "highcut", "level", "lowcut", "thin", "predelay" };
static const char* const MOD_KEYS[] { "mode", "rate", "depth", "feedback", "tone", "level" };
static int fxKey (const String& type, const String& key)
{
    const auto in = [&] (const auto& l) { int i = 0; for (const auto* k : l) { if (key == k) return i; ++i; } return -1; };
    return type == "delay" ? in (DELAY_KEYS) : type == "sdelay" ? in (STEREO_KEYS) : type == "mod" ? in (MOD_KEYS) : in (REVERB_KEYS);
}
static var effectOf (const var& x, double bpm)
{
    static const double beat[] { .125, 1.0 / 6, .25, 1.0 / 3, .375, .5, 2.0 / 3, .75, 1, 1.5, 2 };
    const auto t = x["t"].toString(); const auto v = x["p"][Identifier (t)];
    const auto n = [&] (int i) { return at (v, i); };
    if (t == "mod") return fields ({ { "type", t }, { "mode", jsRound (n (0) * 2) }, { "rate", .05 * std::pow (160, n (1)) }, { "depth", n (2) }, { "fb", n (3) }, { "tone", n (4) }, { "level", n (5) } });
    if (t == "delay" || t == "sdelay")
    {
        const bool sync = json::flag (x, "sync"), two = sync && t == "sdelay";
        const auto beats = [&] (int i) { return beat[jlimit (0, 10, (int) jsRound (n (i) * 10))]; };
        const auto o = fields ({ { "type", t }, { "time", jmin (3.9, sync ? beats (0) * 60 / bpm : .02 * std::pow (60, n (0))) }, { "beats", sync ? beats (0) : 0.0 }, { "beatsRight", two ? beats (6) : 0.0 }, { "fb", n (1) * .95 }, { "tone", n (2) }, { "level", faderGain (n (3)) }, { "spread", n (4) }, { "low", lowCut (n (5)) } });
        if (two) set (o, "right", jmin (3.9, beats (6) * 60 / bpm));
        return o;
    }
    const double damp = t == "hall" ? 5200 : t == "plate" ? 12000 : 6500, top = .5 + .5 * std::log (21600 / damp) / std::log (5.0);
    return fields ({ { "type", t }, { "pre", 200 * n (6) * n (6) / 1000 }, { "size", n (0) }, { "decay", .2 * std::pow (40, n (1)) }, { "tone", n (2) * top }, { "thin", n (5) }, { "level", faderGain (n (3)) }, { "low", lowCut (n (4)) } });
}
void Core::applyFx (int i)
{
    const auto x = item (closed["fx"], i);
    if (! x.isObject() || ! fx.isArray() || i >= fx.size()) return;
    fx.getArray()->set (i, effectOf (x, jlimit (40.0, 240.0, json::num (closed["st"], "bpm", 120))));
    sendFx();
}

// Which kind of button a link has is learned from how it behaves (offIsPress() in ui.js): above 0 it springs back, below 0 it stays down and
// sends "off" with its next press
bool Core::offIsPress (const String& id, const var& l, double t)
{
    const int k = l.hasProperty ("k") ? json::whole (l, "k") : json::flag (l, "up") ? 1 : 0;
    const double dt = t - (pressed.count (id) ? pressed[id] : -1e9);
    const bool scene = id.startsWithChar ('s');
    const auto put = [&] (int v) { if (! l.hasProperty ("k") || json::whole (l, "k") != v) { set (l, "k", v); if (auto* d = l.getDynamicObject()) d->removeProperty ("up"); linksDirty = true; } };
    if (dt < 350) { put (jmin (3, k + 1)); return k < 0; }
    if (dt > (scene ? 1500 : 700)) { put (jmax (-3, k - 1)); return scene ? k < 0 : k <= 0; }
    return k < 0;
}

void Core::padPress (int i, int key)
{
    const auto me = item (closed["st"]["inst"], i);
    const auto s = strips.find (me["uid"].toString());
    const auto pad = me["pad"];
    if (s == strips.end() || ! pad.isObject()) return;
    const bool stop = key < 0 || s->second.pad == key;
    if (key >= 0) { set (pad, "on", true); if (! stop) set (pad, "last", key); }
    s->second.pad = stop ? -1 : key;
    set (s->second.p, "pad", json::flag (pad, "on") ? padOf (pad) : var());
    sendStrip (s->first, true, false, false);
    s->second.oct = octave (pad);
    Cmd c; c.t = Cmd::pad; c.id = s->second.sid; c.n = s->second.pad; c.v = s->second.oct; c.x = NONE;
    push (std::move (c));
    closedDirty = true;
}

void Core::apply (const String& id, const var& link, int v, bool note)
{
    if (! closed.isObject()) closed = JSON::parse (session);
    if (! closed.isObject()) return;
    const auto k = id.fromFirstOccurrenceOf (".", false, false);
    if (id.startsWithChar ('m'))
    {
        if (k != "fv") return;
        set (closed, "master", v / 127.0); masterG = faderGain (v / 127.0); sendFx(); closedDirty = true;
        return;
    }
    if (id.startsWithChar ('s')) return;
    if (id.startsWithChar ('x'))
    {
        const int n = id.substring (1).getIntValue();
        const auto x = item (closed["fx"], n); const auto t = x["t"].toString(); const int p = fxKey (t, k);
        const auto l = x["p"][Identifier (t)];
        if (p < 0 || ! l.isArray() || p >= l.size()) return;
        l.getArray()->set (p, t == "mod" && p == 0 ? jsRound (v / 127.0 * 2) / 2 : v / 127.0);
        applyFx (n); closedDirty = true;
        return;
    }

    const bool drum = id.startsWithChar ('d');
    const auto list = closed["st"][drum ? "drum" : "inst"];
    const int i = (drum ? id.substring (1) : id).getIntValue();
    if (closed["lay"].toString() != (drum ? "drum" : "inst") || i < 0 || i >= json::size (list)) return;
    const auto me = list[i];
    const auto uid = [] (const var& s) { return s["uid"].toString(); };
    const auto to = [this] (const String& u, const char* what, const var& x) { const auto s = strips.find (u); if (s != strips.end() && s->second.p.isObject()) { set (s->second.p, what, x); sendStrip (u, true, false, false); } };
    const auto part = [&] (const char* name, const char* what, var (*f) (const var&)) { if (me[name].isObject()) { to (uid (me), what, f (me[name])); closedDirty = true; } };
    const auto fast = [&] (bool f) { if (me["rot"].isObject()) { set (me["rot"], "fast", f); part ("rot", "rot", rotOf); } };

    // a wheel, pedal or fader on Rotary's speed: the upper half is fast
    if (k == "rotf" && ! note && (json::whole (link, "w") != 0 || (v > 0 && v < 127)))
    {
        if (json::whole (link, "w") == 0) { set (link, "w", 1); linksDirty = true; }
        fast (v >= 64);
        return;
    }
    const bool pk = k.startsWith ("pk"), sw = k == "mute" || k == "solo" || k == "eqOn";
    if (sw || pk || k == "edit" || k == "rot" || k == "rotf" || k == "hold" || k == "pad" || k == "pstop")
    {
        const double t = Time::getMillisecondCounterHiRes();
        const bool go = v > 0 || offIsPress (id, link, t);
        if (v > 0) pressed[id] = t;
        if (! go) return;
        if (pk) { padPress (i, jlimit (0, 11, k.substring (2).getIntValue())); return; }
        if (k == "pstop") { padPress (i, -1); return; }
        if (k == "rotf") { fast (! json::flag (me["rot"], "fast")); return; }
        if (k == "pad")
        {
            const auto s = strips.find (uid (me));
            if (s == strips.end() || ! me["pad"].isObject()) return;
            if (! json::flag (me["pad"], "on") || s->second.pad < 0) { padPress (i, jlimit (0, 11, json::whole (me["pad"], "last"))); return; }
            set (me["pad"], "on", false); s->second.pad = -1; to (uid (me), "pad", var()); closedDirty = true;
            return;
        }
        if (k == "rot" || k == "hold") { const auto o = me[Identifier (k)]; if (o.isObject()) { set (o, "on", ! json::flag (o, "on")); if (k == "rot") part ("rot", "rot", rotOf); else part ("hold", "hold", holdOf); } return; }
        if (! sw) return;
        set (me, k, ! json::flag (me, k.toRawUTF8(), k == "eqOn"));
        closedDirty = true;
        if (k == "eqOn") { to (uid (me), "eqOn", me["eqOn"]); return; }
        bool solo = false;
        for (int j = 0; j < json::size (list); ++j) solo = solo || json::flag (list[j], "solo");
        for (int j = 0; j < json::size (list); ++j)
        {
            const bool plays = solo ? json::flag (list[j], "solo") : ! json::flag (list[j], "mute"); // solo wins over mute
            const auto s = strips.find (uid (list[j]));
            if (s != strips.end() && plays != json::flag (s->second.p, "on", true)) to (s->first, "on", plays);
        }
        return;
    }

    // a knob in one of the windows
    const double x0 = v / 127.0;
    if (k.length() == 2 && String ("hyrsgp").containsChar (k[0]) && CharacterFunctions::isDigit (k[1]))
    {
        const int n = k[1] - '0'; const auto c = k[0];
        const auto own = me[c == 'h' ? "hc" : c == 'y' ? "dyn" : c == 'r' ? "rot" : c == 's' ? "hold" : "pad"], o = c == 'g' ? own["sh"] : own;
        auto* l = o["v"].getArray();
        if (l == nullptr || n >= l->size()) return;
        double x = x0;
        if (c == 's' && n < 2)
        {
            if (json::flag (o, "auto")) // the loop as it was found is where the knob starts from
            {
                std::shared_ptr<const Sample> best; double far = 1e9;
                for (int j = 0; j < json::size (me["slots"]); ++j)
                    if (const auto q = me["slots"][j]; q.isObject()) if (const auto f = src.find (q["id"].toString()); f != src.end() && f->second.s) if (const double y = std::abs (json::num (q, "rt", 60) - 60); y < far) { far = y; best = f->second.s; }
                l->set (0, best ? best->al[0] : .3); l->set (1, best ? best->al[1] : .8);
                set (o, "auto", false);
            }
            x = n == 0 ? jmin (x, at (o["v"], 1) - .02) : jmax (x, at (o["v"], 0) + .02);
        }
        l->set (n, x);
        if (c == 'h') { set (o, "on", true); if (drum) part ("hc", "hc", highCutOf); }
        else if (c == 'y') { if (drum) part ("dyn", "comp", compOf); }
        else if (c == 'r') part ("rot", "rot", rotOf);
        else if (c == 's') part ("hold", "hold", holdOf);
        else if (c == 'g') { set (o, "on", true); to (uid (me), "sh", glowOf (o)); }
        else if (json::flag (own, "on")) part ("pad", "pad", padOf);
        closedDirty = true;
        return;
    }
    if (k.length() == 3 && k[0] == 'e' && CharacterFunctions::isDigit (k[1]))
    {
        const auto b = item (me["eq"], k[1] - '0');
        if (! b.isObject()) return;
        if (k[2] == 'f') set (b, "f", 20 * std::pow (1000, x0));
        else if (k[2] == 'q') set (b, "q", .3 * std::pow (30, x0));
        else if (k[2] == 'g') set (b, "g", jsRound (((v == 64 ? .5 : x0) * 30 - 15) * 10) / 10);
        else return;
        to (uid (me), "eq", me["eq"].clone()); closedDirty = true;
        return;
    }

    double x = (k == "pan" || k == "tune" || k == "tr") && v == 64 ? .5 : x0;
    if (k == "tr") x = jsRound (x * 24) / 24;
    const char* what = nullptr; double y = x;
    if (k == "fv") { what = "g"; y = faderGain (x); }
    else if (k == "pan") { what = "pan"; y = (x - .5) * 2; }
    else if (k == "f1") what = "f1";
    else if (k == "f2") what = "f2";
    else if (k == "f3") what = "f3";
    else if (k == "atk") what = "atk";
    else if (k == "ring") { what = "ring"; y = x * .3; }
    else if (k == "tr") { what = "tr"; y = jsRound ((x - .5) * 24) + json::whole (closed["st"], "gt"); }
    else if (k == "tune") { what = "tune"; y = jsRound ((x - .5) * 240) / 10; }
    else if (k == "cut") { what = "cut"; y = 20 * std::pow (1000, x); }
    else if (k == "lc") { what = "low"; y = lowCut (x); }
    else if (k == "att") { what = "att"; y = 5 * x * x; }
    else if (k == "rel") { what = "rel"; y = 8 * x * x; }
    else return;
    set (me, k, x);
    closedDirty = true;
    to (uid (me), what, y);
}

//====================================================================================================== projects
var Core::stateVar() const
{
    const var o = object(), files = object();
    Array<var> a;
    const auto add = [&] (const var& id) { const auto i = src.find (id.toString()); if (i != src.end() && own (i->second.path)) set (files, i->first, i->second.path); };
    for (const auto& s : strips)
    {
        const var x = object();
        set (x, "id", s.first); set (x, "p", s.second.p); set (x, "z", s.second.z); set (x, "x", s.second.x);
        a.add (x);
        const auto all = s.second.z["all"];
        for (int i = 0; i < json::size (all); ++i) if (all[i].isObject()) add (all[i]["id"]);
    }
    set (o, "v", 1); set (o, "lay", layInst.load() ? "inst" : "drum"); set (o, "insts", instCount); set (o, "drums", drumCount); set (o, "zones", zones); set (o, "master", masterG); set (o, "fx", fx);
    set (o, "strips", a); set (o, "files", files); set (o, "session", session);
    set (o, "w", width.load()); set (o, "h", height.load()); set (o, "ui", 33);
    return o;
}
void Core::save (MemoryBlock& b) const
{
    String t;
    { const ScopedLock l (lock); t = JSON::toString (stateVar(), true); }
    MemoryOutputStream o (b, false);
    o.write ("GABS", 4);
    GZIPCompressorOutputStream z (o, 6);
    z.write (t.toRawUTF8(), t.getNumBytesAsUTF8());
}
void Core::load (const void* d, int n)
{
    if (n < 5 || std::memcmp (d, "GABS", 4) != 0) return;
    MemoryInputStream m (addBytesToPointer (d, 4), (size_t) n - 4, false);
    GZIPDecompressorInputStream z (m);
    setState (JSON::parse (z.readEntireStreamAsString()));
}
void Core::setState (const var& v)
{
    if (! v.isObject() || ! v["strips"].isArray()) return;
    {
        const ScopedLock l (lock);
        if (auto* p = v["files"].getDynamicObject())
            for (const auto& x : p->getProperties()) { auto& s = source (x.name.toString()); const auto q = x.value.toString(); if (! own (q) || s.path == q) continue; if (s.path.isEmpty()) s.path = q; else if (s.s) s.more.addIfNotAlreadyThere (q); else setPath (x.name.toString(), q); }
        while (! strips.empty()) dropStrip (String (strips.begin()->first));
        closed = var(); closedDirty = false; pressed.clear();
        pageStale = pageHere; pageReady = false; learning = 0; // what the page still sends belongs to what was there before
        session = v["session"].toString(); layInst = v["lay"].toString() == "inst"; instCount = json::whole (v, "insts", 1); drumCount = json::whole (v, "drums"); zones = v["zones"]; readLinks(); readZones();
        // the window of versions before 30 was made for a smaller layout, and before 33 it opened too large in a DAW
        if (json::whole (v, "ui") >= (JUCEApplicationBase::isStandaloneApp() ? 30 : 33)) { width = json::whole (v, "w", width); height = json::whole (v, "h", height); }
        fx = v["fx"]; masterG = jlimit (0.0, 4.0, json::num (v, "master", 1));
        StringArray need;
        for (int i = 0; i < json::size (v["strips"]); ++i)
        {
            const auto x = v["strips"][i];
            const auto id = x["id"].toString();
            if (id.isEmpty()) continue;
            StripM s; s.sid = nextSid++; s.p = x["p"]; s.z = x["z"]; s.x = x["x"];
            uids[s.sid] = id; strips[id] = s;
            for (int j = 0; j < json::size (s.z["all"]); ++j) if (const auto y = s.z["all"][j]; y.isObject() && y["id"].toString().isNotEmpty()) need.addIfNotAlreadyThere (y["id"].toString());
        }
        for (auto& s : src) if (s.second.wanted && ! need.contains (s.first)) unload (s.second); // samples nobody needs any more
        sendAll();
        for (const auto& id : need) ensure (id, {});
    }
    if (reloaded) MessageManager::callAsync ([this, a = std::weak_ptr<bool> (alive)] { if (const auto x = a.lock(); x && *x && reloaded) reloaded(); });
}
} // namespace gab
