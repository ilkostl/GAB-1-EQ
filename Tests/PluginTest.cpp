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
    Host h; h.start(); h.clean(); const auto id = h.file (tone44); check ("a 44.1 kHz file loads", id.length() == 40 && id.containsOnly ("0123456789abcdef"), id);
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
    MemoryBlock b; tone48.loadFileAsData (b); r = var(); h.p.core.addBytes ("dropped thing", b, [&] (const var& v) { r = v; }); wait (400); const auto id = r["id"].toString(); check ("a dropped sample is kept in the app's folder", id.length() == 40 && gab::Core::folder().getChildFile ("Samples/" + id + ".wav").existsAsFile());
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
    { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 30, (uint8) 100), 0); m.addEvent (MidiMessage::noteOff (1, 30), 300); const auto o = h.run (.3, m); check ("a key that is linked to SOLO plays nothing", o.getMagnitude (0, o.getNumSamples()) < 1e-5f); wait (400); const auto s = JSON::parse (h.p.core.getSession())["st"]["inst"][1]; check ("and switches it", (bool) s["solo"] && (bool) s["mute"]); check ("solo wins over mute", (h.run (.3), std::abs (level() - l0) < .3), String (level(), 1)); }
    { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 30, (uint8) 100), 0); h.run (.05, m); wait (400); } cc (23, 0); check ("the master", level() < -100); cc (23, 95); check ("and back", std::abs (level() - l0) < .3, String (level() - l0, 2));
    { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0); m.addEvent (MidiMessage::controllerEvent (1, 64, 127), 10); m.addEvent (MidiMessage::noteOff (1, 60), 2000); const auto o = h.run (.3, m); m.clear(); m.addEvent (MidiMessage::controllerEvent (1, 64, 0), 0); const auto o2 = h.run (.3, m); check ("the pedal holds and lets go", rms (o, 0, .2, .3, h.sr) > .05 && rms (o2, 0, .2, .3, h.sr) < 1e-4); }
    { h.strip ("a", id, ",'ch':3"); const auto o = h.run (.3, h.note (60, 127, 0, 9000, 2)), p = h.run (.3, h.note (60, 127, 0, 9000, 3)); check ("MIDI CH", rms (o, 0, .05, .15, h.sr) < 1e-5 && rms (p, 0, .05, .15, h.sr) > .05); }
    // with the page there, the plugin leaves linked controls to it
    wait (80); Array<var> got; h.p.core.message (json ("{'t':'begin'}")); h.strip ("a", id); h.strip ("b", id, ",'on':false"); h.p.core.toPage = [&] (const String& k, const var& v) { if (k == "midi") for (const auto& x : *v.getArray()) got.add (x); }; h.p.core.message (json ("{'t':'end'}")); const auto before = h.p.core.getSession(); cc (20, 10);
    check ("with the window open, the page gets the message", got.size() == 1 && (int) got[0][0] == 0xb0 && (int) got[0][1] == 20 && (int) got[0][2] == 10 && h.p.core.getSession() == before); h.p.core.toPage = nullptr;
}

// controls of version 28 without the window. What reaches the engine is compared with the sums the page does (push() in ui.js), worked out in JavaScript
static void closedWindow()
{
    Host h; h.start(); h.clean(); const auto id = h.file (loop44); h.strip ("a", id); h.strip ("d", id, "", "", true); h.lay ("inst", 1);
    const String strip = "'fv':0.75,'mute':false,'solo':false,'eqOn':true,'mch':0,'eq':[{'f':90,'g':0,'q':0.7},{'f':350,'g':0,'q':1}],'hc':{'on':false,'v':[0.595,0.25]},'dyn':{'on':false,'v':[0.5,0.5,0.5,1]},'rot':{'r':3,'on':false,'fast':false,'v':[0.37,0.517,0.4695,0.4365,0.8,1],'mode':'A'},'hold':{'on':false,'auto':true,'v':[0.3,0.8,0.6,1,0]},'pad':{'on':false,'v':[0.588,0.651,0.8],'oct':0,'keys':'low','last':5,'no5':false,'sh':{'on':false,'v':[0.5,0.55,0.5,0.5,0,0.436]}},'slots':[{'id':'" + id + "','rt':60}]";
    const String fx = "[{'t':'hall','sync':true,'p':{'hall':[0.7,0.55,0.5,0.75,0,1,0]}},{'t':'delay','sync':false,'p':{'delay':[0.5,0.35,1,0.75,0,0,1]}},{'t':'mod','sync':true,'p':{'mod':[0,0.52,0.5,0.2,1,1]}}]";
    const auto session = [&] (const char* lay) { h.p.core.putSession (JSON::toString (json ("{'lay':'" + String (lay) + "','master':0.75,'fx':" + fx + ",'st':{'bpm':120,'gt':2,'inst':[{'uid':'a'," + strip + "}],'drum':[{'uid':'d'," + strip + "}]}}"))); };
    session ("inst"); h.p.core.message (json ("{'t':'fx','fx':[{'type':'hall'},{'type':'delay'},{'type':'mod'}]}"));
    StringArray l; int n = 20; const char* const ids[] { "0.r0", "0.r3", "0.p0", "0.p2", "0.g1", "0.g5", "0.s4", "0.s1", "0.e1g", "0.e0f", "0.e0q", "x0.decay", "x0.lowcut", "x0.predelay", "x0.highcut", "x2.rate", "x1.time", "0.tr", "0.pad", "0.rotf", "0.pk7", "0.pstop", "d0.fv", "d0.y0", "d0.h0", "0.hold", "0.lc" };
    std::map<String, int> cc; for (const auto* i : ids) { cc[i] = n; l.add ("'" + String (i) + "':{'t':'c','n':" + String (n++) + ",'c':0}"); if (n == 64) ++n; }
    h.p.core.putLinks (json ("{" + l.joinIntoString (",") + "}")); h.p.core.message (json ("{'t':'lay','lay':'inst','n':1,'d':1,'pads':[[21,35,0]]}"));
    const auto turn = [&] (const String& i, int v) { MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, cc[i], v), 5); const auto was = h.p.core.stateJson(); h.run (.02, m); wait (70); for (int k = 0; k < 40 && h.p.core.stateJson() == was; ++k) wait (50); /* a busy machine needs longer */ };
    const auto now = [&] (const String& u) { const auto s = JSON::parse (h.p.core.stateJson()); for (int i = 0; i < s["strips"].size(); ++i) if (s["strips"][i]["id"].toString() == u) return s["strips"][i]["p"]; return var(); };
    const auto is = [&] (const String& what, const var& v, double want) { check (what, std::abs ((double) v - want) <= 1e-9 * jmax (1.0, std::abs (want)), String ((double) v, 9)); };
    turn ("0.r0", 100); turn ("0.r3", 100); is ("closed window: Rotary DRIVE", now ("a")["rot"]["drive"], 0.9169812178136257); is ("the others stay", now ("a")["rot"]["slow"], 0.7999854234722182); is ("RAMP", now ("a")["rot"]["ramp"], 3.6516954952824507);
    turn ("0.g1", 100); turn ("0.g5", 100); is ("Shimmer DECAY", now ("a")["sh"]["t"], 7.712332359115467); is ("Shimmer FADE OUT", now ("a")["sh"]["fo"], 5.477543242923676);
    turn ("0.s4", 100); turn ("0.s1", 100); is ("LOOP SUSTAIN FADE OUT", now ("a")["hold"]["f"], 2.2185334401824717); check ("its loop starts from the one that was found", ! (bool) now ("a")["hold"]["auto"] && (double) now ("a")["hold"]["a"] < .5);
    turn ("0.e1g", 100); turn ("0.e0f", 100); turn ("0.e0q", 100); is ("EQ GAIN", now ("a")["eq"][1]["g"], 8.6); is ("EQ FREQ", now ("a")["eq"][0]["f"], 4605.053924358662); is ("EQ WIDTH", now ("a")["eq"][0]["q"], 4.367258078581426);
    turn ("0.tr", 127); is ("TRANSPOSE adds to the one for all", now ("a")["tr"], 14);
    turn ("0.lc", 100); is ("LOW CUT of a strip", now ("a")["low"], 435.31301572379095);
    for (const auto* i : { "x0.decay", "x0.lowcut", "x0.predelay", "x0.highcut", "x2.rate", "x1.time" }) turn (i, 100);
    const auto f = JSON::parse (h.p.core.stateJson())["fx"]; is ("reverb DECAY", f[0]["decay"], 3.6516954952824507); is ("LOW CUT", f[0]["low"], 435.31301572379095); is ("PRE-DELAY", f[0]["pre"], 0.12400024800049601); is ("HIGH CUT", f[0]["tone"], 0.7420482284898688); is ("modulation RATE", f[2]["rate"], 2.719553142486167); is ("delay TIME", f[1]["time"], 0.5025150700508022);
    turn ("0.rotf", 100); check ("a wheel on Rotary's speed: up is fast", (bool) now ("a")["rot"]["fast"]); turn ("0.rotf", 10); check ("down is slow", ! (bool) now ("a")["rot"]["fast"]);
    const auto press = [&] (const String& i) { turn (i, 127); turn (i, 0); wait (400); }; const auto loud = [&] { const auto o = h.run (1.5); return rms (o, 0, 1.2, 1.5, h.sr); };
    press ("0.pad"); is ("PAD HOLD starts", now ("a")["pad"]["fade"], .1 * std::pow (100, .588)); check ("and sounds", loud() > 1e-3, String (loud(), 4)); check ("with the key it had", (int) h.p.core.pads()["a"] == 5);
    press ("0.pk7"); check ("another key", (int) h.p.core.pads()["a"] == 7); { const auto o = h.run (.1, h.note (24, 100, 5, 900)); for (int k = 0; k < 60 && (int) h.p.core.pads()["a"] != 0; ++k) wait (50); /* a busy machine needs more than a moment */ check ("the low keys choose it too", (int) h.p.core.pads()["a"] == 0, JSON::toString (h.p.core.pads(), true)); }
    press ("0.pstop"); h.run (3); check ("and it ends", loud() < 1e-3 && h.p.core.pads()["a"].isVoid(), String (loud(), 5));
    press ("0.hold"); check ("LOOP SUSTAIN on", (bool) now ("a")["hold"]["on"]);
    turn ("d0.fv", 0); check ("a drum's fader rests in the instrument layout", (double) now ("d")["g"] == 1.0); session ("drum"); h.p.core.message (json ("{'t':'lay','lay':'drum','n':1,'d':1,'pads':[]}")); turn ("d0.fv", 0); check ("and works in its own", (double) now ("d")["g"] == 0.0);
    turn ("d0.y0", 100); is ("dynamics THRESHOLD", now ("d")["comp"]["thr"], -12.755905511811022); turn ("d0.h0", 100); is ("HIGH CUT of a drum", now ("d")["hc"]["f"], 9129.238738206126);
}

// songs run into each other, preset files, devices heard one by one
static void version28()
{
    {
        Host h; h.start(); h.clean(); h.lay ("inst"); const auto id = h.file (tone48), id2 = h.file (loop44); h.strip ("a", id, ",'rel':0.3");
        MidiBuffer on; on.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0); h.run (.3, on);
        Array<var> l; l.add (json ("{'t':'swap','g':1}")); h.p.core.messages (l); h.strip ("a", id2, ",'tr':12"); const auto o = h.run (.3);
        check ("a held note goes on through a change of song", rms (o, 0, .1, .2, h.sr) > .05 && std::abs (pitch (o, h.sr, 2000, 12000) - 480) < .1, String (pitch (o, h.sr, 2000, 12000), 2) + " Hz"); MidiBuffer off; off.addEvent (MidiMessage::noteOff (1, 60), 0); h.run (1.5, off);
        const auto p = h.run (.3, h.note (60, 100, 0, 12000)); check ("and the next one plays the new song", std::abs (pitch (p, h.sr, 2000, 11000) - 882) < .1, String (pitch (p, h.sr, 2000, 11000), 2) + " Hz");
        h.run (.1, on); h.p.core.message (json ("{'t':'panic','all':true}")); check ("PANIC", rms (h.run (.3), 0, .2, .3, h.sr) < 1e-5);
        // Rotary and Shimmer switched on while it plays, and the project opened again with them
        h.strip ("a", id, ",'rot':{'mode':'A','on':true,'fast':true,'drive':0.3,'slow':0.8,'quick':6.7,'ramp':1,'width':0.8,'mix':1},'sh':{'v':0.5,'t':4,'tone':0.5,'mo':0.5,'fi':0,'fo':1.5}"); const auto w = h.run (2, h.note (48, 100, 0, 80000)); check ("Rotary and Shimmer sound", rms (w, 0, 1, 1.5, h.sr) > .02 && w.getMagnitude (0, w.getNumSamples()) < 1.01f, String (rms (w, 0, 1, 1.5, h.sr), 3));
        MemoryBlock b; h.p.getStateInformation (b); Host k; k.start(); k.p.setStateInformation (b.getData(), (int) b.getSize()); for (int i = 0; i < 300 && k.p.core.stillLoading(); ++i) wait (10); const auto z = k.run (2, k.note (48, 100, 0, 80000)); check ("also from a project", std::abs (db (rms (z, 0, 1, 1.5, k.sr) / rms (w, 0, 1, 1.5, h.sr))) < 3, String (rms (z, 0, 1, 1.5, k.sr), 3));
    }
    {   // the window in a DAW: smaller than the app's, also in projects made when it opened too large, and after that as it was left
        const auto size = [] (const String& more) { Host h; h.p.core.loadDefault ("{\"v\":1,\"lay\":\"inst\",\"insts\":1,\"strips\":[]" + more + "}"); return String (h.p.core.width.load()) + " x " + String (h.p.core.height.load()); };
        check ("the window opens small in a DAW", size ({}) == "960 x 600", size ({}));
        check ("also in a project of version 0.3.2", size (",\"w\":1440,\"h\":900,\"ui\":30") == "960 x 600");
        check ("and as it was left from now on", size (",\"w\":1200,\"h\":700,\"ui\":33") == "1200 x 700");
    }
    {   // version 0.1.0 named a sample after its place on the disk
        Host h; h.start(); const auto old = "p0123456789abcdef0123456789abcdef"; const auto q = [] (const File& f) { return JSON::toString (var (f.getFullPathName())); };
        const auto s = JSON::parse ("{\"v\":1,\"lay\":\"inst\",\"insts\":1,\"master\":1,\"fx\":[],\"strips\":[{\"id\":\"a\",\"p\":{\"lay\":\"inst\",\"on\":true,\"g\":1,\"cut\":20000,\"atk\":0.5,\"rel\":0.05,\"mode\":\"single\",\"from\":21,\"to\":108},\"z\":{\"all\":[{\"id\":\"" + String (old) + "\",\"a\":1,\"b\":127,\"lo\":21,\"hi\":108,\"rt\":60,\"lv\":0,\"tn\":0}],\"keys\":[],\"off\":[],\"layers\":[]},\"x\":null}],\"files\":{\"" + String (old) + "\":" + q (tone48) + "},\"session\":\"{}\",\"w\":1140,\"h\":750}");
        h.p.core.loadDefault (JSON::toString (s)); for (int i = 0; i < 300 && h.p.core.stillLoading(); ++i) wait (10); const auto o = h.run (.3, h.note (60, 127, 0, 9000)); check ("a project of version 0.1.0 plays", std::abs (pitch (o, h.sr, 1000, 9000) - 480) < .1);
        const auto answer = [] (const std::function<void (gab::Core::Done)>& f) { var r; bool there = false; f ([&] (const var& v) { r = v; there = true; }); for (int i = 0; i < 500 && ! there; ++i) wait (10); return r; };
        const auto sha = h.file (tone48); auto r = answer ([&] (auto d) { h.p.core.modern ({ var (old) }, d); }); check ("its samples get the name every SoundCrate knows", r[Identifier (old)].toString() == sha);
        const auto pack = folder.getChildFile ("One.scpreset"); const String head = String::fromUTF8 ("{\"name\":\"\xd0\x96\"}"); r = answer ([&] (auto d) { h.p.core.writePack (pack, head, { var (sha), var (h.file (tone44)) }, d); });
        MemoryBlock b, one; pack.loadFileAsData (b); tone48.loadFileAsData (one); const auto n = (int64) head.getNumBytesAsUTF8(); check ("a preset file is written", (int64) (double) r["size"] == 16 + n + tone48.getSize() + tone44.getSize() && (int64) b.getSize() == pack.getSize() && std::memcmp (b.getData(), "SNDCRATE\1\0\0", 11) == 0 && ByteOrder::littleEndianInt (addBytesToPointer (b.getData(), 12)) == (uint32) n && std::memcmp (addBytesToPointer (b.getData(), 16 + n), one.getData(), one.getSize()) == 0, JSON::toString (r, true));
        const auto kept = gab::Core::folder().getChildFile ("Samples"); r = answer ([&] (auto d) { h.p.core.unpack (pack, 16 + n, tone48.getSize(), "0" + sha.substring (1), true, d); }); check ("a sample that is not what its name says is refused", r.toString() == "damaged" && ! kept.getChildFile ("0" + sha.substring (1) + ".wav").exists());
        const auto sha44 = h.file (tone44); r = answer ([&] (auto d) { h.p.core.unpack (pack, 16 + n + tone48.getSize(), tone44.getSize(), sha44, true, d); }); check ("a good one is taken out", r.toString().isEmpty() && kept.getChildFile (sha44 + ".wav").hasIdenticalContentTo (tone44));
        r = answer ([&] (auto d) { h.p.core.writePack (pack, head, { var ("nothere") }, d); }); check ("a file with a missing sample is not written over the good one", r["error"].toString() == "sample" && pack.getSize() == (int64) b.getSize() && ! folder.getChildFile ("One.scpreset.part").exists());
        r = answer ([&] (auto d) { h.p.core.sizes ({ var (sha), var ("nothere") }, d); }); check ("sizes", (double) r[0] == (double) tone48.getSize() && (double) r[1] == -1);
        // version 0.3.0: nothing is copied without a yes
        const auto count = [&] { return gab::Core::folder().getChildFile ("Samples").getNumberOfChildFiles (File::findFiles); };
        const auto tone = folder.getChildFile ("only here.wav"); { MemoryBlock t; tone48.loadFileAsData (t); auto* d = static_cast<char*> (t.getData()); for (size_t i = 100; i < t.getSize(); ++i) if (i % 1000 == 0) d[i] = 0; tone.replaceWithData (t.getData(), t.getSize()); }
        MemoryBlock tb; tone.loadFileAsData (tb); const auto id = gab::Core::shaOf (tb); const auto pack2 = folder.getChildFile ("Two.scpreset"); { FileOutputStream out (pack2); out.write ("SNDCRATE\1\0\0\0\2\0\0\0{}", 18); out.write (tb.getData(), tb.getSize()); }
        const auto had = count();
        Host k; k.start(); k.clean(); k.lay ("inst"); r = answer ([&] (auto d) { k.p.core.unpack (pack2, 18, (int64) tb.getSize(), id, false, d); }); k.strip ("a", id); r = answer ([&] (auto d) { k.p.core.ensure (id, d); });
        check ("a sample plays out of a preset file", r["id"].toString() == id && rms (k.run (.4, k.note (60, 127, 0, 9000)), 0, .1, .3, k.sr) > .01 && count() == had, JSON::toString (r, true).substring (0, 90));
        r = answer ([&] (auto d) { k.p.core.writePack (pack2, "{}", { var (id) }, d); }); check ("that file is not written over", r["error"].toString() == "used" && pack2.getSize() == 18 + (int64) tb.getSize());
        MemoryBlock state; k.p.getStateInformation (state); { Host m; m.p.setStateInformation (state.getData(), (int) state.getSize()); m.start(); for (int i = 0; i < 300 && m.p.core.stillLoading(); ++i) wait (10); check ("and in the project that is opened again", rms (m.run (.4, m.note (60, 127, 0, 9000)), 0, .1, .3, m.sr) > .01); }
        { MemoryBlock w; pack2.loadFileAsData (w); static_cast<char*> (w.getData())[400] ^= 1; pack2.replaceWithData (w.getData(), w.getSize()); Host m; m.p.setStateInformation (state.getData(), (int) state.getSize()); m.start(); r = answer ([&] (auto d) { m.p.core.ensure (id, d); }); check ("a file that was changed since is not taken for the same", ! r["missing"].isVoid(), JSON::toString (r, true)); static_cast<char*> (w.getData())[400] ^= 1; pack2.replaceWithData (w.getData(), w.getSize()); }
        // out of memory only, and then copied after all, into the folder that was chosen
        MemoryBlock mb (tb); static_cast<char*> (mb.getData())[500] ^= 1; const auto idm = gab::Core::shaOf (mb); r = answer ([&] (auto d) { k.p.core.addBytes ("x", mb, d, {}, gab::Core::Keep::memory); });
        check ("a sample from a SoundFont only plays", r["id"].toString() == idm && (double) r["copied"] == 0 && count() == had, JSON::toString (r, true).substring (0, 90)); r = answer ([&] (auto d) { k.p.core.sizes ({ var (idm) }, d); }); check ("its size", (int) r[0] == (int) mb.getSize());
        const auto chosen = folder.getChildFile ("Chosen/SoundCrate Samples"); k.p.core.setCopyFolder (chosen.getFullPathName()); r = answer ([&] (auto d) { k.p.core.keepAll ({ var (id), var (idm), var (sha) }, d); });
        check ("KEEP A COPY takes both in, and leaves files on the disk alone", (int) r["n"] == 2 && (int) r["bad"] == 0 && chosen.getChildFile (id + ".wav").getSize() == (int64) tb.getSize() && chosen.getNumberOfChildFiles (File::findFiles) == 2 && count() == had, JSON::toString (r, true));
        { Host m; m.p.core.setCopyFolder (chosen.getFullPathName()); m.start(); r = answer ([&] (auto d) { m.p.core.ensure (idm, d); }); check ("copies are found by their name", r["id"].toString() == idm); }
        r = answer ([&] (auto d) { k.p.core.addBytes ("x", tb, d, {}, gab::Core::Keep::copy); }); check ("a copy is made once", (double) r["copied"] == 0);
    }
    {
        Host h; h.start(); h.clean(); h.lay ("inst"); h.p.core.useDevices(); h.p.core.putLinks (json ("{'0.fv':{'t':'c','n':20,'c':0}}")); h.p.core.setMuted ({ "Knobs" }); int played = 0; const auto play = [&] (const MidiMessage&) { ++played; };
        h.p.core.fromDevice ("Keys", MidiMessage::noteOn (1, 60, (uint8) 90), play); h.p.core.fromDevice ("Knobs", MidiMessage::noteOn (1, 61, (uint8) 90), play); h.p.core.fromDevice ("Keys", MidiMessage::controllerEvent (1, 20, 90), play); h.p.core.fromDevice ("Keys", MidiMessage::controllerEvent (1, 1, 90), play);
        check ("a controller that is not the keyboard plays no notes", played == 2, String (played)); h.p.core.putLinks (json ("{}"));
    }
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
        if (what < 16) h.strip (uid, r.nextBool() ? id : id2, ",'f1':" + String (r.nextFloat()) + ",'g':" + String (r.nextFloat()) + ",'tr':" + String (r.nextInt (12)) + (r.nextInt (3) == 0 ? ",'rot':{'mode':'A','on':true,'fast':true,'drive':0.3,'slow':0.8,'quick':6.7,'ramp':1,'width':0.8,'mix':1}" : "") + (r.nextInt (6) == 0 ? ",'sh':{'v':0.5,'t':4,'tone':0.5,'mo':0.5,'fi':0,'fo':1.5}" : ""), r.nextBool() ? ",'lm':'loop_continuous'" : "");
        else if (what < 19) h.p.core.message (json ("{'t':'drop','id':'" + uid + "'}"));
        else if (what < 22) h.p.core.message (json ("{'t':'fx','fx':[{'type':'" + String (types[r.nextInt (6)]) + "','level':1,'mode':" + String (r.nextInt (3)) + "},{'type':'" + String (types[r.nextInt (6)]) + "','level':1}]}"));
        else if (what < 24) { h.p.core.message (json ("{'t':'free','id':'" + id2 + "'}")); h.p.core.ensure (id2, {}); }
        else if (what == 24) h.p.setStateInformation (state.getData(), (int) state.getSize());
        else if (what == 25) h.p.core.message (json (r.nextBool() ? "{'t':'panic'}" : "{'t':'panic','all':true}"));
        else if (what == 26) { h.p.core.message (json ("{'t':'swap','g':0.8}")); h.strip (uid, id); h.p.core.message (json ("{'t':'padgo','T':0.5}")); }
        else if (what == 27) { h.strip (uid, id2, ",'pad':{'fade':0.3,'fin':0.2,'lv':0.5,'no5':false},'hold':{'on':true,'auto':true,'a':0.3,'b':0.8,'x':0.6,'m':1,'f':0}"); h.p.core.message (json ("{'t':'pad','id':'" + uid + "','root':" + String (r.nextInt (12)) + ",'oct':0}")); }
        else h.p.core.message (json ("{'t':'on','lay':'inst','n':" + String (40 + r.nextInt (40)) + ",'v':100}"));
        if (moves % 4 == 0) wait (2);
    }
    stop = true; audio.join(); saver.join(); check ("playing on while everything changes", blocks > 100 && std::isfinite (top.load()) && top < 1.01f, String (blocks.load()) + " blocks, " + String (moves) + " changes, highest peak " + String (top.load(), 3));
}

// How much of one core a large preset takes, in blocks of 128 at 48 kHz: 8 instruments with 25 stereo samples each, 10 notes held on all of them,
// then also LOOP SUSTAIN everywhere, Rotary on two and Shimmer on two. usage: SamplerTests load
static void load()
{
    Host h (48000, 128); h.start(); h.clean(); h.lay ("inst", 8); Array<File> f; for (int i = 0; i < 200; ++i) { f.add (folder.getChildFile ("s" + String (i) + ".wav")); wav (f[i], 48000, 100 + i, 5, 2, .1); }
    const auto t0 = Time::getMillisecondCounterHiRes(); StringArray ids; for (const auto& x : f) h.p.core.addFile (x, [&] (const var& r) { ids.add (r["id"].toString()); });
    double worst = 0; while (ids.size() < 200) { wait (1); const auto a = Time::getMillisecondCounterHiRes(); h.run (128 / 48000.0); worst = jmax (worst, Time::getMillisecondCounterHiRes() - a); }
    printf ("200 stereo samples of 5 s loaded in %.1f s, the longest block meanwhile took %.2f of 2.67 ms\n", (Time::getMillisecondCounterHiRes() - t0) / 1000, worst);
    const String hold = ",'hold':{'on':true,'auto':true,'a':0.3,'b':0.8,'x':0.62,'m':1,'f':0}", rot = ",'rot':{'mode':'A','on':true,'fast':true,'drive':0.3,'slow':0.8,'quick':6.7,'ramp':1,'width':0.8,'mix':1}", glow = ",'sh':{'v':0.5,'t':4,'tone':0.5,'mo':0.5,'fi':0.3,'fo':1.5}";
    h.p.core.message (json ("{'t':'fx','fx':[{'type':'hall','level':1,'decay':2},{'type':'delay','level':1},{'type':'mod','level':1}]}"));
    for (int what = 0; what < 4; ++what)
    {
        for (int i = 0; i < 8; ++i)
        {
            String z; for (int k = 0; k < 25; ++k) z << (k ? "," : "") << "{'id':'" << ids[i * 25 + k] << "','a':1,'b':127,'lo':" << 21 + k * 4 << ",'hi':" << 24 + k * 4 << ",'rt':" << 22 + k * 4 << ",'lv':0,'tn':0}";
            h.p.core.message (json ("{'t':'strip','id':'i" + String (i) + "','p':{'lay':'inst','on':true,'g':0.3,'pan':0.1,'f1':0.3,'f2':0.2,'f3':0.1,'out':0,'tune':0,'atk':0.5,'att':0,'rel':0.5,'cut':8000,'poly':true,'choke':'','rr':false,'rrn':4,'ring':0,'mode':'range','from':21,'to':127,'eqOn':true,'eq':[{'f':90,'g':3,'q':0.7},{'f':350,'g':-2,'q':1},{'f':2500,'g':2,'q':1},{'f':9000,'g':3,'q':0.7}]" + (what > 0 ? hold : String()) + (what > 1 && i < 2 ? rot : String()) + (what > 2 && i < 2 ? glow : String()) + "},'z':{'all':[" + z + "],'keys':[],'off':[],'layers':[]},'x':null}"));
        }
        MidiBuffer m; for (int k = 0; k < 10; ++k) m.addEvent (MidiMessage::noteOn (1, 40 + k * 5, (uint8) 90), 0);
        std::vector<double> t; AudioBuffer<float> b (2, 128); for (int i = 0; i < 48000 / 128 * 4; ++i) { const auto a = Time::getHighResolutionTicks(); h.p.processBlock (b, m); m.clear(); t.push_back (Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - a) * 48000 / 128 * 100); if (i % 64 == 0) wait (1); }
        double sum = 0; for (const auto x : t) sum += x; std::sort (t.begin(), t.end());
        printf ("80 notes%s: %.0f %% of one core, 99 of 100 blocks under %.0f %%, the longest %.0f %%\n", what == 0 ? "" : what == 1 ? " with LOOP SUSTAIN" : what == 2 ? ", also Rotary on two" : ", also Shimmer on two", sum / (double) t.size(), t[t.size() * 99 / 100], t.back()); fflush (stdout);
        h.p.core.message (json ("{'t':'panic','all':true}")); h.run (.2);
    }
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
    if (argc > 1 && String (argv[1]) == "load") { load(); folder.deleteRecursively(); return 0; }
    sound(); outputs(); projects(); files(); midi(); closedWindow(); version28(); drumsAndTempo(); stress (argc > 1 ? atof (argv[1]) : 5);
    folder.deleteRecursively(); printf ("%d of %d checks failed\n", bad, done); return bad ? 1 : 0;
}
