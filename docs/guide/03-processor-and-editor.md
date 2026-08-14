# 3. Processor and Editor

Every JUCE plugin is two classes:

```cpp
class FretViewAudioProcessor : public juce::AudioProcessor          // the plugin
class FretViewAudioProcessorEditor : public juce::AudioProcessorEditor  // its window
```

The split is not organisational tidiness. It reflects something true about how
hosts work.

## The processor is the plugin

It exists from the moment the host loads you until the moment it unloads you.
It does the work, holds the state, and gets saved into the session file.

## The editor is disposable

The user closes the plugin window; the host **deletes the editor**. The
processor keeps running, keeps processing audio, keeps its state. Open the
window again and the host constructs a **brand new editor**.

This happens constantly in normal use, and it produces the rule that governs
everything else:

> **Anything that must survive belongs in the processor. The editor owns
> nothing that matters.**

In FretView the view settings — display mode, note-name toggle, tuning — live
in the *processor*, even though they only ever affect drawing:

```cpp
// PluginProcessor.h
std::atomic<int> displayMode{0};
std::atomic<bool> showNoteNames{false};
std::atomic<int> tuningIndex{0};
```

Put them in the editor and every close/reopen would reset the user's view, and
none of it would save with the Live set.

The editor reads them on construction to show the right state:

```cpp
noteNamesButton.setToggleState(processor.showNoteNames.load(), juce::dontSendNotification);
```

`dontSendNotification` matters: without it, setting the initial toggle state
fires the `onClick` callback, which writes back to the processor. Harmless
here, but a common source of surprising initialisation loops.

## Wiring them together

The processor creates the editor on demand:

```cpp
juce::AudioProcessorEditor* FretViewAudioProcessor::createEditor() {
    return new FretViewAudioProcessorEditor(*this);
}
bool hasEditor() const override { return true; }
```

Returning a raw `new` looks wrong for modern C++. It's correct here: the host
takes ownership and deletes it. This is one of the places the format's C-era
lineage shows through.

The editor holds a reference back:

```cpp
explicit FretViewAudioProcessorEditor(FretViewAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p) { ... }
```

A reference, not a pointer or a copy — the processor is guaranteed to outlive
the editor.

## The methods the host calls

You must implement all of these. Most are trivial; a few matter.

```cpp
void prepareToPlay(double sampleRate, int samplesPerBlock);
void releaseResources();
void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&);
bool isBusesLayoutSupported(const BusesLayout&) const;
void getStateInformation(juce::MemoryBlock& destData);
void setStateInformation(const void* data, int sizeInBytes);
```

**`prepareToPlay`** is called before processing starts, and again whenever the
sample rate or buffer size changes. This is where you allocate — it runs on the
message thread, not the audio thread, so allocation is allowed and expected.
Size your buffers, reset your filters, clear your state.

FretView allocates nothing, but still uses it:

```cpp
void FretViewAudioProcessor::prepareToPlay(double, int) {
    // A note held while the transport stops would otherwise stay lit forever.
    heldNotes[0].store(0, std::memory_order_relaxed);
    heldNotes[1].store(0, std::memory_order_relaxed);
}
```

**`processBlock`** is the audio callback. [Chapter 4](04-the-audio-thread.md) is
entirely about it.

**`isBusesLayoutSupported`** tells the host which channel configurations you
accept. Reject what you can't handle, or hosts will hand you a layout that
breaks you:

```cpp
const auto& out = layouts.getMainOutputChannelSet();
return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
```

**`getStateInformation` / `setStateInformation`** are session save and load.
[Chapter 7](07-state-and-parameters.md).

## Getting data from processor to editor

The editor needs to display what the processor has seen. The processor must
never call into the editor — it might not exist, and the call would come from
the audio thread.

So the editor **polls**:

```cpp
class FretViewAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer {
    void timerCallback() override;
};

startTimerHz(30);   // in the constructor
```

Thirty times a second, the editor asks the processor what's held, and redraws
if it changed. This feels crude compared to an observer or a callback, and it
is exactly right: it decouples the threads completely, it cannot block the
audio thread, and it degrades into dropped frames rather than dropped audio
when the machine is busy.

The diff is what makes it cheap:

```cpp
void FretViewAudioProcessorEditor::timerCallback() {
    const auto notes = processor.heldNotesSnapshot();
    ...
    if (notes == lastNotes && mode == lastMode && tuningIndex == lastTuningIndex) return;
    lastNotes = notes;
    ...
    refresh(notes);
}
```

Without that early return, holding one chord would re-run the entire voicing
search thirty times a second, forever.

**Polling from a timer is the standard JUCE pattern for processor→editor
communication.** For heavier data than a bitmask — a waveform, a spectrum — the
usual approach is a lock-free FIFO the audio thread writes and the timer
drains. The principle is identical: the audio thread deposits and moves on; it
never waits.

## Practical rules

- Editor code runs on the **message thread**. Never touch GUI objects from
  `processBlock`.
- Processor code that the editor calls (like `heldNotesSnapshot()`) must be
  safe to call while the audio thread is running.
- Don't cache a pointer to the editor in the processor. It gets deleted. If you
  think you need one, you want a timer poll instead.
- Give the editor a sensible size and resize limits:

  ```cpp
  setResizable(true, true);
  setResizeLimits(640, 320, 1800, 1000);
  setSize(980, 460);
  ```

---

**Previous:** [← The build](02-the-build.md) ·
**Next:** [The audio thread contract →](04-the-audio-thread.md)
