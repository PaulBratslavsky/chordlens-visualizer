// Fretboard geometry and note naming. Pure functions, no state, no JUCE.
//
// Ported from ChordLens's lib/music.ts. The fretboard half of that file came
// across nearly unchanged; the chord-detection half needed rewriting because
// it leaned on `tonal`, and lives in Chords.h instead.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fretview {

/** Semitones above C for each string, low to high. */
using Tuning = std::vector<int>;

/** Standard guitar tuning, E2 A2 D3 G3 B3 E4. */
inline const Tuning kStandardGuitar{40, 45, 50, 55, 59, 64};
inline const Tuning kDropD{38, 45, 50, 55, 59, 64};
inline const Tuning kDadgad{38, 45, 50, 55, 57, 62};
inline const Tuning kStandardBass{28, 33, 38, 43};

/** How many frets the display and the voicing search consider. */
inline constexpr int kDefaultFretCount = 15;

/** Ableton and most DAWs call MIDI 60 "C3"; tonal's default was the same. */
inline constexpr int kOctaveOffset = -2;

/** MIDI pitch -> pitch class 0..11 (C=0). Correct for negative input too. */
inline int pitchClass(int pitch) { return ((pitch % 12) + 12) % 12; }

/** Note name without octave, e.g. 61 -> "C#" (or "Db" with useFlats). */
std::string pitchClassName(int pitch, bool useFlats = false);

/** Note name with octave, e.g. 60 -> "C3". */
std::string noteName(int pitch, bool useFlats = false);

/** A place to put a finger. */
struct FretPosition {
    int string;  ///< 0 = lowest-pitched string.
    int fret;    ///< 0 = open.

    bool operator==(const FretPosition& o) const {
        return string == o.string && fret == o.fret;
    }
};

/**
 * Every position on the neck sounding one of `heldPitches`' pitch-classes.
 *
 * This is "Notes" mode: it answers "where does this note live?" and lights all
 * of them, rather than guessing which one a guitarist would pick.
 */
std::vector<FretPosition> fretPositionsFor(const std::vector<int>& heldPitches,
                                           const Tuning& tuning,
                                           int fretCount = kDefaultFretCount);

/**
 * Keep one position per pitch-class -- the lowest by fret, then by string -- so
 * a note reachable several ways inside a box shows a single dot.
 */
std::vector<FretPosition> onePerPitchClass(const std::vector<FretPosition>& positions,
                                           const Tuning& tuning);

}  // namespace fretview
