#include "core/Music.h"

#include <map>
#include <set>

namespace fretview {
namespace {

const char* const kSharpNames[] = {"C",  "C#", "D",  "D#", "E",  "F",
                                   "F#", "G",  "G#", "A",  "A#", "B"};
const char* const kFlatNames[] = {"C",  "Db", "D",  "Eb", "E",  "F",
                                  "Gb", "G",  "Ab", "A",  "Bb", "B"};

}  // namespace

std::string pitchClassName(int pitch, bool useFlats) {
    return useFlats ? kFlatNames[pitchClass(pitch)] : kSharpNames[pitchClass(pitch)];
}

std::string noteName(int pitch, bool useFlats) {
    // Floor division: MIDI 0 is C-2, and pitches below C0 must not round toward
    // zero or the octave number jumps at the boundary.
    const int octave = (pitch >= 0 ? pitch / 12 : (pitch - 11) / 12) + kOctaveOffset;
    return pitchClassName(pitch, useFlats) + std::to_string(octave);
}

std::vector<FretPosition> fretPositionsFor(const std::vector<int>& heldPitches,
                                           const Tuning& tuning, int fretCount) {
    std::set<int> heldPcs;
    for (int p : heldPitches) heldPcs.insert(pitchClass(p));

    std::vector<FretPosition> positions;
    for (int string = 0; string < static_cast<int>(tuning.size()); ++string) {
        for (int fret = 0; fret <= fretCount; ++fret) {
            if (heldPcs.count(pitchClass(tuning[string] + fret))) {
                positions.push_back({string, fret});
            }
        }
    }
    return positions;
}

std::vector<FretPosition> onePerPitchClass(const std::vector<FretPosition>& positions,
                                           const Tuning& tuning) {
    std::map<int, FretPosition> byPc;
    for (const auto& p : positions) {
        const int pc = pitchClass(tuning[p.string] + p.fret);
        auto it = byPc.find(pc);
        if (it == byPc.end() || p.fret < it->second.fret ||
            (p.fret == it->second.fret && p.string < it->second.string)) {
            byPc[pc] = p;
        }
    }

    std::vector<FretPosition> out;
    out.reserve(byPc.size());
    for (const auto& [pc, position] : byPc) out.push_back(position);
    return out;
}

}  // namespace fretview
