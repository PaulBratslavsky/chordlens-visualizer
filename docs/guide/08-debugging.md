# 8. Debugging and validation

Plugins are awkward to debug because you don't own the process. Here's how to
work around that.

## The fastest loop: don't use a DAW

Before reaching for a debugger, ask whether the thing you're testing needs a
host at all. Most of the time it doesn't, and this project is built around that
idea.

| What you're changing | Use this | Loop time |
|---|---|---|
| Music theory, DSP maths, any pure logic | `fretview_tests` | seconds |
| Drawing code | `fretview_preview` → PNG | seconds |
| MIDI handling, UI interaction | Standalone build | ~15s |
| Host integration, routing, automation | The actual DAW | minutes |

```bash
cmake --build build --target fretview_tests && ./build/tests/fretview_tests
```

The reason `src/core/` has no JUCE dependency is precisely this: a chord-shape
search with a dozen tuned scoring weights would be miserable to develop if the
only way to observe it were loading a plugin and playing a chord.

## The standalone build

`juce_add_plugin(... FORMATS ... Standalone)` gives you a real app:

```
build/FretView_artefacts/Release/Standalone/FretView.app
```

It takes MIDI input directly (Options → Audio/MIDI Settings), launches in a
second, and you can attach a debugger to it like any normal program. Use it for
everything except host-specific behaviour.

## Attaching a debugger to a DAW

When you do need the DAW:

**Xcode:** Debug → Attach to Process → Live. Or set your plugin scheme's
executable to Live and hit Run.

**LLDB from a terminal:**

```bash
lldb -p $(pgrep -x Live)
```

Build in Debug (or RelWithDebInfo) so symbols exist. `COPY_PLUGIN_AFTER_BUILD`
means a rebuild is already in place — but **Live caches loaded plugins**, so
you generally need to remove the device and re-add it, or restart Live, to pick
up new code.

### When you can't attach

Logging is a legitimate fallback, but **never from `processBlock`** — I/O on
the audio thread is exactly the sin [chapter 4](04-the-audio-thread.md)
forbids, and it will introduce timing bugs that mask the one you're chasing.

Log from the message thread instead: set an atomic in `processBlock` and print
it from your timer callback.

## Validation tools

### `auval` — free, built into macOS

Validates the AU against Apple's own test suite:

```bash
auval -a                        # list every AU on the system
auval -v aumu Frtv Paul         # validate ours
```

The three codes are type, subtype, manufacturer. Type is `aumu` for an
instrument (music device), `aufx` for an effect. Subtype and manufacturer are
the `PLUGIN_CODE` and `PLUGIN_MANUFACTURER_CODE` from `CMakeLists.txt`.

It tests instantiation, parameters, buses, MIDI, and renders across sample
rates from 11 kHz to 192 kHz and buffer sizes from 64 to 4096:

```
Render Test at 4096 frames, sample rate: 192000 Hz
  PASS
Test MIDI
  PASS
AU VALIDATION SUCCEEDED.
```

Cheap and genuinely useful — run it before every release.

### `pluginval` — the standard for VST3

[Tracktion's pluginval](https://github.com/Tracktion/pluginval) is the
community standard. It runs strictness levels 1–10; level 5 is a good routine
bar, 10 is deliberately hostile.

```bash
pluginval --strictness-level 8 --validate ~/Library/Audio/Plug-Ins/VST3/FretView.vst3
```

It hammers exactly the things that break plugins in the wild: opening and
closing the editor repeatedly, changing sample rate mid-stream, calling methods
out of order, fuzzing parameters from a background thread, and checking for
allocations on the audio thread. Add it to CI.

### Sanitizers

```cmake
target_compile_options(fretview_tests PRIVATE -fsanitize=address,undefined)
target_link_options(fretview_tests PRIVATE -fsanitize=address,undefined)
```

- **ASan/UBSan** — memory errors and undefined behaviour. Run your tests under
  these routinely; they're nearly free on a test binary.
- **TSan** (`-fsanitize=thread`) — data races. Worth a run whenever you touch
  cross-thread code.
- **[RealtimeSanitizer](https://clang.llvm.org/docs/RealtimeSanitizer.html)** —
  recent Clang. Mark a function `[[clang::nonblocking]]` and it flags any
  allocation or lock inside it. Purpose-built for `processBlock`.

## Common failures

**Plugin doesn't appear in the DAW.**
In order of likelihood: the host hasn't rescanned (Live scans at launch or on
demand — Settings → Plug-Ins → Rescan, hold ⌥ for a full rescan); the format is
disabled in the host's settings; wrong architecture (`lipo -info`); the file
isn't in a scanned folder; it's quarantined (`xattr -d com.apple.quarantine`).

**Crashes on load, works standalone.**
Usually something assumed in a constructor that the host hasn't provided yet.
The host constructs your processor before calling `prepareToPlay` — sample rate
and buffer size are not known at construction time.

**Works in one DAW, not another.**
Bus layout negotiation. Check `isBusesLayoutSupported` — hosts probe different
configurations, and hosts that get a rejection for everything they try will
give up silently.

**Stuck notes.**
Missing `isAllNotesOff()` handling, or a note-on with velocity 0 treated as a
note-on. See [chapter 5](05-midi.md).

**Intermittent clicks under load.**
Something in `processBlock` allocates or locks. Re-read the checklist at the end
of [chapter 4](04-the-audio-thread.md).

**UI freezes, audio keeps playing.**
The message thread is blocked. Usually work that belongs on a background thread,
or a timer callback doing too much. FretView's diff-before-searching guard
exists for exactly this reason.

**State doesn't restore.**
`setStateInformation` is failing silently on data from a previous version.
Validate, and default every key.

## A pre-release checklist

- [ ] `fretview_tests` passes
- [ ] `auval` passes (AU)
- [ ] `pluginval` at strictness 8+ passes (VST3)
- [ ] Universal binary — `lipo -info` shows both architectures
- [ ] Open and close the editor 20 times; no crash, no leak
- [ ] Save a session, quit, reopen — state restored
- [ ] Two instances at once behave independently
- [ ] Works at 32-sample and 4096-sample buffer sizes
- [ ] Tested in more than one host

---

**Previous:** [← State and parameters](07-state-and-parameters.md) ·
**Back to:** [Contents](README.md)
