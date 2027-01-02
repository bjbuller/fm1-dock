// SPDX-License-Identifier: GPL-3.0-only
// modules/thumpkin/kitmaker/kit.js on node: its kits against thumpkit.py and hbmod.py --pack, byte for byte; the names of a
// .zip kit's samples; and reading the .zip.      node tests/thumpkin_kitmaker.mjs        (python3 with numpy)
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { bank, bounds, clean, decode, dock, drumOf, encode, guess, resample, unzip } from "../modules/thumpkin/kitmaker/kit.js";

let failed = 0;
const ok = (c, what) => { console.log(`${c ? "ok  " : "FAIL"} ${what}`); if (!c) failed++; };
const eq = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);
const root = new URL("..", import.meta.url).pathname, dir = mkdtempSync(join(tmpdir(), "kitmaker-"));

const RATE = 22050, wave = (n, f) => Int32Array.from({ length: n }, (_, i) => Math.round(20000 * Math.exp(-i / (n / 5)) * Math.sin(i * f * (1 + 40 / (i + 60)))));
const sounds = [["KICK", "BD", wave(5001, 0.02)], ["SNARE", "SD", wave(4000, 0.4)], ["SHAKER", "CH", wave(901, 1.9)], ["CRASH", "CY", wave(9000, 1.3)]];
writeFileSync(join(dir, "in.json"), JSON.stringify(sounds.map(([name, voice, x]) => ({ name, voice, x: [...x] }))));
execFileSync("python3", ["-c", `
import json, sys
sys.path[:0] = [sys.argv[1] + "/modules/thumpkin", sys.argv[1] + "/tools"]
import numpy as np, thumpkit, hbmod
d = sys.argv[2]
s = json.load(open(d + "/in.json"))
thumpkit.read_wav = lambda f: (np.array(s[int(f)]["x"]), ${RATE})
thumpkit.finish = lambda x, *a: x
thumpkit.prepare = lambda x, a, b: (x, a, b)
b = thumpkit.build([{"name": "TESTKIT", "drum": True, "samples": [{"name": e["name"], "voice": thumpkit.VOICES.index(e["voice"]),
    "seconds": 9, "files": [i], "rate": ${RATE}, "gain": 0} for i, e in enumerate(s)]}])
open(d + "/kit.bin", "wb").write(b)
hbmod.make_pack("THUMPKIT3", b, 4, d + "/kit.dock")
x = np.sin(np.arange(4410) * 0.05) * 0.5
thumpkit.resample(x, 44100, ${RATE}).astype("<f8").tofile(d + "/half.f64")
`, root, dir]);
const samples = sounds.map(([name, voice, x]) => ({ name, voice, rate: RATE, enc: encode(x) })), b = bank("TestKit", samples);
ok(eq(b, readFileSync(join(dir, "kit.bin"))), "the bank is thumpkit.py's");
ok(eq(dock("THUMPKIT3", b, 4), readFileSync(join(dir, "kit.dock"))), "the .dock is hbmod.py --pack's");
const x = sounds[0][2], y = decode(samples[0].enc);
ok(Math.sqrt(x.reduce((s, v, i) => s + (v - y[i] * 32768) ** 2, 0) / x.reduce((s, v) => s + v * v, 0)) < 0.1, "a decoded kick is the kick");
const half = resample(Float64Array.from({ length: 4410 }, (_, i) => Math.sin(i * 0.05) * 0.5), 44100, RATE);
ok(half.length === 2205 && half.slice(100, 2000).every((v, i) => Math.abs(v - 0.5 * Math.sin((i + 100) * 0.1)) < 0.002), "44.1 kHz to 22.05 keeps a tone");

for (const [file, voice, name = ""] of [["bd.wav", "BD"], ["SD.WAV", "SD"], ["ch.wav", "CH"], ["oh.wav", "OH"], ["cp.wav", "CP"], ["lt.wav", "LT"],
  ["rs.wav", "RS"], ["cy.wav", "CY"], ["My Kit/ch-shaker.wav", "CH", "SHAKER"], ["kick.wav", "BD"], ["kick-808.wav", "BD"], ["Open Hat 2.wav", "OH"],
  ["hat_open.wav", "OH"], ["Closed Hi-Hat.wav", "CH"], ["HiHat Closed 01.wav", "CH"], ["OpenHat.wav", "OH"], ["hihat.wav", "CH"], ["01 Snare Tight.wav", "SD"], ["MyPack_Kick_01.wav", "BD"],
  ["snare2.wav", "SD"], ["Bass Drum.wav", "BD"], ["sd-rim-hard.wav", "SD", "RIMHAR"], ["rimshot.wav", "RS"], ["low tom.wav", "LT"], ["crash.wav", "CY"], ["vocal.wav", null], ["chop.wav", null]]) {
  const d = drumOf(file);
  ok(voice ? d && d.voice === voice && d.name === name : !d, `${file}: ${d ? `${d.voice} ${d.name}` : "no drum"}`);
}
ok(clean("Dusty Breaks!", 8) === "DUSTYBRE", "a kit's name is cut to 8");

writeFileSync(join(dir, "bd.wav"), new Uint8Array(3000).fill(7));
writeFileSync(join(dir, "sd.wav"), Uint8Array.from({ length: 500 }, (_, i) => (i * 97) & 255));
execFileSync("python3", ["-c", `
import sys, zipfile
d = sys.argv[1]
with zipfile.ZipFile(d + "/k.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Kit/", "")
    z.write(d + "/bd.wav", "Kit/bd.wav")
    z.write(d + "/sd.wav", "Kit/sd.wav", zipfile.ZIP_STORED)
    z.writestr("__MACOSX/Kit/._bd.wav", "x")
    z.writestr("Kit/.DS_Store", "x")
`, dir]);
const z = await unzip(new Uint8Array(readFileSync(join(dir, "k.zip"))));
ok(z.map((f) => f.name).join() === "Kit/bd.wav,Kit/sd.wav" && z.every((f) => eq(f.data, readFileSync(join(dir, f.name.slice(4))))), "a .zip's files, without macOS's extras");
ok(await unzip(new Uint8Array(100)).then(() => false, (e) => /not a .zip/.test(e.message)), "what is no .zip is refused");

const one = new Float32Array(1000);
one.fill(0.5, 300, 600);
ok(eq(bounds(one), [284, 600]), "a one-shot without its silence");
const low = Float32Array.from({ length: 9000 }, (_, i) => Math.sin(i * 0.008) * Math.exp(-i / 4000)), high = low.map((v, i) => Math.sin(i * 1.9) * 0.4 * Math.exp(-i / 900));
ok(guess([high, low], 44100, ["BD", "CH"]).map((g) => `${g.voice}${g.i}`).join() === "BD1,CH0", "a low sound is guessed the kick, a bright one the hat");
rmSync(dir, { recursive: true });
console.log(failed ? `${failed} FAILED` : "all ok");
process.exit(failed ? 1 : 0);
