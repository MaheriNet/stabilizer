#!/usr/bin/env python3
# Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT
"""Convert an X11 misc-fixed PCF font (public domain) into a C header of 9-bit-wide glyph rows.

Usage: tools/gen_font.py /usr/share/X11/fonts/misc/9x15-ISO8859-1.pcf.gz > src/gui/font9x15.h
Requires Pillow.
"""
import gzip
import io
import sys

from PIL import PcfFontFile

W, H, ASCENT = 9, 15, 12
FIRST, LAST = 0x20, 0x7E


def main(path):
    data = open(path, "rb").read()
    if path.endswith(".gz"):
        data = gzip.decompress(data)
    font = PcfFontFile.PcfFontFile(io.BytesIO(data))

    out = [
        "/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT",
        "   Glyph data: X11 misc-fixed 9x15 (public domain), converted with tools/gen_font.py. */",
        "#ifndef FONT9X15_H",
        "#define FONT9X15_H",
        "#include <stdint.h>",
        f"#define FONT_W {W}",
        f"#define FONT_H {H}",
        f"#define FONT_FIRST 0x{FIRST:02X}",
        f"#define FONT_LAST 0x{LAST:02X}",
        "/* One uint16_t per row, bit 8 = leftmost pixel. */",
        f"static const uint16_t FONT9X15[{LAST - FIRST + 1}][{H}] = {{",
    ]
    for code in range(FIRST, LAST + 1):
        rows = [0] * H
        glyph = font.glyph[code]
        if glyph:
            _, (x0, y0, x1, y1), _, im = glyph
            px = im.load()
            for gy in range(y1 - y0):
                for gx in range(x1 - x0):
                    if px[gx, gy]:
                        row, col = ASCENT + y0 + gy, x0 + gx
                        if 0 <= row < H and 0 <= col < W:
                            rows[row] |= 1 << (W - 1 - col)
        label = chr(code).replace("\\", "backslash").replace("*", "star")
        out.append("    {" + ",".join(f"0x{r:03X}" for r in rows) + f"}}, /* {label} */")
    out += ["};", "#endif", ""]
    sys.stdout.write("\n".join(out))


if __name__ == "__main__":
    main(sys.argv[1])
