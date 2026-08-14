# Building Audio Plugins: A Practical Guide

Everything you need to know to build a VST3 plugin, using FretView as the
worked example throughout.

This is written for someone who can program but has never built a plugin. It
assumes no audio-DSP background. Every concept is grounded in code in this
repository that you can open, change, and rebuild.

## Chapters

1. **[What a plugin actually is](01-what-is-a-plugin.md)**
   Hosts, formats, and why VST3 / AU / CLAP all exist.

2. **[The build](02-the-build.md)**
   CMake and JUCE, what `juce_add_plugin` generates, and where files go on macOS.

3. **[Processor and Editor](03-processor-and-editor.md)**
   The two halves of every plugin, and why they're split.

4. **[The audio thread contract](04-the-audio-thread.md)** ← *the important one*
   The realtime deadline, what it forbids, and how to get data across safely.

5. **[MIDI](05-midi.md)**
   Reading notes in `processBlock`, and Ableton's MIDI-effect trap.

6. **[Drawing a UI](06-drawing-ui.md)**
   JUCE components, coordinates, repainting, and testing graphics without a DAW.

7. **[State and parameters](07-state-and-parameters.md)**
   Saving with the session, and when you need real automatable parameters.

8. **[Debugging and validation](08-debugging.md)**
   Attaching a debugger to a DAW, `auval`, `pluginval`, and common failures.

## Companion reading

**[VST3 vs Max for Live](../vst3-vs-max-for-live.md)** — this same device built
both ways, and what each approach actually costs. The clearest illustration of
chapter 4 in the whole project: the Max version does identical work with none
of the threading machinery, because it has no audio thread.

## How to use this

Read chapter 4 even if you skip everything else. Nearly every plugin bug that
is hard to diagnose — intermittent clicks, crashes only under load, "it works
in the standalone but not in Live" — comes from breaking the audio thread
contract.

## Reference

- [JUCE documentation](https://docs.juce.com/master/index.html)
- [JUCE tutorials](https://juce.com/learn/tutorials/)
- [The Audio Programmer](https://www.theaudioprogrammer.com/) — community and video tutorials
- Ross Bencina, [*Real-time audio programming 101*](http://www.rossbencina.com/code/real-time-audio-programming-101-time-waits-for-nothing) — the canonical explanation of chapter 4
