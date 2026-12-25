#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

static var obj (std::initializer_list<std::pair<const char*, var>> l) { auto* o = new DynamicObject(); for (const auto& p : l) o->setProperty (p.first, p.second); return o; }

GabEditor::GabEditor (GabSampler& p) : AudioProcessorEditor (p), proc (p), core (p.core)
{
    if (JUCEApplicationBase::isStandaloneApp()) if (const auto t = SystemStats::getEnvironmentVariable ("GAB_SAMPLER_TEST", {}); t.isNotEmpty()) testFolder = File (t);

    const SafePointer<GabEditor> me (this);
    auto o = Web::Options{}
                 .withNativeIntegrationEnabled()
                 .withKeepPageLoadedWhenBrowserIsHidden()
                 .withEventListener ("gab", [me] (const var& v) { if (me != nullptr) me->receive (v); })
                 .withResourceProvider ([me] (const String& u) { return me != nullptr ? me->resource (u) : std::nullopt; })
                 .withBackend (Web::Options::Backend::webview2)
                 .withWinWebView2Options (Web::Options::WinWebView2{}
                                              .withUserDataFolder (File::getSpecialLocation (File::tempDirectory).getChildFile ("Elteko Sampler WebView"))
                                              .withStatusBarDisabled()
                                              .withBackgroundColour (Colour (0xff0f1013)));
   #if JUCE_WINDOWS
    if (! Web::areOptionsSupported (o)) { setSize (700, 300); return; } // paint() says what is missing
   #endif
    web = std::make_unique<Web> (o);
    addAndMakeVisible (*web);
    core.toPage = [this] (const String& k, const var& v) { emit (k, v); };
    core.reloaded = [this] { emit ("reload", {}); };

    const int w = core.width, h = core.height; // resized() overwrites them
    setResizable (true, false);
    setResizeLimits (760, 500, 2600, 1800);
    setSize (jlimit (760, 2600, w), jlimit (500, 1800, h));
    web->goToURL (Web::getResourceProviderRoot());
    startTimer (500);
}
GabEditor::~GabEditor()
{
    core.toPage = nullptr;
    core.reloaded = nullptr;
    core.message (obj ({ { "t", "closed" } }));
}

void GabEditor::resized()
{
    if (web == nullptr) return;
    web->setBounds (getLocalBounds());
    core.width = getWidth(); core.height = getHeight();
}
void GabEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff0f1013));
    if (web != nullptr) return;
    g.setColour (Colours::white);
    g.setFont (FontOptions (16));
    g.drawFittedText (JucePlugin_Name " needs Microsoft's free WebView2 to show its window.\n\nIt is part of Windows 11 and of most Windows 10 computers. If it is missing, get the \"Evergreen Bootstrapper\" from\ndeveloper.microsoft.com/microsoft-edge/webview2\nand open this window again.\n\nThe sound works without it.", getLocalBounds().reduced (30), Justification::centred, 12);
}

// both ways as one text in plain ASCII: JUCE cuts messages with other letters short on Linux
void GabEditor::emit (const String& kind, const var& v)
{
    if (web == nullptr) return;
    const auto f = JSON::FormatOptions().withSpacing (JSON::Spacing::none).withEncoding (JSON::Encoding::ascii);
    web->emitEventIfBrowserIsVisible ("gab", JSON::toString (obj ({ { "k", kind }, { "v", v } }), f));
}

// what the page sends: messages for the engine in m, or a question f with the number it wants to be answered under
void GabEditor::receive (const var& text)
{
    const auto v = JSON::parse (text.toString());
    if (const auto* l = v["m"].getArray()) { for (const auto& m : *l) core.message (m); return; }
    const auto id = v["i"];
    call (v["f"].toString(), v["a"], [me = SafePointer<GabEditor> (this), id] (const var& r) { if (me != nullptr) me->emit ("done", obj ({ { "i", id }, { "r", r } })); });
}

void GabEditor::call (const String& f, const var& a, gab::Core::Done done)
{
    if (f == "hello")
    {
        lastStatus.clear();
        pageOpen = true;
       #if JUCE_MAC
        if (auto* p = getPeer()) letDropsThrough (p->getNativeHandle());
       #endif
        done (obj ({ { "version", JucePlugin_VersionString }, { "standalone", JUCEApplicationBase::isStandaloneApp() }, { "session", core.getSession() }, { "links", core.getLinks() }, { "kits", core.kits() }, { "rate", core.rate() } }));
    }
    else if (f == "session") { core.putSession (a.toString()); done (true); }
    else if (f == "links") { core.putLinks (a); done (true); }
    else if (f == "kit") done (core.putKit (a));
    else if (f == "delkit") { core.deleteKit (a.toString()); done (true); }
    else if (f == "ensure") core.ensure (a.toString(), done);
    else if (f == "file") { const int i = a; if (i >= 0 && i < (int) files.size()) core.addFile (files[(size_t) i], done); else done (false); }
    else if (f == "part") // a piece of a sample, in base64
    {
        auto& b = parts[a["key"].toString()];
        MemoryOutputStream o (b, true);
        done (Base64::convertFromBase64 (o, a["data"].toString()));
    }
    else if (f == "whole")
    {
        const auto i = parts.find (a["key"].toString());
        if (i == parts.end()) { done (false); return; }
        const auto b = std::move (i->second);
        parts.erase (i);
        core.addBytes (a["name"].toString(), b, done);
    }
    else if (f == "pick") pick (a.toString(), done);
    else if (f == "beside") // files that an SFZ file names, looked for where it says
    {
        Array<var> r;
        const int i = a["i"];
        if (i >= 0 && i < (int) files.size())
            for (const auto& n : *a["names"].getArray())
                if (const auto x = files[(size_t) i].getParentDirectory().getChildFile (n.toString().replaceCharacter ('\\', '/')); x.existsAsFile()) r.add (entry (x, n.toString()));
        done (r);
    }
    else if (f == "size") { setSize (jlimit (760, 2600, (int) a["w"]), jlimit (500, 1800, (int) a["h"])); done (true); }
    else if (f == "settings") { if (const auto& s = StandaloneLink::get().settings) s(); done (true); }
    else if (f == "state" && testFolder != File()) done (JSON::parse (core.stateJson()));
    else if (f == "midi" && testFolder != File()) { StandaloneLink::get().play (MidiMessage ((int) a[0], (int) a[1], (int) a[2])); done (true); }
    else if (f == "dropped" && testFolder != File()) { StringArray l; for (const auto& n : *a["files"].getArray()) l.add (testFolder.getChildFile (n.toString()).getFullPathName()); filesDropped (l, a["x"], a["y"]); done (true); }
    else if (f == "picked" && testFolder != File()) { testPick.clear(); for (const auto& n : *a.getArray()) testPick.add (testFolder.getChildFile (n.toString())); done (true); }
    else if (f == "log") { if (testFolder != File()) testFolder.getChildFile ("out.txt").appendText (a.toString() + "\n"); done (true); }
    else done (false);
}

//====================================================================================================== files
var GabEditor::entry (const File& f, const String& rel)
{
    files.push_back (f);
    return obj ({ { "i", (int) files.size() - 1 }, { "name", f.getFileName() }, { "rel", rel }, { "size", (double) f.getSize() } });
}
// a folder with everything in it. Bounded, in case somebody picks their whole disk
void GabEditor::list (const File& d, Array<var>& l)
{
    const auto t = Time::getMillisecondCounter();
    for (const auto& e : RangedDirectoryIterator (d, true, "*", File::findFiles | File::ignoreHiddenFiles))
    {
        l.add (entry (e.getFile(), d.getFileName() + "/" + e.getFile().getRelativePathFrom (d).replaceCharacter ('\\', '/')));
        if (l.size() >= 30000 || Time::getMillisecondCounter() - t > 8000) break;
    }
}
void GabEditor::pick (const String& kind, gab::Core::Done done)
{
    static File last;
    const auto answer = [this, done] (const Array<File>& l)
    {
        Array<var> r;
        for (const auto& f : l) if (f.isDirectory()) list (f, r); else if (f.existsAsFile()) r.add (entry (f, {}));
        done (r);
    };
    if (testFolder != File()) { answer (testPick); return; } // no window that nobody could close
    const bool dir = kind == "dir" || kind == "sfzdir";
    const String what = kind == "sfzfile" ? "*.sfz" : kind == "sf2file" ? "*.sf2;*.sf3" : dir ? "" : "*.wav;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.ogg;*.m4a";
    chooser = std::make_unique<FileChooser> (dir ? "Choose a folder" : "Choose", last.exists() ? last : File::getSpecialLocation (File::userMusicDirectory), what);
    const int choose = FileBrowserComponent::openMode | (dir ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles) | (kind == "file" || kind == "multi" ? FileBrowserComponent::canSelectMultipleItems : 0);
    chooser->launchAsync (choose, [me = SafePointer<GabEditor> (this), dir, answer] (const FileChooser& c)
    {
        if (me == nullptr) return;
        const auto l = c.getResults();
        if (! l.isEmpty()) last = dir ? l[0] : l[0].getParentDirectory();
        answer (l);
    });
}

void GabEditor::fileDragMove (const StringArray&, int x, int y) { emit ("drag", obj ({ { "x", x }, { "y", y } })); }
void GabEditor::fileDragExit (const StringArray&) { emit ("drag", {}); }
void GabEditor::filesDropped (const StringArray& l, int x, int y)
{
    Array<var> r;
    for (const auto& p : l) { const File f (p); if (f.isDirectory()) list (f, r); else if (f.existsAsFile()) r.add (entry (f, f.getFileName())); }
    emit ("drop", obj ({ { "x", x }, { "y", y }, { "files", r } }));
}

// the page itself, and pieces of the files that were picked: /f/number/from/length
std::optional<GabEditor::Web::Resource> GabEditor::resource (const String& path)
{
    const auto make = [] (const void* d, size_t n, const String& type) { const auto* b = static_cast<const std::byte*> (d); return Web::Resource { std::vector<std::byte> (b, b + n), type }; };
    const auto p = StringArray::fromTokens (path.upToFirstOccurrenceOf ("?", false, false), "/", {});
    if (path == "/" || path == "/index.html" || path.isEmpty()) return make (BinaryData::index_html, (size_t) BinaryData::index_htmlSize, "text/html");
    if (p.size() == 5 && p[1] == "f")
    {
        const int i = p[2].getIntValue(); const auto from = p[3].getLargeIntValue(), n = p[4].getLargeIntValue();
        if (i < 0 || i >= (int) files.size() || from < 0 || n < 0 || n > 0x7fffffff) return std::nullopt;
        FileInputStream in (files[(size_t) i]);
        MemoryBlock b;
        if (! in.openedOk() || ! in.setPosition (from)) return std::nullopt;
        in.readIntoMemoryBlock (b, (ssize_t) n);
        return make (b.getData(), b.getSize(), "application/octet-stream");
    }
    return std::nullopt;
}

//====================================================================================================== the line at the bottom
void GabEditor::timerCallback()
{
    var s;
    if (const auto& f = StandaloneLink::get().status) s = f();
    else
    {
        const auto host = String (PluginHostType().getHostDescription());
        const auto name = host == "Unknown" ? String ("the host") : host;
        s = obj ({ { "snd", "Sound through " + name + (core.rate() > 0 ? ", " + String (core.rate() / 1000, core.rate() == std::floor (core.rate() / 1000) * 1000 ? 0 : 1) + " kHz" : String()) }, { "sc", "ok" }, { "midi", "MIDI from " + name }, { "mc", "ok" }, { "mt", "Sound card, buffer size and MIDI keyboards are set in " + name } });
    }
    Array<var> outs;
    for (int i = 0; i < proc.getBusCount (false); ++i) if (i == 0 || proc.getBus (false, i)->isEnabled()) outs.add (i);
    s.getDynamicObject()->setProperty ("bpm", core.tempo());
    s.getDynamicObject()->setProperty ("rate", core.rate());
    s.getDynamicObject()->setProperty ("outs", outs);
    s.getDynamicObject()->setProperty ("loading", core.stillLoading());
    const auto t = JSON::toString (s, true);
    if (t != lastStatus) { lastStatus = t; emit ("status", s); }
    if (testFolder != File() && pageOpen) // a test of the finished app: see Tests/window.sh
        if (const auto f = testFolder.getChildFile ("run.js"); f.existsAsFile() && web != nullptr) { const auto js = f.loadFileAsString(); f.deleteFile(); web->evaluateJavascript (js); }
}
