/* SPDX-License-Identifier: GPL-3.0-only */
/* fm1-dock: changed from fc79's Drumtonic by modules/drumtonic/take.py (see there), 2026-12 */
/* Drumtonic's app on the FM-1 (drumtonic.c includes it), with its interface (ui_fm1.c): 32 patterns of up
 * to 64 steps (seq_fm1.c), knob motion, p-locks and step conditions (motion.c), 8 LFOs a pattern (lfo.c), the
 * reverb, the delay and the master (fx.c), 8 kits, a sound library (64 of the user's in slots 0 and 1).
 *
 * What is kept, where (store.h's FM-1 sectors; other FM-1 firmwares share them, a save overwrites what they kept):
 *   settings      0xFC000      the kit, tempo, pattern, channel, clock (SAVE, only if they changed)
 *   blob 0        0xF4000      the sound playing (the kit, the sends, the effects) and the 8 kits (SAVE, a kit saved)
 *   blobs 1..5    0xF5000..    the patterns, their lanes and their LFOs (SAVE)
 * Drumtonic 0.0's kit and 8 x 16-step patterns load into this format the first time. */
#include "motion.h"
#include "fx_param.h"
#define POOL

/* ---- the settings */
#define SET_FMT 0xD3u                           /* (0xD2: 8 channels, before MT and HT) */
static struct { uint8_t fmt, kit, bpm, pat, ch, ext, cpu_mode, rec_free; } set = {SET_FMT, 0, 120, 0, 0, 0, 0, 0};   /* (cpu_mode:
                                                 * SETTINGS > CPU MODE until 2026-11-12, now ignored: 2 x 320 MHz always;
                                                 * rec_free: SETTINGS > REC, 0 GRID, 1 FREE: a hit by hand recorded with
                                                 * its micro timing; a spare byte before, 0 in older saves) */
static uint8_t set_saved[sizeof set];           /* the settings as in the flash: SAVE writes them only if they differ */

/* ---- the sound: the kit (drumtonic.c's kit) and kitx, the sends and the effects; the 8 kits */
#define NKIT 16u                                /* the kits: 1..8 in blob 0 (as before 2026-11-16, so an older
                                                 * Drumtonic still finds them), 9..16 in slot 2 (snd_hi_t) */
#define NKIT1 8u
enum { X_SEND = 0, X_FX = 2 * DRUM_NCH, SND_NX = 64 };   /* kitx: the sends (channel c: 2c reverb, 2c + 1 delay), FX_P from X_FX */
typedef struct { drum_kit_t k; uint8_t x[SND_NX]; } snd_t;
#define SND_FMT 0x33444E53u                     /* "SND3": 10 channels */
typedef struct { uint32_t fmt; snd_t cur, kits[NKIT1]; uint8_t used, kc, rsv[2]; } snd_blob_t;   /* 3176 B (kc: cur's kit + 1,
                                                 * 0 not known: until 2026-11-12, the settings' kit) */
#define SND_FMT2 0x32444E53u                    /* "SND2": 8 channels, before MT and HT (kitx: the effects from 16) */
typedef struct { uint32_t fmt; struct { drum_kit8_t k; uint8_t x[SND_NX]; } cur, kits[NKIT1]; uint8_t used, rsv[3]; } snd2_blob_t;
#define SND_FMT_HI 0x32544B53u                  /* "SKT2": kits 9..16 */
#define SND_HI_SLOT 2u                          /* (0x9F000: the library's slots 0 and 1 before it; blobs 6 and 7, 0xFA000,
                                                 * hold M-VAVE's own data and stay untouched) */
typedef struct { uint32_t fmt; snd_t kits[NKIT - NKIT1]; uint8_t used, rsv[3]; } snd_hi_t;   /* 2824 B: one sector */
_Static_assert(X_FX + FX_NP <= SND_NX, "kitx: the sends and the effects do not fit");
static uint8_t kitx[SND_NX];
static snd_t kits[NKIT];
static uint16_t kits_used;                      /* (bit k: kit k + 1 holds a sound) */
static uint8_t kit_cur, snd_kc;
static snd_hi_t *snd_hi_io(void);               /* (kits 9..16's bytes: song_io's, below)*/
static uint8_t *io_scratch(void);               /* (io_buf, below, as scratch for what never meets another save or
                                                 * load: snd_load's old formats, lib_load's other copy, mot_copy's lanes,
                                                 * the settings' record in sets_save / sets_load) */

static void mot_kit_changed(uint32_t ch);
static void mot_all_changed(void);
#include "fx.c"

static void snd_x_defaults(uint8_t *x)
{
    uint32_t i;
    memset(x, 0, SND_NX);
    for (i = 0; i < FX_NP; i++) fx_set(x + X_FX, i, FX_P[i].def);
}
static void sound_apply(void) { mot_all_changed(); fx_apply(); }

/* 8 channels (the factory kits, what was saved before MT and HT) -> 10: MT and HT made from LT (channel 6), higher,
 * shorter and to the right; RS and CY after them */
static void kit_from8(drum_kit_t *d, const drum_kit8_t *s)
{
    uint32_t c, t;
    memcpy(d->name, s->name, sizeof d->name);
    for (c = 0; c < 8u; c++) {
        memcpy(d->ch[c < 6u ? c : c + 2u], s->ch[c], 4);
        d->pat[c < 6u ? c : c + 2u] = s->pat[c];
    }
    for (t = 1; t <= 2u; t++) {
        drum_patch_t *p = &d->pat[5u + t];
        uint32_t f = s->pat[5].p[P_FREQ] + 6u * t, pan = s->pat[5].p[P_PAN] + 18u * t;
        *p = s->pat[5];
        p->p[P_FREQ] = (uint8_t)(f > 127u ? 127u : f);   /* (+6: ~4.5 semitones a tom) */
        p->p[P_ODEC] = (uint8_t)(p->p[P_ODEC] > 4u * t ? p->p[P_ODEC] - 4u * t : 0u);
        p->p[P_NDEC] = (uint8_t)(p->p[P_NDEC] > 4u * t ? p->p[P_NDEC] - 4u * t : 0u);
        p->p[P_PAN] = (uint8_t)(pan > 127u ? 127u : pan);
        memcpy(d->ch[5u + t], t == 1u ? "MT" : "HT", 3);
    }
    for (c = 8; c < DRUM_NCH; c++)              /* (INDUSTR's metal was "MT") */
        if (d->ch[c][0] == 'M' && d->ch[c][1] == 'T' && !d->ch[c][2]) d->ch[c][1] = 'E';
}
static void x_from8(uint8_t *x)                 /* kitx: the sends of 8 channels and the effects at 16 -> 10 and X_FX */
{
    uint8_t o[SND_NX];
    uint32_t c;
    memcpy(o, x, SND_NX);
    memset(x, 0, SND_NX);
    for (c = 0; c < 8u; c++) { x[X_SEND + (c < 6u ? c : c + 2u) * 2u] = o[c * 2u]; x[X_SEND + (c < 6u ? c : c + 2u) * 2u + 1u] = o[c * 2u + 1u]; }
    for (c = 6; c < 8u; c++) { x[X_SEND + c * 2u] = o[10]; x[X_SEND + c * 2u + 1u] = o[11]; }   /* the toms: as LT */
    memcpy(x + X_FX, o + 16, FX_NP1);
}
static int snd_save(void);                      /* (dt_store.h: written once nothing plays) */
static void snd_load(void);
/* ---- each pattern's kit (2026-11-12): seq_pat_t.kit, 0 none, else the kit + 1. A pattern with steps and none takes
 * the kit playing (a pattern made, or one saved before this); one with no steps has none; a kit loaded (MIX) is the
 * pattern playing's. The pattern playing's kit plays, its effects too: stopped, at once (main); playing, as a pattern
 * starts (the ISR, mot_step, before its first hits: kit_isr_take, staged by kit_follow). The kits' edits are kept while
 * another plays (kw: each kit's working copy, kw_on: those that differ from the saved one); SAVE saves them all into
 * their places; a tap on the kit playing (MIX) takes it back to the saved one.
 * Only main writes kit, kitx and kit_cur (kit and kitx are always kit_cur's): the ISR's swap compiles the sound from
 * kit_stage (motion.c mot_kit, mot_kx; fx_apply_x), and main takes it over (kit_take_over) before the next input. */
static snd_t kw[NKIT] POOL;                     /* (the kit playing's is kit and kitx: kw only while another plays) */
static uint16_t kw_on;
static snd_t kit_stage POOL;                    /* main: the next pattern's kit (not written while armed or swapped) */
static volatile uint8_t kit_stage_pat = 0xFFu, kit_stage_k, kit_swaps;
static uint8_t kit_swaps_seen;
static const drum_kit_t *volatile mot_kit = &kit;   /* (motion.c's ISR: where the sound is compiled from) */
static const uint8_t *volatile mot_kx = kitx;
static uint32_t kit_differs(uint32_t k)         /* the kit playing (k) is not its saved one */
{
    return memcmp(&kit, &kits[k].k, sizeof kit) || memcmp(kitx, kits[k].x, SND_NX);
}
static uint32_t kits_dirty(void)                /* some kit has edits SAVE would keep */
{
    return (kw_on & ~(1u << kit_cur)) || kit_differs(kit_cur);
}
static void kit_park(const snd_t *cur)          /* the kit playing's edits, kept for when it plays again */
{
    kw[kit_cur] = *cur;
    if (memcmp(cur, &kits[kit_cur], sizeof *cur)) kw_on |= (uint16_t)(1u << kit_cur);
    else kw_on &= (uint16_t)~(1u << kit_cur);
}
static const snd_t *kit_src(uint32_t k) { return kw_on >> k & 1u ? &kw[k] : &kits[k]; }   /* (with its edits) */
static void kit_switch(uint32_t k)              /* main: kit k plays, with its edits; this one's kept */
{
    snd_t cur;
    k %= NKIT;
    kit_stage_pat = 0xFFu;                      /* (the ISR swaps no more) */
    cur.k = kit; memcpy(cur.x, kitx, SND_NX);
    kit_park(&cur);
    kit = kit_src(k)->k;
    memcpy(kitx, kit_src(k)->x, SND_NX);
    kit_cur = (uint8_t)k;
    __asm__ volatile("" ::: "memory");
    mot_kit = &kit; mot_kx = kitx;              /* (heard from kit again, if the ISR had swapped) */
    sound_apply();
}
static uint32_t kit_isr_take(uint32_t pat)      /* ISR, a pattern starting (mot_step): its kit, if staged; 1 taken */
{
    if (pat != kit_stage_pat) return 0;
    kit_stage_pat = 0xFFu;
    mot_kit = &kit_stage.k; mot_kx = kit_stage.x;
    fx_apply_x(kit_stage.x);
    kit_swaps++;
    return 1;
}
static uint32_t kit_take_over(void)             /* main, before the input: the kit the ISR swapped in is kit_cur now */
{
    snd_t cur;
    if (kit_swaps == kit_swaps_seen) return 0;
    kit_swaps_seen = kit_swaps;
    cur.k = kit; memcpy(cur.x, kitx, SND_NX);
    kit_park(&cur);
    kit = kit_stage.k;
    memcpy(kitx, kit_stage.x, SND_NX);
    kit_cur = kit_stage_k;
    __asm__ volatile("" ::: "memory");
    mot_kit = &kit; mot_kx = kitx;
    sound_apply();                              /* (fx_apply again: the ISR's may have met main's) */
    return 1;
}
static void kit_load(uint32_t k)                /* MIX: kit k (with its edits); the one playing: back to its saved one */
{
    k %= NKIT;
    if (k == kit_cur) {
        kit = kits[k].k;
        memcpy(kitx, kits[k].x, SND_NX);
        kw_on &= (uint16_t)~(1u << k);
        sound_apply();
    } else {
        kit_switch(k);
    }
    set.kit = (uint8_t)k;                       /* (the settings remember it: SAVE) */
    seq_song.p[seq.pat].kit = (uint8_t)(k + 1u);   /* (the pattern playing's kit now) */
    kit_edited = 1;
}
static int kit_store(uint32_t k)                /* written at once */
{
    int rc;
    k %= NKIT;
    kit_stage_pat = 0xFFu;
    kits[k].k = kit;
    memcpy(kits[k].x, kitx, SND_NX);
    kits_used |= (uint16_t)(1u << k);
    kw_on &= (uint16_t)~(1u << kit_cur | 1u << k);   /* (the edits are k's now: the one playing goes back to its own) */
    kit_cur = set.kit = (uint8_t)k;             /* (the settings remember it: SAVE) */
    seq_song.p[seq.pat].kit = (uint8_t)(k + 1u);
    store_sliced = 1;                           /* (in slices: the sound goes on, as a library save) */
    rc = snd_save();
    store_sliced = 0;
    return rc;
}

static int kit_erase(uint32_t k)                /* MIX, GLO + REC: kit k's key empty, written at once (in slices). Its
                                                 * sound stays where it was: what plays goes on, a pattern with this kit
                                                 * still finds it, a kit saved there replaces it */
{
    int rc;
    k %= NKIT;
    kits_used &= (uint16_t)~(1u << k);
    store_sliced = 1;
    rc = snd_save();
    store_sliced = 0;
    if (rc) kits_used |= (uint16_t)(1u << k);
    return rc;
}

/* ---- the sound library (ui_fm1.c, EDIT's last bank): SND_LIB's sounds and 64 of the user's, in slot 0 (0x97000, empty
 * under the stock firmware: its own data at 0xFA000 stays); a sound saved there is written at once, in slices */
#include "sound_lib.h"
#define LIB_USER 64u
#define LIB_SLOT 0u                             /* and LIB_SLOT + 1: written in turn, the newer valid one loads, so a */
                                                /* save cut short loses that save only, never the 63 others */
#define LIB_FMT 0x3142494Cu                     /* "LIB1" */
typedef struct { char name[4]; drum_patch_t p; } lib_snd_t;   /* 28 B */
typedef struct { uint32_t fmt, gen; uint64_t used; lib_snd_t s[LIB_USER]; } lib_blob_t;   /* 1808 B; gen: the saves */
static lib_blob_t lib_user POOL;
static uint8_t lib_save_req;
static void lib_load(void);                     /* (dt_store.h) */
static int lib_write(void);

/* ---- the patterns, their lanes, LFOs, QUANT and marks: one record over blobs 1..5. SNG7 (song_pack): the magic,
 * seq_song, the lanes in use (a count, then each lane_t; the RAMPs' among them, P_RAMP), the LFOs, QUANT (mot_quant as
 * it is), the marks (a count, then each word, motion.c, in order of pattern, channel, step). SNG6, SNG5 and SNG4 still
 * load, the same but for their marks' words, whose RAMP moves into its lane (ramp_from6: DOWN -50 %, UP +50 %, DOWN+
 * -100 %, UP+ +100 %; mark_from5: three RAMPs; mark_from4: hits 1..4, no RAMP); SNG3, SNG2 and SNG1 too: their P_COND,
 * P_MICRO and P_RATCH lanes become marks, their SONG_QUANT lanes QUANT. An older build than SNG7's does not load an
 * SNG7 record (an SNG6 build would read a P_RAMP lane as marks) */
#include "motion.c"
#include "lfo.c"
#define SONG_FMT 0x37474E53u                    /* "SNG7": RAMP a lane, -100..+100 % (2026-11-24) */
#define SONG_FMT6 0x36474E53u                   /* "SNG6": RAMP's five in the marks, DOWN+ and UP+ (2026-11-24) */
#define SONG_FMT5 0x35474E53u                   /* "SNG5": the marks with ratchets of 1..8 hits and RAMP (2026-11-23) */
#define SONG_FMT4 0x34474E53u                   /* "SNG4": the marks and QUANT apart from the lanes (2026-11-23) */
#define SONG_FMT3 0x33474E53u                   /* "SNG3": each part its own length; the marks and QUANT as lanes */
#define SONG_FMT2 0x32474E53u                   /* "SNG2": 10 channels, one length */
#define SONG_FMT1 0x31474E53u                   /* "SNG1": 8, before MT and HT (RS and CY were 7 and 8) */
typedef struct { seq_track_t t[8]; uint8_t len, rate, swing, rsv; } seq_pat8_t;
typedef struct { seq_track_t t[DRUM_NCH]; uint8_t len, rate, swing, rsv; } seq_pat2_t;
#define SONG_BLOB 1u
#define SONG_NBLOB 5u
#define SONG_QUANT 0xF0u                        /* an SNG3 record's lane that holds QUANT, never a live one: QUANT_PER
                                                 * patterns from its pat, DRUM_NCH values each (an older build skips it:
                                                 * its param is past P_NTARGET) */
#define QUANT_PER (64u / DRUM_NCH)              /* (6 patterns a lane, 6 lanes for 32) */
#define SONG_NREC 177u                          /* an SNG3 record's lanes at most: 176 for the motion, one for QUANT */
#define SONG3_MAX (4u + sizeof(seq_song_t) + 4u + SONG_NREC * sizeof(lane_t) + sizeof lfos)
#define SONG5_MAX (4u + sizeof(seq_song_t) + 4u + NLANE * sizeof(lane_t) + sizeof lfos + sizeof mot_quant + 4u + \
                   NMARK * 4u)                 /* (SNG6's, SNG5's and SNG4's the same) */
#define SONG_MAX (SONG3_MAX > SONG5_MAX ? SONG3_MAX : SONG5_MAX)   /* (io_buf: an old record still loads) */
typedef union { uint8_t song[SONG_MAX]; snd_hi_t hi; uint64_t align; } io_buf_t;
#define io_buf (*(io_buf_t *)(void *)cv_px)   /* a save's bytes, a load's, HOME + REC's: the patterns' (song_io),
                                                 * or kits 9..16's (snd_save, snd_load_hi: never at once). In the RAM, not
                                                 * the pool: the reverb's memory */
#define song_io io_buf.song
static snd_hi_t *snd_hi_io(void) { return &io_buf.hi; }
static uint8_t *io_scratch(void) { return io_buf.song; }   /* (8-byte aligned: lib_blob_t's uint64_t) */
_Static_assert(sizeof io_buf >= NLANE * sizeof(lane_t) + DRUM_NCH * SEQ_NSTEP * 4u,
               "mot_copy's lanes and marks do not fit io_buf");
_Static_assert(sizeof io_buf >= (sizeof(snd2_blob_t) + 7u) / 8u * 8u + sizeof(drum_kit8_t), "snd_load's old formats do not fit io_buf");
_Static_assert(sizeof cv_px >= sizeof(io_buf_t), "a save's bytes do not fit the canvas");
_Static_assert(sizeof io_buf >= sizeof(lib_blob_t), "lib_load's other copy does not fit io_buf");

_Static_assert(SONG_MAX <= SONG_NBLOB * 0x1000u - 12u, "the patterns' record is bigger than its blobs");

static uint32_t song_pack(uint8_t *b)           /* SNG7 (above) */
{
    uint32_t n = 0, i, cnt = 0, f = SONG_FMT, at, w;
    memcpy(b, &f, 4); n = 4;
    memcpy(b + n, &seq_song, sizeof seq_song); n += sizeof seq_song;
    n += 4;
    for (i = 0; i < NLANE; i++)
        if (lanes[i].used) { memcpy(b + n, &lanes[i], sizeof(lane_t)); n += sizeof(lane_t); cnt++; }
    memcpy(b + 4u + sizeof seq_song, &cnt, 4);
    memcpy(b + n, lfos, sizeof lfos); n += sizeof lfos;
    memcpy(b + n, mot_quant, sizeof mot_quant); n += sizeof mot_quant;   /* (QUANT saved as it is, the user's choice
                                                 * 2026-11-23: until then SAVE wrote it into the micro timing) */
    at = n; n += 4; cnt = 0;
    for (i = 0; i < SEQ_NPAT * DRUM_NCH * SEQ_NSTEP && cnt < NMARK; i++) {   /* (in order: the same marks, the same
                                                 * bytes) */
        uint32_t p = i / (DRUM_NCH * SEQ_NSTEP), c = i / SEQ_NSTEP % DRUM_NCH, s = i % SEQ_NSTEP;
        if ((w = mark_get(p, c, s)) == MARK_NONE) continue;
        w |= mark_key(p, c, s);
        memcpy(b + n, &w, 4); n += 4; cnt++;
    }
    memcpy(b + at, &cnt, 4);
    return n;
}
static uint32_t ch_from8(uint32_t c) { return c < 6u ? c : c + 2u; }   /* a channel saved before MT and HT */
static uint32_t mark_from4(uint32_t w)          /* an SNG4 record's mark as SNG6's (motion.c; no RAMP, as SNG7's); 0:
                                                 * not one. SNG4's
                                                 * word: bits 0-15 0x8000 | its key, 16-23 its condition (MOT_NONE
                                                 * none), 24-29 micro timing + 23, 30-31 its hits - 1 */
{
    uint32_t m = w >> 24 & 63u;
    if (!(w & 0x8000u)) return 0;
    return mark_mr((w & MARK_KEY) | (uint32_t)(cond_val_pos(w >> 16 & 0xFFu) + (int32_t)MARK_C0) << 15,
                   m > 2u * MICRO_MAX ? 2u * MICRO_MAX : m, mark_rcode((w >> 30) + 1u, 0u));
}
static void pat_unpack(seq_pat_t *d, const uint8_t *b, uint32_t i, uint32_t old, uint32_t v2)   /* pattern i of a record's */
{
    seq_pat8_t o;
    uint32_t c;
    if (v2) { seq_pat2_t o2; memcpy(&o2, b + i * sizeof o2, sizeof o2); memset(d, 0, sizeof *d); memcpy(d, &o2, sizeof o2); return; }   /* (tlen: song_unpack) */
    if (!old) { memcpy(d, b + i * sizeof(seq_pat_t), sizeof *d); return; }
    memcpy(&o, b + i * sizeof o, sizeof o);
    memset(d, 0, sizeof *d);
    for (c = 0; c < 8u; c++) d->t[ch_from8(c)] = o.t[c];
    d->len = o.len; d->rate = o.rate; d->swing = o.swing;
}
static void pat_fit_len(uint32_t pat)           /* a pattern ends with its longest part */
{
    seq_pat_t *q = &seq_song.p[pat];
    uint32_t c, m = 1;
    for (c = 0; c < DRUM_NCH; c++) if (q->tlen[c] > m) m = q->tlen[c];
    q->len = (uint8_t)m;
}
/* a record's pattern p (p SEQ_NPAT: all of them) into the live ones; 0 done, -1 not a record, -2 motion full (what
 * fit loaded). A record of 8 channels (SNG1) is read as 10: its channels 7 and 8 (RS, CY), their lanes and LFOs,
 * become 9 and 10 */
static int song_unpack(const uint8_t *b, uint32_t n, uint32_t p)
{
    uint32_t cnt, i, k0, at, nm = 0, f = (uint32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24);
    uint32_t old = f == SONG_FMT1, v2 = f == SONG_FMT2, v4 = f == SONG_FMT || f == SONG_FMT6 || f == SONG_FMT5 ||
                                                 f == SONG_FMT4;   /* (v4: the marks apart, SNG4 .. SNG7) */
    uint32_t ss = SEQ_NPAT * (old ? sizeof(seq_pat8_t) : v2 ? sizeof(seq_pat2_t) : sizeof(seq_pat_t));
    int rc = 0;
    if (n < 8u + ss || (!v4 && f != SONG_FMT3 && !old && !v2)) return -1;
    memcpy(&cnt, b + 4u + ss, 4);
    at = 8u + ss;
    if (cnt > SONG_NREC) return -1;
    if (v4) {                                   /* (the marks' count after the lanes, the LFOs and QUANT) */
        uint32_t q = at + cnt * sizeof(lane_t) + sizeof lfos + sizeof mot_quant;
        if (n < q + 4u) return -1;
        memcpy(&nm, b + q, 4);
        if (nm > MARK_NSLOT || n != q + 4u + nm * 4u) return -1;
    } else if (n != at + cnt * sizeof(lane_t) + sizeof lfos) return -1;
    if (p >= SEQ_NPAT) {
        for (i = 0; i < SEQ_NPAT; i++) pat_unpack(&seq_song.p[i], b + 4, i, old, v2);
        memset(lanes, 0, sizeof lanes);
        mark_reset();
        memset(mot_quant, 0, sizeof mot_quant);   /* (QUANT as saved: below; an SNG3 without SONG_QUANT's lanes, 0) */
    } else {
        pat_unpack(&seq_song.p[p], b + 4, p, old, v2);
        mot_clear(p, DRUM_NCH);
        memset(mot_quant[p], 0, sizeof mot_quant[0]);
    }
    for (i = 0; i < cnt; i++) {
        lane_t l;
        int32_t k;
        uint32_t i0;
        memcpy(&l, b + at + i * sizeof(lane_t), sizeof l);
        if (old && l.ch < 8u) l.ch = (uint8_t)ch_from8(l.ch);
        if (l.param == SONG_QUANT) {            /* QUANT of QUANT_PER patterns from l.pat */
            uint32_t k, c;
            for (k = 0; k < QUANT_PER && l.pat + k < SEQ_NPAT; k++)
                if (p >= SEQ_NPAT || l.pat + k == p)
                    for (c = 0; c < DRUM_NCH; c++) mot_quant[l.pat + k][c] = l.val[k * DRUM_NCH + c] > 100u ? 100u : l.val[k * DRUM_NCH + c];
            continue;
        }
        if (l.pat >= SEQ_NPAT || l.ch >= DRUM_NCH || l.param >= P_NTARGET || (p < SEQ_NPAT && l.pat != p)) continue;
        if (l.param >= P_COND && l.param != P_RAMP) {   /* conditions, micro timing, ratchets (SNG3 and before):
                                                 * marks; micro timing below 16, a first build's (mark_with: micro_of) */
            for (k = 0; k < (int32_t)SEQ_NSTEP; k++)
                if (l.val[k] != MOT_NONE && mot_set(l.pat, l.ch, l.param, (uint32_t)k, l.val[k])) rc = -2;
            continue;
        }
        if ((k = mot_alloc(l.pat, l.ch, l.param)) < 0) { rc = -2; continue; }   /* (the others still: marks,
                                                 * QUANT) */
        memcpy(lanes[k].val, l.val, sizeof l.val);
        if (l.param == P_RAMP)                  /* (each within -100..+100; a RAMP alone, no ratchet: kept, unheard) */
            for (i0 = 0; i0 < SEQ_NSTEP; i0++)
                if (lanes[k].val[i0] > 2u * RAMP_MAX) lanes[k].val[i0] = MOT_NONE;
    }
    at += cnt * sizeof(lane_t);
    if (p >= SEQ_NPAT) memcpy(lfos, b + at, sizeof lfos);
    else memcpy(lfos[p], b + at + p * sizeof lfos[0], sizeof lfos[0]);
    if (v4) {
        const uint8_t *q = b + at + sizeof lfos;
        uint32_t c, w, r6;
        for (i = 0; i < SEQ_NPAT; i++)
            if (p >= SEQ_NPAT || i == p)
                for (c = 0; c < DRUM_NCH; c++) mot_quant[i][c] = q[i * DRUM_NCH + c] > 100u ? 100u :
                                                                  q[i * DRUM_NCH + c];
        q += sizeof mot_quant + 4u;
        for (i = 0; i < nm; i++) {
            memcpy(&w, q + i * 4u, 4);
            if (f == SONG_FMT4) w = mark_from4(w);
            else if (f == SONG_FMT5) w = mark_from5(w);
            if (!w || mark_pat(w) >= SEQ_NPAT || mark_ch(w) >= DRUM_NCH) continue;
            if (p < SEQ_NPAT && mark_pat(w) != p) continue;
            w = mark_fit(w);                    /* (each field in range) */
            r6 = mark_ramp6(w);                 /* (SNG6 and before: its RAMP into its lane; SNG7: none, 0) */
            w = mark_noramp(w);
            if (mark_put(w & MARK_KEY, w)) { rc = -2; continue; }
            if (r6 && mot_set(mark_pat(w), mark_ch(w), P_RAMP, mark_st(w), ramp_val(ramp_from6(r6)))) rc = -2;
        }
    }
    if (old)
        for (i = 0; i < SEQ_NPAT; i++)
            if (p >= SEQ_NPAT || i == p)
                for (k0 = 0; k0 < NLFO; k0++)
                    if (lfos[i][k0].ch < 8u) lfos[i][k0].ch = (uint8_t)ch_from8(lfos[i][k0].ch);
    for (i = 0; i < SEQ_NPAT; i++) {            /* (whatever was saved: within range) */
        seq_pat_t *q = &seq_song.p[i];
        if (!q->len || q->len > SEQ_NSTEP) q->len = 16;
        for (k0 = 0; k0 < DRUM_NCH; k0++) if (!q->tlen[k0] || q->tlen[k0] > SEQ_NSTEP) q->tlen[k0] = q->len;
        pat_fit_len(i);
        q->rate %= SEQ_NRATE;
        if (q->swing < 50u || q->swing > 75u) q->swing = 50;
    }
    mot_all_changed();
    return rc;
}
static int song_save(void);                     /* (dt_store.h) */
static int song_read(void);                     /* the saved record into song_io: its length, 0 none */

static void song_empty(void)
{
    uint32_t p;
    memset(&seq_song, 0, sizeof seq_song);
    memset(lanes, 0, sizeof lanes);
    mark_reset();
    memset(lfos, 0, sizeof lfos);
    for (p = 0; p < SEQ_NPAT; p++) { seq_song.p[p].len = 16; memset(seq_song.p[p].tlen, 16, DRUM_NCH); seq_song.p[p].swing = 50; }
}
static void demo_song(void)                     /* patterns 1 and 2: a groove to start from (as on the SMK-37) */
{
    static const char *const A[DRUM_NCH] = {   /* BD SD CP CH OH LT MT HT RS CY */
        "X---x-----x-x---", "----X-------X---", "------------x---", "x-x-x-x-x-x-x---",
        "--------------X-", "----------------", "----------------", "----------------", "---x------x-----", "X---------------"};
    static const char *const B[DRUM_NCH] = {
        "X---x-----x-x--x", "----X--x-x--X-xx", "----x-------x---", "x-xxx-x-x-xxx-x-",
        "--------------X-", "--------------x-", "------------x---", "----------x-----", "---x--x---x-----", "----------------"};
    uint32_t c, s;
    for (c = 0; c < DRUM_NCH; c++)
        for (s = 0; s < 16u; s++) {
            seq_set(0, c, s, A[c][s] == 'X' ? STEP_ACC : A[c][s] == 'x' ? STEP_ON : STEP_OFF);
            seq_set(1, c, s, B[c][s] == 'X' ? STEP_ACC : B[c][s] == 'x' ? STEP_ON : STEP_OFF);
        }
}
static uint8_t song_lost;                       /* the patterns loaded at start without all their lanes or marks
                                                 * (song_unpack -2): ui_fm1.c says MOTION FULL as the opening closes */
static void song_load(void)
{
    uint32_t n = (uint32_t)song_read();
    song_empty();
    int rc = n ? song_unpack(song_io, n, SEQ_NPAT) : -1;
    if (rc != -1) { song_lost = rc == -2; return; }   /* (-2, motion full: what fit) */
    if (n) song_empty();
    demo_song();
}

/* ---- the steps */
static uint32_t ch_used(uint32_t pat, uint32_t ch)   /* the channel has a step in the pattern */
{
    const seq_track_t *t = &seq_song.p[pat].t[ch];
    return t->hit[0] | t->hit[1];
}
static uint32_t pat_used(uint32_t pat)
{
    uint32_t c, u = 0;
    for (c = 0; c < DRUM_NCH; c++) u |= ch_used(pat, c);
    return u;
}
static uint32_t pat_len(uint32_t pat) { return seq_song.p[pat % SEQ_NPAT].len; }
static uint32_t track_len(uint32_t pat, uint32_t c) { return seq_tlen(&seq_song.p[pat % SEQ_NPAT], c % DRUM_NCH); }

static void track_clear(uint32_t pat, uint32_t ch)   /* ch DRUM_NCH: all the channels */
{
    uint32_t c;
    for (c = 0; c < DRUM_NCH; c++)
        if (ch >= DRUM_NCH || c == ch) { memset(&seq_song.p[pat].t[c], 0, sizeof(seq_track_t)); mot_quant[pat][c] = 0; }
    mot_clear(pat, ch);
    lfo_clear_ch(pat, ch);
}
static int track_copy(uint32_t sp, uint32_t sc, uint32_t dp, uint32_t dc)   /* sc DRUM_NCH: the whole pattern */
{
    if (sc >= DRUM_NCH) {
        if (sp != dp) { seq_song.p[dp] = seq_song.p[sp]; memcpy(lfos[dp], lfos[sp], sizeof lfos[0]); }
    } else {
        seq_song.p[dp].t[dc] = seq_song.p[sp].t[sc];
        seq_song.p[dp].tlen[dc] = seq_song.p[sp].tlen[sc];
        pat_fit_len(dp);
    }
    return mot_copy(sp, sc, dp, dc);
}
static void track_rotate(uint32_t pat, uint32_t ch, int32_t d)   /* ch DRUM_NCH: all; each within its length */
{
    uint32_t c, len, s, v0;
    for (c = 0; c < DRUM_NCH; c++) {
        if (ch < DRUM_NCH && c != ch) continue;
        len = track_len(pat, c);
        if (len < 2u) continue;
        if (d > 0) {
            v0 = seq_get(pat, c, len - 1u);
            for (s = len - 1u; s; s--) seq_set(pat, c, s, seq_get(pat, c, s - 1u));
            seq_set(pat, c, 0, v0);
        } else {
            v0 = seq_get(pat, c, 0);
            for (s = 0; s + 1u < len; s++) seq_set(pat, c, s, seq_get(pat, c, s + 1u));
            seq_set(pat, c, len - 1u, v0);
        }
        mot_rotate(pat, c, len, d);
    }
}

/* PRESETS, on SEQ: a part's length (ch DRUM_NCH: all of them), copying its steps into a longer one; the part as it was
 * is kept until changed by hand */
static const uint8_t LENS[12] = {1, 2, 3, 4, 5, 6, 8, 12, 16, 24, 32, 64};
static struct { uint8_t on, pat, ch, len; uint32_t hash; seq_pat_t p; } orig;
static lane_t orig_lanes[24] POOL;
static uint8_t orig_n;
static uint32_t orig_marks[DRUM_NCH * SEQ_NSTEP];   /* (its marks: all of a pattern's fit; not the pool, it is full) */
static uint32_t orig_nmark;
static uint32_t part_hash(uint32_t pat, uint32_t ch)
{
    const seq_pat_t *q = &seq_song.p[pat];
    uint32_t h = 2166136261u, i, c, k;
    for (c = 0; c < DRUM_NCH; c++) {
        const uint8_t *b = (const uint8_t *)&q->t[c];
        if (ch < DRUM_NCH && c != ch) continue;
        for (i = 0; i < sizeof(seq_track_t); i++) h = (h ^ b[i]) * 16777619u;
        h = (h ^ q->tlen[c]) * 16777619u;
    }
    MOT_EACH(i, pat, ch)
        for (k = 0; k < sizeof lanes[i].val; k++) h = (h ^ lanes[i].val[k]) * 16777619u;
    return (h ^ mark_hash(pat, ch)) * 16777619u;
}
static uint32_t orig_len(uint32_t pat, uint32_t ch)   /* the length PRESETS started from, 0: none kept */
{
    return orig.on && orig.pat == pat && orig.ch == ch && orig.hash == part_hash(pat, ch) ? orig.len : 0;
}
static void part_set_len(uint32_t pat, uint32_t ch, int32_t d)   /* one step along LENS */
{
    uint32_t cur = ch < DRUM_NCH ? track_len(pat, ch) : pat_len(pat), i, k, to, s, c;
    seq_pat_t *q = &seq_song.p[pat];
    for (i = 0; i < 12u && LENS[i] < cur; i++) {}
    if (d > 0) to = i < 11u ? LENS[LENS[i] == cur ? i + 1u : i] : 64u;
    else to = i ? LENS[i - 1u] : 1u;
    if (to == cur) return;
    if (!orig_len(pat, ch)) {                   /* the first change by PRESETS: keep the part as it was */
        orig.on = 1; orig.pat = (uint8_t)pat; orig.ch = (uint8_t)ch; orig.len = (uint8_t)cur; orig.p = *q; orig_n = 0;
        MOT_EACH(k, pat, ch)
            if (orig_n < 24u) orig_lanes[orig_n++] = lanes[k];
        orig_nmark = mark_take(pat, ch, orig_marks);
        orig.on = orig_n < 24u || mot_count() == 0;
    }
    if (orig.on && orig.pat == pat && orig.ch == ch && to == orig.len) {   /* back to where it started: exactly as it was */
        for (c = 0; c < DRUM_NCH; c++)
            if (ch >= DRUM_NCH || c == ch) { q->t[c] = orig.p.t[c]; q->tlen[c] = orig.p.tlen[c]; }
        mot_clear(pat, ch);
        for (k = 0; k < orig_n; k++) {
            int32_t j = mot_alloc(pat, orig_lanes[k].ch, orig_lanes[k].param);
            if (j >= 0) memcpy(lanes[j].val, orig_lanes[k].val, sizeof lanes[j].val);
        }
        for (k = 0; k < orig_nmark; k++) mark_put(orig_marks[k] & MARK_KEY, orig_marks[k]);
    } else {
        for (c = 0; c < DRUM_NCH; c++) {
            uint32_t src = orig.on && orig.pat == pat && orig.ch == ch ? orig.p.tlen[c] : q->tlen[c];
            if (ch < DRUM_NCH && c != ch) continue;
            if (to > src) {                     /* longer: what the turn started from, again and again */
                for (s = src; s < to; s++) seq_set(pat, c, s, seq_get(pat, c, s % src));
                if (mot_repeat(pat, c, src, to) < 0) say("MOTION FULL");   /* (some marks not repeated: as any edit) */
            }
            q->tlen[c] = (uint8_t)to;
        }
    }
    pat_fit_len(pat);
    for (c = 0; c < DRUM_NCH; c++)              /* (the part goes on in step with the pattern: seq_fm1.c) */
        if (ch >= DRUM_NCH || c == ch) seq_realign_req[c]++;
    orig.hash = part_hash(pat, ch);
    mot_all_changed();
}

#include "arr.c"                                /* the songs (SONG) */

/* ---- saving, and HOME + REC */
static uint8_t save_req;
/* the settings' record (0xFC000): the settings' 8 bytes, then ARR_FMT and the 8 songs (song mode, 2026-11-17: S1 of
 * docs/dev/SONG-MODE.md 4.1). One of only 8 bytes (an older Drumtonic's, a backup of it) still loads: songs empty. An
 * older Drumtonic finds this one's length wrong and starts on its defaults (kit 1, 120, P1), nothing else lost */
#include "../dt_store.h"
static int save_all(void)                       /* SAVE: the sound and the kits (their edits: into their places), the patterns */
{
    uint32_t k;
    uint16_t on = kw_on;
    save_req = 0;
    for (k = 0; k < NKIT; k++)
        if (k != kit_cur && (kw_on >> k & 1u)) { kits[k] = kw[k]; kits_used |= (uint16_t)(1u << k); }
    kits[kit_cur].k = kit;
    memcpy(kits[kit_cur].x, kitx, SND_NX);
    kits_used |= (uint16_t)(1u << kit_cur);
    kw_on = 0;
    if (snd_write() || song_save()) { kw_on = on; return -1; }   /* (not written: the edits still SAVE's to do) */
    if (memcmp(set_saved, &set, sizeof set) || arr_dirty) {   /* (the settings and the songs: one record) */
        memcpy(set_saved, &set, sizeof set);
        arr_dirty = 0;
    }
    kit_edited = 0;
    return 0;
}
static int pat_revert(uint32_t pat)             /* the pattern as last saved: 0, -1 nothing saved, -2 motion full */
{
    int n = song_read();
    if (!n) return -1;
    return song_unpack(song_io, (uint32_t)n, pat);
}

#include "undo.c"
#include "ui_fm1.c"

/* MIDI out, from the main loop and while the screen draws (app_idle): the sequencer's hits (channel 10) and, on the
 * internal clock, the clock, each when its sound is heard (seq_fm1.c) */
static void midi_out_due(void)                  /* (and between a save's slices: save_idle) */
{
    uint32_t h;
    int32_t e;
    while ((e = seq_out_take()) >= 0) {
        uint32_t ch = (uint32_t)e >> 8;
        hit_ms[ch] = fm1_ms;
        midi_send(0x99, 36u + ch, (uint32_t)e & 0x7Fu);
        midi_send(0x89, 36u + ch, 0);
    }
    h = seq_clocks_due();
    if (seq.run && !seq.ext)
        while (h--) midi_send(0xF8, 0, 0);
}
#include "../dt_smk.h"                           /* the SMK-37's pads, faders, buttons */
#include "../dt_app.h"                           /* the main loop, a pass at a time */
