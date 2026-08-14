#include "plugin/PluginEditor.h"

#include <array>

#include "core/Chords.h"
#include "core/Voicings.h"

namespace {

/** How many grips Chord mode offers at once. */
constexpr int kShapesShown = 5;

/** 30Hz: faster than the eye needs, far slower than MIDI arrives. */
constexpr int kRefreshHz = 30;

const std::vector<std::pair<const char*, const fretview::Tuning*>> kTunings = {
    {"Guitar (EADGBE)", &fretview::kStandardGuitar},
    {"Drop D", &fretview::kDropD},
    {"DADGAD", &fretview::kDadgad},
    {"Bass (EADG)", &fretview::kStandardBass},
};

const juce::Colour kBackground{0xff0e1014};

}  // namespace

FretViewAudioProcessorEditor::FretViewAudioProcessorEditor(FretViewAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p) {
    addAndMakeVisible(fretboard);
    addChildComponent(chordBoxes);   // shown only in Guitar + Chords
    addChildComponent(piano);        // shown only in Piano

    guitarButton.setClickingTogglesState(true);
    pianoButton.setClickingTogglesState(true);
    guitarButton.setRadioGroupId(2);
    pianoButton.setRadioGroupId(2);
    guitarButton.onClick = [this] { processor.instrument.store(0); };
    pianoButton.onClick = [this] { processor.instrument.store(1); };
    guitarButton.setToggleState(processor.instrument.load() == 0, juce::dontSendNotification);
    pianoButton.setToggleState(processor.instrument.load() == 1, juce::dontSendNotification);
    addAndMakeVisible(guitarButton);
    addAndMakeVisible(pianoButton);

    // Three guitar views: every position, the grips as diagrams, or the grips
    // boxed on one neck.
    const std::array<juce::TextButton*, 3> modeButtons{&notesModeButton, &shapesModeButton,
                                                       &neckModeButton};
    for (int i = 0; i < 3; ++i) {
        auto* button = modeButtons[static_cast<size_t>(i)];
        button->setClickingTogglesState(true);
        button->setRadioGroupId(1);
        button->onClick = [this, i] { processor.displayMode.store(i); };
        button->setToggleState(processor.displayMode.load() == i, juce::dontSendNotification);
        addAndMakeVisible(*button);
    }

    noteNamesButton.setToggleState(processor.showNoteNames.load(), juce::dontSendNotification);
    noteNamesButton.onClick = [this] {
        processor.showNoteNames.store(noteNamesButton.getToggleState());
        fretboard.setShowNoteNames(noteNamesButton.getToggleState());
        piano.setShowNoteNames(noteNamesButton.getToggleState());
    };
    addAndMakeVisible(noteNamesButton);

    for (int i = 0; i < static_cast<int>(kTunings.size()); ++i) {
        tuningBox.addItem(kTunings[static_cast<size_t>(i)].first, i + 1);
    }
    tuningBox.setSelectedId(processor.tuningIndex.load() + 1, juce::dontSendNotification);
    tuningBox.onChange = [this] { processor.tuningIndex.store(tuningBox.getSelectedId() - 1); };
    addAndMakeVisible(tuningBox);

    chordLabel.setFont(juce::FontOptions(30.0f, juce::Font::bold));
    chordLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    chordLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(chordLabel);

    notesLabel.setFont(juce::FontOptions(13.0f));
    notesLabel.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.55f));
    notesLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(notesLabel);

    fretboard.setShowNoteNames(processor.showNoteNames.load());
    piano.setShowNoteNames(processor.showNoteNames.load());

    setResizable(true, true);
    setResizeLimits(640, 320, 1800, 1000);
    setSize(980, 460);

    startTimerHz(kRefreshHz);
}

const fretview::Tuning& FretViewAudioProcessorEditor::currentTuning() const {
    const int index = juce::jlimit(0, static_cast<int>(kTunings.size()) - 1,
                                   processor.tuningIndex.load());
    return *kTunings[static_cast<size_t>(index)].second;
}

void FretViewAudioProcessorEditor::timerCallback() {
    const auto notes = processor.heldNotesSnapshot();
    const int instrument = processor.instrument.load();
    const int mode = processor.displayMode.load();
    const int tuningIndex = processor.tuningIndex.load();

    // Skip the expensive path when nothing the display depends on has moved.
    // Without this the voicing search would run 30 times a second on a chord
    // that is simply being held.
    if (notes == lastNotes && instrument == lastInstrument && mode == lastMode &&
        tuningIndex == lastTuningIndex) {
        return;
    }

    lastNotes = notes;
    lastInstrument = instrument;
    lastMode = mode;
    lastTuningIndex = tuningIndex;
    refresh(notes);
}

void FretViewAudioProcessorEditor::refresh(const std::vector<int>& notes) {
    const auto& tuning = currentTuning();
    const bool pianoMode = processor.instrument.load() == 1;

    // Notes/Chords and the tuning describe the fretboard, so they only apply
    // to the guitar. Hiding them beats leaving controls that do nothing.
    notesModeButton.setVisible(!pianoMode);
    shapesModeButton.setVisible(!pianoMode);
    neckModeButton.setVisible(!pianoMode);
    tuningBox.setVisible(!pianoMode);

    if (notes.empty()) {
        chordLabel.setText("", juce::dontSendNotification);
        notesLabel.setText("Play something", juce::dontSendNotification);
        fretboard.clear();
        chordBoxes.clear();
        piano.clear();
        fretboard.setVisible(!pianoMode);
        piano.setVisible(pianoMode);
        chordBoxes.setVisible(false);
        resized();
        return;
    }

    // Both of these allocate and search. Fine here -- this is the UI thread.
    const auto detected = fretview::detectChord(notes);

    chordLabel.setText(detected.symbol.empty() ? juce::String("--")
                                               : juce::String(detected.symbol),
                       juce::dontSendNotification);

    juce::StringArray names;
    for (const auto& name : detected.noteNames) names.add(name);
    notesLabel.setText(names.joinIntoString("  "), juce::dontSendNotification);

    if (pianoMode) {
        piano.setNotes(notes);
        piano.setVisible(true);
        fretboard.setVisible(false);
        chordBoxes.setVisible(false);
        resized();
        return;
    }

    const int mode = processor.displayMode.load();
    const auto voicings =
        mode != 0 && !detected.symbol.empty()
            ? fretview::voicingsFor(detected.symbol, tuning, fretview::kDefaultFretCount,
                                    kShapesShown)
            : std::vector<fretview::Voicing>{};

    piano.setVisible(false);

    if (mode == 1 && !voicings.empty()) {
        chordBoxes.setVoicings(voicings, tuning);
        chordBoxes.setVisible(true);
        fretboard.setVisible(false);
    } else if (mode == 2 && !voicings.empty()) {
        // Neck mode: every grip boxed on one neck, so you can see where they
        // sit relative to each other.
        fretboard.showVoicings(voicings, tuning);
        fretboard.setVisible(true);
        chordBoxes.setVisible(false);
    } else {
        // Notes mode, or a chord with no playable shape: light every position.
        // Falling back rather than showing an empty view matters -- a single
        // note has no chord symbol, and that is most of what a monitor sees.
        fretboard.showPositions(fretview::fretPositionsFor(notes, tuning), tuning);
        fretboard.setVisible(true);
        chordBoxes.setVisible(false);
    }

    resized();
}

void FretViewAudioProcessorEditor::paint(juce::Graphics& g) { g.fillAll(kBackground); }

void FretViewAudioProcessorEditor::resized() {
    auto bounds = getLocalBounds().reduced(10);

    auto header = bounds.removeFromTop(56);
    auto controls = header.removeFromRight(680);
    tuningBox.setBounds(controls.removeFromRight(150).reduced(2, 14));
    noteNamesButton.setBounds(controls.removeFromRight(100).reduced(2, 16));
    neckModeButton.setBounds(controls.removeFromRight(74).reduced(2, 14));
    shapesModeButton.setBounds(controls.removeFromRight(74).reduced(2, 14));
    notesModeButton.setBounds(controls.removeFromRight(74).reduced(2, 14));
    controls.removeFromRight(14);
    pianoButton.setBounds(controls.removeFromRight(70).reduced(2, 14));
    guitarButton.setBounds(controls.removeFromRight(70).reduced(2, 14));

    chordLabel.setBounds(header.removeFromTop(34));
    notesLabel.setBounds(header);

    bounds.removeFromTop(6);

    // All three fill the same space; only one is ever visible.
    fretboard.setBounds(bounds);
    chordBoxes.setBounds(bounds);
    piano.setBounds(bounds);
}
