#pragma once
// Everything between the page (or a saved project) and the sound engine: what the strips are set to, the samples and their files,
// kits, MIDI links, and the queue that carries changes to the audio thread. Works the same with the window open or closed.
//
// Threads: `lock` guards everything under "what is set" and "samples" and is never taken by the audio thread. The audio thread and
// whoever else empties the queue hold `engineLock`; the audio thread only ever tries for it.

#include "EngineJson.h"
#include <atomic>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <map>

namespace gab
{
class Core : private juce::Timer
{
public:
    using Done = std::function<void (juce::var)>;

    Core();
    ~Core() override;

    //------------------------------------------------------------------------------------------------ audio
    void prepare (double sampleRate);
    // out: 2 * pairs channels, null where an output is switched off (never the first pair). bpm = 0: the host has no tempo
    void process (float* const* out, int pairs, int n, const juce::MidiBuffer&, double bpm, bool offline);

    //------------------------------------------------------------------------------------------------ the page, message thread only
    void message (const juce::var& m);                  // one of the messages engine.js understands, and lay, learning, begin and end
    void putSession (const juce::String&);              // what the page needs to draw everything again
    juce::String getSession() const { const juce::ScopedLock l (lock); return session; }

    void messages (const juce::Array<juce::var>&);      // several at once: a project saved meanwhile has all of them or none
    juce::var pads() const;                             // the keys of the pads that are held, by strip

    // A sample is known by the SHA-1 of its file, as in the web app (version 0.1.0 used names of its own, which stay valid).
    // loading answers with { id, n, bytes, wv, al, top }, or with { missing: path } or { bad: true }
    void ensure (const juce::String& id, Done);         // a sample that was used before
    void addFile (const juce::File&, Done);
    // where samples without a place on the disk go: own: the app's own folder (small waves the page makes itself), copy: the folder the user
    // chose for copies, memory: nowhere, they only play until the app is closed
    enum class Keep { own, copy, memory };
    void addBytes (const juce::String& name, const juce::MemoryBlock&, Done, const juce::String& as = {}, Keep = Keep::copy);
    void setCopyFolder (const juce::String& path);      // empty: the app's own folder
    void keepAll (const juce::Array<juce::var>& ids, Done);  // what only plays now, from a preset file or from memory, is copied after all. Answers { n, b, bad }
    void relink (const juce::String& id, const juce::File&); // a sample that was missing has been found here
    void sizes (const juce::Array<juce::var>& ids, Done);    // of the files, -1 for a missing one
    void known (Done);                                  // every sample whose file is there
    void shaOf (const juce::File&, Done);
    static juce::String shaOf (const juce::MemoryBlock&);
    void modern (const juce::Array<juce::var>& ids, Done);   // { name of version 0.1.0: SHA-1 }
    void unpack (const juce::File&, juce::int64 from, juce::int64 size, const juce::String& id, bool copy, Done); // out of a preset file, or only played from there. Answers "", "damaged" or "full"
    void writePack (const juce::File& to, const juce::String& head, const juce::Array<juce::var>& ids, Done); // a preset or backup file. Answers { size } or { error }
    void forget (const juce::String& id);               // only a copy in the app's own folder that was made just now
    void background (std::function<void()>);

    static juce::var misc (const juce::String& key);    // io, sets, view and library: small files in the app's folder
    static bool putMisc (const juce::String& key, const juce::var&);

    juce::var kits();
    bool putKit (const juce::var&);
    void deleteKit (const juce::String& key);
    juce::var getLinks();
    void putLinks (const juce::var&);

    // The standalone app hears its keyboards one by one. Notes that are for the instruments go on to `play`
    void fromDevice (const juce::String& device, const juce::MidiMessage&, const std::function<void (const juce::MidiMessage&)>& play);
    void setMuted (const juce::StringArray&);           // devices that do not play notes
    void useDevices() { byDevice = true; }

    std::function<void (const juce::String&, const juce::var&)> toPage; // set while the window is open
    std::function<void()> changed, reloaded;                            // the project has something new to save; another project came in

    //------------------------------------------------------------------------------------------------ projects, any thread
    void save (juce::MemoryBlock&) const;
    void load (const void*, int);
    void loadDefault (const juce::String& json) { setState (juce::JSON::parse (json)); }
    juce::String stateJson() const { const juce::ScopedLock l (lock); return juce::JSON::toString (stateVar()); }

    static juce::File folder();
    int stillLoading() const { return loading.load(); }
    double rate() const { return sr; }
    double tempo() const { return hostBpm; }
    std::atomic<int> width { 1440 }, height { 900 };    // of the window; smaller in a DAW, see Core()

private:
    //------------------------------------------------------------------------------------------------ queue to the audio thread
    struct Cmd
    {
        enum T { sample, unload, strip, drop, fx, master, on, off, hit, slot, slotOff, sus, cc, aft, bend, panic, swap, padGo, pad, wheel } t = panic;
        int id = -1, n = 0, v = 0, ch = 0;
        double x = 0, y = 0;
        bool flag = false;
        std::shared_ptr<const Sample> s;
        std::shared_ptr<Strip> st;
        std::shared_ptr<const StripP> p;
        std::shared_ptr<const ZoneSet> z;
        std::shared_ptr<const SfzX> sfz;
        std::shared_ptr<Shimmer> sh;
        std::shared_ptr<EffectSet> set;
        FxParams f;
    };
    static constexpr uint32_t QN = 4096;
    std::vector<Cmd> q;
    std::atomic<uint32_t> qr { 0 }, qw { 0 };
    void push (Cmd&&);
    void drain();                                       // with engineLock
    void run (Cmd&);
    bool drainMyself();

    // Every object the engine gets is also kept here, and let go here once nobody else has it: the audio thread never frees memory
    std::vector<std::shared_ptr<const void>> keep;
    size_t keepNext = 256;
    template <class X> std::shared_ptr<X> hold (std::shared_ptr<X> p) { if (p) keep.push_back (p); return p; }
    void collect();

    juce::SpinLock engineLock;
    std::unique_ptr<Engine> engine;
    std::atomic<bool> ready { false };                  // there is an engine
    std::atomic<juce::uint32> lastBlock { 0 };
    std::atomic<double> sr { 0 }, hostBpm { 0 };

    //------------------------------------------------------------------------------------------------ and back
    struct Peaks { int n = 0, id[128], voices = 0; float pk[128], master = 0; };
    struct Raw { uint8_t d[3]; int16_t dev; };      // dev: number in devices, -1: from the host
    juce::AbstractFifo peakQ { 16 }, hitQ { 512 }, midiQ { 4096 };
    std::vector<Peaks> peaks { 16 };
    std::vector<Hit> hits { 512 };
    std::vector<Raw> raw { 4096 };
    int sinceReport = 0;
    bool quiet = true;                                  // the page has been told that nothing sounds
    juce::uint32 lastCollect = 0;
    void midi (const juce::MidiMessage&);
    bool forControl (int status, int channel, int n, int v) const; // linked, being learnt, or the key of a pad
    juce::CriticalSection deviceLock;                   // never taken by the audio thread
    juce::StringArray devices, muted;
    std::atomic<bool> byDevice { false };
    void report();
    void timerCallback() override;

    //------------------------------------------------------------------------------------------------ what is set
    mutable juce::CriticalSection lock;
    struct StripM { int sid = 0; bool seen = true, made = false, glow = false; int pad = -1, oct = 0; juce::var p, z, x; }; // made, glow: the engine has its Strip and Shimmer
    std::map<juce::String, StripM> strips;              // by the page's own ids
    std::map<int, juce::String> uids;
    int nextSid = 0;
    juce::var fx, links;
    double masterG = 1;
    juce::String session;
    std::atomic<bool> layInst { false };
    void sendStrip (const juce::String& uid, bool p, bool z, bool x);
    void sendFx();
    void sendAll();
    void dropStrip (const juce::String& uid);
    juce::var stateVar() const;
    void setState (const juce::var&);

    // Controllers that are linked to a knob or button. The page moves what they are linked to while it is there, otherwise control()
    // does. The table lets the audio thread know which ones are not for the instruments. 1: control of an instrument, 2: of master,
    // effects or scenes, 4: of a drum
    std::atomic<uint8_t> linked[2][16][128];
    std::atomic<int> learning { 0 };                    // 1: the page waits for a controller, 2: or a key, 3: links are resting
    int instCount = 1, drumCount = 0;
    std::atomic<juce::uint32> padKeys[128];             // which channels choose the key of a pad with this note
    juce::var zones;                                    // the same as the page says it: [from, to, channel or 0]
    void readZones();
    bool pageHere = false, pageReady = false, pageStale = false; // it has begun; it has sent everything; it still shows another project
    juce::var closed;                                   // the session, opened up, while control() works on it
    std::atomic<bool> closedDirty { false }, linksDirty { false };
    std::map<juce::String, double> pressed;
    void readLinks();
    void control (const Raw&);
    void apply (const juce::String& id, const juce::var& link, int v, bool note);
    void padPress (int inst, int key);
    void applyFx (int slot);
    bool offIsPress (const juce::String& id, const juce::var& link, double at);
    void writeLinks();

    //------------------------------------------------------------------------------------------------ samples
    struct Src
    {
        int slot = -1;                                  // its number in the engine
        juce::String path;                              // see Place in Core.cpp
        juce::StringArray more;                         // other places where it may be
        std::shared_ptr<const Sample> s;
        bool wanted = false, running = false;
        std::vector<Done> waiting;
    };
    std::map<juce::String, Src> src;
    int nextSlot = 0;
    std::atomic<int> loading { 0 }, jobs { 0 };
    std::map<juce::String, juce::String> shas;          // of files read before
    std::map<juce::String, std::shared_ptr<juce::MemoryBlock>> memory; // samples that are kept nowhere else
    juce::String copyFolder;
    juce::CriticalSection ownLock;                      // for the next two. Taken before `lock`, never while it is held
    std::map<juce::String, juce::String> ownFiles;      // what is in the app's own folder and the one for copies
    juce::Time ownSeen[2];
    juce::String ownSeenFolder;
    // Where its file is, or empty. Asks the disk, which can take seconds when a drive is asleep or gone: never on the message thread and
    // never while `lock` is held, or the window would stand still
    juce::String find (const juce::String& id);
    juce::String ownFile (const juce::String& id);
    bool there (const juce::String& path) const;
    juce::int64 bytesOf (const juce::String& path) const;
    std::unique_ptr<juce::InputStream> open (const juce::String& path) const;
    void setPath (const juce::String& id, const juce::String& path); // the one before stays as another place
    juce::File samplesFolder (Keep) const;
    juce::File store (const juce::File& folder, const juce::String& id, const juce::MemoryBlock& head) const;
    std::map<juce::String, Pair> pairs;
    juce::AudioFormatManager formats;
    struct Loader { juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Sampler loader").withNumberOfThreads (juce::jlimit (2, 6, juce::SystemStats::getNumCpus() / 2)) }; };
    juce::SharedResourcePointer<Loader> loader;         // one for all copies of the plugin
    std::atomic<bool> closing { false };
    Src& source (const juce::String& id);
    int slotOf (const juce::String& id) { return id.isEmpty() ? -1 : source (id).slot; }
    void queue (const juce::String& id, Done);
    void loadJob (const juce::String& id);
    HoldParams holdFor (const juce::String& id);
    std::shared_ptr<const Sample> read (const juce::String& id, const juce::String& path, double rate, std::shared_ptr<juce::MemoryBlock> bytes = {});
    std::unique_ptr<juce::InputStream> direct (const juce::String& path) const;
    juce::var meta (const juce::String& id, const Sample&) const;
    void addPairs (ZoneSet&, const juce::var& z);
    void loaded (const juce::String& id);
    void unload (Src&);
    void answer (Done, juce::var);
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Core)
};
} // namespace gab
