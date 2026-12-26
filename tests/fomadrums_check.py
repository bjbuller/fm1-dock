#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FOMADRUMS (modules/fomadrums) on this computer, through tests/fomadrums_host.c (a fake host): it starts, its
presets play, its pages draw, the SMK-37's pads toggle steps on PATTERN and play tracks elsewhere (their lights
too), its acoustic kit (the data pack FOMAKIT, modules/fomadrums/fomakit.bin) loads and plays with velocity, a break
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


def song_of(banks):
    """a saved song (groove.h's song_t: banks 1 and 2)"""
    d = banks.read_bytes()
    n = struct.unpack_from("<3i", d)
    size = (len(d) - 256 * 4) // 256
    return b"".join(d[256 * 4 + size * b:256 * 4 + size * b + n[b]] for b in (1, 2))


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
    """a drum kit of eight sounds on the tracks' voices, 0.15 s sines of 300 Hz and up by 300: FOMAKIT2's bank"""
    lines = ["kit EIGHT"]
    for i, name in enumerate("KICK@BD SNARE@SD HAT@CH RIDE@OH SNARE2@CP KICK2@LT GHOST@RS CRASH@CY".split()):
        w = OUT / f"fomadrums-kit{i}.wav"
        with wave.open(str(w), "wb") as f:
            f.setparams((1, 2, 22050, 0, "NONE", ""))
            f.writeframes(b"".join(struct.pack("<h", int(20000 * sin(2 * pi * 300 * (i + 1) * n / 22050))) for n in range(3300)))
        lines.append(f"{name} 0.15 {w.name}")
    (OUT / "fomadrums-kit.txt").write_text("\n".join(lines) + "\n")
    subprocess.run([sys.executable, str(SRC / "modules/fomadrums/fomakit.py"), str(OUT / "fomadrums-kit.txt"),
                    str(OUT / "fomadrums-kit.bin")], check=True, stdout=subprocess.DEVNULL)
    return f"FOMAKIT2={OUT / 'fomadrums-kit.bin'}"


def whole_kits():
    """< >: a kit on all eight tracks at once"""
    kits, banks = [make_kit(), make_break()], OUT / "fomadrums-banks4.bin"
    banks.unlink(missing_ok=True)
    s = "T 100\nB 16\nb 16\nT 150\n" + "".join(f"P {8 + i} 100\nT {400 + 250 * i}\n" for i in range(8)) + "T 2300\nP 8 100\nP 15 100\nT 2500\n"
    _, x = run("kits", "smk", s + "B 9\nb 9\nT 3300\n", kits, banks)
    got = [round(pitch(x, 0.16 + 0.25 * i, 0.23 + 0.25 * i) / 300) for i in range(8)]
    check("a whole kit", got == [1, 2, 3, 4, 5, 6, 7, 8], f"< once: the eight pads play the kit's eight sounds, a lane each {got}")
    a = x[int(2.31 * 44100):int(2.37 * 44100)]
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
    acoust = [str(KIT)] if KIT.exists() else []
    _, x = run("away", "smk", "T 300\nE 0 4\nT 400\nP 3 100\nT 700\nB 9\nb 9\nT 1500\n", acoust, banks)
    check("break away", peak(x, 0.4, 0.7) == 0, "its pack deleted: its slices are silent, no other drum plays them")
    _, x = run("again", "smk", "T 300\nE 0 4\nT 400\nP 3 100\nT 700\n", [*acoust, kit], banks)
    check("break back", abs(pitch(x, 0.42, 0.55) - 500) < 15 and steps_of(banks, 9, 4) == dict(hits),
          "saved without it and the pack added again: the track has its break and its steps")


def colors():
    """the pads' colors, on a host that has them: the screen's"""
    kit = make_break()
    s = ("T 100\nSHOT drums\nP 2 100\nT 160\nSHOT picked\nP 9 120\nT 190\nSHOT hit\nT 400\nB 11\nb 11\nT 500\nSHOT steps\nT 600\n"
         "E 0 2\nT 610\nE 5 40\nT 620\nB 6\nb 6\nT 700\nP 2 100\nT 900\nSHOT slices\n")
    p, _ = run("rgb", "smkrgb", s, [kit])
    hue = lambda c: "".join("RGB"[i] for i in range(3) if c[i] * 2 > max(c)) if any(c) else "-"
    d, k, h, st, sl = (p[n + " rgb"] for n in ("drums", "picked", "hit", "steps", "slices"))
    check("drum colors", hue(d[8]) == "R" and hue(d[13]) in ("B", "GB") and max(d[0]) > 3 * max(d[1]) and max(k[2]) > 3 * max(k[0]),
          f"the bottom row the tracks' colors, the track chosen bright on top ({' '.join(map(hue, d[8:]))})")
    check("hit flashes", max(h[9]) == 255 and max(d[9]) < 60, "a drum's pad is bright as it sounds")
    on = [i for i in range(16) if max(st[i]) > 50]
    check("step colors", on == [2, 6, 10, 14] and hue(st[2]) == "G" and max(st[0]) == 10 and max(st[1]) == 0,
          f"track 3's steps lit in the hi-hat's green {on}, the beats faint")
    check("slice colors", max(sl[2]) == 130 and len({hue(c) for c in sl}) > 3 and all(max(c) >= 44 for c in sl),
          f"16 slices in the grid's colors, the last played brighter ({' '.join(map(hue, sl))})")


def pops():
    # track 1's kick on each modelled machine, EFM and the acoustic kit, struck again while it rings
    for m, name in enumerate(("808", "909", "SDS", "CR78", "EFM", "ACOUST")):
        if m == 5 and not KIT.exists():
            continue
        s = f"T 100\nB 11\nb 11\nT 150\nE 5 -9\nT 200\nE 5 {m}\nT 250\nB 6\nb 6\nT 300\nP 8 127\n"
        first = run(f"pop1-{name}", "smk", s + "T 800\n", KIT if KIT.exists() else None)[1]
        worst = 0
        for ms in (61, 75, 93):
            x = run(f"pop2-{name}", "smk", s + f"T {300 + ms}\nP 8 127\nT 800\n", KIT if KIT.exists() else None)[1]
            worst = max(worst, jump(x, 0.3 + ms / 1000 - 0.005, 0.8))
        one = jump(first, 0.29, 0.8)
        check(f"no pop, {name}", worst < one + 1200, f"the biggest jump: {one} struck once, {worst} struck again")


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
    whole_kits()
    breaks()
    layers()
    colors()
    pops()
    print(f"{len(failures)} failed" if failures else "all ok")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
