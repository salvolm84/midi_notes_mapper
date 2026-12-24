# MIDI Notes Mapper

A flexible **MIDI note-mapper** plugin (VST3) for macOS Apple Silicon and Windows x64, built with [JUCE](https://juce.com).

Route any incoming note to any destination note/channel, gate and reshape velocity, debounce, transpose, MIDI-learn your mappings, and export a REAPER note-name map — all from a compact, modern, stretchable UI designed to hold 30+ rows comfortably.

> Vendor: **SLM** · Format: **VST3** (instrument with MIDI out, audio pass-through) · Platforms: **macOS arm64**, **Windows x64**

---

## Features

### Per-row mapping
Each row is one mapping with:

| Column | Meaning |
| --- | --- |
| **●** (enable) | Mute/enable the row without deleting it |
| **⠿** (handle) | Drag to reorder rows |
| **LABEL** | Free-text name (used as the REAPER note name on export) |
| **LRN** | MIDI-learn: arm, then play a note to capture its IN note + channel |
| **IN NOTE / CH** | Incoming note (`C3`, `60`, …) and channel (`All` or 1–16) |
| **MIN / MAX** | Velocity window that triggers the row |
| **INV** | Invert the gate — trigger only when velocity is *outside* the window |
| **CURVE** | Velocity-shaping curve (click the thumbnail to edit) |
| **OUT NOTE** | Destination note, an absolute note or `Src` (follow the incoming note) |
| **OFF** | Semitone transpose applied when OUT NOTE = `Src` |
| **CH** | Destination channel (`Src` = follow incoming, or 1–16) |
| **DEB ms** | Debounce — ignore retriggers within N milliseconds |

Tip: most numeric fields respond to **vertical drag** and the **mouse wheel**; **double-click** to type.
**Right-click** a row for Duplicate / Mute / Delete.

### Velocity curves
- A full curve editor opens from any row's thumbnail: **double-click** to add/remove points, **drag points** to move them, **drag a segment** to bend its curvature.
- **Flat** button sets a horizontal line = **fixed output velocity** (drag it up/down to set the level).

### Global curves (A–H)
- Eight shared, colour-coded curves live in the header, each shown as a live thumbnail.
- **Link** any row to a global curve — its thumbnail then draws in that curve's colour with a letter badge.
- Edit a global curve and **every linked row updates instantly**.
- Editing a linked row's curve directly **unlinks** it (keeps the shape as custom).
- **Copy to global** writes the currently-open curve into any A–H slot.

### Live feedback & safety
- Rows **glow** when a matching note arrives.
- **Active-note tracking**: note-offs release exactly what was triggered, so editing mappings while notes are held never leaves stuck notes.
- **Panic** button: all-notes-off across every channel.
- **Pass unmatched**: optionally let notes with no matching row pass through.

### Files
Via the **File** menu:
- **Save / Load preset** (`.mmap`) — full state including global curves.
- **Import / Export REAPER note map** (`.txt`) — standard `note [channel] name` format.
- **New** — clear all rows (global curves kept).

Full plugin state is also saved with your DAW project.

---

## Install a release

Download the zip for your platform from [Releases](https://github.com/salvolm84/midi_notes_mapper/releases), unzip it, and copy `MIDI notes mapper.vst3` to:

- **macOS**: `~/Library/Audio/Plug-Ins/VST3/`
- **Windows**: `C:\Program Files\Common Files\VST3\`

Then rescan plugins in your DAW. The plugin is unsigned: macOS may ask you to allow it in System Settings → Privacy & Security.

---

## Build from source

CMake ≥ 3.22 is required. JUCE is fetched automatically.

**macOS** (Apple Silicon, Xcode command-line tools):

```sh
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --target MidiMapperEvo_VST3 --config Release -j8
```

The build installs the plugin to `~/Library/Audio/Plug-Ins/VST3/MIDI notes mapper.vst3`.

**Windows** (x64, Visual Studio 2022 with the C++ workload):

```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --target MidiMapperEvo_VST3 --config Release
```

The plugin is written to `build\MidiMapperEvo_artefacts\Release\VST3\MIDI notes mapper.vst3`.
Copy it to `C:\Program Files\Common Files\VST3\`, or configure with `-DMMAP_COPY_PLUGIN=ON`
from an administrator prompt to have the build copy it there.

Rescan plugins in your DAW and load **MIDI Notes Mapper** by **SLM**.

Every push to `main` is built for both platforms by GitHub Actions; pushing a `v*` tag
attaches the zips to that release.

### Using it in your DAW

The plugin is registered as a VST3 **instrument** that outputs MIDI. Its stereo audio bus
passes audio through untouched; it exists only because some hosts won't load a VST3 without one.

- **Cubase / Nuendo**: Cubase only hosts its own plugins in MIDI Insert slots. Instead:
  1. Add an **Instrument track** with *MIDI notes mapper* (listed under Instruments → Tools).
     Record-enable or monitor it so it receives your controller's MIDI.
  2. Create a **MIDI track** (or an instrument track for your target synth) and set its
     **input** to *MIDI notes mapper – MIDI Out*. Set its output to the destination instrument.
  3. Record-enable or monitor the destination track to hear or record the remapped notes.
- **REAPER**: put it in the track's FX chain before your instrument, as before.

---

## Project layout

```
CMakeLists.txt              JUCE fetch + plugin target (VST3 instrument w/ MIDI out)
.github/workflows/build.yml CI: Windows x64 + macOS arm64 builds, release assets
Source/
  MidiMapperTypes.h         Data model: Mapping, VelocityCurve, note helpers
  Theme.h                   Colour palette + LookAndFeel
  Field.h                   Compact drag/wheel/type numeric field
  PluginProcessor.*         MIDI routing, gating, debounce, transpose, state, export
  CurveEditor.*             Curve thumbnail, interactive editor, link popup
  MappingRowComponent.*     One mapping row
  PluginEditor.*            Header, global-curve bar, scrollable row list
```

---

## License

Copyright © 2026 Salvatore La Malfa.

MIDI Notes Mapper is free software: you can redistribute it and/or modify it under
the terms of the **GNU General Public License version 3** as published by the Free
Software Foundation. See [LICENSE](LICENSE) for the full text.

This project uses [JUCE](https://juce.com), which is dual-licensed. Distributing this
project under the GPLv3 is compatible with JUCE's open-source licensing terms; JUCE
itself remains under its own license. If you build a closed-source product from this
code you must obtain a commercial JUCE license.
