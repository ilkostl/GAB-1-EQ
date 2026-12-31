# GAB-SOUNDCRATE: drum and instrument sampler
*Elteko Sound Design*

A sampler for drums and instruments, as a plugin (AU and VST3) and as an app of its own, for Mac and Windows.

> This branch is its own project. GAB-1 EQ lives on `main`, GAB-1 COMP and GAB-2 EQ on their own branches; nothing here touches them.

## What it does

- **Drum layout:** up to 24 channels with velocity layers, round robin, tune, attack, EQ, dynamics, three effect sends, pan and output.
- **Instrument layout:** up to 16 instruments on one keyboard, each with its own MIDI channel, key range, transpose, cutoff, attack, release, EQ, effects and output.
- **For playing live:** LIVE VIEW with set lists and scenes, smooth changes from one sound to the next, PAD HOLD, SHIMMER, LOOP SUSTAIN and a rotary speaker on every instrument.
- **Loads:** WAV, AIFF, FLAC, MP3 and OGG files (M4A on the Mac), folders of samples, SFZ files and SoundFont (SF2). An SFZ file finds the samples it names by itself.
- **Effects:** three slots, each with a reverb, a delay or modulation (chorus, phaser, flanger). Synced delays follow the DAW's tempo.
- **MIDI LEARN:** right-click any knob, fader or button. In the app, the lights and rings of a controller follow the screen. The links are kept for all projects, and linked controls also work while the window is closed (scenes need it open).
- **Kits and presets:** saved on the disk and offered in every project and in the app. FILES exports them, with or without their samples, and makes backups. The files are the same as the SoundCrate web app's, both ways. Samples that are missing are listed and found again in a folder you choose, even under another name.
- **16 stereo outputs** for DAWs that can use them, and in the app for sound cards that have them.

In a DAW, sound card, sample rate and buffer size are the DAW's. The app has its own settings for them: SETTINGS at the top right.

## Where things are kept

- The project (or the app) remembers the whole session. Samples picked from the disk **stay where they are**, so keep the folders in place.
- **Nothing is copied without a yes.** Samples inside preset files, backups and SoundFonts are only played from there, or copied into a folder that you choose. The question comes once; SETTINGS changes the answer.
- Kits, presets and MIDI links are in the app's folder:
  Mac `~/Library/Application Support/Elteko Sound Design/Sampler`, Windows `%APPDATA%\Elteko Sound Design\Sampler`.

## Getting it

Every push builds everything on GitHub and puts **GAB-SOUNDCRATE-Mac.zip** and **GAB-SOUNDCRATE-Windows.zip** on the release page for that version.

- **Mac:** unzip, then run **Install GAB-SOUNDCRATE (Mac).command** (first time: right-click > Open). It copies the plugins and the app into place and clears macOS's download block. An app of an earlier version stays beside it, with its number in the name. Needs macOS 11 or later.
- **Windows:** unzip, then run **Install GAB-SOUNDCRATE (Windows).bat**. The app needs no installing. Needs Windows 10 or later with WebView2, which Windows 11 always has.

## Not in this version

- Automation of the knobs from the DAW (use MIDI LEARN with a controller)
- Calling up scenes with a pedal while the window is closed
- Lights of a controller when it plays through a DAW

## Changing the name

The visible name is set in one line of `CMakeLists.txt` (`VISIBLE_NAME`). Saved projects and presets do not depend on it.

## Project layout

```
Source/Dsp/, Engine.*, SampleData.*   the sound: filters, compressor, effects, voices (no window, no DAW)
Source/Core.*                         files, kits, projects, MIDI links, and the queue to the audio thread
Source/PluginProcessor.*              the plugin as the DAW sees it
Source/PluginEditor.*, UI/            the window: the web app's page (UI/web, unchanged) and its connection (UI/host.js)
Source/Standalone.cpp                 the app
Tests/                                PluginTest (without a DAW), Parity (against the web app), window.sh and files.sh (the real window)
```

`UI/index.html` is made by `UI/build.py`. Built with JUCE 8 (downloaded automatically during the build).
