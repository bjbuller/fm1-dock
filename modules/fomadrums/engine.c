/* SPDX-License-Identifier: GPL-3.0-only */
/* FOMADRUMS's sound (FOMAJAM's engine.c, its synths and MIDI tracks taken out; a step's chance and its locks added):
 * the step sequencer, the mix (sends and ducking), the delay and the output. The drum machines are in drums.c and
 * voices.c, and the other effects in fx.c. Everything runs in
 * 32-frame blocks (as Felucca's engines do), and steps start on a block boundary. This code runs in audio():
 * integers only, no screen, no flash.
 *
 * The steps follow the platform's MIDI clock (fm1.h clock_*): a step every 6 ticks, its own tempo or one coming in,
 * with start and stop. MIDI tracks' notes and whatever loop() queues with midi_out() go out from here, in order. */
#include "groove.h"

song_t songs[SONGS], *song_now = songs;
volatile uint8_t playing;
volatile uint8_t cur_pattern;
volatile int8_t play_step = -1;
volatile uint16_t hits[TRACKS];
volatile uint8_t cpu_load, cpu_peak;
int16_t scope[SCOPE_LEN];
volatile uint32_t scope_at;

#define DLINE 32768 /* the delay line: 0.74 s (FOMAJAM's 1 s: RAM) */
static volatile uint32_t dlen = 11025; /* the delay, in frames, from engine_tempo() */

static int clamp(int v, int lo, int hi) {
  return v < lo ? lo : v > hi ? hi
                              : v;
}


/* ---- requests from loop(): loop() queues them, audio() carries them out */
enum { EV_ON,
       EV_HOLD, /* a roll's voice held on a track, */
       EV_LET,  /* and let go */
       EV_MIDI };
#define QLEN 64
static struct {
  uint8_t kind, a, b, c;
} queue[QLEN];
static volatile uint8_t q_head, q_tail; /* loop() writes the head, audio() the tail */

static void push(int kind, int a, int b, int c) {
  uint8_t h = q_head, next = (h + 1) & (QLEN - 1);
  if (next == q_tail) {
    return; /* full: drop it */
  }
  queue[h].kind = (uint8_t)kind;
  queue[h].a = (uint8_t)a;
  queue[h].b = (uint8_t)b;
  queue[h].c = (uint8_t)c;
  q_head = next;
}

void live_on(int t, int v, int vel) { push(EV_ON, t, v, vel); }
void roll_hold(int t, int v, int vel) { push(EV_HOLD, t, v, vel); }
void roll_let(int t) { push(EV_LET, t, 0, 0); }
void midi_out(int status, int d1, int d2) { push(EV_MIDI, status, d1, d2); }

/* ---- the clock: a 16th's frames at the tempo (the song's, or the clock's coming in) */
static uint32_t step_base(void) {
  uint32_t bpm100 = clock_bpm();
  return bpm100 >= 2000 ? 66150000u / bpm100 : 661500u / (song.bpm < 40 ? 40 : song.bpm); /* 44100 * 60 / 4 */
}

void engine_tempo(void) {
  uint32_t d = song.dtime * step_base();
  dlen = d >= DLINE ? DLINE - 1 : d;
}

/* ---- ratchets: a step's repeats, spread evenly across the step (with the step's locks) */
static struct {
  uint8_t left, val, vel, ltune, ldecay, vel2;
  int8_t two; /* the second sound (-1: none) */
  int32_t every, next;
} rat[TRACKS];

/* PROB: the sequencer's own dice (the audio interrupt's: random32() is the main loop's) */
static uint32_t dice = 0x9E3779B9u;
static uint32_t roll(void) {
  dice ^= dice << 13;
  dice ^= dice >> 17;
  dice ^= dice << 5;
  return dice;
}

static void rat_tick(uint32_t n) {
  for (int t = 0; t < TRACKS; t++) {
    if (!rat[t].left) {
      continue;
    }
    rat[t].next -= (int32_t)n;
    while (rat[t].left && rat[t].next <= 0) {
      drums_hit(t, rat[t].val, rat[t].vel, rat[t].ltune, rat[t].ldecay);
      if (rat[t].two >= 0) {
        drums_hit(t, rat[t].two, rat[t].vel2, rat[t].ltune, rat[t].ldecay);
      }
      rat[t].left--;
      rat[t].next += rat[t].every;
    }
  }
}

static volatile uint32_t step_at, step_len; /* the step playing: how far in it is, and how long it is, in frames */
static volatile uint8_t skip[TRACKS];       /* 1 + the step that had some of its sounds played by hand just before it, */
static volatile uint32_t skip_v[TRACKS];    /* and which: a bit a voice. The step doesn't strike those */

int step_nearest(int *early) {
  int s, len = song.length < 1 ? 1 : song.length > STEPS ? STEPS
                                                          : song.length;
  uint32_t at, n;
  do { /* (audio() may start a step meanwhile) */
    s = play_step;
    at = step_at;
    n = step_len;
  } while (s != play_step);
  *early = s < 0 || 2 * at >= n;
  return !*early ? s : s + 1 >= len ? 0 : s + 1;
}

void step_played(int t, int s, int v) {
  skip_v[t] = (skip[t] == s + 1 ? skip_v[t] : 0) | 1u << (v & 31);
  skip[t] = (uint8_t)(s + 1);
}

/* ---- rolls: what is held on each track, played on the steps from the one it was struck on (so they swing too), and at
 * 1/32 in the middle of each. Stopped, they run at the tempo from the strike */
volatile uint8_t roll_rate, pedal_filter = 64;
static struct {
  uint8_t on, v, vel;
  uint32_t from;  /* the step (nstep) it was struck on */
  uint32_t since; /* frames since its last hit */
} held[TRACKS];
static uint32_t nstep; /* steps played, ever */
static uint8_t half_done;
#define RQ 32u
static rolled_t rq[RQ]; /* audio() writes it, loop() reads */
static volatile uint32_t rq_w, rq_r;

int roll_next(rolled_t *r) {
  if (rq_r == rq_w) {
    return 0;
  }
  *r = rq[rq_r % RQ];
  rq_r++;
  return 1;
}

/* a hit by hand on a sound the pattern plays too is seldom at the same instant: two strikes a few ms apart, heard as a
 * double hit. Within TWICE of each other they are one, whichever came first */
#define TWICE 1764u /* 40 ms */
static uint32_t clk; /* frames, for this */
typedef struct {
  uint32_t at;
  int8_t v; /* its voice + 1, 0: none yet */
} last_t;
static last_t by_live[TRACKS], by_pat[TRACKS];
static void struck(last_t *l, int v) {
  l->at = clk;
  l->v = (int8_t)(v + 1);
}
static int just(const last_t *l, int v) {
  uint32_t most = step_len / 3 < TWICE ? step_len / 3 : TWICE;
  return playing && l->v == v + 1 && clk - l->at < most;
}

static void roll_hit(int t, int half) {
  drums_hit(t, held[t].v, held[t].vel, NO_LOCK, NO_LOCK);
  held[t].since = 0;
  if (playing && rq_w - rq_r < RQ) {
    rq[rq_w % RQ] = (rolled_t){(uint8_t)t, held[t].v, held[t].vel, cur_pattern, (uint8_t)play_step, (uint8_t)half};
    rq_w++;
  }
}

static void roll_start(int t, int v, int vel) {
  held[t].v = (uint8_t)v;
  held[t].vel = (uint8_t)vel;
  held[t].from = nstep + (playing && 2 * step_at >= step_len); /* (as step_nearest: a little early is the next) */
  held[t].since = 0;
  held[t].on = 1;
}

/* a step starts: does t's roll play on it? (not just after the strike itself) */
static int roll_step(int t) {
  int32_t d = (int32_t)(nstep - held[t].from);
  return held[t].on && roll_rate && d > 0 && (roll_rate < 4 || !((uint32_t)d % (roll_rate / 2u))) &&
         held[t].since > step_len / 4;
}

static void roll_run(uint32_t n) { /* between the steps, and when stopped */
  int mid = playing && roll_rate == ROLL_32 && play_step >= 0 && !half_done && 2 * step_at >= step_len;
  half_done |= (uint8_t)mid;
  clk += n;
  for (int t = 0; t < TRACKS; t++) {
    if (!held[t].on) {
      continue;
    }
    held[t].since += n;
    if (playing ? mid && (int32_t)(nstep - held[t].from) >= 0 && held[t].since > step_len / 4
                : roll_rate && held[t].since >= step_base() * roll_rate / 2) {
      roll_hit(t, 1);
    }
  }
}

static uint8_t tick6;    /* the clock's tick in the step: a step on every 6th */
static int32_t swing_in; /* a swung step waiting: the frames until it plays (-1: none) */

/* ---- the song */
volatile uint8_t song_arm, song_cue, song_free, song_want, song_on, song_over, song_time, song_away;
volatile int8_t song_part;
volatile uint32_t song_bars;
static uint8_t song_fresh; /* started: the first pattern is set already */

int song_parts(void) {
  int n = 0;
  while (n < PARTS && song.part[n].pat) {
    n++;
  }
  return n;
}

int pattern_used(int p) {
  for (int t = 0; t < TRACKS; t++) {
    for (int s = 0; s < STEPS; s++) {
      if (song.pat[p].flag[t][s] & STEP_ON) {
        return 1;
      }
    }
  }
  return 0;
}

typedef struct {
  int part, time, away, pattern, over;
} place_t;

/* where the song is after the pattern playing: the same part again, the next, or what a pad asked for */
static place_t song_ahead(void) {
  int want = song_want, n = song_parts();
  place_t a = {song_part, song_time < 255 ? song_time + 1 : 255, song_away, cur_pattern, 0};
  if (want && want != SONG_NEXT) {
    a.away = want;
    a.time = 1;
    a.pattern = want - 1;
    return a;
  }
  if (!n) { /* no parts: the pedal goes through the patterns that have steps */
    if (want) {
      do {
        a.pattern = (a.pattern + 1) % PATTERNS;
      } while (a.pattern != cur_pattern && !pattern_used(a.pattern));
      a.time = 1;
    }
    a.away = a.pattern + 1;
    return a;
  }
  if (!want) {
    if (a.away) {
      return a;
    }
    a.part = a.part < 0 ? 0 : a.part >= n ? n - 1 : a.part;
    int times = song.part[a.part].times;
    if (song_free || !times || a.time <= times) {
      a.pattern = song.part[a.part].pat - 1;
      return a;
    }
  }
  a.away = 0;
  a.time = 1;
  if (++a.part >= n) {
    a.part = 0;
    if (song.once) {
      a.part = n - 1;
      a.over = 1;
      return a;
    }
  }
  a.pattern = song.part[a.part].pat - 1;
  return a;
}

int next_pattern(void) { return song_on ? song_ahead().pattern : song.pattern; }

static void song_start(int on, int cue) {
  int n = song_parts();
  song_on = (uint8_t)on;
  song_part = (int8_t)(cue < n ? cue : 0);
  song_time = song_fresh = 1;
  song_away = (uint8_t)(n ? 0 : song.pattern + 1);
  if (song_on && n) {
    cur_pattern = (uint8_t)(song.part[song_part].pat - 1);
  }
}

volatile uint8_t song_swap;
void songs_swap(void) { /* (what is the player's setup and not the music stays as it is) */
  song_t *a = song_now, *b = &songs[!song_at()];
  b->theme = a->theme;
  b->clock = a->clock;
  b->ccout = a->ccout;
  b->sync = a->sync;
  b->selch = a->selch;
  for (int t = 0; t < TRACKS; t++) {
    b->rxch[t] = a->rxch[t];
  }
  song_now = b;
}

static void next_step(void) {
  if (song_over) {
    return;
  }
  int len = song.length < 1 ? 1 : song.length > STEPS ? STEPS
                                                      : song.length;
  int s = play_step + 1 >= len ? 0 : play_step + 1;
  if (!s) {
    if (song_swap) { /* the other song, from its top */
      songs_swap();
      song_swap = song_want = 0;
      if (song_on) {
        song_start(1, 0);
      }
    }
    if (!song_on) {
      cur_pattern = song.pattern;
    } else if (!song_fresh) {
      place_t a = song_ahead();
      song_want = 0;
      if (a.over) {
        song_over = 1;
        for (int t = 0; t < TRACKS; t++) {
          rat[t].left = 0;
        }
        return;
      }
      song_part = (int8_t)a.part;
      song_time = (uint8_t)a.time;
      song_away = (uint8_t)a.away;
      cur_pattern = (uint8_t)a.pattern;
    }
    song_fresh = 0;
    song_bars++;
  }
  play_step = (int8_t)s;
  const pattern_t *p = &song.pat[cur_pattern];
  uint32_t base = step_base(), even = 2 * base * (200 + song.swing) / 400; /* swing 0..100: 50% .. 75% of the pair */
  step_len = (s & 1) ? 2 * base - even : even;
  step_at = 0;
  nstep++;
  half_done = 0;
  for (int t = 0; t < TRACKS; t++) {
    uint8_t f = p->flag[t][s];
    uint32_t by_hand = skip[t] == s + 1 ? skip_v[t] : 0;
    skip[t] = 0;
    rat[t].left = 0;
    if (roll_step(t)) {
      roll_hit(t, 0);
      by_hand |= 1u << (held[t].v & 31); /* (the step's own hit of it would be a second one) */
    }
    if (!(f & STEP_ON) || (song.mute >> t & 1)) {
      continue;
    }
    int pr = p->prob[t][s] < PROBS ? p->prob[t][s] : 0;
    if (pr && roll() % 100u >= PROB_PCT[pr]) { /* PROB: not this time (a ratchet's whole roll with it) */
      continue;
    }
    int r = RATCHET[(f & STEP_RAT) >> RAT_SHIFT], vel = step_vel(cur_pattern, t, s), two = step_two(cur_pattern, t, s), vel2 = step_vel2(cur_pattern, t, s);
    int lt = p->ltune[t][s], ld = p->ldecay[t][s];
    if (r > 1) { /* a ratchet: r hits across the step, the first now */
      int32_t every = (int32_t)step_len / r;
      rat[t].left = (uint8_t)(r - 1);
      rat[t].val = p->val[t][s];
      rat[t].vel = (uint8_t)vel;
      rat[t].two = (int8_t)two;
      rat[t].vel2 = (uint8_t)vel2;
      rat[t].ltune = (uint8_t)lt;
      rat[t].ldecay = (uint8_t)ld;
      rat[t].every = rat[t].next = every;
    }
    if (!(by_hand >> (p->val[t][s] & 31) & 1) && !just(&by_live[t], p->val[t][s])) {
      struck(&by_pat[t], p->val[t][s]);
      drums_hit(t, p->val[t][s], vel, lt, ld);
    }
    if (two >= 0 && !(by_hand >> two & 1)) {
      drums_hit(t, two, vel2, lt, ld);
    }
  }
}

/* a tick while playing: every 6th starts a step, an odd one late by the swing */
static void tick(void) {
  if (!tick6) {
    int len = song.length < 1 ? 1 : song.length > STEPS ? STEPS
                                                        : song.length;
    int s = play_step + 1 >= len ? 0 : play_step + 1;
    swing_in = (s & 1) ? (int32_t)(step_base() * song.swing / 200) : 0; /* (the pair's share past half) */
  }
  tick6 = (uint8_t)((tick6 + 1) % 6);
}

/* start (from the top, or continue where it stopped) and stop */
static void transport(int on, int resume) {
  static int8_t stop_step;
  static uint8_t stop_tick;
  song_over = song_want = 0;
  for (int t = 0; t < TRACKS; t++) { /* (a roll held on goes from here) */
    held[t].from = nstep;
  }
  if (!on) {
    stop_step = play_step, stop_tick = tick6;
    play_step = -1;
    swing_in = -1;
    for (int t = 0; t < TRACKS; t++) {
      rat[t].left = 0;
      skip[t] = 0;
    }
    return;
  }
  play_step = resume ? stop_step : -1;
  tick6 = resume ? stop_tick : 0;
  swing_in = -1;
  if (!resume) {
    cur_pattern = song.pattern;
    song_start(song_arm, song_cue);
  }
}

/* ---- the mix: each track at its level, into the dry mix and the sends. Track 1 ducks the others */
static int16_t dline[DLINE] POOL;
static uint32_t dpos;
static int32_t mix[256], snd[256], rsnd[256], csnd[256];
static int32_t duck_env; /* how loud track 1 is, Q15 */

static void render(uint32_t at, uint32_t n) {
  int32_t x[32], duck[32];
  int32_t rel = 12896 / (16 + song.pump * 12 / 5); /* Q20 a frame: back in ~ 30 .. 600 ms */
  for (int t = 0; t < TRACKS; t++) {
    const track_t *d = &song.track[t];
    for (uint32_t i = 0; i < n; i++) {
      x[i] = 0;
    }
    drums_render(t, x, n);
    if (!t) {
      for (uint32_t i = 0; i < n; i++) {
        int32_t a = x[i] < 0 ? -x[i] : x[i];
        a = a > 16384 ? 32767 : a * 2;
        duck_env += a > duck_env ? (a - duck_env) >> 4 : -(int32_t)(((int64_t)duck_env * rel) >> 20) - 1;
        duck_env = duck_env < 0 ? 0 : duck_env;
        duck[i] = duck_env;
      }
    } else if (d->duck) {
      for (uint32_t i = 0; i < n; i++) {
        x[i] = (int32_t)(((int64_t)x[i] * (32768 - duck[i] * d->duck / 127)) >> 15);
      }
    }
    int32_t ds = d->send * 258 >> 4, rs = d->rsend * 258 >> 4, cs = d->csend * 258 >> 4;
    for (uint32_t i = 0; i < n; i++) {
      mix[at + i] += x[i];
      snd[at + i] += x[i] * ds >> 11;
      rsnd[at + i] += x[i] * rs >> 11;
      csnd[at + i] += x[i] * cs >> 11;
    }
  }
}

void audio(int32_t *out, uint32_t frames) {
  static uint8_t was;
  static uint16_t was_mute;
  static uint32_t avg, peak; /* Q8 % */
  uint32_t t0 = micros();
  if (frames > 256) {
    frames = 256;
  }
  for (uint32_t i = 0; i < frames; i++) {
    mix[i] = snd[i] = rsnd[i] = csnd[i] = 0;
  }
  while (q_tail != q_head) {
    uint8_t q = q_tail;
    int t = queue[q].a, kind = queue[q].kind;
    if (kind == EV_MIDI) {
      midi_send(queue[q].a, queue[q].b, queue[q].c);
    } else if (kind == EV_ON) {
      if (!just(&by_pat[t], queue[q].b)) {
        drums_hit(t, queue[q].b, queue[q].c, NO_LOCK, NO_LOCK);
        struck(&by_live[t], queue[q].b);
      }
    } else if (kind == EV_HOLD) {
      roll_start(t, queue[q].b, queue[q].c);
    } else if (kind == EV_LET) {
      held[t].on = 0;
    }
    q_tail = (q + 1) & (QLEN - 1);
  }
  if (song.mute & ~was_mute) { /* tracks just muted: their rolls stop */
    for (int t = 0; t < TRACKS; t++) {
      if ((song.mute & ~was_mute) >> t & 1) {
        rat[t].left = 0;
      }
    }
  }
  was_mute = song.mute;
  if (playing != was) { /* (set directly: the tests) */
    was = playing;
    transport(playing, 0);
  }
  const clock_event_t *ev;
  int nev = clock_events(&ev), e = 0;
  for (uint32_t i = 0; i < frames; i += 32) {
    uint32_t n = frames - i < 32 ? frames - i : 32;
    for (; e < nev && ev[e].at < i + n; e++) { /* the clock's ticks, start, continue, stop in this block */
      int what = ev[e].what;
      if (what == CLOCK_TICK) {
        if (playing) {
          tick();
        }
      } else if (what == CLOCK_STOP) {
        if (playing) {
          playing = was = 0;
          transport(0, 0);
        }
      } else if (what == CLOCK_START || !playing) { /* (continue only from stopped) */
        playing = was = 1;
        transport(1, what == CLOCK_CONTINUE);
      }
    }
    if (playing) {
      step_at += n;
      if (swing_in >= 0 && swing_in < (int32_t)n) {
        swing_in = -1;
        next_step();
      } else if (swing_in >= 0) {
        swing_in -= (int32_t)n;
      }
      rat_tick(n);
    } else {
      cur_pattern = song.pattern;
    }
    roll_run(n);
    render(i, n);
  }
  int32_t fb = song.dfdbk * 230;
  uint32_t dl = dlen;
  for (uint32_t i = 0; i < frames; i++) { /* the delay */
    uint32_t r = dpos >= dl ? dpos - dl : dpos + DLINE - dl;
    int32_t wet = dline[r];
    dline[dpos] = (int16_t)clamp(snd[i] + (wet * fb >> 15), -32767, 32767);
    if (++dpos == DLINE) {
      dpos = 0;
    }
    mix[i] += wet * 3 >> 2;
  }
  fx_reverb(rsnd, mix, frames);
  fx_chorus(csnd, mix, frames);
  fx_master(mix, frames); /* the filter and the distortion */
  for (uint32_t i = 0; i < frames; i++) {
    int32_t v = clamp(mix[i], -49151, 49151);
    int32_t y = v - (int32_t)((((((int64_t)v * v) >> 15) * v >> 15) * 4855) >> 15); /* soft clip */
    out[2 * i] += y;
    out[2 * i + 1] += y;
    scope[(scope_at + i) & (SCOPE_LEN - 1)] = (int16_t)clamp(y, -32767, 32767);
  }
  scope_at += frames;
  /* how long that took, of the time the block lasts (22.676 us a frame): smoothed, and the peak held a while */
  uint32_t load = (micros() - t0) * 100u * 256u / (frames * 22676u / 1000u + 1u);
  avg += ((int32_t)load - (int32_t)avg) >> 4;
  peak = load > peak ? load : peak - (peak >> 9);
  cpu_load = (uint8_t)(avg >> 8 > 255 ? 255 : avg >> 8);
  cpu_peak = (uint8_t)(peak >> 8 > 255 ? 255 : peak >> 8);
}
