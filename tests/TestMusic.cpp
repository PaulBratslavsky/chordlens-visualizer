// Ported from ChordLens's music.test.ts (the fretboard half).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "core/Music.h"

using namespace fretview;

TEST_CASE("pitch classes wrap in both directions", "[music]") {
    CHECK(pitchClass(60) == 0);
    CHECK(pitchClass(61) == 1);
    CHECK(pitchClass(0) == 0);
    CHECK(pitchClass(-1) == 11);
}

TEST_CASE("note names use Ableton's octave numbering", "[music]") {
    CHECK(noteName(60) == "C3");
    CHECK(noteName(61) == "C#3");
    CHECK(noteName(61, /*useFlats=*/true) == "Db3");
    CHECK(noteName(59) == "B2");
    CHECK(noteName(0) == "C-2");
}

TEST_CASE("an open string lights at fret 0", "[music]") {
    // Low E (MIDI 40) is string 0 open.
    const auto positions = fretPositionsFor({40}, kStandardGuitar, kDefaultFretCount);
    const bool hasOpenLowE =
        std::find(positions.begin(), positions.end(), FretPosition{0, 0}) != positions.end();
    CHECK(hasOpenLowE);
}

TEST_CASE("every position for a pitch-class lights up", "[music]") {
    // E appears on all six strings within 15 frets: open low E, 7th fret on A,
    // 2nd on D, 9th on G, 5th on B, open high E, plus octaves higher up.
    const auto positions = fretPositionsFor({64}, kStandardGuitar, kDefaultFretCount);
    for (const auto& p : positions) {
        CHECK(pitchClass(kStandardGuitar[p.string] + p.fret) == 4);  // E
    }
    // At least one per string.
    for (int s = 0; s < 6; ++s) {
        const bool onThisString = std::any_of(
            positions.begin(), positions.end(), [s](const FretPosition& p) { return p.string == s; });
        INFO("string " << s);
        CHECK(onThisString);
    }
}

TEST_CASE("octave doublings collapse to the same positions", "[music]") {
    // Notes mode works in pitch-classes, so E2 and E4 light the same dots.
    CHECK(fretPositionsFor({40}, kStandardGuitar, kDefaultFretCount).size() ==
          fretPositionsFor({64}, kStandardGuitar, kDefaultFretCount).size());
}

TEST_CASE("no held notes lights nothing", "[music]") {
    CHECK(fretPositionsFor({}, kStandardGuitar, kDefaultFretCount).empty());
}

TEST_CASE("onePerPitchClass keeps the lowest position for each note", "[music]") {
    const auto all = fretPositionsFor({60, 64, 67}, kStandardGuitar, kDefaultFretCount);
    const auto one = onePerPitchClass(all, kStandardGuitar);

    CHECK(one.size() == 3);  // C, E, G

    // Each surviving position is the lowest fret at which its pitch-class
    // appears anywhere on the neck.
    for (const auto& kept : one) {
        const int pc = pitchClass(kStandardGuitar[kept.string] + kept.fret);
        for (const auto& p : all) {
            if (pitchClass(kStandardGuitar[p.string] + p.fret) != pc) continue;
            CHECK((kept.fret < p.fret || (kept.fret == p.fret && kept.string <= p.string)));
        }
    }
}
