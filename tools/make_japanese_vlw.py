"""Rasterize Noto Sans JP into the grayscale VLW format used by M5GFX."""

import argparse
import struct
from pathlib import Path
import unicodedata

from fontTools.ttLib import TTFont
from PIL import ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    size = 16
    face = ImageFont.truetype(str(args.font), size)
    face.set_variation_by_axes([500])
    with TTFont(args.font) as source:
        codepoints = sorted(source.getBestCmap())

    records = bytearray()
    bitmaps = bytearray()
    # Keep full Latin descenders within the dashboard's 20 px row pitch.
    ascent, descent = 14, 4
    for code in codepoints:
        if not 32 <= code <= 0xFFFF or unicodedata.category(chr(code)) == "Cc":
            continue
        char = chr(code)
        mask, (left, top) = face.getmask2(char, mode="L", anchor="ls")
        width, height = mask.size
        pixels = bytes(mask)
        first_row = max(0, -ascent - top)
        last_row = max(first_row, min(height, descent - top))
        pixels = pixels[first_row * width:last_row * width]
        top += first_row
        height = len(pixels) // width if width else 0
        if not width or not height:
            # M5GFX visits the first bitmap row even for a blank glyph.
            width = height = 1
            left = top = 0
            pixels = b"\0"
        advance = round(face.getlength(char))
        records.extend(struct.pack(">7i", code, height, width, advance, -top, left, 0))
        bitmaps.extend(pixels)

    header = struct.pack(">6i", len(records) // 28, 11, size, 0, ascent, descent)
    args.output.write_bytes(header + records + bitmaps)
    print(f"{len(records) // 28} glyphs, {ascent}/{descent} ascent/descent, "
          f"{args.output.stat().st_size} bytes")


if __name__ == "__main__":
    main()
