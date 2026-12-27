#!/usr/bin/env python3
"""Turn an open font into the big digits in firmware/src/fonts/digits.h.

    pip install pillow
    python3 tools/make_digits.py BarlowCondensed-Medium.ttf 128 88 50

The numbers are digit heights in pixels. Only use fonts with a free license
and add them to THIRD_PARTY.md.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

CHARS = "0123456789:-\u00b0"
OUT = Path(__file__).resolve().parent.parent / "firmware/src/fonts/digits.h"


def font_with_digit_height(path, height):
    size = height
    while True:
        font = ImageFont.truetype(path, size)
        left, top, right, bottom = font.getbbox("1")
        if bottom - top >= height:
            return font
        size += 1


def main():
    path, heights = sys.argv[1], [int(h) for h in sys.argv[2:]]
    name = Path(path).stem
    out = [
        f"// Made by tools/make_digits.py from {name}. Do not edit by hand.",
        "// Barlow is Copyright 2017 The Barlow Project Authors, SIL Open Font License 1.1,",
        "// see THIRD_PARTY.md.",
        "#pragma once",
        '#include "fonts/digit_font.h"',
        "",
    ]
    for height in heights:
        font = font_with_digit_height(path, height)
        # Every digit gets the same width, so the picture does not jump when the time changes.
        digit_width = max(round(font.getlength(c)) for c in "0123456789")
        glyphs = []
        for index, char in enumerate(CHARS):
            canvas = Image.new("1", (3 * height, 3 * height), 0)
            ImageDraw.Draw(canvas).text((height, 2 * height), char, font=font, fill=1, anchor="ls")
            ink = canvas.getbbox()
            image = canvas.crop(ink)
            width, rows = image.size
            top = ink[1] - 2 * height
            advance = digit_width if char.isdigit() else round(font.getlength(char))
            x = (advance - width) // 2
            data = image.tobytes()
            out.append(f"static const uint8_t digits{height}_{index}[] PROGMEM = {{")
            for i in range(0, len(data), 24):
                out.append("  " + ",".join(str(b) for b in data[i:i + 24]) + ",")
            out.append("};")
            glyphs.append(f"  {{0x{ord(char):02X}, {width}, {rows}, {x}, {top}, {advance}, digits{height}_{index}}},")
        out.append(f"static const DigitGlyph digits{height}Glyphs[] = {{")
        out += glyphs
        out.append("};")
        out.append(f"static const DigitFont Digits{height} = {{digits{height}Glyphs, {len(CHARS)}, {height}}};")
        out.append("")
    OUT.write_text("\n".join(out), encoding="utf-8")
    print(f"wrote {OUT}, {OUT.stat().st_size} bytes of source")


if __name__ == "__main__":
    main()
