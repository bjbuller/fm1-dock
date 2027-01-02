// SPDX-License-Identifier: GPL-3.0-only
// The page: a .zip or loose samples in, each on the drum its file name says, and the kit out over USB (fm1-dock's
// deploys, docs/dock.js) or as a file.
import { CMD, Dock, hbkPack, hbkUnpack, status } from "../../../docs/dock.js";
import { bank, bounds, clean, decode, dock, drumOf, encode, guess, pcm16, PEAK, peakOf, render, slotName, unzip } from "./kit.js";

const $ = (id) => document.getElementById(id);
const RATE = 44100, LONGEST = 30;                    // seconds kept of a sample
// the kit's eight drums, in THUMPKIN's order and colors
const LANES = [["BD", "KICK", "#cf4a41"], ["SD", "SNARE", "#dc843a"], ["CH", "HAT", "#dcb640"], ["OH", "OPEN", "#8cab48"],
  ["CP", "CLAP", "#41a788"], ["LT", "TOM", "#3f98b6"], ["RS", "RIM", "#6f8cdb"], ["CY", "CYMBAL", "#a37ad0"]];
const S = { files: [], midi: null, dev: null, packs: null, busy: false };   // files: { name, x } (x at RATE, its silence cut)
const pads = LANES.map(([voice, label, color]) => ({ voice, label, color, name: "", from: null, db: 0 }));

/* ---- sound out */
let ctx, playing = null;
function play(x, rate) {
  ctx ||= new AudioContext({ sampleRate: RATE });
  ctx.resume();
  if (playing) playing.stop();
  const b = ctx.createBuffer(1, Math.max(1, x.length), rate);
  b.copyToChannel(Float32Array.from(x), 0);
  playing = ctx.createBufferSource();
  playing.buffer = b;
  playing.connect(ctx.destination);
  playing.start();
}

/* ---- samples in */
async function read(name, bytes) {                   // -> mono, at RATE, without the silence around it
  let b;
  try { b = await new OfflineAudioContext(1, 1, RATE).decodeAudioData(bytes); } catch (_) { return null; }
  const n = Math.min(b.length, LONGEST * RATE), x = new Float32Array(n);
  for (let c = 0; c < b.numberOfChannels; c++) { const d = b.getChannelData(c); for (let i = 0; i < n; i++) x[i] += d[i] / b.numberOfChannels; }
  return peakOf(x) < 1e-4 ? null : x.slice(...bounds(x));
}
const base = (name) => name.replace(/^.*[/\\]/, "").replace(/\.[^.]+$/, "");
function note(t, bad) { $("note").textContent = t; $("note").className = bad ? "bad" : "dim"; }
async function openFiles(files) {
  const zips = files.filter((f) => /\.zip$/i.test(f.name));
  try {
    if (zips.length && files.length > 1) throw new Error("Open one .zip at a time. Each one is a kit.");
    if (zips.length) await openSet((await unzip(new Uint8Array(await zips[0].arrayBuffer()))).map((f) => ({ name: f.name, bytes: f.data.buffer })), base(zips[0].name));
    else if (files.length) await openSet(await Promise.all(files.map(async (f) => ({ name: f.name, bytes: await f.arrayBuffer() }))));
  } catch (e) { note(e.message, true); }
}
// each sample goes to the drum its file name says; the others wait in every drum's list. A .zip is a new kit, its name
// the kit's; loose files join the kit there is, each replacing its drum
async function openSet(files, kit) {
  const sounds = files.filter((f) => /\.(wav|wave|mp3|flac|ogg|m4a|aac)$/i.test(f.name)).sort((p, q) => p.name.localeCompare(q.name, "en", { numeric: true }));
  if (!sounds.length) throw new Error(kit === undefined ? "Those aren't sound files. Use .wav or .mp3." : "There are no sound files in that .zip.");
  const got = [], bad = [], put = new Map();
  for (const f of sounds) {
    const x = await read(f.name, f.bytes), drum = drumOf(f.name), file = { name: base(f.name), x };
    if (!x) { bad.push(file.name); continue; }
    got.push(file);
    if (drum && !put.has(drum.voice)) put.set(drum.voice, { file, name: drum.name });
  }
  if (!got.length) throw new Error("None of those files can be played. They may be silent or damaged. Use .wav or .mp3.");
  if (kit !== undefined) {
    S.files = [];
    for (const p of pads) Object.assign(p, { from: null, name: "", db: 0 });
    $("name").value = clean(kit.replace(/[-_ ]?v\d+(\.\d+)+$/i, ""), 7) || "KIT";
  }
  S.files.push(...got);
  for (const p of pads) if (put.has(p.voice)) Object.assign(p, { from: put.get(p.voice).file, name: put.get(p.voice).name, db: 0 });
  all();
  const spare = got.length - put.size;
  note([`${put.size} of ${sounds.length} file${sounds.length > 1 ? "s" : ""} went to a drum by name.`,
    spare ? `${spare} ${spare > 1 ? "are" : "is"} waiting: choose ${spare > 1 ? "them" : "it"} in a drum's list below${put.size < 8 ? ', or press "Guess the rest"' : ""}.` : "",
    bad.length ? `Couldn't be played: ${bad.join(", ")}.` : ""].filter(Boolean).join(" "), bad.length > 0);
}
const spares = () => S.files.filter((f) => !pads.some((p) => p.from === f));
function guessRest() {
  const left = spares(), free = pads.filter((p) => !p.from).map((p) => p.voice);
  for (const { i, voice } of guess(left.map((f) => f.x), RATE, free)) Object.assign(pads.find((p) => p.voice === voice), { from: left[i], name: "", db: 0 });
  all();
}

/* ---- the drums */
function drawPads() {
  $("pads").replaceChildren(...pads.map((p, i) => {
    const el = document.createElement("div"), hit = document.createElement("button"), set = document.createElement("div");
    const pick = document.createElement("select"), name = document.createElement("input"), level = document.createElement("input"), db = document.createElement("span");
    el.className = `pad${p.from ? "" : " empty"}`;
    el.style.setProperty("--c", p.color); el.style.setProperty("--e", `var(--e${i})`);
    hit.className = "hit";
    const said = document.createElement("b");
    said.textContent = p.name || p.label;
    hit.append(`${i + 1} ${p.voice}`, said);
    hit.setAttribute("aria-label", `Play ${p.label}`);
    hit.onclick = () => hitPad(i);
    set.className = "set";
    pick.setAttribute("aria-label", `${p.label} sample`);
    pick.append(new Option("empty", -1), ...S.files.map((f, k) => new Option(f.name, k)));
    pick.value = S.files.indexOf(p.from);
    pick.onchange = () => { Object.assign(p, { from: S.files[pick.value] || null, name: "" }); all(); $("pads").children[i].querySelector("select").focus(); hitPad(i); };
    set.append(pick);
    if (p.from) {
      const nl = document.createElement("label"), ll = document.createElement("label"), say = () => { db.textContent = `${p.db > 0 ? "+" : ""}${p.db} dB`; };
      Object.assign(name, { type: "text", maxLength: 6, value: p.name, placeholder: p.label, spellcheck: false });
      name.setAttribute("aria-label", `${p.label} name on the synth`);
      name.oninput = () => { p.name = name.value = clean(name.value, 6); said.textContent = p.name || p.label; };
      Object.assign(level, { type: "range", min: -18, max: 6, value: p.db });
      level.setAttribute("aria-label", `${p.label} level`);
      level.oninput = () => { p.db = +level.value; say(); };
      level.onchange = () => hitPad(i);
      say();
      nl.append("Name", name);
      ll.append("Level", level, db);
      set.append(nl, ll);
    }
    el.append(hit, set);
    return el;
  }));
}
function rendered({ from: f }) {                     // kept until the quality changes
  const to = +$("rate").value;
  if (!f.kept || f.kept.to !== to) f.kept = { to, x: render(f.x, RATE, to) };
  return f.kept.x;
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
  const s = sample(p), el = $("pads").children[i];   // as THUMPKIN will play it
  play(decode(s.enc), s.rate);
  el.classList.add("flash");
  setTimeout(() => el.classList.remove("flash"), 120);
}

/* ---- the kit out */
const makeBank = () => bank($("name").value, samples());
function takeNo(name) {                              // its build number: 1, 2 .. for each name
  let n = 1;
  try { const k = `kit:${name}`; n = (+localStorage.getItem(k) || 0) + 1; localStorage.setItem(k, n); } catch (_) { /* no storage here: 1 */ }
  return n;
}
function size() {
  const on = pads.filter((p) => p.from), b = 276 + on.reduce((n, p) => n + 20 + Math.ceil(((p.from.x.length / RATE) * $("rate").value) / 2), 0);
  $("size").textContent = on.length ? `${on.length} drum${on.length > 1 ? "s" : ""}, about ${Math.ceil(b / 1024)} KB of 272` : "no drums yet";
}
function say(t, kind = "") { $("say").textContent = t; $("say").className = kind; }
const usable = () => pads.some((p) => p.from) && !S.busy;
function buttons() {
  $("save").disabled = !usable();
  $("send").disabled = !usable() || !S.dev;
  $("connect").disabled = S.busy;
  $("connect").textContent = S.dev ? "Connected, check again" : "Connect over USB";
  const k = +$("slot").value, full = S.packs && S.packs.has(slotName(k));
  $("send").textContent = full ? `Replace the kit in slot ${k}` : "Send to Thumpkin";
}
function slots() {
  const was = +$("slot").value;
  $("slot").replaceChildren(...[1, 2, 3, 4, 5, 6, 7, 8].map((k) => new Option(S.packs ? `${k}, ${S.packs.has(slotName(k)) ? "in use" : "empty"}` : k, k)));
  const free = S.packs && [1, 2, 3, 4, 5, 6, 7, 8].find((k) => !S.packs.has(slotName(k)));
  $("slot").value = was || free || 3;
}
async function findSynth() {                             // the device: the port that answers as fm1-dock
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
  const d = await findSynth(), list = await d.modules();
  if (!list.some((m) => m.name === "THUMPKIN")) { d.close(); throw new Error("The synth answers, but Thumpkin isn't on it. Add Thumpkin first."); }
  S.dev = d;
  S.packs = new Set(list.map((m) => m.name).filter((n) => /^(THUMPKIT|FOMAKIT)[2-8]?$/.test(n)).map((n) => n.replace("FOMAKIT", "THUMPKIT")));   // (kits made for FOMADRUMS, its old name, play too)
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
  const picked = await S.dev.command(CMD.SELECT, "THUMPKIN");
  S.packs.add(name); $("slot").value = k; slots();
  say(`${kit} is in slot ${k}. On the synth, turn KIT on the first screen until it says ${kit}.${picked === status([0]) ? "" : " Open THUMPKIN from the dock's list first."}`, "good");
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

/* ---- songs saved in FOMADRUMS, Thumpkin's name until build 16: a bank is kept by its module's name */
const OLD = "FOMADRUMS", NEW = "THUMPKIN";
const oldSay = (text, how = "") => { $("oldsay").textContent = text; $("oldsay").className = how; };
function saveSongs(entries) {
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([hbkPack(entries.map((e) => ({ ...e, name: NEW })))], { type: "application/octet-stream" }));
  a.download = "thumpkin-songs-v0.1.1.hbk";
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
}
$("move").onclick = async () => {
  S.busy = true; buttons(); $("move").disabled = true;
  try {
    oldSay("Looking for your songs...");
    if (!S.dev) await connect();
    const on = await S.dev.banks();
    if (!on) throw new Error("This fm1-dock is too old to read songs over USB. Update it first.");
    const from = on.banks.filter((b) => b.name === OLD), songs = [];
    if (!from.length) throw new Error("No FomaDrums songs found on the synth. FomaDrums has to be on it, with a saved song.");
    for (const b of from) songs.push({ name: OLD, idx: b.idx, version: 0, data: await S.dev.bankRead(b) });
    saveSongs(songs);
    const has = new Set(on.banks.filter((b) => b.name === NEW).map((b) => b.idx)), need = songs.filter((e) => !has.has(e.idx)).length;
    if (need > on.free) throw new Error(`The synth has no room for both copies of your songs. They are safe in thumpkin-songs-v0.1.1.hbk. Delete ${OLD}'s presets on the dock page, then restore that file there.`);
    for (const e of songs) {
      const r = await S.dev.bankWrite(NEW, e.idx, e.data);
      if (r !== status([0])) throw new Error(`The synth didn't take a song (${r}). They are safe in thumpkin-songs-v0.1.1.hbk: restore it on the dock page.`);
    }
    oldSay("Done. Open THUMPKIN on the synth and your songs are there. When you've checked them, you can delete FOMADRUMS on the dock page.", "good");
  } catch (e) { oldSay(e.message, "bad"); }
  S.busy = false; $("move").disabled = false; buttons();
};
$("hbk").onchange = async (e) => {
  try {
    const songs = hbkUnpack(new Uint8Array(await e.target.files[0].arrayBuffer())).filter((b) => b.name === OLD);
    if (!songs.length) throw new Error("There are no FomaDrums songs in that file.");
    saveSongs(songs);
    oldSay("Saved thumpkin-songs-v0.1.1.hbk. On the dock page, open Presets and restore it.", "good");
  } catch (err) { oldSay(err.message, "bad"); }
  e.target.value = "";
};

/* ---- all of it on screen */
function all() {
  const on = S.files.length > 0;
  $("kit").hidden = $("out").hidden = !on;
  if (!on) return;
  $("guess").hidden = !spares().length || pads.every((p) => p.from);
  drawPads(); size(); buttons();
}
$("file").onchange = (e) => { openFiles([...e.target.files]); e.target.value = ""; };
$("guess").onclick = guessRest;
$("rate").onchange = size;
$("slot").onchange = buttons;
$("name").oninput = (e) => { const c = e.target, at = c.selectionStart; c.value = clean(c.value, 7); c.setSelectionRange(at, at); };
addEventListener("keydown", (e) => {
  if (/^(INPUT|SELECT)$/.test(e.target.tagName) && !["range", "checkbox"].includes(e.target.type) || e.metaKey || e.ctrlKey || e.altKey) return;
  if (e.key >= "1" && e.key <= "8") hitPad(e.key - 1);
});
addEventListener("dragover", (e) => { e.preventDefault(); document.body.classList.add("over"); });
addEventListener("dragleave", (e) => { if (!e.relatedTarget) document.body.classList.remove("over"); });
addEventListener("drop", (e) => { e.preventDefault(); document.body.classList.remove("over"); openFiles([...e.dataTransfer.files]); });
slots();
