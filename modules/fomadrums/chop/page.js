// SPDX-License-Identifier: GPL-3.0-only
// The page: sounds in, their cuts, the eight pads, and the kit out over USB (fm1-dock's deploys, docs/dock.js) or as a file.
import { CMD, Dock, status } from "../../../docs/dock.js";
import { bank, bounds, clean, decode, dock, drumOf, encode, findHits, guess, pcm16, PEAK, peakOf, render, slotName, unzip } from "./kit.js";

const $ = (id) => document.getElementById(id);
const RATE = 44100, LONGEST = 90;                    // seconds kept of a sound
// the kit's eight drums, in FOMADRUMS' order and colors
const LANES = [["BD", "KICK", "#ff4d4d"], ["SD", "SNARE", "#ff8c1a"], ["CH", "HAT", "#ffd11a"], ["OH", "OPEN", "#9be53a"],
  ["CP", "CLAP", "#2fd6a0"], ["LT", "TOM", "#1fc0e8"], ["RS", "RIM", "#6d98ff"], ["CY", "CYMBAL", "#b07cff"]];
const S = { sources: [], src: null, sel: 0, zoom: 1, left: 0, midi: null, dev: null, packs: null, busy: false };
const pads = LANES.map(([voice, label, color]) => ({ voice, label, color, name: "", from: null, db: 0, len: 100, fade: 0, rev: false }));

/* ---- sound out */
let ctx, playing = [];
const audio = () => { ctx ||= new AudioContext({ sampleRate: RATE }); ctx.resume(); return ctx; };
function stop() { for (const n of playing) try { n.stop(); } catch (_) { /* over already */ } playing = []; }
function play(x, rate) {
  const c = audio(), b = c.createBuffer(1, Math.max(1, x.length), rate), n = c.createBufferSource();
  b.copyToChannel(Float32Array.from(x), 0);
  n.buffer = b;
  n.connect(c.destination);
  n.onended = () => { playing = playing.filter((p) => p !== n); if (!playing.length) $("play").textContent = "Play all"; };
  n.start();
  playing.push(n);
}

/* ---- sounds in. A source: { name, x, cuts: [{ at }], end } ; a pad keeps its source and cut, so it follows both */
function addSource(name, x) {
  const top = peakOf(x);
  if (x.length < RATE * 0.02 || top < 1e-4) throw new Error(`${name}: there is no sound in it.`);
  const src = { name, x, cuts: [{ at: 0 }], end: x.length, top };
  S.sources.push(src);
  pick(src);
  byHits();
}
async function read(name, bytes) {                   // -> mono, at RATE
  let b;
  try { b = await new OfflineAudioContext(1, 1, RATE).decodeAudioData(bytes); }
  catch (_) { throw new Error(`${name}: this browser can't read it. Try a .wav or .mp3.`); }
  const n = Math.min(b.length, LONGEST * RATE), x = new Float32Array(n);
  for (let c = 0; c < b.numberOfChannels; c++) { const d = b.getChannelData(c); for (let i = 0; i < n; i++) x[i] += d[i] / b.numberOfChannels; }
  return { x, cut: b.length > n };
}
const base = (name) => name.replace(/^.*[/\\]/, "").replace(/\.[^.]+$/, "");
async function openFiles(files) {
  const zips = files.filter((f) => /\.zip$/i.test(f.name)), rest = files.filter((f) => !zips.includes(f));
  try {
    if (zips.length > 1) throw new Error("Open one .zip at a time. Each one is a kit.");
    if (zips.length) await openSet((await unzip(new Uint8Array(await zips[0].arrayBuffer()))).map((f) => ({ name: f.name, bytes: f.data.buffer })), base(zips[0].name));
    else if (rest.length > 1) await openSet(await Promise.all(rest.map(async (f) => ({ name: f.name, bytes: await f.arrayBuffer() }))));
    else if (rest.length) {
      const { x, cut } = await read(rest[0].name, await rest[0].arrayBuffer());
      addSource(base(rest[0].name), x);
      note(cut ? `${rest[0].name} is long. The first ${LONGEST} seconds are here.` : "");
    }
  } catch (e) { note(e.message, true); }
}
// samples cut already: each goes to the drum its file name says, the others wait as sounds. A .zip is a whole kit, its name the kit's
async function openSet(files, kit) {
  const sounds = files.filter((f) => /\.(wav|wave|mp3|flac|ogg|m4a|aac|aiff?)$/i.test(f.name)).sort((p, q) => p.name.localeCompare(q.name, "en", { numeric: true }));
  if (!sounds.length) throw new Error("There are no sound files in it.");
  const got = [], bad = [], spare = [], put = new Map();
  for (const f of sounds) {
    try {
      const { x } = await read(f.name, f.bytes);
      if (peakOf(x) < 1e-4) throw new Error("silent");
      const [a, end] = bounds(x), src = { name: base(f.name), x, cuts: [{ at: a }], end, top: peakOf(x) }, drum = drumOf(f.name);
      got.push(src);
      if (drum && !put.has(drum.voice)) put.set(drum.voice, { src, name: drum.name }); else spare.push(src.name);
    } catch (_) { bad.push(base(f.name)); }
  }
  if (!got.length) throw new Error("None of its sound files can be read. Use .wav or .mp3 files.");
  if (kit !== undefined) { S.sources = []; $("name").value = clean(kit.replace(/[-_ ]?v\d+(\.\d+)+$/i, ""), 7) || "KIT"; }
  S.sources.push(...got);
  for (const p of pads) {
    const f = put.get(p.voice);
    if (f) Object.assign(p, { from: { src: f.src, cut: f.src.cuts[0] }, name: f.name, db: 0, len: 100, fade: 0, rev: false });
    else if (kit !== undefined) Object.assign(p, { from: null, name: "" });
  }
  pick(got[0]);
  const none = pads.filter((p) => !p.from).map((p) => p.voice.toLowerCase());
  note([`${put.size} of ${sounds.length} files went to a drum${kit !== undefined ? ` in kit ${$("name").value}` : ""}.`,
    spare.length ? `Not placed: ${spare.join(", ")}. Pick one below, then press "Use" on a pad.` : "",
    none.length ? `Still empty: ${none.join(", ")}.` : "", bad.length ? `Couldn't be read: ${bad.join(", ")}.` : ""].filter(Boolean).join(" "), bad.length > 0);
}
function note(t, bad) { $("recsay").hidden = !t; $("recsay").textContent = t; $("recsay").className = bad ? "bad" : "dim"; }

let rec = null;
async function record() {
  if (rec) { rec.finish(); return; }
  if (!navigator.mediaDevices) { note("This browser can't record here. Open a sound file instead.", true); return; }
  let stream;
  try {
    const id = $("mic").value;
    stream = await navigator.mediaDevices.getUserMedia({ audio: { ...(id ? { deviceId: { exact: id } } : {}), echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
  } catch (_) { note("No microphone or input was allowed. Allow it in the browser, or open a sound file.", true); return; }
  const inputs = (await navigator.mediaDevices.enumerateDevices()).filter((d) => d.kind === "audioinput"), now = $("mic").value;
  $("mic").replaceChildren(...inputs.map((d) => new Option(d.label || "Input", d.deviceId)));
  $("mic").value = now || stream.getAudioTracks()[0].getSettings().deviceId || "";
  $("mic").hidden = inputs.length < 2;
  const c = audio(), got = [], code = "registerProcessor('take',class extends AudioWorkletProcessor{process(i){if(i[0][0]){const n=i[0].length,o=new Float32Array(128);for(const c of i[0])for(let k=0;k<128;k++)o[k]+=c[k]/n;this.port.postMessage(o)}return true}})";
  if (!c.taking) await c.audioWorklet.addModule(`data:text/javascript,${encodeURIComponent(code)}`);  // (a blob: is refused to a page opened as a file)
  c.taking = true;
  const from = c.createMediaStreamSource(stream), tap = new AudioWorkletNode(c, "take", { numberOfOutputs: 0 });
  let shown = 0;
  tap.port.onmessage = (e) => {
    got.push(e.data);
    if (got.length * 128 >= LONGEST * RATE) { if (rec) rec.finish(); return; }
    if (got.length - shown > 30) { shown = got.length; note(`Recording ${(got.length * 128 / RATE).toFixed(1)} s, level ${Math.round(peakOf(e.data) * 100)} %`); }
  };
  from.connect(tap);
  $("rec").textContent = "Stop recording"; $("rec").classList.add("on");
  rec = { finish() {
    rec = null;
    tap.port.onmessage = null; from.disconnect();
    for (const t of stream.getTracks()) t.stop();
    $("rec").textContent = "Record"; $("rec").classList.remove("on");
    const x = new Float32Array(got.length * 128);
    got.forEach((b, i) => x.set(b, i * 128));
    try { addSource(`Take ${S.sources.filter((s) => /^Take /.test(s.name)).length + 1}`, x); note(""); }
    catch (_) { note("The take is silent. Check which input is chosen and its level.", true); }
  } };
}

/* ---- the slices */
const slices = (src = S.src) => src.cuts.map((c, i) => ({ cut: c, a: c.at, b: i + 1 < src.cuts.length ? src.cuts[i + 1].at : src.end }));
const sound = (src, cut) => { const s = slices(src).find((v) => v.cut === cut); return s && src.x.subarray(s.a, s.b); };
function pick(src) { S.src = src; S.sel = 0; S.zoom = 1; S.left = 0; $("zoom").value = 0; all(); }
function setCuts(list) {                             // new cuts; one that was at the same place stays the same (pads keep it)
  const src = S.src, old = new Map(src.cuts.map((c) => [c.at, c]));
  const at = [...new Set(list.map((v) => Math.round(v)))].filter((v) => v >= 0 && v < src.end - 64).sort((p, q) => p - q);
  src.cuts = (at.length ? at : [0]).map((v) => old.get(v) || { at: v });
  for (const p of pads) if (p.from && p.from.src === src && !src.cuts.includes(p.from.cut)) p.from = null;
  S.sel = Math.min(S.sel, src.cuts.length - 1);
  all();
}
function byHits() { setCuts(findHits(S.src.x.subarray(0, S.src.end), RATE, $("sens").value / 100)); $("equal").value = ""; }
function byParts(n) { const a = S.src.cuts[0].at, w = (S.src.end - a) / n; setCuts(Array.from({ length: n }, (_, i) => a + i * w)); }

const cv = $("wave");
const xOf = (at) => ((at - S.left) / (S.src.x.length / S.zoom)) * cv.clientWidth;
const atOf = (px) => S.left + (px / cv.clientWidth) * (S.src.x.length / S.zoom);
function drawWave() {
  if (!S.src || !cv.clientWidth) return;
  const w = cv.clientWidth, h = cv.clientHeight, r = devicePixelRatio || 1, g = cv.getContext("2d"), { x, top } = S.src;
  cv.width = w * r; cv.height = h * r;
  g.scale(r, r);
  const list = slices(), colorOf = (cut) => (pads.find((p) => p.from && p.from.cut === cut) || {}).color;
  list.forEach((s, i) => {
    const a = xOf(s.a), b = xOf(s.b), c = colorOf(s.cut);
    if (b < 0 || a > w) return;
    g.fillStyle = i === S.sel ? "#262b36" : "#0f1115";
    g.fillRect(a, 0, b - a, h);
    if (c) { g.fillStyle = c; g.fillRect(a, h - 6, b - a, 6); }
  });
  let i = 0;
  for (let px = 0; px < w; px++) {
    const a = Math.floor(atOf(px)), b = Math.max(a + 1, Math.floor(atOf(px + 1))), step = Math.max(1, Math.floor((b - a) / 200));
    let lo = 0, hi = 0;
    for (let k = a; k < b; k += step) { const v = x[k] || 0; if (v < lo) lo = v; if (v > hi) hi = v; }
    while (i + 1 < list.length && a >= list[i + 1].a) i++;
    g.fillStyle = a < list[0].a || a >= S.src.end ? "#3a404c" : colorOf(list[i].cut) || "#c9ced8";
    const m = (h - 24) / 2 + 14, k = (h - 40) / 2 / top;
    g.fillRect(px, m - hi * k, 1, Math.max(1, (hi - lo) * k));
  }
  g.font = "12px ui-monospace,monospace";
  list.forEach((s, n) => {
    const a = xOf(s.a);
    g.fillStyle = n === S.sel ? "#ff9f1c" : "#6b7280";
    g.fillRect(a, 0, n === S.sel ? 2 : 1, h);
    if (xOf(s.b) - a > 16) g.fillText(n + 1, a + 4, 12);
  });
  g.fillStyle = "#ff6b5e";
  g.fillRect(xOf(S.src.end) - 2, 0, 2, h);
}
let drag = null;
const nearCut = (px, reach) => {
  let best = null, d = reach;
  S.src.cuts.forEach((c, i) => { const v = Math.abs(xOf(c.at) - px); if (v < d) { d = v; best = { cut: c, i }; } });
  if (Math.abs(xOf(S.src.end) - 1 - px) < d) best = { end: true };
  return best;
};
cv.addEventListener("pointerdown", (e) => {
  if (e.button) return;
  const near = nearCut(e.offsetX, e.pointerType === "touch" ? 14 : 6);
  drag = { near, x: e.offsetX, moved: false };
  cv.setPointerCapture(e.pointerId);
});
cv.addEventListener("pointermove", (e) => {
  if (!drag) { cv.style.cursor = S.src && nearCut(e.offsetX, 6) ? "ew-resize" : "pointer"; return; }
  if (Math.abs(e.offsetX - drag.x) > 3) drag.moved = true;
  if (!drag.moved || !drag.near) return;
  const at = Math.round(atOf(e.offsetX)), { cuts } = S.src, n = drag.near;
  if (n.end) S.src.end = Math.max(cuts[cuts.length - 1].at + 256, Math.min(S.src.x.length, at));
  else n.cut.at = Math.max(n.i ? cuts[n.i - 1].at + 256 : 0, Math.min((n.i + 1 < cuts.length ? cuts[n.i + 1].at : S.src.end) - 256, at));
  drawWave();
});
const drop = (e) => {
  if (!drag) return;
  const { near, moved } = drag;
  drag = null;
  if (near && moved) { if (!near.end) S.sel = near.i; all(); return; }
  if (e.type === "pointercancel") return;
  const at = atOf(e.offsetX), i = slices().findIndex((s) => at >= s.a && at < s.b);
  if (i >= 0) { S.sel = i; all(); hear(); }
};
cv.addEventListener("pointerup", drop);
cv.addEventListener("pointercancel", drop);
cv.addEventListener("wheel", (e) => {
  if (S.zoom === 1 || Math.abs(e.deltaX) <= Math.abs(e.deltaY)) return;
  e.preventDefault();
  look(S.left + (e.deltaX / cv.clientWidth) * (S.src.x.length / S.zoom));
}, { passive: false });
function look(left) { S.left = Math.max(0, Math.min(S.src.x.length * (1 - 1 / S.zoom), left)); drawWave(); }
function hear() { const s = slices()[S.sel]; stop(); play(S.src.x.subarray(s.a, s.b), RATE); }
cv.addEventListener("keydown", (e) => {
  const d = { ArrowLeft: -1, ArrowRight: 1 }[e.key];
  if (d) { e.preventDefault(); S.sel = Math.max(0, Math.min(S.src.cuts.length - 1, S.sel + d)); show(); all(); hear(); }
  if (e.key === "Enter") hear();
});
function show() { const s = slices()[S.sel], w = S.src.x.length / S.zoom; if (s.a < S.left || s.a > S.left + w * 0.9) look(s.a - w * 0.1); }

/* ---- the pads */
function drawPads() {
  $("pads").replaceChildren(...pads.map((p, i) => {
    const el = document.createElement("div");
    el.className = `pad${p.from ? "" : " empty"}`;
    el.style.setProperty("--c", p.color);
    const n = p.from ? p.from.src.cuts.indexOf(p.from.cut) + 1 : 0;
    el.innerHTML = `<button class="hit"></button><div class="set"><button class="use"></button></div>`;
    const hit = el.querySelector(".hit"), small = document.createElement("small");
    small.textContent = p.from ? (p.from.src.cuts.length > 1 ? `slice ${n} of ${p.from.src.name}` : p.from.src.name) : "empty";
    hit.append(`${i + 1} ${p.name || p.label}`, small);
    hit.setAttribute("aria-label", `Play ${p.label}`);
    hit.onclick = () => hitPad(i);
    const use = el.querySelector(".use"), set = el.querySelector(".set");
    use.textContent = S.src.cuts.length > 1 ? `Use slice ${S.sel + 1}` : `Use ${S.src.name}`;
    use.onclick = () => { p.from = { src: S.src, cut: S.src.cuts[S.sel] }; p.name = ""; all(); hitPad(i); };
    if (p.from) {
      const nl = document.createElement("label"), ni = document.createElement("input");
      Object.assign(ni, { type: "text", maxLength: 6, value: p.name, placeholder: p.label, spellcheck: false });
      ni.setAttribute("aria-label", `${p.label} name on the synth`);
      ni.oninput = () => { p.name = ni.value = clean(ni.value, 6); hit.firstChild.data = `${i + 1} ${p.name || p.label}`; };
      nl.append("Name", ni);
      set.append(nl);
      for (const [k, label, lo, hi, say] of [["db", "Level", -18, 6, (v) => `${v > 0 ? "+" : ""}${v} dB`], ["len", "Length", 5, 100, (v) => `${v} %`], ["fade", "Fade", 0, 100, (v) => `${v} %`]]) {
        const l = document.createElement("label"), r = document.createElement("input"), o = document.createElement("span");
        Object.assign(r, { type: "range", min: lo, max: hi, value: p[k] });
        r.setAttribute("aria-label", `${p.label} ${label}`);
        o.textContent = say(p[k]);
        r.oninput = () => { p[k] = +r.value; o.textContent = say(p[k]); };
        r.onchange = () => { size(); hitPad(i); };
        l.append(label, r, o);
        set.append(l);
      }
      const l = document.createElement("label"), c = document.createElement("input"), out = document.createElement("button");
      l.className = "tick";
      Object.assign(c, { type: "checkbox", checked: p.rev });
      c.onchange = () => { p.rev = c.checked; hitPad(i); };
      l.append(c, "Backwards");
      out.textContent = "Empty this pad";
      out.onclick = () => { p.from = null; all(); };
      set.append(l, out);
    }
    return el;
  }));
}
function rendered(p) {                               // kept until the slice or one of its settings changes
  const x = sound(p.from.src, p.from.cut), key = [p.from.cut.at, x.length, $("rate").value, p.rev, p.len, p.fade].join();
  if (!p.kept || p.kept.key !== key || p.kept.src !== p.from.src)
    p.kept = { key, src: p.from.src, x: render(x, RATE, { to: +$("rate").value, reverse: p.rev, length: p.len / 100, fade: p.fade / 100 }) };
  return p.kept.x;
}
// the loudest pad at the kits' peak, the others as loud beside it as they were, or all at it ("even"); then each one's LEVEL
function sample(p) {
  const top = Math.max(1e-4, ...pads.filter((q) => q.from && (q === p || !$("even").checked)).map((q) => peakOf(rendered(q))));
  return { name: p.name || p.label, voice: p.voice, rate: +$("rate").value, enc: encode(pcm16(rendered(p), (PEAK / top) * 10 ** (p.db / 20))) };
}
const samples = () => pads.filter((p) => p.from).map(sample);
function hitPad(i) {
  const p = pads[i];
  if (!p.from) return;
  const s = sample(p);                               // as FOMADRUMS will play it
  stop();
  play(decode(s.enc), s.rate);
  const el = $("pads").children[i];
  el.classList.add("flash");
  setTimeout(() => el.classList.remove("flash"), 120);
}
function auto(how) {
  const list = slices(), src = S.src;
  for (const p of pads) p.from = null;
  if (how === "first") list.slice(0, 8).forEach((s, i) => { pads[i].from = { src, cut: s.cut }; });
  else for (const { i, voice } of guess(list.map((s) => src.x.subarray(s.a, s.b)), RATE)) pads.find((p) => p.voice === voice).from = { src, cut: list[i].cut };
  all();
}

/* ---- the kit out */
const makeBank = () => bank($("name").value, samples());
function takeNo(name) {                              // its build number: 1, 2 .. for each name
  let n = 1;
  try { const k = `chop:${name}`; n = (+localStorage.getItem(k) || 0) + 1; localStorage.setItem(k, n); } catch (_) { /* no storage here: 1 */ }
  return n;
}
function size() {
  const on = pads.filter((p) => p.from), r = +$("rate").value;
  const b = 276 + on.reduce((n, p) => n + 20 + Math.ceil(((sound(p.from.src, p.from.cut).length / RATE) * r * p.len) / 200), 0);
  $("size").textContent = on.length ? `${on.length} drum${on.length > 1 ? "s" : ""}, about ${Math.ceil(b / 1024)} KB` : "no drums yet";
}
function say(t, kind = "") { $("say").textContent = t; $("say").className = kind; }
const usable = () => pads.some((p) => p.from) && !S.busy;
function buttons() {
  $("save").disabled = !usable();
  $("send").disabled = !usable() || !S.dev;
  $("connect").disabled = S.busy;
  $("connect").textContent = S.dev ? "Connected, check again" : "Connect over USB";
  const k = +$("slot").value, full = S.packs && S.packs.has(slotName(k));
  $("send").textContent = full ? `Replace the kit in slot ${k}` : "Send to FomaDrums";
}
function slots() {
  const was = +$("slot").value;
  $("slot").replaceChildren(...[1, 2, 3, 4, 5, 6, 7, 8].map((k) => new Option(S.packs ? `${k}, ${S.packs.has(slotName(k)) ? "in use" : "empty"}` : k, k)));
  const free = S.packs && [1, 2, 3, 4, 5, 6, 7, 8].find((k) => !S.packs.has(slotName(k)));
  $("slot").value = was || free || 3;
}
async function look4() {                             // the device: the port that answers as fm1-dock
  if (!navigator.requestMIDIAccess) throw new Error("This browser can't reach USB MIDI. Use Chrome or Edge on a computer, or Chrome on Android, or save the kit as a file.");
  try { S.midi ||= await navigator.requestMIDIAccess({ sysex: true }); }
  catch (_) { throw new Error("MIDI was not allowed. Allow it for this page in the browser, then try again."); }
  const outs = [...S.midi.outputs.values()], ins = [...S.midi.inputs.values()];
  const mine = /fm-?1|smk|mke|starry|felucca|dock|harbor/i;
  for (const o of outs.filter((p) => mine.test(p.name))) {
    for (const i of ins.filter((p) => p.name === o.name || (mine.test(p.name) && ins.length === outs.length && ins.indexOf(p) === outs.indexOf(o)))) {
      await Promise.all([i.open(), o.open()]).catch(() => {});
      const d = new Dock(i, o);
      try { await d.ask(CMD.HELLO, new Uint8Array(0), { timeout: 500, tries: 2 }); return d; } catch (_) { d.close(); }
    }
  }
  throw new Error(outs.some((p) => mine.test(p.name)) ? "The synth is there but doesn't answer. Close other pages or programs that use it, such as the dock page, and try again."
    : "No synth found. Plug it into this computer over USB and turn it on, then try again.");
}
async function connect() {
  const first = !S.dev;
  if (S.dev) { S.dev.close(); S.dev = null; S.packs = null; }
  const d = await look4(), list = await d.modules();
  if (!list.some((m) => m.name === "FOMADRUMS")) { d.close(); throw new Error("The synth answers, but FomaDrums isn't on it. Add FomaDrums first."); }
  S.dev = d;
  S.packs = new Set(list.map((m) => m.name).filter((n) => /^FOMAKIT[2-8]?$/.test(n)));
  if (first) $("slot").value = "";
  slots();
}
async function working(fn) {
  S.busy = true; buttons();
  try { await fn(); } catch (e) { say(e.message, "bad"); }
  S.busy = false; $("bar").hidden = true; buttons();
}
$("connect").onclick = () => working(async () => { say("Looking for the synth..."); await connect(); say("Connected.", "good"); });
$("send").onclick = () => working(async () => {
  const k = +$("slot").value, name = slotName(k), kit = clean($("name").value, 7), data = makeBank(), d = S.dev;
  const file = dock(name, data, takeNo(kit)), room = await d.hello();
  if (!S.packs.has(name) && file.length > room.largest) throw new Error(`The kit needs ${Math.ceil(file.length / 1024)} KB and the synth has ${Math.floor(room.largest / 1024)} KB free in one piece. Use a lower quality, or remove something on the dock page.`);
  $("bar").hidden = false;
  say(`Sending ${kit}...`);
  const r = await d.deploy(file, (v) => { $("bar").value = v; if (v >= 1) say("Writing it to the synth's memory. Don't unplug it."); });
  if (r.restarting) {
    d.close(); S.dev = null;
    for (let t = 0; !S.dev; t++) { await new Promise((r) => setTimeout(r, 1500)); try { await connect(); } catch (e) { if (t > 8) throw new Error("The kit was sent, but the synth didn't come back after its restart. Turn it off and on, then connect again."); } }
  }
  const list = await S.dev.modules(), got = list.find((m) => m.name === name);
  if (!got || got.state !== "ok") throw new Error("The synth doesn't list the kit. Connect again and send it once more.");
  const picked = await S.dev.command(CMD.SELECT, "FOMADRUMS");
  S.packs.add(name); $("slot").value = k; slots();
  say(`${kit} is in slot ${k}. On the synth, turn KIT on the first screen until it says ${kit}.${picked === status([0]) ? "" : " Open FOMADRUMS from the dock's list first."}`, "good");
});
$("save").onclick = () => working(async () => {
  const kit = clean($("name").value, 7), data = makeBank(), n = takeNo(kit), k = +$("slot").value;
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([dock(slotName(k), data, n)], { type: "application/octet-stream" }));
  a.download = `${kit.toLowerCase()}-kit-v0.1.${n}.dock`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
  say(`Saved ${a.download} for slot ${k}. Add it on the dock page like any other .dock file.`, "good");
});

/* ---- all of it on screen */
function all() {
  const on = !!S.src;
  for (const id of ["slicer", "kit", "out", "sources"]) $(id).hidden = !on;
  if (!on) return;
  $("sources").replaceChildren(...S.sources.map((s) => {
    const b = document.createElement("button");
    b.textContent = s.name;
    b.setAttribute("aria-pressed", s === S.src);
    b.onclick = () => pick(s);
    return b;
  }));
  const s = slices()[S.sel];
  $("slicesay").textContent = `${S.src.cuts.length} slice${S.src.cuts.length > 1 ? "s" : ""}, slice ${S.sel + 1} is ${((s.b - s.a) / RATE).toFixed(2)} s`;
  $("delcut").disabled = !S.sel;
  drawWave(); drawPads(); size(); buttons();
}
$("file").onchange = (e) => { openFiles([...e.target.files]); e.target.value = ""; };
$("rec").onclick = () => record();
$("byhits").onclick = byHits;
$("sens").oninput = byHits;
$("equal").onchange = (e) => { if (+e.target.value) byParts(+e.target.value); };
$("play").onclick = () => {
  if (playing.length) { stop(); $("play").textContent = "Play all"; return; }
  play(S.src.x.subarray(S.src.cuts[0].at, S.src.end), RATE); $("play").textContent = "Stop";
};
$("addcut").onclick = () => { const s = slices()[S.sel]; setCuts([...S.src.cuts.map((c) => c.at), (s.a + s.b) / 2]); };
$("delcut").onclick = () => { const c = S.src.cuts[S.sel]; if (S.sel) { S.sel--; setCuts(S.src.cuts.filter((v) => v !== c).map((v) => v.at)); } };
$("zoom").oninput = (e) => {
  const s = slices()[S.sel];
  S.zoom = 2 ** (e.target.value / 100 * Math.max(1, Math.log2(S.src.x.length / RATE / 0.05)));
  look(s.a - S.src.x.length / S.zoom * 0.1);
};
$("guess").onclick = () => auto("guess");
$("first8").onclick = () => auto("first");
$("clear").onclick = () => { for (const p of pads) p.from = null; all(); };
$("rate").onchange = size;
$("slot").onchange = buttons;
$("name").oninput = (e) => { const c = e.target, at = c.selectionStart; c.value = clean(c.value, 7); c.setSelectionRange(at, at); };
addEventListener("resize", drawWave);
addEventListener("keydown", (e) => {
  if (/^(INPUT|SELECT|TEXTAREA)$/.test(e.target.tagName) && e.target.type !== "range" || e.metaKey || e.ctrlKey || e.altKey) return;
  if (e.key >= "1" && e.key <= "8" && S.src) hitPad(e.key - 1);
});
addEventListener("dragover", (e) => { e.preventDefault(); document.body.classList.add("over"); });
addEventListener("dragleave", (e) => { if (!e.relatedTarget) document.body.classList.remove("over"); });
addEventListener("drop", (e) => { e.preventDefault(); document.body.classList.remove("over"); openFiles([...e.dataTransfer.files]); });
slots();
