#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The FomaDrums kit maker as one file that opens from anywhere, no server: page.html with docs/dock.js, kit.js and page.js in it.
  build.py [OUT.html]          default build/fomadrums-kit-maker-vVERSION.html"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VERSION = "0.1.4"


def main():
    js = "\n".join((ROOT / f if "/" in f else HERE / f).read_text() for f in ("docs/dock.js", "kit.js", "page.js"))
    js = re.sub(r"(?m)^import .*?;$", "", js)
    js = re.sub(r"(?m)^export \{.*?\};$", "", js)
    js = re.sub(r"(?m)^export ", "", js)
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build" / f"fomadrums-kit-maker-v{VERSION}.html"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text((HERE / "page.html").read_text().replace("@VERSION@", VERSION).replace("@FONTS@", (HERE / "fonts.css").read_text()).replace("@SCRIPT@", js.replace("</script", "<\\/script")))
    print(out, out.stat().st_size, "B")


if __name__ == "__main__":
    main()
