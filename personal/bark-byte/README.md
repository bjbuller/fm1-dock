# BARK BYTE (personal build)

Bark Byte is [BARK EP](https://github.com/areichow/bark-ep) by Aaron Reichow (GPL-3.0), slimmed as an fm1-dock module
so that it fits in the SMK-37's 288 KiB Area 1 beside BLUETOOTH (44 KiB): 244 KiB or less. All of its sound is
Aaron's BARK EP; only features were left out.

- Drives kept: FDRV (amp style), KHLON (transparent), TSH8 (mid push). OHCD and BHLUE left out (DRV_SLIM).
- Reverb: HALL and PLATE kept; INFINITE left out (REV_SLIM). A saved sound on INFINITE plays HALL.
- Presets moved: OHCD to TSH8 (F11 RESO SWEEP, F28 WURLI SWP, U05 LO-FI); BHLUE to FDRV (F09 70S PHASER,
  F26 200A PHASE, U06 HARD TREM); U04 DREAM PAD from INFINITE to HALL. A saved sound on OHCD or BHLUE plays FDRV.
- Name: module BARK-BYTE, BARK BYTE on the screen (BARK_BYTE; formerly Bark Bite). It is a module of its own, beside
  BARK-EP and BARK-BITE rather than in their place: remove those to free their room.
- SMK-37 controls (dock/bark_byte_smk.h): faders bank A = TONE BARK BELL HAMMER (the first VOICE page), FADER BANK
  = bank B (the four PERFORM knobs, its light on), soft takeover; mod wheel = DRIVE AMOUNT on top of the sound's own
  (a drive that was off comes on, and goes off again at rest); < > = previous / next page. CC 70..73 and CC 1 no
  longer reach BARK's CC map (FILTER TYPE, RESO, LFO, REVERB SIZE by CC).
- Main page (BARK BYTE): TYPE, RESPONSE, TOUCH, KEY VEL; the VOICE velocity page (VOICE 3/3) is gone.
- Knob and button names: on an SMK-37 (the host says so at start) the hints and cards say K5..K8 and the SMK-37's
  buttons (SCALE, PARA, CHORD, NOTE REPEAT, BT, PATCH); on an FM-1 they stay K1..K4 and its own.
- Install order: Bark Byte first, then BLUETOOTH, so both land in Area 1.

`build.sh` builds the pinned BARK EP commit as is and with `bark-byte.patch`; CI (`bark-byte.yml`) prints both sizes.
