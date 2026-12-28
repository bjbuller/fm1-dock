/* SPDX-License-Identifier: GPL-3.0-only */
/* FOMADRUMS: what the screen (main.c) and the sound (engine.c, drums.c, voices.c) share. FOMADRUMS is FOMAJAM
 * (konsumer/fomajam, GPL-3.0) cut down to a drum machine for fm1-dock: its modeled kits, its sequencer and effects,
 * Plaits' and E-FM's drum voices from Hortator (DeadActive/hortator, GPL-3.0; Plaits' ports MIT), a one-shot sample
 * kit from a data pack, per-step probability and TUNE / DECAY locks. */
#ifndef GROOVE_H
#define GROOVE_H
#include "fm1.h"

#define TRACKS 8 /* each plays one drum machine: the SMK-37's pads play and pick them, a row of eight */
#define STEPS 16
#define PATTERNS 16 /* the song is two of the dock's flash banks (platform.c) */
#define SONG_VERSION 2 /* 2: the MI machine gone (a version 1 song is moved over: sanitize) */

/* a step: what plays (the drum machine's voice) and how */
#define STEP_ON 1
#define STEP_ACC 2 /* full velocity: the presets', and songs saved before steps had their own */
#define STEP_RAT 0x38 /* a ratchet: the step played RATCHET[(flag & STEP_RAT) >> 3] times across it */
#define RAT_SHIFT 3
static const uint8_t RATCHET[8] = {1, 2, 3, 4, 6, 8, 8, 8};
#define RATCHETS 6
/* PROB: the chance a step plays, 0 = always (PROB_PCT[prob] %) */
#define PROBS 8
static const uint8_t PROB_PCT[PROBS] = {100, 88, 75, 63, 50, 38, 25, 13};
/* a lock: the step's own TUNE or DECAY (1..127), 0 = none (the track's) */
#define NO_LOCK 0

/* a track. Every knob value is 0..127 (64 = as the machine has it) unless said otherwise */
typedef struct {
  uint8_t machine, voice;           /* voice: what new steps get */
  uint8_t level, send;              /* send: to the delay */
  uint8_t tune, decay, tone, extra; /* the voice's */
  uint8_t rsend, csend, duck;       /* sends to the reverb and the chorus; how much track 1 ducks it */
  uint8_t keyed;                    /* the machine is a kit of one sample a key (known while its pack is away) */
  uint8_t spare[4];
} track_t;

typedef struct {
  uint8_t val[TRACKS][STEPS];   /* the voice */
  uint8_t flag[TRACKS][STEPS];  /* STEP_* */
  uint8_t prob[TRACKS][STEPS];  /* 0 .. PROBS - 1 */
  uint8_t ltune[TRACKS][STEPS]; /* locks: NO_LOCK or 1..127 */
  uint8_t ldecay[TRACKS][STEPS];
} pattern_t;

/* what came later, kept after the patterns so that the songs saved before still load (all 0 there): how hard each step
 * is struck, and a second sound on it */
typedef struct {
  uint8_t vel[TRACKS][STEPS]; /* bits 0-6: 1..127, 0: as STEP_ACC says; bit 7: VEL2's top bit */
  uint8_t two[TRACKS][STEPS]; /* bits 0-4: the second voice + 1, 0: none; bits 5-7: the rest of VEL2 (of 16 levels) */
} more_t;

/* a part of the song: a pattern, and how many times it plays */
#define PARTS 64
#define TIMES 99
typedef struct {
  uint8_t pat;   /* 1 + the pattern; 0: the song's parts end here */
  uint8_t times; /* 1..TIMES; 0 (HOLD): until the pedal or a pad */
} part_t;

/* the whole song: it is what SAVE keeps too */
typedef struct {
  uint8_t version, bpm, swing, length, theme, dtime, dfdbk, drive;
  uint16_t mute; /* bit t: track t is silent */
  uint8_t pattern, clock; /* clock: 1 sends MIDI clock (and start / stop) */
  track_t track[TRACKS];
  uint8_t rsize, rdamp;   /* the reverb */
  uint8_t crate, cdepth;  /* the chorus */
  uint8_t pump;           /* how fast a ducked track comes back */
  uint8_t filter, reso;   /* the master filter: 0..63 low-pass, 64 off, 65..127 high-pass */
  uint8_t dtype;          /* the distortion's kind (D_*); DRIVE is song.drive */
  uint8_t ccout;          /* 1: parameters changed here are sent out as MIDI CC */
  uint8_t sync;           /* 1: follow MIDI clock in (and start / continue / stop) */
  uint8_t selch;          /* the channel that plays the selected track: 0 none, else 1 + it */
  uint8_t rxch[TRACKS];   /* the channel each track hears: 0 none, else 1 + it */
  uint8_t spare[8];
  pattern_t pat[PATTERNS];
  more_t more[PATTERNS];
  part_t part[PARTS]; /* (later still: none in a song saved before) */
  uint8_t once;       /* after the last part, 0: from the top again, 1: stop */
  uint8_t order;      /* the one of the two saved last is the other's + 1 (round): it opens at power-on */
  uint8_t spare2[6];
} song_t;

_Static_assert(sizeof(song_t) <= 2 * 8176, "the song must fit in two of the dock's banks");

/* two songs, both here, so going from one to the other loses nothing and needs no flash. `song` is the one in use:
 * written by loop() only; audio() reads it */
#define SONGS 2
extern song_t songs[SONGS], *song_now;
#define song (*song_now)
static inline int song_at(void) { return song_now != songs; }
extern volatile uint8_t song_swap; /* loop(): 1: the other song when the pattern playing ends. audio() clears it */
void songs_swap(void);             /* the other song, now */

static inline int step_vel(int p, int t, int s) {
  int v = song.more[p].vel[t][s] & 127;
  return v ? v : song.pat[p].flag[t][s] & STEP_ACC ? 127
                                                   : 100;
}
static inline int step_two(int p, int t, int s) { return (song.more[p].two[t][s] & 31) - 1; } /* -1: none */
static inline int step_vel2(int p, int t, int s) {
  return (song.more[p].two[t][s] >> 5 | (song.more[p].vel[t][s] >> 7) << 3) * 8 + 7;
}

/* ---- the engine (engine.c). Written by audio(): loop() starts and stops it with clock_start() / clock_stop() */
extern volatile uint8_t playing;
extern volatile uint8_t cur_pattern;   /* the pattern playing (song.pattern takes over when it ends) */
extern volatile int8_t play_step;      /* -1: stopped */
extern volatile uint16_t hits[TRACKS]; /* counts each sound started, for the screen and the pads */
extern volatile uint8_t cpu_load, cpu_peak; /* how much of each block's time audio() used, in % */
#define SCOPE_LEN 1024
extern int16_t scope[SCOPE_LEN];   /* the last of the output, for the screen's oscilloscope */
extern volatile uint32_t scope_at; /* where the next frame goes (it only counts up) */

/* the song: the patterns in the order of its parts. A start on the SONG page plays it (song_arm), from part song_cue.
 * Whatever is asked for (song_want) comes when the pattern playing ends */
#define SONG_NEXT 255
extern volatile uint8_t song_arm, song_cue;  /* loop()'s */
extern volatile uint8_t song_free;           /* 1: the parts don't end by themselves (REC: the player says when) */
extern volatile uint8_t song_want;           /* 1 + a pattern, or SONG_NEXT: the next part; 0: nothing */
extern volatile uint8_t song_on, song_over;  /* it is what plays; it has ended (loop() stops the clock) */
extern volatile int8_t song_part;            /* the part playing, or, away from the list, the last one that did */
extern volatile uint8_t song_time, song_away; /* which time it is, from 1; 1 + a pattern launched on its own */
extern volatile uint32_t song_bars;          /* patterns started, ever */
int song_parts(void);
int pattern_used(int p);
int next_pattern(void);                      /* what plays when this one ends */

void engine_tempo(void);             /* after the tempo or the delay time change */
void live_on(int t, int v, int vel); /* play track t now: a drum voice */
/* rolls: a voice held on a track plays again and again, from the step it was struck on, in half steps (ROLL_*) */
enum { ROLL_OFF = 0, ROLL_32 = 1, ROLL_16 = 2, ROLL_8 = 4, ROLL_4 = 8 };
extern volatile uint8_t roll_rate;
void roll_hold(int t, int v, int vel); /* v is held down on t (after its live_on) */
void roll_let(int t);
typedef struct {
  uint8_t t, v, vel, pattern, step, half; /* half: in the middle of the step (a 1/32's second) */
} rolled_t;
int roll_next(rolled_t *r);          /* the rolls' hits while playing, for REC: 0 none left */
extern volatile uint8_t pedal_filter; /* an expression pedal on the master filter: 64 open, below it a low-pass */
int step_nearest(int *early);        /* the step nearest to now; early: it is the next one, which has yet to play */
void step_played(int t, int s, int v); /* t's step s had v just played by hand, early: when it comes v isn't struck again */
void midi_out(int status, int d1, int d2); /* a message out over MIDI, sent in order with the notes */

/* ---- the machines: the modeled drums, the Plaits and E-FM kits (voices.c), the sample kit (the data pack) */
#define USER_KITS 8 /* the kits' slots, a data pack each (FOMAKIT, FOMAKIT2 .. FOMAKIT8): machines after the others. A
                     * saved track keeps its slot, so adding or deleting a kit never moves another's */
#define USER_MAX 27 /* samples in one, at most: one a key */
int machine_count(void);
int machine_kit(int m);   /* 1: a drum kit (the 22 voices, BD SD ...); else one voice a key */
int machine_empty(int m); /* 1: a kit's slot with no pack in it (the knob passes it by) */
int machine_slots(void);  /* past the last slot, empty or not */
void machine_missing(int m, int keyed); /* a saved track is on empty slot m: a kit of one sample a key, or a drum kit */
const char *machine_name(int m);
int machine_find(const char *name, int otherwise);
const char *machine_label(int m); /* 3 characters, for the grid */
int machine_voices(int m);     /* how many voice numbers it has (22, or the samples) */
int machine_has(int m, int v); /* 1: its own voice; 2: played by a neighbor; 0: silent */
const char *voice_name(int m, int v);
void drum_envelope(int t, int v, uint8_t *h, int n); /* the loudness over 1 s in n columns, 0..255 */

void drums_store(void);   /* the packs' kits: at the start (the pack is the dock's, it stays while the module runs) */
/* a hit: the step's locks (NO_LOCK: the track's TUNE, DECAY) */
void drums_hit(int t, int v, int vel, int ltune, int ldecay);
void drums_render(int t, int32_t *out, uint32_t n); /* track t's drums, at its level */

/* ---- the Plaits and E-FM voices (voices.c, from Hortator's models) */
#define HX_KITS 1
const char *hx_kit_name(int k);
const char *hx_kit_label(int k);
int hx_has(int k, int v);          /* 1: kit k plays voice v (V_BD ..) */
/* the mod wheel, 0..127: every drum dies sooner, over its own DECAY and the locks, a ringing one too; 0: as they are */
extern volatile uint8_t tight;
#define TIGHT_HOLD 353u              /* the first 8 ms are never touched: the attack stays */
uint32_t tight_coef(void);           /* what a voice's level falls by a frame once past that, Q31; 0: not at all */
void hx_hit(int t, int k, int v, int vel, int tune, int decay, int tone, int extra);
void hx_render(int t, int32_t *out, uint32_t n);
void hx_cut(int t);                /* the track's voices off now (their last sample to drums_tail) */
void drums_tail(int t, int32_t y); /* a sound was cut at y: it slides to 0 instead of jumping there */
void hx_choke(int t);              /* a closed hat closes the open one */

/* ---- the effects (fx.c), run by audio() */
enum { D_SOFT,
       D_HARD,
       D_TUBE,
       D_DIODE,
       D_FUZZ,
       D_FOLD,
       D_WAVE,
       D_RECT,
       D_BITS,
       D_RATE,
       D_CRUSH,
       DISTS };
extern const char *const DIST_NAME[DISTS];
void fx_reverb(const int32_t *in, int32_t *out, uint32_t n); /* adds what in sends it to out */
void fx_chorus(const int32_t *in, int32_t *out, uint32_t n);
void fx_master(int32_t *x, uint32_t n); /* the filter and the distortion, in place */
int32_t fx_curve(int32_t x);            /* the distortion as it is set, for the screen */

#endif
