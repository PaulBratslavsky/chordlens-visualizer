# VST3 vs Max for Live: a practical guide

Two ways to extend a DAW. They look like alternatives and are really different
tools — different runtimes, different constraints, different reach.

This guide covers **how each is built**, **what each costs**, and **how to
choose**. Everything in it comes from building the same device — a guitar and
piano chord visualiser — both ways, so the comparisons are measured rather than
guessed.

**Contents**

1. [The one-minute answer](#the-one-minute-answer)
2. [What each one actually is](#what-each-one-actually-is)
3. [Architecture of a VST3 plugin](#architecture-of-a-vst3-plugin)
4. [Architecture of a Max for Live device](#architecture-of-a-max-for-live-device)
5. [Side by side](#side-by-side)
6. [The differences that actually mattered](#the-differences-that-actually-mattered)
7. [How to choose](#how-to-choose)
8. [Building both](#building-both)

---

## The verdict for this project

Both were built. The conclusion reached, in practice rather than in theory:

> **Max for Live wins on usability; the VST3 won on learning.**

The device that gets used day to day is the `.amxd`. It sits in Live's MIDI
chain where a monitor belongs, needs no Instrument Rack workaround, and
iterates in a second. The plugin needs a rack chain and a rebuild cycle to do
the same job slightly worse *inside Live* — and would win instantly the moment
the target were Logic or Bitwig.

The VST3 keeps its value as the thing that taught the transferable half: the
audio thread contract, format wrappers, host lifecycle, and why any of it is
shaped that way. None of that is visible from the Max side, because Max hides
it.

So the shipping architecture is **two Max for Live devices, not one plugin**:

| Device | Role |
|---|---|
| **ChordLens Visualizer** | Renders inline, inside Ableton. Self-contained. |
| **ChordLens** (bridge) | Passes note/tempo/key data out to the external app. |

Two devices rather than one combined view, because the two jobs have different
shapes: one is a compact strip constrained by Live's 169 px device row, the
other is an unconstrained window on a second screen. Merging them would buy
packaging, not capability.

The rest of this guide is the reasoning that led there, and is what you'd work
through again for a different device.

---

## The one-minute answer

**Use Max for Live when the device is about Live.** MIDI utilities,
session-aware tools, anything that belongs in the MIDI chain, anything needing
the tempo/key/clip structure. It is the native citizen; the plugin formats are
guests.

**Use VST3 when the device must run anywhere, do real DSP, or ship to people
who don't own Live Suite.** It is also the transferable skill: the concepts
apply to every audio plugin ever written.

If you're learning and can only do one: **learn the plugin**. Max is a
Live-specific tool; the audio thread contract is universal.

---

## What each one actually is

### A VST3 plugin is a shared library

A binary the host loads at runtime, exposing a standard interface. Ableton
doesn't know your plugin exists when it ships — it scans a folder, loads the
code, and calls agreed-upon functions.

You are a **guest in someone else's process**. You don't control `main()`. The
host calls you on threads it owns. Crash, and you take the DAW down with you.

### A Max for Live device is a patch

A `.amxd` file containing a Max patcher — a graph of objects wired together —
that Live runs inside its **embedded Max runtime**. You aren't loaded as
foreign code; you're a document interpreted by a subsystem Live ships.

That distinction is the source of nearly every difference below. It is why Max
devices can sit in the MIDI-effect slot and read the Live API, and why they
can't run in Logic.

> **Concretely:** Ableton's own **MIDI Monitor** is an `.amxd`, not a plugin.
> When Ableton needed a device that watches the MIDI chain, they reached for
> Max for Live too.

---

## Architecture of a VST3 plugin

### The two classes

Every JUCE plugin is two objects with very different lifetimes:

```
┌──────────────────────────────────────────────────────────────┐
│  AudioProcessor          THE PLUGIN                          │
│  • lives from load to unload                                 │
│  • does the work, holds all state                            │
│  • gets saved into the session file                          │
└──────────────────────────────────────────────────────────────┘
                              ▲
                              │ createEditor()  /  deleted on window close
                              ▼
┌──────────────────────────────────────────────────────────────┐
│  AudioProcessorEditor    THE WINDOW                          │
│  • created and destroyed constantly                          │
│  • owns nothing that matters                                 │
└──────────────────────────────────────────────────────────────┘
```

Close the plugin window and the host **deletes the editor** while the processor
keeps running. Hence the governing rule: **anything that must survive lives in
the processor.**

In this project the view settings (instrument, mode, tuning) live in the
processor even though they only affect drawing — otherwise closing the window
would reset them and none would save with the Live set.

### The threads

This is what makes plugins different from ordinary software.

```
AUDIO THREAD                              MESSAGE (UI) THREAD
realtime, hard deadline                   soft, may be slow

processBlock(buffer, midi)                timerCallback()   ← 30 Hz
  │                                         │
  ├─ buffer.clear()                         ├─ read the bitmask
  ├─ note on  → set bit    ──────────────▶  ├─ changed? no → return
  ├─ note off → clear bit    2× atomic      ├─ detectChord()
  └─ return                  uint64_t       ├─ voicingsFor()   ← allocates, searches
                                            └─ repaint()
FORBIDDEN: allocate, lock,                ALLOWED: everything
log, wait, throw, unbounded work
```

`processBlock` has a hard deadline — at 48 kHz with a 128-sample buffer, **2.67
ms**, every time. Miss it and the user hears a click. So it may not do anything
whose duration is unbounded: no `malloc`, no mutex, no I/O, no logging.

The chord-shape search in this project examines a few hundred thousand
fingerings and allocates freely. On the audio thread that's a guaranteed
dropout. So the audio thread does the **minimum that loses no information** —
it flips bits in two atomics — and every interpretation happens on the UI timer,
where slow costs a dropped frame instead of dropped audio.

Roughly a third of the plugin's complexity is this threading discipline.

### The file layout

```
CMakeLists.txt          juce_add_plugin → VST3 + AU + Standalone from one source
src/core/               music theory — pure C++17, NO JUCE, unit-tested
src/plugin/             PluginProcessor (audio thread) · PluginEditor (UI thread)
src/ui/                 FretboardComponent · ChordBoxes · PianoComponent
tests/                  Catch2 over core/ — no host needed, runs in milliseconds
tools/RenderPreview.cpp paints the UI to PNG with no DAW
```

Keeping `core/` free of JUCE is the highest-leverage decision in the plugin.
It means the hard logic tests in milliseconds instead of requiring a DAW, and
`tools/` extends the same trick to the drawing code.

### Lifecycle

```
constructor          → no sample rate known yet; don't assume one
prepareToPlay(sr,n)  → allocate here; called again if the rate changes
processBlock(...)    → realtime; called forever
releaseResources()   → free
getStateInformation  → session save
setStateInformation  → session load (may be older data — validate!)
```

---

## Architecture of a Max for Live device

### The file

An `.amxd` is a thin binary wrapper around the patcher JSON:

```
"ampf" │ len=4 │ "mmmm" │ "meta" │ len=4 │ 1 │ "ptch" │ len │ <JSON> │ NUL
```

That's the whole format. Knowing it means the device can be **generated from
source** rather than assembled by hand in the Max editor — which is what
`max-for-live/build-device.py` does. The patch becomes diffable code instead of
a binary you edit by clicking.

### The patch

A device is a graph of objects. This project's, in full:

```
midiin ─┬─▶ midiout                              transparent passthrough, so the
        │                                        instrument after us still sounds
        ├─▶ midiparse ─0─▶ prepend note ─┐
        │              └─2─▶ prepend cc ─┼─▶ jsui chordlens-visualizer.js
        └─                               ┘
```

Points worth knowing:

- **`midiin`, not `notein`.** `midiin` carries the track's MIDI including clip
  playback; `notein` only hears physical MIDI ports and would miss clips.
- **The passthrough matters.** Without `midiin → midiout`, the device swallows
  the notes and the instrument after it goes silent.
- **`midiparse` outlet 2 is control change**, which is how all-notes-off
  (CC 123) arrives when the transport stops. Without handling it, notes stay
  lit forever — their note-off never comes.

### Where the code goes

Three objects can host real code, and they are not interchangeable:

| Object | Runs | Can do | Cannot do |
|---|---|---|---|
| `jsui` / `v8ui` | JS + `mgraphics` | draw the UI, handle clicks | Live API |
| `js` / `v8` | JS | **the Live API** (tempo, key, clips) | draw, host a server |
| `node.script` | Node.js | npm, servers, filesystem | draw, Live API |

This split is why ChordLens's bridge device needs **two** scripts that talk over
Max messages: only `v8` can reach the Live API, and only `node.script` can host
a WebSocket.

This device needs only `jsui`, because everything happens in the UI.

### The threads — there aren't any

```
MIDI from Live ─▶ midiparse ─▶ jsui: note(pitch, velocity)
                                       │
                                       ├─ detectChord()
                                       ├─ voicingsFor()   ← the same search
                                       └─ mgraphics.redraw()
```

The identical search that had to be pushed onto a 30 Hz timer in the plugin
just runs **inline in the note handler**. Max calls your script on its own
scheduler; nothing there has an audio deadline.

No bitmask, no timer, no diff guard, no memory ordering. That machinery exists
in the plugin solely because of the audio thread.

The flip side: you **cannot** do sample-accurate DSP in a Max device's script.
Different tool, different job.

### The file layout

```
max-for-live/
  chordlens-visualizer.js   theory + drawing, dependency-free (no npm)
  build-device.py           generates the .amxd from source
  ChordLens Visualizer.amxd the device (generated)
  ChordLens Visualizer.maxpat the same patch as readable JSON (generated)
```

### The install gotcha

The device loads its script **by bare filename, resolved next to itself** — and
the moment you drag a device into Live, Ableton copies it into your User
Library and reads *that* copy from then on. Editing the file in your repo
silently changes nothing.

This is why both ChordLens devices ship an install script.

---

## Side by side

| | VST3 (JUCE / C++) | Max for Live (jsui / JS) |
|---|---|---|
| **What it is** | Shared library loaded by the host | Patch run by Live's Max runtime |
| **Sits in the MIDI-effect slot** | ✗ needs an Instrument Rack chain | ✓ natively |
| **Runs outside Ableton** | ✓ Logic, Bitwig, Reaper, FL, Cubase | ✗ Live only |
| **Requires Live Suite** | ✗ | ✓ (or the Max for Live add-on) |
| **Language** | C++17 | JavaScript |
| **Edit → see change** | ~40 s (compile, rescan, reload) | ~1 s (`autowatch` reloads) |
| **Realtime constraints** | Severe — the audio thread contract | None |
| **Sample-accurate DSP** | ✓ | ✗ (not from script) |
| **UI size** | Any, resizable | Fixed 169 px height |
| **Reads tempo / key / clips** | Tempo + playhead only | Full Live API |
| **Automatable parameters** | Full host integration | Via `live.*` objects |
| **Distribution** | Binary; signing + notarisation | `.amxd` + `.js`; recipient needs Suite |
| **Crash blast radius** | Takes the DAW down | Usually contained by Max |
| **Unit-testable** | ✓ `core/` has no framework dependency | Possible; no harness by default |

---

## The differences that actually mattered

### 1. Where it's allowed to sit

Live does not route a track's MIDI to third-party plugins in the MIDI-effect
slot. Max devices aren't plugins, so the restriction doesn't apply.

The VST3 therefore has to declare itself a **silent instrument** and live in an
Instrument Rack chain beside the synth. The Max device just goes where you'd
expect. No amount of good plugin code changes this.

### 2. No audio thread in Max

Covered above, and it's the single biggest difference in how the code reads.
Same algorithm, one-third less machinery.

### 3. Iteration speed

`autowatch = 1` reloads the script in the running device in under a second.
The plugin needs a compile, a rescan, and a device reload.

The plugin side can *mostly* close this gap, but only deliberately: this
project's `fretview_tests` and `fretview_preview` make the theory and the
drawing observable in seconds without a DAW. That took designing `core/` to be
framework-free. In Max you get fast iteration for nothing.

### 4. The UI ceiling shaped the feature

Live's device row is a fixed **169 px** tall. The width is yours; the height
isn't.

This drove a real design change. Chord mode originally showed one full neck at
a time with ◀ ▶ arrows, because only one neck fits. Switching to **chord
diagram boxes** — the chord-book format — fits four grips side by side in the
same strip, and turned out to be better in the plugin too. *The constraint
improved the design.*

### 5. Testing

The plugin's theory is a plain C++ library: 40 tests, 1314 assertions, running
in milliseconds — and ported from ChordLens's TypeScript tests, so the port is
checked against a known-good implementation.

The Max version's theory is the same algorithms in JS with **no suite**. It was
verified by running the script under Node with `mgraphics` and `box` stubbed
out and diffing the output:

```
C  →  x32010  x35553  8aa988      identical to the C++ and the TypeScript
```

That's a spot check, not a safety net. **The logic now exists in three
languages** and only one copy has tests.

### 6. Access to the session

Max devices can read Live's key, tempo, transport, clips, and tracks, and can
drive them. A VST3 gets tempo and playhead position and nothing else.

If your device needs to *know about the session*, Max is the only option.

### 7. Failure modes differ

The plugin's failures were **silent**: Live doesn't rescan unless asked, so a
freshly built plugin is simply absent with no error.

Max's failures were **misleading**: declaring the UI object the way plain
objects are declared —

```json
{"maxclass": "newobj", "text": "jsui foo.js"}    ✗ script argument dropped
{"maxclass": "jsui", "filename": "foo.js"}       ✓
```

— silently drops the filename, so `jsui` loads its default script, which draws
a 2D dial. You get a knob where your interface should be, and no error anywhere.

---

## How to choose

Work down this list; the first match is your answer.

**1. Does it need to run outside Ableton?** → **VST3.** Nothing else to discuss.

**2. Will people without Live Suite use it?** → **VST3.**

**3. Is it real DSP — a filter, a compressor, a synth engine?** → **VST3.**
Sample-accurate audio processing is what the plugin formats exist for.

**4. Does it need Live's key, tempo, clips, or track structure?** →
**Max for Live.** The plugin formats don't expose these.

**5. Must it sit in the MIDI-effect chain in Live?** → **Max for Live.**
A plugin can only approximate this with an Instrument Rack.

**6. Is it a personal tool, or a quick experiment?** → **Max for Live.**
The iteration speed is worth more than portability you won't use.

**7. Are you learning, with no specific target?** → **VST3.**
The concepts transfer everywhere; Max knowledge doesn't leave Live.

### Reasons that are *not* good reasons

- *"C++ is faster."* True and almost always irrelevant. Both run this
  chord search imperceptibly fast. Choose on constraints, not benchmarks.
- *"Max is easier."* It's faster to iterate, not simpler to reason about.
  Patching has its own sharp edges — see the dial above.
- *"VST3 is more professional."* Ableton ships Max devices in the box.

---

## Building both

Worth doing once, as an exercise: it teaches you what's essential to the
problem versus what's imposed by the platform. The audio-thread machinery
looked like "how audio code is written" until the Max version did the same job
without any of it.

Worth doing as a **product**, more rarely. The cost is real and ongoing:

- The theory exists twice, in two languages, with one test suite between them.
- A fix to a scoring weight must be made in both places.
- Two UIs drift unless deliberately kept in step.

Sharing the code was never an option here — one is compiled C++ inside a plugin
binary, the other interpreted JS inside Max. If you do ship both, the honest
approach is to nominate one as the reference implementation, test *that* one
properly, and treat the other as a port to be re-verified whenever the
reference changes.

### Where things live in this repo

```
src/core/                          C++ theory   → the VST3   (unit-tested)
src/ui/                            C++ views: fretboard · chord boxes · piano
max-for-live/chordlens-visualizer.js  JS theory + views → the .amxd
max-for-live/build-device.py       generates the device from source
docs/guide/                        learning VST development from the ground up
```

---

**See also:** [`docs/architecture.md`](architecture.md) for this project's
internals, and [`docs/guide/`](guide/README.md) — chapter 4, *The audio thread
contract*, is the one the Max comparison keeps pointing back to.
