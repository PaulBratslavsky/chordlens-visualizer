# 4. The audio thread contract

**If you read one chapter, read this one.**

Nearly every plugin bug that is genuinely hard to diagnose — intermittent
clicks, crashes only under load, "works in the standalone but not in Live",
"only breaks on my friend's machine" — comes from breaking the rules in this
chapter.

## The deadline

Your audio callback runs on a thread with a **hard realtime deadline**.

The audio hardware consumes samples at a fixed rate. The driver hands your
plugin a buffer, and that buffer must be filled before the hardware needs it.
Not usually. Not on average. **Every single time.**

At 48 kHz with a 128-sample buffer:

```
128 samples ÷ 48000 samples/sec = 2.67 milliseconds
```

Miss it once and the hardware plays whatever was in the buffer — silence, or
the previous block. The user hears a click. Miss it repeatedly and audio breaks
up entirely.

And that budget is shared: every plugin on every track, plus the DAW's own
mixing, must all finish inside it. Your share is a fraction of 2.67 ms.

Smaller buffers make it worse. Live at 64 samples gives you 1.3 ms. A guitarist
tracking live might run 32 samples — 0.67 ms.

## What the deadline forbids

The rule isn't "be fast". It's **"never do anything whose duration you cannot
bound"**.

A function that usually takes 10 µs but occasionally takes 10 ms is far worse
than one that always takes 100 µs. Averages are irrelevant; only the worst case
matters.

### Never allocate

```cpp
std::vector<int> notes;          // ✗ allocates
notes.push_back(60);             // ✗ may reallocate
juce::String s = "note: ";       // ✗ allocates
auto p = std::make_unique<T>();  // ✗ allocates
```

`malloc` takes a **lock** inside the allocator. If another thread holds it,
you wait. It may ask the OS for more memory, which can take milliseconds. It is
unbounded, and it is the single most common violation.

This also rules out most of the standard library by implication: `std::vector`,
`std::string`, `std::map`, `std::function`, anything that owns heap memory.

### Never lock

```cpp
std::lock_guard<std::mutex> lock(mutex);   // ✗
```

A mutex means *waiting for another thread*. If the UI thread holds the lock and
gets descheduled by the OS, your audio thread waits — for however long the
scheduler decides. This is **priority inversion**, and it is exactly how a UI
hiccup turns into an audio dropout.

### Never do I/O

No file reads, no network, no `printf`, no `DBG()`, no logging. These are
syscalls with unbounded duration. Logging from `processBlock` is the classic
"why does it only glitch when I'm debugging it" bug.

### Never wait on anything

No `sleep`, no condition variables, no joining threads, no waiting on the GUI.

### Also avoid

- **Exceptions.** Throwing is not realtime-safe.
- **Unbounded loops.** Your work should scale with buffer size, not with data.
- **Virtual calls in hot paths.** Not forbidden, but a cache miss costs more
  than you'd think at this timescale.
- **Denormals.** Tiny floating-point values can be 100× slower on some CPUs.
  JUCE handles it: `juce::ScopedNoDenormals noDenormals;` at the top of
  `processBlock`.

## What FretView's audio callback does

This is the entire realtime workload:

```cpp
void FretViewAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;

    buffer.clear();                      // we are a silent instrument

    for (const auto metadata : midiMessages) {
        const auto message = metadata.getMessage();
        const int note = message.getNoteNumber();
        if (note < 0 || note > 127) continue;

        const int word = note / 64;
        const uint64_t bit = uint64_t(1) << (note % 64);

        if (message.isNoteOn())        heldNotes[word].fetch_or(bit,  std::memory_order_relaxed);
        else if (message.isNoteOff())  heldNotes[word].fetch_and(~bit, std::memory_order_relaxed);
        else if (message.isAllNotesOff() || message.isAllSoundOff()) {
            heldNotes[0].store(0, std::memory_order_relaxed);
            heldNotes[1].store(0, std::memory_order_relaxed);
        }
    }

    midiMessages.clear();
}
```

No allocation. No locks. No I/O. Bounded by the number of MIDI events in the
block. It flips bits and returns.

## Where the real work went

FretView's actual work — detecting the chord and searching hundreds of
thousands of fingerings — is not fast. ChordLens's original comment on the
search:

> the search is a few hundred thousand cheap combinations, which is nothing
> once per chord change but too much to repeat on every MIDI event

In a browser, that's a performance note. On an audio thread it is a guaranteed
dropout — it allocates, it searches, and its duration depends on the chord.

So it runs on the **UI thread**, from a 30 Hz timer:

```cpp
void FretViewAudioProcessorEditor::timerCallback() {
    const auto notes = processor.heldNotesSnapshot();
    if (notes == lastNotes && ...) return;      // nothing changed
    refresh(notes);                              // detect + search + repaint
}
```

If the search takes 5 ms, the UI drops a frame. Nobody notices. That is the
entire justification for the architecture.

> **The general pattern:** the audio thread does the minimum required to not
> lose information. Every interpretation, analysis, and display decision
> happens somewhere it's allowed to be slow.

## Getting data across safely

Two threads, no locks. The options, roughly in order of how often you need them:

### 1. An atomic value

For a single number or flag — a gain value, a mode, a peak level:

```cpp
std::atomic<float> currentLevel{0.0f};
```

Reads and writes are lock-free for small types. Check with
`std::atomic<T>::is_always_lock_free` if you're unsure; `std::atomic<double>`
is fine on every platform you care about, but a large struct is not.

### 2. An atomic bitset — what FretView uses

128 MIDI notes is 128 bits, which is two 64-bit words:

```cpp
std::array<std::atomic<uint64_t>, 2> heldNotes{};
```

The audio thread only ever flips bits. The UI thread only ever reads them.
`fetch_or` and `fetch_and` are single atomic instructions.

**The honest caveat:** the two words are read independently, so a chord
straddling note 63/64 could in principle be seen half-updated. Worst case is
one frame at 30 Hz showing a note a fraction of a millisecond early. Nobody can
perceive that, so the simplest correct-enough thing wins. Being able to state
precisely what you're trading away — rather than reaching for the heaviest tool
— is most of the skill here.

### 3. A lock-free FIFO

When you need every event, not just the current state — a MIDI recorder, a
scrolling waveform, a spectrum analyser. JUCE provides `juce::AbstractFifo`.
The audio thread writes and moves on; the UI thread drains at its leisure.

### 4. Never: a mutex

The tempting solution, and the wrong one, for the reason above.

## Memory ordering, briefly

FretView uses `std::memory_order_relaxed` everywhere. That's the weakest
guarantee: the operation is atomic, but no ordering with respect to other
memory operations is promised.

It's correct here because each bit is independent — there's no invariant
spanning multiple variables that a reordering could break. If you had two
values that must be seen consistently together (a buffer and its length),
you'd need `acquire`/`release` to pair the writes with the reads.

When unsure, `std::memory_order_seq_cst` (the default) is always correct and
costs very little on modern hardware. Reach for `relaxed` only when you can say
why it's safe.

## How to know you got it wrong

The symptoms are indirect, which is what makes this hard:

- Clicks and pops, especially when the UI is busy or another app is working
- Glitches that only appear at small buffer sizes
- Problems that only show up on slower machines or under load
- "It works in the standalone but not in the DAW" — a DAW runs many plugins in
  the same budget

Tools that help:

- **`pluginval`** at high strictness deliberately hammers the threading
  ([chapter 8](08-debugging.md))
- **Thread Sanitizer** — `-fsanitize=thread` — finds data races
- **[RealtimeSanitizer](https://clang.llvm.org/docs/RealtimeSanitizer.html)** —
  in recent Clang, detects allocations and locks in functions you mark
  `[[clang::nonblocking]]`. Purpose-built for this problem.

## The checklist

Before shipping any `processBlock`, read it and ask:

- [ ] Does anything allocate? (`new`, `std::vector`, `String`, `make_unique`, growing a container)
- [ ] Does anything lock?
- [ ] Does anything do I/O, including logging?
- [ ] Does anything wait, sleep, or join?
- [ ] Can anything throw?
- [ ] Is the work bounded by buffer size, or could it depend on something unbounded?
- [ ] Am I touching any GUI object?

If every answer is no, you're fine.

---

**Previous:** [← Processor and Editor](03-processor-and-editor.md) ·
**Next:** [MIDI →](05-midi.md)
