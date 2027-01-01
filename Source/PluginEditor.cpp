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
    { const auto r = windowSize (w, h); setSize (r.getWidth(), r.getHeight()); }
    opened = Time::getMillisecondCounter();
    dots.f = [this] { if (Time::getMillisecondCounter() - opened > 12000) uncover(); else repaint(); };
    dots.startTimerHz (25);
    web->goToURL (Web::getResourceProviderRoot());
    startTimer (500);
}
// A web view is white until it has something to show, and that can take seconds. Until the page has drawn itself it stands beside the
// window, in its full size and with one row of points inside, so that it still draws, and the window shows paint()
void GabEditor::uncover()
{
    if (! covered()) return;
    dots.stopTimer(); shown = true;
    web->setBounds (getLocalBounds().withTrimmedBottom (1)); // a new size makes every web view draw all of itself again
    Timer::callAfterDelay (30, [me = SafePointer<GabEditor> (this)] { if (me != nullptr) me->resized(); });
}
Rectangle<int> GabEditor::windowSize (int w, int h)
{
    int mw = 2600, mh = 1800;
    if (const auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay()) { mw = jlimit (760, mw, d->userArea.getWidth() - 10); mh = jlimit (500, mh, d->userArea.getHeight() - 40); }
    return { jlimit (760, mw, w), jlimit (500, mh, h) };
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
    web->setBounds (covered() ? getLocalBounds().translated (getWidth() - 1, 0) : getLocalBounds());
    core.width = getWidth(); core.height = getHeight();
}
void GabEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff0f1013));
    if (web != nullptr)
    {
        if (! covered()) return;
        // until the page is there: its own title (UI/title.png is drawn from the page), and three dots that show something is going on
        const auto b = getLocalBounds().withSizeKeepingCentre (400, 150).toFloat();
        const auto title = ImageCache::getFromMemory (BinaryData::title_png, BinaryData::title_pngSize);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (title, b.withSizeKeepingCentre (360, 360.f * (float) title.getHeight() / (float) title.getWidth()).withY (b.getY()), RectanglePlacement::centred);
        g.setColour (Colour (0xff8b93a3)); g.setFont (FontOptions (13, Font::bold)); g.drawText ("LOADING", b.withTrimmedTop (88).withHeight (20), Justification::centred);
        const double t = Time::getMillisecondCounterHiRes() * .001;
        for (int i = 0; i < 3; ++i) { g.setColour (Colour (0xff4089c6).withAlpha ((float) (.25 + .75 * std::pow (std::max (0.0, std::sin (t * 4 - i * .7)), 2)))); g.fillEllipse (b.getCentreX() - 19 + (float) i * 15, b.getY() + 120, 8, 8); }
        return;
    }
    g.setColour (Colours::white);
    g.setFont (FontOptions (16));
    g.drawFittedText (JucePlugin_Name " needs Microsoft's free WebView2 to show its window.\n\nIt is part of Windows 11 and of most Windows 10 computers. If it is missing, get the \"Evergreen Bootstrapper\" from\ndeveloper.microsoft.com/microsoft-edge/webview2\nand open this window again.\n\nThe sound works without it.", getLocalBounds().reduced (30), Justification::centred, 12);
}

// both ways as one text in plain ASCII: JUCE cuts messages with other letters short on Linux.
// JUCE puts a backslash before every quote and backslash by String::replace, which copies the whole text each time: for a large preset
// that took many seconds, and the window stood still. So these four letters go as ~0 to ~3, and the page turns them back (UI/host.js)
static String light (const String& s)
{
    MemoryOutputStream o ((size_t) s.length() * 5 / 4 + 64);
    for (auto* p = s.toRawUTF8(); *p != 0; ++p)
        switch (*p)
        {
            case '~': o << "~0"; break;
            case '\\': o << "~1"; break;
            case '\'': o << "~2"; break;
            case '"': o << "~3"; break;
            default: o.writeByte (*p);
        }
    return o.toUTF8();
}
void GabEditor::emit (const String& kind, const var& v)
{
    if (web == nullptr) return;
    const auto f = JSON::FormatOptions().withSpacing (JSON::Spacing::none).withEncoding (JSON::Encoding::ascii);
    web->emitEventIfBrowserIsVisible ("gab", light (JSON::toString (obj ({ { "k", kind }, { "v", v } }), f)));
}

// what the page sends: messages for the engine in m, or a question f with the number it wants to be answered under
void GabEditor::receive (const var& text)
{
    const auto v = JSON::parse (text.toString());
    if (const auto* l = v["m"].getArray()) { core.messages (*l); return; }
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
        done (obj ({ { "version", JucePlugin_VersionString }, { "standalone", JUCEApplicationBase::isStandaloneApp() }, { "session", core.getSession() }, { "links", core.getLinks() }, { "kits", core.kits() }, { "rate", core.rate() }, { "pads", core.pads() }, { "folder", gab::Core::folder().getFullPathName() },
                     { "io", gab::Core::misc ("io") }, { "sets", gab::Core::misc ("sets") }, { "view", gab::Core::misc ("view") }, { "library", gab::Core::misc ("library") }, { "copy", gab::Core::misc ("copy") } }));
        core.setCopyFolder (gab::Core::misc ("copy")["dir"].toString());
    }
    else if (f == "shown") { uncover(); done (true); }
    else if (f == "session") { core.putSession (a.toString()); done (true); }
    else if (f == "links") { core.putLinks (a); done (true); }
    else if (f == "kit") done (core.putKit (a));
    else if (f == "delkit") { core.deleteKit (a.toString()); done (true); }
    else if (f == "ensure") core.ensure (a.toString(), done);
    else if (f == "file") { if (const auto* x = file (a)) core.addFile (*x, done); else done (false); }
    else if (f == "misc") { if (a["key"].toString() == "copy") core.setCopyFolder (a["data"]["dir"].toString()); done (StringArray { "io", "sets", "view", "library", "copy" }.contains (a["key"].toString()) && gab::Core::putMisc (a["key"].toString(), a["data"])); }
    else if (f == "keepall" && a.isArray()) core.keepAll (*a.getArray(), done);
    else if (f == "sizes" && a.isArray()) core.sizes (*a.getArray(), done);
    else if (f == "known") core.known (done);
    else if (f == "modern" && a.isArray()) core.modern (*a.getArray(), done);
    else if (f == "sha") { if (const auto* x = file (a)) core.shaOf (*x, done); else done (""); }
    else if (f == "relink") { if (const auto* x = file (a["i"])) core.relink (a["id"].toString(), *x); done (true); }
    else if (f == "forget") { core.forget (a.toString()); done (true); }
    else if (f == "unpack") { if (const auto* x = file (a["i"])) core.unpack (*x, (int64) (double) a["from"], (int64) (double) a["size"], a["id"].toString(), (bool) a["copy"], done); else done ("damaged"); }
    else if (f == "savewhere") saveWhere (a["name"].toString(), a["ext"].toString(), done);
    else if (f == "write") { if (const auto* x = file (a["i"])) core.writePack (*x, a["head"].toString(), a["ids"].isArray() ? *a["ids"].getArray() : Array<var>(), done); else done (false); }
    else if (f == "folder") listLater ({ File (a.toString()) }, done);
    else if (f == "reveal") { const auto d = gab::Core::folder().getChildFile ("Kits"); d.createDirectory(); d.revealToUser(); done (true); }
    else if (f == "muted") { StringArray l; if (a.isArray()) for (const auto& x : *a.getArray()) l.add (x.toString()); core.setMuted (l); done (true); }
    else if (f == "audio") { if (const auto& s = StandaloneLink::get().audio) done (s (a)); else done ({}); }
    else if (f == "midiout" && a["b"].size() == 3) { if (const auto& s = StandaloneLink::get().midiOut) s (a["d"].toString(), MidiMessage ((int) a["b"][0], (int) a["b"][1], (int) a["b"][2])); done (true); }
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
        if (a.hasProperty ("sha")) { done (obj ({ { "sha", gab::Core::shaOf (b) } })); return; }
        core.addBytes (a["name"].toString(), b, done, a["id"].toString(), a["keep"] == "own" ? gab::Core::Keep::own : a["keep"] == "copy" ? gab::Core::Keep::copy : gab::Core::Keep::memory);
    }
    else if (f == "pick") pick (a.toString(), done);
    else if (f == "beside") // files that an SFZ file names, looked for where it says
    {
        Array<var> r;
        if (const auto* sfz = file (a["i"]); sfz != nullptr && a["names"].isArray())
            for (const auto& n : *a["names"].getArray())
                if (const auto x = sfz->getParentDirectory().getChildFile (n.toString().replaceCharacter ('\\', '/')); x.existsAsFile()) r.add (entry (x, n.toString()));
        done (r);
    }
    else if (f == "size") { setSize (jlimit (760, 2600, (int) a["w"]), jlimit (500, 1800, (int) a["h"])); done (true); }
    else if (f == "settings") { if (const auto& s = StandaloneLink::get().settings) s(); done (true); }
    else if (f == "state" && testFolder != File()) done (JSON::parse (core.stateJson()));
    else if (f == "midi" && testFolder != File()) { StandaloneLink::get().play (a.size() > 3 ? a[3].toString() : String(), MidiMessage ((int) a[0], (int) a[1], (int) a[2])); done (true); }
    else if (f == "dropped" && testFolder != File()) { StringArray l; for (const auto& n : *a["files"].getArray()) l.add (testFolder.getChildFile (n.toString()).getFullPathName()); filesDropped (l, a["x"], a["y"]); done (true); }
    else if (f == "picked" && testFolder != File()) { testPick.clear(); for (const auto& n : *a.getArray()) testPick.add (testFolder.getChildFile (n.toString())); done (true); }
    else if (f == "log") { if (testFolder != File()) testFolder.getChildFile ("out.txt").appendText (a.toString() + "\n"); done (true); }
    else done (false);
}

//====================================================================================================== files
var GabEditor::entry (const File& f, const String& rel)
{
    files.push_back (f);
    return obj ({ { "i", (int) files.size() - 1 }, { "name", f.getFileName() }, { "rel", rel }, { "dir", f.getParentDirectory().getFullPathName() }, { "size", (double) f.getSize() } });
}
const File* GabEditor::file (const var& i) const { const int n = i.isVoid() ? -1 : (int) i; return n >= 0 && n < (int) files.size() ? &files[(size_t) n] : nullptr; }

// files, and folders with everything in them, looked through in the background. Bounded, in case somebody picks their whole disk
void GabEditor::listLater (const Array<File>& l, gab::Core::Done done, bool dropped)
{
    struct Found { File f; String rel; };
    core.background ([l, done, dropped, me = SafePointer<GabEditor> (this)]
    {
        auto o = std::make_shared<std::vector<Found>>();
        const auto t = Time::getMillisecondCounter();
        for (const auto& d : l)
        {
            if (! d.isDirectory()) { if (d.existsAsFile()) o->push_back ({ d, dropped ? d.getFileName() : String() }); continue; }
            const auto top = d.getFullPathName().length() + (d.getFullPathName().endsWithChar (File::getSeparatorChar()) ? 0 : 1);
            for (const auto& e : RangedDirectoryIterator (d, true, "*", File::findFiles | File::ignoreHiddenFiles))
            {
                o->push_back ({ e.getFile(), d.getFileName() + "/" + e.getFile().getFullPathName().substring (top).replaceCharacter ('\\', '/') });
                if (o->size() >= 60000 || Time::getMillisecondCounter() - t > 20000) break;
            }
        }
        MessageManager::callAsync ([o, done, me]
        {
            if (me == nullptr) return;
            Array<var> r;
            for (const auto& x : *o) r.add (me->entry (x.f, x.rel));
            done (r);
        });
    });
}
static File lastPlace;
static File place() { return lastPlace.exists() ? lastPlace : File::getSpecialLocation (File::userMusicDirectory); }
void GabEditor::pick (const String& kind, gab::Core::Done done)
{
    const bool whole = kind == "library" || kind == "copydir"; // only which folder, not what is in it
    const auto answer = [me = SafePointer<GabEditor> (this), done, whole] (const Array<File>& l)
    {
        if (me == nullptr) return;
        if (! whole) { me->listLater (l, done); return; }
        Array<var> r;
        for (const auto& f : l) if (f.isDirectory()) r.add (obj ({ { "name", f.getFileName() }, { "path", f.getFullPathName() } }));
        done (r);
    };
    if (testFolder != File()) { answer (testPick); return; } // no window that nobody could close
    const bool dir = whole || kind == "dir" || kind == "sfzdir" || kind == "gapdir";
    const String what = kind == "sfzfile" ? "*.sfz" : kind == "sf2file" ? "*.sf2;*.sf3" : kind.startsWith ("pffile") ? "*" + kind.fromFirstOccurrenceOf (":", false, false) : dir ? "" : kind == "gapfiles" ? "*" : "*.wav;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.ogg;*.m4a";
    chooser = std::make_unique<FileChooser> (kind == "copydir" ? "Choose where the copies of your samples go" : dir ? "Choose a folder" : "Choose", place(), what);
    const bool several = kind == "file" || kind == "multi" || kind == "gapfiles" || kind.startsWith ("pffile");
    chooser->launchAsync (FileBrowserComponent::openMode | (dir ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles) | (several ? FileBrowserComponent::canSelectMultipleItems : 0), [dir, answer] (const FileChooser& c)
    {
        const auto l = c.getResults();
        if (! l.isEmpty()) lastPlace = dir ? l[0] : l[0].getParentDirectory();
        answer (l);
    });
}
// where a preset or backup file goes. Answers { i, name }, or nothing when the window was closed
void GabEditor::saveWhere (const String& name, const String& ext, gab::Core::Done done)
{
    const auto answer = [me = SafePointer<GabEditor> (this), done, ext] (const Array<File>& l)
    {
        if (me == nullptr) return;
        if (l.isEmpty() || l[0] == File()) { done ({}); return; }
        const auto f = l[0].hasFileExtension (ext) ? l[0] : l[0].getSiblingFile (l[0].getFileName() + ext);
        me->files.push_back (f);
        done (obj ({ { "i", (int) me->files.size() - 1 }, { "name", f.getFileName() } }));
    };
    if (testFolder != File()) { answer (testPick); return; }
    static File last;
    chooser = std::make_unique<FileChooser> ("Save", (last.isDirectory() ? last : File::getSpecialLocation (File::userDocumentsDirectory)).getChildFile (name + ext), "*" + ext);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [answer] (const FileChooser& c)
    {
        if (! c.getResults().isEmpty()) last = c.getResult().getParentDirectory();
        answer (c.getResults());
    });
}

void GabEditor::fileDragMove (const StringArray&, int x, int y) { emit ("drag", obj ({ { "x", x }, { "y", y } })); }
void GabEditor::fileDragExit (const StringArray&) { emit ("drag", {}); }
void GabEditor::filesDropped (const StringArray& l, int x, int y)
{
    Array<File> f;
    for (const auto& p : l) f.add (File (p));
    listLater (f, [me = SafePointer<GabEditor> (this), x, y] (const var& r) { if (me != nullptr) me->emit ("drop", obj ({ { "x", x }, { "y", y }, { "files", r } })); }, true);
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
s = obj ({ { "host", name }, { "khz", core.rate() > 0 ? String (core.rate() / 1000, core.rate() == std::floor (core.rate() / 1000) * 1000 ? 0 : 1) + " kHz" : String() } });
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
