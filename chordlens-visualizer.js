// ChordLens Visualizer — Max for Live device UI.
//
// Runs inside a `jsui` object: it receives note messages from `midiparse` and
// draws the fretboard or keyboard with mgraphics. Dependency-free — no npm, no
// node_modules — like the ChordLens device.
//
// The music theory started life in a VST3 built alongside this, and was ported
// here. That plugin now lives on its own at
// github.com/PaulBratslavsky/vst3-plugin-lesson, which also explains why the
// Max device is the version worth using.
//
// One difference from a plugin is worth knowing, because it shapes this file:
// there is no audio thread here. Max calls note() and paint() on its own
// scheduler, so the voicing search runs inline in the note handler. In a
// plugin the same call would have to be pushed onto a UI timer -- running it
// on the audio thread would allocate past a hard deadline and drop audio.

autowatch = 1;

mgraphics.init();
mgraphics.relative_coords = 0;
mgraphics.autofill = 0;

// ---------------------------------------------------------------------------
// Theory
// ---------------------------------------------------------------------------

var SHARP_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];

var TUNINGS = [
    { name: "Guitar", strings: [40, 45, 50, 55, 59, 64] },
    { name: "Drop D", strings: [38, 45, 50, 55, 59, 64] },
    { name: "DADGAD", strings: [38, 45, 50, 55, 57, 62] },
    { name: "Bass", strings: [28, 33, 38, 43] }
];

var FRET_COUNT = 15;
var MUTED = -1;

/** Chord qualities: suffix, intervals from the root, and how ordinary it is. */
var QUALITIES = [
    ["",       [0, 4, 7],           0],
    ["m",      [0, 3, 7],           0],
    ["7",      [0, 4, 7, 10],       1],
    ["maj7",   [0, 4, 7, 11],       1],
    ["m7",     [0, 3, 7, 10],       1],
    ["sus4",   [0, 5, 7],           2],
    ["sus2",   [0, 2, 7],           2],
    ["6",      [0, 4, 7, 9],        2],
    ["m6",     [0, 3, 7, 9],        2],
    ["5",      [0, 7],              3],
    ["add9",   [0, 2, 4, 7],        3],
    ["madd9",  [0, 2, 3, 7],        3],
    ["9",      [0, 2, 4, 7, 10],    3],
    ["maj9",   [0, 2, 4, 7, 11],    3],
    ["m9",     [0, 2, 3, 7, 10],    3],
    ["6/9",    [0, 2, 4, 7, 9],     4],
    ["7sus4",  [0, 5, 7, 10],       4],
    ["11",     [0, 2, 5, 7, 10],    4],
    ["13",     [0, 2, 4, 7, 9, 10], 4],
    ["mMaj7",  [0, 3, 7, 11],       5],
    ["m7b5",   [0, 3, 6, 10],       6],
    ["dim",    [0, 3, 6],           7],
    ["dim7",   [0, 3, 6, 9],        7],
    ["aug",    [0, 4, 8],           7],
    ["7b9",    [0, 1, 4, 7, 10],    8],
    ["7#9",    [0, 3, 4, 7, 10],    8],
    ["7#5",    [0, 4, 8, 10],       8],
    ["7b5",    [0, 4, 6, 10],       8]
];

function pitchClass(p) { return ((p % 12) + 12) % 12; }

function sameSet(a, b) {
    if (a.length !== b.length) return false;
    for (var i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
    return true;
}

/** Name the chord formed by held MIDI pitches. Empty string when none fits. */
function detectChord(pitches) {
    if (pitches.length === 0) return { symbol: "", names: [] };

    var sorted = pitches.slice().sort(function (a, b) { return a - b; });
    var names = [];
    for (var i = 0; i < sorted.length; i++) names.push(SHARP_NAMES[pitchClass(sorted[i])]);

    var pcs = [];
    for (i = 0; i < sorted.length; i++) {
        var pc = pitchClass(sorted[i]);
        if (pcs.indexOf(pc) < 0) pcs.push(pc);
    }
    pcs.sort(function (a, b) { return a - b; });

    var bassPc = pitchClass(sorted[0]);
    var bestRank = Infinity, bestQuality = null, bestRoot = 0;

    for (var r = 0; r < pcs.length; r++) {
        var root = pcs[r];
        var intervals = [];
        for (i = 0; i < pcs.length; i++) intervals.push(pitchClass(pcs[i] - root));
        intervals.sort(function (a, b) { return a - b; });

        for (var q = 0; q < QUALITIES.length; q++) {
            if (!sameSet(QUALITIES[q][1], intervals)) continue;
            // A root that is also the bass wins ties, so a chord in root
            // position is never reported as an inversion of something else.
            var rank = QUALITIES[q][2] * 2 + (root === bassPc ? 0 : 1);
            if (rank < bestRank) { bestRank = rank; bestQuality = QUALITIES[q]; bestRoot = root; }
            break;
        }
    }

    if (!bestQuality) return { symbol: "", names: names };

    var symbol = SHARP_NAMES[bestRoot] + bestQuality[0];
    if (bestRoot !== bassPc) symbol += "/" + SHARP_NAMES[bassPc];
    return { symbol: symbol, names: names };
}

var LETTER_PC = { A: 9, B: 11, C: 0, D: 2, E: 4, F: 5, G: 7 };

function noteToPc(name) {
    if (!name.length) return null;
    var pc = LETTER_PC[name.charAt(0).toUpperCase()];
    if (pc === undefined) return null;
    for (var i = 1; i < name.length; i++) {
        if (name.charAt(i) === "#") pc += 1;
        else if (name.charAt(i) === "b") pc -= 1;
        else return null;
    }
    return pitchClass(pc);
}

/** Expand a chord symbol into the pitch-classes a voicing must cover. */
function parseChord(symbol) {
    if (!symbol) return null;

    // "6/9" contains a slash that is part of the quality, not a bass note. A
    // real slash bass is the last one and names a note.
    var body = symbol, bassName = "";
    var slash = symbol.lastIndexOf("/");
    if (slash > 0 && /^[A-Ga-g]/.test(symbol.substring(slash + 1))) {
        body = symbol.substring(0, slash);
        bassName = symbol.substring(slash + 1);
    }

    var rootLen = 1;
    while (rootLen < body.length && (body.charAt(rootLen) === "#" || body.charAt(rootLen) === "b")) rootLen++;
    var rootPc = noteToPc(body.substring(0, rootLen));
    if (rootPc === null) return null;

    var suffix = body.substring(rootLen);
    var quality = null;
    for (var i = 0; i < QUALITIES.length; i++) {
        if (QUALITIES[i][0] === suffix) { quality = QUALITIES[i]; break; }
    }
    if (!quality) return null;

    var spec = { pcs: [], rootPc: rootPc, bassPc: rootPc, bassIsExplicit: false, omittablePc: null };
    for (i = 0; i < quality[1].length; i++) spec.pcs.push(pitchClass(rootPc + quality[1][i]));

    if (bassName) {
        var bassPc = noteToPc(bassName);
        if (bassPc === null) return null;
        spec.bassPc = bassPc;
        spec.bassIsExplicit = true;
    }

    // The fifth is the first thing a guitarist drops when strings run out, but
    // only on a chord that still says what it is without one.
    if (quality[1].length >= 4 && quality[1].indexOf(7) >= 0) {
        var fifthPc = pitchClass(rootPc + 7);
        if (fifthPc !== spec.rootPc && fifthPc !== spec.bassPc) spec.omittablePc = fifthPc;
    }
    return spec;
}

/** Every position on the neck sounding one of the held pitch-classes. */
function fretPositionsFor(pitches, tuning) {
    var heldPcs = {};
    for (var i = 0; i < pitches.length; i++) heldPcs[pitchClass(pitches[i])] = true;

    var out = [];
    for (var s = 0; s < tuning.length; s++) {
        for (var f = 0; f <= FRET_COUNT; f++) {
            if (heldPcs[pitchClass(tuning[s] + f)]) out.push({ string: s, fret: f });
        }
    }
    return out;
}

// --- Scales -----------------------------------------------------------------
//
// The chord side answers "what do I grab?". This answers the melodic
// equivalent: "where do I put my hand to play this line?" A scale spans the
// whole neck, which is useless to a player -- what you use is a *position*, a
// box of five frets where the scale lies under one hand.

var SCALES = [
    ["Major",                 [0, 2, 4, 5, 7, 9, 11]],
    ["Minor",                 [0, 2, 3, 5, 7, 8, 10]],
    ["Dorian",                [0, 2, 3, 5, 7, 9, 10]],
    ["Phrygian",              [0, 1, 3, 5, 7, 8, 10]],
    ["Lydian",                [0, 2, 4, 6, 7, 9, 11]],
    ["Mixolydian",            [0, 2, 4, 5, 7, 9, 10]],
    ["Locrian",               [0, 1, 3, 5, 6, 8, 10]],
    ["Harmonic Minor",        [0, 2, 3, 5, 7, 8, 11]],
    ["Melodic Minor",         [0, 2, 3, 5, 7, 9, 11]],
    ["Major Pentatonic",      [0, 2, 4, 7, 9]],
    ["Minor Pentatonic",      [0, 3, 5, 7, 10]],
    ["Blues",                 [0, 3, 5, 6, 7, 10]],
    ["Whole Tone",            [0, 2, 4, 6, 8, 10]],
    ["Diminished",            [0, 2, 3, 5, 6, 8, 9, 11]],
    ["Half-Whole Diminished", [0, 1, 3, 4, 6, 7, 9, 10]]
];

/** Live's names for scales don't always match guitar teaching's. */
var SCALE_ALIASES = {
    "aeolian": "Minor", "natural minor": "Minor", "ionian": "Major",
    "pentatonic minor": "Minor Pentatonic", "pentatonic major": "Major Pentatonic",
    "whole-half diminished": "Diminished", "major blues": "Blues"
};

function scaleIndexByName(name) {
    if (!name) return -1;
    var wanted = String(name).toLowerCase();
    for (var i = 0; i < SCALES.length; i++) {
        if (SCALES[i][0].toLowerCase() === wanted) return i;
    }
    var alias = SCALE_ALIASES[wanted];
    if (!alias) return -1;
    for (i = 0; i < SCALES.length; i++) if (SCALES[i][0] === alias) return i;
    return -1;
}

function scalePitchClasses(rootPc, intervals) {
    var pcs = [];
    for (var i = 0; i < intervals.length; i++) pcs.push(pitchClass(rootPc + intervals[i]));
    return pcs;
}

// Prefixed deliberately. A jsui shares one global scope across the whole file,
// so an unprefixed MIN_POSITION_GAP here collided with the voicing search's own
// constant of the same name -- the later declaration silently won and scale
// positions came out spaced wrong. The C++ has no such hazard: each file's
// constants live in their own anonymous namespace.
var SCALE_POSITION_SPAN = 4;
var SCALE_MIN_NOTES_PER_STRING = 2;
var SCALE_MIN_POSITION_GAP = 2;

/**
 * The playable positions for a scale, ordered up the neck.
 *
 * Anchored to where roots sit on the neck -- the CAGED principle, and the only
 * anchor that isn't arbitrary. Sliding a bare window finds a playable box at
 * nearly every fret, which would leave the spacing filter deciding the answer
 * rather than the music.
 */
function scalePositions(rootPc, intervals, tuning, fretCount) {
    var pcs = {};
    var list = scalePitchClasses(rootPc, intervals);
    for (var i = 0; i < list.length; i++) pcs[list[i]] = true;

    var strings = tuning.length;
    var root = pitchClass(rootPc);
    var s, fret;

    var anchors = {};
    for (s = 0; s < strings; s++) {
        for (fret = 0; fret <= fretCount; fret++) {
            if (pitchClass(tuning[s] + fret) !== root) continue;
            // Put the hand where that root can be played comfortably.
            anchors[Math.max(0, fret - 1)] = true;
        }
    }

    var bases = [];
    for (var key in anchors) if (anchors.hasOwnProperty(key)) bases.push(parseInt(key, 10));
    bases.sort(function (a, b) { return a - b; });

    var kept = [];
    var lastBase = -SCALE_MIN_POSITION_GAP;

    for (var b = 0; b < bases.length; b++) {
        var base = bases[b];
        if (base + SCALE_POSITION_SPAN > fretCount) continue;

        var playable = true;
        for (s = 0; s < strings && playable; s++) {
            var onThisString = 0;
            for (fret = base; fret <= base + SCALE_POSITION_SPAN; fret++) {
                if (pcs[pitchClass(tuning[s] + fret)]) onThisString++;
            }
            playable = onThisString >= SCALE_MIN_NOTES_PER_STRING;
        }
        if (!playable) continue;

        // The window never extends below `base`: a position is named for where
        // the hand sits, not for the one note under it.
        var notes = [];
        var startFret = base + SCALE_POSITION_SPAN, endFret = base, hasRoot = false;
        for (s = 0; s < strings; s++) {
            for (fret = base; fret <= Math.min(fretCount, base + SCALE_POSITION_SPAN); fret++) {
                var pc = pitchClass(tuning[s] + fret);
                if (!pcs[pc]) continue;
                notes.push({ string: s, fret: fret });
                if (fret < startFret) startFret = fret;
                if (fret > endFret) endFret = fret;
                if (pc === root) hasRoot = true;
            }
        }

        if (!hasRoot || !notes.length) continue;
        if (kept.length && base - lastBase < SCALE_MIN_POSITION_GAP) continue;
        lastBase = base;
        kept.push({ startFret: startFret, endFret: endFret, notes: notes });
    }
    return kept;
}

/** Guess the scale that best fits a run of played pitches. */
function inferScale(pitches) {
    if (pitches.length < 3) return null;

    var weight = {};
    for (var i = 0; i < pitches.length; i++) {
        var pc = pitchClass(pitches[i]);
        weight[pc] = (weight[pc] || 0) + 1;
    }

    var best = null, bestScore = -1;
    for (var root = 0; root < 12; root++) {
        for (var sc = 0; sc < SCALES.length; sc++) {
            var pcs = scalePitchClasses(root, SCALES[sc][1]);
            var inScale = {};
            for (var k = 0; k < pcs.length; k++) inScale[pcs[k]] = true;

            var covered = 0;
            for (var p in weight) {
                if (weight.hasOwnProperty(p) && inScale[p]) covered += weight[p];
            }
            // Most notes explained, then the commoner scale, then the tighter
            // fit -- a chromatic set would otherwise explain everything.
            var score = covered * 100 - sc * 2 - pcs.length;
            if (score > bestScore) {
                bestScore = score;
                best = { root: root, scale: sc };
            }
        }
    }
    return best;
}

// --- Voicing search ---------------------------------------------------------

var SPAN = 4, MIN_SOUNDING = 3, MAX_FINGERS = 4, MAX_INNER_MUTES = 2;
var MAX_COMFORTABLE_GAP = 8, MIN_POSITION_GAP = 3;
var COST_PER_FRET = 0.35, COST_BARRE = 1.5, COST_MUTE = 1.5, COST_INNER_MUTE = 2;
var COST_DROPPED_FIFTH = 1.5, COST_INVERSION = 4, COST_UNISON = 1.5;
var COST_VOICE_CROSSING = 2, COST_CRAMPED = 2.5, COST_STRETCH = 1, BONUS_OPEN = 0.5;

function findBarre(frets) {
    var fretted = [], i;
    for (i = 0; i < frets.length; i++) if (frets[i] > 0) fretted.push(frets[i]);
    if (fretted.length < 2) return null;

    var fret = Math.min.apply(null, fretted);
    var at = [];
    for (i = 0; i < frets.length; i++) if (frets[i] === fret) at.push(i);
    if (at.length < 2) return null;

    var from = at[0], to = at[at.length - 1];
    for (var s = from; s <= to; s++) {
        if (frets[s] === MUTED) continue;
        // An open string inside the span would be stopped by the finger, so
        // that shape isn't barred, it's impossible.
        if (frets[s] < fret) return null;
    }
    return { fret: fret, from: from, to: to };
}

function evaluate(frets, tuning, spec) {
    var sounding = [], i, s;
    for (s = 0; s < frets.length; s++) if (frets[s] !== MUTED) sounding.push(s);
    if (sounding.length < MIN_SOUNDING) return null;

    var lowest = sounding[0];
    var bassPc = pitchClass(tuning[lowest] + frets[lowest]);
    if (spec.bassIsExplicit && bassPc !== spec.bassPc) return null;
    if (!spec.bassIsExplicit && bassPc !== spec.rootPc && spec.omittablePc === bassPc) return null;

    var sounded = {};
    for (i = 0; i < sounding.length; i++) sounded[pitchClass(tuning[sounding[i]] + frets[sounding[i]])] = true;

    var droppedFifth = false;
    for (i = 0; i < spec.pcs.length; i++) {
        if (sounded[spec.pcs[i]]) continue;
        if (spec.pcs[i] === spec.omittablePc && !droppedFifth) { droppedFifth = true; continue; }
        return null;
    }

    var innerMutes = 0;
    for (s = sounding[0]; s < sounding[sounding.length - 1]; s++) if (frets[s] === MUTED) innerMutes++;
    if (innerMutes > MAX_INNER_MUTES) return null;

    var fretted = [];
    for (i = 0; i < frets.length; i++) if (frets[i] > 0) fretted.push(frets[i]);

    // A guitarist barres when it's easier, not merely when it's possible.
    var candidateBarre = findBarre(frets);
    var plainFingers = fretted.length;
    var barreFingers = Infinity;
    if (candidateBarre) {
        barreFingers = 1;
        for (i = 0; i < fretted.length; i++) if (fretted[i] > candidateBarre.fret) barreFingers++;
    }
    var barreIsWorthIt = candidateBarre !== null &&
        (plainFingers > MAX_FINGERS || barreFingers + COST_BARRE < plainFingers);

    var fingers = barreIsWorthIt ? barreFingers : plainFingers;
    if (fingers > MAX_FINGERS) return null;

    var position = fretted.length ? Math.min.apply(null, fretted) : 0;
    var stretch = fretted.length ? Math.max.apply(null, fretted) - position : 0;

    var doubledAtPosition = 0;
    for (i = 0; i < fretted.length; i++) if (fretted[i] === position) doubledAtPosition++;
    var cramped = !candidateBarre && doubledAtPosition > 1;

    var openCount = 0;
    for (i = 0; i < sounding.length; i++) if (frets[sounding[i]] === 0) openCount++;
    var muteCount = frets.length - sounding.length;

    var spacing = 0;
    for (i = 1; i < sounding.length; i++) {
        var prev = tuning[sounding[i - 1]] + frets[sounding[i - 1]];
        var next = tuning[sounding[i]] + frets[sounding[i]];
        if (next === prev) spacing += COST_UNISON;
        else if (next < prev) spacing += COST_VOICE_CROSSING;
        else if (next - prev > MAX_COMFORTABLE_GAP) spacing += (next - prev - MAX_COMFORTABLE_GAP) * 0.7;
    }

    var score = fingers + position * COST_PER_FRET + (barreIsWorthIt ? COST_BARRE : 0) +
        muteCount * COST_MUTE + innerMutes * COST_INNER_MUTE - openCount * BONUS_OPEN +
        ((bassPc === spec.rootPc || spec.bassIsExplicit) ? 0 : COST_INVERSION) +
        (droppedFifth ? COST_DROPPED_FIFTH : 0) + (cramped ? COST_CRAMPED : 0) +
        Math.max(0, stretch - 2) * COST_STRETCH + spacing;

    return {
        frets: frets.slice(),
        position: position,
        barre: barreIsWorthIt ? candidateBarre : null,
        fingers: fingers,
        score: score
    };
}

function positionSlot(v) { return v.frets.indexOf(0) >= 0 ? 0 : v.position; }

function soundingCount(v) {
    var n = 0;
    for (var i = 0; i < v.frets.length; i++) if (v.frets[i] >= 0) n++;
    return n;
}

/** Best shape per hand position, handed back in neck order. */
function spreadAcrossNeck(ranked, limit) {
    var chosen = [];
    for (var i = 0; i < ranked.length; i++) {
        var slot = positionSlot(ranked[i]);
        var crowded = false;
        for (var j = 0; j < chosen.length; j++) {
            if (Math.abs(positionSlot(chosen[j]) - slot) < MIN_POSITION_GAP) { crowded = true; break; }
        }
        if (crowded) continue;
        chosen.push(ranked[i]);
        if (chosen.length === limit) break;
    }
    return chosen.sort(function (a, b) { return positionSlot(a) - positionSlot(b); });
}

var voicingCache = {};

function voicingsFor(symbol, tuning, limit) {
    var key = symbol + "|" + tuning.join(",");
    if (voicingCache[key]) return spreadAcrossNeck(voicingCache[key], limit);

    var spec = parseChord(symbol);
    if (!spec) { voicingCache[key] = []; return []; }

    var chordPcs = {};
    for (var i = 0; i < spec.pcs.length; i++) chordPcs[spec.pcs[i]] = true;

    var strings = tuning.length;
    var maxMutes = strings - MIN_SOUNDING;
    var found = {};

    for (var base = 0; base <= Math.max(0, FRET_COUNT - SPAN); base++) {
        var perString = [];
        for (var s = 0; s < strings; s++) {
            var open = tuning[s], list = [];
            if (chordPcs[pitchClass(open)]) list.push(0);
            for (var f = Math.max(1, base); f <= Math.min(FRET_COUNT, base + SPAN); f++) {
                if (chordPcs[pitchClass(open + f)]) list.push(f);
            }
            perString.push(list);
        }

        var frets = new Array(strings);
        // Depth-first: at each string, either mute it or take a reachable chord tone.
        var walk = function (string, mutes) {
            if (mutes > maxMutes) return;
            if (string === strings) {
                var v = evaluate(frets, tuning, spec);
                if (v) {
                    var k = v.frets.join(",");
                    if (!found[k] || v.score < found[k].score) found[k] = v;
                }
                return;
            }
            frets[string] = MUTED;
            walk(string + 1, mutes + 1);
            for (var n = 0; n < perString[string].length; n++) {
                frets[string] = perString[string][n];
                walk(string + 1, mutes);
            }
        };
        walk(0, 0);
    }

    var ranked = [];
    for (var k2 in found) if (found.hasOwnProperty(k2)) ranked.push(found[k2]);
    ranked.sort(function (a, b) {
        return (a.score - b.score) || (soundingCount(b) - soundingCount(a)) || (a.position - b.position);
    });

    voicingCache[key] = ranked;
    return spreadAcrossNeck(ranked, limit);
}

function voicingToString(v) {
    var out = "";
    for (var i = 0; i < v.frets.length; i++) {
        var f = v.frets[i];
        out += (f === MUTED) ? "x" : f.toString(36);
    }
    return out;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

var held = {};          // pitch -> true
var instrument = 0;     // 0 = Guitar, 1 = Piano
var mode = 0;           // 0 = Notes, 1 = Shapes, 2 = Neck, 3 = Melody (guitar only)

// Scale state. `followLive` means the key comes from Ableton over the Live
// API; the v8 object calls key() whenever the song key changes.
var scaleRootPc = 0;
var scaleIndex = 0;
var followLive = true;
var haveLiveKey = false;
var positionIndex = 0;
var scalePos = [];

/**
 * A short memory of what has been played, for inferring the scale when Live
 * has no key set. A melody arrives one note at a time, so the held set is
 * almost always a single note -- there is nothing to infer from without this.
 */
var recent = [];
var RECENT_MAX = 32;
var showNames = false;
var tuningIndex = 0;

var detected = { symbol: "", names: [] };
var shapes = [];
var positions = [];

function tuning() { return TUNINGS[tuningIndex].strings; }

function heldPitches() {
    var out = [];
    for (var p in held) if (held.hasOwnProperty(p)) out.push(parseInt(p, 10));
    return out.sort(function (a, b) { return a - b; });
}

function recompute() {
    var pitches = heldPitches();
    detected = detectChord(pitches);
    positions = fretPositionsFor(pitches, tuning());

    // No audio thread here, so the search runs inline. In a plugin the same
    // call has to be pushed onto a UI timer to keep it off the audio callback.
    var wantShapes = instrument === 0 && (mode === 1 || mode === 2) && detected.symbol;
    shapes = wantShapes ? voicingsFor(detected.symbol, tuning(), SHAPES_SHOWN) : [];

    if (instrument === 0 && mode === 3) {
        resolveScale();
        scalePos = scalePositions(scaleRootPc, SCALES[scaleIndex][1], tuning(), FRET_COUNT);
        if (positionIndex >= scalePos.length) positionIndex = 0;
    }

    mgraphics.redraw();
}

/** From `midiparse` via `prepend note`: a note-on or note-off. */
function note(pitch, velocity) {
    if (pitch < 0 || pitch > 127) return;
    // A note-on with velocity 0 is a note-off, per the MIDI spec.
    if (velocity > 0) {
        held[pitch] = true;
        recent.push(pitch);
        if (recent.length > RECENT_MAX) recent.shift();
    } else {
        delete held[pitch];
    }
    recompute();
}

/**
 * From the `v8` object: Ableton's song key. Only a Max device can know this --
 * the plugin formats expose tempo and playhead position and nothing about key.
 * Arrives as `key <rootPc> <scaleName>`.
 */
function key(rootPc, scaleName) {
    var index = scaleIndexByName(scaleName);
    if (index < 0) return;               // a scale we don't draw; keep the last
    haveLiveKey = true;
    if (!followLive) return;
    scaleRootPc = pitchClass(rootPc);
    scaleIndex = index;
    recompute();
}

/** Resolve the scale to draw: Live's key, a guess, or the manual choice. */
function resolveScale() {
    if (followLive && haveLiveKey) return;
    if (followLive && recent.length >= 3) {
        var guess = inferScale(recent);
        if (guess) {
            scaleRootPc = guess.root;
            scaleIndex = guess.scale;
        }
    }
}

/** Live sends this on transport stop; without it notes stay lit forever. */
function clear() { held = {}; recompute(); }

/**
 * From `midiparse` outlet 2 via `prepend cc` — note the argument order, which
 * is midiparse's, not MIDI's: the value arrives before the controller number.
 * 123 is all-notes-off, 120 is all-sound-off; Live sends one on transport stop.
 */
function cc(value, controller) {
    if (controller === 123 || controller === 120) clear();
}

function setmode(m) { mode = Math.max(0, Math.min(2, m)); recompute(); }
function names(n) { showNames = !!n; mgraphics.redraw(); }
function settuning(i) { tuningIndex = Math.max(0, Math.min(TUNINGS.length - 1, i)); recompute(); }

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

var BG = [0.055, 0.063, 0.078];
var NECK = [0.165, 0.137, 0.125];
var FRETWIRE = [0.43, 0.42, 0.40];
var STRING = [0.60, 0.58, 0.56];
var INLAY = [0.29, 0.27, 0.25];
var NOTE_FILL = [0.29, 0.64, 1.0];
var ROOT_FILL = [1.0, 0.65, 0.29];
var TEXT = [0.85, 0.85, 0.87];
var DIM = [0.5, 0.5, 0.53];

/**
 * A colour per pitch-class, arranged as a wheel so neighbouring notes are
 * visibly different. Shared by every view, so the same note reads as the same
 * colour wherever you see it — the idea carried over from the ChordLens app.
 */
var PC_COLORS = [
    [1.00, 0.37, 0.43],  // C
    [1.00, 0.56, 0.30],  // C#
    [1.00, 0.79, 0.24],  // D
    [0.95, 0.69, 0.20],  // D#
    [0.60, 0.85, 0.30],  // E
    [0.31, 0.82, 0.48],  // F
    [0.18, 0.77, 0.71],  // F#
    [0.21, 0.65, 1.00],  // G
    [0.42, 0.49, 1.00],  // G#
    [0.62, 0.42, 1.00],  // A
    [0.85, 0.37, 0.84],  // A#
    [1.00, 0.30, 0.62]   // B
];

/** One colour per boxed hand position, in neck order. */
var BOX_COLORS = [
    [0.29, 0.87, 0.50],  // green
    [0.38, 0.65, 0.98],  // blue
    [0.98, 0.75, 0.14],  // amber
    [0.85, 0.45, 0.95]   // violet
];

var MODE_NAMES = ["NOTES", "SHAPES", "NECK", "MELODY"];
var MODE_COUNT = 4;

var HEADER_H = 22;
var FOOTER_H = 12;

/** How many grips Chord mode offers at once. */
var SHAPES_SHOWN = 4;
/** Frets spanned by a chord diagram — the reach of a hand, as in a chord book. */
var FRETS_IN_BOX = 5;

function hasInlay(f) { return f === 3 || f === 5 || f === 7 || f === 9 || f === 15 || f === 17 || f === 19 || f === 21; }
function hasDoubleInlay(f) { return f === 12 || f === 24; }

function rgb(c) { mgraphics.set_source_rgb(c[0], c[1], c[2]); }
function rgba(c, a) { mgraphics.set_source_rgba(c[0], c[1], c[2], a); }

function fillRect(x, y, w, h) { mgraphics.rectangle(x, y, w, h); mgraphics.fill(); }

function text(str, x, y, size, colour, bold) {
    rgb(colour);
    mgraphics.select_font_face("Arial", 0, bold ? 1 : 0);
    mgraphics.set_font_size(size);
    mgraphics.move_to(x, y);
    mgraphics.show_text(str);
}

/** Geometry, computed once per paint and shared by every layer. */
function geometry() {
    var w = box.rect[2] - box.rect[0];
    var h = box.rect[3] - box.rect[1];
    var t = tuning();

    var neckX = 34, neckY = HEADER_H + 6;
    var neckW = w - neckX - 6;
    var neckH = h - neckY - FOOTER_H;

    return {
        w: w, h: h, x: neckX, y: neckY, width: neckW, height: neckH,
        fretW: neckW / (FRET_COUNT + 1),
        stringGap: neckH / t.length,
        strings: t.length
    };
}

/** Centre of a (string, fret) position. Every marker goes through this. */
function centre(g, string, fret) {
    var x = fret === 0 ? g.x - g.fretW * 0.5 : g.x + (fret - 0.5) * g.fretW;
    var y = g.y + g.height - (string + 0.5) * g.stringGap;   // string 0 at bottom
    return [x, y];
}

function paintNeck(g) {
    rgb(NECK);
    fillRect(g.x, g.y, g.width, g.height);

    rgb(INLAY);
    for (var f = 1; f <= FRET_COUNT; f++) {
        var x = g.x + (f - 0.5) * g.fretW;
        if (hasDoubleInlay(f)) {
            mgraphics.ellipse(x - 3, g.y + g.height * 0.28 - 3, 6, 6); mgraphics.fill();
            mgraphics.ellipse(x - 3, g.y + g.height * 0.72 - 3, 6, 6); mgraphics.fill();
        } else if (hasInlay(f)) {
            mgraphics.ellipse(x - 3.5, g.y + g.height * 0.5 - 3.5, 7, 7); mgraphics.fill();
        }
    }

    rgb(FRETWIRE);
    for (f = 1; f <= FRET_COUNT; f++) fillRect(g.x + f * g.fretW - 1, g.y, 1.5, g.height);

    rgba([1, 1, 1], 0.85);
    fillRect(g.x - 5, g.y, 5, g.height);   // the nut

    // Strings thicken toward the bass, as on the instrument.
    for (var s = 0; s < g.strings; s++) {
        var y = g.y + g.height - (s + 0.5) * g.stringGap;
        var thick = 0.8 + (g.strings - 1 - s) * 0.3;
        rgb(STRING);
        fillRect(g.x - 5, y - thick * 0.5, g.width + 5, thick);
    }

    for (f = 1; f <= FRET_COUNT; f++) {
        if (!hasInlay(f) && !hasDoubleInlay(f)) continue;
        text(String(f), g.x + (f - 0.5) * g.fretW - 4, g.h - 3, 9, DIM, false);
    }
}

/**
 * Neck mode: every grip for the chord, boxed and labelled on ONE neck.
 *
 * The diagram row (Shapes mode) shows the fingerings in isolation; this shows
 * where they sit relative to each other, so the neck reads as a map of the
 * chord rather than three separate pictures.
 */
function paintNeckShapes(g) {
    for (var i = 0; i < shapes.length && i < BOX_COLORS.length; i++) {
        var shape = shapes[i];
        var colour = BOX_COLORS[i];
        var s, c;

        var lowFret = shape.position > 0 ? shape.position : 1;
        var highFret = lowFret;
        for (s = 0; s < shape.frets.length; s++) {
            if (shape.frets[s] > highFret) highFret = shape.frets[s];
        }

        var x0 = g.x + (lowFret - 1) * g.fretW;
        var x1 = g.x + highFret * g.fretW;

        // The box: this hand position, spanning the whole neck vertically.
        rgba(colour, 0.75);
        mgraphics.set_line_width(1.5);
        mgraphics.rectangle(x0, g.y - 1, x1 - x0, g.height + 2);
        mgraphics.stroke();

        text("FR " + lowFret, x0 + 3, g.y - 4, 9, colour, true);

        // A barre is one finger laid flat across a fret: show it as a bar
        // behind the dots, the way the shape actually feels to play.
        if (shape.barre) {
            var top = centre(g, shape.barre.to, shape.barre.fret);
            var bottom = centre(g, shape.barre.from, shape.barre.fret);
            rgba([1, 1, 1], 0.14);
            fillRect(top[0] - 7, top[1] - 7, 14, (bottom[1] - top[1]) + 14);
        }

        // Muted strings, marked at the left edge of this box.
        rgba([1, 1, 1], 0.35);
        for (s = 0; s < shape.frets.length; s++) {
            if (shape.frets[s] !== MUTED) continue;
            var y = g.y + g.height - (s + 0.5) * g.stringGap;
            text("x", x0 - 11, y + 3, 10, DIM, true);
        }

        var radius = Math.min(9, g.stringGap * 0.46);
        for (s = 0; s < shape.frets.length; s++) {
            if (shape.frets[s] === MUTED) continue;
            c = centre(g, s, shape.frets[s]);
            var pc = pitchClass(tuning()[s] + shape.frets[s]);

            rgb(PC_COLORS[pc]);
            mgraphics.ellipse(c[0] - radius, c[1] - radius, radius * 2, radius * 2);
            mgraphics.fill();

            if (radius >= 6) {
                var label = SHARP_NAMES[pc];
                text(label, c[0] - (label.length > 1 ? 6 : 3), c[1] + 3, 8,
                     [0.10, 0.10, 0.12], true);
            }
        }
    }
}

/** How the current scale reads in the header, e.g. "C#m" or "D Dorian". */
function scaleLabel() {
    var name = SCALES[scaleIndex][0];
    var root = SHARP_NAMES[scaleRootPc];
    if (name === "Minor") return root + "m";
    if (name === "Major") return root;
    return root + " " + name;
}

/**
 * Melody mode: one scale position on the neck, with the line lighting up as
 * it passes through.
 *
 * Notes mode scatters a single melody note across the whole neck, which is
 * exactly wrong for playing a line back -- twelve dots and no hand position.
 * This shows one box instead: the shape you actually put your hand in, with
 * the played note picked out as it moves.
 */
function paintMelody(g) {
    if (!scalePos.length) {
        text("no position found for " + scaleLabel(), g.x + 8, g.y + 20, 10, DIM, false);
        return;
    }

    var pos = scalePos[positionIndex];
    var colour = BOX_COLORS[positionIndex % BOX_COLORS.length];
    var s, i;

    var x0 = g.x + (pos.startFret - 1) * g.fretW;
    var x1 = g.x + pos.endFret * g.fretW;

    rgba(colour, 0.75);
    mgraphics.set_line_width(1.5);
    mgraphics.rectangle(x0, g.y - 1, x1 - x0, g.height + 2);
    mgraphics.stroke();
    text("FR " + pos.startFret, x0 + 3, g.y - 4, 9, colour, true);

    var radius = Math.min(9, g.stringGap * 0.46);

    for (i = 0; i < pos.notes.length; i++) {
        var note = pos.notes[i];
        var pitch = tuning()[note.string] + note.fret;
        var pc = pitchClass(pitch);
        var isRoot = pc === scaleRootPc;

        // Three states: the note sounding right now, another octave of it, and
        // the rest of the shape sitting quietly under the hand.
        var sounding = held[pitch] === true;
        var sameClass = !sounding && heldPitchClasses()[pc] === true;

        var c = centre(g, note.string, note.fret);
        var r = sounding ? radius : radius * 0.82;

        if (sounding) rgb(PC_COLORS[pc]);
        else if (sameClass) rgba(PC_COLORS[pc], 0.55);
        else if (isRoot) rgba(ROOT_FILL, 0.42);
        else rgba([0.65, 0.68, 0.75], 0.30);

        mgraphics.ellipse(c[0] - r, c[1] - r, r * 2, r * 2);
        mgraphics.fill();

        // The root is the thing you orient from, so outline it even when quiet.
        if (isRoot) {
            rgba(ROOT_FILL, sounding ? 1.0 : 0.8);
            mgraphics.set_line_width(1.5);
            mgraphics.ellipse(c[0] - r, c[1] - r, r * 2, r * 2);
            mgraphics.stroke();
        }

        if ((showNames || sounding) && r >= 6) {
            var label = SHARP_NAMES[pc];
            text(label, c[0] - (label.length > 1 ? 6 : 3), c[1] + 3, 8,
                 sounding ? [0.10, 0.10, 0.12] : [0.85, 0.85, 0.88], true);
        }
    }

    paintPlayedOutsideShape(g, pos);
}

/**
 * Draw what is actually being played, wherever it lands.
 *
 * The scale shape only covers in-scale notes inside the box, so on its own it
 * silently swallows two things: an accidental, and a note the line reached for
 * outside the position. Both are the notes you most want to see -- a piece
 * that moves between scales is mostly made of them.
 *
 * Anything already drawn as part of the shape is left alone; this fills in the
 * rest, ringed so you can tell at a glance whether a note belongs to the
 * shape, sits outside the box, or is outside the scale altogether.
 */
function paintPlayedOutsideShape(g, pos) {
    var drawn = {};
    for (var i = 0; i < pos.notes.length; i++) {
        drawn[pos.notes[i].string + ":" + pos.notes[i].fret] = true;
    }

    var scalePcs = {};
    var list = scalePitchClasses(scaleRootPc, SCALES[scaleIndex][1]);
    for (i = 0; i < list.length; i++) scalePcs[list[i]] = true;

    var t = tuning();
    var radius = Math.min(9, g.stringGap * 0.46);

    for (var pitchKey in held) {
        if (!held.hasOwnProperty(pitchKey)) continue;
        var pitch = parseInt(pitchKey, 10);
        var pc = pitchClass(pitch);
        var inScale = scalePcs[pc] === true;

        // Every place this exact pitch can be fretted.
        for (var str = 0; str < t.length; str++) {
            var fret = pitch - t[str];
            if (fret < 0 || fret > FRET_COUNT) continue;
            if (drawn[str + ":" + fret]) continue;

            var inBox = fret >= pos.startFret && fret <= pos.endFret;
            var c = centre(g, str, fret);
            var r = inBox ? radius : radius * 0.8;

            rgba(PC_COLORS[pc], inBox ? 1.0 : 0.5);
            mgraphics.ellipse(c[0] - r, c[1] - r, r * 2, r * 2);
            mgraphics.fill();

            // A ring says why this note is not part of the shape: white for an
            // accidental, faint for in-scale but out of position.
            mgraphics.set_line_width(inScale ? 1.0 : 2.0);
            if (inScale) rgba([1, 1, 1], 0.35);
            else rgb([1, 1, 1]);
            mgraphics.ellipse(c[0] - r, c[1] - r, r * 2, r * 2);
            mgraphics.stroke();

            if (r >= 6) {
                var label = SHARP_NAMES[pc];
                text(label, c[0] - (label.length > 1 ? 6 : 3), c[1] + 3, 8,
                     [0.10, 0.10, 0.12], true);
            }
        }
    }
}

/** Held notes that the current scale does not contain, named, low to high. */
function outOfScaleNames() {
    var inScale = {};
    var list = scalePitchClasses(scaleRootPc, SCALES[scaleIndex][1]);
    for (var i = 0; i < list.length; i++) inScale[list[i]] = true;

    var names = [], seen = {};
    var pitches = heldPitches();
    for (i = 0; i < pitches.length; i++) {
        var pc = pitchClass(pitches[i]);
        if (inScale[pc] || seen[pc]) continue;
        seen[pc] = true;
        names.push(SHARP_NAMES[pc]);
    }
    return names;
}

/** Pitch-classes currently sounding, for the "another octave of it" state. */
function heldPitchClasses() {
    var out = {};
    for (var p in held) if (held.hasOwnProperty(p)) out[pitchClass(parseInt(p, 10))] = true;
    return out;
}

/** Notes mode: every position matching a held pitch-class, lit on the neck. */
function paintDots(g) {
    var radius = Math.min(8, g.stringGap * 0.45);
    for (var i = 0; i < positions.length; i++) {
        var c = centre(g, positions[i].string, positions[i].fret);
        rgb(NOTE_FILL);
        mgraphics.ellipse(c[0] - radius, c[1] - radius, radius * 2, radius * 2);
        mgraphics.fill();

        if (showNames && radius >= 6) {
            var pc = pitchClass(tuning()[positions[i].string] + positions[i].fret);
            var label = SHARP_NAMES[pc];
            text(label, c[0] - (label.length > 1 ? 6 : 3), c[1] + 3, 8, [0.04, 0.05, 0.06], true);
        }
    }
}

// --- Chord diagrams --------------------------------------------------------
//
// Chord mode draws a row of boxes rather than a neck. A chord book shows grips
// this way for a reason: the neck view answers "where on the neck", but a
// diagram answers "what do my fingers do", and four fit side by side in a
// space that would hold one neck.
//
// Orientation is the chord-book convention: strings run vertically with the
// low E on the left, frets run across, nut at the top.

/**
 * Which five frets a diagram shows. A shape with open strings is drawn from
 * the nut; anything else starts at the hand position and says so with a
 * "5fr" label, exactly as a chord book does.
 */
function boxWindow(shape) {
    var hasOpen = shape.frets.indexOf(0) >= 0;
    return (hasOpen || shape.position <= 1) ? 1 : shape.position;
}

/**
 * One diagram, oriented the way the neck sits when you are holding the guitar:
 * strings horizontal with the low E at the bottom, frets running left to right,
 * nut at the left. Chord books print these upright, but upright means mentally
 * rotating the picture before you can play it.
 */
function paintChordBox(shape, x, y, w, h) {
    var strings = shape.frets.length;
    var start = boxWindow(shape);
    var i, s;

    var labelH = 13;              // the "x13321" chart above
    var gridY = y + labelH;
    var gridH = h - labelH;
    var stringGap = gridH / (strings - 1);
    var fretW = w / FRETS_IN_BOX;

    var chart = voicingToString(shape);
    text(chart, x + (w - mgraphics.text_measure(chart)[0]) * 0.5, y + 10, 10, TEXT, true);

    // String 0 is the lowest-pitched and sits at the bottom.
    var stringY = function (str) { return gridY + gridH - str * stringGap; };
    var fretX = function (fret) { return x + (fret - start + 0.5) * fretW; };

    // Grid: strings horizontal, frets vertical.
    rgb(FRETWIRE);
    for (s = 0; s < strings; s++) fillRect(x, stringY(s) - 0.5, w, 1);
    for (i = 1; i <= FRETS_IN_BOX; i++) fillRect(x + i * fretW - 0.5, gridY, 1, gridH);

    // The nut is a thick bar, but only when the diagram actually starts there.
    if (start === 1) {
        rgba([1, 1, 1], 0.85);
        fillRect(x - 2, gridY, 3, gridH);
    } else {
        rgb(FRETWIRE);
        fillRect(x, gridY, 1, gridH);
        text(start + "fr", x - 22, gridY + gridH + 9, 9, DIM, false);
    }

    // Open and muted strings, marked to the left of the nut.
    for (s = 0; s < strings; s++) {
        if (shape.frets[s] === MUTED) text("x", x - 12, stringY(s) + 3, 9, DIM, true);
        else if (shape.frets[s] === 0) text("o", x - 12, stringY(s) + 3, 9, TEXT, false);
    }

    // A barre is one finger laid flat across the strings: one bar, not dots.
    if (shape.barre && shape.barre.fret >= start && shape.barre.fret < start + FRETS_IN_BOX) {
        var bx = fretX(shape.barre.fret);
        var y0 = stringY(shape.barre.to);
        var y1 = stringY(shape.barre.from);
        rgb(NOTE_FILL);
        fillRect(bx - 4, y0 - 4, 8, (y1 - y0) + 8);
    }

    var rootString = -1;
    for (s = 0; s < strings; s++) {
        if (shape.frets[s] !== MUTED) { rootString = s; break; }
    }

    var r = Math.min(6, stringGap * 0.42);
    for (s = 0; s < strings; s++) {
        var f = shape.frets[s];
        if (f <= 0 || f < start || f >= start + FRETS_IN_BOX) continue;
        rgb(s === rootString ? ROOT_FILL : NOTE_FILL);
        mgraphics.ellipse(fretX(f) - r, stringY(s) - r, r * 2, r * 2);
        mgraphics.fill();
    }
}

function paintChordBoxes(g) {
    var n = shapes.length;
    if (!n) return;

    var top = HEADER_H + 6;
    var available = g.h - top - 14;   // room for the "5fr" label under the box
    // Leave room on the left of each box for the o / x markers.
    var slot = (g.w - 12) / n;
    var boxW = Math.min(slot - 34, 190);

    for (var i = 0; i < n; i++) {
        var x = 6 + i * slot + (slot - boxW) * 0.5 + 16;
        paintChordBox(shapes[i], x, top, boxW, available);
    }
}

// --- Piano ------------------------------------------------------------------
//
// The other half of the question the fretboard answers. A guitar neck shows
// every place a note *could* be played; a keyboard shows exactly one place per
// pitch, which makes the voicing -- the spacing between the notes -- legible
// in a way the neck never is.

var WHITE_PCS = [0, 2, 4, 5, 7, 9, 11];
var PC_IS_BLACK = [false, true, false, true, false, false, true, false, true, false, true, false];

/** How many white keys lie below `pitch`, counting from `start`. */
function whiteIndex(pitch, start) {
    var n = 0;
    for (var p = start; p < pitch; p++) {
        if (!PC_IS_BLACK[pitchClass(p)]) n++;
    }
    return n;
}

/**
 * Which keys to draw. Snapped to whole octaves so the keyboard doesn't shift
 * under your hands as you play, with a three-octave floor so a single note
 * still has context around it.
 */
function pianoRange(pitches) {
    if (!pitches.length) return { start: 48, end: 83 };   // C3..B5

    var lo = Math.floor(pitches[0] / 12) * 12;
    var hi = Math.floor(pitches[pitches.length - 1] / 12) * 12 + 11;

    // Grow alternately down and up, so what you played sits near the middle of
    // the keyboard rather than pinned to one end.
    var growDown = true;
    while (hi - lo < 35) {   // at least three octaves
        if (growDown && lo >= 24) lo -= 12; else hi += 12;
        growDown = !growDown;
    }
    return { start: lo, end: hi };
}

function paintPiano(g) {
    var pitches = heldPitches();
    var range = pianoRange(pitches);
    var p, i;

    var lit = {};
    for (i = 0; i < pitches.length; i++) lit[pitches[i]] = true;
    var rootPitch = pitches.length ? pitches[0] : -1;

    var top = HEADER_H + 8;
    var h = g.h - top - 6;

    var whiteCount = 0;
    for (p = range.start; p <= range.end; p++) {
        if (!PC_IS_BLACK[pitchClass(p)]) whiteCount++;
    }
    if (!whiteCount) return;

    var whiteW = (g.w - 12) / whiteCount;
    var left = 6;

    // White keys first: the black ones overlap them.
    for (p = range.start; p <= range.end; p++) {
        if (PC_IS_BLACK[pitchClass(p)]) continue;
        var x = left + whiteIndex(p, range.start) * whiteW;

        if (lit[p]) rgb(p === rootPitch ? ROOT_FILL : NOTE_FILL);
        else rgb([0.88, 0.88, 0.90]);
        fillRect(x + 0.5, top, whiteW - 1, h);

        // Octave markers, so you can tell where you are on the keyboard.
        if (pitchClass(p) === 0) {
            text("C" + (Math.floor(p / 12) - 2), x + 3, top + h - 4, 8,
                 lit[p] ? [0.04, 0.05, 0.06] : DIM, false);
        } else if (showNames && lit[p]) {
            text(SHARP_NAMES[pitchClass(p)], x + 3, top + h - 4, 8, [0.04, 0.05, 0.06], true);
        }
    }

    var blackW = whiteW * 0.62;
    var blackH = h * 0.62;

    for (p = range.start; p <= range.end; p++) {
        if (!PC_IS_BLACK[pitchClass(p)]) continue;
        // A black key straddles the gap after the white key below it.
        var bx = left + (whiteIndex(p, range.start)) * whiteW - blackW * 0.5;

        if (lit[p]) rgb(p === rootPitch ? ROOT_FILL : NOTE_FILL);
        else rgb([0.10, 0.11, 0.13]);
        fillRect(bx, top, blackW, blackH);

        if (showNames && lit[p]) {
            text(SHARP_NAMES[pitchClass(p)], bx + 1, top + blackH - 3, 7,
                 [0.04, 0.05, 0.06], true);
        }
    }
}

/**
 * Clickable regions, defined once so paint and onclick can't disagree.
 * Notes/Chords and the tuning are guitar-only, so the piano header is shorter.
 */
function buttons(g) {
    var b = { inst: { x: 6, y: 4, w: 52, h: 15 } };
    var x = 62;
    if (instrument === 0) {
        b.mode = { x: x, y: 4, w: 54, h: 15 };
        x += 58;
    }
    b.names = { x: x, y: 4, w: 44, h: 15 };
    x += 48;
    if (instrument === 0) b.tune = { x: x, y: 4, w: 52, h: 15 };
    if (instrument === 0 && mode === 3) {
        b.prev = { x: g.w - 46, y: 4, w: 18, h: 15 };
        b.next = { x: g.w - 24, y: 4, w: 18, h: 15 };
        b.link = { x: g.w - 104, y: 4, w: 52, h: 15 };
    }
    return b;
}

function paintButton(b, label, active) {
    rgba(active ? NOTE_FILL : [1, 1, 1], active ? 0.85 : 0.12);
    mgraphics.rectangle(b.x, b.y, b.w, b.h);
    mgraphics.fill();
    text(label, b.x + 5, b.y + 11, 9, active ? [0.04, 0.05, 0.06] : TEXT, true);
}

function paintHeader(g) {
    var b = buttons(g);
    paintButton(b.inst, instrument === 1 ? "PIANO" : "GUITAR", false);
    if (b.mode) paintButton(b.mode, MODE_NAMES[mode], mode !== 0);
    paintButton(b.names, "NAMES", showNames);
    if (b.tune) paintButton(b.tune, TUNINGS[tuningIndex].name, false);

    var last = b.tune || b.names;
    var x = last.x + last.w + 12;
    if (detected.symbol) {
        text(detected.symbol, x, 16, 14, TEXT, true);
        x += mgraphics.text_measure(detected.symbol)[0] + 14;
    }

    if (detected.names.length) {
        text(detected.names.join(" "), x, 15, 9, DIM, false);
    } else {
        text("play something", x, 15, 9, DIM, false);
    }

    if (instrument === 0 && mode === 3) {
        // LIVE when the key came from Ableton, MANUAL when it was overridden or
        // guessed -- so a wrong-looking scale is traceable to its source.
        paintButton(b.link, followLive ? (haveLiveKey ? "LIVE" : "GUESS") : "MANUAL",
                    followLive && haveLiveKey);
        paintButton(b.prev, "<", false);
        paintButton(b.next, ">", false);

        var label = scaleLabel();
        var labelX = b.link.x - mgraphics.text_measure(label)[0] - 14;
        text(label, labelX, 16, 14, TEXT, true);
        if (scalePos.length) {
            var counter = (positionIndex + 1) + "/" + scalePos.length;
            text(counter, labelX - 32, 15, 9, DIM, false);
        }

        // Name the accidentals as they go by. A piece that moves between keys
        // is mostly made of these, and seeing which note is fighting the scale
        // is how you tell a passing tone from a modulation.
        var outside = outOfScaleNames();
        if (outside.length) {
            var warning = outside.join(" ") + " out of key";
            text(warning, b.mode.x + b.mode.w + 12, 16, 10, [1.0, 0.55, 0.35], true);
        }
        return;
    }

    if (instrument === 0 && mode !== 0 && detected.symbol && !shapes.length) {
        var msg = "no playable shape for " + detected.symbol;
        text(msg, g.w - mgraphics.text_measure(msg)[0] - 8, 15, 9, DIM, false);
    }
}

function paint() {
    var g = geometry();
    rgb(BG);
    fillRect(0, 0, g.w, g.h);

    if (instrument === 1) {
        paintPiano(g);
    } else if (mode === 1 && shapes.length) {
        paintChordBoxes(g);
    } else if (mode === 2 && shapes.length) {
        paintNeck(g);
        paintNeckShapes(g);
    } else if (mode === 3) {
        paintNeck(g);
        paintMelody(g);
    } else {
        // Notes mode, and Chord mode's fallback: a single note has no chord
        // symbol, and that is most of what a monitor sees.
        paintNeck(g);
        paintDots(g);
    }

    paintHeader(g);
}

function hit(b, x, y) { return x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h; }

function onclick(x, y) {
    var g = geometry();
    var b = buttons(g);

    if (hit(b.inst, x, y)) { instrument = instrument ? 0 : 1; recompute(); return; }
    if (b.mode && hit(b.mode, x, y)) { mode = (mode + 1) % MODE_COUNT; recompute(); return; }
    if (hit(b.names, x, y)) { showNames = !showNames; mgraphics.redraw(); return; }
    if (b.tune && hit(b.tune, x, y)) { tuningIndex = (tuningIndex + 1) % TUNINGS.length; recompute(); return; }

    if (b.prev && hit(b.prev, x, y)) {
        if (scalePos.length) positionIndex = (positionIndex + scalePos.length - 1) % scalePos.length;
        mgraphics.redraw();
        return;
    }
    if (b.next && hit(b.next, x, y)) {
        if (scalePos.length) positionIndex = (positionIndex + 1) % scalePos.length;
        mgraphics.redraw();
        return;
    }
    if (b.link && hit(b.link, x, y)) {
        // Unlinking cycles the scale by hand; relinking snaps back to Live.
        if (followLive) followLive = false;
        else { scaleIndex = (scaleIndex + 1) % SCALES.length; }
        recompute();
        return;
    }
}
onclick.local = 1;

function onresize() { mgraphics.redraw(); }
onresize.local = 1;

recompute();
