# THUMPKIN

A drum machine module for fm1-dock (FM-1 and SMK-37), built on David Konsumer's
[FOMAJAM](https://github.com/konsumer/fomajam): FOMAJAM's sequencer and drum machines, with Hortator's
E-FM voices, per-step probability, TUNE and DECAY locks, and sampled kits you add and remove one at a time.

It was called FOMADRUMS until build 16. Kits made for that (FOMAKIT .. FOMAKIT8) still work. Songs are kept by the
module's name, so they stay with the old one: the Kit Maker page has a button that brings them over, with both modules on
the synth, or from a file the dock's page made.

* **Look:** THUMPKIN's own (THEME SAGA): a dwarf at his war drum on SONG, an emblem behind each drum on KIT, a company on
  the march under PATTERN's grid, in ink on black. FOMAJAM's other themes are still there, and color all of it. The
  pictures and the fonts are made by `art.py`.
* **Tracks:** 8, each one machine and voice: modelled 808, 909, SDS, CR-78 (FOMAJAM), EFM (Hortator's measured FM
  voices), and the sampled kits installed (below). Velocity plays through.
* **Patterns:** 16 of 16 steps, each with its own velocity (1-127: darker is softer, a white cap from 112), ratchets
  (2/3/4), probability (100..13 %), TUNE / DECAY locks and a second sound, drawn as the cell's lower half (PATTERN has
  three pages of knobs, SEL or KNOB BANK turns them: the step, its chance and locks, its second sound and ratchet; NOTE
  REPEAT on the SMK-37 steps through the ratchets too). Patterns 1-6 hold presets: HOUSE, BOOM BAP, ROCK, BREAK, TRAP, BOSSA.
* **Duplicate** (ARP): puts the pattern, whole, in the next empty one and goes there, so you can change a few steps and
  keep the first. Nothing is ever written over: ALL 16 USED when there is no empty one (a pattern that is in the song
  counts as used). Playing, the duplicate takes over when the bar ends. On SONG it duplicates the chosen part's pattern
  and adds a part that plays it right after, as many times. While a song plays, on any other page, the song goes on as it
  was and the screen says which pattern is new.
* **Effects:** FOMAJAM's delay (32k samples), reverb, chorus, sidechain pump, filter and drive.
* **SMK-37 pads:** on PATTERN they add and remove the selected track's 16 steps (on a dock without the pads' colors teal, the playhead amber).
  Elsewhere the bottom row plays tracks 1-8 with velocity and the top row selects a track. The pads have the
  screen's colours, whichever THEME it is: a drum its track's, a step its cell's (dimmer the softer), a slice its
  steps'; the one chosen is brighter and each flashes as it sounds. On a dock without `HB_PAD_RGB` they are dark, amber
  and teal: a step teal and the playhead amber, or amber = kick and toms, teal = the rest.
* **Recording:** with REC on and playing, a hit goes to the step it is nearest. One a little early is the next step's,
  which then isn't struck twice. How hard each was is kept. A different sound on a step that has one is added to it (a
  third takes the second's place); two slices of a break sound together when they are struck together. Stopped, REC
  writes each hit to the cursor's step and moves on; hits at once share a step.
* **One hit, one sound:** a hit by hand within 40 ms of the pattern's own of that sound is one strike with it. A pad's
  bounce (a second strike within 35 ms, or a much softer one within 80) isn't taken.
* **Kit** (it opens here; later EDIT, the SMK-37's PATCH): the eight tracks as pads in their colors, each with its
  machine and its drum. Hit a pad (an FM-1's first eight white keys) to hear it and pick it, then turn a knob: KIT is the
  machine of all eight, MACHINE this one's, DRUM its sound, LEVEL. Its steps go along with DRUM, in every pattern, and
  turning back brings back what there was. (MORE's VOICE is only what new steps get.) The button again: PLAY and MORE.
* **Tabs:** a page's own button pressed again is its next tab (SOUND, FX, GLOBAL), as HOME goes through SCOPE, MIX and
  MIDI IN. SEL, or the SMK-37's KNOB BANK, does it too, and turns PATTERN's three pages of knobs.
* **Playing along with others** (GLOBAL, the MIDI tab): SYNC is AUTO, so THUMPKIN follows. When another machine sends
  MIDI clock it takes that tempo, changes along with it, and starts and stops with it, also when it was playing by itself.
  With no clock it plays at its own tempo; when the clock it plays to is gone for a second (a cable out) it stops. It
  comes over USB, the MIDI jack or Bluetooth (the BLUETOOTH add-on). AUTO sends no clock. To have THUMPKIN lead: SYNC INT
  and SETUP's CLOCK ON. EXT plays only with a clock.
* **Two songs:** on SONG, SEL (the SMK-37's KNOB BANK too) goes to the other song: its own patterns, sounds, kits,
  effects, tempo and parts. Playing, it comes when the pattern playing ends, from its top, and SEL again before that
  calls it off. THEME and the MIDI settings stay as they are. Both are kept while the dock is on; SAVE writes the one in
  use, and the other if it was changed too, and the one saved last opens at power-on. Each takes two of the dock's nine
  banks, which all the synths share: DOCK IS FULL when there are none left for it.
* **Songs in a file:** the dock's page (Presets) and `tools/dock.py bank-get THUMPKIN -o songs.hbk` / `bank-put` put
  what is saved, both songs together, in a file and back. A file put back takes the place of both.
* **Song** (SEQ again on PATTERN): up to 64 parts, each a pattern and how many times it plays: 1 to 99, or HOLD, until
  the player goes on. PLAY there plays the song from the part chosen; at its END it starts over or stops. The knobs are
  PART, PATTERN, TIMES and END; OCT+ adds a part, OCT- takes one out, ENV (CHORD) clears them. PLAY on any other page
  plays one pattern round, as ever.
  * The SMK-37's pads are the 16 patterns, a color each: the one playing bright, the song's next, the others that have
    steps dim, and the one asked for blinks. Stopped, a pad adds its pattern as a part, and tapped again one time more.
    Playing, it launches it: it starts when the pattern playing ends, and plays round until the next pad or the pedal.
  * The sustain pedal starts the song on this page, and while it plays, on every page, goes on to the next part.
    (Otherwise it is REC, below.)
  * On both, the 16 white keys are the patterns as the pads are, and any black key does what the pedal does. The FM-1's
    screen shows its keys so, in the patterns' colors.
  * REC on this page records the performance: the parts wait for the pedal or a pad, and when it stops what was played,
    with how often, is the song. OCT- then brings the one before back.
* **SMK-37 pitch wheel:** how fast a held pad (or key) rolls: up a little 1/16, all the way 1/32, down a little 1/8, all
  the way 1/4; at rest it plays once. While playing, a roll keeps to the steps from the one it was struck on, swing
  too; with REC on each of its hits is recorded, a 1/32 as a step with a ratchet of two.
* **SMK-37 mod wheel:** tightens the kit: down, every drum rings as it is set; further up, each one is cut shorter, its
  attack left whole. It isn't saved with the song, and it changes no DECAY.
* **SMK-37 pedal** (the dock's OPTIONS > PEDAL): a sustain pedal is REC for as long as it is down (but the
  song's, above). An expression pedal
  closes the master filter, toe down open, over whatever FILTER is set to; it isn't saved with the song.
* **SMK-37 faders:** FADER BANK steps them through the knobs on screen, the levels of tracks 1-4, of 5-8, and the
  effects: the master FILTER and DRIVE, the chosen track's REVERB and DELAY.

## Kits

Each sampled kit is a data pack of its own, added to the dock and deleted from it like a synth. There are eight slots,
which are the packs' names: `THUMPKIT`, `THUMPKIT2` .. `THUMPKIT8`. The MACHINE knob shows the kits
that are there. A saved track keeps its slot, so adding or deleting one kit never moves another's. While its pack is
away, a track on a drum kit plays the 909 and a track on a break is silent; both are back when the pack is.

    thumpkit.py KIT.txt kit.bin                          # one kit, from .wav files (its own help says how)
    tools/hbmod.py --pack THUMPKIT3 kit.bin              # build/modules/thumpkit3.dock

Or in the browser, with no tools: `kitmaker/build.py` makes one page (`build/thumpkin-kit-maker-vN.html`; Chrome or Edge,
opened as a file or from a site) that turns a **.zip** of samples, or loose ones, into a kit, and sends it over USB or
saves its `.dock`. The .zip's name is the kit's (the first 7 letters or numbers), and each file's name starts with its
drum, then, if you like, what the screen calls it (6): `bd.wav` `sd.wav` `ch-shaker.wav` `oh.wav` `cp.wav` `lt.wav`
`rs.wav` `cy.wav`. Words work as well (`Kick.wav`, `Open Hat 2.wav`), and a drum may be missing. Any other file (a
slicer's `slice_01.wav`) is put on a drum from that drum's list, or guessed by its sound.

A kit is either a **drum kit** (each sample on a voice, so a track keeps its steps from an 808 to it), or **one sample
a key**, up to 27: `slice 16 break.wav` cuts a break that way. A drum kit is the one to make: a hit a track, on
the voices the tracks start with, BD SD CH OH CP LT RS CY, so it plays every pattern as an 808 does. With one of
these on all eight tracks the grid names each track's sound. A break's slices sit on one track and cut each other; on
an SMK-37, while that track is chosen, all 16 pads play them, 1-8 on the top row and 9-16 on the bottom one.

On an SMK-37 **<** and **>** put a whole kit on all eight tracks, the steps staying as they are; the mix of machines
there was before is among them (KIT MIXED). On an FM-1 **LFO** is >. With a pad held they change that pad's track alone, and play it.
(On PATTERN the pads are steps until REC: there, or on an FM-1, MACHINE is the track's own knob, on SOUND's MORE too.)

No kit comes with it, and no recording of a famous break: they aren't free to pass on. `tests/thumpkin_check.py` runs the module on a computer.

## Credits

THUMPKIN is mostly other people's work, put together for fm1-dock. Thank you to all of them. GLOBAL's last tab,
ABOUT, shows these names on the instrument too.

* **David Konsumer ([konsumer](https://github.com/konsumer))**, for [FOMAJAM](https://github.com/konsumer/fomajam)
  and [foma](https://github.com/konsumer/foma). THUMPKIN is FOMAJAM with its synths cut away: the sequencer, the
  ratchets and accents, the modelled 808, 909, SDS and CR-78 (his trommelsynthesizer, from
  [poketrack](https://github.com/konsumer/poketrack)), the effects, the themes, the screens' layout and the SMK-37's
  are his; THUMPKIN only draws them in its own way. So are the drawing and clock code in `platform.c` and `clock.inc`, from foma.
* **DEADACTIVE ([DeadActive](https://github.com/DeadActive))**, for [Hortator](https://github.com/DeadActive/hortator),
  whose E-FM drum voices, measured knob by knob, are the EFM machine (`hortator/`, `voices.c`). Hortator's workflow (probability, locks) is where THUMPKIN's step
  features come from.
* **Leo Kuroshita ([kurogedelic](https://github.com/kurogedelic)), Hügelton Instruments**, for
  [Felucca](https://github.com/hugelton/Felucca), which Hortator and FOMAJAM's platform both grew from, and whose
  DSP building blocks (`hortator/dsp.c`) are here.
* **wmk69**, for [MedievalSharp](https://github.com/google/fonts/tree/main/ofl/medievalsharp), which the screen's two fonts
  are made from (OFL-1.1).
* **Joakim Eriksson**, for [fm1-dock](https://github.com/joakimeriksson/fm1-dock), which loads it.

## Licences

THUMPKIN as a whole is **GPL-3.0-only** (the repository's `LICENSE`), as FOMAJAM and Hortator are. Parts of it
come under other licences, all compatible with that, and their texts are in `LICENSES/`:

| What | Licence | Text |
| --- | --- | --- |
| FOMAJAM's code (`main.c`, `engine.c`, `drums.c`, `fx.c`, `groove.h`, `themes.h`, `tables.h`, `gains.h`), foma's (`clock.inc`, parts of `platform.c`), Hortator's (`hortator/`) | GPL-3.0-only | `../../LICENSE` |
| The modelled voices: trommelsynthesizer (`drums.h`, the voice code in `drums.c`), altered | Zlib, Copyright (c) 2026 David Konsumer | `LICENSES/Zlib-poketrack.txt` |
| The fonts (in `art.h`, and `kitmaker/fonts.css`), made from MedievalSharp | OFL-1.1, Copyright (c) 2011 wmk69 | `LICENSES/OFL-1.1-MedievalSharp.txt` |
| THUMPKIN's own: `art.py` and its pictures, `platform.c`, `voices.c`, `fm1.h`, `thumpkit.py`, and the changes to the files above | GPL-3.0-only | `../../LICENSE` |

Taken from FOMAJAM at bf21d39 and from Hortator at 44c9ad4. Each changed file says at its top
what it came from and what changed (the synths, ROM machines, MIDI tracks, Big Screen and Bluetooth taken out;
probability, locks, presets and pads added).
