"""Writes src/layout/textwidths.h: how wide each letter of the score's text font is.

The layout does not use Qt, and must give the same lines and pages on every computer.

    pip install fonttools
    python tools/measure_text_font.py
"""
from pathlib import Path

from fontTools.ttLib import TTFont

root = Path(__file__).resolve().parent.parent


def widths(style):
    font = TTFont(root / f"resources/fonts/Edwin-{style}.otf")
    scale = 1000 / font["head"].unitsPerEm
    return {code: round(font["hmtx"][name][0] * scale) for code, name in sorted(font.getBestCmap().items()) if code >= 32}


roman, bold = widths("Roman"), widths("Bold")
rows = [f"{{0x{code:X}, {width}, {bold.get(code, width)}}}" for code, width in roman.items()]
lines = [", ".join(rows[i:i + 6]) for i in range(0, len(rows), 6)]
(root / "src/layout/textwidths.h").write_text(
    "#pragma once\n// Made by tools/measure_text_font.py from the Edwin font. Do not edit.\n\nnamespace toccata {\n\n"
    "// Widths in thousandths of the font size, by code point.\n"
    "struct LetterWidth {\n    char32_t letter;\n    short roman;\n    short bold;\n};\n"
    "inline constexpr LetterWidth letterWidths[] = {\n    " + ",\n    ".join(lines) + "};\n\n} // namespace toccata\n")
