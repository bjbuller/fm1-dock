/* SPDX-License-Identifier: GPL-3.0-only */
/* The SMK-37's own controls for Drumtonic's FM-1 app (app_fm1.c includes it, after the interface): new with this
 * module, not Drumtonic's own SMK-37 app (app_smk.c: 8 channels, 16 steps).
 *
 *   pads     as drums: the bottom row BD SD CP CH OH LT MT HT; the top one RS CY, five rolls (1/8, 1/8T, 1/16, 1/16T,
 *            1/32: hold one, and the drums held repeat) and FILL. As keys: the page's 16 white keys (SEQ's steps, HOME's
 *            patterns, MIX's kits, SOUND's steps to lock), the top row 1..8
 *            SEQ opens with keys, every other page with drums; KNOB BANK turns the page's over; REC: always drums
 *   faders   the channels' levels, in three banks (FADER BANK): BD SD CP CH, OH LT MT HT, RS CY FILTER DRIVE; one takes
 *            its value over once it passes it
 *   < >      the pattern before, the one after
 *   keys     their velocity where Drumtonic hits at 100
 *
 * The pads' colours need a host with HB_PAD_RGB; one without shows its two (amber, teal). */
#ifndef HB_PAD_RGB
#define HB_PAD_RGB(r, g, b) (0x01000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
static int dt_pad_rgb(void)                     /* (the field after sound_name, in a host that has it) */
{
    const uint32_t at = (uint32_t)__builtin_offsetof(hb_host_t, sound_name) + (uint32_t)sizeof H->sound_name;
    return H->size >= at + 4u && *(const uint32_t *)(const void *)((const char *)H + at) == 1u;
}
#else
static int dt_pad_rgb(void) { return hb_pad_rgb(H); }
#endif

#define SMK_FILL 7u                             /* the top row's last */
#define SMK_ROLL0 2u
#define SMK_NROLL 5u
static const uint8_t SMK_ROLL_DIV[SMK_NROLL] = {4, 6, 8, 12, 16};   /* (hits a half note: seq_nr_div) */

static struct {
    uint16_t down, keys;                        /* the pads held; those of them pressed as keys */
    uint16_t flip;                              /* the pages whose pads KNOB BANK turned over (bit: view) */
    uint8_t fbank, fval[4], fnew;               /* the faders: their bank, where they are, moved since the last loop */
    int8_t fside[4];                            /* where the value is from the fader: 1 above, -1 below, 0 taken over */
    int16_t fshown[4];                          /* the value it took over (another control may move it since) */
    uint8_t fseen, rolling, vel, sel;           /* fseen: faders heard from; sel: 1 + the channel a pad chose */
    uint32_t led[16], led_t;                    /* the pads' lights as sent */
    uint8_t xled;
} smk;

static int32_t smk_drum(uint32_t p) { return p >= 8u ? (int32_t)p - 8 : p < 2u ? (int32_t)p + 8 : -1; }
static int32_t smk_roll_of(uint32_t p) { return p >= SMK_ROLL0 && p < SMK_ROLL0 + SMK_NROLL ? (int32_t)(p - SMK_ROLL0) : -1; }
static uint32_t smk_as_keys(void) { return !rec && (((ui.view == V_STEPS) ^ (smk.flip >> ui.view & 1u)) != 0u); }

static uint32_t smk_roll(void)                  /* the drums held with a roll pad (nr_keys, each loop) */
{
    uint32_t p, m = 0, r = SMK_NROLL;
    int32_t c;
    if (!dt_smk) return 0;
    for (p = SMK_ROLL0; p < SMK_ROLL0 + SMK_NROLL; p++)   /* (two held: the faster) */
        if ((smk.down & ~smk.keys) >> p & 1u) r = p - SMK_ROLL0;
    if (r < SMK_NROLL && !ui.ask) {
        seq_nr_div = SMK_ROLL_DIV[r];
        seq_nr_vel = smk.vel;
        smk.rolling = 1;
        for (p = 0; p < 16u; p++)
            if ((c = smk_drum(p)) >= 0 && ((smk.down & ~smk.keys) >> p & 1u)) m |= 1u << c;
    } else if (smk.rolling) {                   /* (ARP's NOTE REPEAT as it was) */
        smk.rolling = 0;
        seq_nr_div = NR_DIV[ui.nr_rate];
        seq_nr_vel = 100;
    }
    return m;
}
static uint32_t smk_rolls(void)                 /* a roll pad held */
{
    return (smk.down & ~smk.keys) >> SMK_ROLL0 & ((1u << SMK_NROLL) - 1u);
}

static void smk_pad(uint32_t p, uint32_t vel)   /* from midi(), as it comes: a drum sounds without waiting for the screen */
{
    const uint16_t b = (uint16_t)(1u << p);
    int32_t c;
    if (vel) {
        if (smk.down & b) return;
        smk.down |= b;
        if (smk_as_keys()) {                    /* a white key: it goes the keys' way (ui_input) */
            smk.keys |= b;
            dt_event(HB_EV_KEY_DOWN | WHITE[p], (int32_t)vel);
            return;
        }
        smk.keys &= (uint16_t)~b;
        if ((c = smk_drum(p)) >= 0) {
            smk.vel = (uint8_t)vel;
            smk.sel = (uint8_t)(c + 1);         /* (smk_input chooses it) */
            if (smk_rolls() && !ui.ask) {       /* its first hit is the roll's */
                seq_nr_vel = (uint8_t)vel;
                ui.nr_new |= (uint16_t)(1u << c);
                seq_nr_req[c]++;
            } else {
                hit((uint32_t)c, vel, 0, 1);    /* (1: the host sends the pad's own note out) */
            }
        } else if (p == SMK_FILL) {
            ui.fill = mot_fill = 1;
        }
    } else if (smk.down & b) {
        smk.down &= (uint16_t)~b;
        if (smk.keys & b) dt_event(HB_EV_KEY_UP | WHITE[p], 0);
        else if (p == SMK_FILL) ui.fill = mot_fill = (uint8_t)(ui.btn >> BTN_SEL & 1u);
        smk.keys &= (uint16_t)~b;
    }
}

/* ---- the faders */
#define SMK_NFBANK 3u
static const pref_t SMK_FADER[SMK_NFBANK][4] = {
    {{R_LEVEL, 0}, {R_LEVEL, 1}, {R_LEVEL, 2}, {R_LEVEL, 3}},
    {{R_LEVEL, 4}, {R_LEVEL, 5}, {R_LEVEL, 6}, {R_LEVEL, 7}},
    {{R_LEVEL, 8}, {R_LEVEL, 9}, {R_FX, FX_M_FILTER}, {R_FX, FX_M_DRIVE}}};
static const char *const SMK_FBANK_NAME[SMK_NFBANK] = {"FADERS: BD SD CP CH", "FADERS: OH LT MT HT", "FADERS: RS CY FILT DRIVE"};

static int32_t smk_fget(const pref_t *r)
{
    return r->kind == R_LEVEL ? (int32_t)kit.pat[r->a].p[P_LEVEL] : (int32_t)fx_get(kitx + X_FX, r->a);
}
static void smk_fader(uint32_t f)
{
    const pref_t *r = &SMK_FADER[smk.fbank][f];
    const int32_t max = r->kind == R_LEVEL ? 127 : FX_P[r->a].max, v = smk.fval[f] * max / 127, cur = smk_fget(r);
    char s[32], *q;
    if (!smk.fside[f] && cur != smk.fshown[f]) smk.fside[f] = (int8_t)(cur > v ? 1 : -1);   /* (moved elsewhere) */
    if (smk.fside[f]) {
        const int32_t d = cur - v;
        if (smk.fside[f] == 2) smk.fside[f] = (int8_t)(d > 0 ? 1 : -1);   /* (its first move: from which side) */
        if ((d < 0 ? -d : d) > 3 && (d > 0) == (smk.fside[f] > 0)) {
            q = catn(cat(cat(s, r->kind == R_LEVEL ? kit.ch[r->a] : FX_P[r->a].name), " AT "), cur);
            cat(q, d > 0 ? ": GO UP" : ": GO DOWN");
            say(s);
            return;
        }
        smk.fside[f] = 0;
    }
    smk.fshown[f] = (int16_t)v;
    if (v == cur) return;
    undo_event(UK_KNOB + 8u + f, 1000u, r->kind == R_LEVEL ? "LEVEL" : FX_P[r->a].name);
    if (r->kind == R_LEVEL) {
        kit.pat[r->a].p[P_LEVEL] = (uint8_t)v;
        mot_kit_changed(r->a);
        if (mot_touch(r->a, P_LEVEL) < 0) say("MOTION FULL");
    } else {
        fx_set(kitx + X_FX, r->a, (uint32_t)v);
        fx_apply();
    }
    kit_edited = 1;
    catn(cat(cat(s, r->kind == R_LEVEL ? kit.ch[r->a] : FX_P[r->a].name), " "), v);
    say(s);
}

/* the host's MIDI from the board itself: 1, taken */
static int smk_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (!dt_smk) return 0;
    if ((st == 0x99u || st == 0x89u) && d1 >= 36u && d1 <= 51u) {
        smk_pad(d1 >= 44u ? d1 - 44u : d1 - 36u + 8u, st == 0x99u ? d2 & 127u : 0u);
        return 1;
    }
    if (st == 0xB0u && d1 >= 70u && d1 <= 73u) {
        const uint8_t b = (uint8_t)(1u << (d1 - 70u));
        smk.fval[d1 - 70u] = (uint8_t)(d2 & 127u);
        smk.fnew |= b;
        smk.fseen |= b;
        return 1;
    }
    return 0;
}

static void smk_step(int32_t d)                 /* < >: the pattern before, after */
{
    int32_t p = (int32_t)(seq_list_n() >= 2u ? seq.pat : set.pat) + d;
    if (sr_busy()) return;                      /* (a song being recorded: its own keys) */
    p = p < 0 ? 0 : p >= (int32_t)SEQ_NPAT ? (int32_t)SEQ_NPAT - 1 : p;
    pick_begin();
    seq_pattern((uint32_t)p);
    set.pat = (uint8_t)p;
    ui.pbank = (uint8_t)(p / 16);
    ui.held = -1;
    pick_end();
    big_n("PATTERN", "P", p + 1);
}
static void smk_button(uint32_t id)             /* from ui(): KNOB BANK, FADER BANK, < > */
{
    uint32_t f;
    if (ui.ask) return;
    if (id == HB_BTN_KNOB_BANK) {
        if (rec) { say("REC: PADS ARE DRUMS"); return; }
        smk.flip ^= (uint16_t)(1u << ui.view);
        say(smk_as_keys() ? "PADS: THIS PAGE'S KEYS" : "PADS: DRUMS");
    } else if (id == HB_BTN_FADER_BANK) {
        smk.fbank = (uint8_t)((smk.fbank + 1u) % SMK_NFBANK);
        for (f = 0; f < 4u; f++) smk.fside[f] = 2;
        say(SMK_FBANK_NAME[smk.fbank]);
    } else if (id == HB_BTN_LEFT) smk_step(-1);
    else if (id == HB_BTN_RIGHT) smk_step(1);
}
static void smk_input(void)                     /* each loop, before ui_input */
{
    uint32_t f;
    if (!dt_smk) return;
    if (smk.sel) {                              /* the drum last played is the one chosen (SEQ's steps, SOUND) */
        const uint32_t c = smk.sel - 1u;
        smk.sel = 0;
        if (c != set.ch && !ui.ask && !lib_on() && ui.held < 0) set.ch = (uint8_t)c;
    }
    for (f = 0; smk.fnew; f++)
        if (smk.fnew >> f & 1u) { smk.fnew &= (uint8_t)~(1u << f); if (!ui.ask) smk_fader(f); }
}

/* ---- the lights */
static uint32_t smk_dim(uint32_t c, uint32_t of, uint32_t rgb)   /* channel c's colour at of / 32 */
{
    return rgb ? HB_PAD_RGB(CH_RGB[c][0] * of / 32u, CH_RGB[c][1] * of / 32u, CH_RGB[c][2] * of / 32u) : of >= 16u ? 1u : of >= 5u ? 2u : 0u;
}
static uint32_t smk_grey(uint32_t v, uint32_t rgb) { return rgb ? HB_PAD_RGB(v, v, v) : v >= 100u ? 1u : v >= 30u ? 2u : 0u; }
static void smk_leds(void)
{
    const uint32_t rgb = (uint32_t)dt_pad_rgb(), keys = smk_as_keys(), pat = cur_pat();
    uint32_t p, v, x, i;
    if (!dt_smk || fm1_ms - smk.led_t < 20u) return;
    smk.led_t = fm1_ms;
    for (p = 0; p < 16u; p++) {
        const int32_t c = smk_drum(p);
        if (keys && (ui.view == V_STEPS || ui.view == V_SOUND) && one_ch()) {   /* the steps */
            const uint32_t st = ui.spage * 16u + p;
            if (st >= track_len(pat, set.ch)) v = smk_grey(0, rgb);
            else {
                const uint32_t s = seq_get(pat, set.ch, st);
                v = s == STEP_ACC ? smk_dim(set.ch, 32, rgb) : s != STEP_OFF ? smk_dim(set.ch, 11, rgb) : smk_grey(st % 4u ? 0 : 10, rgb);
                if (rgb && s == STEP_ACC) v = HB_PAD_RGB(128u + CH_RGB[set.ch][0] / 2u, 128u + CH_RGB[set.ch][1] / 2u, 128u + CH_RGB[set.ch][2] / 2u);
                if ((seq.run && seq_pos[set.ch] == st) || ui.held == (int8_t)st) v = smk_grey(170, rgb);
            }
        } else if (keys) {                      /* patterns, kits, LFOs: as the white keys' LEDs would be */
            const uint64_t b = (uint64_t)1 << KEY_LED(WHITE[p]);
            v = led_on & b ? smk_grey(170, rgb) : led_glow & b ? smk_grey(30, rgb) : smk_grey(0, rgb);
        } else if (c >= 0) {
            const uint32_t silent = (seq.mute >> c & 1u) || (seq.solo && !(seq.solo >> c & 1u));
            v = smk_dim((uint32_t)c, !silent && fm1_ms - hit_ms[c] < 80u ? 32u : silent ? 1u : (uint32_t)c == set.ch ? 9u : 3u, rgb);
        } else if (p == SMK_FILL) {
            v = rgb ? (ui.fill ? HB_PAD_RGB(255, 140, 0) : HB_PAD_RGB(40, 20, 0)) : ui.fill ? 1u : 0u;
        } else {
            v = smk_grey(smk_rolls() >> (uint32_t)smk_roll_of(p) & 1u ? 170u : 14u, rgb);
        }
        if (v != smk.led[p]) { smk.led[p] = v; H->led(HB_LED_PAD(p), v); }
    }
    x = keys | (uint32_t)(smk.fbank != 0u) << 1 | (uint32_t)(set.pat > 0u) << 2 | (uint32_t)(set.pat + 1u < SEQ_NPAT) << 3;
    for (i = 0; i < 4u; i++)
        if ((x ^ smk.xled) >> i & 1u) H->led(HB_LED_XBTN(HB_BTN_KNOB_BANK + i), x >> i & 1u);
    smk.xled = (uint8_t)x;
}
static void smk_again(void)                     /* every light again (back from the host's module list) */
{
    uint32_t i;
    for (i = 0; i < 16u; i++) smk.led[i] = ~0u;
    smk.xled = 0;
    if (dt_smk) for (i = 0; i < 4u; i++) H->led(HB_LED_XBTN(HB_BTN_KNOB_BANK + i), 0);
}
