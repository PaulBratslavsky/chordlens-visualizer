# Architecture

How FretView is put together, and why.

---

## The shape of the thing

Four layers, in dependency order. Each one knows nothing about the layer above it.

```
┌─────────────────────────────────────────────────────────────┐
│  src/ui/          FretboardComponent                        │
│                   Draws a neck. Owns no theory, no timer.   │
├─────────────────────────────────────────────────────────────┤
│  src/plugin/      PluginEditor      (UI thread, 30 Hz)      │
│                   PluginProcessor   (audio thread)          │
├─────────────────────────────────────────────────────────────┤
│  src/core/        Music · Chords · Voicings                 │
│                   Pure C++17. No JUCE. No threads. Tested.  │
└─────────────────────────────────────────────────────────────┘
```

The bottom layer having no JUCE dependency is the single most useful decision
in the project. It means:

- The hard logic (a chord-shape search with a dozen tuned scoring weights)
  compiles into a test binary that runs in **milliseconds**, instead of being
  observable only by loading a plugin into a DAW and playing a chord.
- The same code can be reused in a standalone app, a CLI, or a different
  plugin framework later without touching a line of it.

`tools/RenderPreview.cpp` extends the same idea to the drawing layer: because
`FretboardComponent` takes positions and paints them — no processor, no audio,
no message loop — it can be painted onto an offscreen image and written to PNG.
Iterating on the fretboard graphics never requires opening Ableton.

---

## The two threads

This is the part that makes audio plugins different from ordinary applications,
and it is the axis the whole design turns on.

```
AUDIO THREAD                                UI THREAD
(realtime, hard deadline)                   (soft, may be slow)

processBlock(buffer, midi)                  timerCallback()   ← 30 Hz
  │                                           │
  ├─ buffer.clear()                           ├─ heldNotesSnapshot()
  │                                           │
  ├─ for each MIDI message:                   ├─ unchanged? → return
  │    noteOn  → set bit                      │
  │    noteOff → clear bit    ────────────▶   ├─ detectChord(notes)
  │                            std::atomic    ├─ voicingsFor(symbol)
  └─ return                    ×2 (128 bits)  └─ repaint()

  NEVER: allocate, lock,                      Free to allocate, search,
  log, wait, search                           and take a millisecond
```

### Why it has to be this way

`processBlock` runs on a thread with a hard deadline. At 48 kHz with a
128-sample buffer, it has **2.7 ms** to return — every time, without exception.
Miss it once and the user hears a click.

Anything with unbounded or unpredictable timing is therefore forbidden there:
heap allocation, mutexes, file and network I/O, logging.

The voicing search violates all of this. ChordLens's `voicings.ts` says it
plainly:

> the search is a few hundred thousand cheap combinations, which is nothing
> once per chord change but too much to repeat on every MIDI event.

In a browser that is a performance note. On an audio thread it is a dropout.
So `processBlock` does the least work that is possible — it flips bits — and
everything expensive happens on the UI timer, where being slow costs at most a
dropped frame.

### Why atomics and not a mutex

A mutex would let the audio thread **wait** on the UI thread. A UI stall that
would normally drop a frame would instead drop audio. Lock-free is not a
micro-optimisation here; it is a correctness requirement.

The held notes are two `std::atomic<uint64_t>` — one bit per MIDI note 0–127.
The audio thread only ever flips bits; the UI thread only ever reads them.

**The honest caveat:** the two words are read independently, so a chord
straddling note 63/64 can in principle be observed half-updated. The worst case
is one frame at 30 Hz showing a note a fraction of a millisecond early or late
— imperceptible. A lock-free FIFO would close the gap and buy nothing anyone
could see, so the simpler thing is the right thing.

### Why the timer diffs before working

```cpp
if (notes == lastNotes && mode == lastMode && tuningIndex == lastTuningIndex) return;
```

Without this, holding a single chord would re-run the voicing search 30 times a
second forever. The search is cached per chord symbol on top of that, so a
repeated chord is a hash lookup.

---

## Why it's an instrument

FretView declares `IS_SYNTH TRUE` and produces silence. That looks wrong for a
monitor, and it is the most important host-specific decision in the project.

**Ableton Live does not route a track's MIDI to third-party plugins in the
MIDI-effect slot.** This is still true in Live 12; the usual workarounds are a
separate track with internal routing, or a Max for Live wrapper. An audio
effect placed after the instrument sees audio, not notes.

An instrument is handed the track's note stream. So the monitor presents as an
instrument and outputs zeros.

That costs the user their instrument slot, which they need for something that
actually makes sound. The resolution is parallel rather than serial: an
Instrument Rack gives every chain the same MIDI, so FretView sits alongside the
synth instead of replacing it. A dedicated monitor track fed by **MIDI From**
is the fallback.

Consequences that follow from that one choice:

- `isBusesLayoutSupported` accepts mono or stereo **output** only.
- `processBlock` calls `buffer.clear()` explicitly — the host's buffer may
  contain anything, and passing it through would leak junk audio.
- `midiMessages.clear()` — we accept MIDI but produce none, and echoing input
  back would look to some hosts like note generation.
- The AU registers as `aumu` (music device), which is what `auval` validates.

---

## Data flow, end to end

```
Ableton MIDI ─▶ processBlock ─▶ bit set in heldNotes
                                      │
                        (30 Hz poll)  ▼
                          heldNotesSnapshot() → [60, 64, 67]
                                      │
                                      ▼
                       detectChord()  → "C"  + ["C3","E3","G3"]
                                      │
                     ┌────────────────┴────────────────┐
              Notes mode                          Chords mode
                     │                                 │
         fretPositionsFor()                    voicingsFor("C")
         every matching position               3 grips: x32010,
         on the neck                           x35553, 8aa988
                     │                                 │
                     └────────────────┬────────────────┘
                                      ▼
                          FretboardComponent::paint()
```

---

## The theory layer

| Module | Origin | Notes |
|---|---|---|
| `Music.{h,cpp}` | ported from ChordLens `music.ts` | Fretboard geometry, note naming. Nearly unchanged. |
| `Voicings.{h,cpp}` | ported from ChordLens `voicings.ts` | The chord-shape search. Scoring weights and reasoning carried over verbatim. |
| `Chords.{h,cpp}` | **written from scratch** | Replaces `tonal`, which has no C++ equivalent. |

### Chord detection, since it's new

`Chords.cpp` holds one table of chord qualities — a suffix, its intervals in
semitones, and a `rank` for how ordinary the reading is. Both directions work
from that same table:

- **Detection** tries every held pitch-class as a root, matches the resulting
  interval set against the table, and prefers the lower rank. A root that is
  also the bass wins ties, so a chord in root position is never reported as an
  inversion of something else. B–D–G comes back as `G/B`, not as an augmented
  re-spelling — the same job ChordLens's `commonnessPenalty` did.
- **Parsing** splits off a slash bass, reads the root and accidentals, and
  looks the suffix up in the table.

Sharing the table enforces a contract: **every symbol detection emits, parsing
can read back**. The voicing search can never be handed a chord it doesn't
understand. `TestChords.cpp` sweeps all 12 roots × every quality to prove it.

---

## Testing strategy

The port is verified against a working implementation rather than against our
own expectations of it. `tests/TestVoicings.cpp` is `voicings.test.ts` carried
across case for case — including that C major yields the CAGED shapes
`x32010` / `x35553` / `8aa988`, that F's index barre spans all six strings at
fret 1, and that a slash chord keeps its named bass on every shape offered.

If the C++ scoring had drifted from the TypeScript, those tests would say so
immediately.

Beyond that:

- **`auval`** (built into macOS) validates the AU at the host level, including
  a MIDI test, across sample rates from 11 kHz to 192 kHz.
- **`fretview_preview`** renders the drawing code to PNG for visual checking.

---

## What is deliberately not here

- **No `AudioProcessorValueTreeState`.** A monitor has nothing to automate. The
  three view settings are plain atomics persisted in `getStateInformation`.
  Adding the parameter machinery would be ceremony without a purpose.
- **No key/scale detection, notation view, or progression history.** ChordLens
  has them; they are not what a fretboard monitor needs, and each would be
  another module to port.
- **No custom LookAndFeel.** Stock JUCE widgets in the header, custom drawing
  only where it carries meaning — the neck.
