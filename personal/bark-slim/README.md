# BARK EP slim (personal build)

Aaron Reichow's [BARK EP](https://github.com/areichow/bark-ep) (GPL-3.0) as an fm1-dock module, with the OHCD and
BHLUE drive types and the INFINITE reverb left out, so that it fits in the SMK-37's 288 KiB Area 1 beside BLUETOOTH (44 KiB): 244 KiB or less.

- Drives kept: FDRV (amp style), KHLON (transparent), TSH8 (mid push).
- Presets moved: OHCD to TSH8 (F11 RESO SWEEP, F28 WURLI SWP, U05 LO-FI); BHLUE to FDRV (F09 70S PHASER,
  F26 200A PHASE, U06 HARD TREM). A saved sound on OHCD or BHLUE plays FDRV.
- Reverb: HALL and PLATE kept; INFINITE left out (REV_SLIM). U04 DREAM PAD moved from INFINITE to HALL; a saved
  sound on INFINITE plays HALL. The drives alone (DRV_SLIM) came to 250,744 B on JieLi, 888 B too big.
- Same module name (BARK-EP): deploying it replaces the full one.
- Install order: BARK EP first, then BLUETOOTH, so both land in Area 1.

`build.sh` builds the pinned bark-ep commit as is and with `bark-slim.patch`; CI (`bark-slim.yml`) prints both sizes.
