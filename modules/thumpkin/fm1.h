/* SPDX-License-Identifier: GPL-3.0-only */
/* What THUMPKIN uses of foma's platform (konsumer/foma's fm1.h, as FOMAJAM has it), here on fm1-dock's host table
 * (platform.c): the same calls, so main.c, engine.c and drums.c read as FOMAJAM's do. Integers only. */
#ifndef FM1_H
#define FM1_H
#include <stdint.h>

void setup(void);
void loop(void);
void audio(int32_t *out, uint32_t frames);

/* ---- the board: 0 the FM-1, 1 the SMK-37 (the host says which, platform.c) */
extern uint8_t board_smk;

/* ---- time */
#define SAMPLE_RATE 44100u
uint32_t millis(void);
uint32_t micros(void);

/* ---- keys: 27, bit 0 = F3 .. bit 26 = G5 (the SMK-37: its middle 27). "pressed" / "released" are this pass's */
#define KEY_COUNT 27
#define KEY_FIRST_NOTE 53
uint32_t keys(void);
int key_held(int k);
int key_pressed(int k);
int key_released(int k);
int key_velocity(int k); /* 1..127 (a key whose force is not sensed: 100) */

/* ---- the SMK-37's 16 pads (fm1-dock gives them as notes 36..51 on channel 10): pad p 0..7 the top row, 8..15 the
 * bottom one, left to right; this pass's hits, with their velocity */
#define PAD_COUNT 16
int pad_pressed(int p);
int pad_released(int p);
int pad_held(int p);
int pad_velocity(int p);
/* a pad's light: rgb (0xRRGGBB) where the host takes any color, else level: 0 the pad's idle color (dark), 1 amber, 2 teal */
void pad_light(int p, int level, uint32_t rgb);

/* ---- buttons (the FM-1's names; the SMK-37's are the same buttons, platform.c) */
enum {
  BTN_OCT_DOWN,
  BTN_OCT_UP,
  BTN_FX,
  BTN_SEL,
  BTN_ENV,
  BTN_LFO,
  BTN_EDIT,
  BTN_GLO,
  BTN_HOME,
  BTN_SAVE,
  BTN_ARP,
  BTN_SEQ,
  BTN_PLAY,
  BTN_REC,
  BTN_KNOB_BANK, /* the SMK-37's own four: never pressed on the FM-1 */
  BTN_FADER_BANK,
  BTN_LEFT,
  BTN_RIGHT,
  BTN_COUNT
};
uint32_t buttons(void);
int button_held(int b);
int button_pressed(int b);
int button_released(int b);

/* ---- encoders: detents turned since the last pass of loop(), + = clockwise */
enum {
  ENC_SELECT,
  ENC_ALGORITHM,
  ENC_KNOB1,
  ENC_KNOB2,
  ENC_KNOB3,
  ENC_KNOB4,
  ENC_PRESETS,
  ENC_COUNT
};
int32_t encoder(int e);

/* ---- the SMK-37's faders (CC 70..73 from the host): 0..127, -1 none yet (the FM-1: none) */
#define FADER_COUNT 4
int fader(int i);

/* ---- LEDs */
void led_key(int k, int on);
void led_button(int b, int on);

/* ---- screen: 240 x 240, RGB565. Draw anywhere, any time in loop(); what changed is sent after it */
#define SCREEN_W 240
#define SCREEN_H 240
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define BLACK 0x0000u
#define WHITE 0xFFFFu
enum { FONT_SMALL,
       FONT_BIG };
void clear(uint16_t color);
void pixel(int x, int y, uint16_t color);
void rect(int x, int y, int w, int h, uint16_t color);
void frame(int x, int y, int w, int h, uint16_t color);
void line(int x0, int y0, int x1, int y1, uint16_t color);
int text(int x, int y, const char *s, uint16_t color, int font);
int text_width(const char *s, int font);
int text_height(int font);
uint16_t blend(uint16_t a, uint16_t b, int k); /* k of 16 parts of b */
void emblem(int x, int y, int i, uint16_t lo, uint16_t hi); /* THUMPKIN's pictures (art.h), from color lo to hi */
void dwarf(int x, int y, int y1, uint16_t lo, uint16_t hi); /* down to y1 */
void march(int y, uint16_t lo, uint16_t hi);

/* ---- MIDI: in (from the host: every channel message the module gets) and out */
int midi_read(uint8_t *status, uint8_t *d1, uint8_t *d2); /* 0: none; else 1 */
void midi_send(uint8_t status, uint8_t d1, uint8_t d2);    /* from loop() and audio() alike (queued) */

/* ---- MIDI clock: 24 ticks a beat, its own tempo or followed; audio() gets each block's events (clock.inc) */
enum { CLOCK_TICK = 1,
       CLOCK_START,
       CLOCK_CONTINUE,
       CLOCK_STOP };
typedef struct {
  uint16_t at;
  uint8_t what;
} clock_event_t;
#define CLOCK_EVENTS 32
enum { SYNC_AUTO, /* follows a clock coming in whenever there is one, else its own tempo; sends none */
       SYNC_EXT,  /* the clock coming in */
       SYNC_INT,  /* its own tempo */
       SYNCS };
void clock_follow(int sync);
int clock_following(void); /* a clock is coming in, and it is the one to follow */
void clock_send(int on);   /* EXT and INT: what it plays by goes out too */
void clock_tempo(uint32_t bpm100);
void clock_start(void);
void clock_continue(void);
void clock_stop(void);
int clock_events(const clock_event_t **ev);
uint32_t clock_bpm(void);

/* ---- the song, in the dock's flash banks (saving stalls the sound ~100 ms a bank: only when stopped) */
int settings_load(int slot, void *p, uint32_t n); /* 0: loaded */
int settings_save(int slot, const void *p, uint32_t n); /* 0: saved; -2: the dock has no banks left for it (nothing written) */

/* ---- a data pack (fm1-dock's): its bytes, read in place; 0 when it is not in the dock */
const uint8_t *pack_data(const char *name, uint32_t *n);

/* ---- helpers for sound without floats */
int32_t sine(uint32_t phase);
uint32_t note_inc(int note);
uint32_t random32(void);
void format_int(char *buf, int32_t v);

#define POOL /* (foma's big buffers: here all of the module's RAM is one region) */

#endif
