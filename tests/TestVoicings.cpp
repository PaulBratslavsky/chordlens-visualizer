// Ported from ChordLens's voicings.test.ts.
//
// These cases are the reason the port is trustworthy: they already pass
// against a working TypeScript implementation, so they check this C++ against
// something real rather than against our own expectations of it.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>

#include "core/Music.h"
#include "core/Voicings.h"

using namespace fretview;

namespace {

std::vector<Voicing> guitar(const std::string& symbol) {
    return voicingsFor(symbol, kStandardGuitar, kDefaultFretCount);
}

std::vector<std::string> charts(const std::string& symbol) {
    std::vector<std::string> out;
    for (const auto& v : guitar(symbol)) out.push_back(voicingToString(v));
    return out;
}

bool contains(const std::vector<std::string>& haystack, const std::string& needle) {
    return std::find(haystack.begin(), haystack.end(), needle) != haystack.end();
}

/** Index of the lowest sounding string. */
int lowestSounding(const Voicing& v) {
    for (int s = 0; s < static_cast<int>(v.frets.size()); ++s) {
        if (v.frets[s] >= 0) return s;
    }
    return -1;
}

}  // namespace

TEST_CASE("the canonical open grip ranks first", "[voicings]") {
    // Unambiguous open chords: the shape everyone actually plays must win.
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"C", "x32010"}, {"D", "xx0232"},  {"Am", "x02210"}, {"Em", "022000"},
        {"E", "022100"}, {"A", "x02220"},  {"G7", "320001"},
    };
    for (const auto& [symbol, expected] : cases) {
        INFO("chord " << symbol);
        const auto shapes = guitar(symbol);
        REQUIRE_FALSE(shapes.empty());
        CHECK(voicingToString(shapes[0]) == expected);
    }
}

TEST_CASE("the full barre shape is offered", "[voicings]") {
    // Barre chords have a legitimately easier partial grip that may outrank the
    // full shape (xx3211 vs 133211). Require the canonical shape to be offered,
    // not to win.
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"F", "133211"}, {"Bm", "x24432"}, {"F#m", "244222"}, {"Bb", "x13331"},
    };
    for (const auto& [symbol, expected] : cases) {
        INFO("chord " << symbol);
        CHECK(contains(charts(symbol), expected));
    }
}

TEST_CASE("every offered shape is playable", "[voicings]") {
    const std::vector<std::string> symbols = {"C",  "D",     "Am",   "F",
                                              "Bm", "G7",    "Cmaj7", "Ddim",
                                              "Eaug", "A7sus4"};

    for (const auto& symbol : symbols) {
        INFO("chord " << symbol);
        for (const auto& v : guitar(symbol)) {
            INFO("shape " << voicingToString(v));

            CHECK(v.fingers <= 4);

            std::vector<int> fretted;
            for (int f : v.frets) {
                if (f > 0) fretted.push_back(f);
            }
            if (fretted.size() >= 2) {
                const int span = *std::max_element(fretted.begin(), fretted.end()) -
                                 *std::min_element(fretted.begin(), fretted.end());
                CHECK(span <= 4);
            }

            const auto sounding =
                std::count_if(v.frets.begin(), v.frets.end(), [](int f) { return f >= 0; });
            CHECK(sounding >= 3);
        }
    }
}

TEST_CASE("only chord tones sound", "[voicings]") {
    const std::set<int> cMajor = {0, 4, 7};  // C E G
    for (const auto& v : guitar("C")) {
        INFO("shape " << voicingToString(v));
        for (int s = 0; s < static_cast<int>(v.frets.size()); ++s) {
            if (v.frets[s] < 0) continue;
            CHECK(cMajor.count(pitchClass(kStandardGuitar[s] + v.frets[s])) == 1);
        }
    }
}

TEST_CASE("the root is in the bass on the top-ranked shape", "[voicings]") {
    const auto best = guitar("D")[0];
    const int lowest = lowestSounding(best);
    CHECK(pitchClass(kStandardGuitar[lowest] + best.frets[lowest]) == 2);  // D
}

TEST_CASE("a slash chord keeps its named bass on every shape", "[voicings]") {
    const auto shapes = guitar("G/B");
    REQUIRE_FALSE(shapes.empty());
    for (const auto& v : shapes) {
        INFO("shape " << voicingToString(v));
        const int lowest = lowestSounding(v);
        CHECK(pitchClass(kStandardGuitar[lowest] + v.frets[lowest]) == 11);  // B
    }
}

TEST_CASE("shapes walk up the neck instead of shuffling one hand position",
          "[voicings]") {
    std::vector<int> slots;
    for (const auto& v : guitar("C")) {
        const bool hasOpen = std::find(v.frets.begin(), v.frets.end(), 0) != v.frets.end();
        slots.push_back(hasOpen ? 0 : v.position);
    }
    CHECK(std::is_sorted(slots.begin(), slots.end()));
    // Every entry is a distinct hand position -- no eight ways to fret open C.
    CHECK(std::set<int>(slots.begin(), slots.end()).size() == slots.size());
}

TEST_CASE("grips are offered well up the neck, not just at the nut", "[voicings]") {
    // The whole point: something to play along with wherever your hand is.
    for (const auto& symbol : {"C", "G", "Am", "F", "D"}) {
        INFO("chord " << symbol);
        int highest = 0;
        for (const auto& v : guitar(symbol)) highest = std::max(highest, v.position);
        CHECK(highest >= 5);
    }
}

TEST_CASE("the lead shape sits at or near the nut", "[voicings]") {
    CHECK(guitar("C")[0].frets == std::vector<int>{-1, 3, 2, 0, 1, 0});
    CHECK(guitar("G")[0].frets == std::vector<int>{3, 2, 0, 0, 0, 3});
}

TEST_CASE("shapes are distinct", "[voicings]") {
    const auto c = charts("C");
    CHECK(std::set<std::string>(c.begin(), c.end()).size() == c.size());
}

TEST_CASE("the C shapes match the ones ChordLens documents", "[voicings]") {
    // The README's worked example: the CAGED shapes fall out of the search.
    const auto c = charts("C");
    CHECK(contains(c, "x32010"));
    CHECK(contains(c, "x35553"));
    CHECK(contains(c, "8aa988"));
}

TEST_CASE("the index barre on F is reported", "[voicings][barre]") {
    const auto shapes = guitar("F");
    const auto it = std::find_if(shapes.begin(), shapes.end(), [](const Voicing& v) {
        return voicingToString(v) == "133211";
    });
    REQUIRE(it != shapes.end());
    CHECK(it->hasBarre);
    CHECK(it->barreFret == 1);
    CHECK(it->barreFrom == 0);
    CHECK(it->barreTo == 5);
    CHECK(it->fingers == 4);
}

TEST_CASE("an open chord reports no barre", "[voicings][barre]") {
    CHECK_FALSE(guitar("C")[0].hasBarre);
}

TEST_CASE("a lower open string inside the span rules out a barre",
          "[voicings][barre]") {
    // The finger would stop that string, so the shape isn't barred -- it's
    // impossible.
    for (const auto& v : guitar("Bm")) {
        if (!v.hasBarre) continue;
        for (int s = v.barreFrom; s <= v.barreTo; ++s) {
            if (v.frets[s] < 0) continue;
            CHECK(v.frets[s] >= v.barreFret);
        }
    }
}

TEST_CASE("unparseable input yields nothing", "[voicings]") {
    CHECK(voicingsFor("", kStandardGuitar, kDefaultFretCount).empty());
    CHECK(voicingsFor("not-a-chord", kStandardGuitar, kDefaultFretCount).empty());
}

TEST_CASE("the limit is respected", "[voicings]") {
    CHECK(voicingsFor("C", kStandardGuitar, kDefaultFretCount, 3).size() == 3);
}

TEST_CASE("the search stays within the fret count", "[voicings]") {
    for (const auto& v : voicingsFor("C", kStandardGuitar, 5)) {
        for (int f : v.frets) CHECK(f <= 5);
    }
}
