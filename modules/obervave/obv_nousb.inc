/* SPDX-License-Identifier: GPL-3.0-only */
/* What OberVave 4.0 does over its own USB that a fm1-dock module cannot: the host owns USB and the flash. Copied by
 * take.py twice, as obervave/obv_mirror.h and obervave/obv_backup.h (obervave.c includes both): FM-1 Mirror (3.9,
 * screen_mirror) asks nothing and sends nothing here, the backup page (3.5) finds no OberVave to read (a module's
 * programs and patterns are in the host's banks: fm1-dock's own backup has them). */
#ifndef OBV_NOUSB
#define OBV_NOUSB
static int mirror_poll(void) { return 0; }
static int backup_poll(void) { return 0; }
#endif
