#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FOMADRUMS (modules/fomadrums) on this computer, through tests/fomadrums_host.c (a fake host): it starts, its
presets play, its pages draw, the SMK-37's pads toggle steps on PATTERN and play tracks elsewhere (their lights
too), a sampled kit made here (the data pack FOMAKIT) loads and plays with velocity, a break
made here (clicks at known pitches: FOMAKIT3) plays its slices from the pads, early hits are recorded on the step they
are nearest and struck once, and a drum struck again while it rings does not pop.
  tests/fomadrums_check.py          (needs cc; the screens it saw: build/host/fomadrums-*.ppm, the sound .wav)"""
import struct
import subprocess
import sys
import wave
from math import cos, pi, sin
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
OUT = SRC / "build" / "host"
OUT.mkdir(parents=True, exist_ok=True)
EXE = OUT / "fomadrums_host"
KIT = OUT / "fomadrums-kit.bin"                     # make_kit()'s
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
    args = [str(EXE), str(OUT / f"fomadrums-{name}"), board] + ([str(k) for k in kit] if isinstance(kit, list) else [str(kit)] if kit else [])
    r = subprocess.run(args, input=script, capture_output=True, text=True, timeout=120, env=env)
    if r.returncode:
        raise SystemExit(f"{name}: exit {r.returncode}\n{r.stderr}")
    pads = {}
    for line in r.stdout.splitlines():
        if line.startswith("pads "):
            k, v = line[5:].split(":", 1)
            top, bottom = v.split("|")
            pads[k] = (top.split()[1:], bottom.split()[1:])
        elif line.startswith("rgb "):
            k, v = line[4:].split(":", 1)
            pads[k + " rgb"] = [tuple(bytes.fromhex(c)) for c in v.split()]
    d = (OUT / f"fomadrums-{name}.wav").read_bytes()[44:]
    left = struct.unpack(f"<{len(d) // 2}h", d)[0::2]
    return pads, left


def peak(x, t0, t1):
    return max((abs(v) for v in x[int(t0 * 44100):int(t1 * 44100)]), default=0)


def jump(x, t0, t1):
    """the biggest step from one sample to the next"""
    a = x[int(t0 * 44100):int(t1 * 44100)]
    return max(abs(q - p) for p, q in zip(a, a[1:]))


def pitch(x, t0, t1):
    """Hz, by its zero crossings upwards"""
    a = x[int(t0 * 44100):int(t1 * 44100)]
    return sum(p < 0 <= q for p, q in zip(a, a[1:])) / (t1 - t0)


def make_break():
    """a "break" of 16 slices of 0.2 s, slice i a sine of 200 + 100 i Hz, through fomakit.py: FOMAKIT3's bank"""
    w = OUT / "fomadrums-break.wav"
    with wave.open(str(w), "wb") as f:
        f.setparams((1, 2, 22050, 0, "NONE", ""))
        f.writeframes(b"".join(struct.pack("<h", int(20000 * sin(2 * pi * (200 + 100 * (n // 4410)) * n / 22050)))
                               for n in range(16 * 4410)))
    t = OUT / "fomadrums-break.txt"
    t.write_text(f"kit TESTBRK\nslice 16 {w.name}\n")
    subprocess.run([sys.executable, str(SRC / "modules/fomadrums/fomakit.py"), str(t), str(OUT / "fomadrums-break.bin")],
                   check=True, stdout=subprocess.DEVNULL)
    return f"FOMAKIT3={OUT / 'fomadrums-break.bin'}"


def song_of(banks, slot=0):
    """a saved song (groove.h's song_t: banks 1 and 2, song 2's 3 and 4)"""
    d = banks.read_bytes()
    n = struct.unpack_from("<8i", d)
    size = (len(d) - 256 * 4) // 256
    return b"".join(d[256 * 4 + size * b:256 * 4 + size * b + n[b]] for b in (1 + 2 * slot, 2 + 2 * slot))


PATS = 167                                         # where song_t's patterns are, and what follows them
MORE = PATS + 16 * 640


def steps_of(banks, pattern, track):
    """a saved song's steps of a track: {step: voice}"""
    song, at = song_of(banks), PATS + 640 * pattern + 16 * track
    return {s: song[at + s] for s in range(16) if song[at + 128 + s] & 1}


def layers_of(banks, pattern, track):
    """and {step: (velocity, second voice or -1)}"""
    song, at = song_of(banks), MORE + 256 * pattern + 16 * track
    return {s: (song[at + s] & 127, (song[at + 128 + s] & 31) - 1) for s in steps_of(banks, pattern, track)}


def layers():
    """how hard each hit was, and two sounds on a step"""
    kit, banks = make_break(), OUT / "fomadrums-banks3.bin"
    banks.unlink(missing_ok=True)
    rec = BREAK + "T 150\nE 6 9\nT 700\nB 13\nb 13\nT 800\nB 12\nb 12\n"
    s = rec + "T 2800\nP 2 30\nT 3300\nP 2 70\nT 3800\nP 2 120\nT 3805\nP 9 90\nT 4600\nB 13\nb 13\n"
    _, x = run("levels", "smk", s + "T 8700\nB 12\nb 12\nT 9000\nB 9\nb 9\nT 9800\n", [kit], banks)
    got = layers_of(banks, 9, 4)
    check("velocity kept", [got.get(i, (0,))[0] for i in (0, 4, 8)] == [30, 70, 120], f"hits of 30, 70 and 120: {got}")
    p = [peak(x, 6.81 + t, 6.95 + t) for t in (0, 0.5)]
    check("velocity played", abs(p[1] / max(p[0], 1) - 70 / 30) < 0.4, f"and they play back so ({p})")
    both = x[int((7.8 + 0.02) * 44100):int((7.8 + 0.17) * 44100)]
    tone = [abs(sum(v * complex(cos(2 * pi * f * i / 44100), sin(2 * pi * f * i / 44100)) for i, v in enumerate(both))) for f in (400, 1100, 700)]
    check("two on a step", got.get(8) == (120, 9) and min(tone[:2]) > 8 * tone[2],
          f"slices 3 and 10 struck together are both on step 9 and both sound ({[int(t / 1e4) for t in tone]}: 400, 1100, 700 Hz)")
    # a hit on a step that has another sound is added; the same sound again takes its new velocity; stopped, it is replaced
    s = rec.replace("B 12\nb 12\n", "P 4 50\nT 900\nB 13\nb 13\nT 950\nB 9\nb 9\nT 1700\n")
    run("stopped", "smk", s, [kit], banks)
    got = steps_of(banks, 9, 4), layers_of(banks, 9, 4)
    check("step entry", got[0][0] == 4 and got[1][0] == (50, -1), f"stopped, a pad writes the cursor's step anew ({got[1][0]})")
    # a song of the version before (it ended after the patterns): it loads, its accents loud
    d, size = bytearray(banks.read_bytes()), (banks.stat().st_size - 1024) // 256
    struct.pack_into("<i", d, 8, MORE + 1 - size)
    d[1024 + size + PATS + 640 * 9 + 16 * 4 + 128 + 4 - 0] |= 2        # step 5's accent
    banks.write_bytes(d)
    old = steps_of(banks, 9, 4)
    _, x = run("old", "smk", "T 300\nB 12\nb 12\nT 2300\nB 12\nb 12\nT 2600\nB 9\nb 9\nT 3500\n", [kit], banks)
    check("old song", steps_of(banks, 9, 4) == old and len(song_of(banks)) > MORE + 4000 and
          abs(peak(x, 0.82, 0.95) / max(peak(x, 1.32, 1.45), 1) - 1.27) < 0.1,
          f"a song saved before loads with its steps, an accent at 127 and the rest at 100 ({peak(x, 0.82, 0.95)} / {peak(x, 1.32, 1.45)})")


# the break on track 5 (MACHINE to the last), then SCOPE, at 90 ms
BREAK = "T 20\nE 0 4\nT 30\nB 11\nb 11\nT 40\nE 5 40\nT 60\nB 6\nb 6\nT 90\n"


def make_kit():
    """a drum kit of eight sounds on the tracks' voices, 0.15 s (the kick 0.05 s) sines of 300 Hz and up by 300: FOMAKIT2's bank"""
    lines = ["kit EIGHT"]
    for i, name in enumerate("KICK@BD SNARE@SD HAT@CH RIDE@OH SNARE2@CP KICK2@LT GHOST@RS CRASH@CY".split()):
        w = OUT / f"fomadrums-kit{i}.wav"
        with wave.open(str(w), "wb") as f:
            f.setparams((1, 2, 22050, 0, "NONE", ""))
            f.writeframes(b"".join(struct.pack("<h", int(20000 * sin(2 * pi * 300 * (i + 1) * n / 22050))) for n in range(3300)))
        lines.append(f"{name} {0.15 if i else 0.05} {w.name}")
    (OUT / "fomadrums-kit.txt").write_text("\n".join(lines) + "\n")
    subprocess.run([sys.executable, str(SRC / "modules/fomadrums/fomakit.py"), str(OUT / "fomadrums-kit.txt"),
                    str(OUT / "fomadrums-kit.bin")], check=True, stdout=subprocess.DEVNULL)
    return f"FOMAKIT2={OUT / 'fomadrums-kit.bin'}"


def levels():
    """every machine's drums about as loud as the other machines' same drum (tests/fomadrums_levels.c)"""
    exe, m = OUT / "fomadrums_levels", SRC / "modules/fomadrums"
    subprocess.run(["cc", "-O1", "-w", "-fno-builtin", f"-I{SRC}/firmware/dock", f"-I{SRC}/modules/lib", f"-I{m}",
                    "-o", str(exe), str(SRC / "tests/fomadrums_levels.c"), str(m / "drums.c"), str(m / "voices.c"),
                    "-lm"], check=True)
    d = {}
    for line in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines():
        kit, voice, pk, _ = line.split()
        d.setdefault(voice, {})[kit] = float(pk)
    off = {v: d[v]["EFM"] / (sum(x := [p for k, p in d[v].items() if k != "EFM"]) / len(x))
           for v in ("BD", "SD", "RS", "CP", "LT", "MT", "HT", "CH", "OH", "CY", "RD", "CB")}
    check("EFM's levels", all(0.6 < r < 1.6 for r in off.values()),
          "each drum's peak re the other kits': " + " ".join(f"{v} {r:.2f}" for v, r in off.items()))


def duplicates():
    """DUPLICATE (ARP): the pattern whole in the next empty one; on SONG a part too; playing, no jump; nothing overwritten"""
    banks = OUT / "fomadrums-banks9.bin"
    press = lambda t, b: f"T {t}\nB {b}\nb {b}\n"
    size, msize = 5 * 8 * 16, 2 * 8 * 16
    def of(p):                                                                     # all that pattern p (from 1) has
        d = song_of(banks)
        return d[PATS + size * (p - 1):PATS + size * p] + d[PATS + 16 * size + msize * (p - 1):PATS + 16 * size + msize * p]
    def go(board, script):
        banks.unlink(missing_ok=True)
        pads, x = run("dup", board, script, None, banks)
        return song_of(banks)[10], pads, x                                         # the pattern in use, from 0
    for board in ("smkrgb", "fm1"):
        at, _, _ = go(board, press(100, 11) + press(200, 10) + "T 300\nSHOT dup\n" + press(400, 9) + "T 1900\n")
        check(f"duplicate {board}", at == 6 and of(7) == of(1) and any(of(7)), f"P1 is in P7, the first empty one, and that is in use (P{at + 1})")
    at, _, _ = go("smkrgb", press(100, 11) + press(200, 10) + press(300, 10) + press(600, 9) + "T 2100\n")
    check("duplicate twice", of(8) == of(7) == of(1), "again: P8, P1 as it was")
    at, _, _ = go("smkrgb", press(100, 11) + press(200, 10) + "T 300\nP 1 100\n" + press(400, 9) + "T 1900\n")
    check("duplicate, then change", of(7) != of(1) and at == 6, "a step more in P7 isn't in P1")
    at, _, _ = go("smkrgb", press(100, 11) + "".join(press(200 + 60 * i, 10) for i in range(12)) + "T 950\nSHOT full\n" + press(1000, 9) + "T 2500\n")
    check("duplicate, full", at == 15 and all(of(p) == of(1) for p in range(7, 17)) and of(2) != of(1), "all 16 taken: no more, nothing written over")
    # playing: the same sound on, bar after bar, as without it
    play = "T 50\nE 1 200\nT 60\nE 1 200\n" + press(100, 11) + press(1000, 12)
    _, _, x = go("smkrgb", play + "T 6000\n" + press(6010, 12) + press(6100, 9) + "T 7600\n")
    at, _, y = go("smkrgb", play + press(1500, 10) + "T 6000\n" + press(6010, 12) + press(6100, 9) + "T 7600\n")
    n = int(5.9 * 44100)
    check("duplicate, playing", at == 6 and list(x[:n]) == list(y[:n]), f"the duplicate (P{at + 1}) takes over at the bar's end and nothing is heard of it")
    # on SONG: parts 1 1 3 2, the second part (P3) duplicated: P7 after it, as many times
    song = "T 50\nE 1 200\nT 60\nE 1 200\n" + press(100, 11) + press(150, 11) + "".join(f"T {300 + 100 * i}\nP {q - 1} 100\n" for i, q in enumerate((1, 1, 3, 2)))
    go("smkrgb", song + "T 700\nE 2 -9\nT 750\nE 2 1\nT 780\nE 4 2\n" + press(800, 10) + "T 850\nSHOT dupsong\n" + press(900, 9) + "T 2400\n")
    check("duplicate on SONG", parts_of(banks)[0] == [(1, 2), (3, 3), (7, 3), (2, 1)] and of(7) == of(3), f"parts {parts_of(banks)[0]}")
    # while the song plays, from another page: the song stays on its way
    go("smkrgb", song + press(900, 11) + "T 950\nB 11\nb 11\n" + press(1000, 12) + press(1300, 11) + press(1500, 10) + press(5000, 12) + press(5100, 9) + "T 6700\n")
    check("duplicate in a song", parts_of(banks)[0] == [(1, 2), (3, 1), (2, 1)] and any(of(7)), f"the song's parts as they were {parts_of(banks)[0]}")
    # the ratchet's knob, by the second sound's
    for board, hit in (("smkrgb", "P 0 100\n"), ("fm1", "")):
        go(board, press(100, 11) + press(200, 3) + press(300, 3) + "T 400\nE 5 2\nT 500\nSHOT ratchet\n" + press(600, 9) + "T 2100\n")
        check(f"ratchet's knob {board}", song_of(banks)[PATS + 8 * 16] >> 3 & 7 == 2, "KNOB4 of PATTERN's third page: X3")


def whole_kits():
    """< >: a kit on all eight tracks at once"""
    kits, banks = [make_kit(), make_break()], OUT / "fomadrums-banks4.bin"
    banks.unlink(missing_ok=True)
    s = "T 100\nB 16\nb 16\nT 150\n" + "".join(f"P {8 + i} 100\nT {400 + 250 * i}\n" for i in range(8)) + "T 2300\nP 8 100\nP 15 100\nT 2500\n"
    _, x = run("kits", "smk", s + "B 9\nb 9\nT 3300\n", kits, banks)
    got = [round(pitch(x, 0.155 + 0.25 * i, 0.185 + 0.25 * i) / 300) for i in range(8)]
    check("a whole kit", got == [1, 2, 3, 4, 5, 6, 7, 8], f"< once: the eight pads play the kit's eight sounds, a lane each {got}")
    a = x[int(2.305 * 44100):int(2.335 * 44100)]
    tone = [abs(sum(v * complex(cos(2 * pi * f * i / 44100), sin(2 * pi * f * i / 44100)) for i, v in enumerate(a))) for f in (300, 2400, 1500)]
    check("lanes together", min(tone[:2]) > 8 * tone[2], "the kick's lane and the crash's sound at once")
    machines = lambda: [song_of(banks)[12 + 16 * t] for t in range(8)]
    one = machines()
    banks.unlink()
    run("mixed", "smk", "T 100\nB 9\nb 9\nT 900\n", kits, banks)
    mix = machines()
    banks.unlink()
    run("round", "smk", "T 100\n" + "".join(f"B 17\nb 17\nT {150 + 50 * i}\n" for i in range(7)) + "B 9\nb 9\nT 1300\n", kits, banks)
    check("kits go round", len(set(one)) == 1 and len(set(mix)) > 1 and machines() == mix,
          f"> past every kit (not the break) comes back to the mix there was ({one[0]}; {mix})")


def breaks():
    kit = make_break()
    pads, x = run("slices", "smk", BREAK + "T 200\nSHOT on\nP 0 120\nT 350\nP 9 120\nT 700\nE 0 -1\nT 750\n"
                  "SHOT drums\nP 8 120\nT 1300\nE 0 1\nT 1350\nSHOT back\n", [kit])
    a, b, c = pitch(x, 0.22, 0.34), pitch(x, 0.37, 0.53), pitch(x, 0.80, 0.95)
    check("pads play slices", abs(a - 200) < 15 and abs(b - 1100) < 15,
          f"the top left pad slice 1 (200 Hz: {a:.0f}), the bottom row's second slice 10 (1100 Hz: {b:.0f})")
    check("slices cut", jump(x, 0.345, 0.36) < 4000, f"slice 1 cut by slice 10 without a pop ({jump(x, 0.345, 0.36)})")
    check("pads by track", pads["drums"][0][3] == "A" and c < 150 and pads["back"][0].count("T") == 8,
          f"another track chosen, the pads are the drums again (the kick: {c:.0f} Hz)")
    # recorded at 120 BPM (a step is 125 ms): PLAY, then hits 40 ms before and after steps of the second bar
    banks = OUT / "fomadrums-banks2.bin"
    for name, off in (("early", -40), ("late", 40)):
        banks.unlink(missing_ok=True)
        s = BREAK + "T 150\nE 6 9\nT 700\nB 13\nb 13\nT 800\nB 12\nb 12\n"
        hits = [(0, 3), (4, 5), (7, 9), (10, 12)]
        for step, slice_ in hits:
            s += f"T {800 + 2000 + 125 * step + off}\nP {slice_} 100\n"
        s += "T 4600\nB 13\nb 13\nT 8700\nB 12\nb 12\nT 9000\nB 9\nb 9\nT 9800\n"
        _, x = run(name, "smk", s, [kit], banks)
        got = steps_of(banks, 9, 4)
        check(f"{name} hits", got == dict(hits), f"40 ms {name}, each on the step it is nearest: {got}")
        if name == "early":
            # struck once: from 60 ms after the hit the same slice still rings (a second strike at the step would restart it,
            # and it would last 40 ms longer)
            end = 0.80 + 2 + 0.5 - 0.04 + 0.2
            check("struck once", peak(x, end + 0.012, end + 0.035) < 1500,
                  f"an early hit is not struck again when its step comes (peak {peak(x, end + 0.012, end + 0.035)})")
            check("plays back", peak(x, 6.80 + 0.5, 6.80 + 0.65) > 4000, "and the next time round it plays from its step")
    # the kit deleted, the song loaded and saved, the kit back: the track is still on it
    other = [str(KIT)]
    _, x = run("away", "smk", "T 200\nB 6\nb 6\nT 300\nE 0 4\nT 400\nP 3 100\nT 700\nB 9\nb 9\nT 1500\n", other, banks)
    check("break away", peak(x, 0.4, 0.7) == 0, "its pack deleted: its slices are silent, no other drum plays them")
    _, x = run("again", "smk", "T 200\nB 6\nb 6\nT 300\nE 0 4\nT 400\nP 3 100\nT 700\n", [*other, kit], banks)
    check("break back", abs(pitch(x, 0.42, 0.55) - 500) < 15 and steps_of(banks, 9, 4) == dict(hits),
          "saved without it and the pack added again: the track has its break and its steps")


def controls():
    """the SMK-37's wheel, pedals and faders"""
    kits, banks = [make_kit(), make_break()], OUT / "fomadrums-banks5.bin"
    start = "T 100\nB 16\nb 16\nT 150\nE 6 9\nT 700\n"             # the drum kit on all tracks, pattern 10 (empty)
    bend = lambda v: f"M 0xe0 {(v + 8192) & 127} {(v + 8192) >> 7}\n"

    def onsets(x, t0, t1, gap=0.03):                # (a 300 Hz kick: a hit is a rise after quiet, or a restart)
        env = [peak(x, t0 + i * 0.002, t0 + i * 0.002 + 0.004) for i in range(int((t1 - t0) / 0.002))]
        out = []
        for i in range(4, len(env)):
            if env[i] > 1.35 * env[i - 4] and env[i] > 5000 and (not out or i * 0.002 - out[-1] > gap):
                out.append(i * 0.002)
        return out

    # stopped: the pad held, the wheel at each place, at 120 BPM: 62.5, 125, 250, 500 ms apart
    for name, v, ms in (("1/32", 8191, 62.5), ("1/16", 3500, 125), ("1/8", -3500, 250), ("1/4", -8192, 500)):
        _, x = run("roll", "smk", start + bend(v) + "T 750\nH 8 110\nT 2350\nh 8\nT 3300\n", kits)
        on = onsets(x, 0.7, 3.3)
        steps = [b - a for a, b in zip(on, on[1:])]
        check(f"roll {name}", len(on) == int(1600 / ms) + 1 and all(abs(s * 1000 - ms) < 12 for s in steps),
              f"held, a hit each {ms} ms, none once let go ({len(on)} hits)")
    _, x = run("centre", "smk", start + "H 8 110\nT 2000\nh 8\nT 2200\n", kits)
    check("no roll", len(onsets(x, 0.6, 2.2)) == 1, "the wheel at rest: one hit however long it is held")
    # playing and recorded: the pedal down for the second bar only
    tail = "T 8700\nB 12\nb 12\nT 9000\nB 9\nb 9\nT 9800\n"
    for name, v, want, rat in (("1/16", 3500, list(range(4, 12)), 0), ("1/8", -3500, [4, 6, 8, 10], 0), ("1/32", 8191, list(range(4, 12)), 1)):
        banks.unlink(missing_ok=True)
        run("rollrec", "smk", start + "T 800\nB 12\nb 12\n" + bend(v) + "T 2700\nM 0xb0 64 127\nT 3290\nH 8 100\nT 4255\nh 8\nT 4500\n"
            "M 0xb0 64 0\nT 5300\nP 9 100\n" + tail, kits, banks)
        got = steps_of(banks, 9, 0)
        song, at = song_of(banks), PATS + 640 * 9 + 128
        check(f"roll {name} recorded", sorted(got) == want and all((song[at + s] >> 3 & 7) == rat for s in want),
              f"struck on step 5, let go before 13: steps {[s + 1 for s in got]}{', each a ratchet of 2' if rat else ''}")
    check("pedal records", steps_of(banks, 9, 0) and not steps_of(banks, 9, 1),
          "the sustain pedal down is REC; what is played after it is up stays out")
    # the expression pedal: the crash (2400 Hz) with the toe down, at the heel, and back
    s = start + "P 15 100\nT 1000\nM 0xb0 11 0\nT 1300\nP 15 100\nT 1600\nM 0xb0 11 127\nT 1900\nP 15 100\nT 2200\n"
    _, x = run("expr", "smk", s, kits)
    a, b, c = peak(x, 0.7, 0.9), peak(x, 1.3, 1.5), peak(x, 1.9, 2.1)
    check("expression", b < a / 20 and abs(c - a) < a / 20, f"toe down open, heel closed: {a}, {b}, {c}")
    # a pad's bounce isn't a hit, fast hits are (stopped, REC writes each hit it takes to a step of its own)
    rec = start + "B 13\nb 13\nT 800\n"
    save = "T 2500\nB 13\nb 13\nT 2550\nB 9\nb 9\nT 3400\n"
    for name, hits, want in (("fast hits", [(i * 62, 110 - i * 5, 30) for i in range(8)], 8),
                             ("a bounce", [(0, 110, 12), (22, 100, 20), (400, 110, 25), (460, 30, 10)], 2)):
        banks.unlink(missing_ok=True)
        ev = sorted([(1000 + t, f"H 8 {v}") for t, v, n in hits] + [(1000 + t + n, "h 8") for t, v, n in hits])
        run("bounce", "smk", rec + "".join(f"T {t}\n{c}\n" for t, c in ev) + save, kits, banks)
        check(name, len(steps_of(banks, 9, 0)) == want, f"{len(hits)} strikes, {len(steps_of(banks, 9, 0))} hits")
    # a hit by hand 20 ms after the pattern's own, and 20 ms before it: one kick (0.05 s) each time, not two
    s = rec + "P 8 110\nT 900\nB 13\nb 13\nT 1000\nB 12\nb 12\n"
    _, x = run("once", "smk", s + "T 3020\nP 8 110\nT 4980\nP 8 110\nT 6000\nP 8 110\nT 6500\n", kits)
    got = [peak(x, a, a + 0.012) for a in (3.01, 3.057, 4.99, 5.037, 6.01)]
    check("one strike", min(got[0], got[2], got[4]) > 5000 and max(got[1], got[3]) < 1500, f"by hand on the pattern's kick, late and early: {got}")
    # a pad held and >: its track's kit alone
    banks.unlink(missing_ok=True)
    run("one", "smk", "T 100\nB 17\nb 17\nT 400\nH 9 100\nT 500\nB 17\nb 17\nT 600\nB 17\nb 17\nT 700\nh 9\nT 800\nH 2 100\nT 850\nB 17\nb 17\nT 900\nh 2\n"
        "T 1000\nB 9\nb 9\nT 1900\n", kits, banks)
    got = [song_of(banks)[12 + 16 * t] for t in range(8)]
    check("one drum's kit", got == [0, 2, 1, 0, 0, 0, 0, 0], f"a pad held, > twice, and a top pad, > once: machines {got}")
    # the mod wheel: every kind of kit shorter, the attack as it was, and back
    def length(x, t):                           # ms until it stays under a tenth of its peak
        env = [peak(x, t + i * 0.005, t + i * 0.005 + 0.01) for i in range(150)]
        return max(i for i, e in enumerate(env) if e > max(env) / 10) * 5, max(env[:2])
    for kit, setup, pad in (("808", 1, 7), ("909", 2, 7), ("EFM", 5, 7), ("a sample kit", 6, 7)):
        s = "T 100\n" + "".join(f"B 17\nb 17\nT {200 + 60 * i}\n" for i in range(setup)) + "T 600\n"
        for i, w in enumerate((0, 64, 127, 0)):
            s += f"M 0xb0 1 {w}\nT {900 * i + 900}\nP {8 + pad} 110\nT {900 * i + 1490}\n"
        _, x = run("tight", "smk", s + "T 4600\n", kits)
        r = [length(x, 0.9 * i + 0.9) for i in range(4)]
        ms, at = [a for a, _ in r], [b for _, b in r]
        check(f"tighten {kit}", ms[0] > ms[1] > ms[2] and ms[2] <= 150 and abs(ms[3] - ms[0]) <= 100 and min(at) > max(at) / 2,
              f"the crash rings {ms[0]} ms, wheel half up {ms[1]}, all up {ms[2]}, down again {ms[3]}; its attack {at}")
    # the faders' fourth bank: FILTER DRIVE REVERB DELAY; a fader takes over once it moves
    banks.unlink(missing_ok=True)
    s = start + "B 15\nb 15\nT 750\nB 15\nb 15\nT 800\nB 15\nb 15\nT 850\n"
    s += "".join(f"M 0xb0 {70 + i} 10\nT {870 + 40 * i}\nM 0xb0 {70 + i} {90 + i}\nT {890 + 40 * i}\n" for i in range(4))
    run("fx", "smk", s + "T 1100\nB 9\nb 9\nT 1900\n", kits, banks)
    d = song_of(banks)
    got = (d[12 + 128 + 5], d[7], d[12 + 8], d[12 + 3])
    check("fx faders", got == (90, 91, 92, 93), f"FADER BANK three times: FILTER, DRIVE, REVERB, DELAY {got}")


PARTS = MORE + 16 * 256


def parts_of(banks, slot=0):
    """a saved song's parts: [(pattern from 1, times)], and what it does at the end"""
    song, out = song_of(banks, slot), []
    for i in range(64):
        if not song[PARTS + 2 * i]:
            break
        out.append((song[PARTS + 2 * i], song[PARTS + 2 * i + 1]))
    return out, song[PARTS + 128]


def songs():
    """the SONG page: patterns in a row, by themselves, by the pedal, by the pads, and a performance recorded"""
    banks = OUT / "fomadrums-banks6.bin"
    page = "T 50\nE 1 200\nT 60\nE 1 200\nT 100\nB 11\nb 11\nT 150\nB 11\nb 11\nT 200\n"       # 250 BPM: a pattern is 0.96 s
    tap = lambda t, *ps: "".join(f"T {t + 100 * i}\nP {q - 1} 100\n" for i, q in enumerate(ps))
    press = lambda t, b: f"T {t}\nB {b}\nb {b}\n"
    pedal = lambda t: f"T {t}\nM 0xb0 64 127\nT {t + 60}\nM 0xb0 64 0\n"
    build = page + tap(300, 1, 1, 3, 2) + "T 700\nE 2 -9\nT 750\n"                          # P1 x2, P3, P2; back to the first part
    def bars(script, n, t0=1000):                                                      # which pattern plays in each bar
        marks = sorted((t0 + 960 * i + 480, f"SHOT b{i}\n") for i in range(n))
        lines, t, out = script.splitlines(), 0, []
        for ln in lines + ["T 99999"]:
            if ln.startswith("T "):
                while marks and marks[0][0] <= int(ln[2:]):
                    m = marks.pop(0)
                    out += [f"T {m[0]}", m[1].strip()]
                if ln == "T 99999":
                    break
            out.append(ln)
        pads, x = run("song", "smk", "\n".join(out) + "\n", None, banks)
        return [[i + 1 for i, c in enumerate(sum(pads[f"b{b}"], [])) if c == "A"] for b in range(n)], x
    play = press(1000, 12)
    banks.unlink(missing_ok=True)
    got, _ = bars(build + play, 6)
    check("song", got == [[1], [1], [3], [2], [1], [1]], f"pads tapped 1 1 3 2: the song plays them, round: {got}")
    got, x = bars(build + "T 800\nE 5 5\nT 850\n" + play, 6)
    check("song ends", got[:4] == [[1], [1], [3], [2]] and peak(x, 5.6, 6.6) < 300, f"END on STOP: silent after the last part ({peak(x, 5.6, 6.6)})")
    hold = build + "T 800\nE 4 -9\nT 850\n"
    got, _ = bars(hold + play + pedal(3300) + pedal(4300) , 6)
    check("pedal", got == [[1], [1], [1], [3], [2], [1]], f"the first part on HOLD: the pedal, in its third time and in the next part's, goes on when it ends: {got}")
    got, _ = bars(build + pedal(1000) + tap(1500, 5) + pedal(4300), 6)
    check("pads launch", got == [[1], [5], [5], [5], [3], [2]], f"started with the pedal; pad 5 plays round until the pedal goes on with the next part: {got}")
    # a performance: REC, played from the list, the pedal and a pad saying when; it becomes the song
    banks.unlink(missing_ok=True)
    s = press(900, 13) + play + tap(1500, 4) + pedal(4300) + press(7000, 12) + "T 7200\n"
    bars(build + s + press(7300, 1) + press(7500, 9) + "T 8600\n", 1)
    got = parts_of(banks)
    check("song recorded", got == ([(1, 1), (4, 3), (3, 3)], 0), f"as it was played, with how often: {got}")
    saved, _ = bars("T 300\nB 11\nb 11\nT 400\nB 11\nb 11\n" + play, 5)
    check("song saved", saved == [[1], [4], [4], [4], [3]], f"and it is there after a restart: {saved}")
    banks.unlink(missing_ok=True)
    run("undo", "smk", build + s + press(7300, 0) + press(7500, 9) + "T 8600\n", None, banks)
    check("song kept", parts_of(banks)[0] == [(1, 2), (3, 1), (2, 1)], f"OCT- after it: the song before is back {parts_of(banks)[0]}")
    # editing: a part more, one out
    banks.unlink(missing_ok=True)
    run("edit", "smk", build + press(800, 1) + "E 3 6\nT 850\nE 4 3\nT 900\nE 2 1\nT 950\n" + press(1000, 0) + press(1100, 9) + "T 2000\n", None, banks)
    check("song edited", parts_of(banks)[0] == [(1, 2), (7, 4), (2, 1)], f"OCT+ a part (PATTERN, TIMES set), OCT- one out: {parts_of(banks)[0]}")
    # two songs: SEL on SONG goes to the other. Song 1 (1 1 3 2, 250 BPM), song 2 (5 6, 200 BPM and a kit), one SAVE for both
    for board, sel in (("smkrgb", 14), ("fm1", 3)):
        banks.unlink(missing_ok=True)
        add = lambda t, *ps: (tap(t, *ps) if board != "fm1" else "".join(f"T {t + 100 * i}\nK {[0, 2, 4, 6, 7, 9][q - 1]} 100\nT {t + 100 * i + 40}\nk {[0, 2, 4, 6, 7, 9][q - 1]}\n" for i, q in enumerate(ps)))
        two = page + add(300, 1, 1, 3, 2) + press(700, sel) + add(800, 5, 6) + press(1000, 5 if board == "fm1" else 17) + "T 1050\nE 1 80\n"
        run("two", board, two + press(1100, 9) + "T 2200\nSHOT two\n", None, banks)
        a, b = song_of(banks), song_of(banks, 1)
        got = parts_of(banks)[0], parts_of(banks, 1)[0]
        check(f"two songs {board}", got == ([(1, 2), (3, 1), (2, 1)], [(5, 1), (6, 1)]) and a[1] == 250 and b[1] == 200 and a[12] != b[12],
              f"parts {got}, BPM {a[1]} {b[1]}, track 1's machine {a[12]} {b[12]}")
    # the one saved last opens; from it to the other while it plays: when the pattern ends, and that song goes on as itself
    banks.unlink(missing_ok=True)
    run("two", "smkrgb", page + tap(300, 1, 1, 3, 2) + press(700, 14) + "T 750\nE 1 200\n" + tap(800, 5, 6) + press(1100, 9) + "T 2200\n", None, banks)
    kept = banks.read_bytes()
    again = "T 300\nB 11\nb 11\nT 400\nB 11\nb 11\n" + play
    got, _ = bars(again + press(1300, 14) + press(4500, 14) + press(4600, 14) + press(4700, 14), 6)
    check("other song live", got == [[5], [1], [1], [3], [5], [6]], f"song 2 opens and plays; SEL in its first bar, and (three times: asked, not, asked) in the fourth: {got}")
    banks.write_bytes(kept)
    got, _ = bars(again + press(1300, 14) + press(1500, 14), 3)
    check("other song not after all", got == [[5], [6], [5]], f"SEL twice: song 2 goes on {got}")
    # stopped before the pattern ended: the other song is there at once. A take holds SEL off
    banks.write_bytes(kept)
    run("two", "smk", again + press(1300, 14) + press(1500, 12) + press(1700, 1) + press(1800, 9) + "T 3000\n", None, banks)
    check("other song on stop", parts_of(banks)[0] == [(1, 2), (1, 1), (3, 1), (2, 1)] and parts_of(banks, 1)[0] == [(5, 1), (6, 1)], f"OCT+ then adds to song 1: {parts_of(banks)[0]}, song 2 {parts_of(banks, 1)[0]}")
    # the dock's banks all but three taken: the song in use saves; DOCK IS FULL, and no half of the other is written
    banks.unlink(missing_ok=True)
    __import__("os").environ["FD_SLOTS"] = "3"
    run("two", "smkrgb", page + tap(300, 1) + press(700, 14) + tap(800, 5) + press(1100, 9) + "T 1800\nSHOT full\nT 2200\n", None, banks)
    del __import__("os").environ["FD_SLOTS"]
    n = struct.unpack_from("<5i", banks.read_bytes())
    check("no room", n[1] <= 0 and n[2] <= 0 and n[3] > 0 and n[4] > 0, f"three banks: song 2, in use, in two, nothing of song 1 {n}")
    # a page's own button again is its next tab, round: FX four times is MASTER (KNOB1 FILTER), SOUND three times MORE (MACHINE),
    # GLOBAL five times TEMPO again (BPM)
    for board, sound in (("fm1", 6), ("smk", 8)):
        banks.unlink(missing_ok=True)
        s = "".join(press(100 + 60 * i, b) for i, b in enumerate((2, 2, 2, 2))) + "T 400\nE 2 -20\n"
        s += "".join(press(500 + 60 * i, sound) for i in range(3)) + "T 700\nE 2 -1\n"
        s += "".join(press(800 + 60 * i, 7) for i in range(5)) + "T 1200\nE 2 5\n" + press(1300, 9)
        run("tabs", board, "T 50\nE 1 0\n" + s + "T 2200\n", None, banks)
        d = song_of(banks)
        got = d[12 + 128 + 5], d[12], d[1]
        check(f"tabs {board}", got[0] < 64 and got[1] == 0 and got[2] > 120, f"FILTER {got[0]}, track 1's machine {got[1]}, BPM {got[2]}")
    # an FM-1 has no < >: LFO is >, a whole kit on
    banks.unlink(missing_ok=True)
    run("kitfm1", "fm1", press(100, 5) + press(200, 5) + press(300, 9) + "T 1200\nSHOT x\n", None, banks)
    got = [song_of(banks)[12 + 16 * t] for t in range(8)]
    check("kits on the FM-1", got == [1] * 8, f"LFO twice: machines {got}")
    # the keys, on an FM-1 (F, G, A ... the 16 white ones are the patterns): 1 1 3 2 added, a black key starts it and goes on
    key = lambda t, k: f"T {t}\nK {k} 100\nT {t + 40}\nk {k}\n"
    banks.unlink(missing_ok=True)
    s = page + key(300, 0) + key(400, 0) + key(500, 4) + key(600, 2) + press(700, 9)
    run("keys", "fm1", s + "T 1700\nE 2 -9\nT 1750\nSHOT x\n" + key(1800, 1) + "T 2500\nSHOT y\n" + key(2600, 3) + "T 3200\nSHOT z\n", None, banks)
    check("keys add", parts_of(banks)[0] == [(1, 2), (3, 1), (2, 1)], f"the FM-1's white keys: {parts_of(banks)[0]}")
    banks.unlink(missing_ok=True)
    s = page + key(300, 0) + key(400, 0) + key(500, 4) + key(600, 2) + "T 700\nE 2 -9\nT 750\n" + press(800, 13) + key(1000, 1)
    run("keysrec", "fm1", s + key(1500, 3) + key(2500, 7) + press(4500, 12) + press(6000, 9) + "T 7000\n", None, banks)
    check("keys play", parts_of(banks)[0] == [(1, 1), (3, 1), (5, 2)], f"a black key starts, a black key goes on, a white key launches: {parts_of(banks)[0]}")
    # from another page the pedal is still the song's while it plays: the drums are there to play, and REC isn't touched
    banks.unlink(missing_ok=True)
    got, _ = bars(hold + play + press(1200, 6) + pedal(1500) + press(2900, 11) + press(3000, 11), 4)
    check("pedal anywhere", got[2:] == [[2], [1]], f"on SCOPE while the song plays: past the held part ({got[2:]})")


def kit_page():
    """what it starts on: the eight tracks as pads. A pad (an FM-1's key) plays and picks one, KNOB2 its machine, KNOB3 its
    drum with its steps, KNOB1 all the machines"""
    banks = OUT / "fomadrums-banks7.bin"
    save = lambda t, b=9: f"T {t}\nB {b}\nb {b}\nT {t + 900}\n"
    grid = lambda: [(steps_of(banks, p, t), layers_of(banks, p, t)) for p in range(16) for t in range(8)]
    banks.unlink(missing_ok=True)
    run("kitpage", "smk", save(100), None, banks)
    base, first = grid(), song_of(banks)
    for board, hit in (("smk", "P 10 100\n"), ("fm1", "K 4 100\nk 4\n")):
        banks.unlink(missing_ok=True)
        _, x = run("kitpage", board, "T 60\nSHOT start\nT 100\n" + hit + "T 200\nSHOT hit\nT 300\nE 4 1\nT 400\nE 3 1\nT 500\n" + save(600), None, banks)
        d, g = song_of(banks), grid()
        v, m = [d[13 + 16 * t] for t in range(8)], [d[12 + 16 * t] for t in range(8)]
        others = [k for k in range(128) if k % 8 != 2]
        moved = all(set(g[16 * 0 + 8 * p + 2][0]) == set(base[8 * p + 2][0]) and set(g[8 * p + 2][0].values()) <= {v[2]} for p in range(6))
        check(f"kit page {board}", peak(x, 0.1, 0.3) > 1000 and v[2] != first[13 + 32] and m[2] != first[12 + 32] and moved
              and all(g[k] == base[k] for k in others) and all(m[t] == first[12 + 16 * t] for t in range(8) if t != 2),
              f"track 3 played and picked; its drum {first[45]} -> {v[2]}, its steps with it, its machine {first[44]} -> {m[2]}; no other track")
    # through every drum and back: every step is what it was, also where a track has two
    two = "T 60\nB 11\nb 11\nT 100\nE 3 3\nT 150\nB 6\nb 6\nT 200\n"                      # step 1 of track 1 another drum
    banks.unlink(missing_ok=True)
    run("kitback", "fm1", two + save(300), None, banks)
    was, was_v = grid(), song_of(banks)[13]
    banks.unlink(missing_ok=True)
    run("kitback", "fm1", two + "".join(f"T {210 + 10 * i}\nE 4 {1 if i < 9 else -1}\n" for i in range(18)) + save(500), None, banks)
    check("drum there and back", grid() == was and song_of(banks)[13] == was_v and len(set(was[0][0].values())) == 2, f"a track with two drums, DRUM nine on and nine back: {was[0][0]}")
    banks.unlink(missing_ok=True)
    run("kitall", "fm1", "T 100\nE 2 1\nT 200\n" + save(300), None, banks)
    got = [song_of(banks)[12 + 16 * t] for t in range(8)]
    check("kit knob", len(set(got)) == 1 and grid() == base, f"KIT: machines {got}")


def colors():
    """the pads' colors, on a host that has them: the screen's"""
    if "HB_PAD_RGB" not in (SRC / "firmware/dock/hb_module.h").read_text():
        return
    kit = make_break()
    s = ("T 50\nB 6\nb 6\nT 100\nSHOT drums\nP 2 100\nT 160\nSHOT picked\nP 9 120\nT 190\nSHOT hit\nT 400\nB 11\nb 11\nT 500\nSHOT steps\nT 600\n"
         "E 0 2\nT 610\nE 5 40\nT 620\nB 6\nb 6\nT 700\nP 2 100\nT 900\nSHOT slices\n")
    p, _ = run("rgb", "smkrgb", s, [kit])
    hue = lambda c: "".join("RGB"[i] for i in range(3) if c[i] * 2 > max(c)) if any(c) else "-"
    d, k, h, st, sl = (p[n + " rgb"] for n in ("drums", "picked", "hit", "steps", "slices"))
    check("drum colors", hue(d[8]) == "R" and hue(d[13]) in ("B", "GB") and max(d[0]) > 3 * max(d[1]) and max(k[2]) > 3 * max(k[0]),
          f"the bottom row the tracks' colors, the track chosen bright on top ({' '.join(map(hue, d[8:]))})")
    check("hit flashes", max(h[9]) == 255 and max(d[9]) < 60, "a drum's pad is bright as it sounds")
    on = [i for i in range(16) if max(st[i]) > 50]
    check("step colors", on == [2, 6, 10, 14] and hue(st[2]) == "RG" and max(st[0]) == 10 and max(st[1]) == 0,
          f"track 3's steps lit in its yellow {on}, the beats faint")
    check("slice colors", max(sl[2]) == 130 and len({hue(c) for c in sl}) > 3 and all(max(c) >= 44 for c in sl),
          f"16 slices in the grid's colors, the last played brighter ({' '.join(map(hue, sl))})")


def pops():
    # track 1's kick on each modelled machine, EFM and a sampled kit, struck again while it rings
    for m, name in enumerate(("808", "909", "SDS", "CR78", "EFM", "KIT")):
        s = f"T 100\nB 11\nb 11\nT 150\nE 5 -9\nT 200\nE 5 {m}\nT 250\nB 6\nb 6\nT 300\nP 8 127\n"
        first = run(f"pop1-{name}", "smk", s + "T 800\n", KIT)[1]
        worst = 0
        for ms in (61, 75, 93):
            x = run(f"pop2-{name}", "smk", s + f"T {300 + ms}\nP 8 127\nT 800\n", KIT)[1]
            worst = max(worst, jump(x, 0.3 + ms / 1000 - 0.005, 0.8))
        one = jump(first, 0.29, 0.8)
        check(f"no pop, {name}", worst < one + 1200, f"the biggest jump: {one} struck once, {worst} struck again")


def linked():
    """MIDI clock: led by INT + CLOCK ON; AUTO, the default, follows one coming in, its tempo changes too, and sends none"""
    log = OUT / "fomadrums-midi.txt"
    env = __import__("os").environ

    def go(name, script):
        env["FD_MIDI"] = str(log)
        log.unlink(missing_ok=True)
        _, x = run(name, "smk", script)
        del env["FD_MIDI"]
        out = [(int(p[0]), int(p[1], 16)) for p in (ln.split() for ln in (log.read_text() if log.exists() else "").splitlines())]
        return [m for m in out if m[1] >= 0xF8], x

    def hits(x, t0, t1):                           # the kick's onsets, ms: loud again after it has decayed (the rest are muted)
        out, armed, w = [], False, 441
        for i in range(int(t0 * 44.1), int(t1 * 44.1) - w, w):
            p = max(abs(v) for v in x[i:i + w])
            if armed and p > 12000:
                out.append(i / 44.1)
            armed = p < 7000 and max(abs(v) for v in x[max(0, i - 3 * w):i + w]) < 7000 or armed and p <= 12000
        return out

    play = lambda t: f"T {t}\nB 12\nT {t + 40}\nb 12\n"
    clock = lambda t0, t1, bpm: [(t0 + i * 2500 / bpm, "M 0xF8 0 0\n") for i in range(int((t1 - t0) * bpm / 2500))]
    script = lambda ev: "".join(f"T {int(t)}\n{m}" for t, m in sorted(ev, key=lambda e: e[0]))
    # GLOBAL's MIDI tab, SYNC to INT; SETUP's CLOCK on
    lead_set = "T 50\nB 7\nb 7\nT 100\nB 7\nb 7\nT 150\nE 2 1\nT 200\nB 7\nb 7\nT 250\nE 2 2\nT 300\n"
    lead, x = go("lead", lead_set + play(500) + play(4500) + "T 5000\n")
    ticks = [t for t, m in lead if m == 0xF8 and 500 <= t < 4550]
    gaps = [b - a for a, b in zip(ticks, ticks[1:])]
    check("clock out", [m for t, m in lead if m != 0xF8] == [0xFA, 0xFC] and 190 <= len(ticks) <= 196 and max(gaps) <= 30,
          f"INT, CLOCK ON, PLAY for 4 s at 120: start, {len(ticks)} ticks {min(gaps)}..{max(gaps)} ms apart (passes 10 ms apart here), stop")
    out, y = go("follow", script([(t, f"M {m} 0 0\n") for t, m in lead]) + "T 5000\n")
    check("clock in", not out and peak(y, .6, 4.4) > .8 * peak(x, .6, 4.4) > 1600 and peak(y, 4.8, 5.0) < 3000, f"another one plays with it, stops with it, sends {len(out)}")
    # the cable out while it follows: it stops by itself
    out, z = go("unplugged", script(clock(200, 3000, 120) + [(1000, "M 0xFA 0 0\n")]) + "T 6000\n")
    check("clock gone", not out and peak(z, 1.1, 2.9) > 2000 and peak(z, 5, 6) < 200, "it stops")
    # alone it plays at its own 120; a clock at 90 that starts takes over, then goes up to 150: the steps with it
    solo = [(500, "B 12\n"), (540, "b 12\n")]
    ev = solo + [(3000, "M 0xFA 0 0\n")] + clock(3001, 8334, 90) + clock(8334, 12334, 150) + [(12334, "M 0xFC 0 0\n")]
    out, z = go("takeover", "T 50\n" + "".join(f"M {0xB0 + t} 9 127\n" for t in range(1, 8)) + script(ev) + "T 13500\n")
    got = [hits(z, a, b) for a, b in ((600, 2950), (3000, 8300), (8400, 12300))]
    per = [sum(b - a for a, b in zip(h, h[1:])) / max(1, len(h) - 1) for h in got]
    check("tempo followed", not out and all(abs(p - 60000 / bpm) < 12 for p, bpm in zip(per, (120, 90, 150))) and peak(z, 13.2, 13.5) < 3000,
          f"the kick every {per[0]:.0f} ms at its own 120, {per[1]:.0f} at the clock's 90, {per[2]:.0f} at its 150; stops with it")


def main():
    build()
    make_kit()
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

    pads, x = run("kit", "smk", "T 100\nB 11\nb 11\nT 200\nE 5 5\nT 300\nSHOT kit\nB 6\nb 6\nT 310\nP 8 127\nT 900\nP 8 50\nT 1500\n",
                  KIT)
    loud, soft = peak(x, 0.3, 0.9), peak(x, 0.9, 1.5)
    check("sampled kit", loud > 8000 and loud > 2 * soft > 0,
          f"MACHINE to the pack's kit: its KICK, with velocity ({loud} / {soft})")
    banks = OUT / "fomadrums-banks.bin"
    banks.unlink(missing_ok=True)
    run("save", "smk", "T 100\nB 11\nb 11\nT 200\nE 5 5\nT 300\nB 9\nb 9\nT 400\n", KIT, banks)
    hit = "T 100\nB 6\nb 6\nT 200\nP 8 127\nT 700\n"
    _, x = run("nokit", "smk", hit, None, banks)
    _, y = run("nokit909", "smk", hit + "", None, None)
    check("kit removed", x == y, "a song saved with track 1 on it, loaded without the pack: track 1 plays the 909 BD")
    _, x = run("top", "fm1", "T 100\nB 11\nb 11\nT 200\nE 5 20\nT 300\nB 6\nb 6\nT 350\nP 8 127\nT 800\n")
    _, y = run("efm", "fm1", "T 100\nB 11\nb 11\nT 200\nE 5 4\nT 300\nB 6\nb 6\nT 350\nP 8 127\nT 800\n")
    check("kit hidden", x == y, "without the pack MACHINE stops at EFM (the kit isn't there)")
    levels()
    duplicates()
    whole_kits()
    breaks()
    layers()
    controls()
    linked()
    songs()
    kit_page()
    colors()
    pops()
    print(f"{len(failures)} failed" if failures else "all ok")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
