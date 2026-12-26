# DRUMTONIC on fm1-dock: what it is, what differs

An **unofficial, unreleased test port** of [Drumtonic](https://github.com/fc79/drumtonic) by Federico Ciapi (fc79),
GPL-3.0-only, to a fm1-dock module. It is not his release, and problems with it are not his to answer. It is not to be
published or proposed upstream before he has been asked.

- **Taken from:** commit `082f49e2a919709864ea3c99e28e298a9254c25b` (2026-12-08), its FM-1 app.
- **How:** `take.py` copies his files into `drumtonic/` and makes every change to them there; run it on a newer Drumtonic to
  move to it (each edit checks that the text it changes is still there, once). Nothing in `drumtonic/` is edited by hand.
- **New files, kept apart from his:** `dt_platform.h` (the dock's panel, screen, second core), `dt_store.h` (saves),
  `dt_app.h` (the main loop), `dt_smk.h` (the SMK-37's controls), `drumtonic_module.c`.

## The same

The drum engine (`drum.c`), the factory kits and sounds, the sequencer (`seq_fm1.c`), motion, p-locks, conditions,
ratchets, LFOs, songs and undo. The pages and their look.

## Different

| | Drumtonic | here |
| --- | --- | --- |
| Reverb | CLASSIC, PLATE, HALL, ROOM, GATED; PRE DLY, MOD | CLASSIC, ROOM, GATED |
| Delay | up to 1.49 s, TAPE | up to 1 s (a longer time plays at half, as his does past 1.49 s), no TAPE |
| FX pages | REVERB, REVERB 2, DELAY, DELAY 2, MASTER, COMP | REVERB, DELAY, SENDS, MASTER, COMP |
| Saves | own flash sectors, also while playing | the dock's banks, once playing stops |
| Older saves, MIDI backup, crash screen | yes | no |
| Opening with the logo | yes | no (the logo is not under the GPL) |
| Fonts | 4 bits a pixel, eight sizes | 2 bits a pixel, cropped, six sizes |
| Sound out | 24 bits | 16 bits (the dock's) |
| SMK-37 | his own app: 8 channels, 16 steps | the FM-1 app with new pad, fader and button controls (`dt_smk.h`) |

No samples are in it, as in Drumtonic.

## Credits

Drumtonic (C) 2026 fc79 / Federico Ciapi, GPL-3.0-only; its effects derive from X0X / 9W9 by Charles Vestal (GPL-3.0); `gfx.c`
(C) 2026 Leo Kuroshita, Hügelton Instruments (GPL-3.0). Font: Saira Condensed, (C) 2016 The Saira Project Authors, SIL OFL 1.1.
See `drumtonic/LICENSE`, `drumtonic/LICENSING.md`, `drumtonic/SairaCondensed-OFL.txt`.
