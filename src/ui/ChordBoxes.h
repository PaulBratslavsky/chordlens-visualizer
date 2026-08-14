#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

#include "core/Music.h"
#include "core/Voicings.h"

/**
 * A row of chord diagrams — the grips a guitarist could use for the chord
 * being played, side by side.
 *
 * The neck view (FretboardComponent) answers "where on the neck?"; a diagram
 * answers "what do my fingers do?". Several fit in the space one neck would
 * take, which is the point: comparing four grips at a glance is the thing a
 * player actually wants, and stepping through them one at a time is not.
 *
 * Orientation follows the chord-book convention: strings vertical with the low
 * string on the left, frets across, nut at the top.
 *
 * Like FretboardComponent, this owns no theory. It is handed voicings and
 * draws them.
 */
class ChordBoxes : public juce::Component {
public:
    ChordBoxes() = default;

    void setVoicings(const std::vector<fretview::Voicing>& voicings,
                     const fretview::Tuning& tuning);
    void clear();

    void paint(juce::Graphics& g) override;

private:
    void paintBox(juce::Graphics& g, const fretview::Voicing& voicing,
                  juce::Rectangle<float> bounds) const;

    std::vector<fretview::Voicing> voicings;
    fretview::Tuning tuning{fretview::kStandardGuitar};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChordBoxes)
};
