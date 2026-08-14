cmake_minimum_required(VERSION 3.22)

project(FretView VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Universal binary: Ableton and other hosts may run natively on either arch.
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)
endif()

add_subdirectory(JUCE)

# ---------------------------------------------------------------------------
# core: the music theory. Pure C++, no JUCE, no plugin, no threads.
#
# Kept as its own library on purpose. It compiles into the fast unit-test
# binary as well as the plugin, so the hard logic (voicing search, chord
# detection) can be developed with a millisecond feedback loop instead of by
# reloading a plugin inside Ableton.
# ---------------------------------------------------------------------------
add_library(fretview_core STATIC
    src/core/Music.cpp
    src/core/Chords.cpp
    src/core/Voicings.cpp
)
target_include_directories(fretview_core PUBLIC src)

# ---------------------------------------------------------------------------
# The plugin itself.
#
# IS_SYNTH TRUE is the load-bearing choice: Ableton Live does not host
# third-party VST3 MIDI-effect plugins in the MIDI-effect slot, so a monitor
# has to present as an instrument to be handed the track's note stream. It
# produces silence -- the "instrument" is a display.
# ---------------------------------------------------------------------------
juce_add_plugin(FretView
    COMPANY_NAME "Paul"
    BUNDLE_ID com.paul.fretview
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE Paul
    PLUGIN_CODE Frtv
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "FretView"
)

target_sources(FretView PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp
    src/ui/FretboardComponent.cpp
    src/ui/ChordBoxes.cpp
    src/ui/PianoComponent.cpp
)

target_compile_definitions(FretView PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(FretView PRIVATE
    fretview_core
    juce::juce_audio_utils
PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

# Offline renderer: paints the fretboard to PNG with no host and no message
# loop, so drawing changes can be checked without loading a DAW.
juce_add_console_app(fretview_preview PRODUCT_NAME "fretview_preview")
target_sources(fretview_preview PRIVATE
    tools/RenderPreview.cpp
    src/ui/FretboardComponent.cpp
    src/ui/ChordBoxes.cpp
    src/ui/PianoComponent.cpp
)
target_compile_definitions(fretview_preview PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1
)
target_link_libraries(fretview_preview PRIVATE
    fretview_core
    juce::juce_gui_basics
    juce::juce_graphics
)

enable_testing()
add_subdirectory(tests)
