#!/usr/bin/env python3
"""Generate ChordLens Visualizer.amxd (and its .maxpat) from this script.

A Max for Live device is a small binary wrapper around the patcher JSON:

    "ampf" | uint32 4 | "mmmm"
    "meta" | uint32 4 | uint32 1
    "ptch" | uint32 N | <patcher JSON> NUL

Knowing that, the device can be generated rather than assembled by hand in the
Max editor. The ChordLens device documents a six-step copy/paste ritual to
produce its .amxd; this replaces it with `python3 build-device.py`.

Run:  python3 build-device.py [--install]
"""

import argparse
import json
import os
import shutil
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# Live's device row is a fixed height; only the width is ours to choose.
DEVICE_WIDTH = 760.0
DEVICE_HEIGHT = 169.0


def box(ident, maxclass, text, rect, inlets=1, outlets=0, outlettype=None, extra=None):
    b = {
        "id": ident,
        "maxclass": maxclass,
        "numinlets": inlets,
        "numoutlets": outlets,
        "patching_rect": list(rect),
    }
    if text is not None:
        b["text"] = text
    if outlettype is not None:
        b["outlettype"] = outlettype
    if extra:
        b.update(extra)
    return {"box": b}


def line(src, dst, outlet=0):
    return {"patchline": {"source": [src, outlet], "destination": [dst, 0]}}


def patcher():
    """The whole device.

    midiin ─┬─▶ midiout                       transparent passthrough, so the
            │                                 instrument after us still sounds
            └─▶ midiparse ─▶ prepend note ─▶ v8ui   the fretboard

    `midiin` (not `notein`) is what carries the track's MIDI including clip
    playback -- the same choice the ChordLens device documents.
    """
    boxes = [
        box("obj-midiin", "newobj", "midiin", (20.0, 60.0, 50.0, 22.0),
            outlets=1, outlettype=["int"]),
        box("obj-comment-in", "comment", "MIDI from Live (clips included)",
            (78.0, 62.0, 220.0, 20.0)),

        box("obj-midiout", "newobj", "midiout", (20.0, 130.0, 54.0, 22.0)),
        box("obj-comment-out", "comment", "passthrough -> instrument",
            (82.0, 132.0, 200.0, 20.0)),

        box("obj-midiparse", "newobj", "midiparse", (200.0, 100.0, 200.0, 22.0),
            outlets=7, outlettype=["", "", "", "", "", "", "int"]),
        box("obj-prepend", "newobj", "prepend note", (200.0, 140.0, 92.0, 22.0),
            outlets=1, outlettype=[""]),

        # Live sends all-notes-off (CC 123) when the transport stops. Without
        # it, whatever was sounding at the moment of the stop stays lit on the
        # neck forever -- its note-off never arrives.
        box("obj-prepend-cc", "newobj", "prepend cc", (430.0, 140.0, 78.0, 22.0),
            outlets=1, outlettype=[""]),
        box("obj-comment-cc", "comment", "CC 123 = all notes off",
            (516.0, 142.0, 200.0, 20.0)),

        # Ableton's song key. Only a Max device can read this -- the plugin
        # formats expose tempo and playhead position and nothing about key.
        #
        # It needs its own object because `jsui` draws but cannot touch the
        # Live API, and `v8` can touch it but cannot draw. They talk over a
        # `key <rootPc> <scaleName>` message.
        #
        # live.thisdevice gates it: asking Live anything before the device is
        # fully loaded is the classic Max for Live race, and comes back empty.
        box("obj-thisdevice", "newobj", "live.thisdevice", (560.0, 60.0, 110.0, 22.0),
            outlets=3, outlettype=["bang", "bang", ""]),
        box("obj-key", "newobj", "v8 chordlens-key.v8.js", (560.0, 100.0, 170.0, 22.0),
            inlets=1, outlets=1, outlettype=[""]),
        box("obj-comment-key", "comment", "song key -> the view",
            (740.0, 102.0, 180.0, 20.0)),

        # The UI.
        #
        # A jsui is a *UI* object, so it gets its own maxclass and names its
        # script through the "filename" attribute. Declaring it the way plain
        # objects are declared -- {"maxclass": "newobj", "text": "jsui foo.js"}
        # -- silently drops the script argument, and jsui falls back to
        # jsui_default.js, which draws a 2D dial. A dial appearing where your
        # interface should be means exactly this.
        box("obj-ui", "jsui", None,
            (20.0, 190.0, DEVICE_WIDTH, 140.0),
            inlets=1, outlets=1, outlettype=[""],
            extra={
                "filename": "chordlens-visualizer.js",
                "parameter_enable": 0,
                "presentation": 1,
                "presentation_rect": [0.0, 0.0, DEVICE_WIDTH, DEVICE_HEIGHT],
            }),

    ]

    lines = [
        line("obj-midiin", "obj-midiout"),
        line("obj-midiin", "obj-midiparse"),
        line("obj-midiparse", "obj-prepend"),            # outlet 0: notes
        line("obj-prepend", "obj-ui"),
        line("obj-midiparse", "obj-prepend-cc", outlet=2),  # outlet 2: control change
        line("obj-prepend-cc", "obj-ui"),
        line("obj-thisdevice", "obj-key"),               # loaded -> start observing
        line("obj-key", "obj-ui"),                       # key <rootPc> <scaleName>
    ]

    return {
        "patcher": {
            "fileversion": 1,
            "appversion": {
                "major": 9, "minor": 1, "revision": 4,
                "architecture": "x64", "modernui": 1,
            },
            "classnamespace": "box",
            "rect": [80.0, 80.0, 1100.0, 620.0],
            "openrect": [0.0, 0.0, DEVICE_WIDTH, DEVICE_HEIGHT],
            "openrectmode": 0,
            "openinpresentation": 1,
            "default_fontsize": 12.0,
            "default_fontface": 0,
            "default_fontname": "Ableton Sans Medium",
            "gridonopen": 1,
            "gridsize": [15.0, 15.0],
            "boxes": boxes,
            "lines": lines,
            "is_mpe": 0,
            "platform_compatibility": 0,
            "autosave": 0,
        }
    }


def chunk(tag: bytes, payload: bytes) -> bytes:
    return tag + struct.pack("<I", len(payload)) + payload


def build_amxd(patcher_json: str) -> bytes:
    body = patcher_json.encode("utf-8") + b"\x00"
    return (
        chunk(b"ampf", b"mmmm")
        + chunk(b"meta", struct.pack("<I", 1))
        + chunk(b"ptch", body)
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--install", action="store_true",
                        help="also copy device + script into the Live User Library")
    args = parser.parse_args()

    doc = patcher()
    text = json.dumps(doc, indent=4)

    maxpat = os.path.join(HERE, "ChordLens Visualizer.maxpat")
    amxd = os.path.join(HERE, "ChordLens Visualizer.amxd")

    with open(maxpat, "w") as f:
        f.write(text)
    with open(amxd, "wb") as f:
        f.write(build_amxd(text))

    print("wrote", maxpat)
    print("wrote", amxd, "(%d bytes)" % os.path.getsize(amxd))

    if args.install:
        dest = os.path.expanduser(
            "~/Music/Ableton/User Library/Presets/MIDI Effects/Max MIDI Effect")
        os.makedirs(dest, exist_ok=True)
        # The device loads its script by bare filename, resolved next to
        # itself -- so both files have to travel together.
        for name in ("ChordLens Visualizer.amxd", "chordlens-visualizer.js",
                     "chordlens-key.v8.js"):
            shutil.copy2(os.path.join(HERE, name), os.path.join(dest, name))
            print("installed", os.path.join(dest, name))

    return 0


if __name__ == "__main__":
    sys.exit(main())
