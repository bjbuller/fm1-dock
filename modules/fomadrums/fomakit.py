#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make a FOMADRUMS sample kit: .wav files -> the bank a data pack holds (drums.c, "A pack holds a bank").

  fomakit.py KIT.txt OUT.bin                 the bank
  tools/hbmod.py --pack FOMAKIT2 OUT.bin     -> build/modules/fomakit2.dock, a data pack the module finds by name

A kit is a pack of its own, added to the dock and deleted from it like a synth. There are eight slots, the packs' names:
FOMAKIT (the acoustic kit), FOMAKIT2 .. FOMAKIT8. Two kits need two names; a saved song remembers the slot.

KIT.txt: `kit NAME` (up to 8 of A-Z 0-9; the MACHINE knob shows it), then one sample a line, in the order the VOICE
knob steps through them (up to 27):

  NAME[@VOICE]  SECONDS  FILE[+FILE...]  [RATE]  [GAIN dB]

  NAME     up to 6 of A-Z 0-9, as the screen shows it
  @VOICE   the drum voice it plays (BD SD SD2 RS CP LT MT HT CH OH CY RD ...: VOICES). When every sample of a kit has
           one it is a drum kit: a track switched to it from 808 or 909 keeps its steps (BD plays the KICK), and a
           voice it lacks is played by its neighbour (MT by LT ...). Else it is one sample a voice, in this order
  SECONDS  how long it may ring: the rest is cut, the last third faded out
  FILE     a .wav (PCM 16/24/32-bit or float, any rate, mono or stereo: mixed to mono), relative to KIT.txt;
           FILE+FILE mixes them (a snare's top and bottom mics)
  RATE     the rate it is kept at, Hz (default 22050): 16000 for kicks and toms keeps flash, 32000 keeps a cymbal's air
  GAIN     after every sample is brought to the same peak (-3 dB), this much more or less: a soft hit stays soft

or, for a break, one line that cuts it into equal slices, one a key and a pad (each cuts the one before it):

  slice COUNT FILE [RATE] [GAIN dB]          2 bars in 16: a slice an eighth note. The file must start on the beat and
                                             end where it loops. The slices keep their levels to each other, and
                                             aren't faded but for a moment at their ends

Each becomes IMA ADPCM, 4 bits a sample (rate / 2 bytes a second), as FOMAJAM's helpers (web/fm1bank.js) make them.
Needs numpy. A line's `#` and what follows it is a comment.
"""
import struct
import sys
import wave
from pathlib import Path

import numpy as np

MAX_SAMPLES = 27
VOICES = ["BD", "BD2", "SD", "SD2", "RS", "CP", "LT", "MT", "HT", "CH", "OH", "CY", "RD", "CB", "CB2", "TB", "LC", "MC",
          "HC", "TI", "MA", "CL"]                  # drums.h's V_BD ..
PEAK = 0.7 * 32767
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
        5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
        27086, 29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def read_wav(path):
    """samples (float, mono, -1..1) and rate; PCM through wave, float (format 3) by hand"""
    b = Path(path).read_bytes()
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        raise SystemExit(f"fomakit: {path}: not a .wav")
    o, fmt = 12, None
    while o + 8 <= len(b):
        cid, n = b[o:o + 4], struct.unpack_from("<I", b, o + 4)[0]
        if cid == b"fmt ":
            tag, ch, rate = struct.unpack_from("<HHI", b, o + 8)
            bits = struct.unpack_from("<H", b, o + 22)[0]
            if tag == 0xFFFE:
                tag = struct.unpack_from("<H", b, o + 32)[0]
            fmt = (tag, ch, rate, bits)
        elif cid == b"data" and fmt:
            tag, ch, rate, bits = fmt
            d = b[o + 8:o + 8 + n]
            if tag == 3 and bits == 32:
                x = np.frombuffer(d[:len(d) // 4 * 4], "<f4").astype(np.float64)
            elif tag == 1 and bits == 16:
                x = np.frombuffer(d[:len(d) // 2 * 2], "<i2") / 32768.0
            elif tag == 1 and bits == 24:
                a = np.frombuffer(d[:len(d) // 3 * 3], np.uint8).reshape(-1, 3).astype(np.int32)
                x = ((a[:, 0] | a[:, 1] << 8 | a[:, 2] << 16) << 8 >> 8) / 8388608.0
            elif tag == 1 and bits == 32:
                x = np.frombuffer(d[:len(d) // 4 * 4], "<i4") / 2147483648.0
            else:
                raise SystemExit(f"fomakit: {path}: a .wav it can't read (format {tag}, {bits} bits)")
            x = x[:len(x) // ch * ch].reshape(-1, ch).mean(axis=1)
            return x, rate
        o += 8 + n + (n & 1)
    raise SystemExit(f"fomakit: {path}: no sound in it")


def resample(x, rate, to):
    """windowed sinc, its cutoff just under the lower Nyquist (no aliasing going down)"""
    if rate == to:
        return x
    ratio = to / rate
    cut = min(1.0, ratio) * 0.95
    half = 24
    n = int(len(x) * ratio)
    t = np.arange(n) / ratio                       # where each output sample falls in x
    out = np.zeros(n)
    base = np.floor(t).astype(np.int64)
    for k in range(-half, half + 1):
        i = base + k
        ok = (i >= 0) & (i < len(x))
        dt = t - i
        w = cut * np.sinc(cut * dt) * (0.5 + 0.5 * np.cos(np.pi * np.clip(dt / (half + 1), -1, 1)))
        out[ok] += x[i[ok]] * w[ok]
    return out


def prepare(x, seconds, gain_db):
    """from its first sound, cut to seconds (the last third faded), its peak at PEAK + gain"""
    start = int(np.argmax(np.abs(x) > np.max(np.abs(x)) * 0.02)) if len(x) else 0
    start = max(0, start - 16)                     # a few samples before the attack
    x = x[start:]
    return x, seconds, gain_db


def finish(x, rate, seconds, gain_db):
    n = min(len(x), int(seconds * rate))
    x = x[:n].copy()
    f = n // 3
    if f:
        x[n - f:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, f))
    peak = np.max(np.abs(x)) or 1.0
    y = np.round(x / peak * PEAK * 10 ** (gain_db / 20)).astype(np.int64)
    return np.clip(y, -32767, 32767)


def cut(x, rate, count, gain_db):
    """a break in count equal slices, brought to PEAK + gain together; 0.4 ms in and 3 ms out against clicks"""
    y = x / (np.max(np.abs(x)) or 1.0) * PEAK * 10 ** (gain_db / 20)
    edges = np.round(np.linspace(0, len(y), count + 1)).astype(int)
    out = []
    for a, b in zip(edges, edges[1:]):
        s, up, down = y[a:b].copy(), int(rate * 0.0004), int(rate * 0.003)
        s[:up] *= np.linspace(0, 1, up, endpoint=False)
        s[-down:] *= np.linspace(1, 0, down)
        out.append(np.clip(np.round(s), -32767, 32767).astype(np.int64))
    return out


def adpcm(x, idx):
    pred, err, codes = 0, 0, []
    for v in x:
        step, d, code = STEP[idx], int(v) - pred, 0
        if d < 0:
            code, d = 8, -d
        diff = step >> 3
        if d >= step:
            code |= 4; d -= step; diff += step
        if d >= step >> 1:
            code |= 2; d -= step >> 1; diff += step >> 1
        if d >= step >> 2:
            code |= 1; diff += step >> 2
        pred = max(-32768, min(32767, pred - diff if code & 8 else pred + diff))
        idx = max(0, min(88, idx + INDEX[code & 7]))
        codes.append(code)
        err += (int(v) - pred) ** 2
    return codes, err


def encode(x):
    idx0 = min(range(0, 89, 2), key=lambda i: adpcm(x[:256], i)[1])
    codes, _ = adpcm(x, idx0)
    if len(codes) & 1:
        codes.append(0)
    return bytes(codes[i] | codes[i + 1] << 4 for i in range(0, len(codes), 2)), idx0, len(codes)


def clean(s, n):
    s = "".join(c for c in s.upper() if c.isalnum() and c.isascii())
    if not s:
        raise SystemExit(f"fomakit: a name needs A-Z 0-9: {s!r}")
    return s[:n]


def parse(path):
    kits, here = [], Path(path).parent
    for ln, line in enumerate(Path(path).read_text().splitlines(), 1):
        w = line.split("#", 1)[0].split()
        if not w:
            continue
        if w[0].lower() == "kit":
            kits.append({"name": clean(w[1], 8), "samples": []})
            continue
        if not kits or len(w) < 3:
            raise SystemExit(f"fomakit: {path}:{ln}: `kit NAME` first, then NAME SECONDS FILE [RATE] [GAIN]")
        if w[0].lower() == "slice":
            count = int(w[1])
            if not 1 <= count <= MAX_SAMPLES:
                raise SystemExit(f"fomakit: {path}:{ln}: 1..{MAX_SAMPLES} slices")
        rate = int(w[3]) if len(w) > 3 else 22050
        gain = float(w[4]) if len(w) > 4 else 0.0
        if not 4000 <= rate <= 48000:
            raise SystemExit(f"fomakit: {path}:{ln}: rate {rate}? 4000..48000")
        if w[0].lower() == "slice":
            kits[-1]["samples"] += [{"name": f"S{i + 1}", "voice": None, "slice": (i, count), "files": [here / w[2]],
                                     "rate": rate, "gain": gain} for i in range(count)]
            continue
        name, _, voice = w[0].partition("@")
        if voice and voice.upper() not in VOICES:
            raise SystemExit(f"fomakit: {path}:{ln}: voice {voice}? {' '.join(VOICES)}")
        kits[-1]["samples"].append({"name": clean(name, 6), "voice": VOICES.index(voice.upper()) if voice else None,
                                    "seconds": float(w[1]),
                                    "files": [here / f for f in w[2].split("+")], "rate": rate, "gain": gain})
    if len(kits) != 1 or not 1 <= len(kits[0]["samples"]) <= MAX_SAMPLES:
        raise SystemExit(f"fomakit: one kit a file (each is its own pack), of 1..{MAX_SAMPLES} samples")
    for k in kits:
        v = [s["voice"] for s in k["samples"]]
        k["drum"] = None not in v
        if k["drum"] and len(set(v)) != len(v):
            raise SystemExit(f"fomakit: {k['name']}: two samples on one voice")
    return kits


def build(kits):
    entries = []
    for k in kits:
        for s in k["samples"]:
            mix = None
            if "slice" in s:
                i, count = s["slice"]
                if not i:
                    x, r = read_wav(s["files"][0])
                    slices = cut(resample(x, r, s["rate"]), s["rate"], count, s["gain"])
                pcm = slices[i]
            for f in s["files"] if "slice" not in s else []:
                x, r = read_wav(f)
                x = resample(x, r, s["rate"])
                mix = x if mix is None else mix[:len(x)] + x[:len(mix)]
            if "slice" not in s:
                x, sec, g = prepare(mix, s["seconds"], s["gain"])
                pcm = finish(x, s["rate"], sec, g)
            data, idx0, n = encode(pcm)
            entries.append({"name": s["name"], "rate": s["rate"], "data": data, "idx0": idx0, "len": n,
                            "voice": s["voice"] if k["drum"] else 0})
            print(f"  {k['name']:8} {s['name']:6} {n / s['rate']:5.2f} s at {s['rate']} Hz: {len(data):6} bytes")
    at = 8 + 12 * len(kits) + 20 * len(entries)
    b = bytearray(at + sum(len(e["data"]) for e in entries))
    b[0:6] = bytes([70, 74, 66, 49, len(kits), len(entries)])     # "FJB1"
    first = 0
    for i, k in enumerate(kits):
        o = 8 + 12 * i
        b[o:o + len(k["name"])] = k["name"].encode()
        b[o + 8], b[o + 9], b[o + 10] = first, len(k["samples"]), int(k["drum"])
        first += len(k["samples"])
    for i, e in enumerate(entries):
        o = 8 + 12 * len(kits) + 20 * i
        b[o:o + len(e["name"])] = e["name"].encode()
        struct.pack_into("<IIHBB", b, o + 8, at, e["len"], e["rate"], e["idx0"], e["voice"])
        b[at:at + len(e["data"])] = e["data"]
        at += len(e["data"])
    return bytes(b)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    b = build(parse(sys.argv[1]))
    Path(sys.argv[2]).write_bytes(b)
    print(f"fomakit: {sys.argv[2]}: {len(b)} bytes ({len(b) / 1024:.1f} KiB)")


if __name__ == "__main__":
    main()
