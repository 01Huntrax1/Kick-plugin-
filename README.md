# KickForge

A kick-drum builder plugin for harder styles (rawstyle, hardstyle, reverse bass, gabber, ...), written in C++ with [JUCE](https://juce.com). Formats: **VST3**, **AU** (macOS) and **Standalone**.

You roll a kick, lock the parts you like, tweak each layer, tighten the low end with Align / Phase align, run it through an FX rack and drag it into your DAW.

> KickForge is an independent project. It is inspired by the workflow of "kick builder" style plugins but contains none of their code or samples. All sounds are **synthesised** by the engine in `core/`.

## Features

- **Layers:** up to 12 slots, six shown by default. Roles: Punch, Crunch, Rumble, Transient, Tail.
- **Per slot:** volume (-24 to +10 dB), pitch in semitones (length unchanged), stretch 0.25x to 8x, fade in/out with five curves (Linear, Curve, S-Curve, Fast, Slow), lock, mute, solo, per-part re-roll (keeps volume).
- **Randomize:** rolls a new kick within the rules of the selected style. Locked parts and a locked FX chain stay.
- **Styles:** Climax, Rawstyle, Reverse Bass, Zaag, Uptempo, Gabber, Psy, Techno, Metal and **Free Build** (no rules, any role in any slot). Each opens on its own starting preset and BPM.
- **CHAOS:** adds random pitch, stretch and FX variations on top of a roll. It never touches locked parts.
- **Align / Phase align:** Align removes the gap between the punch and the crunch/rumble layers (Gentle / Normal / Tight). Phase align flips polarity and nudges parts by up to a few ms to maximise low-end summing. Parts moved by hand are never touched. *Stretch crunch* refills a beat that would otherwise empty early.
- **FX rack:** distortion (soft, hard, wavefold, rectify, asymmetric, crush), 4-band EQ, kick shaper (one-beat envelope), transient shaper, finalizer (bass boost + clipper with ceiling). Lock keeps the chain through rolls.
- **Output:** auto gain to the clipper ceiling, output gain, cut at one beat or let it ring out.
- **Export:** drag the kick as a 24-bit WAV straight into your DAW, "Export WAV", or "Export parts" (one WAV per layer, pre-FX).
- **Playback:** BPM manual or follow the host, Key Track (the played note repitches the kick, root note adjustable), on-screen keyboard.
- **Presets and undo:** user presets (saved as small text files), undo/redo, full state saved in the DAW project.

### Not in this version (compared to commercial kick builders)

Sample library and drag-in of your own samples, Mid/Side EQ, multiband, filter and convolver modules, 150 factory FX chains, per-part pitch-follow. The engine is synthesis-only, so it sounds different from a sample-based builder. Contributions welcome.

## Build

Requirements: CMake 3.22+, a C++17 compiler, git. On Linux also `libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libgl1-mesa-dev libfontconfig1-dev libfreetype-dev libx11-dev`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure      # on Linux headless: xvfb-run -a ctest ...
```

JUCE is fetched automatically on the first configure. Plugins end up in `build/KickForge_artefacts/Release/`. GitHub Actions builds macOS, Windows and Linux on every push.

Only want the engine and tests (no JUCE, no network)?

```bash
cmake -S . -B build-core -DKICKFORGE_BUILD_PLUGIN=OFF
cmake --build build-core && ./build-core/kick_tests
./build-core/kickgen --style Rawstyle --seed 42 --out kick.wav --stems ./parts
```

## Layout

- `core/` JUCE-free engine: synthesis, styles, randomizer, align, FX, patch (de)serialisation
- `plugin/` JUCE processor and editor
- `tools/kickgen.cpp` command-line renderer
- `tests/` engine tests and a headless processor test (`--snapshot out.png` renders the editor)

## Notes

- Windows and macOS builds are produced by CI but I could only test the Linux build while writing this. macOS builds are unsigned, so Gatekeeper will complain until you sign/notarise them.
- Pro Tools (AAX) is not supported.
