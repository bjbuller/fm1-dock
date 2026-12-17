#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FOMADRUMS (modules/fomadrums) on this computer, through tests/fomadrums_host.c (a fake host): it starts, its
presets play, its pages draw, the SMK-37's pads toggle steps on PATTERN and play tracks elsewhere (their lights
too), and its acoustic kit (the data pack FOMAKIT, modules/fomadrums/fomakit.bin) loads and plays with velocity.
  tests/fomadrums_check.py          (needs cc; the screens it saw: build/host/fomadrums-*.ppm, the sound .wav)"""
import struct
import subprocess
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
OUT = SRC / "build" / "host"
OUT.mkdir(parents=True, exist_ok=True)
EXE = OUT / "fomadrums_host"
KIT = SRC / "modules/fomadrums/fomakit.bin"
failures = []


def check(case, ok, why):
    print(f"  {'ok  ' if ok else 'FAIL'} {case}: {why}")
    if not ok:
        failures.append(case)


def build():
    srcs = sorted(str(p) for p in (SRC / "modules/fomadrums").glob("*.c"))
    subprocess.run(["cc", "-O1", "-w", "-fno-builtin", f"-I{SRC}/firmware/dock", f"-I{SRC}/modules/lib",
                    f"-I{SRC}/modules/fomadrums", "-o", str(EXE), str(SRC / "tests/fomadrums_host.c"), *srcs],
                   check=True)


def run(name, board, script, kit=None, banks=None):
    env = dict(__import__("os").environ, **({"FD_BANKS": str(banks)} if banks else {}))
    args = [str(EXE), str(OUT / f"fomadrums-{name}"), board] + ([str(kit)] if kit else [])
    r = subprocess.run(args, input=script, capture_output=True, text=True, timeout=120, env=env)
    if r.returncode:
        raise SystemExit(f"{name}: exit {r.returncode}\n{r.stderr}")
    pads = {}
    for line in r.stdout.splitlines():
        if line.startswith("pads "):
            k, v = line[5:].split(":", 1)
            top, bottom = v.split("|")
            pads[k] = (top.split()[1:], bottom.split()[1:])
    d = (OUT / f"fomadrums-{name}.wav").read_bytes()[44:]
    left = struct.unpack(f"<{len(d) // 2}h", d)[0::2]
    return pads, left


def peak(x, t0, t1):
    return max((abs(v) for v in x[int(t0 * 44100):int(t1 * 44100)]), default=0)


def main():
    build()
    print("FOMADRUMS")
    pads, x = run("play", "fm1", "T 200\nB 12\nb 12\nT 2200\nB 12\nb 12\nT 4000\n")
    check("silent", peak(x, 0, 0.19) == 0, "nothing before PLAY")
    check("plays", peak(x, 0.2, 2.2) > 8000, f"the HOUSE preset after PLAY (peak {peak(x, 0.2, 2.2)})")
    beats = [peak(x, 0.2 + 0.5 * i, 0.25 + 0.5 * i) for i in range(4)]
    check("four on the floor", min(beats) > 8000, f"a kick each beat at 120 BPM {beats}")
    ring = peak(x, 3.5, 4.0)
    check("stops", ring < min(beats) // 10, f"only the effects' tails 1.3 s after STOP (peak {ring})")

    pads, x = run("pads", "smk", "T 100\nSHOT home\nP 8 127\nT 600\nP 8 40\nT 1100\nB 11\nb 11\nT 1200\nSHOT seq\n"
                  "P 1 100\nT 1300\nSHOT toggled\nP 1 100\nT 1400\nSHOT untoggled\n")
    top, bottom = pads["home"]
    check("home pads", top[0] == "A" and bottom[0] == "A" and "T" in bottom,
          f"top: the selected track; bottom: amber low drums, teal the rest ({' '.join(bottom)})")
    loud, soft = peak(x, 0.1, 0.6), peak(x, 0.6, 1.1)
    check("pad velocity", loud > 2 * soft > 0, f"a pad plays its track, harder louder ({loud} / {soft})")
    check("seq pads", pads["seq"][0][1] == "." and pads["toggled"][0][1] == "T" and pads["untoggled"][0][1] == ".",
          "on PATTERN a pad adds its step, again removes it")
    check("seq pads play nothing", peak(x, 1.15, 1.4) < 300, "toggling a step is silent")

    if KIT.exists():
        pads, x = run("kit", "smk", "T 100\nB 11\nb 11\nT 200\nE 5 5\nT 300\nSHOT kit\nB 6\nb 6\nT 310\nP 8 127\nT 900\nP 8 50\nT 1500\n",
                      KIT)
        loud, soft = peak(x, 0.3, 0.9), peak(x, 0.9, 1.5)
        check("acoustic kit", loud > 8000 and loud > 2 * soft > 0,
              f"MACHINE to the pack's kit: its KICK, with velocity ({loud} / {soft})")
        banks = OUT / "fomadrums-banks.bin"
        banks.unlink(missing_ok=True)
        run("save", "smk", "T 100\nB 11\nb 11\nT 200\nE 5 5\nT 300\nB 9\nb 9\nT 400\n", KIT, banks)
        hit = "T 100\nB 6\nb 6\nT 200\nP 8 127\nT 700\n"
        _, x = run("nokit", "smk", hit, None, banks)
        _, y = run("nokit909", "smk", hit + "", None, None)
        check("kit removed", x == y, "a song saved with track 1 on ACOUST, loaded without the pack: track 1 plays the 909 BD")
        _, x = run("top", "fm1", "T 100\nB 11\nb 11\nT 200\nE 5 20\nT 300\nB 6\nb 6\nT 350\nP 8 127\nT 800\n")
        _, y = run("efm", "fm1", "T 100\nB 11\nb 11\nT 200\nE 5 4\nT 300\nB 6\nb 6\nT 350\nP 8 127\nT 800\n")
        check("kit hidden", x == y, "without the pack MACHINE stops at EFM (ACOUST isn't there)")
    else:
        check("acoustic kit", False, f"{KIT} missing (modules/fomadrums/kit/fetch.sh, fomakit.py)")
    print(f"{len(failures)} failed" if failures else "all ok")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
