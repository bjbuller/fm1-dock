# FOMADRUMS

A drum machine module for fm1-dock (FM-1 and SMK-37): FOMAJAM's sequencer and drum machines, with Hortator's
Plaits drum ports and E-FM voices, per-step probability, TUNE and DECAY locks, and a small acoustic kit.

* **Tracks:** 8, each one machine and voice: modelled 808, 909, SDS, CR-78 (FOMAJAM), MI (Plaits' BOOM PUNCH SNAP
  CRACK METAL HISS), EFM (the E-FM voices), and ACOUST, the kit pack's 12 one-shots: KICK SNARE XSTICK HITOM LOTOM
  CHAT OHAT RIDE CRASH1 (bright) CRASH2 (dark) BRUSH1 (light) BRUSH2 (smack). Velocity plays through.
* **Patterns:** 16 of 16 steps, accents, ratchets (2/3/4), per-step probability (100..13 %) and TUNE / DECAY locks
  (PATTERN, its LOCK page: SEL flips). Patterns 1-6 hold presets: HOUSE, BOOM BAP, ROCK, BREAK, TRAP, BOSSA.
* **Effects:** FOMAJAM's delay (32k samples), reverb, chorus, sidechain pump, filter and drive.
* **SMK-37 pads:** on PATTERN they add and remove the selected track's 16 steps (lit teal, the playhead amber).
  Elsewhere the bottom row plays tracks 1-8 with velocity and the top row selects a track. The host gives each pad
  three looks (dark, amber, teal; lavender while held), so the kit is colour-coded as amber = kick and toms,
  teal = the rest, and a pad blinks dark when its track plays.

The kit is the data pack FOMAKIT (`fomakit.bin`): `kit/fetch.sh` fetches its recordings and `fomakit.py kit/kit.txt
fomakit.bin` makes it; any CC0 or own .wav files can replace them (2 kits of up to 27). Without the pack the module
plays and ACOUST is hidden: the MACHINE knob goes from EFM back to 808, and a saved track that was on ACOUST plays the 909 instead (its steps kept). `tests/fomadrums_check.py` runs the module on a computer.

## Credits

FOMADRUMS is mostly other people's work, put together for fm1-dock. Thank you to all of them. GLOBAL's last tab,
ABOUT, shows these names on the instrument too.

* **David Konsumer ([konsumer](https://github.com/konsumer))**, for [FOMAJAM](https://github.com/konsumer/fomajam)
  and [foma](https://github.com/konsumer/foma). FOMADRUMS is FOMAJAM with its synths cut away: the sequencer, the
  ratchets and accents, the modelled 808, 909, SDS and CR-78 (his trommelsynthesizer, from
  [poketrack](https://github.com/konsumer/poketrack)), the effects, the themes, the screens and the SMK-37 layout
  are his. So are the drawing and clock code in `platform.c` and `clock.inc`, from foma.
* **DEADACTIVE ([DeadActive](https://github.com/DeadActive))**, for [Hortator](https://github.com/DeadActive/hortator),
  whose drum models are the MI and EFM machines (`hortator/`, `voices.c`): its integer ports of Plaits' drums and
  its E-FM voices, measured knob by knob. Hortator's workflow (probability, locks) is where FOMADRUMS's step
  features come from.
* **Leo Kuroshita ([kurogedelic](https://github.com/kurogedelic)), Hügelton Instruments**, for
  [Felucca](https://github.com/hugelton/Felucca), which Hortator and FOMAJAM's platform both grew from, and whose
  DSP building blocks (`hortator/dsp.c`) are here.
* **Émilie Gillet, Mutable Instruments**, for [Plaits](https://github.com/pichenettes/eurorack) and stmlib, whose
  analog and synthetic kick, snare and hi-hat algorithms Hortator ported (MIT).
* **Versilian Studios** and **Karoryfer Samples**, for [Virtuosity Drums](https://versilian-studios.com/virtuosity-drums/)
  (performed by Austin McMahon) and **Karoryfer Samples** for
  [Swirly Drums](https://github.com/sfzinstruments/karoryfer.swirly-drums), which gave the acoustic kit its ten
  stick hits and two brush hits. They are CC0, so no credit is required, and they get it anyway:
  `kit/ATTRIBUTION.txt` lists every file.
* **Dimitar Zhekov**, for the Terminus font the screen is drawn in (OFL-1.1).
* **Joakim Eriksson**, for [fm1-dock](https://github.com/joakimeriksson/fm1-dock), which loads it.

## Licences

FOMADRUMS as a whole is **GPL-3.0-only** (the repository's `LICENSE`), as FOMAJAM and Hortator are. Parts of it
come under other licences, all compatible with that, and their texts are in `LICENSES/`:

| What | Licence | Text |
| --- | --- | --- |
| FOMAJAM's code (`main.c`, `engine.c`, `drums.c`, `fx.c`, `groove.h`, `themes.h`, `tables.h`, `gains.h`), foma's (`clock.inc`, parts of `platform.c`), Hortator's (`hortator/`) | GPL-3.0-only | `../../LICENSE` |
| The modelled voices: trommelsynthesizer (`drums.h`, the voice code in `drums.c`), altered | Zlib, Copyright (c) 2026 David Konsumer | `LICENSES/Zlib-poketrack.txt` |
| Hortator's Plaits and stmlib ports (`hortator/dm_dsp.c`, `dm_kick.c`, `dm_snare.c`, `dm_metal.c`), notices kept in the files | MIT, Copyright 2012-2016 Emilie Gillet | `LICENSES/MIT-Mutable-Instruments.txt` |
| The Terminus font (`font1.h`, repacked from FOMAJAM's `felucca_font.h`) | OFL-1.1, Copyright (C) 2020 Dimitar Toshkov Zhekov | `LICENSES/OFL-1.1-Terminus.txt` |
| The kit's recordings (`fomakit.bin`, the data pack FOMAKIT) | CC0-1.0 | `LICENSES/CC0-1.0.txt`, `kit/ATTRIBUTION.txt` |
| FOMADRUMS's own: `platform.c`, `voices.c`, `fm1.h`, `fomakit.py`, `kit/`, and the changes to the files above | GPL-3.0-only | `../../LICENSE` |

Taken from FOMAJAM at bf21d39 and from Hortator at 44c9ad4. Each changed file says at its top
what it came from and what changed (the synths, ROM machines, MIDI tracks, Big Screen and Bluetooth taken out;
probability, locks, presets and pads added).
