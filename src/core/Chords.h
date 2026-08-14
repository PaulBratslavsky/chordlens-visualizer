// Chord detection and chord-symbol parsing.
//
// ChordLens got both from `tonal`. There is no equivalent C++ library worth
// pulling in for this, so both directions are written here against one shared
// table of chord qualities. That table being shared is the point: every symbol
// this module *emits* is a symbol it can *parse*, so the voicing search can
// never be handed a chord it doesn't understand.

#pragma once

#include <optional>
#include <string>
#include <vector>

namespace fretview {

/**
 * A chord quality: its suffix, and its intervals in semitones above the root.
 * `rank` breaks ties in detection -- lower is the more everyday reading.
 */
struct Quality {
    const char* suffix;
    std::vector<int> intervals;
    int rank;
};

/** The table both detection and parsing work from. */
const std::vector<Quality>& qualities();

/** What a voicing has to cover. The output of parsing, input to the search. */
struct ChordSpec {
    std::vector<int> pcs;      ///< Every pitch-class in the chord.
    int rootPc = 0;
    int bassPc = 0;            ///< Required in the bass; the root unless slashed.
    bool bassIsExplicit = false;  ///< True when a slash named the bass.
    std::optional<int> omittablePc;  ///< The fifth, on chords rich enough to spare it.
};

/** The result of looking at a handful of held notes. */
struct DetectedChord {
    std::vector<int> pitches;    ///< Sorted low to high.
    std::vector<std::string> noteNames;
    std::string symbol;          ///< Empty when nothing matched.
    int bassPc = 0;
};

/**
 * Name the chord formed by a set of held MIDI pitches.
 *
 * Tries every held pitch-class as a root, matches the resulting interval set
 * against the table, and prefers the common reading over an exotic
 * re-spelling. An unmatched set yields an empty symbol -- callers fall back to
 * showing note names, as ChordLens does.
 */
DetectedChord detectChord(const std::vector<int>& pitches, bool useFlats = false);

/**
 * Expand a chord symbol into the pitch-classes a voicing must cover.
 * Handles the slash itself so a named bass survives as a hard constraint.
 * Returns nullopt for a symbol this module can't read.
 */
std::optional<ChordSpec> parseChord(const std::string& symbol);

}  // namespace fretview
