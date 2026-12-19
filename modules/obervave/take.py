#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""modules/obervave/obervave/ from OberVave's own tree (github.com/zvenson/obervave): its app and DSP
unchanged, but for one split: app_main's start becomes app_init(), the body of its forever loop
app_loop() (a do { } while (0), so a `continue` is still "the next pass"), its loop-wide variables
file-level statics; and two things for a module's RAM: its .pool arrays in .bss (a module's RAM is
one region, cleared by the host), the delay's length DLY_MAX settable (module.cfg); and for fm1-dock's PLAY
(hb_module.h "Keys and notes"), a key of the play layer asks the host for its note (keys_in). Its `#include "platform.c"` finds obervave/platform.c: fm1-dock's (obv_platform.inc
copied in, see there). Run it again on a new OberVave:
    modules/obervave/take.py ~/src/obervave        (OberVave 4.0, 230af04)
What 4.0 has that a module cannot (its radio, FM-1 Mirror, the backup page: OberVave's own USB and flash) stays out:
obv_nousb.inc, OBV_RADIO 0; and two things for the module's RAM, below (MEMORY's COPY, 1.4's settings)."""
import shutil
import sys
from pathlib import Path

src = Path(sys.argv[1]) / "firmware"
out = Path(__file__).resolve().parent / "obervave"
out.mkdir(exist_ok=True)
for f in ["src/obv_dsp.h", "src/obv_params.h", "src/obv_fx.h", "src/obv_engine.h", "src/obv_seq.h", "src/obv_patches.h",
          "src/obv_ui.h", "src/gfx.c", "src/cpu_meter.h", "src/obv_scale.h", "src/obv_net.h", "src/obv_link.h",
          "gen/felucca_font.h", "gen/obv_tables.h", "gen/obv_splash.h"]:
    shutil.copy(src / f, out / Path(f).name)
for f in ["LICENSE", "LICENSING.md"]:
    shutil.copy(src.parent / f, out / f)
POOL = ' __attribute__((section(".pool")))'
for f in ["obv_seq.h", "obv_fx.h", "obv_net.h", "gfx.c"]:
    t = (out / f).read_text()
    assert POOL in t, f
    t = t.replace(POOL, "")
    if f == "obv_fx.h":
        old = '#define DLY_MAX 32768u                          /* a side of the delay: 743 ms */'
        assert t.count(old) == 1
        t = t.replace(old, '#ifndef DLY_MAX                                  /* fm1-dock: settable (modules/obervave/take.py) */\n' + old + '\n#endif')
    (out / f).write_text(t)

s = (src / "src/obervave.c").read_text()


def sub(old, new):
    global s
    assert s.count(old) == 1, (old[:70], s.count(old))
    s = s.replace(old, new)


head = '''static void app_main(void)
{
    uint32_t k, i, t_led = 0, t_scope = 0, t_page = 0, t_hdr = 0, leds_q = 1;
    uint32_t swap_seen = 0, leds_prev = 0xFFFFFFFFu, glow = 0, glow_prev = 0xFFFFFFFFu, t_steps = 0, ticks_seen = 0;
'''
sub(head, '''/* fm1-dock: app_main's loop-wide variables, for app_init and app_loop (modules/obervave/take.py) */
static uint32_t k, i, t_led = 0, t_scope = 0, t_page = 0, t_hdr = 0, leds_q = 1;
static uint32_t swap_seen = 0, leds_prev = 0xFFFFFFFFu, glow = 0, glow_prev = 0xFFFFFFFFu, t_steps = 0, ticks_seen = 0;
static void app_init(void)                      /* fm1-dock: app_main up to its loop */
{
''')
sub('''    ui_splash();
    scope_state = 1;

    for (;;) {
''', '''    ui_splash();
    scope_state = 1;
}

static void app_loop(void)                      /* fm1-dock: a pass of app_main's loop, from the host's draw() */
{
    do {
''')
# the keys (keys_in): the play layer's note asked of the host (hb_key_note: TRANSPOSE, PLAY; HB_NO_NOTE: the key plays
# nothing, and its key up neither)
sub('''            else {
                midi_send(0x90u | MIDI_OUT_CH, held_key[k], KEY_VEL(k));''', '''            else {                          /* fm1-dock: the note asked of the host (TRANSPOSE, PLAY; take.py) */
                held_key[k] = (uint8_t)hb_key_note(H, held_key[k], k, KEY_VEL(k) ? (uint32_t)KEY_VEL(k) : 1u);
                if (held_key[k] == HB_NO_NOTE) continue;   /* (none: the key plays nothing, its key up neither) */
                midi_send(0x90u | MIDI_OUT_CH, held_key[k], KEY_VEL(k));''')
sub('''            else if (key_step[k] == 0u) {
                midi_send(0x80u | MIDI_OUT_CH, held_key[k], 0);''', '''            else if (key_step[k] == 0u) {
                if (held_key[k] == HB_NO_NOTE) continue;   /* fm1-dock (take.py) */
                midi_send(0x80u | MIDI_OUT_CH, held_key[k], 0);''')
# (4.0) no radio in a module (OBV_RADIO 0): GLO's pages end at SETUP (no NETWORK, as on the SMK-37), and SETUP's SYNC
# without LINK (AUTO, INT, USB, TRS)
sub("page == PG_SETUP && !BOARD_SMK37 ? PG_NET", "page == PG_SETUP && !BOARD_SMK37 && OBV_RADIO ? PG_NET")
sub("sync_set((set.sync_int % NSYNC + 1u) % NSYNC);", "sync_set((set.sync_int % NSYNC + 1u) % (NSYNC - !OBV_RADIO));   /* fm1-dock (take.py) */")
sub("sync_set((uint32_t)clampi((int32_t)(set.sync_int % NSYNC) + d, 0, NSYNC - 1));",
    "sync_set((uint32_t)clampi((int32_t)(set.sync_int % NSYNC) + d, 0, NSYNC - 1 - !OBV_RADIO));   /* fm1-dock (take.py) */")
sub("k[i].v = set.sync_int % NSYNC; k[i].max = NSYNC - 1; }", "k[i].v = set.sync_int % NSYNC; k[i].max = NSYNC - 1 - !OBV_RADIO; }")
# a module's RAM (272 KiB, with the delay at DLY_MAX): 4.0 is ~19 KB over 3.0, mostly MEMORY's clipboard (3.5, a
# pattern_t, 13 KB). Here COPY keeps the slot's number and PASTE reads that slot then (as LOAD does, into pat_q, free
# while no pattern waits: INIT's use too); the playing pattern with unsaved changes is saved first. And 1.4's settings
# (a set_v2_t, 2.5 KB, only read at boot: never on fm1-dock) in undo_pat, free until slot_lens_read
sub('''static pattern_t clip_pat __attribute__((section(".pool")));
''', '''static uint32_t clip_n;                         /* fm1-dock: COPY's slot (PASTE reads it then; take.py) */
''')
sub('''        if (n == set.pat) {                     /* (this one: as it is now, changes and all) */
            uint32_t t;
            clip_pat = pat;
            clip_snd.magic = PSN2_MAGIC;
            for (t = 0; t < NTRK; t++) { clip_snd.p[t] = live_p[t]; clip_snd.prog[t] = (uint8_t)trk_prog[t]; clip_snd.edited[t] = (uint8_t)trk_edited[t]; }
            mx_from_set(&clip_snd.mx);
        } else if (!used) { say("EMPTY: NOTHING TO COPY"); break; }
        else { pat_fetch(n, &clip_pat); clip_snd = psnd[n]; }
''', '''        if (n == set.pat && work_dirty()) { say("SAVE IT FIRST, THEN COPY"); break; }   /* fm1-dock (take.py) */
        if (!used) { say("EMPTY: NOTHING TO COPY"); break; }
        clip_n = n; clip_snd = psnd[n];
''')
sub('''        work_put(&clip_pat, &clip_snd);
''', '''        pat_fetch(clip_n, &pat_q);              /* fm1-dock: the copied slot, read now (take.py) */
        work_put(&pat_q, &clip_snd);
''')
sub('''            static set_v2_t old __attribute__((section(".pool")));
''', '''#define old (*(set_v2_t *)(void *)&undo_pat)    /* fm1-dock: 1.4's settings in undo_pat, free at boot (take.py) */
            _Static_assert(sizeof(set_v2_t) <= sizeof undo_pat, "set_v2_t");
''')
# the end of app_main's loop (the host's tests follow it, #ifdef OBV_HOST): a pass of app_loop's do { } while (0)
sub('''
        }
    }
}

#ifdef OBV_HOST
static void host_voices(void)''', '''
        }
    } while (0);
}

#ifdef OBV_HOST
static void host_voices(void)''')
s = s.replace(' __attribute__((section(".pool")))', "")
(out / "obervave.c").write_text("/* fm1-dock: OberVave's firmware/src/obervave.c, split by modules/obervave/take.py: do not edit */\n" + s)
shutil.copy(Path(__file__).resolve().parent / "obv_platform.inc", out / "platform.c")
for f in ["obv_mirror.h", "obv_backup.h"]:   # (4.0's FM-1 Mirror and backup page: USB the host owns, obv_nousb.inc)
    shutil.copy(Path(__file__).resolve().parent / "obv_nousb.inc", out / f)
print("obervave/: taken from", src.parent)
