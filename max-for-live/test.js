#!/usr/bin/env node
//
// Tests for the device's music theory.
//
// The device is the product, so its theory is what needs a safety net. Run it
// with plain node -- no npm, no test framework, matching the device's own
// dependency-free rule:
//
//     node test.js
//
// The script is written for Max's `jsui`, which supplies `mgraphics` and `box`
// as globals and shares one global scope across the whole file. Both facts
// matter here: the globals are stubbed below so the theory can run outside
// Max, and the shared scope is exactly what let a duplicated constant name
// (MIN_POSITION_GAP, defined by both the voicing search and the scale code)
// silently break scale spacing. That bug is why this file exists.

'use strict';

const fs = require('fs');
const path = require('path');

// --- load the device script with Max's globals stubbed ----------------------

global.autowatch = 0;
global.mgraphics = { init() {}, redraw() {}, relative_coords: 0, autofill: 0 };
global.box = { rect: [0, 0, 760, 169] };

const source = fs.readFileSync(path.join(__dirname, 'chordlens-visualizer.js'), 'utf8');
const exported = [
    'pitchClass', 'detectChord', 'parseChord', 'fretPositionsFor',
    'voicingsFor', 'voicingToString',
    'SCALES', 'scaleIndexByName', 'scalePitchClasses', 'scalePositions', 'inferScale',
    'TUNINGS', 'FRET_COUNT',
];
const sandbox = {};
new Function(`with (this) { ${source}\n this.api = { ${exported.join(', ')} }; }`).call(sandbox);
const api = sandbox.api;

const GUITAR = api.TUNINGS[0].strings;
const scaleOf = (name) => api.SCALES[api.scaleIndexByName(name)][1];
const positionsOf = (rootPc, name, fretCount = api.FRET_COUNT) =>
    api.scalePositions(rootPc, scaleOf(name), GUITAR, fretCount);
const startFrets = (positions) => positions.map((p) => p.startFret);
const chartsOf = (symbol, limit = 3) =>
    api.voicingsFor(symbol, GUITAR, limit).map(api.voicingToString);

// --- a very small harness ---------------------------------------------------

let passed = 0;
const failures = [];

function test(name, fn) {
    try {
        fn();
        passed++;
    } catch (error) {
        failures.push({ name, message: error.message });
    }
}

function assert(condition, message) {
    if (!condition) throw new Error(message);
}

function equal(actual, expected, what) {
    const a = JSON.stringify(actual);
    const e = JSON.stringify(expected);
    assert(a === e, `${what}\n      expected: ${e}\n      actual:   ${a}`);
}

// --- chords -----------------------------------------------------------------

test('chord detection names triads and sevenths', () => {
    equal(api.detectChord([60, 64, 67]).symbol, 'C', 'C E G');
    equal(api.detectChord([69, 72, 76]).symbol, 'Am', 'A C E');
    equal(api.detectChord([60, 64, 67, 71]).symbol, 'Cmaj7', 'C E G B');
});

test('the everyday reading beats an exotic re-spelling', () => {
    // B-D-G is G major in first inversion, not an augmented re-spelling.
    equal(api.detectChord([59, 62, 67]).symbol, 'G/B', 'B D G');
});

test('a chromatic cluster has no chord name', () => {
    equal(api.detectChord([60, 61, 62]).symbol, '', 'C C# D');
});

test('the canonical open grips rank first', () => {
    for (const [symbol, expected] of [
        ['C', 'x32010'], ['D', 'xx0232'], ['Am', 'x02210'],
        ['Em', '022000'], ['G7', '320001'],
    ]) {
        equal(chartsOf(symbol, 1)[0], expected, `top shape for ${symbol}`);
    }
});

test('C gives the CAGED shapes ChordLens documents', () => {
    equal(chartsOf('C', 3), ['x32010', 'x35553', '8aa988'], 'C shapes');
});

test('a slash chord keeps its named bass on every shape', () => {
    const shapes = api.voicingsFor('G/B', GUITAR, 3);
    assert(shapes.length > 0, 'G/B produced no shapes');
    for (const shape of shapes) {
        const lowest = shape.frets.findIndex((f) => f >= 0);
        equal(api.pitchClass(GUITAR[lowest] + shape.frets[lowest]), 11,
              `bass of ${api.voicingToString(shape)}`);
    }
});

test('unparseable input yields nothing', () => {
    equal(api.voicingsFor('', GUITAR, 3), [], 'empty symbol');
    equal(api.voicingsFor('not-a-chord', GUITAR, 3), [], 'junk symbol');
});

// --- scales -----------------------------------------------------------------

test("scale names resolve, including Live's spellings", () => {
    assert(api.scaleIndexByName('Minor') >= 0, 'Minor');
    assert(api.scaleIndexByName('Aeolian') === api.scaleIndexByName('Minor'), 'Aeolian = Minor');
    assert(api.scaleIndexByName('Ionian') === api.scaleIndexByName('Major'), 'Ionian = Major');
    assert(api.scaleIndexByName('not a scale') < 0, 'unknown name');
});

test('a scale expands to the right pitch-classes', () => {
    equal(api.scalePitchClasses(9, scaleOf('Minor')).sort((a, b) => a - b),
          [0, 2, 4, 5, 7, 9, 11], 'A minor');
    equal(api.scalePitchClasses(9, scaleOf('Minor Pentatonic')).sort((a, b) => a - b),
          [0, 2, 4, 7, 9], 'A minor pentatonic');
});

test('A minor yields five positions covering the neck', () => {
    // guitarscale.org lists A minor shapes 1-5 at the 4th, 7th, 9th, 12th and
    // 2nd positions. We cover the same regions; two land a fret or two lower
    // because each printed shape has its own root-to-index-finger offset,
    // which is pattern-specific knowledge that exists only for major/minor.
    // Deriving positions from the scale is what makes Dorian, the pentatonics
    // and blues work at all.
    const frets = startFrets(positionsOf(9, 'Minor'));
    equal(frets.length, 5, 'five positions');
    const reference = [2, 4, 7, 9, 12];
    frets.forEach((fret, i) => {
        assert(Math.abs(fret - reference[i]) <= 2,
               `shape ${i + 1}: reference fret ${reference[i]}, got ${fret}`);
    });
});

test('positions are ordered and do not crowd each other', () => {
    const frets = startFrets(positionsOf(9, 'Minor'));
    for (let i = 1; i < frets.length; i++) {
        assert(frets[i] > frets[i - 1], 'positions must ascend');
        assert(frets[i] - frets[i - 1] >= 2, `positions ${frets[i - 1]} and ${frets[i]} crowd`);
    }
});

test('every position is playable and orientable', () => {
    for (const name of ['Major', 'Minor', 'Dorian', 'Minor Pentatonic', 'Blues']) {
        const positions = positionsOf(9, name);
        assert(positions.length > 0, `${name} produced no positions`);

        for (const position of positions) {
            assert(position.endFret - position.startFret <= 4,
                   `${name} at ${position.startFret} spans more than a hand`);

            for (let s = 0; s < 6; s++) {
                const onString = position.notes.filter((n) => n.string === s).length;
                assert(onString >= 2,
                       `${name} at ${position.startFret}: string ${s} has ${onString} notes`);
            }

            const hasRoot = position.notes.some(
                (n) => api.pitchClass(GUITAR[n.string] + n.fret) === 9);
            assert(hasRoot, `${name} at ${position.startFret} has no root`);
        }
    }
});

test('only scale tones appear in a position', () => {
    const aMinor = new Set([0, 2, 4, 5, 7, 9, 11]);
    for (const position of positionsOf(9, 'Minor')) {
        for (const note of position.notes) {
            assert(aMinor.has(api.pitchClass(GUITAR[note.string] + note.fret)),
                   `non-scale tone at string ${note.string} fret ${note.fret}`);
        }
    }
});

test('a transposed scale moves with its root', () => {
    // C# minor is A minor four semitones up, so its shapes shift four frets.
    // This is what proves the generator transposes rather than pattern-matches.
    const aMinor = startFrets(positionsOf(9, 'Minor'));
    const cSharpMinor = startFrets(positionsOf(1, 'Minor', 19));
    for (const fret of aMinor) {
        assert(cSharpMinor.includes(fret + 4),
               `A minor shape at ${fret} should appear at ${fret + 4} in C# minor`);
    }
});

test('the voicing search and the scale search do not share constants', () => {
    // A regression guard for a real bug: both defined MIN_POSITION_GAP, and
    // because jsui shares one global scope the later declaration won, spacing
    // scale positions 3 frets apart instead of 2. Chords and scales use
    // different gaps, so checking both still hold catches a re-collision.
    equal(startFrets(positionsOf(9, 'Minor')), [0, 4, 6, 9, 12], 'A minor spacing');
    equal(chartsOf('C', 3), ['x32010', 'x35553', '8aa988'], 'C shapes unaffected');
});

// --- scale inference --------------------------------------------------------

test('a scale can be inferred when Live has no key set', () => {
    const line = [69, 71, 72, 74, 76, 77, 79, 81];   // A natural minor
    const guess = api.inferScale(line);
    assert(guess !== null, 'nothing inferred');

    const pcs = new Set(api.scalePitchClasses(guess.root, api.SCALES[guess.scale][1]));
    for (const pitch of line) {
        assert(pcs.has(api.pitchClass(pitch)),
               `note ${pitch} is outside the inferred scale`);
    }
});

test('too few notes to infer anything', () => {
    equal(api.inferScale([60, 64]), null, 'two notes');
});

// --- report -----------------------------------------------------------------

for (const failure of failures) {
    console.error(`FAIL  ${failure.name}\n      ${failure.message}`);
}
console.log(`\n${passed} passed, ${failures.length} failed`);
process.exit(failures.length ? 1 : 0);
