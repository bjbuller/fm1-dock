/* SPDX-License-Identifier: GPL-3.0-only */
/* What Drumtonic's app needs of its platform, on the fm1-dock host (drumtonic.c includes this where Dinghy's platform.c
 * was): the panel, the time and MIDI (modules/lib/hb_fm1.h), the LEDs, the screen (its own canvas, gfx.c, onto the
 * host's blit), the second core (c1_run, c1_wait). The saves: dt_store.h. The SMK-37's own controls: dt_smk.h. */
#include <stdint.h>
#define fm1_led_key hbf_led_key                 /* (hb_fm1.h's: this file's knows the SMK-37's keys have no LEDs) */
#include "hb_fm1.h"
#undef fm1_led_key

#define BOARD_SMK37 0                           /* (Drumtonic's FM-1 app runs on both boards here; dt_smk, below) */
#ifndef APP_VER
#define APP_VER "DOCK 1"                         /* (SETTINGS: this port's, not a Drumtonic version) */
#endif
static uint8_t dt_smk;                          /* 1: on an SMK-37 (init(), from the host's board) */
#define NM(fm1, smk) (dt_smk ? (smk) : (fm1))   /* a control's name as printed on the board */

enum { BTN_OCT_DOWN = 0, BTN_OCT_UP = 1, BTN_FX = 2, BTN_SEL = 3, BTN_ENV = 4, BTN_LFO = 5, BTN_EDIT = 6,
       BTN_GLO = 7, BTN_HOME = 8, BTN_SAVE = 9, BTN_ARP = 10, BTN_SEQ = 11, BTN_PLAY = 12, BTN_REC = 13 };
enum { ENC_SELECT = 0, ENC_ALGORITHM = 1, ENC_KNOB1 = 2, ENC_KNOB2 = 3, ENC_KNOB3 = 4, ENC_KNOB4 = 5, ENC_PRESETS = 6 };
#define KEY_LED(k) (14u + (k))

void *memcpy(void *d, const void *s, unsigned n);   /* (modules/lib/hb_lib.c) */
void *memset(void *d, int c, unsigned n);
void *memmove(void *d, const void *s, unsigned n);
int memcmp(const void *a, const void *b, unsigned n);
static int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) a++, b++;
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

#define RING_PUBLISH() __asm__ volatile("" ::: "memory")

/* the clock and transport bytes and when they came (seq_fm1.c seq_rx reads them in the audio interrupt). The host has
 * one clock for USB, the jack and Bluetooth: all as USB's (bit 7 set) */
#define RT_N 32u
static volatile uint32_t rt_t[RT_N], rt_w;
static volatile uint8_t rt_b[RT_N];
static void dt_rt(uint32_t b)
{
    rt_t[rt_w % RT_N] = fm1_ticks();
    rt_b[rt_w % RT_N] = (uint8_t)b;
    RING_PUBLISH();
    rt_w++;
}

/* the note keys: when each went down, and how hard (0: a key without velocity) */
static uint32_t key_down_t[32];
static uint8_t dt_kvel[32];
static void dt_event(uint32_t ev, int32_t arg)
{
    uint32_t id = HB_EV_ID(ev);
    if (HB_EV_KIND(ev) == HB_EV_KEY_DOWN && id < 27u) {
        key_down_t[id] = fm1_ticks();
        dt_kvel[id] = (uint8_t)(arg > 0 && arg < 128 ? arg : 0);
    }
    hbf_event(ev, arg);
}

/* the LEDs: 1 lit, 2 the glow under it */
static uint64_t dt_lit, dt_glow;
static void dt_led(uint32_t id)
{
    uint64_t b = (uint64_t)1 << id;
    if (dt_smk && id >= 14u) return;            /* (the SMK-37's keys have none) */
    H->led(id, dt_lit & b ? 1u : dt_glow & b ? 2u : 0u);
}
static void fm1_led_key(uint32_t id, int on)
{
    dt_lit = on ? dt_lit | (uint64_t)1 << id : dt_lit & ~((uint64_t)1 << id);
    dt_led(id);
}
static void fm1_led_key_glow(uint32_t id, int on)
{
    dt_glow = on ? dt_glow | (uint64_t)1 << id : dt_glow & ~((uint64_t)1 << id);
    dt_led(id);
}

/* the second core: the host's, one job at a time; where it has none (or holds it, or it failed), all on this one */
static uint8_t dt_c1, dt_two;                   /* the host lends it; it took the last job offered */
static int cpu2_run(void (*fn)(uint32_t), uint32_t a) { return dt_two = (uint8_t)(dt_c1 && H->c1_run(fn, a)); }
static int cpu2_wait(void) { return H->c1_wait(); }
static uint32_t cpu_cores(void) { return dt_two ? 2u : 1u; }

/* the screen */
static void lcd_sync(void) {}                   /* (the host's blit is done when it returns) */
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    H->blit((int32_t)x, (int32_t)y, (int32_t)w, (int32_t)h, px);
}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    H->fill((int32_t)x, (int32_t)y, (int32_t)w, (int32_t)h, c);
}
#include "drumtonic/gfx.c"

static uint8_t store_sliced;                    /* (Dinghy's: a save in slices while playing; here one waits for STOP) */
