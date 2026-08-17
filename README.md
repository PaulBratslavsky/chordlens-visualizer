# ChordLens Visualizer

A MIDI monitor for Ableton Live that shows what you play on a **guitar neck**
or a **piano keyboard**, switchable with a tab.

Play a chord and see where it lives: every position the notes occupy, the
grips a guitarist would actually reach for as chord diagrams, or all of those
grips boxed and labelled on one neck.

Built **twice** — as a VST3/AU plugin with [JUCE](https://juce.com), and as a
Max for Live device. The music theory is ported from
[ChordLens](https://github.com/PaulBratslavsky/first-ableton-app), which solves the same problem outside the
DAW.

> **Which one should you use?** The **Max for Live device**. It sits directly
> in Live's MIDI chain where a monitor belongs. The plugin exists because it
> runs in any DAW, and because building both is what taught the difference —
> see [`docs/vst3-vs-max-for-live.md`](docs/vst3-vs-max-for-live.md).

---

## What it does

**Guitar**, in three views:

- **Notes** — lights every position on the neck matching the held
  pitch-classes. Answers *where does this note live?*
- **Shapes** — names the chord and searches real fingerings for it, drawn as
  chord diagrams laid out horizontally, the way the neck sits when you play.
  Answers *what do I grab?*
- **Neck** — the same grips boxed and labelled (`FR 2`, `FR 7`, `FR 11`) on
  one neck, with notes coloured by pitch class, so you can see where the shapes
  sit relative to each other.

**Piano** — the held notes on a keyboard, root highlighted, range snapped to
whole octaves so it doesn't shift under your hands.

Plus a chord readout (`Cmaj7`, `Am7`, `G/B`), a note-name toggle, and tunings
for standard guitar, drop D, DADGAD, and 4-string bass.

Every mode falls back gracefully: a single note has no chord symbol, so the
chord views show its positions rather than an empty neck.

---

## Install (Ableton Live)

**Requires Live Suite**, or Live Standard/Intro with the Max for Live add-on.
Max 9 ships with Live 12 Suite — nothing else to install.

### Quick install

Paste this into Terminal. It downloads the device into Live's User Library:

```bash
DEST=~/Music/Ableton/User\ Library/Presets/MIDI\ Effects/Max\ MIDI\ Effect
BASE=https://raw.githubusercontent.com/PaulBratslavsky/chordlens-visualizer/main/max-for-live

mkdir -p "$DEST"
curl -fsSL "$BASE/ChordLens%20Visualizer.amxd" -o "$DEST/ChordLens Visualizer.amxd"
curl -fsSL "$BASE/chordlens-visualizer.js"     -o "$DEST/chordlens-visualizer.js"
curl -fsSL "$BASE/chordlens-key.v8.js"         -o "$DEST/chordlens-key.v8.js"
```

### Manual install

1. Download the repo: **Code → Download ZIP**, then unzip it.
2. Open the `max-for-live` folder and take these **three** files:
   - `ChordLens Visualizer.amxd`
   - `chordlens-visualizer.js`
   - `chordlens-key.v8.js`
3. Put all three in your Live User Library, in the same folder:

   ```
   ~/Music/Ableton/User Library/Presets/MIDI Effects/Max MIDI Effect/
   ```

   On Windows: `Documents\Ableton\User Library\Presets\MIDI Effects\Max MIDI Effect\`

> **All three files must sit side by side.** The device loads its two scripts by
> bare filename, resolved next to itself — move the `.amxd` on its own and you
> get an empty box where the fretboard should be.

### Use it

1. In Live's browser, open **User Library** (or **Categories → Max for Live**).
2. Drag **ChordLens Visualizer** onto a MIDI track, **before your instrument**.
3. Play. The neck lights up; your instrument still sounds.

It's a MIDI effect, so it sits in the chain ahead of the instrument and passes
notes straight through — no Instrument Rack, no routing, no second track. It
follows clip playback as well as live playing.

If the device doesn't appear in the browser, click the **↻** refresh at the top
of the User Library, or restart Live.

## Build from source

*Only needed if you want to change the device or build the plugin.*

The Max device is generated from source by `python3 max-for-live/build-device.py
--install`, which writes the `.amxd` and copies it into your User Library along
with its scripts. Everything below is the VST3/AU plugin.

Requires CMake and Xcode command-line tools. JUCE is expected at `./JUCE`
(cloned by the setup below); Catch2 is fetched automatically.

```bash
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git

cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
```

The plugin is copied to your user plug-in folders automatically
(`COPY_PLUGIN_AFTER_BUILD` in `CMakeLists.txt`):

```
~/Library/Audio/Plug-Ins/VST3/FretView.vst3
~/Library/Audio/Plug-Ins/Components/FretView.component
```

A standalone app is also built, at
`build/FretView_artefacts/Release/Standalone/FretView.app` — useful for trying
the UI with a USB keyboard, no DAW involved.

### Tests

Both sides have their own, and neither needs a DAW:

```bash
node max-for-live/test.js                                  # the device
cmake --build build --target fretview_tests && ./build/tests/fretview_tests
```

### Looking at the fretboard without a DAW

`fretview_preview` paints every view straight to PNG — the fast loop for
iterating on drawing code, and how the off-screen-marker and layout bugs were
caught without ever opening a DAW:

```bash
cmake --build build --target fretview_preview
./build/fretview_preview_artefacts/Release/fretview_preview /tmp
open /tmp/preview-*.png
```

---

## Using the VST3 plugin in Ableton Live

*(For everyday use in Live, prefer the Max for Live device below — it needs
none of this.)*

**The plugin is an instrument, not a MIDI effect.** That is not an oversight —
Live does not route a track's MIDI to third-party plugins in the MIDI-effect
slot, so presenting as an instrument is the only way a monitor is handed the
notes. It produces silence.

A track has only one instrument slot, so FretView would displace the synth
you're playing. The answer is to run them **in parallel** rather than in
series.

### Recommended: an Instrument Rack

An Instrument Rack holds several chains, and **every chain receives the same
MIDI**. Your instrument makes sound; FretView silently watches the same notes.
One track, no routing.

1. Select your existing instrument on the track and press **⌘G**. It's now
   inside an Instrument Rack, as chain 1.
2. Click **Show/Hide Chain List** on the rack's left edge (the top button of
   the three).
3. Drag **FretView** from the browser into the chain list, below your
   instrument's chain.

Both chains now get every note. Save the rack as a preset and it's a single
drag next time.

```
┌─ Instrument Rack ──────────────────┐
│  MIDI ─┬─▶ chain 1: your synth ──▶ audio
│        └─▶ chain 2: FretView   ──▶ (silence)
└────────────────────────────────────┘
```

### Alternative: a separate monitor track

Useful for watching a track you aren't currently focused on, and it follows
clip playback too:

1. Create a **MIDI track** and drop **FretView** on it (Instruments → Paul →
   FretView).
2. On that track, set **MIDI From** to the track you're playing, and
   **Monitor** to **In**.

Costs a track, but the fretboard keeps working while you edit elsewhere.

> **Live 12 note:** if the plugin doesn't appear, go to
> **Settings → Plug-Ins** and hit **Rescan**. Live only scans on launch and
> when asked.

---

## Layout

```
max-for-live/ The device: theory + views in JS, the Live-API key reader, the
              generator that writes the .amxd, and `node test.js`.
src/core/     Music theory. Pure C++17, no JUCE. Unit-tested.
src/plugin/   PluginProcessor (audio thread) and PluginEditor (UI thread).
src/ui/       FretboardComponent · ChordBoxes · PianoComponent — drawing only,
              they own no theory.
tests/        Catch2 tests over core/.
tools/        Offline PNG renderer for every view.
docs/         Architecture notes, the VST learner's guide, and the comparison.
```

## Status

The Max for Live device is the one to use day to day. The plugin was the
learning exercise, and remains the portable option — it runs in any DAW. The
reasoning behind that split, and how to make the same call for a different
device, is in [`docs/vst3-vs-max-for-live.md`](docs/vst3-vs-max-for-live.md).

Start with [`docs/architecture.md`](docs/architecture.md) for how the pieces
fit together, or [`docs/guide/`](docs/guide/README.md) to learn plugin
development from the ground up using this project as the worked example.
