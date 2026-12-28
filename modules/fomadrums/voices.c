/* SPDX-License-Identifier: GPL-3.0-only */
/* FOMADRUMS's EFM kit: Hortator's drum models (DeadActive/hortator, a Felucca fork, GPL-3.0), played as
 * FOMADRUMS plays its modeled kits: a voice slot each (BD SD CH ...), TUNE DECAY TONE EXTRA on the track's knobs.
 *
 *   EFM   Hortator's measured FM voices: BDEFM, TMEFM, SDEFM, CPEFM, RSEFM, CBEFM, HHEFM, CYEFM
 *
 * Hortator's model files are in hortator/ as they are there (dm_dsp.c without its rendered hit and its Plaits toolkit); this file gives them what Hortator's core.h and drum_core.c do: a track (its eight edit values p[] and
 * the note nt), a voice, and the tables. A model's TUNE is in semitones around its own; the knobs move each of its
 * first four values around its own default (64: as the model has it). Two voices a track; runs in audio(). */
#include <stdint.h>
#include "drums.h"

#define TRACKS 8                                   /* (groove.h's) */
uint32_t tight_coef(void);                         /* (these two are groove.h's, which has another track_t) */
#define TIGHT_HOLD 353u
void drums_tail(int t, int32_t y);
void *memset(void *d, int c, __SIZE_TYPE__ n);

/* ---- what Hortator's core.h has for its models */
#include "hortator/hx_tables.h"
enum { F_INT, F_PCT, F_BIPCT, F_TIME, F_LFOHZ, F_CUTOFF, F_DB, F_SEMI };
typedef struct {
    const char *label;
    uint8_t fmt;
    int16_t min, max, def;
    const char *const *names;
    const char *unit;
} param_desc_t;
#define PD(l, f, mn, mx, df) {l, f, mn, mx, df, 0, 0}
enum { P_E0, P_E1, P_E2, P_E3, P_E4, P_E5, P_E6, P_E7, P_EDIT };
typedef struct { int32_t a1, a2, a3, k; } dsvf_t;
typedef struct {
    uint32_t ph[3];
    int32_t s[8];
} voice_t;
/* the model states (Hortator's dm_state.h): the ones these models have */
typedef struct { int32_t g, r, h, s1, s2; } qsvf_t;
typedef struct { int32_t g, gi, s; } qpole_t;
typedef struct {
    int32_t f0, q, scale, tone_f, leak, pulse_h, afm, sfm, pre, post;
    int32_t pulse, pulse_lp, fm_lp, retrig, lp_out, tone_lp;
    int32_t rem, fmrem, n;
    qsvf_t res;
} kboom_t;
typedef struct {
    int32_t f0, dirt, fm_amt, fm_dec, body_dec, tone_f, tlevel;
    int32_t phase, pnoise, fm, fm_lp, body, body_lp, trans, trans_lp, tone_lp;
    int32_t c_lp, c_hp, n_lp, n_hp;
    int32_t bpw, fpw;
    uint32_t rng;
    qsvf_t click;
} kpunc_t;
typedef struct {
    int32_t gain[5], snappy, leak, ndec, pulse_h;
    int32_t pulse, pulse_lp, nenv;
    int32_t rem;
    uint32_t rng;
    qsvf_t res[5], nf;
} ssnap_t;
typedef struct {
    int32_t f0, fm_amt, ddec, sdec, dlvl, slvl, rna;
    int32_t ph0, ph1, damp, samp, fm;
    int32_t hold, t;
    uint32_t rng;
    qpole_t dlp, shp;
    qsvf_t slp;
} scrak_t;
typedef struct { int32_t ph, f, next; int32_t lp, hp; uint8_t high; } qbosc_t;
typedef struct {
    int32_t env, edec, cdec, noisy, nf, nclk, nsmp;
    uint32_t ph[6], inc[6];
    qbosc_t osc[6];
    uint8_t ring;
    uint32_t rng;
    qsvf_t col, hpf;
} hh_t;
typedef struct {
    uint32_t inc0, e_a, d_a, e_r, d_r, e_i, d_i;
    int32_t rk, i0, mf, fb, m, x1, x2, y1, y2, q1, q2, hx, hy;
    uint8_t xt;
} bdefm_t;
typedef struct { int32_t x1, x2, y1, y2, q1, q2; } efmn_hp2_t;
typedef struct {
    uint32_t pc, pm, inc, incm, dev, ei, di;
    int32_t fz, nz;
    uint8_t hc, hold;
} efmn_fm_t;
typedef struct {
    efmn_fm_t fm;
    efmn_hp2_t hp;
    uint32_t ea, da, en, dn, ec, dc, tc, per;
    int32_t nlp, nhp, nxp, hh, hx, hk;
    uint8_t nb;
} efmn_t;
typedef struct {
    efmn_hp2_t hp;
    uint32_t pc[2], inc[2], dev[2], e[2], d[2];
    int32_t n[2], z[2], g, hs;
} efmrs_t;
typedef struct {
    uint32_t pc[2], pm[2], inc[2], minc[2], ea, es, ei, da, ds, di;
    int32_t y[2], bq, sn, sk, lvl;
} cbefm_t;
typedef struct {
    uint32_t pc, pm, inc, minc, ea, ei, da, di, tp, tinc;
    int32_t bq, dep, h, up, l, g, gs, lvl;
} hhefm_t;
typedef struct {
    uint32_t pc[4], pm[4], wc[4], wm[4], ea, da, ih, di;
    int32_t yp[4], bq, gk, s1, s2, lvl;
} cyefm_t;
typedef union {
    int32_t raw[2];
    scrak_t sc;
    ssnap_t ss;
    kpunc_t kp;
    kboom_t kb;
    hh_t hh;
    bdefm_t bdefm;
    efmn_t en;
    efmrs_t er;
    cbefm_t cbe;
    hhefm_t hhe;
    cyefm_t cye;
} dm_state_t;
typedef struct {
    uint8_t active, vel;
    uint32_t age;
    uint32_t t;
    uint32_t ph[3], inc[3];
    int32_t env[3];
    uint32_t k[3];
    dsvf_t c[2];
    int32_t f[4];
    int32_t x[4];
    int32_t rng;
    int32_t last;
    voice_t sv;
    dm_state_t ms;
} dvoice_t;
typedef struct track {
    int16_t p[P_EDIT];                             /* the model's eight edit values (P_E0 ..) */
    int8_t nt;                                     /* the note's offset (FOMADRUMS: 0, TUNE is in p[P_E0]) */
} track_t;
typedef struct {
    const char *name;
    uint8_t voices;
    uint8_t choke;
    param_desc_t edit[8];
    void (*trigger)(struct track *t, dvoice_t *v);
    void (*render)(struct track *t, dvoice_t *v, int32_t *out, uint32_t n);
    uint8_t weight;
    void (*glide)(struct track *t, dvoice_t *v);
    void (*gate)(struct track *t, dvoice_t *v, int open);
} dmodel_t;
#define memset_ memset
/* 2^(d16 / 192), Q16 (Hortator's eng_sample.c pow2_q16, from a table of its own) */
static uint32_t pow2_q16(int32_t d16)
{
    uint32_t u = (uint32_t)(d16 + 192 * 16), oct = u / 192u, r = POW2_192[u % 192u];
    return oct >= 16u ? r << (oct - 16u) : r >> (16u - oct);
}

/* ---- Q24 (1.0 = 1 << 24): what the E-FM voices need of Hortator's toolkit, written for FOMADRUMS (that toolkit
 * came with the Plaits ports, which are out). tan(pi f) by its Taylor series to x^13: below pi / 4, where the
 * voices use it, it is off by under 1e-4 */
#define QONE (1 << 24)
#define Q24(x) ((int32_t)((x) * 16777216.0 + ((x) < 0 ? -0.5 : 0.5)))
static inline int32_t qm(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b + (1 << 23)) >> 24); }
static inline int32_t qtan_acc(int32_t f)
{
    static const int32_t C[6] = {Q24(1.0 / 3), Q24(2.0 / 15), Q24(17.0 / 315), Q24(62.0 / 2835),
                                 Q24(1382.0 / 155925), Q24(21844.0 / 6081075)};
    int32_t x = qm(f, Q24(3.14159265358979)), x2 = qm(x, x), p = C[5];
    for (int i = 4; i >= 0; i--)
        p = C[i] + qm(p, x2);
    return qm(x, QONE + qm(p, x2));
}
#define LIFE_A ((uint32_t)FS * 11u / 2u)            /* a voice fades out from 5.5 s (Hortator's 6 s life) */
#include "hortator/dsp.c"
#include "hortator/dm_dsp.c"
/* (Hortator's dm_trxn.c and dm_trxm.c have these two, which the E-FM models use) */
static int32_t tn_recip(int32_t a0)                     /* 1 / a0, a0 Q24 in [1, 8): Q30 (one Newton step) */
{
    int64_t r = (int64_t)(0xFFFFFFFFu / (uint32_t)(a0 >> 8)) << 14;
    int64_t e = (1LL << 30) - (((int64_t)a0 * r) >> 24);
    return (int32_t)(r + ((r * e) >> 30));
}
static int32_t trxm_inv(int32_t d)                      /* 1 / d (Q24, 1/8 <= d < 128) */
{
    uint32_t s = 0;
    int32_t y;
    while ((d >> s) >= QONE)
        s++;
    d >>= s;
    y = (int32_t)((0xFFFFFFFFu / (uint32_t)(d >> 4)) << 12);
    y = qm(y, 2 * QONE - qm(d, y));
    return y >> s;
}
static int32_t trxm_tan(int32_t f)                      /* tan(pi f), Q24, f = fc / FS (Q24, < 0.5) */
{
    int32_t t, d, h = f <= QONE / 4 ? f : QONE / 2 - f;
    if (h > QONE / 8) {
        t = qtan_acc(h / 2);
        d = QONE - qm(t, t);
        t = qm(2 * t, trxm_inv(d));
    } else
        t = qtan_acc(h);
    return f <= QONE / 4 ? t : trxm_inv(t);
}
#include "hortator/dm_bdefm.c"
#include "hortator/dm_efmn.c"
#include "hortator/dm_efmm.c"

/* ---- the kits: each slot a model, and where its TUNE and DECAY start from (semitones, DECAY's 0..127 moved) */
enum { X_BDEFM, X_TMEFM, X_SDEFM, X_CPEFM, X_RSEFM, X_CBEFM,
       X_HHEFM, X_CYEFM, X_MODELS };
static const dmodel_t MODEL[X_MODELS] = {DM_BDEFM_DEF, DM_XTEFM_DEF, DM_SDEFM_DEF, DM_CPEFM_DEF,
                                         DM_RSEFM_DEF, DM_CBEFM_DEF, DM_HHEFM_DEF, DM_CYEFM_DEF};
typedef struct {
    uint8_t model;                                 /* X_* + 1, 0: the kit has no such voice (its neighbour plays) */
    int8_t tune, decay, tone;                      /* added to the model's own */
    uint16_t trim;                                 /* its level, Q8: Hortator's drums are made to be mixed on its own
                                                    * faders (its snare 27 dB under this module's others, its tom 9 dB
                                                    * over); this brings each to where the other kits' same drum is, half
                                                    * by its peak (drums.h's TARGET), half by its loudest 40 ms
                                                    * (tests/fomadrums_levels.c) */
} slot_t;
static const slot_t KIT[1][V_COUNT] = {
    { /* EFM: the measured FM voices */
        [V_BD] = {X_BDEFM + 1, 0, 0, 0, 349},
        [V_SD] = {X_SDEFM + 1, 0, 0, 0, 4416},
        [V_RS] = {X_RSEFM + 1, 0, 0, 0, 1022},
        [V_CP] = {X_CPEFM + 1, 0, 0, 0, 1207},
        [V_LT] = {X_TMEFM + 1, -7, 0, 0, 114},
        [V_MT] = {X_TMEFM + 1, 0, 0, 0, 112},
        [V_HT] = {X_TMEFM + 1, 5, 0, 0, 119},
        [V_CH] = {X_HHEFM + 1, 0, 0, 0, 1450},
        [V_OH] = {X_HHEFM + 1, 0, 45, 0, 1537},
        [V_CY] = {X_CYEFM + 1, 0, 0, 0, 960},
        [V_RD] = {X_CYEFM + 1, 7, -20, 0, 1073},
        [V_CB] = {X_CBEFM + 1, 0, 0, 0, 265},
    },
};
const char *hx_kit_name(int k) { (void)k; return "EFM"; }
const char *hx_kit_label(int k) { (void)k; return "EFM"; }
int hx_has(int k, int v) { return k == 0 && v >= 0 && v < V_COUNT && KIT[k][v].model != 0; }

/* ---- the voices: two a track, each with the track (its values) it was struck with */
#define HXV 2
static struct {
    track_t t;
    dvoice_t v;
    uint8_t model, slot;
    int32_t gain;                                  /* the track's level x the velocity x the slot's trim, Q15 */
    int32_t last;                                  /* its last sample out */
    int32_t tgt;                                   /* the mod wheel's level, Q30 (drums.c) */
    uint32_t at;                                   /* frames since it was struck */
    int32_t fade;                                  /* a choke: falling, Q15 (0: none) */
} hv[TRACKS][HXV];
static uint32_t hx_age;

static int16_t edit_of(const param_desc_t *d, int32_t v) { return (int16_t)(v < d->min ? d->min : v > d->max ? d->max : v); }

void hx_hit(int tr, int k, int v, int vel, int tune, int decay, int tone, int extra)
{
    const slot_t *s;
    const dmodel_t *m;
    int i, pick = 0;
    if (tr < 0 || tr >= TRACKS || !hx_has(k, v))
        return;
    s = &KIT[k][v];
    m = &MODEL[s->model - 1];
    for (i = 0; i < HXV; i++) {                    /* the same voice again, else a free one, else the oldest */
        if (hv[tr][i].v.active && hv[tr][i].slot == v) { pick = i; break; }
        if (!hv[tr][i].v.active && hv[tr][pick].v.active) pick = i;
        else if (hv[tr][i].v.active && hv[tr][pick].v.active && hv[tr][i].v.age < hv[tr][pick].v.age) pick = i;
    }
    {
        track_t *t = &hv[tr][pick].t;
        dvoice_t *dv = &hv[tr][pick].v;
        if (dv->active)                            /* struck while it rings: the old sound slides away */
            drums_tail(tr, hv[tr][pick].last);
        hv[tr][pick].last = 0;
        for (i = 0; i < P_EDIT; i++)
            t->p[i] = m->edit[i].def;
        t->p[0] = edit_of(&m->edit[0], m->edit[0].def + s->tune + (tune - 64) * 12 / 64);
        t->p[1] = edit_of(&m->edit[1], m->edit[1].def + s->decay + (decay - 64));
        t->p[2] = edit_of(&m->edit[2], m->edit[2].def + s->tone + (tone - 64));
        t->p[3] = edit_of(&m->edit[3], m->edit[3].def + (extra - 64));
        t->nt = 0;
        memset(dv, 0, sizeof *dv);
        dv->active = 1;
        dv->vel = 127;                             /* (the level is the gain below: FOMADRUMS's accent is in vel) */
        dv->age = ++hx_age;
        dv->rng = (int32_t)(hx_age * 2654435761u) | 1;
        m->trigger(t, dv);
        hv[tr][pick].model = (uint8_t)(s->model - 1);
        hv[tr][pick].slot = (uint8_t)v;
        hv[tr][pick].gain = (vel < 0 ? 0 : vel > 127 ? 32767 : vel * 258) * s->trim >> 8;
        hv[tr][pick].fade = 0;
        hv[tr][pick].tgt = 1 << 30;
        hv[tr][pick].at = 0;
    }
}

void hx_cut(int tr)
{
    int i;
    for (i = 0; tr >= 0 && tr < TRACKS && i < HXV; i++)
        if (hv[tr][i].v.active) {
            drums_tail(tr, hv[tr][i].last);
            hv[tr][i].v.active = 0;
        }
}

void hx_choke(int tr)
{
    int i;
    for (i = 0; tr >= 0 && tr < TRACKS && i < HXV; i++)
        if (hv[tr][i].v.active && hv[tr][i].slot == V_OH)
            hv[tr][i].fade = 32767;
}

void hx_render(int tr, int32_t *out, uint32_t n)
{
    int32_t x[CTL];
    uint32_t i, j, tc = tight_coef();
    if (tr < 0 || tr >= TRACKS || n > CTL)
        return;
    for (i = 0; i < HXV; i++) {
        if (!hv[tr][i].v.active)
            continue;
        for (j = 0; j < n; j++)
            x[j] = 0;
        MODEL[hv[tr][i].model].render(&hv[tr][i].t, &hv[tr][i].v, x, n);
        for (j = 0; j < n; j++) {
            int32_t y = (int32_t)(((int64_t)(x[j] * 4 + 5) * hv[tr][i].gain) >> 17);   /* (the models round down
                                                    * three times, ~5/4 of a step: a big trim would make that a DC) */
            if (hv[tr][i].fade) {                  /* a choked open hat: gone in ~10 ms */
                y = (int32_t)(((int64_t)y * hv[tr][i].fade) >> 15);
                hv[tr][i].fade -= hv[tr][i].fade >> 6;
                if (hv[tr][i].fade < 64)
                    hv[tr][i].v.active = 0;
            }
            if (tc && hv[tr][i].at >= TIGHT_HOLD) {
                hv[tr][i].tgt = (int32_t)(((int64_t)hv[tr][i].tgt * tc) >> 31);
                if (hv[tr][i].tgt < 1 << 19)
                    hv[tr][i].v.active = 0;
            }
            hv[tr][i].at++;
            if (hv[tr][i].tgt < 1 << 30)
                y = (int32_t)(((int64_t)y * hv[tr][i].tgt) >> 30);
            out[j] += y;
            hv[tr][i].last = y;
        }
    }
}
