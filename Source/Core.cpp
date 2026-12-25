#include "Core.h"

namespace gab
{
using namespace juce;

static bool isBuiltIn (const String& id) { return id.startsWith ("b:"); }
static var object() { return new DynamicObject(); }
static void set (const var& o, const Identifier& k, const var& v) { if (auto* d = o.getDynamicObject()) d->setProperty (k, v); }

// not for secrets: only to give the same sound the same name
static String hash (const void* data, size_t n)
{
    uint64 a = 0xcbf29ce484222325ull, b = 0x9ae16a3b2f90404full;
    const auto* p = static_cast<const uint8*> (data);
    for (size_t i = 0; i < n; ++i) { a = (a ^ p[i]) * 0x100000001b3ull; b = (b ^ (p[i] + (b >> 29))) * 0x9ddfea08eb382d69ull; }
    return String::toHexString ((int64) a).paddedLeft ('0', 16) + String::toHexString ((int64) b).paddedLeft ('0', 16);
}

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
    formats.registerBasicFormats();
    fx = Array<var>();
    getLinks();
    startTimerHz (40);
}

Core::~Core()
{
    *alive = false;
    stopTimer();
    closing = true;
    while (loading.load() > 0) Thread::sleep (2); // a file that is being read is read to its end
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
        c.s.reset(); c.st.reset(); c.p.reset(); c.z.reset(); c.sfz.reset();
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
        case Cmd::strip:   e.strip (c.id, std::move (c.st), c.p.get(), std::move (c.z), c.flag, std::move (c.sfz)); break;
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
        case Cmd::panic:   e.panic (c.ch); break;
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
    sendAll();
    for (auto& s : src) if (s.second.wanted) queue (s.first, {});
}

void Core::midi (const MidiMessage& m)
{
    const auto* d = m.getRawData();
    const int size = m.getRawDataSize(), s = d[0] & 0xf0, c = d[0] & 15;
    if (size < 2 || size > 3 || s == 0xf0) return;
    const int a = d[1] & 127, b = size > 2 ? d[2] & 127 : 0;
    { const auto w = midiQ.write (1); if (w.blockSize1) raw[(size_t) w.startIndex1] = { { d[0], (uint8_t) a, (uint8_t) b } }; }

    // a controller that is linked to a knob or button moves that and nothing else, and so does one that is just being learnt
    const bool in = layInst.load();
    const int kind = s == 0xb0 && a != 64 && a < 120 ? 0 : s == 0x90 || s == 0x80 ? 1 : -1, learn = learning.load();
    if (kind >= 0)
    {
        const auto k = linked[kind][c][a].load();
        if ((k & 2) || ((k & 1) && in) || (kind == 0 && (learn == 1 || learn == 2)) || (kind == 1 && learn == 2)) return;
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
        if (page) l.add (Array<var> { (int) r.d[0], (int) r.d[1], (int) r.d[2] }); else control (r);
    });
    if (l.size() > 0) toPage ("midi", l);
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
    c.st = hold (std::make_shared<Strip> (s.sid, sr.load()));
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
    else if (t == "panic") go (Cmd::panic);
    else if (t == "lay")
    {
        layInst = c.flag;
        if (instCount != c.n) { instCount = c.n; readLinks(); }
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

static std::shared_ptr<Sample> readFile (AudioFormatManager& formats, const File& f, double rate)
{
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) if (auto in = f.createInputStream()) r.reset (formats.createReaderFor (std::unique_ptr<InputStream> (std::move (in)))); // a wrong ending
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

std::shared_ptr<const Sample> Core::read (const String& id, const String& path, double rate)
{
    const File f (isBuiltIn (id) ? String() : path);
    if (! isBuiltIn (id) && ! f.existsAsFile()) return nullptr;
    const auto key = (isBuiltIn (id) ? id : path + "|" + String (f.getSize()) + "|" + String (f.getLastModificationTime().toMilliseconds())) + "|" + String (rate);
    auto& all = Shared::get();
    std::shared_ptr<const Sample> one;
    { const std::lock_guard<std::mutex> g (all.m); if (const auto i = all.all.find (key); i != all.all.end()) one = i->second.lock(); }
    if (one == nullptr)
    {
        std::shared_ptr<Sample> s;
        if (isBuiltIn (id)) { s = std::make_shared<Sample>(); s->l = builtIn (id.substring (2).toStdString(), rate); } else s = readFile (formats, f, rate);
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

var Core::meta (const String& id, const Sample& s) const { const var o = object(); set (o, "id", id); set (o, "n", s.n); set (o, "bytes", (double) s.bytes()); return o; }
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
void Core::loadJob (const String& id)
{
    for (;;)
    {
        if (closing) { --loading; return; }
        String path; double rate; bool wanted;
        { const ScopedLock l (lock); auto& s = source (id); path = s.path; rate = sr.load(); wanted = s.wanted; }
        std::shared_ptr<const Sample> x;
        if (wanted) { try { x = read (id, path, rate); } catch (const std::exception&) {} } // out of memory, most likely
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
        if (! x) { if (isBuiltIn (id) || File (path).existsAsFile()) set (bad, "bad", true); else set (bad, "missing", path); }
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

void Core::ensure (const String& id, Done d)
{
    {
        const ScopedLock l (lock);
        auto& s = source (id);
        // what is in the app's own folder can be found by its name alone
        if (id.startsWith ("s") && ! File (s.path).existsAsFile())
            if (const auto f = folder().getChildFile ("Samples").findChildFiles (File::findFiles, false, id + ".*"); ! f.isEmpty()) s.path = f[0].getFullPathName();
        if (! isBuiltIn (id) && s.path.isEmpty()) { const var o = object(); set (o, "missing", ""); answer (std::move (d), o); return; }
    }
    queue (id, std::move (d));
}
void Core::addFile (const File& f, Done d)
{
    const auto k = f.getFullPathName() + "|" + String (f.getSize()) + "|" + String (f.getLastModificationTime().toMilliseconds());
    const auto id = "p" + hash (k.toRawUTF8(), k.getNumBytesAsUTF8());
    { const ScopedLock l (lock); source (id).path = f.getFullPathName(); }
    queue (id, std::move (d));
}
// samples that came without a place on the disk (dropped on the page, or taken out of a SoundFont) are kept in the app's own folder
void Core::addBytes (const String& name, const MemoryBlock& b, Done d)
{
    const auto id = "s" + hash (b.getData(), b.getSize());
    const auto tag = b.getSize() > 4 ? String (CharPointer_ASCII (static_cast<const char*> (b.getData())), 4) : String();
    const auto ext = tag == "RIFF" ? String (".wav") : tag == "FORM" ? String (".aif") : tag == "fLaC" ? String (".flac") : tag == "OggS" ? String (".ogg")
                   : name.fromLastOccurrenceOf (".", true, false).retainCharacters (".abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789").substring (0, 8);
    const auto f = folder().getChildFile ("Samples").getChildFile (id + ext);
    if (f.getSize() != (int64) b.getSize() && ! (f.getParentDirectory().createDirectory() && f.replaceWithData (b.getData(), b.getSize())))
    {
        const var o = object(); set (o, "bad", true); set (o, "disk", true);
        answer (std::move (d), o);
        return;
    }
    { const ScopedLock l (lock); source (id).path = f.getFullPathName(); }
    queue (id, std::move (d));
}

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
            for (const auto& x : p->getProperties()) if (auto& s = source (x.name.toString()); s.path.isEmpty()) s.path = x.value.toString();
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
                if (const auto id = list[i]["slots"][j]["id"].toString(); id.isNotEmpty() && ! isBuiltIn (id)) set (files, id, source (id).path);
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
    linkFile().getParentDirectory().createDirectory();
    linkFile().replaceWithText (JSON::toString (v));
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
            const bool master = id.startsWith ("m.");
            // a link to a strip that is not there now leaves its controller to the instruments
            if (c >= 0 && c < 16 && n >= 0 && n < 128 && (master || id.getIntValue() < instCount)) t[k][c][n] = (uint8_t) (t[k][c][n] | (master ? 2 : 1));
        }
    for (int k = 0; k < 2; ++k) for (int c = 0; c < 16; ++c) for (int n = 0; n < 128; ++n) linked[k][c][n] = t[k][c][n];
}
void Core::control (const Raw& r)
{
    const int s = r.d[0] & 0xf0, c = r.d[0] & 15, k = s == 0xb0 && r.d[1] != 64 && r.d[1] < 120 ? 0 : s == 0x90 || s == 0x80 ? 1 : -1;
    if (k < 0 || ! linked[k][c][r.d[1]].load()) return;
    const ScopedLock l (lock);
    if (auto* o = links.getDynamicObject())
        for (const auto& p : NamedValueSet (o->getProperties()))
            if ((p.value["t"].toString() == "n") == (k == 1) && json::whole (p.value, "c") == c && json::whole (p.value, "n") == r.d[1]) apply (p.name.toString(), p.value, s == 0x80 ? 0 : r.d[2], k == 1);
}

static double faderGain (double v) { return v <= .005 ? 0 : std::pow (10, (v >= .75 ? (v - .75) * 24 : v >= .25 ? (v - .75) * 48 : -24 - (.25 - v) * 144) / 20); }

// What the page does when a linked control moves (control() and push() in ui.js), for when there is no window: the new value goes
// into the session, so the window shows it when it opens, and to the engine
void Core::apply (const String& id, const var& link, int v, bool note)
{
    if (! closed.isObject()) closed = JSON::parse (session);
    if (! closed.isObject()) return;
    const auto k = id.fromFirstOccurrenceOf (".", false, false);
    if (id.startsWith ("m."))
    {
        if (k != "fv") return;
        set (closed, "master", v / 127.0); masterG = faderGain (v / 127.0); sendFx(); closedDirty = true;
        return;
    }
    const auto list = closed["st"]["inst"];
    const int i = id.getIntValue();
    if (closed["lay"].toString() != "inst" || i < 0 || i >= json::size (list)) return;
    const auto me = list[i];
    const auto uid = [] (const var& s) { return s["uid"].toString(); };
    const auto to = [this] (const String& u, const char* what, const var& x) { const auto s = strips.find (u); if (s != strips.end() && s->second.p.isObject()) { set (s->second.p, what, x); sendStrip (u, true, false, false); } };

    if (k == "mute" || k == "solo" || k == "eqOn")
    {
        // most buttons send "on" when pressed and "off" when let go; others stay down and send "off" with their next press
        const double t = Time::getMillisecondCounterHiRes(), at = pressed.count (id) ? pressed[id] : -1e9;
        const bool on = v > 0, up = json::flag (link, "up");
        if (on) pressed[id] = t;
        if (! on && (note || up || t - at < 350)) return;
        set (me, k, ! json::flag (me, k.toRawUTF8(), k == "eqOn"));
        closedDirty = true;
        if (k == "eqOn") { to (uid (me), "eqOn", me["eqOn"]); return; }
        bool solo = false;
        for (int j = 0; j < json::size (list); ++j) solo = solo || json::flag (list[j], "solo");
        for (int j = 0; j < json::size (list); ++j)
        {
            const bool plays = ! json::flag (list[j], "mute") && (! solo || json::flag (list[j], "solo"));
            const auto s = strips.find (uid (list[j]));
            if (s != strips.end() && plays != json::flag (s->second.p, "on", true)) to (s->first, "on", plays);
        }
        return;
    }
    double x = (k == "pan" || k == "tune" || k == "tr") && v == 64 ? .5 : v / 127.0;
    if (k == "tr") x = jsRound (x * 24) / 24;
    const char* what = nullptr; double y = x;
    if (k == "fv") { what = "g"; y = faderGain (x); }
    else if (k == "pan") { what = "pan"; y = (x - .5) * 2; }
    else if (k == "f1") what = "f1";
    else if (k == "f2") what = "f2";
    else if (k == "f3") what = "f3";
    else if (k == "tr") { what = "tr"; y = jsRound ((x - .5) * 24); }
    else if (k == "tune") { what = "tune"; y = jsRound ((x - .5) * 240) / 10; }
    else if (k == "cut") { what = "cut"; y = 20 * std::pow (1000, x); }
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
    const auto add = [&] (const var& id) { const auto i = src.find (id.toString()); if (i != src.end() && i->second.path.isNotEmpty()) set (files, i->first, i->second.path); };
    for (const auto& s : strips)
    {
        const var x = object();
        set (x, "id", s.first); set (x, "p", s.second.p); set (x, "z", s.second.z); set (x, "x", s.second.x);
        a.add (x);
        const auto all = s.second.z["all"];
        for (int i = 0; i < json::size (all); ++i) if (all[i].isObject()) add (all[i]["id"]);
    }
    set (o, "v", 1); set (o, "lay", layInst.load() ? "inst" : "drum"); set (o, "insts", instCount); set (o, "master", masterG); set (o, "fx", fx);
    set (o, "strips", a); set (o, "files", files); set (o, "session", session);
    set (o, "w", width.load()); set (o, "h", height.load());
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
            for (const auto& x : p->getProperties()) if (auto& s = source (x.name.toString()); s.path.isEmpty() || ! File (s.path).existsAsFile()) s.path = x.value.toString();
        while (! strips.empty()) dropStrip (String (strips.begin()->first));
        closed = var(); closedDirty = false; pressed.clear();
        pageStale = pageHere; pageReady = false; learning = 0; // what the page still sends belongs to what was there before
        session = v["session"].toString(); layInst = v["lay"].toString() == "inst"; instCount = json::whole (v, "insts", 1); readLinks();
        width = json::whole (v, "w", 1140); height = json::whole (v, "h", 750);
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
