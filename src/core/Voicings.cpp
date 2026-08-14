#include "core/Voicings.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

#include "core/Chords.h"

namespace fretview {
namespace {

/** Frets a hand can cover without shifting position. */
constexpr int kSpan = 4;
/** A chord needs some body -- two strings is a dyad, not a shape. */
constexpr int kMinSounding = 3;
/** Four fingers, with a barre counting as one. */
constexpr int kMaxFingers = 4;
/** Muted strings *between* sounding ones are awkward; a couple is the ceiling. */
constexpr int kMaxInnerMutes = 2;
/**
 * Adjacent strings further apart than this leave an audible hole. Standard
 * tuning is fourths, so ordinary shapes routinely span a fifth or a sixth
 * between neighbours -- the open G chord puts a minor sixth between the B and
 * high E strings. Only a genuine skip is wider than this.
 */
constexpr int kMaxComfortableGap = 8;
/**
 * How far apart two offered shapes must sit before they count as different
 * places to put your hand. Shapes at the 1st and 3rd fret are the same reach;
 * offering both wastes a slot that a grip up the neck could have used.
 */
constexpr int kMinPositionGap = 3;

// Scoring weights. Roughly calibrated in "fingers": a barre costs about what an
// extra finger and a half does, and climbing the neck gets expensive fast --
// guitarists reach for the lowest grip that works.
constexpr double kCostPerFretUpTheNeck = 0.35;
constexpr double kCostBarre = 1.5;
constexpr double kCostMutedString = 1.5;
constexpr double kCostInnerMute = 2.0;
constexpr double kCostDroppedFifth = 1.5;
/**
 * Playing a chord tone other than the root in the bass. Steep on purpose: an
 * inversion is a different chord to the ear, so it has to beat the named shape
 * by a wide margin before it's what you meant.
 */
constexpr double kCostInversion = 4.0;
/** Two adjacent strings sounding the same pitch: a search artifact, not a voicing. */
constexpr double kCostUnison = 1.5;
/** A higher string sounding *below* the one beneath it. */
constexpr double kCostVoiceCrossing = 2.0;
/**
 * Two fingers pinned to one fret on strings a barre can't reach across --
 * something lower rings between them. Costs more than the barre it can't be.
 */
constexpr double kCostCrampedFret = 2.5;
/** Charged per fret of reach beyond a relaxed two-fret grip. */
constexpr double kCostPerStretchedFret = 1.0;
constexpr double kBonusOpenString = 0.5;

/**
 * Frets on one string that sound a chord tone, restricted to a hand position:
 * the open string (always reachable) plus anything in [base, base + kSpan].
 */
std::vector<int> candidateFrets(int open, const std::set<int>& chordPcs, int fretCount,
                                int base) {
    std::vector<int> frets;
    if (chordPcs.count(pitchClass(open))) frets.push_back(0);
    const int lo = std::max(1, base);
    const int hi = std::min(fretCount, base + kSpan);
    for (int fret = lo; fret <= hi; ++fret) {
        if (chordPcs.count(pitchClass(open + fret))) frets.push_back(fret);
    }
    return frets;
}

struct Barre {
    int fret, from, to;
};

/**
 * An index barre covers every string from the first to the last occurrence of
 * the lowest fretted fret. It's only real if nothing between those endpoints
 * sounds *below* the barre -- an open string in the middle would be stopped by
 * the finger, so that shape isn't barred, it's impossible.
 */
std::optional<Barre> findBarre(const std::vector<int>& frets) {
    int lowest = std::numeric_limits<int>::max();
    int frettedCount = 0;
    for (int f : frets) {
        if (f > 0) {
            lowest = std::min(lowest, f);
            ++frettedCount;
        }
    }
    if (frettedCount < 2) return std::nullopt;

    std::vector<int> at;
    for (int s = 0; s < static_cast<int>(frets.size()); ++s) {
        if (frets[s] == lowest) at.push_back(s);
    }
    if (at.size() < 2) return std::nullopt;

    const int from = at.front();
    const int to = at.back();
    for (int s = from; s <= to; ++s) {
        if (frets[s] == kMuted) continue;
        if (frets[s] < lowest) return std::nullopt;
    }
    return Barre{lowest, from, to};
}

/** Evaluate a candidate shape. Returns nullopt when a hand couldn't play it. */
std::optional<Voicing> evaluate(const std::vector<int>& frets, const Tuning& tuning,
                                const ChordSpec& spec) {
    std::vector<int> sounding;
    for (int s = 0; s < static_cast<int>(frets.size()); ++s) {
        if (frets[s] != kMuted) sounding.push_back(s);
    }
    if (static_cast<int>(sounding.size()) < kMinSounding) return std::nullopt;

    // The bass note decides what the chord is called. A slash bass is mandatory;
    // otherwise an inversion is allowed but pays for itself in the score.
    const int lowest = sounding.front();
    const int bassPc = pitchClass(tuning[lowest] + frets[lowest]);
    if (spec.bassIsExplicit && bassPc != spec.bassPc) return std::nullopt;
    if (!spec.bassIsExplicit && bassPc != spec.rootPc && spec.omittablePc &&
        *spec.omittablePc == bassPc) {
        return std::nullopt;  // never invert onto a note we'd otherwise drop
    }

    // Coverage: every chord tone present, give or take a droppable fifth.
    std::set<int> sounded;
    for (int s : sounding) sounded.insert(pitchClass(tuning[s] + frets[s]));
    bool droppedFifth = false;
    for (int pc : spec.pcs) {
        if (sounded.count(pc)) continue;
        if (spec.omittablePc && pc == *spec.omittablePc && !droppedFifth) {
            droppedFifth = true;
            continue;
        }
        return std::nullopt;
    }

    // Mutes between sounding strings mean skipping a string mid-strum.
    int innerMutes = 0;
    for (int s = sounding.front(); s < sounding.back(); ++s) {
        if (frets[s] == kMuted) ++innerMutes;
    }
    if (innerMutes > kMaxInnerMutes) return std::nullopt;

    // A guitarist barres when it's easier, not merely when it's possible: the
    // open D shape *could* be barred at the 2nd fret, but three fingers is less
    // work. Cost it both ways and keep the cheaper hand.
    std::vector<int> fretted;
    for (int f : frets) {
        if (f > 0) fretted.push_back(f);
    }
    const auto candidateBarre = findBarre(frets);
    const int plainFingers = static_cast<int>(fretted.size());
    int barreFingers = std::numeric_limits<int>::max();
    if (candidateBarre) {
        barreFingers = 1;
        for (int f : fretted) {
            if (f > candidateBarre->fret) ++barreFingers;
        }
    }
    const bool barreIsWorthIt =
        candidateBarre.has_value() &&
        (plainFingers > kMaxFingers || barreFingers + kCostBarre < plainFingers);

    const int fingers = barreIsWorthIt ? barreFingers : plainFingers;
    if (fingers > kMaxFingers) return std::nullopt;

    const int position =
        fretted.empty() ? 0 : *std::min_element(fretted.begin(), fretted.end());
    const int stretch =
        fretted.empty() ? 0 : *std::max_element(fretted.begin(), fretted.end()) - position;

    // Two fingers landing on the same fret across strings they can't be barred
    // across -- something lower sits between them -- is a cramped, unnatural grip.
    const bool doubledFret =
        !candidateBarre.has_value() &&
        std::count(fretted.begin(), fretted.end(), position) > 1;

    int openCount = 0;
    for (int s : sounding) {
        if (frets[s] == 0) ++openCount;
    }
    const int muteCount = static_cast<int>(frets.size() - sounding.size());

    // Spacing between adjacent sounding strings: too wide leaves a hole you can
    // hear, and zero means the same pitch twice for no gain.
    double spacingPenalty = 0.0;
    for (size_t i = 1; i < sounding.size(); ++i) {
        const int prev = tuning[sounding[i - 1]] + frets[sounding[i - 1]];
        const int next = tuning[sounding[i]] + frets[sounding[i]];
        if (next == prev) {
            spacingPenalty += kCostUnison;
        } else if (next < prev) {
            spacingPenalty += kCostVoiceCrossing;
        } else if (next - prev > kMaxComfortableGap) {
            spacingPenalty += (next - prev - kMaxComfortableGap) * 0.7;
        }
    }

    Voicing voicing;
    voicing.frets = frets;
    voicing.position = position;
    voicing.fingers = fingers;
    if (barreIsWorthIt) {
        voicing.hasBarre = true;
        voicing.barreFret = candidateBarre->fret;
        voicing.barreFrom = candidateBarre->from;
        voicing.barreTo = candidateBarre->to;
    }
    voicing.score = fingers + position * kCostPerFretUpTheNeck +
                    (barreIsWorthIt ? kCostBarre : 0.0) + muteCount * kCostMutedString +
                    innerMutes * kCostInnerMute - openCount * kBonusOpenString +
                    ((bassPc == spec.rootPc || spec.bassIsExplicit) ? 0.0 : kCostInversion) +
                    (droppedFifth ? kCostDroppedFifth : 0.0) +
                    (doubledFret ? kCostCrampedFret : 0.0) +
                    std::max(0, stretch - 2) * kCostPerStretchedFret + spacingPenalty;
    return voicing;
}

int soundingCount(const Voicing& v) {
    return static_cast<int>(std::count_if(v.frets.begin(), v.frets.end(),
                                          [](int f) { return f >= 0; }));
}

/**
 * Which hand position a shape belongs to. Anything ringing an open string is
 * played at the nut whatever fret it stops, so all open grips share a slot.
 */
int positionSlot(const Voicing& v) {
    return std::find(v.frets.begin(), v.frets.end(), 0) != v.frets.end() ? 0 : v.position;
}

/** Easiest first, then fuller, then lower -- a total order, so ties are stable. */
bool byPlayability(const Voicing& a, const Voicing& b) {
    if (a.score != b.score) return a.score < b.score;
    const int sa = soundingCount(a), sb = soundingCount(b);
    if (sa != sb) return sa > sb;
    return a.position < b.position;
}

/**
 * Keep the best shape in each hand position and hand them back in neck order.
 *
 * The raw ranking clusters badly: the eight best C shapes are eight ways to
 * fret the same open chord, one finger added or dropped. Someone flipping
 * through shapes to play along wants the opposite -- the best grip at the nut,
 * the best around the 3rd fret, the best at the 8th -- so the shapes walk up
 * the neck and the barre shapes actually surface.
 */
std::vector<Voicing> spreadAcrossNeck(const std::vector<Voicing>& ranked, int limit) {
    std::vector<Voicing> chosen;
    for (const auto& voicing : ranked) {
        const int slot = positionSlot(voicing);
        const bool crowded = std::any_of(chosen.begin(), chosen.end(), [slot](const Voicing& t) {
            return std::abs(positionSlot(t) - slot) < kMinPositionGap;
        });
        if (crowded) continue;
        chosen.push_back(voicing);
        if (static_cast<int>(chosen.size()) == limit) break;
    }
    std::sort(chosen.begin(), chosen.end(), [](const Voicing& a, const Voicing& b) {
        return positionSlot(a) < positionSlot(b);
    });
    return chosen;
}

std::string shapeKey(const std::vector<int>& frets) {
    std::string key;
    for (int f : frets) key += std::to_string(f) + ",";
    return key;
}

// Cached per (symbol, tuning, fretCount). Single-threaded by contract; see the
// threading note in Voicings.h.
std::unordered_map<std::string, std::vector<Voicing>> g_cache;

}  // namespace

std::string voicingToString(const Voicing& voicing) {
    // Guitarists write frets past 9 as letters so each string stays one
    // character: x32010, but also 8aa988 for the C shape at the 8th fret.
    std::string out;
    for (int f : voicing.frets) {
        if (f == kMuted) out += 'x';
        else if (f < 10) out += static_cast<char>('0' + f);
        else out += static_cast<char>('a' + (f - 10));
    }
    return out;
}

std::vector<Voicing> voicingsFor(const std::string& symbol, const Tuning& tuning,
                                 int fretCount, int limit) {
    std::string cacheKey = symbol + "|";
    for (int t : tuning) cacheKey += std::to_string(t) + ",";
    cacheKey += "|" + std::to_string(fretCount);

    if (auto it = g_cache.find(cacheKey); it != g_cache.end()) {
        return spreadAcrossNeck(it->second, limit);
    }

    const auto spec = parseChord(symbol);
    if (!spec) {
        g_cache[cacheKey] = {};
        return {};
    }

    const std::set<int> chordPcs(spec->pcs.begin(), spec->pcs.end());
    const int strings = static_cast<int>(tuning.size());
    const int maxMutes = strings - kMinSounding;
    std::map<std::string, Voicing> found;

    const int maxBase = std::max(0, fretCount - kSpan);
    for (int base = 0; base <= maxBase; ++base) {
        std::vector<std::vector<int>> perString;
        perString.reserve(strings);
        for (int open : tuning) {
            perString.push_back(candidateFrets(open, chordPcs, fretCount, base));
        }

        std::vector<int> frets(strings);
        // Depth-first over strings: at each one, either mute it or take any
        // chord tone reachable from this anchor.
        const std::function<void(int, int)> walk = [&](int string, int mutes) {
            if (mutes > maxMutes) return;
            if (string == strings) {
                if (auto voicing = evaluate(frets, tuning, *spec)) {
                    const std::string key = shapeKey(voicing->frets);
                    auto it = found.find(key);
                    if (it == found.end() || voicing->score < it->second.score) {
                        found[key] = *voicing;
                    }
                }
                return;
            }
            frets[string] = kMuted;
            walk(string + 1, mutes + 1);
            for (int fret : perString[string]) {
                frets[string] = fret;
                walk(string + 1, mutes);
            }
        };
        walk(0, 0);
    }

    std::vector<Voicing> ranked;
    ranked.reserve(found.size());
    for (auto& [key, voicing] : found) ranked.push_back(voicing);
    std::sort(ranked.begin(), ranked.end(), byPlayability);

    g_cache[cacheKey] = ranked;
    return spreadAcrossNeck(ranked, limit);
}

}  // namespace fretview
