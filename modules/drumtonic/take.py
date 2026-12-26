#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""modules/drumtonic/drumtonic/ from Drumtonic's own tree (github.com/fc79/drumtonic, Federico Ciapi, GPL-3.0-only):
its FM-1 app (the 10 synthesized drums, the 64-step sequencer, motion, LFOs, songs, kits, undo, the screen), with what a
fm1-dock module needs changed. Its drum engine (drum.c), kits, sequencer and motion are taken unchanged.

Changed:
  platform   Dinghy's platform.c is dt_platform.h here (the host's panel, screen, MIDI, second core and banks);
             app_main is dt_app.h; out go its MIDI backup, the crash screen, the opening and its logo (not GPL), the
             host-test hooks, and the old save formats' way in (no older save can be in the dock)
  sound out  Q15 (the FM-1 app gives its codec 24 bits)
  effects    for a module's RAM and time: the reverb is CLASSIC, ROOM or GATED (no PLATE, no HALL), without PRE DLY and
             MOD; the delay is 1 s at most (1.49), without TAPE; FX's pages are REVERB, DELAY, SENDS, MASTER, COMP
  screen     drawn in strips of 74 rows at most, one a pass of the main loop (a pad waits less); the fonts packed
             (fonts(): cropped glyphs, 2 bits a pixel), the two biggest sizes replaced by the 59 px one
  saves      one record a bank (dt_store.h), written when nothing plays (the host's flash write stops the sound)
  SMK-37     the pads, faders, extra buttons and the keys' velocity: dt_smk.h; button names on the screen

    modules/drumtonic/take.py ~/src/drumtonic"""
import re
import shutil
import sys
from pathlib import Path

root = Path(sys.argv[1])
src = root / "firmware"
out = Path(__file__).resolve().parent / "drumtonic"
out.mkdir(exist_ok=True)
for f in out.iterdir():
    f.unlink()
for f in ["src/drumtonic.c", "src/drum.c", "src/drum.h", "src/kits.c", "src/seq_fm1.c", "src/seq_fm1.h", "src/motion.c",
          "src/motion.h", "src/lfo.c", "src/arr.c", "src/undo.c", "src/fx.c", "src/fx_rv.c", "src/fx_param.h", "src/perf.h",
          "src/app_fm1.c", "src/ui_fm1.c", "src/gfx.c", "gen/drum_tables.h", "gen/sound_lib.h"]:
    shutil.copy(src / f, out / Path(f).name)
for f in ["LICENSE", "LICENSING.md", "assets/fonts/SairaCondensed-OFL.txt"]:
    shutil.copy(root / f, out / Path(f).name)


def edit(name, pairs):
    t = (out / name).read_text()
    for p in pairs:
        old, new, n = (*p, 1)[:3]
        assert t.count(old) == n, (name, old[:90], t.count(old))
        t = t.replace(old, new)
    (out / name).write_text(t)


def cut(name, a, b, new=""):
    """from the first text a up to the next text b (kept)"""
    t = (out / name).read_text()
    assert t.count(a) == 1, (name, a[:90], t.count(a))
    i = t.index(a)
    j = t.index(b, i + len(a)) if b else len(t)
    (out / name).write_text(t[:i] + new + t[j:])


def mark(name):
    """GPL: a changed file says so"""
    t = (out / name).read_text()
    i = t.index("*/") + 2
    (out / name).write_text(t[:i] + "\n/* fm1-dock: changed from fc79's Drumtonic by modules/drumtonic/take.py (see there), 2026-12 */" + t[i:])


# ---- drumtonic.c: what the app is made of
cut("drumtonic.c", "#if BOARD_SMK37\n#define CV_MAX", '#include "platform.c"',
    "#define CV_MAX (240u * 74u)                     /* the tallest strip: the knobs' band (ui_fm1.c) */\n"
    "static void app_idle(void);\n#define APP_AUDIO_Q23 0\n")
edit("drumtonic.c", [('#include "platform.c"', '#include "../dt_platform.h"'),
                     ("static uint8_t hit_pre; ", "static uint8_t key_vel = 100;                   /* the velocity of the key going down (the SMK-37's; else 100) */\n"
                      "static uint8_t hit_pre; ")])
cut("drumtonic.c", "#define SPLASH_MS", "static void transport(int play)")

# ---- the effects
edit("fx.c", [("#define FX_DLEN 65536u                          /* the delay line: 1.49 s */",
               "#define FX_DLEN 44356u                          /* the delay line: 1 s and the 256 frames fx_apply_x keeps */"),
              ("fx.w = (int32_t)(((uint32_t)w + n) & (FX_DLEN - 1u));", "fx.w = (int32_t)(((uint32_t)w + n) % FX_DLEN);"),
              ("    i0 &= (int32_t)(FX_DLEN - 1u);\n    i1 = (i0 + 1) & (int32_t)(FX_DLEN - 1u);",
               "    if (i0 >= (int32_t)FX_DLEN) i0 = 0;         /* (rounded up to the end) */\n"
               "    i1 = i0 + 1 >= (int32_t)FX_DLEN ? 0 : i0 + 1;"),
              ("w = (w + 1) & (int32_t)(FX_DLEN - 1u);", "w = w + 1 >= (int32_t)FX_DLEN ? 0 : w + 1;"),
              ("fx_p.tape = x[FX_DL_TAPE] > 0u;", "fx_p.tape = 0;                              /* (no TAPE here) */"),
              ("fx_p.wear = fx_pot(x[FX_DL_TAPE]);", "fx_p.wear = 0.0f;"),
              ("const float wear = fx_p.wear,", "const float wear = 0.0f,"),
              ("    const int32_t tape = fx_p.tape;", "    const int32_t tape = 0;"),
              ("    memset(rv_pre, 0, sizeof rv_pre);\n", ""),
              ("    rv.pcur = rv_p.pre;\n", ""),
              # the second core may fail for good here (the host then holds it): its reverb block is made again on this one
              ("            (void)PF_WAIT(cpu2_wait(), PF_DLY, PF_RVW);\n",
               "            if (PF_WAIT(cpu2_wait(), PF_DLY, PF_RVW) != 0) { fx_c1_late(m); fx_rv_pend = (const uint8_t *)mot_kx + X_FX; }\n"),
              ("#include \"fx_rv.c\"", "static const uint8_t *volatile mot_kx;           /* (app_fm1.c) */\n#include \"fx_rv.c\"")])
edit("fx_param.h", [("enum { RV_CLASSIC, RV_PLATE, RV_HALL, RV_ROOM, RV_GATED, RV_NTYPE };", "enum { RV_CLASSIC, RV_ROOM, RV_GATED, RV_NTYPE };"),
                    ('{"CLASSIC", "PLATE", "HALL", "ROOM", "GATED"}', '{"CLASSIC", "ROOM", "GATED"}'),
                    ('[FX_RV_HPF] = {"HP IN"', '[FX_RV_HPF] = {"REV HP"'), ('[FX_DL_HPF] = {"HP IN"', '[FX_DL_HPF] = {"DLY HP"'),
                    ('{"TAPE", 127, 40, 0}', '{"TAPE", 127, 0, 0}')])
edit("fx_rv.c", [("#define RV_MEM 25600                            /* the types' memory, 16-bit words (51 KB) */",
                  "#define RV_MEM 9216                             /* the types' memory, 16-bit words (18 KB: CLASSIC takes 9076) */"),
                 ("static const int16_t RV_HALL_L[8] = {1009, 1301, 1663, 2029, 2459, 2953, 3407, 3967};   /* at 22.05 kHz: 46 .. 180 ms */\n", ""),
                 ("{1.0f, 0.6f, 0.53f, 0.57f, 0.5f}", "{1.0f, 0.57f, 0.5f}"),
                 ("static const int16_t RV_DIFH[4] = {105, 79, 281, 205};          /* ... at 22.05 kHz */\n", ""),
                 ("    rv_p.pre = (float)fx_get(x, FX_RV_PRE) * 44.1f;\n", ""),
                 ("    rv_p.mod = (float)fx_get(x, FX_RV_MOD) / 100.0f;\n", ""),
                 ("    fs = type == RV_HALL ? 22050.0f : FX_SR;\n    fc = (type == RV_HALL ? 1000.0f * fx_exp2(t * 3.2f) : 1500.0f * fx_exp2(t * 3.4f));   /* HALL 1 .. 9 kHz, else 1.5 .. 16 */\n    if (type != RV_PLATE) rv_p.damp",
                  "    fs = FX_SR;\n    fc = 1500.0f * fx_exp2(t * 3.4f);           /* 1.5 .. 16 kHz */\n    rv_p.damp"),
                 ("const int16_t *L = type == RV_ROOM ? RV_ROOM_L : type == RV_GATED ? RV_GATE_L : RV_HALL_L;", "const int16_t *L = type == RV_ROOM ? RV_ROOM_L : RV_GATE_L;"),
                 ("const int16_t *D = type == RV_HALL ? RV_DIFH : RV_DIF;", "const int16_t *D = RV_DIF;"),
                 ("float fs = rv.cur == RV_HALL ? 22050.0f : FX_SR,", "float fs = FX_SR,"),
                 ("pre_on = pt > 0.0f || rv.pcur > 0.0f;", "pre_on = 0;      /* (no PRE DLY here) */"),
                 ("const float szt = rv_p.size, md = rv_p.mod,", "const float szt = rv_p.size, md = 0.0f,"),
                 (" && (!pre_on || rv.pquiet >= RV_PRE_N)", ""),
                 ("if (!any) { rv.pcur = pt; rv.sz = szt; return; }", "if (!any) { rv.sz = szt; return; }"),
                 ("if (rv.cur != RV_CLASSIC && rv.cur != RV_PLATE) rv_gains", "if (rv.cur != RV_CLASSIC) rv_gains")])
cut("fx_rv.c", "    const float pt = fx_late", "    const int32_t want = rv_p.type")
edit("fx_rv.c", [("const int32_t want = rv_p.type, pre_on = 0;      /* (no PRE DLY here) */", "const int32_t want = rv_p.type;")])
cut("fx_rv.c", "#define RV_PRE_N 4416", "#define RV_MEM")
cut("fx_rv.c", "static int16_t rv_pre[RV_PRE_N]", "static volatile uint8_t rv_ready")
cut("fx_rv.c", "#define RV_PR (44100.0f", "static struct {                                 /* what the knobs mean for the reverb")
cut("fx_rv.c", "    case RV_PLATE:\n        rv_p.decay", "    case RV_ROOM: rv_p.t60")
cut("fx_rv.c", "    case RV_PLATE:\n        for (i = 0; i < 4; i++) { rv.dr[i]", "    default: {                                  /* the networks */")
cut("fx_rv.c", "/* one sample of PLATE */", "static void rv_gains(float sz)")
cut("fx_rv.c", "        k = rv_q(x, RV_S14);                    /* PRE DLY", "        if (rv.sz != szt) {")
cut("fx_rv.c", "        case RV_PLATE:\n            wr = rv_plate", "        default:                                /* ROOM, GATED */")

# ---- app_fm1.c: the app without its main loop, its flash and its tests
cut("app_fm1.c", "#ifdef DINGHY_HOST\n#define POOL\n", "/* ---- the settings */", "#define POOL\n\n")
cut("app_fm1.c", "static snd_blob_t snd_io POOL;", "static snd_hi_t *snd_hi_io(void);")
cut("app_fm1.c", "static int snd_save(void)\n", "/* ---- each pattern's kit (2026-11-12)",
    "static int snd_save(void);                      /* (dt_store.h: written once nothing plays) */\nstatic void snd_load(void);\n")
cut("app_fm1.c", "static void lib_load(void) ", "/* ---- the patterns, their lanes, LFOs", "\n")
edit("app_fm1.c", [("static uint8_t lib_save_req;\n", "static uint8_t lib_save_req;\nstatic void lib_load(void);                     /* (dt_store.h) */\nstatic int lib_write(void);\n")])
cut("app_fm1.c", "static int song_save(void) {", "static void song_empty(void)", "static int song_save(void);                     /* (dt_store.h) */\nstatic int song_read(void);                     /* the saved record into song_io: its length, 0 none */\n\n")
edit("app_fm1.c", [("    static uint8_t old[8][8][16];               /* Drumtonic 0.0: blob 1, 8 patterns x 8 channels x 16 steps */\n    uint32_t n = (uint32_t)song_read(), p, c, s;\n",
                    "    uint32_t n = (uint32_t)song_read();\n"),
                   # a save's bytes: in the screen's canvas, which nothing needs between two strips
                   ("static union { uint8_t song[SONG_MAX];", "typedef union { uint8_t song[SONG_MAX];"),
                   ("uint64_t align; } io_buf;", "uint64_t align; } io_buf_t;\n#define io_buf (*(io_buf_t *)(void *)cv_px)"),
                   ("_Static_assert(sizeof io_buf >= sizeof(lib_blob_t)", "_Static_assert(sizeof cv_px >= sizeof(io_buf_t), \"a save's bytes do not fit the canvas\");\n_Static_assert(sizeof io_buf >= sizeof(lib_blob_t)")])
cut("app_fm1.c", "    if (!blob_load(1, old, sizeof old)) {", "    demo_song();\n}")
cut("app_fm1.c", "#define SETS_N (sizeof set", "static int save_all(void)", "#include \"../dt_store.h\"\n")
edit("app_fm1.c", [("        if (sets_save()) return -1;\n", ""),  # (snd_write wrote them: one record)
                   ("if (snd_save() || song_save()) {", "if (snd_write() || song_save()) {")])
edit("app_fm1.c", [('#include "backup.c"                             /* the saves over MIDI: a backup on a computer, a restore from it */\n', "")])
cut("app_fm1.c", "#ifdef DINGHY_HOST\nstatic uint32_t host_num", "/* the processor, for platform.c at power-on")
cut("app_fm1.c", "/* the processor, for platform.c at power-on", "/* MIDI out, from the main loop")
cut("app_fm1.c", "static void save_idle(void)", None, '#include "../dt_smk.h"                           /* the SMK-37\'s pads, faders, buttons */\n#include "../dt_app.h"                           /* the main loop, a pass at a time */\n')

# ---- the undo: two states kept, one more to work in
# ---- ui_fm1.c
edit("ui_fm1.c", [('#include "saira_font.h"\n', ""),
                  ("#define LIST_STRIP (BOT_Y / 2)", "#define LIST_STRIP (BOT_Y / 3)                  /* (fm1-dock: three strips) */\n#define MID_S (MID_H / 2)                       /* (the middle band: two strips, a pass each) */"),
                  ("static void bk_yes(void);                       /* (backup.c: YES to REPLACE ALL SAVES?) */\n", ""),
                  ("    case A_RESTORE: bk_yes(); break;\n", ""),
                  # REC's whites and the black keys: the key's velocity
                  ("if (w < DRUM_NCH) hit(w, 100, 0, 0);", "if (w < DRUM_NCH) hit(w, key_vel, 0, 0);"),
                  ("if (!seq.run || rec) hit(b, 100, 0, 0);", "if (!seq.run || rec) hit(b, key_vel, 0, 0);"),
                  ("            live_took[i] = live_did[i];\n", "            live_took[i] = live_did[i];\n            key_vel = dt_kvel[i] ? dt_kvel[i] : 100u;\n"),
                  # note repeat: the pads held with a roll pad (dt_smk.h)
                  ("static void nr_keys(void) ", "static uint32_t smk_roll(void);                  /* (dt_smk.h: the channels its roll pads repeat) */\nstatic void nr_keys(void) "),
                  ("if (ui.keys >> BLACK[k] & 1u) m |= 1u << k;\n    for (k", "if (ui.keys >> BLACK[k] & 1u) m |= 1u << k;\n    m |= smk_roll();\n    for (k"),
                  # the effects' pages
                  ("#define NFXB 6u ", "#define NFXB 5u "),
                  ("#define B_REV2 1u                               /* REVERB and REVERB 2 (0, 1): TYPE on ALGORITHM, its name large */",
                   "#define B_REV2 0u                               /* REVERB (0): TYPE on ALGORITHM, its name large */"),
                  ("#define B_COMP 5u", "#define B_COMP 4u"), ("#define B_MASTER 4u", "#define B_MASTER 3u"),
                  ("FXP(FX_RV_DECAY), FXP(FX_RV_PRE), FXP(FX_RV_SIZE), FXP(FX_RV_TONE)", "FXP(FX_RV_DECAY), FXP(FX_RV_SIZE), FXP(FX_RV_TONE), FXP(FX_RV_WIDTH)"),
                  ('    {"REVERB 2", {FXP(FX_RV_HPF), FXP(FX_RV_MOD), FXP(FX_RV_WIDTH), NOK}},\n', ""),
                  ("FXP(FX_DL_TIME), FXP(FX_DL_FDBK), FXP(FX_DL_TONE), FXP(FX_DL_TAPE)", "FXP(FX_DL_TIME), FXP(FX_DL_FDBK), FXP(FX_DL_TONE), FXP(FX_DL_PING)"),
                  ('{"DELAY 2", {FXP(FX_DL_HPF), FXP(FX_DL_PING), FXP(FX_DL_REV), FXP(FX_DL_BITS)}}', '{"SENDS", {FXP(FX_RV_HPF), FXP(FX_DL_HPF), FXP(FX_DL_REV), FXP(FX_DL_BITS)}}'),
                  # saves wait for silence
                  ('        say("SAVING...");\n        break;\n    case BTN_ARP:', '        say(seq.run ? "SAVES WHEN YOU STOP" : "SAVING...");\n        break;\n    case BTN_ARP:'),
                  # the big bubble: one size
                  ("static const felucca_font_t *huge_f(char c) { return c >= '@' ? &FONT_HUGEL : &FONT_HUGE; }   /* (88 px in two halves) */\n", ""),
                  ("    txc(120, 9, &FONT_BIG, ui.big_l1,", "    txc(120, 8, &FONT_P, ui.big_l1,"),
                  ("    txc(120, 67, &FONT_BIG, ui.big_l2,", "    txc(120, 66, &FONT_P, ui.big_l2,"),
                  ("txc(120, 23, &FONT_BIG, s,", "txc(120, 22, &FONT_P, s,", 2)])
cut("ui_fm1.c", "static int32_t huge_w(const char *s)", "static uint32_t big_bubble(void)")
cut("ui_fm1.c", "    if ((w = huge_w(s)) <= 224) {", "    bar_draw(20, 110, 200, 6, 4, r);\n}", "    txc(120, 40, &FONT_P, s, B_TXT, B_ACT);\n")
edit("ui_fm1.c", [("    int32_t w, x;\n    box(2, 0, 236, MID_C, B_TXT);", "    int32_t w;\n    box(2, 0, 236, MID_C, B_TXT);"),
                  # SETTINGS: the cores that run, whose machine this is
                  ("                p = cat(catn(p, (int32_t)cpu_cores()), \"x\");\n                catn(p, (int32_t)cpu_mhz());\n",
                   "                cat(catn(p, (int32_t)cpu_cores()), cpu_cores() > 1u ? \" CORES\" : \" CORE\");\n"),
                  ("    for (half = 0; half < 2u; half++) {\n        cv_begin(240, LIST_STRIP, B_BG);\n        cv_oy = -(int32_t)(half * LIST_STRIP);\n        for (k = 0; k < NROW",
                   "    for (half = 0; half < 3u; half++) {\n        cv_begin(240, LIST_STRIP, B_BG);\n        cv_oy = -(int32_t)(half * LIST_STRIP);\n        for (k = 0; k < NROW"),
                  ("    for (half = 0; half < 2u; half++) {         /* two strips */\n        cv_begin(240, LIST_STRIP", "    for (half = 0; half < 3u; half++) {         /* three strips */\n        cv_begin(240, LIST_STRIP", 2)])
cut("ui_fm1.c", "        {                                       /* the supplies as set at power-on", "        cv_oy = 0;",
    "        {                                       /* (fm1-dock: in the supplies' place, whose it is) */\n"
    "            int32_t y = 2 + (int32_t)NROW * 29;\n"
    "            box(2, y, 236, 27, B_BOX);\n"
    "            tx(12, y + 5, &FONT_LB, \"BY FC79 (FEDERICO CIAPI), GPL-3.0\", B_SEC, B_BOX);\n        }\n")
# the middle band in two strips
edit("ui_fm1.c", [("static void draw_mid(uint32_t meters_only) ", "static void draw_mid(uint32_t half) "),
                  ("     /* meters_only: send just the meters' rows (LIVE 70.., MIX ..109) */", "     /* fm1-dock: half 0 the upper MID_S rows, 1 the lower ones */"),
                  ("    cv_begin(240, MID_H, B_BG);\n", "    cv_begin(240, MID_S, B_BG);\n    cv_oy = -(int32_t)(half * MID_S);\n"),
                  ("if (big_bubble()) { draw_big_bubble(); meters_only = 0; }", "if (big_bubble()) draw_big_bubble();"),
                  ("if (bk) { draw_bubble(bk); meters_only = 0; }", "if (bk) draw_bubble(bk);")])
cut("ui_fm1.c", "    if (meters_only && !ui.help && !ui.ask && ui.view == V_LIVE) cv_blit_from", "}\nstatic uint32_t mid_hash", "    cv_oy = 0;\n    cv_blit(0, MID_Y + half * MID_S);\n")
# no opening; ui_draw: a strip a pass
cut("ui_fm1.c", "/* ---- the opening (mockup 1e", "static void ui_draw(void)")
cut("ui_fm1.c", "static void ui_draw(void)", "/* ---- the LEDs */", """static uint8_t mid_half;                        /* the middle band's lower strip still to draw */
static void ui_draw(void)                       /* fm1-dock: one strip a pass, so the panel is read between them */
{
    uint32_t h;
    meters_tick();                              /* (every page: none shows an old peak when it opens) */
    if (mid_half) { mid_half = 0; if (!list_full()) { draw_mid(1); return; } }
    if ((h = top_hash()) != ui.h_top) { ui.h_top = h; draw_top(); return; }
    if ((h = bot_hash()) != ui.h_bot) { ui.h_bot = h; draw_bot(); return; }
    h = mid_hash(0);                            /* a change: at once; the meters alone: 25 frames a second at most */
    if (h != ui.h_mid || (mid_hash(1) != ui.h_midm && fm1_ms - ui.mid_t >= 40u)) {
        const uint32_t low = h == ui.h_mid && ui.view == V_LIVE;   /* (LIVE's meters: all in the lower strip) */
        ui.h_mid = h; ui.h_midm = mid_hash(1); ui.mid_t = fm1_ms;
        draw_mid(low);
        mid_half = !low && !list_full();
    }
}

""")
cut("ui_fm1.c", "/* ---- the crash screen (platform.c fm1_fault)", None)
# the buttons' names as printed on the SMK-37 (dt_platform.h NM)
edit("ui_fm1.c", [('say("HOLD LFO, TURN A KNOB")', 'say(NM("HOLD LFO, TURN A KNOB", "NOTE REPEAT + KNOB"))'),
                  ('"EMPTY: HOLD LFO, TURN A KNOB"', 'NM("EMPTY: HOLD LFO, TURN A KNOB", "EMPTY: NOTE REPEAT + KNOB")'),
                  ('"EMPTY KIT: GLO + KEY SAVES"', 'NM("EMPTY KIT: GLO + KEY SAVES", "EMPTY: GLOBE+KEY SAVES")'),
                  ('"PAST THE LENGTH (PRESETS)"', 'NM("PAST THE LENGTH (PRESETS)", "PAST THE LENGTH (K4)")'),
                  ('"SEL ON A ROW: PLAY FROM IT"', 'NM("SEL ON A ROW: PLAY FROM IT", "SCALE ON A ROW PLAYS IT")'),
                  ('"SEL: FROM THE CHAIN"', 'NM("SEL: FROM THE CHAIN", "SCALE: FROM THE CHAIN")'),
                  ('txc(64, 46, &FONT_ST, "HOME"', 'txc(64, 46, &FONT_ST, NM("HOME", "PATCH")'),
                  ('txc(176, 46, &FONT_ST, "SEL"', 'txc(176, 46, &FONT_ST, NM("SEL", "SCALE")'),
                  ('"DRY/WET (ALGORITHM)"', 'NM("DRY/WET (ALGORITHM)", "DRY/WET (K3)")'),
                  ('"SC HPF (PRESETS)"', 'NM("SC HPF (PRESETS)", "SC HPF (K4)")'),
                  ('&FONT_LB, "ALGORITHM", B_SEC', '&FONT_LB, NM("ALGORITHM", "TYPE: K3"), B_SEC'),
                  ('{"SELECT", "PICK AN LFO"}', '{NM("SELECT", "K2"), "PICK AN LFO"}'),
                  ('(grow_t){"SENDS", "EDIT, MIX"}', '(grow_t){"SENDS", NM("EDIT, MIX", "PARA, MIX")}'),
                  ('(grow_t){"EDIT, FX", up', '(grow_t){NM("EDIT, FX", "PARA, FX"), up'),
                  ('(grow_t){"HOME", up', '(grow_t){NM("HOME", "PATCH"), up'),
                  ('(grow_t){"SEL", "SAVE"}', '(grow_t){NM("SEL", "SCALE"), "SAVE"}'),
                  ('(grow_t){"SEL", "INSERT"}', '(grow_t){NM("SEL", "SCALE"), "INSERT"}', 2)])

# ---- gfx.c: the canvas, on packed fonts
edit("gfx.c", [('#include "felucca_font.h"\n', '#include "dt_font.h"                            /* (take.py fonts()) */\n'),
               ("    const uint16_t *off;       /* byte offset of each glyph */\n    const uint8_t *data;\n",
                "    const uint16_t *off;       /* byte offset of each glyph */\n    const uint8_t (*box)[4];   /* fm1-dock: what is drawn of it: x, y, width, height */\n    const uint8_t *data;       /* fm1-dock: 2 bits a pixel, left first, a row in whole bytes */\n")])
cut("gfx.c", "#ifdef DINGHY_HOST\nstatic uint16_t cv_px", "static uint32_t cv_w", "static uint16_t cv_px[CV_MAX] __attribute__((aligned(8)));   /* (a save's bytes too: app_fm1.c) */\n")
cut("gfx.c", "/* text, alpha-blended onto black", "static int32_t text_w(", """/* fm1-dock: glyph gi of f at x, y in the four shades of ramp (0: not drawn) */
static void glyph_draw(const felucca_font_t *f, uint32_t gi, int32_t x, int32_t y, const uint16_t *ramp)
{
    const uint8_t *b = f->box[gi], *gd = f->data + f->off[gi];
    uint32_t gx, gy, w = b[2], bpr = (w + 3u) / 4u, v;
    x += (int32_t)b[0] - f->pad;
    y += (int32_t)b[1];
    if (y + cv_oy >= (int32_t)cv_h || y + (int32_t)b[3] + cv_oy <= 0) return;   /* (all of it in another strip) */
    for (gy = 0; gy < b[3]; gy++, gd += bpr)
        for (gx = 0; gx < w; gx++)
            if ((v = gd[gx >> 2] >> (6u - 2u * (gx & 3u)) & 3u) != 0) cv_pset(x + (int32_t)gx, y + (int32_t)gy, ramp[v]);
}

""")
cut("gfx.c", "/* one-shot: text in a box", None)
t = (out / "ui_fm1.c").read_text()
a = t.index("    uint16_t ramp[16];\n    int32_t a, r0 = bg >> 11")
b = t.index("    return x;\n}\nstatic void txr(")
t = t[:a] + """    uint16_t ramp[4];
    int32_t a, r0 = bg >> 11, g0 = bg >> 5 & 63, b0 = bg & 31, r1 = c >> 11, g1 = c >> 5 & 63, b1 = c & 31;
    for (a = 0; a < 4; a++)
        ramp[a] = (uint16_t)(((r0 + (r1 - r0) * a / 3) << 11) | ((g0 + (g1 - g0) * a / 3) << 5) | (b0 + (b1 - b0) * a / 3));
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s);
        glyph_draw(f, gi, x, y, ramp);
        x += f->adv[gi];
    }
""" + t[b:]
(out / "ui_fm1.c").write_text(t)


def fonts():
    t = (src / "gen" / "saira_font.h").read_text()
    o = ["/* generated by modules/drumtonic/take.py from Drumtonic's gen/saira_font.h (tools/gen_saira.py): Saira Condensed",
         " * (Copyright 2016 The Saira Project Authors, SIL OFL 1.1, SairaCondensed-OFL.txt), each glyph cropped, 2 bits a pixel */", ""]

    def arr(n):
        m = re.search(r"static const uint\d+_t " + n + r"\[\d*\] = \{(.*?)\};", t, re.S)
        return [int(v, 0) for v in re.findall(r"0x[0-9a-fA-F]+|\d+", m.group(1))]

    def put(ty, n, v, dim=""):
        o.append(f"static const {ty} {n}[{len(v)}]{dim} = {{")
        for i in range(0, len(v), 24):
            o.append("    " + ", ".join(str(x) for x in v[i:i + 24]) + ",")
        o.append("};")
    total = 0
    for name in ["LB", "SB", "ST", "V", "V20", "P"]:
        m = re.search(r"FONT_" + name + r" = \{ (\d+), (\d+), (\d+), (\d+),", t)
        h, pad, first, last = map(int, m.groups())
        adv, bw, off, data = (arr(f"FONT_{name}_{k}") for k in ("ADV", "BW", "OFF", "DATA"))
        no, boxes, nd = [], [], []
        for g in range(last - first + 1):
            w, bpr = bw[g], (bw[g] + 1) // 2
            px = [[(data[off[g] + y * bpr + x // 2] >> (0 if x & 1 else 4) & 15) for x in range(w)] for y in range(h)]
            px = [[(v * 3 + 7) // 15 for v in r] for r in px]
            ys = [y for y in range(h) if any(px[y])]
            xs = [x for x in range(w) if any(r[x] for r in px)]
            no.append(len(nd))
            if not ys:
                boxes.append("{0, 0, 0, 0}")
                continue
            x0, x1, y0, y1 = xs[0], xs[-1] + 1, ys[0], ys[-1] + 1
            boxes.append(f"{{{x0}, {y0}, {x1 - x0}, {y1 - y0}}}")
            for y in range(y0, y1):
                r = px[y][x0:x1] + [0, 0, 0]
                nd += [r[i] << 6 | r[i + 1] << 4 | r[i + 2] << 2 | r[i + 3] for i in range(0, x1 - x0, 4)]
        assert len(nd) < 65536
        total += len(nd) + 9 * len(no)
        put("uint8_t", f"FONT_{name}_DATA", nd)
        put("uint8_t", f"FONT_{name}_ADV", adv)
        put("uint8_t", f"FONT_{name}_BW", bw)
        put("uint16_t", f"FONT_{name}_OFF", no)
        put("uint8_t", f"FONT_{name}_BOX", boxes, "[4]")
        o.append(f"static const felucca_font_t FONT_{name} = {{ {h}, {pad}, {first}, {last}, FONT_{name}_ADV, FONT_{name}_BW, "
                 f"FONT_{name}_OFF, FONT_{name}_BOX, FONT_{name}_DATA }};")
    (out / "dt_font.h").write_text("\n".join(o) + "\n")
    print(f"fonts: {total} bytes")


fonts()
for f in ["drumtonic.c", "fx.c", "fx_rv.c", "fx_param.h", "app_fm1.c", "ui_fm1.c", "gfx.c"]:
    mark(f)
