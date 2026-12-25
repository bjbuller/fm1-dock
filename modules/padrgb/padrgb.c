/* SPDX-License-Identifier: GPL-3.0-only */
/* PADRGB: a test of the SMK-37's pad colors (HB_PAD_RGB). Silent. On a host without HB_PAD_RGB the pads stay dark.
 *   SELECT / KNOB1   the page: HUES, NAMED, RAMPS, DIM, CHASE
 *   KNOB2            the brightness (5..100 %)
 *   pads             a hit shows the press in the pad's own hue (brighter with velocity) */
#include "hb_module.h"

static const hb_host_t *H;

#define NPAGE 5u
static const char *const PAGE[NPAGE] = {"HUES", "NAMED", "RAMPS", "DIM", "CHASE"};
static const char *const HINT[NPAGE] = {
    "16 steps round the color wheel", "top: red orng yel lime grn teal cyan sky",
    "top: white 0..100%  bottom: red", "top: 1..8 of 255  bottom: 12..96", "a light running round"};
/* NAMED: top row red orange yellow lime green teal cyan sky; bottom blue indigo purple magenta pink brown white warm */
static const uint8_t NAMED[16][3] = {
    {255, 0, 0}, {255, 80, 0}, {255, 200, 0}, {140, 255, 0}, {0, 255, 0}, {0, 255, 120}, {0, 220, 255}, {0, 120, 255},
    {0, 0, 255}, {60, 0, 255}, {150, 0, 255}, {255, 0, 200}, {255, 60, 120}, {120, 40, 8}, {255, 255, 255},
    {255, 170, 90}};
static const char *const NAMED_B = "bottom: blue indg purp mag pink brwn wht warm";

static uint32_t page, bright = 60, drawn_page = ~0u, drawn_bright = ~0u, chase_pos, chase_t;
static uint32_t lit[16];

static void hue(uint32_t i, uint32_t *r, uint32_t *g, uint32_t *b)   /* i of 16 round the wheel, full saturation */
{
    uint32_t h = i * 1536u / 16u, x = h % 256u;
    switch (h / 256u) {
    case 0: *r = 255; *g = x; *b = 0; break;
    case 1: *r = 255 - x; *g = 255; *b = 0; break;
    case 2: *r = 0; *g = 255; *b = x; break;
    case 3: *r = 0; *g = 255 - x; *b = 255; break;
    case 4: *r = x; *g = 0; *b = 255; break;
    default: *r = 255; *g = 0; *b = 255 - x; break;
    }
}

static void set(uint32_t p, uint32_t r, uint32_t g, uint32_t b, uint32_t scale)
{
    uint32_t c = HB_PAD_RGB(r * scale / 100u, g * scale / 100u, b * scale / 100u);
    if (lit[p] != c) { lit[p] = c; H->led(HB_LED_PAD(p), c); }
}

static void show(void)
{
    uint32_t p, r, g, b;
    for (p = 0; p < 16u; p++) {
        switch (page) {
        case 0: hue(p, &r, &g, &b); set(p, r, g, b, bright); break;
        case 1: set(p, NAMED[p][0], NAMED[p][1], NAMED[p][2], bright); break;
        case 2:
            if (p < 8u) set(p, 255, 255, 255, (p + 1u) * 100u / 8u * bright / 100u);
            else set(p, 255, 0, 0, (p - 7u) * 100u / 8u * bright / 100u);
            break;
        case 3:                                 /* the lowest levels, unscaled: where cheap LEDs flicker or tint */
            if (p < 8u) set(p, p + 1u, p + 1u, p + 1u, 100);
            else set(p, (p - 7u) * 12u, (p - 7u) * 12u, (p - 7u) * 12u, 100);
            break;
        default: {
            static const uint8_t RING[16] = {0, 1, 2, 3, 4, 5, 6, 7, 15, 14, 13, 12, 11, 10, 9, 8};
            uint32_t k;
            for (k = 0; k < 16u && RING[k] != p; k++) {}
            uint32_t d = (k + 16u - chase_pos) % 16u;
            hue(chase_pos, &r, &g, &b);
            set(p, r, g, b, d == 0u ? bright : d == 15u ? bright / 3u : d == 14u ? bright / 10u : 0u);
            break;
        }
        }
    }
}

static void note(uint32_t ch, uint32_t key, uint32_t vel) { (void)ch; (void)key; (void)vel; }
static void cc(uint32_t ch, uint32_t num, uint32_t val) { (void)ch; (void)num; (void)val; }
static void render(int32_t *out, uint32_t n) { (void)out; (void)n; }

static void ui(uint32_t ev, int32_t arg)
{
    if (HB_EV_KIND(ev) != HB_EV_ENC)
        return;
    if (HB_EV_ID(ev) == HB_ENC_SELECT || HB_EV_ID(ev) == HB_ENC_KNOB1) {
        int32_t q = (int32_t)page + (arg > 0 ? 1 : -1);
        page = (uint32_t)(q < 0 ? (int32_t)NPAGE - 1 : q >= (int32_t)NPAGE ? 0 : q);
    } else if (HB_EV_ID(ev) == HB_ENC_KNOB2) {
        int32_t v = (int32_t)bright + arg * 5;
        bright = (uint32_t)(v < 5 ? 5 : v > 100 ? 100 : v);
    }
}

static void draw(uint32_t full)
{
    uint32_t now = H->ticks();
    if (full) {
        uint32_t p;
        H->fill(0, HB_TOP, 240, 240 - HB_TOP, 0);
        H->text(0, 40, 240, 0, "PAD COLOR TEST", HB_RGB(90, 90, 90), 1);
        H->text(0, 214, 240, 0, hb_pad_rgb(H) ? "SELECT: page   K2: brightness" : "this host has no HB_PAD_RGB",
                hb_pad_rgb(H) ? HB_RGB(90, 90, 90) : HB_RGB(255, 80, 80), 1);
        drawn_page = drawn_bright = ~0u;
        for (p = 0; p < 16u; p++) lit[p] = 0;  /* (the host may have cleared them) */
    }
    if (page == 4u && now - chase_t > 24000000u / 12u) {   /* ~12 steps a second */
        chase_t = now;
        chase_pos = (chase_pos + 1u) % 16u;
    }
    show();
    if (page != drawn_page) {
        drawn_page = page;
        H->fill(0, 80, 240, 110, 0);
        H->text(0, 90, 240, 1, PAGE[page], 0xFFFFu, 1);
        H->text(0, 140, 240, 0, HINT[page], HB_RGB(180, 180, 180), 1);
        if (page == 1u) H->text(0, 160, 240, 0, NAMED_B, HB_RGB(180, 180, 180), 1);
        drawn_bright = ~0u;
    }
    if (bright != drawn_bright) {
        char b[16] = "BRIGHT 000 %";
        drawn_bright = bright;
        b[7] = (char)('0' + bright / 100u % 10u); b[8] = (char)('0' + bright / 10u % 10u); b[9] = (char)('0' + bright % 10u);
        H->fill(0, 186, 240, 20, 0);
        H->text(0, 188, 240, 0, b, HB_RGB(180, 140, 255), 1);
    }
}

static int init(const hb_host_t *h)
{
    uint32_t p;
    H = h;
    for (p = 0; p < 16u; p++) lit[p] = 0;
    H->log("padrgb: ready");
    return 0;
}

static void release(void)
{
    uint32_t p;
    for (p = 0; p < 16u; p++) lit[p] = 0;     /* (the host clears the pads at a module switch) */
}

HB_DESC = {HB_ABI, "PADRGB", init, release, note, cc, render, ui, draw, 0, 0, 0, 0};
