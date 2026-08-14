# 2. The build

Plugin builds look intimidating because one source tree produces several
different binaries with different entry points. CMake plus JUCE handles that
for you, but it helps to know what it's doing.

## The minimum

```cmake
cmake_minimum_required(VERSION 3.22)
project(FretView VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

add_subdirectory(JUCE)          # JUCE's own CMake, cloned into ./JUCE

juce_add_plugin(FretView ...)   # the magic
target_sources(FretView PRIVATE ...)
target_link_libraries(FretView PRIVATE juce::juce_audio_utils ...)
```

`add_subdirectory(JUCE)` pulls in JUCE's build system and defines the
`juce::*` targets and the `juce_add_plugin` function.

## What `juce_add_plugin` generates

It does not create one target. It creates several:

```
FretView                shared code — your actual compiled sources
FretView_VST3           the VST3 wrapper + bundle
FretView_AU             the AU wrapper + bundle
FretView_Standalone     a self-contained .app
```

`target_sources(FretView PRIVATE ...)` adds your files to the **shared** target,
and each format target links it inside a format-specific wrapper with the
correct entry point. That's how one implementation becomes three binaries.

Build one, or all:

```bash
cmake --build build --target FretView_VST3 -j8
cmake --build build -j8                       # everything
```

### The arguments that matter

From this project's `CMakeLists.txt`:

```cmake
juce_add_plugin(FretView
    COMPANY_NAME "Paul"
    BUNDLE_ID com.paul.fretview
    IS_SYNTH TRUE                  # ← see below
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE Paul  # exactly 4 chars, one uppercase
    PLUGIN_CODE Frtv               # exactly 4 chars, one uppercase
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "FretView")
```

**`IS_SYNTH TRUE`** is the load-bearing one, and it's why FretView works in Live
at all. It declares the plugin an instrument rather than an effect, which is
the only way Ableton hands it a track's MIDI. [Chapter 5](05-midi.md) covers
why. It also changes the AU type to `aumu` and the VST3 category to
`Instrument`, which is how hosts decide where to file you in their browser.

**`PLUGIN_CODE` / `PLUGIN_MANUFACTURER_CODE`** are four-character identifiers
inherited from Apple's old OSType convention. They must be exactly four
characters with at least one uppercase, and they identify your plugin to the
host. Two plugins sharing a code will collide in the host's database. Change
them for a new plugin; don't change them after release.

**`COPY_PLUGIN_AFTER_BUILD TRUE`** installs to
`~/Library/Audio/Plug-Ins/...` on every build. Convenient while developing; you
would ship an installer instead.

## Universal binaries on macOS

```cmake
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)
endif()
```

Build both architectures. A DAW running under Rosetta cannot load an
`arm64`-only plugin, and it will not tell you why — the plugin simply won't
appear.

While iterating, a single-architecture debug build is roughly twice as fast:

```bash
cmake -B build-debug -S . -DCMAKE_BUILD_TYPE=Debug -DCMAKE_OSX_ARCHITECTURES=arm64
```

Keep it in a separate build directory from your release build, as this project
does (`build-core` for fast iteration, `build` for the real thing).

## Structuring for fast feedback

The most useful build decision in this project has nothing to do with plugins:

```cmake
add_library(fretview_core STATIC
    src/core/Music.cpp
    src/core/Chords.cpp
    src/core/Voicings.cpp)
target_include_directories(fretview_core PUBLIC src)
```

The music theory is a plain static library with **no JUCE dependency**. It
links into the plugin, and also into a test binary that builds and runs in
seconds:

```bash
cmake --build build --target fretview_tests && ./build/tests/fretview_tests
# All tests passed (1314 assertions in 40 test cases)
```

Without this split, the only way to check whether a chord-shape search was
correct would be to build a plugin, load Ableton, and play a chord. With it,
the loop is a few seconds and fully automated.

**Generalise this.** Whatever your plugin does — a filter, a sequencer, a
tuner — the part that is *pure logic* should live somewhere that doesn't need a
host to run. It will be the difference between a project you can develop
confidently and one you can only poke at.

## Dependencies

JUCE is cloned into the tree here; Catch2 is fetched by CMake:

```cmake
include(FetchContent)
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)
```

Pin tags rather than tracking a branch. JUCE in particular makes breaking
changes between major versions, and a plugin that silently stops compiling
after a `git pull` is a bad afternoon.

## Common build failures

| Symptom | Cause |
|---|---|
| `Cannot find source file` at configure time | A file listed in `target_sources` doesn't exist yet. Configure runs before compile. |
| Plugin builds but the DAW never lists it | Wrong architecture, or the DAW hasn't rescanned. Check `lipo -info`, then rescan. |
| `juce_add_plugin` not found | `add_subdirectory(JUCE)` missing or pointing at the wrong path. |
| Duplicate symbol errors on `createPluginFilter` | Defined in more than one translation unit. It belongs in exactly one `.cpp`. |
| Standalone runs, VST3 crashes on load | Usually a static initialisation order problem, or state assumed in a constructor that the host hasn't provided yet. |

---

**Previous:** [← What a plugin actually is](01-what-is-a-plugin.md) ·
**Next:** [Processor and Editor →](03-processor-and-editor.md)
