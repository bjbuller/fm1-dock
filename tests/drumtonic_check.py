#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""DRUMTONIC (modules/drumtonic) on this computer, through tests/drumtonic_host.c (a fake host): it starts and plays,
its pages draw, the SMK-37's pads play and layer, set steps, roll and fill, the faders pick up, the saves come back.
  tests/drumtonic_check.py          (needs cc; the screens it saw: build/host/drumtonic-*.ppm, the sound .wav)"""
import os
import struct
import subprocess
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
OUT = SRC / "build" / "host"
OUT.mkdir(parents=True, exist_ok=True)
EXE = OUT / "drumtonic_host"
SEQ, PLAY, REC, SAVE, HOME, FX, GLO, SEL = 11, 12, 13, 9, 8, 2, 7, 3
KNOB_BANK, FADER_BANK, LEFT, RIGHT = 14, 15, 16, 17
failures = []


def check(case, ok, why):
    print(f"  {'ok  ' if ok else 'FAIL'} {case}: {why}")
    if not ok:
        failures.append(case)


def build():
    subprocess.run(["cc", "-O1", "-g", "-w", "-fno-builtin", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    f"-I{SRC}/firmware/dock", f"-I{SRC}/modules/lib", f"-I{SRC}/modules/drumtonic/drumtonic", "-o", str(EXE),
                    str(SRC / "tests/drumtonic_host.c"), str(SRC / "modules/drumtonic/drumtonic_module.c")], check=True)


class Script:
    """events in order, `at` ms from the start"""
    def __init__(self):
        self.s, self.t = "", 0

    def to(self, t):
        assert t >= self.t
        self.t = t
        self.s += f"T {t}\n"
        return self

    def wait(self, d):
        return self.to(self.t + d)

    def raw(self, *lines):
        self.s += "".join(x + "\n" for x in lines)
        return self

    def tap(self, b):
        return self.raw(f"B {b}").wait(30).raw(f"b {b}").wait(30)

    def pad(self, p, v):
        return self.raw(f"D {p} {v}").wait(40).raw(f"U {p}")


def run(name, s, board="rgb", banks=None, other=0):
    env = dict(os.environ, BANKS_OTHER=str(other), **({"DT_BANKS": str(banks)} if banks else {}))
    r = subprocess.run([str(EXE), str(OUT / f"drumtonic-{name}"), board], input=s.s, capture_output=True, text=True, timeout=120, env=env)
    if r.returncode:
        raise SystemExit(f"{name}: exit {r.returncode}\n{r.stderr[-3000:]}")
    pads, hits, saved = {}, [], []
    for line in r.stdout.splitlines():
        w = line.split()
        if w[0] == "pads":
            pads[w[1][:-1]] = w[2:]
        elif w[0] == "hit":
            hits.append(tuple(map(int, w[1:])))
        elif w[0] == "bank":
            saved.append((int(w[1]), int(w[3])))
    d = (OUT / f"drumtonic-{name}.wav").read_bytes()[44:]
    return pads, struct.unpack(f"<{len(d) // 2}h", d)[0::2], hits, saved


def peak(x, t0, t1):
    return max((abs(v) for v in x[int(t0 * 44.1):int(t1 * 44.1)]), default=0)


def jump(x, t0, t1):
    y = x[int(t0 * 44.1):int(t1 * 44.1)]
    return max(abs(a - b) for a, b in zip(y, y[1:]))


def screen(name, shot):
    return (OUT / f"drumtonic-{name}-{shot}.ppm").read_bytes()


def on(c):
    return c != "000000" and c != "0a0a0a"


def main():
    build()
    print("DRUMTONIC")
    _, x, h, _ = run("play", Script().to(200).tap(PLAY).to(4200).tap(PLAY).to(9000), "fm1")
    check("silent", peak(x, 0, 190) == 0, "nothing before PLAY")
    check("plays", peak(x, 200, 4200) > 6000 and len(h) > 30, f"the demo pattern (peak {peak(x, 200, 4200)}, {len(h)} hits)")
    check("stops", peak(x, 8500, 9000) < 30, f"4 s after STOP (peak {peak(x, 8500, 9000)})")
    _, y, h2, _ = run("onecore", Script().raw("CORE 0").to(200).tap(PLAY).to(4200).tap(PLAY).to(9000), "fm1")
    d = max(abs(a - b) for a, b in zip(x, y))
    check("one core", h == h2 and d <= 2, f"without the second core: the same hits, the same sound (at most {d} apart)")
    _, y, h2, _ = run("lostcore", Script().to(200).tap(PLAY).to(2000).raw("CORE 2").to(4200).tap(PLAY).to(9000), "fm1")
    check("core lost", h == h2 and peak(y, 2000, 4200) < 32767 and peak(y, 8500, 9000) < 30, "the second core fails while playing: it plays on")

    # pads
    s = Script().to(100).raw("SHOT home").pad(8, 127).to(1100).pad(8, 40).to(2100)
    _, x, _, _ = run("vel", s)
    loud, soft = peak(x, 100, 1100), peak(x, 1100, 2100)
    check("pad velocity", loud > 1.5 * soft > 0, f"harder is louder ({loud} / {soft})")
    lat = next(i for i, v in enumerate(x) if abs(v) > 200) / 44.1 - 100
    check("pad latency", lat < 12, f"heard {lat:.1f} ms after the strike (with a render's 5.8)")
    _, x, _, _ = run("again", Script().to(100).pad(8, 127).to(175).pad(8, 127).to(1000))
    check("no pop", jump(x, 172, 200) < 2 * jump(x, 100, 172), f"the kick struck again while it rings: jump {jump(x, 172, 200)}, first hit's {jump(x, 100, 172)}")

    empty = lambda: Script().to(100).raw("B 8", "K 26 100").wait(30).raw("k 26", "b 8").wait(100)   # HOME + P16
    s = empty().tap(SEQ).raw("SHOT a").pad(0, 100).wait(60).raw("SHOT b").pad(4, 100).wait(60).raw("SHOT c").pad(4, 100).wait(60).raw("SHOT d")
    p, x, _, _ = run("steps", s)
    check("steps on pads", not any(map(on, p["a"])) and on(p["b"][0]) and not on(p["b"][4]) and on(p["c"][4]) and not on(p["d"][4]),
          "SEQ: a pad sets its step, again takes it out, its light follows")
    s = empty().tap(SEQ).tap(KNOB_BANK).pad(9, 100).wait(200).tap(KNOB_BANK).pad(2, 100).wait(60).raw("SHOT a", "K 5 100").wait(40).raw("k 5").wait(60).raw("SHOT b")
    p, x, _, _ = run("flip", s)
    check("pads choose the drum", p["a"][2].startswith("57"), f"KNOB BANK: SD struck, then its step 3 set ({p['a'][2]})")
    check("black keys choose too", not on(p["b"][2]), "the CP key: CP's steps, none set")

    s = empty().tap(PLAY).wait(300).raw("D 4 100", "D 10 90").wait(1000).raw("U 10", "U 4").wait(500)
    _, _, h, _ = run("roll", s)
    n = [t for t, c, v in h if c == 2]
    gaps = sorted(b - a for a, b in zip(n, n[1:]))
    check("roll", 8 <= len(n) <= 10 and 110 <= gaps[len(gaps) // 2] <= 140, f"1/16 held 1 s with CP: {len(n)} hits, {gaps[len(gaps) // 2]} ms apart (125)")
    check("roll velocity", all(v == 90 for t, c, v in h if c == 2), "at the pad's velocity")

    # REC: layering live, both on pads, kept over a save
    banks = OUT / "drumtonic-banks.bin"
    banks.unlink(missing_ok=True)
    s = empty().tap(REC).tap(PLAY).wait(480).pad(8, 100).wait(460).pad(9, 127).wait(460).pad(10, 90).raw("D 12 90", "D 13 90").wait(30).raw("U 12", "U 13").wait(2500)
    t0 = s.t
    s.wait(2000).tap(SAVE).wait(500)
    t1 = s.t
    s.tap(REC).tap(PLAY).wait(6000).tap(SEQ).wait(100).raw("SHOT seq")
    _, x, h, saved = run("rec", s, banks=banks)
    later = {c for t, c, v in h if t0 < t < t0 + 2000}
    check("live layering", later >= {0, 1, 2, 4, 5}, f"struck once with REC on, the drums play in the next bars: {sorted(later)}")
    check("save waits", saved and all(b <= 5 for b, n in saved) and len(saved) == 2, f"SAVE while playing: written after STOP {saved}")
    s = Script().to(100).raw("B 8", "K 26 100").wait(30).raw("k 26", "b 8").wait(100).tap(PLAY).wait(2200).tap(PLAY).wait(500).tap(SEQ).wait(100).raw("SHOT seq")
    _, _, h, _ = run("load", s, banks=banks)
    check("save comes back", {c for t, c, v in h} >= {0, 1, 2, 4, 5}, f"after a restart it plays {sorted({c for t, c, v in h})}")
    check("same steps", screen("rec", "seq")[-240 * 24 * 3 - 240 * 140 * 3:-240 * 24 * 3] == screen("load", "seq")[-240 * 24 * 3 - 240 * 140 * 3:-240 * 24 * 3], "SEQ looks the same before and after")
    full = OUT / "drumtonic-full.bin"
    full.unlink(missing_ok=True)
    _, _, _, saved = run("noroom", Script().to(100).tap(SEQ).pad(1, 100).wait(50).tap(SAVE).wait(300).raw("SHOT a"), banks=full, other=9)
    check("no room", not saved, "no free bank in the dock: nothing written, and it says so (drumtonic-noroom-a.ppm)")

    # faders: MASTER is the host's; bank 1 BD SD CP CH
    s = Script().to(100).raw("M 0xb0 70 10").wait(50).raw("SHOT a").raw("M 0xb0 70 127").wait(50).raw("M 0xb0 70 20").wait(50).raw("SHOT b").pad(8, 127).wait(600)
    _, x, _, _ = run("fader", s)
    _, y, _, _ = run("fader0", Script().to(100).raw("M 0xb0 70 10").wait(100).pad(8, 127).wait(600))
    check("fader", 0 < peak(x, 200, 800) < peak(y, 200, 800) / 3, f"BD's level follows once the fader passes it ({peak(x, 200, 800)}, before {peak(y, 200, 800)})")

    # the delay: 1/4 at 60 BPM is 1 s, the longest here; TEMPO down 60, BD's DLY up, TIME one on
    s = Script().to(100).raw(*["E 2 -1"] * 60).wait(100).raw("SHOT a").tap(4).raw(*["E 4 1"] * 100).wait(50).tap(FX).tap(FX).raw("E 2 1").wait(300).raw("SHOT b")
    t0 = s.t
    _, x, _, _ = run("delay", s.pad(8, 127).wait(1500))
    e = next((i for i in range(int(700 * 44.1), int(1400 * 44.1)) if abs(x[int(t0 * 44.1) + i]) > 60), 0) / 44.1
    check("1 s delay", 995 < e < 1015, f"BD's echo {e:.0f} ms after the strike (6 of them the render's)")

    p, _, _, _ = run("arrows", Script().to(100).tap(RIGHT).raw("SHOT a").tap(RIGHT).tap(LEFT).wait(1500).raw("SHOT b"))
    _ = run("arrows2", Script().to(100).raw("B 8", "K 2 100").wait(30).raw("k 2", "b 8").wait(1530).raw("SHOT b"))
    check("arrows", screen("arrows", "b") == screen("arrows2", "b"), "> > <: pattern 2")
    p, _, _, _ = run("amber", Script().to(100).pad(9, 100).raw("SHOT a").wait(300).raw("SHOT b"), "smk")
    check("older host", set(p["a"] + p["b"]) <= {"0", "1", "2"} and p["a"][9] == "1", f"no HB_PAD_RGB: only its own lights {' '.join(p['a'])}")
    s = Script().to(100)
    for b in (HOME, HOME, SEQ, 6, 6, 6, 6, 6, 6, 6, 6, 4, 5, FX, FX, FX, FX, FX):
        s.tap(b).wait(100).raw(f"SHOT p{s.t}")
    run("pages", s)
    check("pages", True, "every page drawn, no memory error (sanitizers)")
    print(f"{len(failures)} failed" if failures else "all ok")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
