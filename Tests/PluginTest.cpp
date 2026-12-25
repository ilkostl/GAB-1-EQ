// Runs the whole plugin without a DAW: notes in, sound out, files, projects, kits, MIDI links, several outputs, tempo.
// usage: SamplerTests [stress seconds]. Everything it writes goes to a folder of its own.
#include "PluginProcessor.h"
#include <cstdio>
#include <thread>

using namespace juce;
static int bad = 0, done = 0;
static void check (const String& what, bool ok, const String& more = {}) { ++done; if (! ok) ++bad; printf ("%s %s%s\n", ok ? "ok  " : "FAIL", what.toRawUTF8(), (more.isEmpty() ? String() : "  (" + more + ")").toRawUTF8()); fflush (stdout); }
static void wait (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static var json (const String& s) { var v; const auto r = JSON::parse (s.replaceCharacter ('\'', '"'), v); if (r.failed()) check ("test data: " + r.getErrorMessage(), false); return v; }

static File folder, tone44, tone48, loop44;
static void wav (const File& f, double sr, double hz, double seconds, int channels, double level, bool loop = false)
{
    f.deleteFile();
    const int n = (int) (sr * seconds); AudioBuffer<float> b (channels, n);
    for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, (float) (level * (c ? .5 : 1) * std::sin (MathConstants<double>::twoPi * hz * i / sr)));
    StringPairArray md; if (loop) { md.set ("NumSampleLoops", "1"); md.set ("Loop0Start", String (n / 2)); md.set ("Loop0End", String (n - 1)); md.set ("Loop0Type", "0"); md.set ("MidiUnityNote", "60"); }
    std::unique_ptr<AudioFormatWriter> w (WavAudioFormat().createWriterFor (new FileOutputStream (f), sr, (unsigned) channels, 24, md, 0)); w->writeFromAudioSampleBuffer (b, 0, n);
}

struct Host : AudioPlayHead
{
    explicit Host (double rate = 48000, int block = 512) : sr (rate), n (block) { p.setPlayHead (this); p.setPlayConfigDetails (0, 2, sr, n); }
    double sr; int n; double bpm = 0; GabSampler p;
    Optional<PositionInfo> getPosition() const override { PositionInfo i; if (bpm > 0) i.setBpm (bpm); return i; }
    void start() { p.setRateAndBufferSizeDetails (sr, n); p.prepareToPlay (sr, n); }
    String file (const File& f) { String id; bool there = false; p.core.addFile (f, [&] (const var& r) { id = r["id"].toString(); there = true; }); for (int i = 0; i < 500 && ! there; ++i) wait (10); return id; }
    // one instrument strip that plays one sample over all keys
    void strip (const String& uid, const String& id, const String& more = "", const String& zone = "", bool drum = false)
    {
        const auto s = "{'id':'" + id + "','a':1,'b':127,'lo':21,'hi':108,'rt':60,'lv':0,'tn':0" + zone + "}";
        p.core.message (json ("{'t':'strip','id':'" + uid + "','p':{'lay':'" + (drum ? "drum" : "inst") + "','on':true,'g':1,'pan':0,'f1':0,'f2':0,'f3':0,'out':0,'tune':0,'atk':0.5,'att':0,'rel':0.05,'cut':20000,'poly':true,'choke':'','rr':false,'rrn':4,'ring':0,'mode':'single','from':21,'to':108,'eqOn':false,'eq':[]" + more + "},'z':{'all':[" + s + "],'keys':[36],'off':[],'layers':" + (drum ? "[{'a':1,'b':127,'s':[{'id':'" + id + "','lv':0,'tn':0}]}]" : "[]") + "},'x':null}"));
    }
    void lay (const String& l, int insts = 1) { p.core.message (json ("{'t':'lay','lay':'" + l + "','n':" + String (insts) + "}")); }
    AudioBuffer<float> run (double seconds, const MidiBuffer& all = {}, int channels = 0)
    {
        const int total = (int) std::ceil (seconds * sr / n) * n, ch = jmax (channels, p.getTotalNumOutputChannels()); AudioBuffer<float> o (ch, total), b (ch, n);
        for (int at = 0; at < total; at += n)
        {
            MidiBuffer m; m.addEvents (all, at, n, -at);
            for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, 7); // what was in the buffer before must not be heard
            p.processBlock (b, m); for (int c = 0; c < ch; ++c) o.copyFrom (c, at, b, c, 0, n);
        }
        return o;
    }
    MidiBuffer note (int k, int v, int from, int to, int ch = 1) const { MidiBuffer m; m.addEvent (MidiMessage::noteOn (ch, k, (uint8) v), from); m.addEvent (MidiMessage::noteOff (ch, k), to); return m; }
    void clean() { p.core.message (json ("{'t':'begin'}")); p.core.message (json ("{'t':'end'}")); p.core.message (json ("{'t':'closed'}")); run (.6); }
};
static double pitch (const AudioBuffer<float>& b, double sr, int from, int to)
{
    // time between the first and the last upward zero crossing
    const auto* d = b.getReadPointer (0); double a = -1, z = -1; int n = 0;
    for (int i = from + 1; i < to; ++i) if (d[i - 1] < 0 && d[i] >= 0) { z = i - d[i] / (d[i] - d[i - 1]); if (a < 0) a = z; else ++n; }
    return n > 0 ? n * sr / (z - a) : 0;
}
static double rms (const AudioBuffer<float>& b, int c, double from, double to, double sr) { return b.getRMSLevel (c, (int) (from * sr), (int) ((to - from) * sr)); }
static double db (double x) { return 20 * std::log10 (x + 1e-12); }

static void sound()
{
    Host h; h.start(); h.clean(); const auto id = h.file (tone44); check ("a 44.1 kHz file loads", id.startsWith ("p"));
    h.strip ("s", id); h.lay ("inst");
    auto o = h.run (1, h.note (60, 127, 1000, 40000)); const double f = pitch (o, h.sr, 10000, 38000);
    check ("it plays at its own pitch at 48 kHz", std::abs (f - 441) < .01, String (f, 4) + " Hz, 441 expected");
    int first = 0; while (first < o.getNumSamples() && std::abs (o.getSample (0, first)) < 1e-5) ++first;
    check ("a note starts on its own sample, not with the block", first >= 1000 && first < 1012, "asked for 1000, first sound at " + String (first));
    check ("nothing sounds before", o.getMagnitude (0, 1000) == 0.0f);
    check ("and it stops", rms (o, 0, .93, 1, h.sr) < 1e-4);
    const double l = rms (o, 0, .3, .7, h.sr), r = rms (o, 1, .3, .7, h.sr); check ("left and right stay apart", std::abs (db (l / r) - 6.02) < .05, String (db (l / r), 2) + " dB, 6.02 expected");
    o = h.run (1, h.note (72, 127, 0, 40000)); check ("an octave up", std::abs (pitch (o, h.sr, 6000, 20000) - 882) < .05);
    for (double sr : { 96000.0, 44100.0 }) { h.sr = sr; h.start(); for (int i = 0; i < 300 && h.p.core.stillLoading(); ++i) wait (10); o = h.run (.5, h.note (60, 127, 0, 40000)); const double g = pitch (o, sr, (int) (.05 * sr), (int) (.4 * sr)); check ("the DAW changes to " + String (sr / 1000) + " kHz", std::abs (g - 441) < .01, String (g, 4) + " Hz"); }
    const auto lo = h.file (loop44); h.strip ("s", lo, "", ",'lm':'loop_continuous'"); o = h.run (3, h.note (60, 127, 0, (int) (2.9 * h.sr))); check ("a loop in a WAV file goes on", rms (o, 0, 2.5, 2.8, h.sr) > .1, String (rms (o, 0, 2.5, 2.8, h.sr), 3));
    h.p.setNonRealtime (true); Host b; b.p.setNonRealtime (true); b.start(); b.clean(); b.strip ("s", "x"); b.p.core.addFile (tone48, [] (const var&) {}); const auto sid = b.file (tone48); b.strip ("s", sid); b.lay ("inst"); b.sr = 88200; b.start();
    o = b.run (.3, b.note (60, 127, 0, 20000)); check ("writing to a file waits for the samples", rms (o, 0, .02, .1, b.sr) > .1);
    b.p.setNonRealtime (false); MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0); b.run (.1, m); m.clear(); m.addEvent (MidiMessage::noteOff (1, 60), 100); { AudioBuffer<float> x (2, 512); b.p.processBlockBypassed (x, m); check ("bypass is silent", x.getMagnitude (0, 512) == 0.0f); } o = b.run (.5); check ("a key let go during bypass does not hang", rms (o, 0, .3, .5, b.sr) < 1e-4);
}

static void outputs()
{
    Host h; auto l = h.p.getBusesLayout(); check ("16 stereo outputs, the first one on", l.outputBuses.size() == 16 && l.getMainOutputChannels() == 2 && l.outputBuses[1].isDisabled());
    l.outputBuses.getReference (1) = AudioChannelSet::stereo(); l.outputBuses.getReference (4) = AudioChannelSet::stereo(); check ("more can be switched on", h.p.setBusesLayout (l) && h.p.getTotalNumOutputChannels() == 6);
    auto mono = l; mono.outputBuses.getReference (0) = AudioChannelSet::mono(); check ("mono is refused", ! h.p.checkBusesLayoutSupported (mono));
    h.start(); h.clean(); h.lay ("inst"); const auto id = h.file (tone48);
    const auto lv = [&] (int out) { h.strip ("s", id, ",'out':" + String (out)); const auto o = h.run (.3, h.note (60, 127, 0, 9000)); String s; for (int c = 0; c < 6; ++c) s << (rms (o, c, .05, .15, h.sr) > .01 ? "1" : "0"); return s; };
    const auto a = lv (0), b = lv (1), c = lv (4), d = lv (7); check ("each strip goes to its output", a == "110000" && b == "001100" && c == "000011", a + " " + b + " " + c); check ("an output that is off falls back to the first", d == "110000", d);
}

static void projects()
{
    MemoryBlock saved; AudioBuffer<float> want;
    {
        Host h; h.start(); h.clean(); h.lay ("inst", 2); h.strip ("a", h.file (tone44), ",'pan':-0.4"); h.strip ("b", h.file (loop44), ",'g':0.3,'tr':7"); h.p.core.message (json ("{'t':'fx','fx':[{'type':'hall','pre':0.02,'size':0.5,'decay':1.5,'tone':0.5,'thin':1,'level':0.8,'low':0}]}")); h.p.core.message (json ("{'t':'master','g':0.7}"));
        h.p.core.width = 1300; h.p.core.putSession (String::fromUTF8 ("{\"hello\":\"\xd0\x98\xd0\xbb\xd0\xba\xd0\xbe\"}")); h.run (.6); want = h.run (1, h.note (64, 90, 200, 30000)); h.p.getStateInformation (saved);
    }
    check ("a project is saved", saved.getSize() > 100, String (saved.getSize()) + " bytes");
    for (int early = 0; early < 2; ++early)
    {
        Host h; if (early) h.start(); h.p.setStateInformation (saved.getData(), (int) saved.getSize()); if (! early) h.start(); for (int i = 0; i < 300 && h.p.core.stillLoading(); ++i) wait (10);
        h.run (.6);
        const auto o = h.run (1, h.note (64, 90, 200, 30000)); double d = 0, pk = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < o.getNumSamples(); ++i) { d = jmax (d, (double) std::abs (o.getSample (c, i) - want.getSample (c, i))); pk = jmax (pk, (double) std::abs (want.getSample (c, i))); }
        check (early ? "and opened again in a running plugin" : "and opened again without the window", d < 1e-4 && pk > .05, "largest difference " + String (d, 8) + ", peak " + String (pk, 3));
        check ("the window gets its state back", h.p.core.getSession() == String::fromUTF8 ("{\"hello\":\"\xd0\x98\xd0\xbb\xd0\xba\xd0\xbe\"}") && h.p.core.width == 1300);
    }
    { Host h; h.start(); for (int n : { 0, 3, 4, 5, 60 }) h.p.setStateInformation (saved.getData(), n); MemoryBlock junk (3000); Random r (1); r.fillBitsRandomly (junk.getData(), junk.getSize()); junk.copyFrom ("GABS", 0, 4); h.p.setStateInformation (junk.getData(), 3000); h.run (.1); check ("a damaged project does no harm", true); }
    {
        const auto moved = folder.getChildFile ("moved.wav"); tone48.copyFileTo (moved); MemoryBlock s; String id; { Host h; h.start(); h.clean(); h.lay ("inst"); id = h.file (moved); h.strip ("a", id); h.p.getStateInformation (s); } moved.deleteFile();
        Host h; h.start(); h.p.setStateInformation (s.getData(), (int) s.getSize()); wait (200); var r; h.p.core.ensure (id, [&] (const var& v) { r = v; }); wait (300); h.run (.1, h.note (60, 99, 0, 100)); check ("a sample that is gone is named", r["missing"].toString() == moved.getFullPathName(), JSON::toString (r, true));
        MemoryBlock again; h.p.getStateInformation (again); tone48.copyFileTo (moved); Host k; k.start(); k.p.setStateInformation (again.getData(), (int) again.getSize()); for (int i = 0; i < 300 && k.p.core.stillLoading(); ++i) wait (10); check ("and plays again once it is back, also from a project saved meanwhile", rms (k.run (.3, k.note (60, 127, 0, 9000)), 0, .05, .15, k.sr) > .1);
    }
}

static void files()
{
    Host h; h.start(); h.clean(); var r; const auto text = folder.getChildFile ("no.wav"); text.replaceWithText ("this is not a sound file, only words");
    h.p.core.addFile (text, [&] (const var& v) { r = v; }); wait (300); check ("a file that is no sound says so", (bool) r["bad"]);
    MemoryBlock b; tone48.loadFileAsData (b); r = var(); h.p.core.addBytes ("dropped thing", b, [&] (const var& v) { r = v; }); wait (400); const auto id = r["id"].toString(); check ("a dropped sample is kept in the app's folder", id.startsWith ("s") && gab::Core::folder().getChildFile ("Samples/" + id + ".wav").existsAsFile());
    { Host k; k.start(); r = var(); k.p.core.ensure (id, [&] (const var& v) { r = v; }); wait (300); check ("and found again by its name", r["id"].toString() == id); }
    const auto kit = json ("{'key':'inst|My: \\\"Piano\\\"/1','lay':'inst','name':'x','data':'{}'}"); kit.getDynamicObject()->setProperty ("data", "{\"strips\":[{\"slots\":[{\"id\":\"" + h.file (tone44) + "\"},null,{\"id\":\"b:kick.h\"}]}]}");
    check ("a preset is saved", h.p.core.putKit (kit)); { Host k; const auto l = k.p.core.kits(); check ("another plugin sees it", l.size() == 1 && l[0]["key"] == kit["key"] && l[0]["data"] == kit["data"]); k.start(); r = var(); k.p.core.ensure (h.file (tone44), [&] (const var& v) { r = v; }); wait (300); check ("with the places of its samples", r["n"].toString().getIntValue() > 1000, JSON::toString (r, true)); }
    h.p.core.deleteKit (kit["key"].toString()); check ("and deleted", h.p.core.kits().size() == 0);
}

static void midi()
{
    Host h; h.start(); h.clean(); const auto id = h.file (tone48); h.strip ("a", id); h.strip ("b", id); h.lay ("inst", 2);
    h.p.core.putSession ("{\"lay\":\"inst\",\"master\":0.75,\"st\":{\"inst\":[{\"uid\":\"a\",\"fv\":0.75,\"mute\":false,\"solo\":false,\"eqOn\":true},{\"uid\":\"b\",\"fv\":0.75,\"mute\":true,\"solo\":false,\"eqOn\":true}],\"drum\":[]}}");
    h.strip ("b", id, ",'on':false"); h.p.core.putLinks (json ("{'0.fv':{'t':'c','n':20,'c':0},'0.mute':{'t':'c','n':21,'c':0},'1.solo':{'t':'n','n':30,'c':0},'0.pan':{'t':'c','n':22,'c':0},'m.fv':{'t':'c','n':23,'c':0},'5.fv':{'t':'c','n':24,'c':0}}"));
    int changes = 0; h.p.core.changed = [&] { ++changes; };
    const auto cc = [&] (int n, int v) { MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, n, v), 5); const int was = changes; h.run (.02, m); for (int i = 0; i < 30 && changes == was; ++i) wait (20); /* a busy machine may take its time */ wait (80); h.run (.1); }; const auto level = [&] (int c = 0) { const auto o = h.run (.3, h.note (60, 127, 0, 9000)); h.run (.3); return db (rms (o, c, .05, .15, h.sr)); };
    const double l0 = level(); cc (20, 0); const double l1 = level(); cc (20, 64); const double l2 = level(); cc (20, 95); const double l3 = level();
    check ("without the window, a linked fader works", l1 < -100 && std::abs (l2 - l0 + (.75 - 64 / 127.0) * 48) < .05 && std::abs (l3 - l0) < .2, String (l0, 2) + ", at 0: " + String (l1, 1) + ", at 64: " + String (l2, 2)); check ("and the project knows", changes > 0 && std::abs ((double) JSON::parse (h.p.core.getSession())["st"]["inst"][0]["fv"] - 95 / 127.0) < 1e-9);
    cc (22, 127); const double right = level (1), left = level (0); check ("a linked PAN", right - left > 100, String (right - left, 1)); cc (22, 64);
    cc (21, 127); check ("a linked MUTE, pressed", level() < -100); cc (21, 0); wait (400); cc (21, 127); check ("pressed again", level() > -40);
    { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 30, (uint8) 100), 0); m.addEvent (MidiMessage::noteOff (1, 30), 300); const auto o = h.run (.3, m); check ("a key that is linked to SOLO plays nothing", o.getMagnitude (0, o.getNumSamples()) < 1e-5f); wait (400); const auto s = JSON::parse (h.p.core.getSession())["st"]["inst"][1]; check ("and switches it", (bool) s["solo"] && (bool) s["mute"]); check ("a muted strip stays silent on solo, the other goes silent", (h.run (.3), level()) < -100); }
    { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 30, (uint8) 100), 0); h.run (.05, m); wait (400); } cc (23, 0); check ("the master", level() < -100); cc (23, 95); check ("and back", std::abs (level() - l0) < .3, String (level() - l0, 2));
    { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0); m.addEvent (MidiMessage::controllerEvent (1, 64, 127), 10); m.addEvent (MidiMessage::noteOff (1, 60), 2000); const auto o = h.run (.3, m); m.clear(); m.addEvent (MidiMessage::controllerEvent (1, 64, 0), 0); const auto o2 = h.run (.3, m); check ("the pedal holds and lets go", rms (o, 0, .2, .3, h.sr) > .05 && rms (o2, 0, .2, .3, h.sr) < 1e-4); }
    { h.strip ("a", id, ",'ch':3"); const auto o = h.run (.3, h.note (60, 127, 0, 9000, 2)), p = h.run (.3, h.note (60, 127, 0, 9000, 3)); check ("MIDI CH", rms (o, 0, .05, .15, h.sr) < 1e-5 && rms (p, 0, .05, .15, h.sr) > .05); }
    // with the page there, the plugin leaves linked controls to it
    wait (80); Array<var> got; h.p.core.message (json ("{'t':'begin'}")); h.strip ("a", id); h.strip ("b", id, ",'on':false"); h.p.core.toPage = [&] (const String& k, const var& v) { if (k == "midi") for (const auto& x : *v.getArray()) got.add (x); }; h.p.core.message (json ("{'t':'end'}")); const auto before = h.p.core.getSession(); cc (20, 10);
    check ("with the window open, the page gets the message", got.size() == 1 && (int) got[0][0] == 0xb0 && (int) got[0][1] == 20 && (int) got[0][2] == 10 && h.p.core.getSession() == before); h.p.core.toPage = nullptr;
}

static void drumsAndTempo()
{
    Host h; h.start(); h.clean(); h.lay ("drum"); h.strip ("d", "b:kick.h", "", "", true); h.p.core.ensure ("b:kick.h", {}); for (int i = 0; i < 300 && h.p.core.stillLoading(); ++i) wait (10); h.run (.05);
    auto o = h.run (.5, h.note (36, 120, 0, 10)); check ("a drum plays to its end", rms (o, 0, .05, .2, h.sr) > .01, String (rms (o, 0, .05, .2, h.sr), 3)); h.run (.5); check ("other keys do not play it", h.run (.3, h.note (37, 120, 0, 10)).getMagnitude (0, 0, 14000) < 1e-5f);
    h.run (1); h.strip ("d", "b:kick.h", ",'f1':1", "", true); h.p.core.message (json ("{'t':'fx','fx':[{'type':'delay','time':0.3,'beats':1,'fb':0,'tone':1,'level':1,'spread':0,'low':0}]}"));
    const auto echo = [&] { h.run (1.5); const auto b = h.run (1.5, h.note (36, 127, 0, 10)); double best = 0; int at = 0; const int n = (int) (.02 * h.sr); for (int lag = (int) (.2 * h.sr); lag < (int) (1.2 * h.sr); ++lag) { double s = 0; for (int i = 0; i < n; ++i) s += (double) b.getSample (0, i) * b.getSample (0, i + lag); if (s > best) { best = s; at = lag; } } return at / h.sr; };
    const double a = echo(); h.bpm = 90; const double b = echo(); h.bpm = 140; const double c = echo(); check ("a delay follows the DAW's tempo", std::abs (a - .3) < .002 && std::abs (b - 60 / 90.0) < .002 && std::abs (c - 60 / 140.0) < .002, String (a, 4) + " s without a tempo, " + String (b, 4) + " at 90, " + String (c, 4) + " at 140");
}

// the audio thread plays without a break while everything else changes
static void stress (double seconds)
{
    Host h (48000, 128); h.start(); h.clean(); h.lay ("inst"); const auto id = h.file (tone44), id2 = h.file (loop44); h.strip ("a", id); MemoryBlock state; h.p.getStateInformation (state);
    std::atomic<bool> stop { false }; std::atomic<int> blocks { 0 }; std::atomic<float> top { 0 };
    std::thread audio ([&] { Random r (5); AudioBuffer<float> b (2, 128); while (! stop) { MidiBuffer m; if (r.nextInt (6) == 0) m.addEvent (MidiMessage::noteOn (1 + r.nextInt (3), 30 + r.nextInt (60), (uint8) (1 + r.nextInt (126))), r.nextInt (128)); if (r.nextInt (6) == 0) m.addEvent (MidiMessage::noteOff (1 + r.nextInt (3), 30 + r.nextInt (60)), r.nextInt (128)); if (r.nextInt (20) == 0) m.addEvent (MidiMessage::controllerEvent (1, r.nextInt (128), r.nextInt (128)), 3); if (r.nextInt (30) == 0) m.addEvent (MidiMessage::pitchWheel (1, r.nextInt (16384)), 9); h.p.processBlock (b, m); top = jmax (top.load(), b.getMagnitude (0, 128)); ++blocks; if (blocks % 8 == 0) std::this_thread::sleep_for (std::chrono::microseconds (300)); } });
    std::thread saver ([&] { while (! stop) { MemoryBlock b; h.p.getStateInformation (b); std::this_thread::sleep_for (std::chrono::milliseconds (7)); } });
    Random r (9); const auto t0 = Time::getMillisecondCounterHiRes(); int moves = 0; const char* const types[] { "room", "hall", "plate", "delay", "sdelay", "mod" };
    while (Time::getMillisecondCounterHiRes() - t0 < seconds * 1000)
    {
        const auto uid = String::charToString ((juce_wchar) ('a' + r.nextInt (5))); const int what = r.nextInt (30); ++moves;
        if (what < 16) h.strip (uid, r.nextBool() ? id : id2, ",'f1':" + String (r.nextFloat()) + ",'g':" + String (r.nextFloat()) + ",'tr':" + String (r.nextInt (12)), r.nextBool() ? ",'lm':'loop_continuous'" : "");
        else if (what < 19) h.p.core.message (json ("{'t':'drop','id':'" + uid + "'}"));
        else if (what < 22) h.p.core.message (json ("{'t':'fx','fx':[{'type':'" + String (types[r.nextInt (6)]) + "','level':1,'mode':" + String (r.nextInt (3)) + "},{'type':'" + String (types[r.nextInt (6)]) + "','level':1}]}"));
        else if (what < 24) { h.p.core.message (json ("{'t':'free','id':'" + id2 + "'}")); h.p.core.ensure (id2, {}); }
        else if (what == 24) h.p.setStateInformation (state.getData(), (int) state.getSize());
        else if (what == 25) h.p.core.message (json ("{'t':'panic'}"));
        else h.p.core.message (json ("{'t':'on','lay':'inst','n':" + String (40 + r.nextInt (40)) + ",'v':100}"));
        if (moves % 4 == 0) wait (2);
    }
    stop = true; audio.join(); saver.join(); check ("playing on while everything changes", blocks > 100 && std::isfinite (top.load()) && top < 1.01f, String (blocks.load()) + " blocks, " + String (moves) + " changes, highest peak " + String (top.load(), 3));
}

int main (int argc, char** argv)
{
    const ScopedJuceInitialiser_GUI init; folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("Sampler test " + String (Time::currentTimeMillis())); folder.createDirectory();
   #if JUCE_WINDOWS
    _putenv_s ("GAB_SAMPLER_FOLDER", folder.getChildFile ("app").getFullPathName().toRawUTF8());
   #else
    setenv ("GAB_SAMPLER_FOLDER", folder.getChildFile ("app").getFullPathName().toRawUTF8(), 1);
   #endif
    tone44 = folder.getChildFile ("tone 44.wav"); tone48 = folder.getChildFile ("tone 48.wav"); loop44 = folder.getChildFile ("loop 44.wav"); wav (tone44, 44100, 441, 2, 2, .5); wav (tone48, 48000, 480, 2, 1, .5); wav (loop44, 44100, 441, 1, 1, .5, true);
    sound(); outputs(); projects(); files(); midi(); drumsAndTempo(); stress (argc > 1 ? atof (argv[1]) : 5);
    folder.deleteRecursively(); printf ("%d of %d checks failed\n", bad, done); return bad ? 1 : 0;
}
