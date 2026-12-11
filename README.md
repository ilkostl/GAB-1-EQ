# GAB-1 COMP — Compressor
*Elteko Sound Design*

A plain, mainstream, all-round compressor in the same family as GAB-1 EQ. One clean sound, no modes.

> This branch (`gab-1-comp`) is its own project. GAB-1 EQ lives on `main` and GAB-2 EQ on its own branches; nothing here touches them. GAB-1 COMP has its own plugin IDs, so it loads beside the EQs.

## Controls

| Control | Range | Default |
|---|---|---|
| Threshold | -60 to 0 dB | -18 dB |
| Ratio | 1:1 to 20:1 (4:1 at 12 o'clock) | 4:1 |
| ∞ : 1 | infinite ratio (limiter); Ratio knob dims | off |
| Knee | 0 (hard) to 12 dB (very soft) | 6 dB |
| Attack | 0.1 to 600 ms (always shown in ms) | 10 ms |
| Release | 10 ms to 2 s | 150 ms |
| AUTO (release) | on/off | off |
| Sidechain high-pass | Off, 20 Hz to 2 kHz (200 Hz at 12 o'clock) | Off |
| Sidechain low-pass | 200 Hz to 20 kHz (20 kHz = Off) | Off |
| EXT (sidechain input) | on/off | off |
| LISTEN | on/off | off |
| RESET | everything back to defaults (asks first) | |
| PRESET | name box = list of saved presets; Save, Save as..., Delete | Default |
| LOOK-AHEAD | None, 2, 5, 7, 10 ms | None |
| Makeup | 0 to +48 dB | 0 dB |
| Mix (dry/wet) | 0 to 100 % | 100 % |
| COMP ON / OFF | same switch as the DAW's bypass | on |

- **Knee:** spreads the change from no compression to the full ratio over the knee width, centred on the threshold. At 12 dB, compression starts gently 6 dB below the threshold.
- **Auto release:** adapts to the music. After short peaks it lets go quickly (about 50 ms), so it doesn't pump. Under longer, steady compression it lets go slowly (about 1 s), so sustained material stays smooth. The release knob is dimmed while AUTO is on.
- **Sidechain low-pass:** like the high-pass, only the detector hears it. The two filters push each other so they never get closer than one octave.
- **Times:** Attack always in ms; Release in ms up to 999 ms, then in seconds (1.00 s, 1.50 s...). Type "250", "250 ms" or "0.6 s".
- **∞ : 1:** with LOOK-AHEAD on None, peaks shorter than the attack still get through, so use a fast attack (or some look-ahead) when limiting.
- **LOOK-AHEAD:** the compressor hears the audio a few ms early, so it's already turning down when a loud hit arrives (cleaner peaks, a slightly softer front edge). The audio is delayed by that amount and the plugin tells the DAW, which lines the track up again. Keep it on None while tracking or playing live: then there is no delay at all. Some DAWs only pick up a changed delay after stop/play. Not saved in presets, not automatable.
- **Presets:** click the name box to see the presets in your preset folder and pick one. **Save** writes over the current preset (for a new one it asks for a name and folder, like Save as). **Save as...** asks for a name and folder; that folder becomes your preset folder. **Delete** asks first and sends the file to the Trash / Recycle Bin. The list also has "Open a preset from another folder..." and "Show the presets folder". Default folder: Documents/GAB-1 COMP Presets. Files end in .gabcomp. A preset holds the sound controls; COMP ON and LOOK-AHEAD stay as they are when you load one. The preset name is saved with your DAW session.
- **Sidechain high-pass:** only the detector hears this filter, never your audio. Raise it so kick and bass don't make the whole mix duck.
- **NO SIGNAL:** if EXT is on and nothing has arrived on the sidechain input for about 4 s, EXT turns orange and NO SIGNAL shows in the SIDECHAIN title (routing problem in the DAW, not the plugin).
- **EXT:** the compressor listens to the plugin's sidechain input (another track routed to it in your DAW) instead of its own signal, e.g. a kick ducking a bass. The high-pass works on it too. With nothing routed in, EXT means no compression. Not available in the standalone app.
- **LISTEN:** you hear what the compressor listens to (after the high-pass, own signal or sidechain), handy for setting the filter.
- **Mix:** parallel compression. The dry signal always gets exactly the same delay as the compressed one (none, or the look-ahead), so they are sample-aligned. A test confirms a 50 % mix equals the exact average of dry and wet, sample for sample.
- **Stereo-linked:** both channels always get the same gain, so the stereo image never shifts.

## Display

- **Gain reduction meter (GR):** LED column hanging from the top, yellow, then orange from 6 dB, red from 12 dB, with a square-root scale, so the first few dB have plenty of room. It rises at once and falls back smoothly. A white line holds the peak for 1.5 s, and the number shows the highest reduction of each quarter second, so it's steady enough to read.
- **Gain reduction history:** the last 5 seconds, with the input level shown faintly from the bottom so you can see what triggers it.
- **Transfer curve:** input level vs output level with the knee shaded. The dot shows where the signal is right now.
- **IN / OUT meters:** same as GAB-2 EQ: two pillars (left/right), -48 to +6 dBFS, green, amber from -12 dB, red from -3 dB, 0 dB mark, peak hold.

Opens at 800 x 426 (fonts match GAB-2 EQ at its opening size); drag the corner to make it bigger.

Double-click a knob to reset it, hold Shift while dragging for fine moves, click a value to type one.

## Sound quality

- No clicks or zipper noise: every setting glides smoothly (two-stage smoother). With knobs slammed end to end while playing, click energy stays below -90 dB.
- Ratio 1:1, Mix 0 % and COMP OFF all give back the input exactly.
- Same sound at any buffer size. Zero latency with LOOK-AHEAD on None. Mono and stereo, any sample rate.
- Changing LOOK-AHEAD while playing crossfades, so it doesn't click.

## Getting it

Every push builds Mac (VST3, AU, standalone; Apple Silicon and Intel) and Windows (VST3, standalone) on GitHub, and puts **GAB-1-COMP-Mac.zip** and **GAB-1-COMP-Windows.zip** on the release page for that version. On a Mac, run **Install Downloaded GAB-1 COMP (Mac).command** from the zip (first time: right-click > Open). It copies the plugins into place and clears macOS's download block.

The double-click build scripts (**Build and Install on Mac.command**, **Build and Install on Windows.bat**) work the same way as for GAB-1 EQ.

## Project layout

```
Source/CompMath.h        gain curve, knee, timing, sidechain filter (plain C++)
Source/PluginProcessor.* audio processing and parameters
Source/Displays.*        transfer curve, gain reduction history, meters
Source/PluginEditor.*    window layout and knobs
Source/LookAndFeel.h     colours and knob drawing (shared style with GAB-1 EQ)
Tests/                   accuracy, timing, mix alignment, click and save/restore tests
```

Built with JUCE 8 (downloaded automatically during the build).
