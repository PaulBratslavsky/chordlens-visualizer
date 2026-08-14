#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>

#include "plugin/PluginProcessor.h"
#include "ui/ChordBoxes.h"
#include "ui/FretboardComponent.h"
#include "ui/PianoComponent.h"

/**
 * The editor: the half of a plugin the user sees.
 *
 * The host may create and destroy this at any time -- closing the plugin
 * window deletes it while the processor keeps running -- so it owns no state
 * that matters. Everything worth keeping lives in the processor.
 *
 * This is also where all the expensive work happens. The timer polls the
 * processor's note bitmask 30 times a second; when the set of held notes
 * actually changes, it runs chord detection and the voicing search. Both
 * allocate and both take real time, which is exactly why neither may go
 * anywhere near processBlock().
 */
class FretViewAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     private juce::Timer {
public:
    explicit FretViewAudioProcessorEditor(FretViewAudioProcessor&);
    ~FretViewAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    /** Recompute the display. Called only when the held notes changed. */
    void refresh(const std::vector<int>& notes);

    const fretview::Tuning& currentTuning() const;

    FretViewAudioProcessor& processor;

    juce::TextButton guitarButton{"Guitar"};
    juce::TextButton pianoButton{"Piano"};
    juce::TextButton notesModeButton{"Notes"};
    juce::TextButton shapesModeButton{"Shapes"};
    juce::TextButton neckModeButton{"Neck"};
    juce::ToggleButton noteNamesButton{"Note names"};
    juce::ComboBox tuningBox;
    juce::Label chordLabel;
    juce::Label notesLabel;

    /** Exactly one of these is visible at a time. */
    FretboardComponent fretboard;
    ChordBoxes chordBoxes;
    PianoComponent piano;

    /** Last state rendered, so the timer can skip work when nothing changed. */
    std::vector<int> lastNotes;
    int lastInstrument = -1;
    int lastMode = -1;
    int lastTuningIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FretViewAudioProcessorEditor)
};
