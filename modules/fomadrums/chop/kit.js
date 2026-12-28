// SPDX-License-Identifier: GPL-3.0-only
// FOMADRUMS kits in the browser: slices of a sound -> the bank a data pack holds -> its .dock, byte for byte what
// fomakit.py and tools/hbmod.py --pack make of the same samples (tests/fomadrums_chop.mjs). No DOM in here.
import { crc32 } from "../../../docs/dock.js";

export const VOICES = ["BD", "BD2", "SD", "SD2", "RS", "CP", "LT", "MT", "HT", "CH", "OH", "CY", "RD", "CB", "CB2", "TB",
  "LC", "MC", "HC", "TI", "MA", "CL"];                // drums.h's V_BD ..
export const PEAK = 0.7 * 32767;
export const PACK_MAX = 272 * 1024;                  // a .dock is received into the module RAM
const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
  107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
  1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
  7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767];
const INDEX = [-1, -1, -1, -1, 2, 4, 6, 8];
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);

// windowed sinc, its cutoff just under the lower Nyquist
export function resample(x, rate, to) {
  if (rate === to) return Float32Array.from(x);
  const ratio = to / rate, cut = Math.min(1, ratio) * 0.95, half = Math.ceil(24 / Math.min(1, ratio)), n = Math.floor(x.length * ratio);
  const out = new Float32Array(n);
  for (let i = 0; i < n; i++) {
    const t = i / ratio, b = Math.floor(t);
    let s = 0;
    for (let k = Math.max(0, b - half); k <= Math.min(x.length - 1, b + half); k++) {
      const d = t - k, a = Math.PI * cut * d;
      s += x[k] * cut * (a ? Math.sin(a) / a : 1) * (0.5 + 0.5 * Math.cos((Math.PI * d) / (half + 1)));
    }
    out[i] = s;
  }
  return out;
}

// a pad's sound, -1..1: the slice, backwards, shortened, at its rate; 0.4 ms in, and out 3 ms or `fade` of its length
export function render(slice, rate, { to = 22050, reverse = false, length = 1, fade = 0 } = {}) {
  let x = resample(slice, rate, to);
  if (reverse) x.reverse();
  x = x.slice(0, Math.max(2, Math.round(x.length * length)));
  const up = Math.min(x.length, Math.floor(to * 0.0004)), down = Math.min(x.length, Math.max(Math.floor(to * 0.003), Math.floor(x.length * fade)));
  for (let i = 0; i < up; i++) x[i] *= i / up;
  for (let i = 0; i < down; i++) x[x.length - 1 - i] *= 0.5 - 0.5 * Math.cos((Math.PI * i) / down);
  return x;
}
export const peakOf = (x) => x.reduce((m, v) => Math.max(m, Math.abs(v)), 0);

// to 16 bits: gain is what 1.0 becomes
export const pcm16 = (x, gain) => Int32Array.from(x, (v) => clamp(Math.round(v * gain), -32767, 32767));

function adpcm(x, idx, n, codes) {
  let pred = 0, err = 0;
  for (let i = 0; i < n; i++) {
    const v = x[i];
    let step = STEP[idx], d = v - pred, code = 0, diff = step >> 3;
    if (d < 0) { code = 8; d = -d; }
    if (d >= step) { code |= 4; d -= step; diff += step; }
    if (d >= step >> 1) { code |= 2; d -= step >> 1; diff += step >> 1; }
    if (d >= step >> 2) { code |= 1; diff += step >> 2; }
    pred = clamp(code & 8 ? pred - diff : pred + diff, -32768, 32767);
    idx = clamp(idx + INDEX[code & 7], 0, 88);
    if (codes) codes[i] = code;
    err += (v - pred) ** 2;
  }
  return err;
}
export function encode(x) {                          // IMA ADPCM, 4 bits a sample, from the step that starts it best
  let idx0 = 0, best = Infinity;
  for (let i = 0; i < 89; i += 2) {
    const e = adpcm(x, i, Math.min(256, x.length));
    if (e < best) { best = e; idx0 = i; }
  }
  const len = x.length + (x.length & 1), codes = new Uint8Array(len), data = new Uint8Array(len / 2);
  adpcm(x, idx0, x.length, codes);
  for (let i = 0; i < len; i += 2) data[i / 2] = codes[i] | (codes[i + 1] << 4);
  return { data, idx0, len };
}
export function decode({ data, idx0, len }) {        // what the drums play of it, -1..1
  const out = new Float32Array(len);
  let pred = 0, idx = idx0;
  for (let i = 0; i < len; i++) {
    const code = (data[i >> 1] >> (i & 1 ? 4 : 0)) & 15, step = STEP[idx];
    let diff = step >> 3;
    if (code & 4) diff += step;
    if (code & 2) diff += step >> 1;
    if (code & 1) diff += step >> 2;
    pred = clamp(code & 8 ? pred - diff : pred + diff, -32768, 32767);
    idx = clamp(idx + INDEX[code & 7], 0, 88);
    out[i] = pred / 32768;
  }
  return out;
}

export const clean = (s, n) => s.toUpperCase().replace(/[^A-Z0-9]/g, "").slice(0, n);

// samples: [{ name, voice: "BD".., rate, enc }] -> a drum kit's bank ("FJB1", drums.c store_kit)
export function bank(name, samples) {
  const kit = clean(name, 8);
  if (!kit) throw new Error("The kit needs a name (letters and numbers).");
  if (!samples.length) throw new Error("Put at least one slice on a pad first.");
  if (new Set(samples.map((s) => s.voice)).size !== samples.length) throw new Error("two samples on one voice");
  let at = 20 + 20 * samples.length;
  const b = new Uint8Array(at + samples.reduce((n, s) => n + s.enc.data.length, 0)), v = new DataView(b.buffer);
  const text = (s, o) => { for (let i = 0; i < s.length; i++) b[o + i] = s.charCodeAt(i); };
  text("FJB1", 0);
  b[4] = 1; b[5] = samples.length;
  text(kit, 8);
  b[17] = samples.length; b[18] = 1;
  samples.forEach((s, i) => {
    const o = 20 + 20 * i;
    text(clean(s.name, 6) || s.voice, o);
    v.setUint32(o + 8, at, true);
    v.setUint32(o + 12, s.enc.len, true);
    v.setUint16(o + 16, s.rate, true);
    b[o + 18] = s.enc.idx0;
    b[o + 19] = VOICES.indexOf(s.voice);
    b.set(s.enc.data, at);
    at += s.enc.data.length;
  });
  return b;
}

// a data pack: an hb_file_t (firmware/dock/hb_module.h) flagged HB_F_PACK, the data its image, at 256
export function dock(packName, data, version = 1) {
  const b = new Uint8Array(256 + data.length).fill(255), v = new DataView(b.buffer);
  b.fill(0, 0, 80);
  [0x52425248, 2, 0x1000].forEach((w, i) => v.setUint32(4 * i, w, true));
  for (let i = 0; i < packName.length; i++) b[12 + i] = packName.charCodeAt(i);
  v.setUint32(36, version, true);
  v.setUint32(40, data.length, true);
  v.setUint32(64, 0x02200000, true);                 // base: hbmod.py's BASE_A
  b.set(data, 256);
  const sum = new Uint8Array(76 + data.length);
  sum.set(b.subarray(0, 76));
  sum.set(data, 76);
  v.setUint32(76, crc32(sum), true);
  if (b.length > PACK_MAX) throw new Error(`The kit is ${Math.ceil(b.length / 1024)} KB. The most is 272 KB: use a lower quality or shorter slices.`);
  return b;
}
export const slotName = (k) => (k > 1 ? `FOMAKIT${k}` : "FOMAKIT");

// where hits start: the rise of the level in 5 ms steps, low and high apart. sensitivity 0..1. -> sample positions
export function findHits(x, rate, sensitivity = 0.5) {
  const hop = Math.round(rate * 0.005), n = Math.floor(x.length / hop);
  if (n < 4) return [0];
  const lo = new Float32Array(n), hi = new Float32Array(n), a = 1 - Math.exp((-2 * Math.PI * 200) / rate);
  let y = 0;
  for (let i = 0; i < n; i++) {
    let sl = 0, sh = 0;
    for (let k = i * hop; k < (i + 1) * hop; k++) { y += a * (x[k] - y); sl += y * y; sh += (x[k] - y) ** 2; }
    lo[i] = Math.sqrt(sl / hop); hi[i] = Math.sqrt(sh / hop);
  }
  const rise = new Float32Array(n), top = [lo, hi].map((e) => Math.max(1e-5, e.reduce((m, v) => Math.max(m, v), 0)));
  for (let i = 0; i < n; i++)
    [lo, hi].forEach((e, b) => {
      const was = i ? Math.max(e[i - 1], i > 1 ? e[i - 2] : 0) : 0;
      rise[i] += Math.max(0, e[i] - 1.15 * was) / top[b];
    });
  const need = 0.45 * Math.pow(0.06, sensitivity), gap = Math.round(0.055 * rate / hop), out = [];
  for (let i = 0; i < n; i++) {
    if (rise[i] < need || (i && rise[i] < rise[i - 1]) || (i + 1 < n && rise[i + 1] > rise[i])) continue;
    if (out.length && i - out[out.length - 1].i < gap) { if (rise[i] > 2 * out[out.length - 1].r) out[out.length - 1] = { i, r: rise[i] }; continue; }
    out.push({ i, r: rise[i] });
  }
  return out.map(({ i }) => {                        // back to where it leaves the quiet before it
    const from = Math.max(0, (i - 2) * hop), to = Math.min(x.length, (i + 1) * hop);
    let peak = 0;
    for (let k = from; k < to; k++) peak = Math.max(peak, Math.abs(x[k]));
    let before = 0;
    for (let k = from; k < from + hop; k++) before = Math.max(before, Math.abs(x[k]));
    const level = Math.max(before * 1.2, peak * 0.15);
    let k = from + (from ? hop : 0);
    while (k < to - 1 && Math.abs(x[k]) < level) k++;
    return Math.max(0, k - Math.round(rate * 0.001));
  });
}

// which slice is which drum: [{ i, voice }] of up to eight, by how low, bright, loud and long each is
export function guess(slices, rate) {
  const f = slices.map((x) => {
    const m = Math.min(x.length, Math.round(rate * 0.12)), al = 1 - Math.exp((-2 * Math.PI * 150) / rate), ah = 1 - Math.exp((-2 * Math.PI * 5000) / rate);
    let l = 0, h = 0, el = 0, eh = 0, e = 1e-12;
    for (let i = 0; i < m; i++) { l += al * (x[i] - l); h += ah * (x[i] - h); el += l * l; eh += (x[i] - h) ** 2; e += x[i] * x[i]; }
    return { low: el / e, high: eh / e, loud: Math.sqrt(e / Math.max(1, m)), long: x.length / rate };
  });
  const loud = Math.max(...f.map((s) => s.loud)), left = new Set(f.keys()), out = [];
  const take = (voice, score, floor = -Infinity) => {
    let best = -1, bs = floor;
    for (const i of left) { const v = score({ ...f[i], loud: f[i].loud / loud }); if (v > bs) { bs = v; best = i; } }
    if (best >= 0) { left.delete(best); out.push({ i: best, voice }); }
  };
  take("BD", (s) => s.low + 0.4 * s.loud);
  take("SD", (s) => s.loud - 0.9 * s.low - 0.2 * s.high);
  take("CH", (s) => s.high - 0.5 * s.loud);
  take("LT", (s) => s.low + 0.4 * s.loud);
  take("CP", (s) => s.loud - 0.9 * s.low - 0.2 * s.high);
  take("CY", (s) => s.high + s.long);
  take("OH", (s) => s.high);
  take("RS", (s) => -s.loud);
  return out;
}

// a sample's file name -> its drum. The drum first, then what the screen may call it: ch.wav, ch-shaker.wav,
// "Closed Hat 2.wav". A drum's word further in is found too (MyPack_Kick_01.wav). -> { voice, name } or null
const HAT = "(?:hi ?)?hats?";
const WORDS = [["OH", `oh|ohh|hho|open ${HAT}|${HAT} open|open`], ["CH", `ch|chh|hhc|hh|closed ${HAT}|${HAT} closed|${HAT}|closed`],
  ["BD", "bd|kd|kick ?drum|bass ?drum|kicks?"], ["SD", "sd|sn|snare ?drum|snares?"], ["CP", "cp|clp|hand ?claps?|claps?"],
  ["LT", "lt|low ?tom|floor ?tom|toms?"], ["RS", "rs|rim ?shots?|side ?stick|rims?"], ["CY", "cy|cr|cymbals?|crash|rides?"]];
export function drumOf(file) {
  const t = file.replace(/^.*[/\\]/, "").replace(/\.[^.]+$/, "").replace(/([a-z])([A-Z])/g, "$1 $2").toLowerCase()
    .replace(/([a-z])(\d)/g, "$1 $2").replace(/(\d)([a-z])/g, "$1 $2").replace(/[^a-z0-9]+/g, " ").trim();
  let best = null;
  for (const [voice, words] of WORDS) {
    const m = new RegExp(`(?:^| )(${words})(?= |$)`).exec(t);
    if (m && (!best || m.index < best.at)) best = { voice, at: m.index, name: m.index ? "" : clean(t.slice(m[0].length), 6) };
  }
  return best && { voice: best.voice, name: /^\d*$/.test(best.name) ? "" : best.name };
}

// the files in a .zip: [{ name, data }] (stored or deflated, which is what zips hold; folders and macOS's extras left out)
export async function unzip(b) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength), text = new TextDecoder();
  let e = b.length - 22;
  while (e >= 0 && v.getUint32(e, true) !== 0x06054b50) e--;
  if (e < 0) throw new Error("This is not a .zip file, or it is damaged.");
  const out = [];
  for (let i = 0, o = v.getUint32(e + 16, true); i < v.getUint16(e + 10, true); i++) {
    if (o + 46 > b.length || v.getUint32(o, true) !== 0x02014b50) throw new Error("This .zip is damaged.");
    const how = v.getUint16(o + 10, true), size = v.getUint32(o + 20, true), n = v.getUint16(o + 28, true), at = v.getUint32(o + 42, true);
    const name = text.decode(b.subarray(o + 46, o + 46 + n)), locked = v.getUint16(o + 8, true) & 1;
    o += 46 + n + v.getUint16(o + 30, true) + v.getUint16(o + 32, true);
    if (/\/$|(^|\/)(__MACOSX\/|\.)/.test(name)) continue;
    if (locked) throw new Error("This .zip has a password. Make one without it.");
    if (at + 30 > b.length || (how && how !== 8)) throw new Error("This .zip can't be read. Make it again with your computer's own Compress command.");
    const from = at + 30 + v.getUint16(at + 26, true) + v.getUint16(at + 28, true), data = b.slice(from, from + size);
    out.push({ name, data: how ? new Uint8Array(await new Response(new Blob([data]).stream().pipeThrough(new DecompressionStream("deflate-raw"))).arrayBuffer()) : data });
  }
  return out;
}

// where a one-shot sounds: from just before its first sound to its last
export function bounds(x) {
  const top = peakOf(x);
  let a = 0, b = x.length;
  while (a < b && Math.abs(x[a]) <= top * 0.02) a++;
  while (b > a && Math.abs(x[b - 1]) <= top * 0.001) b--;
  return [Math.max(0, a - 16), b];
}
