# ChordLens Visualizer — Max for Live device

A guitar and piano chord visualiser, built as a Live-native MIDI Effect.

Unlike the plugin, this sits in the **MIDI-effect slot** — before your
instrument, exactly where Ableton's own MIDI Monitor lives — because Live hosts
Max devices natively rather than as third-party plugins.

See [`../docs/vst3-vs-max-for-live.md`](../docs/vst3-vs-max-for-live.md) for
the full comparison of the two approaches.

```
midiin ─┬─▶ midiout                              passthrough, so your instrument
        │                                        still sounds
        ├─▶ midiparse ─0─▶ prepend note ─┐
        │              └─2─▶ prepend cc ─┼─▶ jsui   the views
live.thisdevice ─▶ v8 (song key) ────────┘
```

`midiin` (not `notein`) carries the track's MIDI **including clip playback**.
`midiparse` outlet 2 is control change, which is how all-notes-off (CC 123)
arrives when the transport stops — without it, notes stay lit forever.

The `v8` object reads **Ableton's song key** and forwards it to the view. This
is the one thing here a plugin could not do: VST3 and AU expose tempo and
playhead position and nothing about key. It needs its own object because
`jsui` draws but cannot touch the Live API, and `v8` can touch it but cannot
draw.

## Files

| File | Role |
|---|---|
| `chordlens-visualizer.js` | Music theory + all drawing, run by the `jsui` object |
| `chordlens-key.v8.js` | Reads Ableton's song key over the Live API, run by `v8` |
| `test.js` | Tests for the theory — `node test.js`, no npm |
| `build-device.py` | Generates `ChordLens Visualizer.amxd` and `ChordLens Visualizer.maxpat` |
| `ChordLens Visualizer.amxd` | The device (generated — don't hand-edit) |
| `ChordLens Visualizer.maxpat` | The same patch as readable JSON (generated) |

No `npm install`, no `node_modules`. Requires Live Suite (or the Max for Live
add-on) — Max 9.1.4 ships with Live 12 Suite.

## Install

Just want to use it? See [the install instructions in the main
README](../README.md#install-ableton-live) — download three files into Live's
User Library, no build step.

## Build from source

```bash
python3 build-device.py --install
```

That writes the device and copies it, together with its script, into:

```
~/Music/Ableton/User Library/Presets/MIDI Effects/Max MIDI Effect/
```

> **Why `--install` matters.** The device loads its script by bare filename,
> resolved next to itself. The moment you drag the device into Live, Ableton
> copies it into your User Library and reads *that* copy from then on — so
> editing the file in this repo silently changes nothing in Live. `--install`
> keeps both files in step.

Most Max for Live workflows have you assemble the `.amxd` by hand in the Max
editor (drag in a Max MIDI Effect, select all, delete, paste JSON, save).
That's unnecessary: an `.amxd` is a binary wrapper around the patcher JSON, so
`build-device.py` writes it directly. The patch is source, not a binary you
edit by hand.

## Use it

1. In Live's browser: **Categories → Max for Live → Max MIDI Effect**, or
   **User Library → Presets → MIDI Effects**. Drag **ChordLens Visualizer** onto a MIDI
   track, *before* your instrument.
2. Play. The neck lights up; your instrument sounds as normal.

Everything is a click in the device UI:

| Control | Does |
|---|---|
| **GUITAR / PIANO** | Switch instrument |
| **NOTES / SHAPES / NECK / MELODY** | Cycle the guitar view |
| **NAMES** | Letter every lit position |
| **Tuning** | Cycles Guitar → Drop D → DADGAD → Bass |

**Guitar** has three views:

- **NOTES** — every position on the neck matching the held pitch-classes.
- **SHAPES** — the playable grips as chord diagrams, drawn horizontally so the
  neck sits the way it does when you're holding the guitar. Barres are bars,
  the root is orange, and the position is labelled (`5fr`).
- **NECK** — the same grips boxed and labelled (`FR 2`, `FR 7`, `FR 11`) on one
  neck, notes coloured by pitch class, so you can see how the shapes relate.

- **MELODY** — one scale position on the neck, with the line lighting up as it
  passes through. For playing a part back: NOTES scatters a single melody note
  across twelve places on the neck, which tells you nothing about where to put
  your hand. `◀ ▶` steps the positions.

  The scale comes from **Ableton's key** when you've set one — the button reads
  `LIVE`. With no key set it infers one from what you play (`GUESS`), and
  clicking the button unlinks so you can cycle the scale yourself (`MANUAL`).
  Major, the modes, harmonic and melodic minor, both pentatonics, blues, whole
  tone and the diminished scales.

**Piano** shows the held notes on a keyboard, root highlighted, with the range
snapped to whole octaves so it doesn't shift under your hands.

Live's device row is a fixed 169 px tall — that constraint is why SHAPES lays
grips out side by side instead of stacking necks, which turned out better than
the original design anyway.

## Editing the script

`autowatch = 1` is set, so saving `chordlens-visualizer.js` reloads it in the running
device — under a second, no reload of Live. Remember to run
`build-device.py --install` (or edit the User Library copy directly) so Live is
reading the file you're changing.

Open **Window → Max Console** in Live to see errors.

## Troubleshooting

**A knob/dial appears where the fretboard should be.**
The `jsui` object couldn't find its script, so it fell back to Max's
`jsui_default.js` — which draws a 2D dial. Two causes:

- The script isn't next to the `.amxd`. Run `build-device.py --install`.
- The patcher declares the object wrongly. `jsui` is a *UI* object, so it needs
  its own `maxclass` and a `filename` attribute:

  ```json
  {"maxclass": "jsui", "filename": "chordlens-visualizer.js", ...}   ✓
  {"maxclass": "newobj", "text": "jsui chordlens-visualizer.js"}     ✗ argument dropped
  ```

  The second form is how plain objects (`midiin`, `prepend note`) are written,
  and it fails silently for UI objects.

**Changes to the script do nothing.**
Live reads the User Library copy, not this folder. Re-run
`build-device.py --install`.

**The device doesn't pick up a rebuilt `.amxd`.**
Delete the device from the track and drag a fresh one in — Live holds the
loaded patch in memory.

**Notes stay lit after the transport stops.**
That's what the `midiparse → prepend cc → jsui` branch prevents; CC 123 is
all-notes-off. If it recurs, check the Max Console for script errors.

## Tests

The theory has no Max dependencies, so it runs under plain node with the two UI
globals stubbed. No npm, matching the device's own rule:

```bash
node test.js
```

It checks chord detection and the voicing search (C still gives the CAGED
shapes `x32010 / x35553 / 8aa988`) and the scale positions, including the
A-minor shapes taken from guitarscale.org and a transposition check that proves
C# minor lands exactly four frets above A minor.

One test exists purely as a regression guard. `jsui` shares **one global scope
across the whole file**, and the voicing search and the scale code both defined
a constant called `MIN_POSITION_GAP`. The later declaration silently won, and
scale positions came out spaced three frets apart instead of two — no error,
just wrong shapes. Scale constants are prefixed now, and the test pins both
behaviours so a re-collision fails loudly.
