# Cetanu

A kick-drum builder plugin for harder styles (rawstyle, hardstyle, reverse bass, gabber, ...), written in C++ with [JUCE](https://juce.com). Formats: **VST3**, **AU** (macOS) and **Standalone**.

You roll a kick, lock the parts you like, tweak each layer, tighten the low end with Align / Phase align, run it through an FX rack and drag it into your DAW.

> Cetanu is an independent project. It is inspired by the workflow of "kick builder" style plugins but contains none of their code or samples. All sounds are **synthesised** by the engine in `core/`.

## Features

- **Layers:** up to 12 slots, six shown by default. Roles: Punch, Crunch, Rumble, Transient, Tail.
- **Per slot:** volume (-24 to +10 dB), pitch in semitones (length unchanged), stretch 0.25x to 8x, fade in/out with five curves (Linear, Curve, S-Curve, Fast, Slow), lock, mute, solo, per-part re-roll (keeps volume).
- **Randomize:** rolls a new kick within the rules of the selected style. Locked parts and a locked FX chain stay.
- **Styles:** Climax, Rawstyle, Reverse Bass, Zaag, Uptempo, Gabber, Psy, Techno, Metal and **Free Build** (no rules, any role in any slot). Each opens on its own starting preset and BPM.
- **CHAOS:** adds random pitch, stretch and FX variations on top of a roll. It never touches locked parts.
- **Align / Phase align:** Align removes the gap between the punch and the crunch/rumble layers (Gentle / Normal / Tight). Phase align flips polarity and nudges parts by up to a few ms to maximise low-end summing. Parts moved by hand are never touched. *Stretch crunch* refills a beat that would otherwise empty early.
- **Layer FX:** every layer has its own rack of up to 16 effects, picked by category. 31 effect types, each with modes, up to six knobs, Mix and Trim: Distortion (Distortion, Bit Crush, Clipper, Saturator with 12 modes, Waveshaper, Plasma with 12 modes), Analog / Console (Console), Filter / EQ (Equalizer, Filters, Filterbank), Dynamics (Transient Shaper, Curve Shaper, Finisher, Multiband, Compressor), Modulation (Chorus, Flanger, Phaser, Tremolo with trance gate patterns, Unison), Delay / Reverb (Delay with 6 modes, Reverb with 9, Convolution with generated rooms or your own impulse responses from the Sound Vault (IR VAULT... button, mode User IR; `Samples/Factory/Impulses` holds 24 generated ones), CloudSeed) and Creative (Granular, Warp with ring mod, vocoder and frequency shifter, Waveguide, Spectral). The names and parameters follow njohrr; the DSP is written fresh in C++ and works in mono. Open a rack with the FX button in the layer row or the rack selector on the FX tab. Add, bypass, reorder and remove like in njohrr's rack list. Randomize leaves layer racks alone; RANDOMIZE FX on the rack page rolls a new one.
- **Graphical effect pages:** Equalizer (up to 24 bands as nodes on a live frequency response with the spectrum behind it; 25 band types such as bell, shelves, cuts from 6 to 48 dB, notch, band pass, tilt, all pass, comb and formant, harmonics with falloff, 9 presets; not ported: phase EQ and M/S/L/R channels), Filters (46 models: state variable, ladder, diode, acid, comb, phaser, vowel, Korg 35, Polivoks, OTA/CEM/SSM, SEM, Steiner-Parker and more, with drive, sweep, invert polarity; drag cutoff and resonance in the graph; the response is measured from the real filter), Transient Shaper and Finisher (bass boost plus clipper) with before/after waveforms, Multiband (three bands with draggable crossovers, up/down compression and gain, optional linear phase) and Curve Shaper (volume of the kick as points with bendable lines, 8 presets, save your own shapes to `Documents/Cetanu/Shapes`; right click a saved shape to delete it). Modulation: every layer has 10 node envelopes (MOD tab: up to 16 nodes, curve per segment, optional loop). Drag a numbered chip from the FX or Synth page onto a knob; the amount shows as a coloured ring (right click a knob for amounts / remove, the MOD tab lists every assignment with an amount slider). Targets: all knobs plus MIX and TRIM of the layer's effects, and the synth's pitch, drive, noise, noise colour, harmonic and level. Effect knobs are modulated by rendering the effect at a few settings along the envelope and cross fading them (up to 12, 5 for reverbs and other heavy effects), so any effect can be modulated; fast moves are approximated, and the master rack has no envelopes.

- **Envelope editor and render speed:** the MOD page edits an envelope more directly now. SHAPES (decay, pluck, swell, pulse, bounce, triangle / saw / square / steps loops), COPY / PASTE between envelopes and layers, / 2 and x 2 to shorten or lengthen, SNAP (nodes jump to a time and level grid, Alt moves freely), PLAY (hold) to hear it, right click for a menu on a node, a bend diamond or the background, Del removes the node under the pointer. Envelopes can also be picked without dragging: right click any modulatable knob > Assign envelope > ENV 1..10 (ticked = already on this knob), then set its amount, jump to its editor or remove it from the same menu. Per layer, MODULATION ON switches every envelope off for rendering (the assignments stay), and the quality box (Draft / Normal / Fine) sets how many settings a modulated effect is rendered at (4 / 12 / 24; heavy effects 3 / 5 / 8). The renders of one effect now run on up to four threads. Synth parameters are always modulated exactly.

- **Filter Table:** an effect after njohrr's Filter Table (Filter / EQ group). A frame of a table is the frequency response: CUTOFF is the centre of the curve, RANGE the octaves it covers, FRAME scans through the table (and can be driven by an envelope), RESO sharpens the curve, TILT adds up to 6 dB per octave, GAIN trims. Modes: Linear and dB. It is an FFT filter (1024 points, zero phase, no latency). 16 frames are built in (low/high pass, band, notch, combs, formants, shelves). EDIT TABLE... opens the table editor: draw frames with the mouse (log frequency axis, octave grid, the resulting gain behind the curve), frame strip, generators, add/delete/copy/paste, morph all, smooth, invert, mirror, random, normalise, ALL FRAMES switch, undo and file drop. TABLE FILE... reads a wavetable from the Sound Vault as spectra (harmonic 24 is the cutoff, as in the original) or as plain curves; SAVE AS... writes the table to `Wavetables/User`. Up to 32 frames of 256 points are stored in the preset. Limits: no key-follow modes (Linear Key / dB Key), no Razor in this editor, and the mono core has no stereo spread.

- **Synth models and Wavetable:** the model box on the SYNTH page picks what a layer is built from: Classic (the sine kick), 808, 909, 707, 606, Punch, Hardstyle, Trap Sub, Acoustic, Gabber or Wavetable. All models use the same ten knobs (NOISE becomes the click amount), so presets and envelopes work the same everywhere. The Wavetable model is njohrr's oscillator: tables of up to 256 frames (frame size 256 to 4096 samples, any wav file; a file that is a multiple of 2048 samples is cut at 2048), band-limited by nine mip levels, three morph modes (fade, smooth, stepped), a tone control, unison with up to 7 voices (detune and blend) and three warp slots with 27 modes (bend, mirror, sync, fold, ring, FM and others). TABLE POS and the three WARP amounts can be driven by the node envelopes. TABLE FROM VAULT... picks a wav from the Sound Vault (`Wavetables/Factory` holds the generated factory tables, `Wavetables/User` is for yours). EDIT TABLE... opens the njohrr editor: waterfall, freehand drawing, 64 harmonic bars, add/delete/morph frames, normalise, smooth, invert, spectral tools (zero phase, low/high pass, scramble), shapes, razor, undo and file drop; SAVE AS... writes the table to `Wavetables/User` so presets find it by name. An edited table that is not saved to the vault travels inside the DAW project. Limits: the 3 MB AKWF set of njohrr is not included, the unison voices are summed in mono, and table position and warps are modulated in blocks of 16 samples.

All other effects show a measured display: the transfer curve (distortions), level in/out (Compressor) or the answer to a click (delay, reverb, modulation and so on) next to the frequency response. The older Filter, EQ, Transient and Comb effects are replaced by these: they stay hidden in the add menu and old patches are converted when they load.
- **Master rack:** pick "Master rack" on the FX tab for a second chain with the same effects on the whole kick, after the master chain below.
- **Master FX:** distortion (soft, hard, wavefold, rectify, asymmetric, crush), 4-band EQ, kick shaper (one-beat envelope), transient shaper, finalizer (bass boost + clipper with ceiling). Lock keeps the chain through rolls.
- **Output:** auto gain to the clipper ceiling, output gain, cut at one beat or let it ring out.
- **Export:** drag the kick as a 24-bit WAV straight into your DAW, "Export WAV", or "Export parts" (one WAV per layer, pre-FX).
- **Playback:** BPM manual or follow the host, Key Track (the played note repitches the kick, root note adjustable), on-screen keyboard.
- **Presets and undo:** user presets (saved as small text files), undo/redo, full state saved in the DAW project.

- **Sample source:** every layer has a SOURCE switch (Synth or Sample). Switching keeps the other source, so you can flip back and forth. Drop audio on a row or pick it from the Sound Vault. The SAMPLE tab edits the chosen layer: trim markers, level, pitch (length kept), stretch (pitch kept), fades, 8 memory cells. Randomize leaves sample layers alone. Samples are embedded in the preset and the DAW project.
- **SYNTH tab:** sound browser on the left (factory sounds by category plus your own, search, click to apply and hear it), the synth settings of the chosen layer on the right. SAVE LAYER AS... keeps a sound in `Documents/Cetanu/Synth/User`.
- **MSEG on sample layers:** the SAMPLE tab has AMP and PITCH envelopes (up to 8 nodes, curve handles, pitch +/-24 st). Drag nodes, click to add, double-click to delete. Not on synth layers, no sustain or loop nodes.
- **Preset Bank / Sound Vault:** real folders in `Documents/Cetanu/`, laid out like njohrr's vault: `Presets/` and `Samples/`, each with `Factory/` (ships with the plugin, read only except delete) and `User/` (yours). Explorer view (click a sample to hear it, Play on click, PLAY/STOP) with a path bar (every part clickable, up arrow, Backspace), search across all folders, favourites, rename, move, new folder, OPEN FOLDER, RESCAN, drag audio in.
- **Factory content,** written once on the first start in the background (marker `.cetanu-1` / `.factory-2` per `Factory` folder: later versions append, files you delete stay deleted): `Samples/Factory/Drums|Bass|Tonal|Pads|FX` (115 sounds synthesised in code, taken from njohrr), `Samples/Factory/Kicks/<Style>` (4 whole kicks per style), `Samples/Factory/Layers/<Role>` (single layers: Punch, Crunch, Rumble, Transient, Tail) and `Presets/Factory/<Style>` (4 presets per style). Everything is synthesised by the engine, so no recordings and no licences. Set `CETANU_NO_FACTORY=1` to skip the install.
- **UI:** tabbed Njo-style interface (Sound, Synth, Sample, FX), ported from the native JUCE UI of [njohrr](https://github.com/01Huntrax1/njhorr) (branch `feat/modular-fx-rack`).

### Not in this version (compared to commercial kick builders)

From njohrr's FX list not taken over: the AW emulations, Yaybahar and spring/drum models, table based effects (Shaper Table, Filter Table, Table EQ, Phase EQ, Wavefilter), Parametric EQ, stereo or tempo-synced modes. Also missing: Mid/Side EQ and mono bass (layers are mono), 150 factory FX chains, per-part pitch-follow, loop markers and stereo lanes in the sampler. No sample library is shipped; use the Sound Vault for your own sounds. The synth engine sounds different from a sample-based builder. Contributions welcome.

## Build

Requirements: CMake 3.22+, a C++17 compiler, git. On Linux also `libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libgl1-mesa-dev libfontconfig1-dev libfreetype-dev libx11-dev`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure      # on Linux headless: xvfb-run -a ctest ...
```

JUCE is fetched automatically on the first configure. Plugins end up in `build/Cetanu_artefacts/Release/`. If `sccache` or `ccache` is installed, CMake uses it automatically (`-DCETANU_USE_CCACHE=OFF` to skip). Use `-G Ninja` for faster builds and `-DFETCHCONTENT_SOURCE_DIR_JUCE=<path>` to build against a JUCE checkout you already have. GitHub Actions builds macOS, Windows and Linux on every push with a compiler cache (sccache) and a cached JUCE; a newer push cancels the older build.

Only want the engine and tests (no JUCE, no network)?

```bash
cmake -S . -B build-core -DCETANU_BUILD_PLUGIN=OFF
cmake --build build-core && ./build-core/kick_tests
./build-core/kickgen --style Rawstyle --seed 42 --out kick.wav --stems ./parts
```

## Layout

- `core/` JUCE-free engine: synthesis, styles, randomizer, align, FX, patch (de)serialisation
- `plugin/` JUCE processor and editor
- `plugin/njo/` theme, file store and factory samples vendored from njohrr (GPL-3.0); `plugin/PluginFactory.cpp` writes the factory content
- `tools/kickgen.cpp` command-line renderer
- `tests/` engine tests and a headless processor test (`--snapshot out.png` renders the editor)

## Notes

- Windows and macOS builds are produced by CI but I could only test the Linux build while writing this. macOS builds are unsigned, so Gatekeeper will complain until you sign/notarise them.
- Pro Tools (AAX) is not supported.

## License

GPL-3.0, see `LICENSE`. `plugin/njo/` is taken from njohrr, which is GPLv3, so the whole plugin is distributed under GPLv3.

**Vault folders.** Click the arrow in the folder tree to open or close one folder, Shift + click opens or closes it together with all its sub folders.

**Length and manual render.** Each part has its own LENGTH column (Auto = as long as the part is, otherwise it is cut with a short fade). *Manual render* switches off the automatic rebuild: edits only change the patch and the RENDER button lights up until you press it. Handy for heavy patches.
