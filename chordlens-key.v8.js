// Reads Ableton's song key and hands it to the drawing script.
//
// This is the one thing in the whole project that a plugin cannot do. VST3 and
// AU expose tempo and playhead position and nothing about key, scale, clips or
// track structure. A Max device can ask Live directly.
//
// It lives in its own file because only `v8` (and the older `js`) can touch the
// Live API -- `jsui` draws but cannot observe. So this observes and forwards,
// and chordlens-visualizer.js draws. They talk over one Max message:
//
//     key <rootPc 0..11> <scaleName>
//
// Live's `root_note` is already 0-11 with C = 0, matching pitchClass(), and
// `scale_name` is a string like "Minor" or "Dorian" -- the visualiser maps the
// spellings it doesn't share.

autowatch = 1;
outlets = 1;

var song = null;
var rootObserver = null;
var scaleObserver = null;

/** Send the current key downstream. Called on load and on every change. */
function report() {
    if (!song) return;
    var root = song.get("root_note");
    var scale = song.get("scale_name");

    // LiveAPI returns lists; a scale name with a space arrives as several
    // atoms ("Harmonic", "Minor") and has to be put back together.
    var rootPc = parseInt(Array.isArray(root) ? root[0] : root, 10);
    var scaleName = Array.isArray(scale) ? scale.join(" ") : String(scale);
    if (isNaN(rootPc)) return;

    outlet(0, "key", rootPc, scaleName);
}

/**
 * Live only tells you a property changed if something is observing it, so the
 * observers exist to be subscriptions -- their callbacks just re-report.
 */
function init() {
    song = new LiveAPI(function () {}, "live_set");

    rootObserver = new LiveAPI(report, "live_set");
    rootObserver.property = "root_note";

    scaleObserver = new LiveAPI(report, "live_set");
    scaleObserver.property = "scale_name";

    report();
}

/** From `live.thisdevice`: the device is fully loaded and Live can be asked. */
function bang() {
    init();
}

function loadbang() {
    // Deliberately empty. Touching the Live API before live.thisdevice fires
    // is the classic Max for Live race -- the object exists but the set may
    // not be built yet, and the call comes back empty.
}
