#!/usr/bin/env python3
"""The letters of the messages at the top of the screen ("Your game has been saved").

    pip install freetype-py; python3 scripts/make_message_font.py

CLAW.EXE writes them with Windows' Arial, 12 px high and stretched to 8 px wide
(CreateFont at 0x423310). Here: Liberation Sans (OFL, the same shapes), drawn at
that size into 1-bit letters -> OpenClaw/Engine/UserInterface/MessageFont.inc.
Latin with accents, Polish and Cyrillic.
"""
import glob
import os
import freetype as ft

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(REPO, "OpenClaw", "Engine", "UserInterface", "MessageFont.inc")
FONT = glob.glob("/usr/share/fonts/**/LiberationSans-Regular.ttf", recursive=True)[0]
PX_W, PX_H = 14, 10           # em: "Your game has been saved" as wide as in the original
ROWS, BASE = 14, 10           # rows of a letter, the baseline's row

chars = list(range(0x20, 0x7F)) + list(range(0xA1, 0x180)) + list(range(0x400, 0x460))


def glyph(face, c):
    face.load_char(chr(c), ft.FT_LOAD_RENDER | ft.FT_LOAD_TARGET_MONO | ft.FT_LOAD_FORCE_AUTOHINT)
    g, b = face.glyph, face.glyph.bitmap
    left = max(0, g.bitmap_left)
    rows = [0] * ROWS
    for r in range(b.rows):
        y = BASE - g.bitmap_top + r
        if not 0 <= y < ROWS:
            continue
        for x in range(b.width):
            if b.buffer[r * b.pitch + x // 8] >> (7 - x % 8) & 1 and left + x < 16:
                rows[y] |= 0x8000 >> (left + x)
    return min(16, g.advance.x >> 6), rows


def main():
    face = ft.Face(FONT)
    face.set_char_size(PX_W * 64, PX_H * 64, 72, 72)
    lines = ["// Made by scripts/make_message_font.py from Liberation Sans (SIL Open Font License)",
             "// code point, advance, rows (bit 15 = left)"]
    for c in chars:
        if not face.get_char_index(chr(c)):
            continue
        adv, rows = glyph(face, c)
        lines.append("{ 0x%04X, %d, { %s } }," % (c, adv, ", ".join("0x%04X" % r for r in rows)))
    with open(OUT, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(OUT, len(lines) - 2, "letters")


if __name__ == "__main__":
    main()
