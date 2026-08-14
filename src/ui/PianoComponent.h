#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

/**
 * A keyboard showing exactly the notes being held.
 *
 * The other half of the question the fretboard answers. A neck shows every
 * place a note *could* be played, which is what makes it useful and also what
 * makes voicing hard to read there. A keyboard shows one place per pitch, so
 * the spacing between the notes — the voicing — is legible at a glance.
 *
 * Like the other views, it owns no theory: it is handed pitches and draws them.
 */
class PianoComponent : public juce::Component {
public:
    PianoComponent() = default;

    void setNotes(const std::vector<int>& pitches);
    void setShowNoteNames(bool shouldShow);
    void clear();

    void paint(juce::Graphics& g) override;

private:
    std::vector<int> notes;   ///< Sorted low to high.
    bool showNoteNames = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoComponent)
};
