# 7. State and parameters

Two related but distinct things:

- **State** — everything that should come back when the user reopens the
  session.
- **Parameters** — the subset the *host* needs to know about, because it
  automates them, records them, and shows them in its own UI.

Not all state is parameters. Getting this distinction right saves a lot of
unnecessary machinery.

## State: save and restore

The host calls these when saving and loading a session:

```cpp
void getStateInformation(juce::MemoryBlock& destData);
void setStateInformation(const void* data, int sizeInBytes);
```

You get an opaque blob. The format is entirely yours. `juce::ValueTree`
serialises cleanly and tolerates missing keys, which matters for
forward-compatibility:

```cpp
void FretViewAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    juce::ValueTree state("FretView");
    state.setProperty("displayMode", displayMode.load(), nullptr);
    state.setProperty("showNoteNames", showNoteNames.load(), nullptr);
    state.setProperty("tuningIndex", tuningIndex.load(), nullptr);

    juce::MemoryOutputStream stream(destData, false);
    state.writeToStream(stream);
}

void FretViewAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    const auto state = juce::ValueTree::readFromData(data, (size_t) sizeInBytes);
    if (!state.isValid()) return;

    displayMode.store(state.getProperty("displayMode", 0));
    showNoteNames.store(state.getProperty("showNoteNames", false));
    tuningIndex.store(state.getProperty("tuningIndex", 0));
}
```

### Rules

**Always validate.** `setStateInformation` may be handed data written by an
older version of your plugin, a different version, or something corrupt. The
`if (!state.isValid()) return;` guard and the defaults in each `getProperty`
call are not optional. A plugin that crashes on load takes the user's session
with it.

**Default every key.** `getProperty("tuningIndex", 0)` returns 0 if a session
saved before that feature existed doesn't have the key. This is how you stay
compatible with your own past.

**Never remove or repurpose a key.** Old sessions still contain it. Add new
keys; leave old ones alone.

**Range-check on use, not just on load.** FretView does:

```cpp
const int index = juce::jlimit(0, (int) kTunings.size() - 1, processor.tuningIndex.load());
```

A session saved when you shipped six tunings, opened in a version with four,
would otherwise index out of bounds.

**These are not called on the audio thread**, so allocation is fine here.

## Parameters

A parameter is a value the **host** owns and controls: automatable from the
timeline, mappable to a MIDI controller, recordable, displayed in the host's
generic UI, and often saved by the host on your behalf.

If a user should be able to draw an automation curve for it, it's a parameter.

The modern way is `AudioProcessorValueTreeState` (APVTS), which handles
parameter registration, thread-safe access, host notification, and GUI
attachment together:

```cpp
juce::AudioProcessorValueTreeState apvts;

// In the processor's constructor:
apvts(*this, nullptr, "PARAMS", {
    std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"gain", 1}, "Gain",
        juce::NormalisableRange<float>(0.0f, 1.0f), 0.5f),
    std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"Notes", "Chords"}, 0),
})
```

Read on the audio thread through an atomic pointer, cached once:

```cpp
std::atomic<float>* gainParam = apvts.getRawParameterValue("gain");
// in processBlock:
const float gain = gainParam->load();
```

Attach a control and the two stay in sync automatically:

```cpp
juce::AudioProcessorValueTreeState::SliderAttachment attachment{apvts, "gain", gainSlider};
```

And APVTS gives you state persistence for free:

```cpp
void getStateInformation(juce::MemoryBlock& destData) override {
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}
```

The `ParameterID{"gain", 1}` version number is worth understanding: it lets you
change a parameter's layout in a later release without breaking automation
recorded against the old one.

## Why FretView has no parameters

FretView deliberately uses plain atomics instead:

```cpp
std::atomic<int> displayMode{0};
std::atomic<bool> showNoteNames{false};
std::atomic<int> tuningIndex{0};
```

The reasoning: **a monitor has nothing to automate.** Nobody wants to draw an
automation curve that switches the fretboard from Notes to Chords mode at bar
17. These settings affect only what's drawn — the audio thread never even reads
them.

Adding APVTS would mean parameter registration, host notification, and
attachment objects, all to expose three values to an automation system nobody
will use. It would also clutter the host's parameter list and its MIDI-learn
menu with noise.

**Use APVTS when the host should participate. Use plain state when it
shouldn't.** Reaching for the heavier tool by default is a real cost — in code,
and in the user's experience of your plugin inside their DAW.

### When you would want it here

If FretView ever gained a parameter worth automating — say a "freeze" toggle
you'd want to punch in during a take — that one belongs in APVTS, while the
view settings stay as they are. Mixing both is normal and fine.

---

**Previous:** [← Drawing a UI](06-drawing-ui.md) ·
**Next:** [Debugging and validation →](08-debugging.md)
