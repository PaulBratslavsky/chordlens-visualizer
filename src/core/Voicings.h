// Guitar chord-shape search: turn a chord symbol into ranked, playable
// fingerings. Pure, no JUCE, no threads.
//
// Ported from ChordLens's lib/voicings.ts, weights and reasoning intact.
//
// "Notes" mode (Music.h) lights every position matching a held pitch. This
// answers the guitarist's question instead: what do I actually grab? It
// searches real fingerings (a fret or a mute per string), throws out the ones
// a hand can't play, and ranks what's left easiest-first.
//
// THREADING: this search is a few hundred thousand combinations. That is
// nothing once per chord change and far too much per MIDI event -- and it
// allocates. It must never run on the audio thread. The editor calls it from
// its timer callback; see PluginEditor.cpp.

#pragma once

#include <string>
#include <vector>

#include "core/Music.h"

namespace fretview {

/** Sentinel for a string that isn't played. */
inline constexpr int kMuted = -1;

struct Voicing {
    /** Fret per string, low to high. kMuted (-1) = not played, 0 = open. */
    std::vector<int> frets;
    /** Lowest fretted fret -- where the hand sits. 0 for an all-open shape. */
    int position = 0;
    /** Index barre at `position` spanning strings [from, to]; valid only if hasBarre. */
    bool hasBarre = false;
    int barreFret = 0;
    int barreFrom = 0;
    int barreTo = 0;
    /** Fingers needed, counting a barre as one. */
    int fingers = 0;
    /** Lower is easier to play. Shapes come back sorted ascending. */
    double score = 0.0;
};

/** Render a shape the way guitarists write it, e.g. "x32010". */
std::string voicingToString(const Voicing& voicing);

/**
 * Playable fingerings for `symbol` on `tuning`, spread across the neck.
 *
 * Searches each hand position independently -- for every anchor fret, every
 * combination of chord tones (or a mute) reachable without shifting -- then
 * filters to what a hand can hold and ranks the survivors. Returns {} for a
 * symbol Chords.h can't parse.
 *
 * Results are cached per (symbol, tuning, fretCount). NOT thread-safe: call
 * from one thread only (the UI thread).
 */
std::vector<Voicing> voicingsFor(const std::string& symbol, const Tuning& tuning,
                                 int fretCount = kDefaultFretCount, int limit = 8);

}  // namespace fretview
