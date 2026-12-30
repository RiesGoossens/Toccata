#!/usr/bin/env python3
"""Turns Lucide's SVG icons into the paths in src/app/iconpaths.h.

Usage: make_icons.py <folder with Lucide's svg files> > src/app/iconpaths.h
Get the folder with `npm pack lucide-static`. Needs fonttools.
"""
import re
import sys
from pathlib import Path

from fontTools.pens.recordingPen import RecordingPen
from fontTools.svgLib import SVGPath

# Our name for it: Lucide's name.
ICONS = {
    "new": "file-plus", "open": "folder-open", "save": "save", "undo": "undo-2", "redo": "redo-2",
    "select": "square-dashed-mouse-pointer", "copy": "copy", "paste": "clipboard-paste", "delete": "trash-2",
    "repeat": "copy-plus", "again": "rotate-cw", "send": "corner-down-right", "transpose": "arrow-up-down",
    "goto": "map-pin", "rewind": "skip-back", "play": "play", "stop": "square", "search": "search",
    "help": "keyboard", "keypad": "grid-3x3", "edit": "mouse-pointer-2", "write": "pencil",
    "repeats": "repeat", "add": "plus", "down": "chevron-down", "close": "x",
}


def commands(file):
    pen = RecordingPen()
    SVGPath.fromstring(file.read_bytes()).draw(pen)
    out = []
    for name, points in pen.value:
        letter = {"moveTo": "M", "lineTo": "L", "curveTo": "C", "qCurveTo": "Q", "closePath": "Z", "endPath": ""}[name]
        if name == "qCurveTo" and len(points) != 2:
            raise ValueError(f"{file.name}: an unexpected curve")
        numbers = " ".join(f"{round(v, 2):g}" for point in points for v in point)
        if letter:
            out.append(f"{letter} {numbers}".strip())
    return " ".join(out)


folder = Path(sys.argv[1])
print("// Made by tools/make_icons.py from Lucide (https://lucide.dev), ISC licence. Do not edit by hand.")
print("#pragma once\n\nnamespace toccata {\n")
print("struct IconPath {\n    const char* name;\n    const char* path; // M, L, C, Q and Z with absolute places on a grid of 24 by 24\n};\n")
print("inline constexpr IconPath iconPaths[] = {")
for ours, theirs in ICONS.items():
    print(f'    {{"{ours}", "{commands(folder / (theirs + ".svg"))}"}},')
print("};\n\n} // namespace toccata")
