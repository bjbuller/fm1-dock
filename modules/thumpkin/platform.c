/* SPDX-License-Identifier: GPL-3.0-only */
/* THUMPKIN on fm1-dock: the module's descriptor, and foma's platform calls (fm1.h) on the host's table.
 *
 *   the screen    a framebuffer of the whole screen (HB_F_SCREEN: all of it is the module's); what changed goes to
 *                 the host's blit after each pass of loop(), as foma's fm1.c sends it. Drawing as foma's
 *                 common.c; the text and the pictures are THUMPKIN's own (art.h)
 *   the panel     HB_F_PANEL: every key and button is an event (ui()); a pass of loop() sees what happened since the
 *                 one before, as foma's button_pressed() does. The SMK-37's own four buttons too (HB_F_XBTN)
 *   the pads      an SMK-37's pads come as notes 36..51 on channel 10; their lights any color (HB_PAD_RGB), on
 *                 a host before that HB_LED_PAD's three states
 *   MIDI          in: a queue for loop(); clock and transport to clock.inc, in the audio interrupt (HB_F_MIDI_RT).
 *                 Out: a queue too, sent from the main loop (audio() queues what it sends)
 *   the song      the module's flash banks: song 1 in 1 and 2, song 2 in 3 and 4 (song_t is ~14 KiB); SAVE only when stopped
 *   the kits      the data packs THUMPKIT, THUMPKIT2 .. THUMPKIT8 (thumpkit.py), found by name
 *
 * The app (main.c) runs from draw(): setup() once in init(), then loop() every time the host draws. */
#include "groove.h"
#include "hb_module.h"

static const hb_host_t *H;
uint8_t board_smk;

void *memcpy(void *d, const void *s, unsigned n); /* (modules/lib/hb_lib.c) */
void *memset(void *d, int c, unsigned n);

/* ---- time */
uint32_t millis(void) { return H->ms(); }
uint32_t micros(void) { return H->ticks() / 24u; }

/* ---- the panel: events as they come (ui()), and what a pass of loop() sees */
static uint32_t in_keys, in_btns;                  /* held now */
static uint32_t ev_kdown, ev_kup, ev_bdown, ev_bup; /* since the last pass */
static int32_t ev_enc[ENC_COUNT];
static uint32_t ps_kdown, ps_kup, ps_bdown, ps_bup; /* this pass's */
static int32_t ps_enc[ENC_COUNT];
static uint8_t key_vel[KEY_COUNT];
static uint32_t ev_pads, ps_pads, ps_padsup;
static void pads_pass(void);
static uint8_t pad_vel[PAD_COUNT];

static void hb_ui(uint32_t ev, int32_t arg)
{
    uint32_t id = HB_EV_ID(ev);
    switch (HB_EV_KIND(ev)) {
    case HB_EV_KEY_DOWN:
        if (id < KEY_COUNT) {
            in_keys |= 1u << id;
            ev_kdown |= 1u << id;
            key_vel[id] = (uint8_t)(arg > 0 && arg < 128 ? arg : 100);
        }
        break;
    case HB_EV_KEY_UP:
        if (id < KEY_COUNT) {
            in_keys &= ~(1u << id);
            ev_kup |= 1u << id;
        }
        break;
    case HB_EV_BTN_DOWN:
        if (id < BTN_COUNT) {
            in_btns |= 1u << id;
            ev_bdown |= 1u << id;
        }
        break;
    case HB_EV_BTN_UP:
        if (id < BTN_COUNT) {
            in_btns &= ~(1u << id);
            ev_bup |= 1u << id;
        }
        break;
    case HB_EV_ENC:
        if (id < ENC_COUNT)
            ev_enc[id] += arg;
        break;
    default:
        break;
    }
}

static void pass_begin(void)                       /* what loop() sees this pass */
{
    int e;
    ps_kdown = ev_kdown, ps_kup = ev_kup, ps_bdown = ev_bdown, ps_bup = ev_bup, ps_pads = ev_pads, ps_padsup = 0;
    ev_kdown = ev_kup = ev_bdown = ev_bup = ev_pads = 0;
    for (e = 0; e < ENC_COUNT; e++) {
        ps_enc[e] = ev_enc[e];
        ev_enc[e] = 0;
    }
    pads_pass();
}

uint32_t keys(void) { return in_keys; }
int key_held(int k) { return k >= 0 && k < KEY_COUNT && (in_keys >> k & 1u); }
int key_pressed(int k) { return k >= 0 && k < KEY_COUNT && (ps_kdown >> k & 1u); }
int key_released(int k) { return k >= 0 && k < KEY_COUNT && (ps_kup >> k & 1u); }
int key_velocity(int k) { return k >= 0 && k < KEY_COUNT && key_vel[k] ? key_vel[k] : 100; }
uint32_t buttons(void) { return in_btns; }
int button_held(int b) { return b >= 0 && b < BTN_COUNT && (in_btns >> b & 1u); }
int button_pressed(int b) { return b >= 0 && b < BTN_COUNT && (ps_bdown >> b & 1u); }
int button_released(int b) { return b >= 0 && b < BTN_COUNT && (ps_bup >> b & 1u); }
int32_t encoder(int e) { return e >= 0 && e < ENC_COUNT ? ps_enc[e] : 0; }
int pad_pressed(int p) { return p >= 0 && p < PAD_COUNT && (ps_pads >> p & 1u); }
int pad_released(int p) { return p >= 0 && p < PAD_COUNT && (ps_padsup >> p & 1u); }
int pad_velocity(int p) { return p >= 0 && p < PAD_COUNT && pad_vel[p] ? pad_vel[p] : 100; }

static int8_t fader_v[FADER_COUNT] = {-1, -1, -1, -1};
int fader(int i) { return i >= 0 && i < FADER_COUNT ? fader_v[i] : -1; }

/* ---- the LEDs: sent only when they change (and all of them again after the host's module list) */
#define LED_N 64u                                  /* 0..13 buttons, 14..40 keys, 41.. the SMK's own (below) */
static uint8_t led_want[LED_N], led_sent[LED_N];
static uint32_t pad_want[PAD_COUNT], pad_sent[PAD_COUNT]; /* 0..2, or HB_PAD_RGB */
static uint32_t led_id(uint32_t i) { return i < 41u ? i : HB_LED_XBTN(HB_BTN_KNOB_BANK + (i - 41u)); }
void led_button(int b, int on)
{
    if (b >= 0 && b < 14)
        led_want[b] = (uint8_t)(on != 0);
    else if (b >= BTN_KNOB_BANK && b <= BTN_RIGHT)
        led_want[41 + b - BTN_KNOB_BANK] = (uint8_t)(on != 0);
}
void led_key(int k, int on)
{
    if (k >= 0 && k < KEY_COUNT)
        led_want[14 + k] = (uint8_t)(on != 0);
}
void pad_light(int p, int level, uint32_t rgb)
{
    (void)rgb;
    if (p >= 0 && p < PAD_COUNT)
        pad_want[p] = level < 0 ? 0u : level > 2 ? 2u : (uint32_t)level;
#ifdef HB_PAD_RGB                                  /* (built against an fm1-dock that has the pads' colors) */
    if (p >= 0 && p < PAD_COUNT && hb_pad_rgb(H))
        pad_want[p] = HB_PAD_RGB(rgb >> 16, rgb >> 8, rgb);
#endif
}
static void leds_send(int all)
{
    uint32_t i;
    for (i = 0; i < 45u; i++)
        if (all || led_want[i] != led_sent[i]) {
            if (i >= 41u && !board_smk)
                continue;
            H->led(led_id(i), led_want[i]);
            led_sent[i] = led_want[i];
        }
    for (i = 0; board_smk && i < PAD_COUNT; i++)
        if (all || pad_want[i] != pad_sent[i]) {
            H->led(HB_LED_PAD(i), pad_want[i]);
            pad_sent[i] = pad_want[i];
        }
}

/* ---- the screen: the framebuffer, pixels byte-swapped as the panel takes them; fb_y0..fb_y1 what changed */
#include "art.h"
static uint16_t fb[SCREEN_W * SCREEN_H];
static int fb_y0 = SCREEN_H, fb_y1 = 0, fb_x0 = SCREEN_W, fb_x1 = 0;
static inline uint16_t fb_swap(uint32_t c) { return (uint16_t)(((c >> 8) & 0xFFu) | ((c & 0xFFu) << 8)); }
static void fb_dirty(int x0, int y0, int x1, int y1)
{
    if (x0 < fb_x0) fb_x0 = x0 < 0 ? 0 : x0;
    if (x1 > fb_x1) fb_x1 = x1 > SCREEN_W ? SCREEN_W : x1;
    if (y0 < fb_y0) fb_y0 = y0;
    if (y1 > fb_y1) fb_y1 = y1;
}
#define FB_STRIP 24
#define FB_NARROW 64                               /* a change no wider than this is sent alone: the playhead, a tile */
static void midi_pump(void);
static void fb_flush(void)
{
    static uint16_t part[FB_NARROW * FB_STRIP];
    int w = fb_x1 - fb_x0;
    for (int y = fb_y0; y < fb_y1; y += FB_STRIP) { /* (the host sends such strips itself: no slower) */
        int h = fb_y1 - y < FB_STRIP ? fb_y1 - y : FB_STRIP;
        if (w > 0 && w <= FB_NARROW) {
            for (int j = 0; j < h; j++)
                memcpy(part + j * w, fb + (y + j) * SCREEN_W + fb_x0, (unsigned)w * 2u);
            H->blit(fb_x0, y, w, h, part);
        } else
            H->blit(0, y, SCREEN_W, h, fb + y * SCREEN_W);
        midi_pump();
    }
    fb_y0 = SCREEN_H, fb_x0 = SCREEN_W;
    fb_y1 = fb_x1 = 0;
}

void rect(int x, int y, int w, int h, uint16_t color)
{
    int x1 = x + w, y1 = y + h, i, j;
    uint16_t c = fb_swap(color);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x >= x1 || y >= y1)
        return;
    for (j = y; j < y1; j++)
        for (i = x; i < x1; i++)
            fb[j * SCREEN_W + i] = c;
    fb_dirty(x, y, x1, y1);
    midi_pump();
}
void clear(uint16_t color) { rect(0, 0, SCREEN_W, SCREEN_H, color); }
void pixel(int x, int y, uint16_t color)
{
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H) {
        fb[y * SCREEN_W + x] = fb_swap(color);
        fb_dirty(x, y, x + 1, y + 1);
    }
}
void frame(int x, int y, int w, int h, uint16_t color)
{
    rect(x, y, w, 1, color);
    rect(x, y + h - 1, w, 1, color);
    rect(x, y, 1, h, color);
    rect(x + w - 1, y, 1, h, color);
}
void line(int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, guard = 2000;
    while (guard--) {
        int e2 = 2 * err;
        pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
/* two colors mixed: k of 16 parts of b */
uint16_t blend(uint16_t a, uint16_t b, int k)
{
    int r = a >> 11, g = a >> 5 & 63, l = a & 31;
    r += (((b >> 11) - r) * k + 8) >> 4, g += (((b >> 5 & 63) - g) * k + 8) >> 4, l += (((b & 31) - l) * k + 8) >> 4;
    return (uint16_t)(r << 11 | g << 5 | l);
}
static const uint8_t TONE[4] = {0, 5, 11, 16};      /* art.h's tones, of 16 */
/* a picture of art.h, its tones 1..3 from lo to hi; 0 is clear. Rows from y1 on are left out */
static void picture(int x, int y, const uint8_t *d, int rows, int y1, uint16_t lo, uint16_t hi)
{
    uint16_t tone[4];
    for (int k = 0; k < 4; k++)
        tone[k] = fb_swap(blend(lo, hi, TONE[k]));
    for (int j = 0; j < rows && y + j < y1; j++) {
        int n = d[1];
        uint16_t *o = fb + (y + j) * SCREEN_W + x + d[0];
        d += 2;
        for (int i = 0; i < n; i++) {
            int v = d[i >> 2] >> (6 - 2 * (i & 3)) & 3;
            if (v)
                o[i] = tone[v];
        }
        d += (n + 3) >> 2;
    }
    midi_pump();
}
void emblem(int x, int y, int i, uint16_t lo, uint16_t hi)
{
    picture(x, y, ART_EMBLEM[i & 7], 56, SCREEN_H, lo, hi);
    fb_dirty(x, y, x + 52, y + 56);
}
void dwarf(int x, int y, int y1, uint16_t lo, uint16_t hi)
{
    picture(x, y, ART_DWARF, 128, y1, lo, hi);
    fb_dirty(x, y, x + 128, y1);
}
void march(int y, uint16_t lo, uint16_t hi)
{
    picture(0, y, ART_MARCH, 28, SCREEN_H, lo, hi);
    fb_dirty(0, y, SCREEN_W, y + 28);
}

static const glyph_t *glyph(int big, uint32_t ch)
{
    if (big && ch >= 'a' && ch <= 'z')
        ch -= 32u;                                 /* the big font has capitals only */
    if (ch < 32u || ch > (big ? 95u : 126u))
        ch = '?';
    return (big ? TH_L_G : TH_S_G) + (ch - 32u);
}
int text(int x, int y, const char *s, uint16_t color, int font)
{
    int big = font == FONT_BIG, from = x, y1 = y + (big ? 32 : 16);
    for (; *s; s++) {
        const glyph_t *g = glyph(big, (uint8_t)*s);
        const uint8_t *d = (big ? TH_L : TH_S) + g->at;
        int i = 0;
        for (int gy = 0; gy < g->h; gy++)
            for (int gx = 0; gx < g->w; gx++, i++) {
                int v = d[i >> 2] >> (6 - 2 * (i & 3)) & 3, px = x + g->x + gx, py = y + g->y + gy;
                if (v && (unsigned)px < SCREEN_W && (unsigned)py < SCREEN_H) {
                    uint16_t *o = &fb[py * SCREEN_W + px];
                    *o = fb_swap(v == 3 ? color : blend(fb_swap(*o), color, TONE[v]));
                }
            }
        x += g->adv;
    }
    fb_dirty(from - 2, y < 0 ? 0 : y, x + 2, y1 > SCREEN_H ? SCREEN_H : y1);
    midi_pump();
    return x;
}
int text_width(const char *s, int font)
{
    int n = 0;
    for (; *s; s++)
        n += glyph(font == FONT_BIG, (uint8_t)*s)->adv;
    return n;
}
int text_height(int font) { return font == FONT_BIG ? 32 : 16; }

/* ---- MIDI in: a queue for loop() (the pads and faders of an SMK-37 taken out first) */
#define MQ 64u
static uint32_t mq[MQ];
static volatile uint32_t mq_r, mq_w;
static void clock_in_rt(uint32_t st);
/* a pad struck fast bounces: the dock sends a second strike a few ms after the first, often a weak one. Not taken:
 * one within 35 ms of the last, or within 80 ms and under half as hard. (Fast hands are 60 ms apart and more, a hit
 * like the one before.) A let-go counts once the pad has stayed up for 20 ms */
#define PAD_BOUNCE 35u
#define PAD_GHOST 80u
#define PAD_UP 20u
static uint32_t pad_at[PAD_COUNT], pad_up_at[PAD_COUNT];
static uint16_t in_pads, pads_going;                /* held; let go, not yet for PAD_UP */
int pad_held(int p) { return p >= 0 && p < PAD_COUNT && (in_pads >> p & 1u); }
static void pads_pass(void)
{
    uint32_t now = millis();
    for (uint32_t p = 0; p < PAD_COUNT; p++)
        if ((pads_going >> p & 1u) && now - pad_up_at[p] >= PAD_UP) {
            pads_going &= (uint16_t)~(1u << p);
            in_pads &= (uint16_t)~(1u << p);
            ps_padsup |= 1u << p;
        }
}
static void pad_in(uint32_t p, uint32_t vel)
{
    uint32_t now = millis(), dt = now - pad_at[p];
    if (!vel) {
        pads_going |= (uint16_t)(1u << p);
        pad_up_at[p] = now;
        return;
    }
    pads_going &= (uint16_t)~(1u << p);
    in_pads |= (uint16_t)(1u << p);
    if (pad_vel[p] && (dt < PAD_BOUNCE || (dt < PAD_GHOST && vel * 2u < pad_vel[p])))
        return;
    pad_at[p] = now;
    pad_vel[p] = (uint8_t)vel;
    ev_pads |= 1u << p;
}
static void hb_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (st >= 0xF8u) {                             /* clock and transport: the audio interrupt (HB_F_MIDI_RT) */
        clock_in_rt(st);
        return;
    }
    if (board_smk && (st == 0x99u || st == 0x89u) && d1 >= 36u && d1 <= 51u) {   /* a pad */
        pad_in(d1 >= 44u ? d1 - 44u : d1 - 36u + 8u, st == 0x99u ? d2 : 0);
        return;
    }
    if (board_smk && (st & 0xF0u) == 0xB0u && d1 >= 70u && d1 <= 73u) {          /* a fader */
        fader_v[d1 - 70u] = (int8_t)d2;
        return;
    }
    if (mq_w - mq_r < MQ) {
        mq[mq_w % MQ] = st | d1 << 8 | d2 << 16;
        mq_w++;
    }
}
int midi_read(uint8_t *st, uint8_t *d1, uint8_t *d2)
{
    uint32_t m;
    if (mq_r == mq_w)
        return 0;
    m = mq[mq_r % MQ];
    mq_r++;
    *st = (uint8_t)m;
    *d1 = (uint8_t)(m >> 8);
    *d2 = (uint8_t)(m >> 16);
    return 1;
}
/* out: one queue, written by audio() and loop() (each through its own end: audio()'s in the interrupt), sent by
 * the main loop */
#define OQ 128u
static uint32_t oq_a[OQ], oq_at[OQ], oq_l[OQ];     /* (oq_at: when it is due, ticks()) */
static volatile uint32_t oqa_r, oqa_w, oql_r, oql_w;
static volatile uint8_t in_audio;
void midi_send(uint8_t st, uint8_t d1, uint8_t d2)
{
    uint32_t m = (uint32_t)st | (uint32_t)d1 << 8 | (uint32_t)d2 << 16;
    if (in_audio) {
        if (oqa_w - oqa_r < OQ) { oq_a[oqa_w % OQ] = m; oq_at[oqa_w % OQ] = H->ticks(); oqa_w++; }
    } else if (oql_w - oql_r < OQ) {
        oq_l[oql_w % OQ] = m;
        oql_w++;
    }
}
/* the clock out, at its frame of the block: ticks on the block's start alone would be up to 6 ms uneven */
static void midi_clock_out(uint8_t st, uint32_t at)
{
    if (oqa_w - oqa_r < OQ) {
        oq_a[oqa_w % OQ] = st;
        oq_at[oqa_w % OQ] = H->ticks() + at * 544u; /* (24 MHz / 44100) */
        oqa_w++;
    }
}
/* what audio() sent and is due. While drawing too: a page takes up to 60 ms, and a clock that waits for it comes in
 * bursts */
static void midi_pump(void)
{
    static uint8_t in;
    if (in || in_audio)
        return;
    in = 1;
    while (oqa_r != oqa_w && (int32_t)(H->ticks() - oq_at[oqa_r % OQ]) >= 0) {
        uint32_t m = oq_a[oqa_r % OQ];
        oqa_r++;
        H->midi_send(m & 0xFFu, m >> 8 & 0x7Fu, m >> 16 & 0x7Fu);
    }
    in = 0;
}
static void midi_flush(void)
{
    midi_pump();
    while (oql_r != oql_w) {
        uint32_t m = oq_l[oql_r % OQ];
        oql_r++;
        H->midi_send(m & 0xFFu, m >> 8 & 0x7Fu, m >> 16 & 0x7Fu);
    }
}

/* ---- the clock (foma's, clock.inc) */
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#include "clock.inc"
static uint32_t frames_out;                        /* frames rendered so far: the clock's time */
static void clock_in_rt(uint32_t st) { clock_in(st, 1, frames_out); }

/* ---- the songs: two banks each of the module's flash (fm1-dock's bank_save_n), up to HB_BANK_MAX bytes a bank: 1 and
 * 2, 3 and 4. One saved
 * when the song was shorter loads too: what was added since is 0 */
#define SLOT_BANKS 2u
int settings_load(int slot, void *p, uint32_t n)
{
    uint8_t *b = p;
    uint32_t at = 0, idx = 1 + (uint32_t)slot * SLOT_BANKS;
    if (!HB_HOST_HAS(H, bank_load_n))
        return -1;
    while (at < n) {
        uint32_t k = n - at > HB_BANK_MAX ? HB_BANK_MAX : n - at;
        int got = H->bank_load_n(idx, b + at, k);
        if (got != (int)k && (got <= 0 || got > (int)k || at + k < n))
            return -1;
        memset(b + at + got, 0, k - (uint32_t)got);
        at += k;
        idx++;
    }
    return 0;
}
int settings_save(int slot, const void *p, uint32_t n)
{
    const uint8_t *b = p;
    uint32_t at = 0, idx = 1 + (uint32_t)slot * SLOT_BANKS, need = 0;
    if (!HB_HOST_HAS(H, bank_save_n) || !HB_HOST_HAS(H, bank_free))
        return -1;
    for (uint32_t i = 0; i * HB_BANK_MAX < n; i++)   /* room for all of it, or half a song would be written */
        need += H->bank_load_n(idx + i, 0, 0) <= 0;
    if (need > H->bank_free())
        return -2;
    while (at < n) {
        uint32_t k = n - at > HB_BANK_MAX ? HB_BANK_MAX : n - at;
        if (H->bank_save_n(idx, b + at, k))
            return -1;
        at += k;
        idx++;
    }
    return 0;
}

const uint8_t *pack_data(const char *name, uint32_t *n)
{
    *n = 0;
    return HB_HOST_HAS(H, pack_find) ? (const uint8_t *)H->pack_find(name, n) : 0;
}

/* ---- sound helpers (foma's common.c) */
int32_t sine(uint32_t phase)                       /* a refined parabola, ~0.1 % */
{
    int32_t x = (int32_t)phase >> 16, ax = x < 0 ? -x : x, y, ay;
    y = (x * (32768 - ax)) >> 13;
    ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}
static const uint32_t INC_C9[12] = {815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
                                    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u};
uint32_t note_inc(int note)
{
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    return INC_C9[note % 12] >> (10 - note / 12);
}
static uint32_t random_state = 0x1234567u;
uint32_t random32(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}
void format_int(char *buf, int32_t v)
{
    char t[12];
    int n = 0, i = 0;
    uint32_t u = v < 0 ? (uint32_t)-v : (uint32_t)v;
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u);
    if (v < 0)
        buf[i++] = '-';
    while (n)
        buf[i++] = t[--n];
    buf[i] = 0;
}

/* ---- the module */
static uint8_t started;
static int hb_init(const hb_host_t *h)
{
    H = h;
    board_smk = (uint8_t)(HB_HOST_HAS(h, board) && h->board == HB_BOARD_SMK37);
    random_state ^= h->rand() | 1u;
    if (!started) {                                /* (.bss is cleared before each init: always the first time) */
        started = 1;
        setup();
    }
    fb_dirty(0, 0, SCREEN_W, SCREEN_H);
    return 0;
}
static void hb_release(void) {}
static void hb_note(uint32_t ch, uint32_t key, uint32_t vel) { hb_midi((vel ? 0x90u : 0x80u) | (ch & 15u), key & 127u, vel & 127u); }
static void hb_cc(uint32_t ch, uint32_t num, uint32_t val) { hb_midi(0xB0u | (ch & 15u), num & 127u, val & 127u); }
static void hb_render(int32_t *out, uint32_t n)
{
    in_audio = 1;
    clock_block(n, frames_out);
    audio(out, n);
    frames_out += n;
    in_audio = 0;
}
static void hb_draw(uint32_t full)
{
    if (full)
        fb_dirty(0, 0, SCREEN_W, SCREEN_H);
    pass_begin();
    loop();
    fb_flush();
    leds_send((int)full);
    midi_flush();
}

static const hb_param_t PARAMS[1] = {{"LEVEL", 0, 127, 100}};
HB_DESC = {
    .abi = HB_ABI,
    .name = "THUMPKIN",
    .init = hb_init,
    .release = hb_release,
    .note = hb_note,
    .cc = hb_cc,
    .render = hb_render,
    .ui = hb_ui,
    .draw = hb_draw,
    .params = PARAMS,
    .n_params = 0,
    .flags = HB_F_SCREEN | HB_F_PANEL | HB_F_MIDI_RT | HB_F_XBTN | HB_F_EXPR,
    .midi = hb_midi,
};
