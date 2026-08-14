#include "core/Chords.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <set>

#include "core/Music.h"

namespace fretview {
namespace {

/**
 * Rank encodes how ordinary a reading is, and does the job ChordLens's
 * `commonnessPenalty` did: triads and sevenths first, extensions next,
 * altered and symmetrical chords last. B-D-G should come back as "G/B", not
 * as some augmented re-spelling that happens to fit the same three notes.
 */
const std::vector<Quality> kQualities = {
    // Triads.
    {"",       {0, 4, 7},            0},
    {"m",      {0, 3, 7},            0},
    // Sevenths.
    {"7",      {0, 4, 7, 10},        1},
    {"maj7",   {0, 4, 7, 11},        1},
    {"m7",     {0, 3, 7, 10},        1},
    // Suspensions and sixths.
    {"sus4",   {0, 5, 7},            2},
    {"sus2",   {0, 2, 7},            2},
    {"6",      {0, 4, 7, 9},         2},
    {"m6",     {0, 3, 7, 9},         2},
    {"5",      {0, 7},               3},
    // Extensions.
    {"add9",   {0, 2, 4, 7},         3},
    {"madd9",  {0, 2, 3, 7},         3},
    {"9",      {0, 2, 4, 7, 10},     3},
    {"maj9",   {0, 2, 4, 7, 11},     3},
    {"m9",     {0, 2, 3, 7, 10},     3},
    {"6/9",    {0, 2, 4, 7, 9},      4},
    {"7sus4",  {0, 5, 7, 10},        4},
    {"11",     {0, 2, 5, 7, 10},     4},
    {"13",     {0, 2, 4, 7, 9, 10},  4},
    {"mMaj7",  {0, 3, 7, 11},        5},
    // Diminished, augmented, altered: real chords, but a last resort when
    // something plainer fits the same notes.
    {"m7b5",   {0, 3, 6, 10},        6},
    {"dim",    {0, 3, 6},            7},
    {"dim7",   {0, 3, 6, 9},         7},
    {"aug",    {0, 4, 8},            7},
    {"7b9",    {0, 1, 4, 7, 10},     8},
    {"7#9",    {0, 3, 4, 7, 10},     8},
    {"7#5",    {0, 4, 8, 10},        8},
    {"7b5",    {0, 4, 6, 10},        8},
};

/** Distinct pitch-classes of `pitches`, ascending. */
std::vector<int> pitchClassesOf(const std::vector<int>& pitches) {
    std::set<int> pcs;
    for (int p : pitches) pcs.insert(pitchClass(p));
    return {pcs.begin(), pcs.end()};
}

}  // namespace

const std::vector<Quality>& qualities() { return kQualities; }

DetectedChord detectChord(const std::vector<int>& pitches, bool useFlats) {
    DetectedChord out;
    if (pitches.empty()) return out;

    out.pitches = pitches;
    std::sort(out.pitches.begin(), out.pitches.end());
    for (int p : out.pitches) out.noteNames.push_back(noteName(p, useFlats));
    out.bassPc = pitchClass(out.pitches.front());

    const std::vector<int> pcs = pitchClassesOf(out.pitches);

    // Try each held pitch-class as the root and keep the most ordinary match.
    // A root that is also the bass wins ties, so a chord in root position is
    // never reported as an inversion of something else.
    int bestRank = std::numeric_limits<int>::max();
    const Quality* bestQuality = nullptr;
    int bestRoot = 0;

    for (int root : pcs) {
        std::vector<int> intervals;
        intervals.reserve(pcs.size());
        for (int pc : pcs) intervals.push_back(pitchClass(pc - root));
        std::sort(intervals.begin(), intervals.end());

        for (const auto& quality : kQualities) {
            if (quality.intervals != intervals) continue;
            const int rank = quality.rank * 2 + (root == out.bassPc ? 0 : 1);
            if (rank < bestRank) {
                bestRank = rank;
                bestQuality = &quality;
                bestRoot = root;
            }
            break;  // At most one quality can match a given interval set.
        }
    }

    if (bestQuality == nullptr) return out;  // No match: caller shows note names.

    out.symbol = pitchClassName(bestRoot, useFlats) + bestQuality->suffix;
    if (bestRoot != out.bassPc) {
        out.symbol += "/" + pitchClassName(out.bassPc, useFlats);
    }
    return out;
}

std::optional<ChordSpec> parseChord(const std::string& symbol) {
    if (symbol.empty()) return std::nullopt;

    // "6/9" contains a slash that is part of the quality, not a bass note. A
    // real slash bass is the last one and names a note, so scan from the right.
    const auto lastSlash = symbol.rfind('/');
    std::string body = symbol;
    std::string bassName;
    if (lastSlash != std::string::npos && lastSlash + 1 < symbol.size() &&
        std::isalpha(static_cast<unsigned char>(symbol[lastSlash + 1]))) {
        body = symbol.substr(0, lastSlash);
        bassName = symbol.substr(lastSlash + 1);
    }

    // Parse the root: a letter, then an optional accidental.
    const auto noteToPc = [](const std::string& name) -> std::optional<int> {
        if (name.empty()) return std::nullopt;
        static const int kLetterPc[] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G
        const char letter = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        if (letter < 'A' || letter > 'G') return std::nullopt;
        int pc = kLetterPc[letter - 'A'];
        size_t i = 1;
        while (i < name.size() && (name[i] == '#' || name[i] == 'b')) {
            pc += (name[i] == '#') ? 1 : -1;
            ++i;
        }
        if (i != name.size()) return std::nullopt;  // trailing junk
        return pitchClass(pc);
    };

    // The root is the longest leading run of letter+accidentals.
    size_t rootLen = 1;
    while (rootLen < body.size() && (body[rootLen] == '#' || body[rootLen] == 'b')) ++rootLen;
    const auto rootPc = noteToPc(body.substr(0, rootLen));
    if (!rootPc) return std::nullopt;

    const std::string suffix = body.substr(rootLen);
    const Quality* quality = nullptr;
    for (const auto& q : kQualities) {
        if (suffix == q.suffix) {
            quality = &q;
            break;
        }
    }
    if (quality == nullptr) return std::nullopt;

    ChordSpec spec;
    spec.rootPc = *rootPc;
    for (int interval : quality->intervals) {
        spec.pcs.push_back(pitchClass(*rootPc + interval));
    }
    spec.bassPc = *rootPc;
    if (!bassName.empty()) {
        const auto bassPc = noteToPc(bassName);
        if (!bassPc) return std::nullopt;
        spec.bassPc = *bassPc;
        spec.bassIsExplicit = true;
    }

    // The fifth is the first thing a guitarist drops when strings run out, but
    // only on a chord that still says what it is without one.
    if (quality->intervals.size() >= 4) {
        const auto fifth = std::find(quality->intervals.begin(), quality->intervals.end(), 7);
        if (fifth != quality->intervals.end()) {
            const int fifthPc = pitchClass(*rootPc + 7);
            if (fifthPc != spec.rootPc && fifthPc != spec.bassPc) {
                spec.omittablePc = fifthPc;
            }
        }
    }

    return spec;
}

}  // namespace fretview
