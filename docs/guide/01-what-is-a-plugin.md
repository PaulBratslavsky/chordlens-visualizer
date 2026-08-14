# 1. What a plugin actually is

A plugin is **a shared library with a standard interface**, loaded into a host
program at runtime.

That's the whole idea. Ableton Live doesn't know FretView exists when it ships.
It scans a folder, finds a bundle, loads the code, asks it a fixed set of
questions ("what are you called?", "how many audio channels?", "here's a
buffer, fill it"), and gets answers through an interface both sides agreed on
in advance.

You are not writing an application. You are writing a **guest** that must
behave itself inside someone else's program.

## What this implies

Three consequences follow immediately, and they explain most of what feels
strange about plugin code:

**You don't control `main()`.** The host starts, the host decides when to load
you, the host calls your functions on threads it owns. You never call the host.
Your code is entirely reactive.

**The host can do anything to you at any time.** Open two instances. Open your
UI, close it, open it again. Change the sample rate mid-session. Run you at
4096 samples per block, then at 64. Load your saved state from a session file
written by an older version of your plugin. Call your audio function from a
thread that must never block. All of this is normal, and your plugin must
survive all of it.

**A crash in your code takes the host down with it.** There is no sandbox. A
null dereference in your plugin loses the user's unsaved session. This is why
plugin developers are conservative in ways that look excessive elsewhere.

## The formats

A "format" is the specific interface contract — the exact functions the host
calls and the data types it passes.

| Format | Owner | Where it runs | Status |
|---|---|---|---|
| **VST3** | Steinberg | Windows, macOS, Linux | The cross-platform default |
| **AU** (Audio Unit) | Apple | macOS only | Required by Logic; best-supported in Live on Mac |
| **AAX** | Avid | Windows, macOS | Pro Tools only; requires signing an Avid agreement |
| **CLAP** | Bitwig / u-he | Cross-platform | Newer, open, growing support |
| **VST2** | Steinberg | — | Deprecated; the SDK is no longer licensed |

They differ in details that matter to whoever implements the format layer, and
almost never to you. That's the point of a framework.

## Why JUCE

You could implement VST3 directly against Steinberg's SDK. You'd write the same
plugin again for AU. Then again for CLAP. And you'd write your own GUI toolkit,
because none of the formats provide one.

JUCE is a C++ framework that gives you:

- **One implementation, every format.** You write `AudioProcessor` and
  `AudioProcessorEditor`; JUCE generates the VST3, AU, and standalone wrappers.
  In this project that's the `FORMATS AU VST3 Standalone` line in
  `CMakeLists.txt` — three targets, one codebase.
- **A GUI toolkit** that renders identically on every platform, which matters
  because plugin UIs are drawn into a window the host owns.
- **Audio and MIDI classes** — buffers, MIDI messages, sample-rate handling.

The alternatives are worth knowing about: **iPlug2** (lighter, more permissive
licence), **DPF** (small, C++, LV2-friendly), or the raw SDKs. JUCE is the
default because its documentation, tutorials, and community are far larger than
anything else, which matters enormously when you're learning.

### Licensing, briefly

JUCE is GPLv3, or a paid commercial licence. Building for yourself and
publishing source under GPL is free. Shipping a closed-source commercial plugin
needs a licence. Check [juce.com/get-juce](https://juce.com/get-juce) for the
current terms — they have changed several times.

## What a plugin looks like on disk

On macOS a plugin is a **bundle** — a directory that Finder presents as a
single file:

```
FretView.vst3/
└── Contents/
    ├── Info.plist              metadata the host reads before loading code
    ├── MacOS/
    │   └── FretView            the actual compiled binary
    ├── Resources/
    └── _CodeSignature/
```

Hosts scan fixed locations:

```
~/Library/Audio/Plug-Ins/VST3/          your user VST3s
/Library/Audio/Plug-Ins/VST3/           system-wide VST3s
~/Library/Audio/Plug-Ins/Components/    Audio Units
```

`COPY_PLUGIN_AFTER_BUILD TRUE` in our `CMakeLists.txt` copies the bundle to the
user folders on every build, so a rebuild is immediately available to the DAW.

You can confirm the binary is real and universal:

```bash
lipo -info ~/Library/Audio/Plug-Ins/VST3/FretView.vst3/Contents/MacOS/FretView
# Architectures in the fat file: ... x86_64 arm64
```

Both architectures matter: an Apple Silicon Mac can run a DAW under Rosetta,
and a plugin built only for `arm64` would be invisible to it.

---

**Next:** [The build →](02-the-build.md)
