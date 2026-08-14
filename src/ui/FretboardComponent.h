#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

#include "core/Music.h"
#include "core/Voicings.h"

/**
 * Draws the neck and whatever is currently lit on it.
 *
 * Deliberately dumb: it owns no music theory and no timer. It is handed a set
 * of positions to light and it draws them. The editor decides what those are.
 * That split is what lets the theory be tested without a GUI at all.
 */
class FretboardComponent : public juce::Component {
public:
    FretboardComponent() = default;

    /** Notes mode: light every position, no shape boxed. */
    void showPositions(const std::vector<fretview::FretPosition>& positions,
                       const fretview::Tuning& tuning);

    /**
     * Neck mode: every grip for the chord, boxed and labelled on ONE neck.
     *
     * The diagram row (ChordBoxes) shows fingerings in isolation; this shows
     * where they sit relative to each other, so the neck reads as a map of the
     * chord rather than several separate pictures.
     */
    void showVoicings(const std::vector<fretview::Voicing>& voicings,
                      const fretview::Tuning& tuning);

    void clear();
    void setShowNoteNames(bool shouldShow);

    void paint(juce::Graphics& g) override;

private:
    void paintNeck(juce::Graphics& g, juce::Rectangle<float> neck) const;
    void paintDots(juce::Graphics& g, juce::Rectangle<float> neck) const;
    void paintVoicings(juce::Graphics& g, juce::Rectangle<float> neck) const;

    /** Centre of a position within the neck rectangle. */
    juce::Point<float> positionCentre(juce::Rectangle<float> neck, int string, int fret) const;

    std::vector<fretview::FretPosition> positions;
    fretview::Tuning tuning{fretview::kStandardGuitar};
    std::vector<fretview::Voicing> voicings;   ///< Set only in Neck mode.
    juce::String label;
    bool showNoteNames = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FretboardComponent)
};
