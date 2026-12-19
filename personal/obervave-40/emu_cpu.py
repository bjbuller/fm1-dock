#!/usr/bin/env python3
"""OBERVAVE's render time in fm1-emu: new (argv[1]) and old (argv[2]) FM-1 images, a chord on programs 1.. as PRESETS
steps them, 240 and 360 MHz. Prints the host's render line (worst % of a block, overruns)."""
import subprocess, sys, re
from pathlib import Path
SRC = Path(__file__).resolve().parents[2]
chord = "".join(f",5200:{k},8200:{k}^" for k in (14, 16, 18, 19, 21, 23, 25, 26))
pick = "700:8,750:8^,900:e6:3,1100:8,1150:8^"        # (slot 3: OBERVAVE after CS-1, SCINTILLA)
for name, binp in (("new 4.0", sys.argv[1]), ("old 3.0.1", sys.argv[2])):
    for mhz in (240, 360):
        for prog in (0, 1, 2, 3, 5, 8, 12, 20):
            keys = pick + (f",4800:e6:{prog}" if prog else "") + chord
            out = f"/tmp/emu_{name[:3]}_{mhz}_{prog}"
            r = subprocess.run([sys.executable, str(SRC / "tools/dock.py"), "emu", "--bin", binp, "--ms", "9000", "--mhz", str(mhz),
                                "--keys", keys, "--out", out], capture_output=True, text=True)
            txt = r.stdout + r.stderr
            lines = [l for l in txt.splitlines() if "worst" in l or "overrun" in l or "obervave" in l.lower()]
            try:
                log = (Path(out) / "log.txt").read_text()
                lines += [l for l in log.splitlines() if "obervave" in l.lower() or "worst" in l][:3]
            except OSError:
                pass
            print(f"{name} {mhz} MHz program +{prog}: " + " | ".join(lines)[:600])
