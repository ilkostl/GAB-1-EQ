#pragma once
#include "PluginProcessor.h"
#include <deque>
#include <juce_gui_extra/juce_gui_extra.h>

// What the standalone app adds; empty in a plugin, where the host looks after sound card and MIDI
struct StandaloneLink
{
    std::function<void()> settings;          // opens the audio settings
    std::function<juce::var()> status;       // { ok, lat, ins, mouts }: is there sound, the delay, the MIDI devices that are connected
    std::function<juce::var (const juce::var&)> audio; // changes the sound card ({ type }, { out }, { rate }, { buf }, { panel }) and answers what there is to choose from
    std::function<void (const juce::String&, const juce::MidiMessage&)> midiOut; // to a controller, for its lights
    std::function<void (const juce::String&, const juce::MidiMessage&)> play; // as if it came from this device, for tests
    static StandaloneLink& get() { static StandaloneLink s; return s; }
};

// The window: the web app's own page, talking to Core instead of the browser. The other side of this is UI/host.js
class GabEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit GabEditor (GabSampler&);
    static juce::Rectangle<int> windowSize (int w, int h); // as asked for, as far as the screen allows
    ~GabEditor() override;

    void resized() override;
    void paint (juce::Graphics& g) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray& f, int x, int y) override { fileDragMove (f, x, y); }
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

private:
    using Web = juce::WebBrowserComponent;
    GabSampler& proc;
    gab::Core& core;
    std::unique_ptr<Web> web;
    std::unique_ptr<juce::FileChooser> chooser;
    std::deque<juce::File> files;            // what the page may read: only what was picked or dropped
    std::map<juce::String, juce::MemoryBlock> parts; // samples on their way over from the page
    juce::String lastStatus;
    bool pageOpen = false, shown = false;    // shown: the page covers the window
    juce::uint32 opened = 0;
    struct Dots final : juce::Timer { std::function<void()> f; void timerCallback() override { f(); } } dots;
    bool covered() const { return web != nullptr && ! shown; }
    void uncover();
    juce::File testFolder;
    juce::Array<juce::File> testPick;

    void receive (const juce::var&);
    void call (const juce::String& f, const juce::var& a, gab::Core::Done);
    void emit (const juce::String& kind, const juce::var&);
    std::optional<Web::Resource> resource (const juce::String& path);
    void pick (const juce::String& kind, gab::Core::Done);
    juce::var entry (const juce::File&, const juce::String& rel);
    const juce::File* file (const juce::var& number) const;
    void listLater (const juce::Array<juce::File>&, gab::Core::Done, bool dropped = false);
    void saveWhere (const juce::String& name, const juce::String& ext, gab::Core::Done);
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GabEditor)
};

#if JUCE_MAC
void letDropsThrough (void* nsView); // MacDrops.mm
#endif
