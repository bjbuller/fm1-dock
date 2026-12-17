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

## Sources and licences

* [FOMAJAM](https://github.com/konsumer/fomajam) (bf21d39), GPL-3.0-only: `main.c`, `engine.c`, `drums.c`, `drums.h`,
  `fx.c`, `groove.h`, `tables.h`, `gains.h`, `themes.h`; `clock.inc` and the drawing in `platform.c` from its
  foma platform (`platform/clock.c`, `platform/common.c`); `font1.h` is its Terminus fonts (OFL-1.1) at 1 bit a pixel.
  Synths, ROM machines, MIDI tracks, Big Screen and BT taken out; probability, locks, presets, pads added.
* [Hortator](https://github.com/DeadActive/hortator), GPL-3.0-only: `hortator/` (`dsp.c`, `dm_dsp.c`, `dm_kick.c`,
  `dm_snare.c`, `dm_metal.c`, `dm_bdefm.c`, `dm_efmn.c`, `dm_efmm.c`, `hx_tables.h` from its `tools/gen_tables.py`).
  Its Plaits ports are MIT (Emilie Gillet / Mutable Instruments): `hortator/MIT-Mutable-Instruments.txt`.
* The kit's recordings, CC0-1.0: [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums) (Versilian
  Studios and Karoryfer Samples, sticks) and [Swirly Drums](https://github.com/sfzinstruments/karoryfer.swirly-drums)
  (Karoryfer Samples, brushes).
* `platform.c`, `voices.c`, `fomakit.py`, `kit/` and the module's glue: GPL-3.0-only.
