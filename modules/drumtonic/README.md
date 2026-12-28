# DRUMTONIC

[Drumtonic](https://github.com/fc79/drumtonic) by Federico Ciapi (fc79), GPL-3.0-only, as a fm1-dock module: a drum machine of
ten synthesized drums and a 64-step sequencer. This is a **port by others, not the author's release**: what it changes is listed below, and
problems with it belong on fm1-dock, not with Drumtonic's author.

- **Taken from:** commit `082f49e2a919709864ea3c99e28e298a9254c25b` (2026-12-08), its FM-1 app.
- **How:** `take.py` copies Drumtonic's files into `drumtonic/` and makes every change to them there; run it on a newer Drumtonic to
  move to it (each edit checks that the text it changes is still there, once). Nothing in `drumtonic/` is edited by hand.
- **New files, kept apart from Drumtonic's:** `dt_platform.h` (the dock's panel, screen, second core), `dt_store.h` (saves),
  `dt_app.h` (the main loop), `dt_smk.h` (the SMK-37's controls), `drumtonic_module.c`.

## On the SMK-37

- **Pads:** the bottom row is BD SD CP CH OH LT MT HT; the top row is RS CY, five pads that roll a held drum (1/8 to 1/32) and FILL.
  With REC on, what is played lands in the pattern, layer over layer.
- **SEQ:** the pads are the 16 steps of the last drum played. KNOB BANK flips them between drums and steps.
- **Faders:** levels, in three banks (FADER BANK); a fader takes over once it passes the stored level.
- `<` `>`: the pattern. NOTE REPEAT: the LFO page. BT: SAVE (written once playing stops).

The pads show the drums' own colors on a host that has `pad_rgb`; on others, amber and teal.

## The same

The drum engine (`drum.c`), the factory kits and sounds, the sequencer (`seq_fm1.c`), motion, p-locks, conditions,
ratchets, LFOs, songs and undo. The pages and their look.

## Different

| | Drumtonic | here |
| --- | --- | --- |
| Reverb | CLASSIC, PLATE, HALL, ROOM, GATED; PRE DLY, MOD | CLASSIC, ROOM, GATED |
| Delay | up to 1.49 s, TAPE | up to 1 s (a longer time plays at half, as Drumtonic does past 1.49 s), no TAPE |
| FX pages | REVERB, REVERB 2, DELAY, DELAY 2, MASTER, COMP | REVERB, DELAY, SENDS, MASTER, COMP |
| Saves | own flash sectors, also while playing | the dock's banks, once playing stops |
| Older saves, MIDI backup, crash screen | yes | no |
| Opening with the logo | yes | no (the logo is not under the GPL) |
| Fonts | 4 bits a pixel, eight sizes | 2 bits a pixel, cropped, six sizes |
| Sound out | 24 bits | 16 bits (the dock's) |
| SMK-37 | an app of its own: 8 channels, 16 steps | the FM-1 app with new pad, fader and button controls (`dt_smk.h`) |

No samples are in it, as in Drumtonic.

## Credits

Drumtonic (C) 2026 fc79 / Federico Ciapi, GPL-3.0-only; its effects derive from X0X / 9W9 by Charles Vestal (GPL-3.0); `gfx.c`
(C) 2026 Leo Kuroshita, Hügelton Instruments (GPL-3.0). Font: Saira Condensed, (C) 2016 The Saira Project Authors, SIL OFL 1.1.
See `drumtonic/LICENSE`, `drumtonic/LICENSING.md`, `drumtonic/SairaCondensed-OFL.txt`.
