// Chord detection and symbol parsing -- the part written from scratch to
// replace `tonal`, so it needs the most testing of anything in core/.
//
// The round-trip test at the bottom is the important one: it enforces the
// contract that every symbol detection emits, parsing can read back.

#include <catch2/catch_test_macros.hpp>

#include <set>

#include "core/Chords.h"
#include "core/Music.h"

using namespace fretview;

namespace {
/** MIDI pitches for a chord rooted near middle C. */
constexpr int C3 = 60, D3 = 62, E3 = 64, F3 = 65, G3 = 67, A3 = 69, B3 = 71;
}  // namespace

TEST_CASE("triads are named", "[chords]") {
    CHECK(detectChord({C3, E3, G3}).symbol == "C");
    CHECK(detectChord({A3, C3 + 12, E3 + 12}).symbol == "Am");
    CHECK(detectChord({C3, D3 + 1, G3}).symbol == "Cm");     // C Eb G
    CHECK(detectChord({C3, F3, G3}).symbol == "Csus4");      // C F G
    CHECK(detectChord({C3, D3, G3}).symbol == "Csus2");      // C D G
}

TEST_CASE("sevenths are named", "[chords]") {
    CHECK(detectChord({C3, E3, G3, B3}).symbol == "Cmaj7");
    CHECK(detectChord({C3, E3, G3, B3 - 1}).symbol == "C7");
    CHECK(detectChord({A3, C3 + 12, E3 + 12, G3 + 12}).symbol == "Am7");
}

TEST_CASE("the everyday reading beats an exotic re-spelling", "[chords]") {
    // B-D-G is a G major triad in first inversion. tonal used to rank "Bm#5"
    // first; ChordLens penalised that, and the rank table does the same job.
    CHECK(detectChord({B3 - 12, D3, G3}).symbol == "G/B");
}

TEST_CASE("inversions are reported as slash chords", "[chords]") {
    CHECK(detectChord({E3, G3, C3 + 12}).symbol == "C/E");
    CHECK(detectChord({G3 - 12, C3, E3}).symbol == "C/G");
}

TEST_CASE("root position is not reported as an inversion", "[chords]") {
    const auto c = detectChord({C3, E3, G3});
    CHECK(c.symbol.find('/') == std::string::npos);
}

TEST_CASE("octave doublings do not change the name", "[chords]") {
    CHECK(detectChord({C3, E3, G3, C3 + 12, E3 + 12}).symbol == "C");
}

TEST_CASE("a set with no chord reading yields no symbol", "[chords]") {
    CHECK(detectChord({C3, C3 + 1, C3 + 2}).symbol.empty());  // chromatic cluster
    CHECK(detectChord({}).symbol.empty());
}

TEST_CASE("a single note has no chord symbol but keeps its name", "[chords]") {
    const auto one = detectChord({C3});
    CHECK(one.symbol.empty());
    CHECK(one.noteNames == std::vector<std::string>{"C3"});
}

TEST_CASE("the bass pitch-class comes from the lowest note", "[chords]") {
    CHECK(detectChord({E3, G3, C3 + 12}).bassPc == 4);  // E
}

TEST_CASE("parsing recovers the chord tones", "[chords]") {
    const auto c = parseChord("C");
    REQUIRE(c.has_value());
    CHECK(c->rootPc == 0);
    CHECK(c->bassPc == 0);
    CHECK_FALSE(c->bassIsExplicit);
    CHECK(c->pcs == std::vector<int>{0, 4, 7});
}

TEST_CASE("a slash names a mandatory bass", "[chords]") {
    const auto c = parseChord("G/B");
    REQUIRE(c.has_value());
    CHECK(c->rootPc == 7);
    CHECK(c->bassPc == 11);
    CHECK(c->bassIsExplicit);
}

TEST_CASE("the slash in 6/9 is not a bass note", "[chords]") {
    const auto c = parseChord("C6/9");
    REQUIRE(c.has_value());
    CHECK_FALSE(c->bassIsExplicit);
    CHECK(c->rootPc == 0);
}

TEST_CASE("the fifth is droppable only on chords rich enough to spare it",
          "[chords]") {
    // A triad needs all three tones; a seventh can lose its fifth and still
    // say what it is.
    CHECK_FALSE(parseChord("C")->omittablePc.has_value());
    CHECK(parseChord("Cmaj7")->omittablePc == 7);  // G
}

TEST_CASE("accidentals parse", "[chords]") {
    CHECK(parseChord("F#m")->rootPc == 6);
    CHECK(parseChord("Bb")->rootPc == 10);
    CHECK(parseChord("Ebmaj7")->rootPc == 3);
}

TEST_CASE("junk does not parse", "[chords]") {
    CHECK_FALSE(parseChord("").has_value());
    CHECK_FALSE(parseChord("not-a-chord").has_value());
    CHECK_FALSE(parseChord("H").has_value());
    CHECK_FALSE(parseChord("Cwobble").has_value());
}

TEST_CASE("every symbol detection emits, parsing can read back", "[chords]") {
    // The contract that keeps the voicing search from ever being handed a
    // chord it cannot understand. Sweep every quality at every root.
    for (int root = 0; root < 12; ++root) {
        for (const auto& quality : qualities()) {
            std::vector<int> pitches;
            for (int interval : quality.intervals) pitches.push_back(60 + root + interval);

            const auto detected = detectChord(pitches);
            INFO("root " << root << " quality '" << quality.suffix << "' -> '"
                         << detected.symbol << "'");
            REQUIRE_FALSE(detected.symbol.empty());

            const auto parsed = parseChord(detected.symbol);
            REQUIRE(parsed.has_value());

            // The named chord must contain exactly the pitch-classes played.
            std::set<int> played, recovered;
            for (int p : pitches) played.insert(pitchClass(p));
            for (int pc : parsed->pcs) recovered.insert(pc);
            CHECK(played == recovered);
        }
    }
}
