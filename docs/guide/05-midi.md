# 5. MIDI

MIDI arrives in `processBlock` alongside the audio, in a `juce::MidiBuffer`.

## Reading it

```cpp
for (const auto metadata : midiMessages) {
    const auto message = metadata.getMessage();
    const int sampleOffset = metadata.samplePosition;   // when, within this block
    ...
}
```

Each event carries a **sample offset** within the block. That's the timing
precision MIDI has in a DAW: not "this block", but "sample 47 of this block".

FretView ignores the offset — a monitor redrawing at 30 Hz cannot show
sub-millisecond timing, so there's nothing to gain. **A synth must not ignore
it.** Starting every note at the top of the block quantises your timing to the
buffer size, which at 512 samples is an audible 10 ms of jitter. JUCE's
`Synthesiser` class handles this for you by splitting the block at each event.

## The messages you care about

```cpp
message.isNoteOn()            // note started
message.isNoteOff()           // note ended
message.getNoteNumber()       // 0–127, 60 = middle C
message.getVelocity()         // 0–127
message.getFloatVelocity()    // 0.0–1.0
message.getChannel()          // 1–16
message.isAllNotesOff()       // panic / transport stop
message.isController()        // CC — mod wheel, sustain, etc.
message.isPitchWheel()
```

### The note-on-with-zero-velocity trap

By the MIDI spec, a note-on with velocity 0 **is** a note-off. Plenty of
hardware and software sends it that way, to exploit running status.

JUCE handles this correctly: `isNoteOn()` returns false and `isNoteOff()`
returns true for velocity 0. But if you ever parse raw MIDI bytes yourself, or
port code from somewhere that does, this is a classic source of stuck notes.

(ChordLens encodes the same convention in its bridge protocol: `velocity > 0`
is a note-on, `velocity 0` is a note-off.)

### Handling all-notes-off

```cpp
else if (message.isAllNotesOff() || message.isAllSoundOff()) {
    heldNotes[0].store(0, std::memory_order_relaxed);
    heldNotes[1].store(0, std::memory_order_relaxed);
}
```

Live sends this when the transport stops. Without handling it, whatever was
sounding at the moment of the stop stays lit on the neck forever — the note-off
never arrives because playback ended.

**Any plugin that tracks held notes needs this.** It's the most common cause of
stuck notes in first plugins.

## Writing MIDI

```cpp
midiMessages.clear();                                  // drop everything
midiMessages.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
```

FretView clears and adds nothing:

```cpp
// We accept MIDI but produce none. Clearing avoids echoing the input back
// into the host, which some hosts would treat as us generating notes.
midiMessages.clear();
```

Note the ordering hazard: if you're transforming MIDI, you cannot iterate a
buffer while modifying it. Build a new `MidiBuffer`, then swap.

## Declaring what you do

The host needs to know your MIDI behaviour before it loads you — that's how it
decides where to file you and how to route to you.

In `CMakeLists.txt`:

```cmake
NEEDS_MIDI_INPUT TRUE
NEEDS_MIDI_OUTPUT FALSE
IS_MIDI_EFFECT FALSE
IS_SYNTH TRUE
```

And matching it in the processor:

```cpp
bool acceptsMidi() const override   { return true; }
bool producesMidi() const override  { return false; }
bool isMidiEffect() const override  { return false; }
```

Keep these consistent. Disagreeing with yourself produces hosts that route MIDI
nowhere and give you no error.

## The Ableton trap

Here's the part that shapes this entire project.

**Ableton Live does not route a track's MIDI to third-party plugins in the
MIDI-effect slot.** Not in Live 11, and still not in Live 12. A VST3 that
declares `IS_MIDI_EFFECT TRUE` — the format's proper way to say "I process
notes, not audio" — will not receive Live's notes in the way you'd expect.

The community workarounds are a separate track with internal MIDI routing, or a
Max for Live device wrapping the plugin. Neither is something you can fix from
inside your plugin.

### What works instead

An **instrument** is handed the track's note stream, always, in every host.

So FretView declares itself a synth and produces silence:

```cpp
buffer.clear();   // a monitor is silent
```

The plugin sits in the instrument slot — which creates a second problem, since
a track has only one instrument slot and the user presumably wants to hear
something. The answer is parallel chains rather than a serial device:

```
┌─ Instrument Rack ──────────────────┐
│  MIDI ─┬─▶ chain 1: your synth ──▶ audio
│        └─▶ chain 2: FretView   ──▶ (silence)
└────────────────────────────────────┘
```

Every chain in an Instrument Rack receives the same MIDI, so a silent
"instrument" costs nothing but a chain. The alternative is a dedicated monitor
track with **MIDI From** set to the playing track and **Monitor** set to
**In**.

Worth noticing: neither workaround is something the plugin can do for the user.
A host limitation propagates all the way out into the setup instructions.

**The general lesson:** the plugin formats define more than any host fully
implements. Before designing around a format feature, verify the host you're
targeting actually supports it. This one decision — instrument, not MIDI effect
— determined the `CMakeLists.txt` flags, the bus layout, the `buffer.clear()`,
and the setup instructions in the README.

## Testing without a keyboard

- The **standalone build** takes MIDI input directly (Options → Audio/MIDI
  Settings). Fastest way to try a change.
- **`auval -v aumu Frtv Paul`** includes a MIDI test, and is built into macOS.
- On macOS, the **IAC Driver** (Audio MIDI Setup → Window → Show MIDI Studio)
  is a virtual MIDI cable for feeding your plugin from scripts or other apps.
- For unit tests, keep the note-handling logic out of `processBlock` where you
  can call it directly. FretView's is small enough to be self-evident, but a
  more complex MIDI transformation should be a pure function in `core/`.

---

**Previous:** [← The audio thread contract](04-the-audio-thread.md) ·
**Next:** [Drawing a UI →](06-drawing-ui.md)
