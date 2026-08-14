{
    "patcher": {
        "fileversion": 1,
        "appversion": {
            "major": 9,
            "minor": 1,
            "revision": 4,
            "architecture": "x64",
            "modernui": 1
        },
        "classnamespace": "box",
        "rect": [
            80.0,
            80.0,
            1100.0,
            620.0
        ],
        "openrect": [
            0.0,
            0.0,
            760.0,
            169.0
        ],
        "openrectmode": 0,
        "openinpresentation": 1,
        "default_fontsize": 12.0,
        "default_fontface": 0,
        "default_fontname": "Ableton Sans Medium",
        "gridonopen": 1,
        "gridsize": [
            15.0,
            15.0
        ],
        "boxes": [
            {
                "box": {
                    "id": "obj-midiin",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "patching_rect": [
                        20.0,
                        60.0,
                        50.0,
                        22.0
                    ],
                    "text": "midiin",
                    "outlettype": [
                        "int"
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-comment-in",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [
                        78.0,
                        62.0,
                        220.0,
                        20.0
                    ],
                    "text": "MIDI from Live (clips included)"
                }
            },
            {
                "box": {
                    "id": "obj-midiout",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [
                        20.0,
                        130.0,
                        54.0,
                        22.0
                    ],
                    "text": "midiout"
                }
            },
            {
                "box": {
                    "id": "obj-comment-out",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [
                        82.0,
                        132.0,
                        200.0,
                        20.0
                    ],
                    "text": "passthrough -> instrument"
                }
            },
            {
                "box": {
                    "id": "obj-midiparse",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 7,
                    "patching_rect": [
                        200.0,
                        100.0,
                        200.0,
                        22.0
                    ],
                    "text": "midiparse",
                    "outlettype": [
                        "",
                        "",
                        "",
                        "",
                        "",
                        "",
                        "int"
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-prepend",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "patching_rect": [
                        200.0,
                        140.0,
                        92.0,
                        22.0
                    ],
                    "text": "prepend note",
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-prepend-cc",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "patching_rect": [
                        430.0,
                        140.0,
                        78.0,
                        22.0
                    ],
                    "text": "prepend cc",
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-comment-cc",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [
                        516.0,
                        142.0,
                        200.0,
                        20.0
                    ],
                    "text": "CC 123 = all notes off"
                }
            },
            {
                "box": {
                    "id": "obj-ui",
                    "maxclass": "jsui",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "patching_rect": [
                        20.0,
                        190.0,
                        760.0,
                        140.0
                    ],
                    "outlettype": [
                        ""
                    ],
                    "filename": "chordlens-visualizer.js",
                    "parameter_enable": 0,
                    "presentation": 1,
                    "presentation_rect": [
                        0.0,
                        0.0,
                        760.0,
                        169.0
                    ]
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "source": [
                        "obj-midiin",
                        0
                    ],
                    "destination": [
                        "obj-midiout",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-midiin",
                        0
                    ],
                    "destination": [
                        "obj-midiparse",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-midiparse",
                        0
                    ],
                    "destination": [
                        "obj-prepend",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-prepend",
                        0
                    ],
                    "destination": [
                        "obj-ui",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-midiparse",
                        2
                    ],
                    "destination": [
                        "obj-prepend-cc",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-prepend-cc",
                        0
                    ],
                    "destination": [
                        "obj-ui",
                        0
                    ]
                }
            }
        ],
        "is_mpe": 0,
        "platform_compatibility": 0,
        "autosave": 0
    }
}