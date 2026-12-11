# GAB-2 EQ — Parametric EQ with Analog and Tube colour

> **GAB-2 EQ (2.4.0, branch `gab-2-eq-v2`)**, formerly GAB-2 EQ Beta (same plugin, same IDs, so sessions that used the Beta keep working).
> Changes from 2.0: the colour circuit runs twice instead of three times; the bass (below ~150 Hz) stays out of the
> circuits, so loud bass no longer crackles or muddies the low mids; a gentler Intensity range; Analog leads with the
> 2nd harmonic (the 3rd only rises when pushed hard); milder hidden tone curves; and the graph shows every band's own
> curve as a thin line. Beta 2.2: a warmer, mostly-2nd-harmonic colour (the 3rd stays low until Intensity ~75),
> tone curves +15%, a slightly stronger main-curve fill, thinner band lines, no dotted lines. Beta 2.3: curve lines that grow with the window, a gentler Tube top, and Analog with less 800-1400 Hz and its presence moved up to 5 kHz. 2.4: presets (Save, Save as, Delete, as in GAB-1 COMP), a new header layout, and "Beta" dropped from the name.
*Elteko Sound Design*

GAB-2 EQ is GAB-1 EQ 1.4 plus a **Mode** selector and an **Intensity** knob. It installs beside GAB-1 EQ as its own plugin; GAB-1 EQ is untouched.

A clean, simple parametric EQ: low cut, five bell bands, high cut and an output level, with a curve display you can grab and drag.

- **Low cut / high cut:** frequency, Q (0.71 = flat Butterworth, higher adds a resonant bump), and a 4-position slope knob: 6, 12, 18 or 24 dB/oct
- **Bands 1–5 (bell):** frequency 20 Hz–20 kHz, gain ±18 dB, Q 0.1–18
- **Shelves:** band 1 can switch to a low shelf and band 5 to a high shelf, using the small shape button beside the band name. A shelf lifts or lowers everything beyond its frequency, like a bass or treble control. The frequency is the shelf's midpoint. Q 0.71 gives a smooth shelf, and higher Q adds a small bump at the corner, like classic console EQs.
- **Input / Output:** ±24 dB
- **IMPACT:** scales all five bands together, in proportion. At 0% (12 o'clock) you get your settings as made. +100% doubles every boost and cut, -100% is flat, and -200% is the exact mirror image (boosts become cuts and cuts become boosts). Your band settings never change, so returning to 0% always restores them. A band's final gain (GAIN × IMPACT) never goes beyond ±24 dB.
- **EQ on/off:** a header button for quick before/after comparison. It's the same switch as your DAW's bypass, both ways (VST3; in Studio One / Studio Pro the AU version can't move the DAW's button, so use the VST3 there).
- **On/off per band:** click a band's name panel. It shows the band's colour when on and turns grey when off.
- **Display range:** ±6, ±12 (default), ±18 or ±24 dB. This only changes the graph, never the GAIN range: a curve beyond the range is simply cut off at the graph edge. The more you zoom in, the finer node dragging becomes (±6 dB is 4× finer than ±24 dB). It's saved with your session.
- **Spectrum analyzer** behind the curve, showing the audio after the EQ
- **Window:** resizable from 70% to 180% of 1100 × 780; a new window opens at 886 × 628 (the smallest size, 15% wider). Below 100% everything shrinks with the window; above it the knobs grow at half the rate.
- **Starts flat:** a new GAB-2 opens with all band gains at 0 dB, Low Cut and High Cut off, Digital mode and Intensity at 0. **RESET** (in the header, asks first) brings everything back to that.
- **INPUT / IMPACT / OUTPUT** on the right, with a left / right level meter beside them; **IN** / **OUT** below it choose whether it shows the level going into the EQ (after INPUT) or leaving GAB-2.
- **Formats:** VST3 and AU on Mac (Apple Silicon and Intel), VST3 on Windows, plus a standalone app
- Mono and stereo, any sample rate. Latency: 24 samples (0.5 ms at 48 kHz) in every mode, reported to your DAW so it lines everything up automatically

## Mode and Intensity

Placed after the EQ and before the output level.

- **Digital:** the EQ exactly as in GAB-1 EQ 1.4 (verified bit for bit, 24 samples later). Intensity is greyed out.
- **Analog:** in the spirit of a Neve 1073-style channel (transformer-coupled, class A):
  - a class A stage adds smooth 2nd and 3rd harmonics that rise with level;
  - the transformer core saturates from the bass (below about 100 Hz it distorts 2–4× more than in the mids), but can never take away more than 2.5 dB of bass however hard it is hit;
  - a gentle softening of the very top, and DC blocking.
- **Tube:** 12AX7-style valve stage, mostly soft 2nd harmonic (same voicing and drive as before).
- **Intensity** works like input drive: 0 adds nothing, low is subtle, high is thick and warm. At 100 the circuit runs three times in a row, so one instance sounds like three instances of GAB-2 1.1 at 100 stacked on a track (verified in the tests on a voice-like signal). 50 is about one and a half.
- **Hidden tone curve:** each mode also has a gentle, fixed tone curve that is never shown in the graph and never touches your five bands. Tube: bells at 134 Hz (+2.6 dB, Q 1.10) and 466 Hz (+2.6 dB, Q 0.92) and a high shelf at 2.04 kHz (+2.6 dB, Q 1.32). Analog: a low shelf at 80 Hz (+2 dB, Q 0.70), bells at 220 Hz (+1.5 dB, Q 0.80) and 3.2 kHz (+1.5 dB, Q 1.00) and a high shelf at 12 kHz (+2 dB, Q 0.70). Those are the values at Intensity 50; at 100 every gain is doubled, at 0 the curve is gone, and it glides smoothly in between. A level trim goes with it, calibrated so the loudness of voice and mixes stays within 0.5 dB (K-weighted, as in LUFS) at every Intensity: about -2.1 dB at 50 on Tube and -1.0 dB on Analog.
- **Drive protector:** on very hot material (above about -7 dBFS) the drive is eased back slowly, so mastered songs and big low boosts saturate instead of crackling. Normal voice and mix levels are not affected.
- The music itself is only delayed, never filtered. The colour (harmonics and compression) is computed 4× oversampled, so it makes no audible aliasing, and arrives exactly in step with the music. Left and right are processed identically.
- The output is level matched, so a mode never sounds "better" just by being louder.
- Built to hold together on mastered material near 0 dBFS with +12 dB of low boost: no crackle, no "snoring".
- A small picture of the selected gear sits above the Intensity knob.
- This is a model of the typical behaviour of such circuits, not a measured copy of one particular unit.

## 73 and PT ticks

Two small tick boxes in the MODE column: **73** beside Analog and **PT** beside Tube. Ticking one makes the EQ work like the EQ section of a classic unit (and selects the matching mode). Your own band settings are kept: untick and they all come back exactly. Each tick also remembers its own last settings, so ticking it again brings those back. All of it is saved with the session.

- **73 (Neve 1073):** Low Cut = high-pass at 50 / 80 / 160 / 300 Hz, 18 dB/oct. Band 1 = low shelf at 35 / 60 / 110 / 220 Hz, ±16 dB. Band 3 = mid bell at 0.36 / 0.7 / 1.6 / 3.2 / 4.8 / 7.2 kHz, ±18 dB, fixed broad Q (a little narrower at the higher positions). Band 5 = high shelf fixed at 12 kHz, ±16 dB. Band 2, Band 4 and High Cut are off.
- **PT (Pultec EQP-1A):** Band 1 = low boost shelf at 20 / 30 / 60 / 100 Hz, 0 to +13.5 dB. Band 2 = the low "attenuate": a dip of 0 to -17.5 dB that sits about 3× above Band 1's frequency (boost and attenuate together give the famous "Pultec trick"). Band 4 = high boost bell at 3 / 4 / 5 / 8 / 10 / 12 / 16 kHz, 0 to +18 dB, its Q works as the Bandwidth (0.5 broad to 2.5 sharp). Band 5 = high attenuate shelf at 5 / 10 / 20 kHz, 0 to -16 dB. Low Cut, Band 3 and High Cut are off.
- Frequency knobs become stepped knobs with the unit's positions around them (like SLOPE), and nodes dragged in the graph snap to the same positions. Controls the classic unit doesn't have are locked, and bands it doesn't have are greyed out and hidden from the graph.
- These follow the published specifications of the two units; they are models of the controls, not measured copies of one particular unit.

## Using it

| Action | What it does |
|---|---|
| Drag a node | Left/right = frequency, up/down = gain (cut nodes only move left/right) |
| Mouse wheel over a node | Q (band width) |
| Double-click a node | Switch the band on/off |
| Hold Shift while dragging | Fine adjustment |
| Hold Shift while turning a knob (drag or mouse wheel) | About 10× finer |
| Double-click a knob | Back to its default |
| Click a band's name panel | Switch the band on/off (coloured = on, grey = off) |
| Shape button (bands 1 & 5) | Switch between bell and shelf (smooth crossfade) |
| EQ ON / EQ OFF | Compare the EQ'd and original sound (smooth, click-free switch) |
| MODE box | Digital / Analog / Tube; Intensity is the drive (starts at 0 = nothing; 50 = standard). Picking Analog or Tube sweeps its ring up and back as a reminder |
| IMPACT knob | Scale every band's boost/cut together; double-click for 0% (as set) |
| DISPLAY ±6 / ±12 / ±18 / ±24 dB | Zoom the graph (view only); zoomed-in views make node dragging finer |
| Click a knob's value | Type an exact value |

Bands 1–5 start on at 0 dB, so they do nothing until you move them. Low cut and high cut start off; their nodes show as hollow circles until you switch them on.

## Sound quality

- **No clicks or zipper noise.** Every setting glides smoothly, sample by sample, using a two-stage smoother with no sudden changes in level or direction. Switching bands on/off, changing slope, switching bell/shelf, moving IMPACT and switching the whole EQ on/off all glide or crossfade instead of jumping. In testing, with every control slammed end to end at once, leftover click energy stayed below −100 dB.
- **Accurate all the way to the top.** Most digital EQs squeeze bells placed in the top octave ("cramping"). GAB-2's bells use a matched design that follows the ideal analog curve up to 20 kHz. At 48 kHz, a Q 1 bell at 15 kHz used to come out 0.66 octaves wide instead of 1.39. It now measures about 1.5, and the worst error against the ideal analog shape fell from 4.6 dB to under 1 dB. The EQ itself needs no oversampling.
- **Q follows the textbook definition** (bandwidth at the half-gain points) to within 1%, at any gain. Boosts and cuts are mirror images.
- **Noise and distortion:** everything the EQ adds measures about 150 dB below the signal, which is the precision limit of 32-bit audio itself.
- **Filters built to be changed while playing.** The filters are trapezoidal state-variable filters (Cytomic/Simper design). Unlike classic biquad filters, they stay clean while their settings move.
- **64-bit processing** inside the filters.
- **Transparent when flat.** With default settings the output matches the input more closely than the smallest step 24-bit audio can represent.
- **The curve you see is exact.** The display is calculated from the same filter maths that processes the audio.
- **The analyzer never touches the sound.** The audio side only copies the finished samples for the display, without locks or waiting. The analysis runs on the screen side. A test confirms the output is identical, bit for bit, with the analyzer on or off.
- **Same sound at any buffer size.** Smoothing runs per sample, so the host's buffer size doesn't change the result.

## Getting the plugin onto your computer

You don't need to know how to program. Choose one:

### A) Mac: double-click build (about 10 minutes the first time)
1. Unzip the GAB-2 EQ folder anywhere, e.g. Documents.
2. Right-click **Build and Install on Mac.command** → **Open** → **Open**. (Right-click is needed the first time because the script isn't from the App Store.)
3. If macOS asks to install "command line developer tools", click **Install**, wait for it to finish, then run the script again.
4. When it says **Done**, restart your DAW. GAB-2 EQ is now in `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`.

### B) Windows: double-click build
1. Install Microsoft's free **Build Tools for Visual Studio** and tick **Desktop development with C++**. The script opens the download page for you if they're missing.
2. Double-click **Build and Install on Windows.bat** and allow the admin prompt.
3. GAB-2 EQ installs to `C:\Program Files\Common Files\VST3`. Restart your DAW.

### C) Ready-made files via GitHub (nothing to install)
The folder `.github/workflows` tells GitHub's free Mac and Windows machines to build GAB-2 EQ. Put this project in a GitHub repository and open the **Actions** tab. When the run finishes, download **GAB-2-EQ-Mac-VST3-AU** or **GAB-2-EQ-Windows-VST3**. On a Mac, run the included **Install Downloaded GAB-2 EQ (Mac).command**. It also clears macOS's "downloaded from the internet" block, which would otherwise stop the plugin from loading.

## Project layout

```
Source/EqMath.h          the filters and smoothing (plain C++)
Source/ColourStage.h     the Analog / Tube colour stage and hidden tone curves (plain C++)
Source/ClassicEq.h       the 73 / PT tick rules (plain C++)
Source/PluginProcessor.* audio processing and parameters
Source/EqGraph.*         the curve display, analyzer and mouse handling
Source/PluginEditor.*    window layout, band strips and knobs
Source/LookAndFeel.h     colours and knob drawing
Tests/                   accuracy, click, colour-stage and save/restore tests
```

Built with JUCE 8 (downloaded automatically during the build).
