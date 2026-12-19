/* SPDX-License-Identifier: GPL-3.0-only */
/* What OberVave's platform.c (Dinghy's) gives its obervave.c, on the fm1-dock host: copied to
 * obervave/platform.c by take.py, where obervave.c includes it (.inc here: not a module source). The panel, the time and MIDI
 * (modules/lib/hb_fm1.h); the LEDs, lit and the glow (hb_host_t.led 1 / 2); the screen: OberVave's
 * own gfx.c (its canvas and font) onto the host's fill and blit; the storage on the host's: the
 * settings in the module's settings record (240 B), the user programs and the pattern slots in its
 * banks (bank_load_n / bank_save_n, a few KB each; the bank area is shared by every module, so a
 * slot that finds no free bank is not saved, and OberVave says so). What a module cannot have:
 * OberVave 1.5's old patterns (blob_load: their conversion), the SMK-37 (BOARD_SMK37 0), 4.0's radio (OBV_RADIO 0:
 * the NETWORK page shows, and does nothing), FM-1 Mirror and the backup page (obv_nousb.inc). */
#include <stdint.h>
#define fm1_led_key hbf_led_key                 /* (hb_fm1.h's, lit only: this file's has the glow beside it) */
#include "hb_fm1.h"
#undef fm1_led_key

#ifndef APP_NAME
#define APP_NAME "OBERVAVE"
#endif
#ifndef APP_VER
#define APP_VER "4.0"
#endif
#define BOARD_SMK37 0
#define FS 44100u
#define HALF_FRAMES 256u

/* the panel by name, as Dinghy's platform.c */
enum { BTN_OCT_DOWN = 0, BTN_OCT_UP = 1, BTN_FX = 2, BTN_SEL = 3, BTN_ENV = 4, BTN_LFO = 5, BTN_EDIT = 6,
       BTN_GLO = 7, BTN_HOME = 8, BTN_SAVE = 9, BTN_ARP = 10, BTN_SEQ = 11, BTN_PLAY = 12, BTN_REC = 13 };
enum { ENC_SELECT = 0, ENC_ALGORITHM = 1, ENC_KNOB1 = 2, ENC_KNOB2 = 3, ENC_KNOB3 = 4, ENC_KNOB4 = 5, ENC_PRESETS = 6 };
#define KEY_LED(k) (14u + (k))

void *memcpy(void *d, const void *s, unsigned n);   /* (modules/lib/hb_lib.c) */
void *memset(void *d, int c, unsigned n);
static int memcmp(const void *a, const void *b, unsigned n)
{
    const uint8_t *p = a, *q = b;
    for (; n; n--, p++, q++)
        if (*p != *q)
            return *p < *q ? -1 : 1;
    return 0;
}

/* the main loop's few moments with the audio interrupt's state (the CPU's own flag, no register) */
static void fm1_irq_off(void) { __asm__ volatile("cli" ::: "memory"); }
static void fm1_irq_on(void) { __asm__ volatile("csync\n\tsti" ::: "memory"); }

/* ---- the LEDs: lit, and the glow under it */
static uint64_t obv_lit, obv_glow, obv_sent_lit, obv_sent_glow;
static void obv_led(uint32_t id)
{
    uint64_t b = (uint64_t)1 << id;
    uint32_t v = (obv_lit & b) ? 1u : (obv_glow & b) ? 2u : 0u, was = (obv_sent_lit & b) ? 1u : (obv_sent_glow & b) ? 2u : 0u;
    if (v != was) {
        H->led(id, v);
        obv_sent_lit = (obv_sent_lit & ~b) | (v == 1u ? b : 0);
        obv_sent_glow = (obv_sent_glow & ~b) | (v == 2u ? b : 0);
    }
}
static void fm1_led_key(uint32_t id, int on)
{
    if (id >= 41u) return;
    obv_lit = on ? obv_lit | (uint64_t)1 << id : obv_lit & ~((uint64_t)1 << id);
    obv_led(id);
}
static void fm1_led_key_glow(uint32_t id, int on)
{
    if (id >= 41u) return;
    obv_glow = on ? obv_glow | (uint64_t)1 << id : obv_glow & ~((uint64_t)1 << id);
    obv_led(id);
}
static void obv_leds_resend(void)               /* (back from the host's module list: every LED again) */
{
    uint32_t id;
    obv_sent_lit = ~obv_lit;
    obv_sent_glow = 0;
    for (id = 0; id < 41u; id++)
        obv_led(id);
}

/* ---- the screen: gfx.c's canvas onto the host's (blit: bytes as the panel takes them, as gfx.c makes them) */
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) { H->fill((int32_t)x, (int32_t)y, (int32_t)w, (int32_t)h, c); }
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    H->blit((int32_t)x, (int32_t)y, (int32_t)w, (int32_t)h, px);
}
#define CV_MAX (240u * 112u)                    /* (the biggest strip OberVave draws: 240 x 112; its platform.c says 120) */
#include "gfx.c"

/* ---- the storage */
#define SETTINGS_MAX (4096u - 12u)              /* (Dinghy's: a sector; OberVave sizes its program sectors by it) */
/* the settings: the host's settings record (240 B), or the module's first bank if they outgrow it */
/* (a record is only loaded at its own length: OberVave's settings grow at their end, and it asks for its older sizes in
 * turn (SET_SIZE_37 ..), but not 3.0's, the dock's OberVave before 4.0: 2 B shorter than 3.5's. So a few bytes shorter
 * than asked are taken too, the rest 0, as OberVave's own sector reads them: its *_ok bytes then set their defaults) */
static int settings_load(void *p, uint32_t n)
{
    uint32_t m;
    if (n > 240u) return H->bank_load(p, n);
    for (m = n; m + 4u >= n && m; m--)
        if (!H->load(p, m)) {
            memset((uint8_t *)p + m, 0, n - m);
            return 0;
        }
    return -1;
}
static int settings_save(const void *p, uint32_t n)
{
    if (n > 240u) return H->bank_save(p, n);
    H->save(p, n);
    return 0;
}
#define NBLOB 8u
static int blob_load(uint32_t i, void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }   /* (1.5's patterns) */
static int blob_save(uint32_t i, const void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }

/* a piece of n bytes in banks from idx on (HB_BANK_MAX each); the host's banks need an ABI-2 host
 * that has them (hb_host_t.size) */
static int obv_banks(void) { return H->size >= (uint32_t)((const char *)&H->bank_free - (const char *)H) + sizeof H->bank_free; }
static int obv_put(uint32_t idx, const void *p, uint32_t n)
{
    const uint8_t *b = p;
    if (!obv_banks()) return -1;
    while (n) {
        uint32_t k = n < HB_BANK_MAX ? n : HB_BANK_MAX;
        if (H->bank_save_n(idx++, b, k)) return -1;
        b += k; n -= k;
    }
    return 0;
}
static int obv_get(uint32_t idx, void *p, uint32_t n)
{
    uint8_t *b = p;
    if (!obv_banks()) return -1;
    while (n) {
        uint32_t k = n < HB_BANK_MAX ? n : HB_BANK_MAX;
        if (H->bank_load_n(idx++, b, k) != (int)k) return -1;
        b += k; n -= k;
    }
    return 0;
}
#define OBV_BANKS(n) (((n) + HB_BANK_MAX - 1u) / HB_BANK_MAX)
/* the user programs: bank 1, 2; the pattern slots after them, 4 banks each (a: the pattern, b: its sounds) */
#define NPSECT 2u
static int psect_load(uint32_t i, void *p, uint32_t n) { return i < NPSECT && n <= HB_BANK_MAX ? obv_get(1u + i, p, n) : -1; }
static int psect_save(uint32_t i, const void *p, uint32_t n) { return i < NPSECT && n <= HB_BANK_MAX ? obv_put(1u + i, p, n) : -1; }
#define SLOT_MAX (4u * HB_BANK_MAX)
static int slot_load(uint32_t i, void *a, uint32_t na, void *b, uint32_t nb)
{
    uint32_t at = 3u + 4u * i;
    if (OBV_BANKS(na) + OBV_BANKS(nb) > 4u) return -1;
    return obv_get(at, a, na) || obv_get(at + OBV_BANKS(na), b, nb) ? -1 : 0;
}
static int slot_save(uint32_t i, const void *a, uint32_t na, const void *b, uint32_t nb)
{
    uint32_t at = 3u + 4u * i;
    if (OBV_BANKS(na) + OBV_BANKS(nb) > 4u) return -1;
    return obv_put(at + OBV_BANKS(na), b, nb) || obv_put(at, a, na) ? -1 : 0;   /* (the pattern last: it marks the slot) */
}

static void platform_poll(void) {}              /* (the host polls USB, the keys, MIDI) */

/* ---- (4.0) what OberVave's own platform has beside these, and a module has not or need not */
#define FM1_ADC_BATT 0u                         /* no battery reading (the host has the ADC): SETUP's title without it */
#define FM1_ADC_MASTER 1u                       /* (VIBE LINK's MASTER CC: the pot is the host's volume here) */
static int32_t fm1_adc_read(uint32_t ch) { (void)ch; return -1; }
#define FM1_NCOL 1u                             /* SETUP's LIGHTS: the backlight is the host's (the glow, hb_host_t.led 2) */
static uint8_t fm1_led_bg[FM1_NCOL];
static uint32_t fm1_led_bg_ns;
/* the MIDI clock out (3.7, SETUP's CLK OUT): obervave.c's clk_tick sends what is due, from draw() (the main loop) */
static const uint32_t midi_send_busy = 0;
static void midi_out_event(uint32_t ev) { H->midi_send(ev >> 8 & 0xFFu, 0, 0); }   /* (only 0xF | st << 8: F8 FA FC) */
