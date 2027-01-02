#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The synth's two screen fonts (../font1.h) as web fonts, in fonts.css: Foma Small (16 px high) and Foma Big (32 px,
capitals; small letters show as capitals). Crisp at 16, 32, 48 .. px. The outlines are Terminus's pixels, so the fonts are
under OFL-1.1 (../LICENSES/OFL-1.1-Terminus.txt).    font.py      (needs fonttools and brotli)"""
import base64
import io
import re
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

HERE = Path(__file__).resolve().parent
SRC = (HERE.parent / "font1.h").read_text()


def table(name):
    body = re.search(name + r"\[\d+\] = \{(.*?)\};", SRC, re.S)[1]
    return [int(v, 16) for v in re.findall(r"0x[0-9a-fA-F]+", body)]


def outline(rows, w, base):
    """the pixels' outer edges, joined to loops: no seams between pixels at any size"""
    on = {(x, y) for y, r in enumerate(rows) for x in range(w) if r >> (w - 1 - x) & 1}
    edges = {}
    for x, y in on:
        for near, a, b in (((x, y - 1), (x, y), (x + 1, y)), ((x + 1, y), (x + 1, y), (x + 1, y + 1)),
                           ((x, y + 1), (x + 1, y + 1), (x, y + 1)), ((x - 1, y), (x, y + 1), (x, y))):
            if near not in on:
                edges.setdefault(a, []).append(b)
    pen = TTGlyphPen(None)
    while edges:
        at = start = next(iter(edges))
        loop, way = [], None
        while True:
            to = edges[at]
            n = next((p for p in to if way and (p[0] - at[0], p[1] - at[1]) == (-way[1], way[0])), to[0])  # (corners that touch: turn in)
            to.remove(n)
            if not to:
                del edges[at]
            d = (n[0] - at[0], n[1] - at[1])
            if d != way:
                loop.append(at)
            at, way = n, d
            if at == start:
                break
        pts = [(x * 64, (base - y) * 64) for x, y in loop]
        pen.moveTo(pts[0])
        for p in pts[1:]:
            pen.lineTo(p)
        pen.closePath()
    return pen.glyph()


def font(family, glyphs, w, h, base):
    names = {c: f"u{c:04X}" for c in glyphs}
    fb = FontBuilder(h * 64, isTTF=True)
    fb.setupGlyphOrder([".notdef", *names.values()])
    fb.setupCharacterMap(names)
    fb.setupGlyf({".notdef": TTGlyphPen(None).glyph(), **{names[c]: outline(r, w, base) for c, r in glyphs.items()}})
    fb.setupHorizontalMetrics({n: (w * 64, fb.font["glyf"][n].xMin if hasattr(fb.font["glyf"][n], "xMin") else 0) for n in [".notdef", *names.values()]})
    fb.setupHorizontalHeader(ascent=base * 64, descent=(base - h) * 64)
    fb.setupNameTable({"familyName": family, "styleName": "Regular", "copyright": "Copyright (C) 2020 Dimitar Toshkov Zhekov (the outlines); OFL-1.1",
                       "licenseDescription": "SIL Open Font License, Version 1.1", "licenseInfoURL": "https://openfontlicense.org"})
    fb.setupOS2(sTypoAscender=base * 64, sTypoDescender=(base - h) * 64, sTypoLineGap=0, usWinAscent=base * 64, usWinDescent=(h - base) * 64)
    fb.setupPost(isFixedPitch=1)
    fb.font["head"].created = fb.font["head"].modified = 0
    fb.font.recalcTimestamp = False
    fb.font.flavor = "woff2"
    out = io.BytesIO()
    fb.save(out)
    return out.getvalue()


def main():
    s, b = table("FONT1_S"), table("FONT1_L")
    small = {32 + i: s[16 * i:16 * i + 16] for i in range(95)}
    big = {32 + i: b[32 * i:32 * i + 32] for i in range(64)}
    small[0xFC] = [0x24 if y in (2, 3) else r for y, r in enumerate(small[ord("u")])]          # u with its dots
    big.update({c: big[c - 32] for c in range(97, 123)})
    css = ["/* Foma Small, Foma Big: made by font.py from Terminus, Copyright (C) 2020 Dimitar Toshkov Zhekov, OFL-1.1 */"]
    for family, data in (("Foma Small", font("Foma Small", small, 8, 16, 12)), ("Foma Big", font("Foma Big", big, 16, 32, 24))):
        css.append(f'@font-face {{ font-family:"{family}"; src:url(data:font/woff2;base64,{base64.b64encode(data).decode()}) format("woff2"); }}')
        print(family, len(data), "B")
    (HERE / "fonts.css").write_text("\n".join(css) + "\n")


if __name__ == "__main__":
    main()
