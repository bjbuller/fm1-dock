/* SPDX-License-Identifier: GPL-3.0-only */
/* THUMPKIN: a drum machine (FOMAJAM's groovebox, konsumer/fomajam, cut to its drums for fm1-dock). It has 8 tracks;
 * each plays its own drum machine (808, 909, SDS, CR78, EFM, the pack's kits) with a voice per step. There are
 * 16 patterns of 16 steps; a step has a velocity, a second sound, a ratchet, a chance (PROB) and its own TUNE and DECAY
 * (locks).
 *
 * This file is the user interface. Every page has the same three parts: a header (page, track, pattern,
 * tempo), the body, and a knob bar that shows what KNOB1-4 do on that page, always in the same four colors.
 *
 *   SEQ        PATTERN  white keys are steps, black keys pick tracks (SEL: the STEP knobs, then the LOCK knobs);
 *                       an SMK-37's pads are the 16 steps
 *   EDIT       SOUND    it starts here, on KIT: the eight tracks as pads, each its machine and drum; the first eight
 *                       white keys play them. EDIT (or SEL) again: the track's sound, two pages; the keys play it
 *   HOME       SCOPE    the output; the keys play. HOME again: MIX (levels; white keys mute tracks, black keys
 *                       pick tracks), and again MIDI IN (what comes in; the keys play). An SMK-37's bottom pads
 *                       play the 8 tracks, its top pads pick them
 *   FX         FX       sends, delay, reverb, chorus, ducking, the master filter and distortion; the keys play
 *   GLO        GLOBAL   tempo, swing, length, theme, MIDI clock; the keys play
 *   SELECT     picks the track        PRESETS    picks the pattern (playing: the one it rests on, when the one playing ends)
 *   ALGORITHM  sets the tempo         PLAY / REC / SAVE / OCT- OCT+
 *   ENV        clears the pattern after asking (OCT+ answers yes, OCT- no, for every question)
 *   ARP        DUPLICATE: the pattern again in the next empty one, which is then the one in use; on SONG, a part more
 *              that plays it
 * The SMK-37's buttons are FOMAJAM's SMK-37 ones: PATCH the sound, PARA the mix, and NOTE REPEAT on PATTERN the
 * cursor's step's ratchet: x1 x2 x3 x4 x6 x8 (a knob too, by the second sound's).
 *
 * The sound is in engine.c, drums.c and voices.c; the colors are in themes.h. */
#include "groove.h"
#include "drums.h"
#include "themes.h"

/* ---- the layout, the same on every page */
#define HEAD_H 24
#define HEAD_T 20 /* its text's part: a knotwork border is under it */
#define BODY_Y 26
#define BODY_H 156
#define KNOB_Y 184

enum { PG_PATTERN,
       PG_SOUND,
       PG_MIX,
       PG_FX,
       PG_GLOBAL,
       PG_SCOPE, /* HOME: SCOPE, then MIX, then MIDI IN */
       PG_MIDI,
       PG_SONG, /* SEQ again */
       PAGES };
static const char *const PAGE_NAME[PAGES] = {"PATTERN", "SOUND", "MIX", "FX", "GLOBAL", "SCOPE", "MIDI IN", "SONG"};
/* the buttons by what they do. The SMK-37's labels differ (FOMAJAM's SMK-37 build): PATCH (the host's HOME) opens
 * the sound, PARA (EDIT) the mix, NOTE REPEAT (LFO) sets a ratchet (on an FM-1 LFO is the next kit) */
#define B_SOUND (board_smk ? BTN_HOME : BTN_EDIT)
#define B_MIX (board_smk ? BTN_EDIT : BTN_HOME)
static int page_btn(int p) { return p == PG_PATTERN || p == PG_SONG ? BTN_SEQ : p == PG_SOUND ? B_SOUND : p == PG_FX ? BTN_FX : p == PG_GLOBAL ? BTN_GLO : B_MIX; }

static int song_rec; /* REC on SONG: what is played becomes the song */
static int page = PG_SOUND, sub, track, cursor, rec; /* it starts on SOUND's KIT */
static int kit_tab(void) { return page == PG_SOUND && !sub; }
static const theme_t *th;

/* ---- the knobs: every value is a parameter with a name, a range and a way to show it */
enum { F_NUM,
       F_SEMI,
       F_MACHINE,
       F_KIT,
       F_VOICE,
       F_ONOFF,
       F_STEP,
       F_THEME,
       F_16TH,
       F_PCT,
       F_FILTER,
       F_DIST,
       F_SYNC,
       F_INCH,
       F_PROB,
       F_LOCK,
       F_LOCKSEMI,
       F_TIMES,
       F_RATCHET,
       F_END,
       F_NONE };
enum { P_TUNE,
       P_DECAY,
       P_TONE,
       P_LEVEL,
       P_MACHINE,
       P_VOICE,
       P_EXTRA,
       P_SEND,
       P_STEP,
       P_STVEL,
       P_STVOICE,
       P_STVOICE2, /* its second sound */
       P_STVEL2,
       P_STPROB, /* the cursor's step: its chance, its locks */
       P_LTUNE,
       P_LDECAY,
       P_STRAT, /* and its ratchet */
       P_MUTE,
       P_DRIVE,
       P_BPM,
       P_SWING,
       P_LENGTH,
       P_THEME,
       P_DTIME,
       P_DFDBK,
       P_CLOCK,
       P_RSEND, /* the effects (fx.c) */
       P_CSEND,
       P_DUCK,
       P_RSIZE,
       P_RDAMP,
       P_CRATE,
       P_CDEPTH,
       P_PUMP,
       P_FILTER,
       P_RESO,
       P_DTYPE,
       P_CCOUT,
       P_SYNC, /* MIDI in */
       P_SELCH,
       P_RXCH,
       P_PART, /* the song */
       P_PPAT,
       P_TIMES,
       P_END,
       P_KIT,  /* KIT: the machine of all eight tracks */
       P_DRUM, /* and the track's drum: VOICE, and the steps that play it go along */
       P_NONE, /* an empty knob */
       PARAMS };
static const struct {
  const char *name;
  uint8_t lo, hi, fmt;
} PARAM[PARAMS] = {
    [P_TUNE] = {"TUNE", 0, 127, F_SEMI},
    [P_DECAY] = {"DECAY", 0, 127, F_NUM},
    [P_TONE] = {"TONE", 0, 127, F_NUM},
    [P_LEVEL] = {"LEVEL", 0, 127, F_NUM},
    [P_MACHINE] = {"MACHINE", 0, 0, F_MACHINE}, /* up to: phi() */
    [P_VOICE] = {"VOICE", 0, 0, F_VOICE},
    [P_EXTRA] = {"EXTRA", 0, 127, F_NUM},
    [P_SEND] = {"DELAY", 0, 127, F_NUM},
    [P_STEP] = {"STEP", 0, STEPS - 1, F_STEP},
    [P_STVEL] = {"VEL", 1, 127, F_NUM},
    [P_STVOICE] = {"VOICE", 0, 0, F_VOICE},
    [P_STVOICE2] = {"VOICE 2", 0, 0, F_VOICE},
    [P_STVEL2] = {"VEL 2", 1, 127, F_NUM},
    [P_STPROB] = {"PROB", 0, PROBS - 1, F_PROB},
    [P_LTUNE] = {"TUNE", 0, 127, F_LOCKSEMI}, /* 0: no lock (the track's) */
    [P_LDECAY] = {"DECAY", 0, 127, F_LOCK},
    [P_STRAT] = {"RATCHET", 0, RATCHETS - 1, F_RATCHET},
    [P_MUTE] = {"MUTE", 0, 1, F_ONOFF},
    [P_DRIVE] = {"DRIVE", 0, 127, F_NUM},
    [P_BPM] = {"BPM", 40, 250, F_NUM},
    [P_SWING] = {"SWING", 0, 100, F_PCT},
    [P_LENGTH] = {"LENGTH", 1, STEPS, F_NUM},
    [P_THEME] = {"THEME", 0, THEME_COUNT - 1, F_THEME},
    [P_DTIME] = {"TIME", 1, 16, F_16TH},
    [P_DFDBK] = {"FDBK", 0, 127, F_NUM},
    [P_CLOCK] = {"CLOCK", 0, 1, F_ONOFF},
    [P_RSEND] = {"REVERB", 0, 127, F_NUM},
    [P_CSEND] = {"CHORUS", 0, 127, F_NUM},
    [P_DUCK] = {"DUCK", 0, 127, F_NUM},
    [P_RSIZE] = {"SIZE", 0, 127, F_NUM},
    [P_RDAMP] = {"DAMP", 0, 127, F_NUM},
    [P_CRATE] = {"RATE", 0, 127, F_NUM},
    [P_CDEPTH] = {"DEPTH", 0, 127, F_NUM},
    [P_PUMP] = {"PUMP", 0, 127, F_NUM},
    [P_FILTER] = {"FILTER", 0, 127, F_FILTER},
    [P_RESO] = {"RESO", 0, 127, F_NUM},
    [P_DTYPE] = {"TYPE", 0, DISTS - 1, F_DIST},
    [P_CCOUT] = {"CC OUT", 0, 1, F_ONOFF},
    [P_SYNC] = {"SYNC", 0, SYNCS - 1, F_SYNC},
    [P_SELCH] = {"SEL CH", 0, 16, F_INCH},
    [P_RXCH] = {"TRK CH", 0, 16, F_INCH},
    [P_PART] = {"PART", 0, 0, F_STEP},
    [P_PPAT] = {"PATTERN", 0, PATTERNS - 1, F_STEP},
    [P_TIMES] = {"TIMES", 0, TIMES, F_TIMES}, /* 0: HOLD */
    [P_END] = {"END", 0, 1, F_END},
    [P_KIT] = {"KIT", 0, 0, F_KIT},
    [P_DRUM] = {"DRUM", 0, 0, F_VOICE},
    [P_NONE] = {"", 0, 0, F_NONE},
};

static int knobs[4];
static int row; /* SONG: the part chosen */

/* a voice of the cursor's step, or none (-1) */
static int is_step_voice(int id) { return id == P_STVOICE || id == P_STVOICE2; }
static int machine_of(int t) { return song.track[t].machine; }

static int phi(int id) { /* a parameter's highest value */
  int n = id == P_PART ? song_parts() : 0;
  return id == P_PART                       ? (n ? n - 1 : 0)
         : id == P_MACHINE || id == P_KIT   ? machine_count() - 1
         : id == P_VOICE || id == P_DRUM || is_step_voice(id) ? machine_voices(machine_of(track)) - 1
                                            : PARAM[id].hi;
}

static int plo(int id) { return PARAM[id].lo; } /* and its lowest */

static const char *pname(int id) { /* EXTRA is what the voice's original called it */
  if (id == P_EXTRA) {
    const char *v = voice_name(machine_of(track), song.track[track].voice);
    return v[0] == 'B' && v[1] == 'D' ? "ATTACK" : v[0] == 'S' && v[1] == 'D' ? "SNAPPY"
                                                                              : "EXTRA";
  }
  if (id == P_LTUNE || id == P_LDECAY) {
    return id == P_LTUNE ? "L TUNE" : "L DECAY";
  }
  return PARAM[id].name;
}

static int nearest_voice(int m, int v) { /* the voice of machine m nearest v that it has (a kit lacks some) */
  int hi = machine_voices(m) - 1;
  v = v < 0 ? 0 : v > hi ? hi
                         : v;
  for (int d = 0; d <= hi; d++) {
    if (v - d >= 0 && machine_has(m, v - d)) {
      return v - d;
    }
    if (v + d <= hi && machine_has(m, v + d)) {
      return v + d;
    }
  }
  return v;
}

static int subpages(void) {
  return page == PG_GLOBAL || page == PG_FX ? 4
         : page == PG_PATTERN               ? 3
         : page == PG_SOUND                 ? 3
                                            : 1;
}

static const char *subpage_name(int i) { /* the tabs on the SOUND, FX and GLOBAL pages */
  static const char *const DRUM[3] = {"KIT", "PLAY", "MORE"}, *const GLOBAL[4] = {"TEMPO", "SETUP", "MIDI", "ABOUT"},
                           *const FX[4] = {"SENDS", "SPACE", "MOTION", "MASTER"};
  return page == PG_GLOBAL ? GLOBAL[i & 3] : page == PG_FX ? FX[i & 3]
                                                           : DRUM[i % 3];
}

static void pick_knobs(int *k) {
  static const uint8_t DRUM_STEP[4] = {P_STEP, P_STVOICE, P_STVEL, P_MACHINE};
  static const uint8_t DRUM_LAYER[4] = {P_STEP, P_STVOICE2, P_STVEL2, P_STRAT};
  static const uint8_t DRUM_LOCK[4] = {P_STEP, P_STPROB, P_LTUNE, P_LDECAY};
  static const uint8_t DRUM_KIT[4] = {P_KIT, P_MACHINE, P_DRUM, P_LEVEL};
  static const uint8_t DRUM_PLAY[4] = {P_TUNE, P_DECAY, P_TONE, P_LEVEL};
  static const uint8_t DRUM_MORE[4] = {P_MACHINE, P_VOICE, P_EXTRA, P_SEND};
  static const uint8_t MIX[4] = {P_LEVEL, P_SEND, P_RSEND, P_MUTE};
  static const uint8_t FX[4][4] = {{P_SEND, P_RSEND, P_CSEND, P_DUCK}, {P_DTIME, P_DFDBK, P_RSIZE, P_RDAMP}, {P_CRATE, P_CDEPTH, P_PUMP, P_NONE}, {P_FILTER, P_RESO, P_DRIVE, P_DTYPE}};
  static const uint8_t GLOBAL[4][4] = {{P_BPM, P_SWING, P_LENGTH, P_THEME}, {P_CLOCK, P_CCOUT, P_NONE, P_NONE}, {P_SYNC, P_SELCH, P_RXCH, P_NONE}, {P_NONE, P_NONE, P_NONE, P_NONE}};
  static const uint8_t SONG[4] = {P_PART, P_PPAT, P_TIMES, P_END};
  const uint8_t *src = page == PG_SONG ? SONG
                       : page == PG_MIX || page >= PG_SCOPE ? MIX
                       : page == PG_FX                    ? FX[sub & 3]
                       : page == PG_GLOBAL                ? GLOBAL[sub & 3]
                       : page == PG_PATTERN               ? (sub == 2 ? DRUM_LAYER : sub ? DRUM_LOCK : DRUM_STEP)
                                                          : (sub == 2 ? DRUM_MORE : sub ? DRUM_PLAY : DRUM_KIT);
  for (int i = 0; i < 4; i++) {
    k[i] = src[i];
  }
}

/* the pattern on screen (and edited): the one playing. A new one (song.pattern) takes over at the end of it */
static int shown(void) { return playing ? cur_pattern : song.pattern; }
static pattern_t *pat(void) { return &song.pat[shown()]; }

static uint8_t *pbyte(int id) { /* the byte behind a parameter, if it is one */
  track_t *d = &song.track[track];
  switch (id) {
    case P_TUNE:
      return &d->tune;
    case P_DECAY:
      return &d->decay;
    case P_TONE:
      return &d->tone;
    case P_LEVEL:
      return &d->level;
    case P_MACHINE:
      return &d->machine;
    case P_VOICE:
      return &d->voice;
    case P_EXTRA:
      return &d->extra;
    case P_SEND:
      return &d->send;
    case P_RSEND:
      return &d->rsend;
    case P_CSEND:
      return &d->csend;
    case P_DUCK:
      return &d->duck;
    case P_RSIZE:
      return &song.rsize;
    case P_RDAMP:
      return &song.rdamp;
    case P_CRATE:
      return &song.crate;
    case P_CDEPTH:
      return &song.cdepth;
    case P_PUMP:
      return &song.pump;
    case P_FILTER:
      return &song.filter;
    case P_RESO:
      return &song.reso;
    case P_DTYPE:
      return &song.dtype;
    case P_CCOUT:
      return &song.ccout;
    case P_SYNC:
      return &song.sync;
    case P_SELCH:
      return &song.selch;
    case P_RXCH:
      return &song.rxch[track];
    case P_CLOCK:
      return &song.clock;
    case P_DRIVE:
      return &song.drive;
    case P_BPM:
      return &song.bpm;
    case P_SWING:
      return &song.swing;
    case P_LENGTH:
      return &song.length;
    case P_THEME:
      return &song.theme;
    case P_DTIME:
      return &song.dtime;
    case P_DFDBK:
      return &song.dfdbk;
    case P_END:
      return &song.once;
  }
  return 0;
}

static int whole_kit(void);
static int pget(int id) {
  uint8_t *b = pbyte(id);
  if (b) {
    return *b;
  }
  switch (id) {
    case P_KIT: /* -1: they are mixed */
      return whole_kit();
    case P_DRUM:
      return song.track[track].voice;
    case P_STEP:
      return cursor;
    case P_STVEL:
      return step_vel(shown(), track, cursor);
    case P_STVOICE2:
      return pat()->flag[track][cursor] & STEP_ON ? step_two(shown(), track, cursor) : -1;
    case P_STVEL2:
      return step_vel2(shown(), track, cursor);
    case P_STVOICE: /* -1: a rest */
      return pat()->flag[track][cursor] & STEP_ON ? pat()->val[track][cursor] : -1;
    case P_STPROB:
      return pat()->prob[track][cursor] < PROBS ? pat()->prob[track][cursor] : 0;
    case P_LTUNE:
      return pat()->ltune[track][cursor];
    case P_LDECAY:
      return pat()->ldecay[track][cursor];
    case P_STRAT:
      return (pat()->flag[track][cursor] & STEP_RAT) >> RAT_SHIFT;
    case P_MUTE:
      return song.mute >> track & 1;
    case P_PART:
      return row;
    case P_PPAT: /* (no parts yet: the pattern there is) */
      return song.part[row].pat ? song.part[row].pat - 1 : shown();
    case P_TIMES:
      return song.part[row].pat ? song.part[row].times : 1;
  }
  return 0;
}

static void flip16(uint16_t *bits, int b, int on) {
  *bits = (uint16_t)(on ? *bits | 1u << b : *bits & ~(1u << b));
}

static void step_on(pattern_t *p, int t, int s) { /* a rest becomes a step with the track's voice */
  if (!(p->flag[t][s] & STEP_ON)) {
    p->val[t][s] = song.track[t].voice;
    p->flag[t][s] |= STEP_ON;
  }
}

static more_t *more(pattern_t *p) { return &song.more[p - song.pat]; }

static void step_set_vel(pattern_t *p, int t, int s, int vel) {
  uint8_t *b = &more(p)->vel[t][s];
  *b = (uint8_t)((*b & 128) | (vel < 1 ? 1 : vel > 127 ? 127 : vel));
  p->flag[t][s] &= (uint8_t)~STEP_ACC;
}

static void step_set_two(pattern_t *p, int t, int s, int v, int vel) { /* v -1: no second sound */
  more_t *m = more(p);
  int q = vel >> 3;
  m->vel[t][s] = (uint8_t)((m->vel[t][s] & 127) | (v < 0 ? 0 : (q >> 3) << 7));
  m->two[t][s] = (uint8_t)(v < 0 ? 0 : (v + 1) | (q & 7) << 5);
}

static void step_clear(pattern_t *p, int t, int s) { /* a rest: none of what the step had */
  more(p)->vel[t][s] = more(p)->two[t][s] = 0;
  p->flag[t][s] = 0;
  p->prob[t][s] = 0;
  p->ltune[t][s] = p->ldecay[t][s] = NO_LOCK;
}

static uint32_t row_at; /* when it was chosen by hand: it follows what plays again a while later */
static void row_to(int r) {
  row = r;
  row_at = millis();
  if (!playing && song.part[row].pat) { /* (stopped, PATTERN shows it: SEQ goes there to edit it) */
    song.pattern = (uint8_t)(song.part[row].pat - 1);
  }
}

/* the track's drum becomes v, in every pattern: its steps on the old one go along. Steps that were on v already take the
 * old one, so turning back always brings back what was there. (A break's steps stay on their slices) */
static void drum_to(int v) {
  int old = song.track[track].voice;
  song.track[track].voice = (uint8_t)v;
  for (int p = 0; p < PATTERNS && machine_kit(machine_of(track)); p++) {
    for (int s = 0; s < STEPS; s++) {
      uint8_t *a = &song.pat[p].val[track][s], *b = &song.more[p].two[track][s];
      int two = step_two(p, track, s);
      if (song.pat[p].flag[track][s] & STEP_ON) {
        *a = *a == old ? (uint8_t)v : *a == v ? (uint8_t)old : *a;
      }
      if (two == old || two == v) {
        *b = (uint8_t)((*b & 0xE0) | ((two == old ? v : old) + 1));
      }
    }
  }
}

static void set_kit(int k);
static void pset(int id, int v) {
  uint8_t *b = pbyte(id);
  if (b) {
    *b = (uint8_t)v;
    if (id == P_MACHINE) { /* a kit: a voice it has (not one it lacks) */
      while (v && machine_empty(v)) { /* (a fader or a CC on an empty slot: the machine before) */
        v--;
      }
      *b = (uint8_t)v;
      song.track[track].keyed = (uint8_t)!machine_kit(v);
      song.track[track].voice = (uint8_t)nearest_voice(v, song.track[track].voice);
    }
  } else if (id == P_KIT) {
    while (v && (machine_empty(v) || !machine_kit(v))) { /* (a fader on an empty slot, or a break: the kit before) */
      v--;
    }
    set_kit(v);
  } else if (id == P_DRUM) {
    drum_to(v);
  } else if (id == P_PART) {
    row_to(v);
  } else if (id == P_PPAT) {
    if (!song.part[row].pat) {
      song.part[row].times = 1;
    }
    song.part[row].pat = (uint8_t)(v + 1);
    row_to(row);
  } else if (id == P_TIMES) {
    if (song.part[row].pat) {
      song.part[row].times = (uint8_t)v;
    }
    row_to(row);
  } else if (id == P_STEP) {
    cursor = v;
  } else if (id == P_STVEL) { /* on a rest: the step comes on too */
    step_on(pat(), track, cursor);
    step_set_vel(pat(), track, cursor, v);
  } else if (id == P_STVOICE2) {
    int had = pget(P_STVOICE2) >= 0;
    if (v >= 0) {
      step_on(pat(), track, cursor);
    }
    step_set_two(pat(), track, cursor, v, had ? pget(P_STVEL2) : 100);
  } else if (id == P_STVEL2) { /* (nothing to set without a second sound) */
    if (pget(P_STVOICE2) >= 0) {
      step_set_two(pat(), track, cursor, pget(P_STVOICE2), v);
    }
  } else if (id == P_STPROB || id == P_LTUNE || id == P_LDECAY) { /* (on a rest: the step comes on too) */
    pattern_t *p = pat();
    if (v) {
      step_on(p, track, cursor);
    }
    (id == P_STPROB ? p->prob : id == P_LTUNE ? p->ltune : p->ldecay)[track][cursor] = (uint8_t)v;
  } else if (id == P_STRAT) {
    if (v) {
      step_on(pat(), track, cursor);
    }
    uint8_t *f = &pat()->flag[track][cursor];
    *f = (uint8_t)((*f & ~STEP_RAT) | v << RAT_SHIFT);
  } else if (id == P_STVOICE) {
    if (v < 0) {
      step_clear(pat(), track, cursor);
    } else {
      pat()->val[track][cursor] = (uint8_t)v;
      pat()->flag[track][cursor] |= STEP_ON;
      song.track[track].voice = (uint8_t)v; /* new steps get it too */
    }
  } else if (id == P_MUTE) {
    flip16(&song.mute, track, v);
  }
}

static void pformat(int id, int v, char *out) {
  const char *s = 0;
  int n;
  if (id == P_DUCK && !track) { /* track 1 is what ducks the others */
    out[0] = 'K', out[1] = 'E', out[2] = 'Y', out[3] = 0;
    return;
  }
  switch (PARAM[id].fmt) {
    case F_LOCKSEMI:
      if (v == NO_LOCK) {
        s = "--";
        break;
      }
      /* fall through */
    case F_SEMI:
      n = (v - 64) * 12 / 64;
      out[0] = n < 0 ? '-' : '+';
      format_int(out + 1, n < 0 ? -n : n);
      if (!n) {
        out[0] = '0', out[1] = 0;
      }
      return;
    case F_LOCK:
      if (v == NO_LOCK) {
        s = "--";
        break;
      }
      format_int(out, v);
      return;
    case F_PROB:
      format_int(out, PROB_PCT[v % PROBS]);
      for (n = 0; out[n]; n++) {
      }
      out[n] = '%', out[n + 1] = 0;
      return;
    case F_KIT:
      s = v < 0 ? "MIXED" : machine_name(v);
      break;
    case F_MACHINE:
      s = machine_name(v);
      break;
    case F_VOICE:
      s = v < 0 ? "--" : voice_name(machine_of(track), v);
      break;
    case F_ONOFF:
      s = v ? "ON" : "OFF";
      break;
    case F_TIMES:
      if (!v) {
        s = "HOLD";
        break;
      }
      out[0] = 'X';
      format_int(out + 1, v);
      return;
    case F_RATCHET:
      out[0] = 'X';
      format_int(out + 1, RATCHET[v & 7]);
      return;
    case F_END:
      s = v ? "STOP" : "LOOP";
      break;
    case F_THEME:
      s = THEMES[v].name;
      break;
    case F_STEP:
      format_int(out, v + 1);
      return;
    case F_16TH: {
      format_int(out, v);
      char *o = out;
      while (*o) {
        o++;
      }
      o[0] = '/', o[1] = '1', o[2] = '6', o[3] = 0;
      return;
    }
    case F_PCT:
      format_int(out, 50 + v / 4); /* the swung 16th's share of the pair */
      return;
    case F_FILTER: /* LP or HP and how far, OFF in the middle */
      if (v == 64) {
        s = "OFF";
        break;
      }
      out[0] = v < 64 ? 'L' : 'H', out[1] = 'P', out[2] = ' ';
      format_int(out + 3, v < 64 ? 64 - v : v - 64);
      return;
    case F_DIST:
      s = DIST_NAME[v % DISTS];
      break;
    case F_SYNC:
      s = v == SYNC_AUTO ? "AUTO" : v == SYNC_EXT ? "EXT" : "INT";
      break;
    case F_INCH:
      if (!v) {
        s = "OFF";
        break;
      }
      format_int(out, v);
      return;
    case F_NONE:
      out[0] = 0;
      return;
    default:
      format_int(out, v);
      return;
  }
  int i = 0;
  for (; s[i] && i < 7; i++) { /* (7: what fits a knob) */
    out[i] = s[i];
  }
  out[i] = 0;
}

/* ---- drawing helpers */
static int len(const char *s) {
  int n = 0;
  while (s[n]) {
    n++;
  }
  return n;
}

static void text_center(int x, int w, int y, const char *s, uint16_t color, int font) {
  text(x + (w - text_width(s, font)) / 2, y, s, color, font);
}

static uint16_t ink(void) { return blend(th->dim, th->text, 9); } /* what the pictures are drawn in */
static uint16_t tcolor(int t) { return (song.mute >> t & 1) ? th->dim : th->track[t]; }

/* the drum kit all eight tracks are on, or -1: they are mixed */
static int whole_kit(void) {
  int m = machine_of(0);
  for (int t = 1; t < TRACKS; t++) {
    m = machine_of(t) == m ? m : -1;
  }
  return m >= 0 && machine_kit(m) ? m : -1;
}

/* a track's label, 3 characters: its machine, or when all are on one kit its sound (KICK2: KI2) */
static const char *track_short(int t) {
  static char s[4];
  if (whole_kit() < 0) {
    return machine_label(machine_of(t));
  }
  const char *v = voice_name(machine_of(t), song.track[t].voice);
  int n = 0;
  while (v[n]) {
    n++;
  }
  for (int i = 0; i < 4; i++) {
    s[i] = i < 3 && i < n ? v[i] : 0;
  }
  if (n > 3 && v[n - 1] >= '0' && v[n - 1] <= '9') {
    s[2] = v[n - 1];
  }
  return s;
}

static int append(char *out, int i, const char *a) {
  for (; *a && i < 14; a++) {
    out[i++] = *a;
  }
  out[i] = 0;
  return i;
}

static void track_title(int t, char *out, int label) { /* "3 909 CH"; label: the machine's label */
  out[0] = (char)('1' + t);
  out[1] = ' ';
  int i = append(out, 2, label ? machine_label(machine_of(t)) : machine_name(machine_of(t)));
  out[i++] = ' ';
  append(out, i, voice_name(machine_of(t), song.track[t].voice));
}

/* the MIDI clock (fm1.h): SYNC AUTO follows a clock when one comes in; EXT only that, INT the song's tempo, and
 * CLOCK sends those two */
static void clock_setup(void) {
  clock_follow(song.sync);
  clock_send(song.clock);
  clock_tempo(song.bpm * 100u);
}

/* the tempo: the song's, or following a clock in, the clock's (-- before one comes) */
/* a followed clock's tempo as shown: it moves on only when the measured one is 0.7 BPM away (a Bluetooth clock's
 * small wobble across a half BPM doesn't flicker it) */
static uint32_t ext_bpm(void) {
  static uint32_t shown;
  uint32_t m = clock_bpm();
  if (!m) {
    shown = 0;
  } else if (!shown || m > shown * 100u + 70u || m + 70u < shown * 100u) {
    shown = (m + 50u) / 100u;
  }
  return shown;
}

static void tempo_text(char *s) {
  int follow = clock_following();
  uint32_t ext = follow ? ext_bpm() : 0;
  if (follow && !ext) {
    s[0] = '-', s[1] = '-', s[2] = 0;
  } else {
    format_int(s, follow ? (int32_t)ext : song.bpm);
  }
}

/* ---- the header: page, track (or a message), pattern, tempo, transport */
static char toast_msg[16];
static uint32_t toast_until;
static int picking = -1;   /* PRESETS is turning to this pattern (it is chosen once the knob rests) */
static uint32_t picked_at; /* when it last turned */

static void draw_transport(void) {
  char s[12];
  int want = playing && song_on ? song_want : 0;
  int next = picking >= 0 ? picking : want && want != SONG_NEXT ? want - 1 : playing && song_on ? shown() : song.pattern, queued = next != shown();
  rect(166, 0, 74, HEAD_T, th->bg);
  s[0] = 'P';
  format_int(s + 1, (queued ? next : shown()) + 1);
  text(170, 3, s, queued ? th->accent : th->dim, FONT_SMALL);
  tempo_text(s);
  text(218 - text_width(s, FONT_SMALL), 3, s, clock_following() ? th->accent : th->text, FONT_SMALL);
  int red = rec || song_rec;
  uint16_t c = red ? RGB(255, 60, 60) : th->text;
  if (playing) {
    for (int i = 0; i < 6; i++) {
      rect(224 + i, 5 + i, 1, 13 - 2 * i, c);
    }
  } else {
    rect(224, 6, 10, 10, red ? c : th->dim);
  }
}

static int head_w(void) { return text_width(PAGE_NAME[page], FONT_SMALL) + 14; }

static void draw_track_chip(void) {
  int x = head_w() + 4;
  rect(x, 0, 166 - x, HEAD_T, th->bg);
  if (toast_until) { /* cut to the room there is */
    char s[16];
    int n = 0;
    for (; toast_msg[n]; n++) {
      s[n] = toast_msg[n];
    }
    s[n] = 0;
    while (n > 0 && text_width(s, FONT_SMALL) > 164 - x) {
      s[--n] = 0;
    }
    text(x + 2, 3, s, th->accent, FONT_SMALL);
    return;
  }
  char s[16];
  track_title(track, s, 0);
  if (text_width(s, FONT_SMALL) + 2 > 164 - x) { /* too long for the room: the machine's label */
    track_title(track, s, 1);
  }
  text(x + 2, 3, s, tcolor(track), FONT_SMALL);
}

/* a sign of parchment, a line inside its edge */
static void sign(int x, int y, int w, int h, uint16_t c) {
  rect(x, y, w, h, c);
  int in = w < 60 ? 1 : 2;
  frame(x + in, y + in, w - 2 * in, h - 2 * in, blend(c, th->bg, 6));
}

static void draw_header(void) {
  static const int8_t KNOT[12] = {0, 1, 1, 1, 1, 0, 0, -1, -1, -1, -1, 0}; /* two cords, one over the other */
  int w = head_w();
  rect(0, 0, SCREEN_W, HEAD_H, th->bg);
  for (int i = 0; i < SCREEN_W; i++) {
    int k = KNOT[i % 12];
    pixel(i, 22 - k, blend(th->bg, th->dim, 7));
    pixel(i, 22 + k, blend(th->bg, ink(), 12));
  }
  sign(0, 0, w, HEAD_T, th->accent);
  text(7, 3, PAGE_NAME[page], th->bg, FONT_SMALL);
  draw_track_chip();
  draw_transport();
}

static void toast(const char *s) {
  int i = 0;
  for (; s[i] && i < 15; i++) {
    toast_msg[i] = s[i];
  }
  toast_msg[i] = 0;
  toast_until = millis() + 1200;
  draw_track_chip();
}

/* ---- the knob bar */
static void draw_knob(int k) {
  int id = knobs[k], x = k * 60, v = pget(id);
  uint16_t c = th->knob[k];
  char s[16];
  rect(x, KNOB_Y, 59, 56, th->panel);
  if (id == P_NONE) {
    return;
  }
  rect(x, KNOB_Y, 59, 1, c);
  for (int i = 0; i < 3; i++) { /* a point hangs from it */
    rect(x + 27 + i, KNOB_Y + 1 + i, 5 - 2 * i, 1, c);
  }
  text_center(x, 59, KNOB_Y + 3, pname(id), blend(th->text, th->bg, 4), FONT_SMALL);
  pformat(id, v, s);
  if (len(s) <= 3) {
    text_center(x, 59, KNOB_Y + 15, s, th->text, FONT_BIG);
  } else {
    text_center(x, 59, KNOB_Y + 24, s, th->text, FONT_SMALL);
  }
  int lo = plo(id), hi = phi(id), fill = v < lo ? 0 : hi > lo ? (v - lo) * 51 / (hi - lo)
                                                              : 51;
  rect(x + 4, KNOB_Y + 50, fill, 2, c);
  rect(x + 4 + fill, KNOB_Y + 50, 51 - fill, 2, th->beat);
}

/* ---- PATTERN: 9 rows of 16 steps */
#define GRID_Y 28
#define ROW_H 16
#define CELL_X 30
#define CELL_W 13
static uint32_t flash_until[TRACKS];

static void draw_label(int t) {
  int y = page == PG_MIX ? 28 : GRID_Y + t * ROW_H, x = page == PG_MIX ? 5 + t * 29 : 0, w = 27;
  int lit = t == track || flash_until[t];
  rect(x, y, w, 15, lit ? tcolor(t) : th->bg);
  text_center(x, w, y, track_short(t), lit ? th->bg : tcolor(t), FONT_SMALL);
}

/* a drum step has its track's color, or on another sound than the track's its voice's (kicks like the first track's color, snares the second's ...);
 * a synth's by its track */
static uint16_t voice_color(int t, int v) {
  static const uint8_t FAMILY[22] = {0, 0, 1, 1, 2, 2, 5, 5, 6, 3, 4, 4, 4, 7, 7, 3, 5, 5, 6, 6, 3, 2};
  if (song.mute >> t & 1) {
    return th->dim;
  }
  if (machine_kit(machine_of(t)) && v == song.track[t].voice) { /* the track's own sound: its lane's color */
    return th->track[t];
  }
  return machine_kit(machine_of(t)) ? th->track[FAMILY[v % 22]] : th->track[v % 8];
}

static uint16_t dimmed(uint16_t c, int vel) { /* a step's color, darker the softer it is */
  int k = vel >= 96 ? 16 : 4 + vel / 8;
  return (uint16_t)(((c >> 11) * k >> 4) << 11 | ((c >> 5 & 63) * k >> 4) << 5 | ((c & 31) * k >> 4));
}

static int playhead_drawn = -1;

static void stud(int x, int y, int r, uint16_t c) { /* a diamond */
  for (int i = -r; i <= r; i++) {
    int w = r - (i < 0 ? -i : i);
    rect(x - w, y + i, 2 * w + 1, 1, c);
  }
}

static void draw_cell(int t, int s) {
  int x = CELL_X + s * CELL_W, y = GRID_Y + t * ROW_H;
  pattern_t *p = pat();
  if (s >= song.length) {
    rect(x, y, CELL_W, 15, th->bg);
    return;
  }
  int f = p->flag[t][s], on = f & STEP_ON, vel = step_vel(shown(), t, s), acc = vel >= 112, two = step_two(shown(), t, s);
  int now = s == playhead_drawn, r = RATCHET[(f & STEP_RAT) >> RAT_SHIFT], pr = p->prob[t][s] % PROBS;
  uint16_t c = !on ? ((s & 3) ? th->off : th->beat) : dimmed(voice_color(t, p->val[t][s]), vel);
  if (now) { /* the playhead: its column lit */
    c = blend(c, th->text, on ? 7 : 3);
  }
  rect(x, y, CELL_W - 2, 15, c);
  rect(x + CELL_W - 2, y, 2, 15, th->bg);
  if (!on) { /* a stud */
    stud(x + 5, y + 7, 2, blend(c, th->dim, (s & 3) && !now ? 4 : 7));
  } else if (two < 0 && r <= 1 && !pr) { /* a plain hit: a shield with a boss */
    frame(x + 1, y + 1, CELL_W - 4, 13, blend(c, th->bg, 5));
    stud(x + 5, y + 7, 3, blend(c, th->bg, 10));
    stud(x + 5, y + 7, 1, c);
  }
  if (on && acc) { /* struck hard: a white cap */
    rect(x, y, CELL_W - 2, 3, th->text);
  }
  if (on && two >= 0) { /* a second sound: the cell's lower half */
    rect(x, y + 8, CELL_W - 2, 1, th->bg);
    rect(x, y + 9, CELL_W - 2, 6, dimmed(voice_color(t, two), step_vel2(shown(), t, s)));
  }
  if (on && pr) { /* PROB: the cell lit as far up as its chance, the rest of it dim */
    int h = 15 - (15 * PROB_PCT[pr] + 50) / 100;
    rect(x, y + (acc ? 3 : 0), CELL_W - 2, h - (acc ? 3 : 0) > 0 ? h - (acc ? 3 : 0) : 0, th->off);
  }
  if (on && (p->ltune[t][s] || p->ldecay[t][s])) { /* a lock: a dot in the corner */
    rect(x + CELL_W - 5, y + 11, 3, 3, th->text);
  }
  if (on && r > 1) { /* a ratchet: the cell cut in its hits (up to 4), x6 and x8 underlined too */
    int segs = r > 4 ? 4 : r;
    for (int k = 1; k < segs; k++) {
      rect(x + k * (CELL_W - 2) / segs, y + 3, 1, 12, th->bg);
    }
    if (r > 4) {
      rect(x, y + 13, CELL_W - 2, 2, th->text);
    }
  }
  if (t == track && s == cursor) {
    frame(x, y, CELL_W - 2, 15, th->text);
  }
}

static void draw_playhead(int s) {
  int was = playhead_drawn;
  playhead_drawn = s;
  for (int t = 0; t < TRACKS; t++) {
    if (was >= 0) {
      draw_cell(t, was);
    }
    if (s >= 0) {
      draw_cell(t, s);
    }
  }
}

static void draw_row(int t) {
  draw_label(t);
  for (int s = 0; s < STEPS; s++) {
    draw_cell(t, s);
  }
}

/* ---- SOUND: the track's name, its decay drawn, and what both knob pages hold */
static void draw_tabs(void) { /* a page's pages of knobs, as tabs: SEL moves on */
  int n = subpages(), w = 232 / n;
  for (int i = 0; i < n; i++) {
    if (i == sub) {
      sign(4 + i * w, 160, w - 4, 20, th->accent);
    } else {
      rect(4 + i * w, 160, w - 4, 20, th->panel);
    }
    text_center(4 + i * w, w - 4, 162, subpage_name(i), i == sub ? th->bg : th->dim, FONT_SMALL);
  }
}

/* SOUND's KIT: the tracks as pads in their colors, each its machine and its drum; white as it sounds, the one chosen
 * framed. The SMK-37's pads 1-4 and 5-8 of a row, the first eight white keys */
static void draw_tile(int t) {
  int x = 1 + (t & 3) * 60, y = 28 + (t >> 2) * 66, m = machine_of(t);
  const char *v = voice_name(m, song.track[t].voice);
  char s[16];
  /* by the drum: 0 a war drum, 1 a snare, 2 a shield, 3 two of them, 4 hammer and anvil, 5 a barrel, 6 axes, 7 a bell */
  static const uint8_t EMBLEM[22] = {0, 0, 1, 1, 6, 4, 5, 5, 5, 2, 3, 7, 7, 7, 7, 2, 5, 5, 5, 5, 2, 6};
  uint16_t c = tcolor(t), dark = th->bg;
  int hit = flash_until[t] != 0, on = t == track;
  uint16_t face = hit ? th->text : on ? c : blend(dark, c, 2), edge = hit || on ? th->text : c;
  rect(x, y, 58, 62, on ? th->text : dark);
  rect(x + 2, y + 2, 54, 58, dark);
  rect(x + 3, y + 3, 52, 56, face);
  emblem(x + 3, y + 3, EMBLEM[song.track[t].voice % 22], hit || on ? blend(face, dark, 5) : blend(dark, c, 1), hit ? blend(face, c, 8) : on ? blend(c, th->text, 5) : c);
  frame(x + 3, y + 3, 52, 56, edge);
  for (int k = 0; k < 4; k++) {
    stud(x + (k & 1 ? 54 : 3), y + (k & 2 ? 58 : 3), 2, edge);
  }
  uint16_t small = hit || on ? dark : blend(c, th->text, 4);
  format_int(s, t + 1);
  text(x + 8, y + 5, s, small, FONT_SMALL);
  const char *name = text_width(machine_name(m), FONT_SMALL) > 32 ? machine_label(m) : machine_name(m);
  text(x + 51 - text_width(name, FONT_SMALL), y + 5, name, small, FONT_SMALL);
  int big = text_width(v, FONT_BIG) <= 51;
  int i = append(s, 0, v);
  while (!big && text_width(s, FONT_SMALL) > 50) {
    s[--i] = 0;
  }
  int at = y + (big ? 21 : 32), font = big ? FONT_BIG : FONT_SMALL;
  if (!hit && !on) { /* its shadow */
    text_center(x - 1, 58, at + 1, s, face, font);
    text_center(x + 1, 58, at + 1, s, face, font);
  }
  text_center(x, 58, at, s, hit || on ? dark : th->text, font);
}

static void draw_sound(void) {
  rect(0, BODY_Y, SCREEN_W, BODY_H, th->bg);
  if (!sub) {
    for (int t = 0; t < TRACKS; t++) {
      draw_tile(t);
    }
  } else { /* the machine, the voice, and how it rings */
    uint8_t h[224];
    int v = song.track[track].voice, x = text(8, 30, machine_name(machine_of(track)), th->track[track], FONT_BIG);
    text(x + 10, 30, voice_name(machine_of(track), v), voice_color(track, v), FONT_BIG);
    drum_envelope(track, v, h, 224);
    rect(8, 70, 224, 71, th->bg);
    for (int i = 0; i < 224; i++) {
      int hh = h[i] * 70 / 255;
      rect(8 + i, 140 - hh, 1, hh + 1, voice_color(track, v));
    }
  }
  draw_tabs();
}

/* ---- MIX: a strip per track */
static void draw_strip(int t) {
  int x = 5 + t * 29, h = song.track[t].level * 116 / 127;
  draw_label(t);
  rect(x, 48, 27, 116 - h, th->off);
  rect(x, 48 + 116 - h, 27, h, tcolor(t));
  rect(x, 166, 27, 15, th->bg);
  if (song.mute >> t & 1) {
    text_center(x, 27, 166, "M", th->text, FONT_SMALL);
  }
}

/* ---- FX: what each tab's knobs do, drawn */
static void draw_fx(void) {
  rect(0, BODY_Y, SCREEN_W, 160 - BODY_Y, th->bg);
  if (sub == 0) { /* SENDS: every track's three sends and its ducking */
    static const char *const ROW[4] = {"DLY", "REV", "CHO", "DCK"};
    for (int r = 0; r < 4; r++) {
      int y = 34 + r * 30;
      text(8, y + 4, ROW[r], th->dim, FONT_SMALL);
      for (int t = 0; t < TRACKS; t++) {
        const track_t *d = &song.track[t];
        int v = r == 0 ? d->send : r == 1 ? d->rsend
                               : r == 2   ? d->csend
                               : t        ? d->duck
                                          : 0,
            h = v * 24 / 127, x = 44 + t * 21;
        rect(x, y, 18, 24 - h, th->off);
        rect(x, y + 24 - h, 18, h, r == 3 && !t ? th->off : tcolor(t));
        if (t == track) {
          rect(x, y + 25, 18, 2, th->text);
        }
      }
    }
  } else if (sub == 1) { /* SPACE: the echoes, and the reverb's tail */
    text(8, 30, "DELAY", th->dim, FONT_SMALL);
    for (int s = 0; s < STEPS; s++) {
      rect(8 + s * 14, 96, 12, 2, (s & 3) ? th->off : th->beat);
    }
    int h = 48;
    rect(8, 94 - h, 10, h, th->text);
    h = h * 3 / 4;
    for (int s = song.dtime; s < STEPS && h > 1; s += song.dtime) {
      rect(8 + s * 14, 94 - h, 10, h, ink());
      h = h * song.dfdbk * 230 >> 15;
    }
    text(8, 104, "REVERB", th->dim, FONT_SMALL);
    int len = 40 + song.rsize * 180 / 127, dk = 256 - (12000 / len); /* how long it rings; DAMP darkens it */
    uint16_t c = song.rdamp > 80 ? th->dim : ink();
    for (int x = 0, a = 30 << 8; x < 224 && a > 255; x += 3, a = a * dk >> 8) {
      rect(8 + x, 152 - (a >> 8), 2, a >> 8, c);
    }
  } else if (sub == 2) { /* MOTION: the chorus's sweep, and how a duck comes back */
    text(8, 30, "CHORUS", th->dim, FONT_SMALL);
    int per = 200 - song.crate * 180 / 127, amp = 2 + song.cdepth * 18 / 127;
    for (int x = 0; x < 224; x++) {
      int p = x % per, tri = p < per / 2 ? p * 4 * amp / per - amp : (per - p) * 4 * amp / per - amp;
      rect(8 + x, 70 - tri, 1, 2, ink());
    }
    text(8, 100, "DUCK", th->dim, FONT_SMALL);
    int back = 4 + song.pump * 52 / 127; /* pixels to come back, per beat of 56 */
    for (int x = 0; x < 224; x++) {
      int p = x % 56, g = p >= back ? 40 : 4 + p * 36 / back;
      rect(8 + x, 152 - g, 1, g, (x % 56) < 2 ? tcolor(0) : th->off);
    }
  } else { /* MASTER: the filter's shape, and what the distortion does to a wave */
    text(8, 30, "FILTER", th->dim, FONT_SMALL);
    int f = song.filter, cut = f < 64 ? 4 + f * 100 / 63 : 4 + (f - 65) * 100 / 62, bump = song.reso * 20 / 127;
    for (int x = 0; x < 108; x++) {
      int d = f < 64 ? x - cut : cut - x, g = f == 64 ? 60 : d <= 0 ? 60
                                                                    : 60 - d * 2;
      if (f != 64 && d > -10 && d <= 0) {
        g += bump * (10 + d) / 10;
      }
      g = g < 1 ? 1 : g > 84 ? 84
                             : g;
      rect(8 + x, 150 - g, 1, g, ink());
    }
    text(128, 30, DIST_NAME[song.dtype % DISTS], th->dim, FONT_SMALL);
    rect(128, 101, 104, 1, th->off);
    for (int x = 0; x < 104; x++) {
      int32_t y = fx_curve((x - 52) * 32767 / 52);
      int yy = (y < -49151 ? -49151 : y > 49151 ? 49151
                                                : y) *
               48 / 49151;
      rect(128 + x, 101 - yy, 2, 2, th->text);
    }
  }
  draw_tabs();
}

/* ---- SCOPE: the output, from a rising zero crossing, 2 frames a pixel (~10 ms across) */
#define SCOPE_X 8
#define SCOPE_W 224
#define SCOPE_MID 100
static uint8_t scope_lo[SCOPE_W], scope_hi[SCOPE_W]; /* what each column has drawn */

static void draw_scope(int all) {
  static uint32_t next;
  uint32_t now = millis();
  if (!all && (int32_t)(now - next) < 0) {
    return;
  }
  next = now + 40;
  if (all) {
    rect(0, BODY_Y, SCREEN_W, 180 - BODY_Y, th->bg);
    for (int x = 0; x < SCOPE_W; x++) {
      scope_lo[x] = scope_hi[x] = SCOPE_MID;
    }
  }
  uint32_t end = scope_at, start = end - SCOPE_LEN + 1, at = end - SCOPE_W * 2; /* (no crossing: the latest) */
  for (uint32_t i = end - SCOPE_W * 2; i > start; i--) {
    if (scope[(i - 1) & (SCOPE_LEN - 1)] < 0 && scope[i & (SCOPE_LEN - 1)] >= 0) {
      at = i;
      break;
    }
  }
  rect(SCOPE_X, SCOPE_MID, SCOPE_W, 1, th->off);
  int prev = SCOPE_MID;
  for (int x = 0; x < SCOPE_W; x++) {
    int y = SCOPE_MID - scope[(at + (uint32_t)x * 2) & (SCOPE_LEN - 1)] * 68 / 32768;
    int lo = x ? (y < prev ? y : prev) : y, hi = x ? (y > prev ? y : prev) : y;
    prev = y;
    if (lo == scope_lo[x] && hi == scope_hi[x]) {
      continue;
    }
    rect(SCOPE_X + x, scope_lo[x], 1, scope_hi[x] - scope_lo[x] + 1, th->bg);
    if (scope_lo[x] <= SCOPE_MID && scope_hi[x] >= SCOPE_MID) {
      rect(SCOPE_X + x, SCOPE_MID, 1, 1, th->off);
    }
    rect(SCOPE_X + x, lo, 1, hi - lo + 1, th->accent);
    scope_lo[x] = (uint8_t)lo;
    scope_hi[x] = (uint8_t)hi;
  }
}

#define MLOG 9
static uint8_t mlog[MLOG][3]; /* the last messages in (midi_in() keeps them) */
static uint32_t mlog_n;

/* ---- MIDI IN: the last messages that came in, newest at the bottom, colored by the track they reach */
static void note_name(int n, char *o) {
  static const char NAME[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  int i = 0;
  for (const char *p = NAME[n % 12]; *p; p++) {
    o[i++] = *p;
  }
  format_int(o + i, n / 12 - 1);
}

static void put(char *s, int *n, const char *a) {
  while (*a && *n < 30) {
    s[(*n)++] = *a++;
  }
  s[*n] = 0;
}

static void put_int(char *s, int *n, int v) {
  char d[12];
  format_int(d, v);
  put(s, n, d);
}

static void draw_bt(void) {}

static void draw_midi(int all) {
  static uint32_t shown = ~0u;
  if (!all && shown == mlog_n) {
    return;
  }
  shown = mlog_n;
  rect(0, BODY_Y, SCREEN_W, 180 - BODY_Y, th->bg);
  if (!mlog_n) {
    text(8, 30, "NOTHING YET", th->dim, FONT_SMALL);
    text(8, 50, "CH 1-8: TRACKS 1-8", th->dim, FONT_SMALL);
    text(8, 70, "CH 10: SELECTED TRACK", th->dim, FONT_SMALL);
    text(8, 90, "CH 16: SONG", th->dim, FONT_SMALL);
    draw_bt();
    return;
  }
  int lines = mlog_n < MLOG ? (int)mlog_n : MLOG;
  for (int k = 0; k < lines; k++) {
    const uint8_t *m = mlog[(mlog_n - lines + k) % MLOG];
    int ch = m[0] & 15, kind = m[0] & 0xF0, n = 0;
    char s[32];
    s[0] = 0;
    put_int(s, &n, ch + 1);
    put(s, &n, ch < 9 ? "  " : " ");
    if (kind == 0x90 && m[2]) {
      char nn[8];
      note_name(m[1], nn);
      put(s, &n, "NOTE ");
      put(s, &n, nn);
      put(s, &n, " ");
      put_int(s, &n, m[2]);
    } else if (kind == 0x80 || kind == 0x90) {
      char nn[8];
      note_name(m[1], nn);
      put(s, &n, "OFF  ");
      put(s, &n, nn);
    } else if (kind == 0xB0) {
      put(s, &n, "CC ");
      put_int(s, &n, m[1]);
      put(s, &n, " = ");
      put_int(s, &n, m[2]);
    } else if (kind == 0xC0) {
      put(s, &n, "PROG ");
      put_int(s, &n, m[1]);
    } else if (kind == 0xE0) {
      put(s, &n, "BEND ");
      put_int(s, &n, (m[2] << 7 | m[1]) - 8192);
    } else if (kind == 0xA0 || kind == 0xD0) {
      put(s, &n, "PRESS ");
      put_int(s, &n, kind == 0xA0 ? m[2] : m[1]);
    }
    uint16_t c = ch < TRACKS ? th->track[ch] : ch == 9 ? th->track[track]
                                                       : th->accent;
    text(8, 28 + k * 17, s, k == lines - 1 ? c : th->dim, FONT_SMALL);
    rect(2, 32 + k * 17, 3, 9, c);
  }
  draw_bt();
}

/* ---- GLOBAL: the tempo, the theme, the load */
static void draw_cpu(void) { /* how much of the time the sound takes (on the FM-1: the emulator's clock is not real) */
  rect(120, 30, 116, 32, th->bg);
  char s[24] = "CPU ";
  format_int(s + 4, cpu_load);
  int i = len(s);
  s[i++] = '%', s[i] = 0;
  text(120, 30, s, cpu_peak > 85 ? RGB(255, 60, 60) : th->text, FONT_SMALL);
  char p[24] = "PEAK ";
  format_int(p + 5, cpu_peak);
  i = len(p);
  p[i++] = '%', p[i] = 0;
  text(120, 46, p, cpu_peak > 85 ? RGB(255, 60, 60) : th->dim, FONT_SMALL);
}

/* GLOBAL's ABOUT: who made what this is built from (README.md, "Credits", has all of it) */
static void draw_about(void) {
  static const char *const WHO[7][2] = {
      {"THUMPKIN", "BUILT ON FOMAJAM"}, {"FOMAJAM", "DAVID KONSUMER"}, {"FOMA", "DAVID KONSUMER"}, {"HORTATOR", "DEADACTIVE"},
      {"FELUCCA", "LEO KUROSHITA"},
      {"FONT", "MEDIEVALSHARP, WMK69"}, {"DOCK", "JOAKIM ERIKSSON"}};
  for (int i = 0; i < 7; i++) {
    text(6, 28 + i * 16, WHO[i][0], i ? th->dim : th->accent, FONT_SMALL);
    text(82, 28 + i * 16, WHO[i][1], i ? th->text : th->dim, FONT_SMALL);
  }
}

static void draw_global(void) {
  char s[16];
  rect(0, BODY_Y, SCREEN_W, BODY_H, th->bg);
  if (sub == 3) {
    draw_about();
    draw_tabs();
    return;
  }
  tempo_text(s);
  text(8, 30, s, th->accent, FONT_BIG);
  text(8 + text_width(s, FONT_BIG) + 6, 46, clock_following() ? "BPM EXT" : "BPM", th->dim, FONT_SMALL);
  /* the theme: the screen is already in it (turning THEME recolors everything), so its name and colors */
  text(8, 84, "THEME", th->dim, FONT_SMALL);
  text(8, 100, th->name, th->accent, FONT_BIG);
  for (int k = 0; k < TRACKS; k++) {
    rect(8 + k * 25, 142, 22, 14, th->track[k]);
  }
  draw_tabs();
  draw_cpu();
}

static int8_t white_of[KEY_COUNT], black_of[KEY_COUNT];

/* ---- SONG: what plays now and next, and the parts. Each pattern has a color of its own, on the pads too */
static const uint16_t PAT_COLOR[PATTERNS] = {
    RGB(255, 48, 40), RGB(255, 128, 0), RGB(255, 208, 0), RGB(168, 240, 0), RGB(40, 224, 40), RGB(0, 232, 136), RGB(0, 224, 224), RGB(0, 152, 255),
    RGB(56, 80, 255), RGB(136, 64, 255), RGB(208, 48, 255), RGB(255, 40, 184), RGB(255, 112, 128), RGB(255, 176, 112), RGB(176, 208, 255), RGB(255, 255, 255)};
static uint16_t pat_color(int i) { return song.theme ? PAT_COLOR[i] : blend(PAT_COLOR[i], RGB(88, 68, 44), 6); } /* on the screen */
#define ROWS (board_smk ? 7 : 4) /* (the FM-1 has the keys under them) */
static void pat_name(char *s, int p) {
  s[0] = 'P';
  format_int(s + 1, p + 1);
}
/* the FM-1's keys as SONG has them: a white key a pattern, in its color (dim: not in the song; a frame: no steps); the
 * one playing whole, the one asked for marked. The black keys go on to the next part */
static void draw_song_keys(void) {
  int live = playing && song_on, now = live ? shown() : song.part[row].pat ? song.part[row].pat - 1 : shown(), want = live ? song_want : 0;
  char s[8];
  for (int i = 0; i < PATTERNS; i++) {
    int x = i * 15, in = 0, on = i == now || want == i + 1;
    for (int k = 0; k < PARTS && song.part[k].pat; k++) {
      in |= song.part[k].pat == i + 1;
    }
    uint16_t c = pat_color(i);
    rect(x, 136, 14, 46, on || in ? c : pattern_used(i) ? dimmed(c, 0) : th->off);
    if (!on && !in) {
      rect(x + 1, 137, 12, 44, th->panel);
    } else if (!on) {
      rect(x + 1, 137, 12, 28, th->panel);
    }
    format_int(s, i + 1);
    if (i < 9) {
      text_center(x, 14, 165, s, on || in ? th->bg : pattern_used(i) ? c : th->dim, FONT_SMALL);
    } else { /* (two digits are wider than a key: one above the other) */
      s[1] = 0;
      text_center(x, 14, 154, s, on ? th->bg : in || pattern_used(i) ? c : th->dim, FONT_SMALL);
      format_int(s, (i + 1) % 10);
      text_center(x, 14, 166, s, on || in ? th->bg : pattern_used(i) ? c : th->dim, FONT_SMALL);
    }
  }
  for (int k = 0; k < KEY_COUNT; k++) {
    if (black_of[k] >= 0) { /* (it is right of the white key before it) */
      rect(white_of[k - 1] * 15 + 10, 134, 9, 20, th->bg);
      rect(white_of[k - 1] * 15 + 11, 134, 7, 18, want == SONG_NEXT ? th->accent : th->dim);
    }
  }
}
static void draw_song(void) {
  char s[16];
  int n = song_parts(), live = playing && song_on, now = live ? shown() : song.part[row].pat ? song.part[row].pat - 1 : shown();
  rect(0, BODY_Y, SCREEN_W, BODY_H, th->bg);
  dwarf(112, 56, board_smk ? KNOB_Y : 134, blend(th->bg, ink(), 1), blend(th->bg, ink(), 15));
  sign(4, 28, 62, 34, pat_color(now)); /* now */
  pat_name(s, now);
  text_center(4, 62, 28, s, th->bg, FONT_BIG);
  int times = live && !song_away && song_part >= 0 && song_part < n ? song.part[song_part].times : 0, i = 0;
  for (int k = 0; k < SONGS; k++) { /* which of the songs this is; a frame: the one that comes next */
    int on = k == song_at(), x = 200 + k * 20;
    rect(x, 27, 17, 17, on ? th->accent : song_swap ? th->accent : th->off);
    if (!on && song_swap) {
      rect(x + 1, 28, 15, 15, th->bg);
    }
    format_int(s, k + 1);
    text_center(x, 17, 27, s, on ? th->bg : song_swap ? th->accent : th->dim, FONT_SMALL);
  }
  if (live) {
    put(s, &i, "TIME ");
    put_int(s, &i, song_time);
    if (times && !song_free) {
      put(s, &i, " OF ");
      put_int(s, &i, times);
    }
    s[i] = 0;
    text(74, 28, s, th->text, FONT_SMALL);
    int want = song_want, last = !song_free && times && song_time >= times;
    i = 0;
    if (song_swap) {
      put(s, &i, "NEXT SONG ");
      put_int(s, &i, 2 - song_at());
    } else if (want || last) {
      int p = next_pattern(), end = song.once && !song_away && song_part >= n - 1 && (!want || want == SONG_NEXT);
      put(s, &i, end ? "THEN IT ENDS" : "NEXT P");
      if (!end) {
        put_int(s, &i, p + 1);
      }
    } else {
      put(s, &i, song_away ? (board_smk ? "PEDAL GOES ON" : "BLACK KEY GOES ON") : !times || song_free ? (board_smk ? "UNTIL THE PEDAL" : "UNTIL A BLACK KEY") : board_smk ? "" : "BLACK KEY = NEXT");
    }
    s[i] = 0;
    text(74, 45, s, want || last || song_swap ? th->accent : th->dim, FONT_SMALL);
  } else {
    put_int(s, &i, n);
    put(s, &i, n == 1 ? " PART" : " PARTS");
    s[i] = 0;
    text(74, 28, s, th->text, FONT_SMALL);
    text(74, 45, song_rec ? "PLAY RECORDS IT" : n ? "PLAY STARTS HERE" : board_smk ? "TAP PADS TO ADD" : "WHITE KEYS ADD", song_rec ? RGB(255, 60, 60) : th->dim, FONT_SMALL);
  }
  int top = row < ROWS - 2 || n <= ROWS ? 0 : row > n - 3 ? n - ROWS : row - ROWS + 3;
  for (int k = 0; k < ROWS && top + k < n; k++) {
    int r = top + k, y = 68 + k * 16, p = song.part[r].pat - 1, on = live && !song_away && r == song_part;
    if (r == row) {
      for (int q = 0; q < 8; q++) { /* (it fades towards the dwarf) */
        rect(q ? 92 + q * 4 : 0, y, q ? 4 : 96, 16, blend(th->beat, th->bg, q * 2));
      }
      rect(0, y, 3, 16, th->accent);
    }
    format_int(s, r + 1);
    text(24 - text_width(s, FONT_SMALL), y, s, on ? th->text : th->dim, FONT_SMALL);
    rect(32, y + 2, 12, 12, pat_color(p));
    frame(34, y + 4, 8, 8, blend(pat_color(p), th->bg, 6));
    pat_name(s, p);
    text(50, y, s, th->text, FONT_SMALL);
    pformat(P_TIMES, song.part[r].times, s);
    text(76, y, s, on ? th->accent : th->text, FONT_SMALL);
    int of = song.part[r].times, marks = of < 7 ? of : 7;
    for (int q = 0; q < marks; q++) { /* a mark a time (7 at most: a share of them), lit as they go by */
      rect(102 + q * 5, y + 4, 3, 8, on && q * of < song_time * marks ? pat_color(p) : blend(th->beat, th->dim, 6));
    }
  }
  if (!board_smk) {
    draw_song_keys();
  }
}

static void draw_body(void) {
  playhead_drawn = -1;
  rect(0, HEAD_H, SCREEN_W, KNOB_Y - HEAD_H, th->bg);
  if (page == PG_PATTERN) {
    for (int t = 0; t < TRACKS; t++) {
      draw_row(t);
    }
    march(156, blend(th->bg, ink(), 1), blend(th->bg, ink(), 13));
  } else if (page == PG_SOUND) {
    draw_sound();
  } else if (page == PG_MIX) {
    for (int t = 0; t < TRACKS; t++) {
      draw_strip(t);
    }
  } else if (page == PG_FX) {
    draw_fx();
  } else if (page == PG_SCOPE) {
    draw_scope(1);
  } else if (page == PG_MIDI) {
    draw_midi(1);
  } else if (page == PG_SONG) {
    draw_song();
  } else {
    draw_global();
  }
}

static void draw_knobs(void) {
  pick_knobs(knobs);
  for (int k = 0; k < 4; k++) {
    draw_knob(k);
  }
}

static void draw_all(void) {
  th = &THEMES[song.theme];
  clear(th->bg);
  draw_header();
  draw_body();
  draw_knobs();
}

/* ---- changing things */
static int dirty, other_dirty, save_pending; /* (the song in use; the other one) */
static uint32_t stopped_at; /* a save waits for the sound to stop */

static void set_page(int p) {
  if (p != page) {
    page = p;
    sub = 0;
    draw_all();
  }
}

static void cc_send(int id);
static void cc_dump(void);

static void set_track(int t) {
  if (t == track || t < 0 || t >= TRACKS) {
    return;
  }
  int old = track;
  track = t;
  cc_dump(); /* a controller on channel 10 follows the track */
  draw_track_chip();
  if (page == PG_PATTERN) { /* the cursor moves with it */
    draw_row(old);
    draw_row(t);
  } else if (page == PG_MIX) {
    draw_label(old);
    draw_label(t);
  } else if (kit_tab()) {
    draw_tile(old);
    draw_tile(t);
  } else if (page == PG_SOUND) {
    draw_sound();
  }
  draw_knobs();
}

static void changed(int id) { /* a parameter changed: show it where it shows */
  dirty = 1;
  cc_send(id == P_DRUM ? P_VOICE : id);
  if (id == P_THEME) {
    draw_all();
    return;
  }
  if (id == P_BPM || id == P_SYNC || id == P_CLOCK) {
    clock_setup();
  }
  if (id == P_BPM || id == P_SYNC || id == P_DTIME) {
    engine_tempo();
  }
  if (id == P_BPM || id == P_SYNC) {
    draw_transport();
  }
  if (id == P_MACHINE || id == P_VOICE || id == P_KIT || id == P_DRUM || is_step_voice(id)) {
    draw_track_chip();
  }
  if (id == P_MACHINE || id == P_KIT) { /* another machine: other values for the controller */
    cc_dump();
  }
  if (page == PG_PATTERN) {
    if (id == P_LENGTH || id == P_MUTE) {
      for (int t = 0; t < TRACKS; t++) {
        draw_row(t);
      }
    } else {
      draw_row(track);
    }
  } else if (page == PG_MIX) {
    draw_strip(track);
  } else if (page == PG_FX) {
    draw_fx();
  } else if (kit_tab()) {
    if (id == P_KIT) {
      draw_sound();
    } else if (id == P_MACHINE || id == P_VOICE || id == P_DRUM || id == P_MUTE) {
      draw_tile(track);
    }
  } else if (page == PG_SOUND || page == PG_GLOBAL) {
    if (id != P_LEVEL && id != P_SEND && id != P_DRIVE) {
      draw_body();
    }
  }
  if (page == PG_SONG && id >= P_PART && id <= P_END) {
    draw_song();
    draw_transport();
  }
  if (id == P_STEP || (id >= P_PART && id <= P_END) || id == P_MACHINE || id == P_VOICE || id == P_KIT || id == P_DRUM || is_step_voice(id)) { /* the other knobs show this step, this machine */
    draw_knobs();
  } else {
    for (int k = 0; k < 4; k++) {
      if (knobs[k] == id) {
        draw_knob(k);
      }
    }
  }
}

/* detents turned this pass -> steps: a slow turn is 1 a detent, a fast spin up to 4 */
static int accel(int e, int32_t detents) {
  static uint32_t last[ENC_COUNT];
  uint32_t now = millis(), dt = now - last[e];
  if (!detents) {
    return 0;
  }
  last[e] = now;
  return detents * (dt < 25 ? 4 : dt < 60 ? 2
                                          : 1);
}

static void pick_kit(int d);
static void turn(int id, int e) {
  int d = encoder(e);
  if (!d || id == P_NONE) {
    return;
  }
  if (id == P_KIT) { /* as < > */
    pick_kit(d > 0 ? 1 : -1);
    return;
  }
  int lo = plo(id), hi = phi(id), v = pget(id);
  if (id == P_VOICE || id == P_DRUM || is_step_voice(id)) { /* one voice a detent, past the ones this machine has none of */
    int m = machine_of(track), n = v > hi ? hi + 1 : v;
    lo = is_step_voice(id) ? -1 : 0;
    if (v < 0 && d > 0) { /* from a rest: the track's voice, or the nearest one this machine has */
      n = nearest_voice(m, song.track[track].voice);
    } else {
      do {
        n += d > 0 ? 1 : -1;
      } while (n >= 0 && n <= hi && !machine_has(m, n));
    }
    if (n >= lo && n <= hi && n != v) {
      pset(id, n);
      changed(id);
      if (n >= 0) {
        live_on(track, n, 100);
      }
    }
    return;
  }
  d = hi - lo > 20 ? accel(e, d) : d;
  int n = v + d < lo ? lo : v + d > hi ? hi
                                       : v + d;
  if (id == P_LTUNE || id == P_LDECAY) { /* a lock: from none (--) to the track's own value, and back below 1 */
    n = v + d;
    n = v == NO_LOCK ? (d > 0 ? pget(id == P_LTUNE ? P_TUNE : P_DECAY) : NO_LOCK) : n < 1 ? NO_LOCK : n > 127 ? 127 : n;
    n = n == NO_LOCK || n >= 1 ? n : 1;
  }
  if (id == P_MACHINE) { /* past the pack's empty kit slots */
    while (machine_empty(n) && n > lo && n < hi) {
      n += d > 0 ? 1 : -1;
    }
    n = machine_empty(n) ? v : n;
  }
  if (n != v) {
    pset(id, n);
    changed(id);
    if (id == P_MACHINE && kit_tab()) { /* heard at once, as a DRUM is */
      live_on(track, song.track[track].voice, 100);
    }
  }
}

/* ---- the keys: on PATTERN and MIX, white keys are steps / mutes and black keys tracks; else they play */

static void put_hit(pattern_t *p, int t, int s, int v, int vel, int add) { /* a hit on a step; add: beside what it has */
  if (!(p->flag[t][s] & STEP_ON) || !add) {
    int rolls = p->flag[t][s] & STEP_RAT;
    step_clear(p, t, s);
    p->val[t][s] = (uint8_t)v;
    p->flag[t][s] = (uint8_t)(STEP_ON | rolls);
  }
  if (p->val[t][s] == v) {
    step_set_vel(p, t, s, vel);
  } else {
    step_set_two(p, t, s, v, vel);
  }
}

/* with REC: into the step nearest (a little early is the next one's, which then isn't struck twice), or (stopped) into
 * the cursor's, which then moves on. Two different sounds on a step both stay, a third takes the second's place */
static void record(int t, int v, int vel) {
  static uint32_t struck_at;
  static int8_t struck_t = -1, struck_s;
  int s = cursor, early = 0, add = playing;
  pattern_t *p = pat();
  if (!rec) {
    return;
  }
  if (playing) {
    s = step_nearest(&early);
    if (early) {
      step_played(t, s, v); /* (first: the step may come any moment) */
      p = s ? p : &song.pat[next_pattern()];
    }
  } else if (struck_t >= 0 && millis() - struck_at < 40) { /* struck together with the one before: its step */
    s = struck_s;
    add = struck_t == t;
  }
  put_hit(p, t, s, v, vel, add);
  if (!playing && s == cursor) {
    struck_t = (int8_t)t;
    struck_s = (int8_t)s;
    struck_at = millis();
    cursor = (cursor + 1) % song.length;
    draw_knobs();
  }
  if (page == PG_PATTERN) {
    draw_row(t);
  }
  dirty = 1;
}

/* what a roll played, with REC: each hit on its step, and a 1/32's second one makes the step a ratchet of two */
static void record_rolls(void) {
  rolled_t r;
  while (roll_next(&r)) {
    if (!rec) {
      continue;
    }
    pattern_t *p = &song.pat[r.pattern];
    uint8_t *f = &p->flag[r.t][r.step];
    if (r.half) {
      if ((*f & STEP_ON) && !(*f & STEP_RAT)) {
        *f |= 1 << RAT_SHIFT;
      }
    } else {
      put_hit(p, r.t, r.step, r.v, r.vel, 1);
    }
    if (page == PG_PATTERN && p == pat()) {
      draw_cell(r.t, r.step);
    }
    dirty = 1;
  }
}

/* a drum voice, now; it is also what new steps get */
static void play(int t, int v, int vel) {
  live_on(t, v, vel);
  if (song.track[t].voice != v) {
    song.track[t].voice = (uint8_t)v;
    if (t == track) {
      draw_track_chip();
    }
  }
  record(t, v, vel);
}

/* the drum keys: up the white keys the usual kit, the black keys the rest; a kit of samples: one a key */
static int key_voice(int t, int k) {
  static const int8_t ON_WHITE[16] = {0, 2, 9, 10, 5, 4, 6, 7, 8, 11, 12, 13, 15, 20, 21, 19};
  static const int8_t ON_BLACK[11] = {1, 3, 14, 16, 17, 18, -1, -1, -1, -1, -1};
  int m = machine_of(t), v;
  if (!machine_kit(m)) {
    return k < machine_voices(m) ? k : -1;
  }
  v = white_of[k] >= 0 ? ON_WHITE[white_of[k]] : ON_BLACK[black_of[k]];
  return v >= 0 && machine_has(m, v) ? v : -1;
}

/* the keys edit steps on PATTERN (until REC: then they play, as everywhere) and mutes on MIX */
static int keys_edit(void) { return page == PG_MIX || (page == PG_PATTERN && !rec); }

static void step_toggle(int w) { /* step w of the track: a rest, or the track's voice */
  pattern_t *p = pat();
  if (p->flag[track][w] & STEP_ON) {
    step_clear(p, track, w);
  } else {
    step_clear(p, track, w);
    p->val[track][w] = song.track[track].voice;
    p->flag[track][w] = STEP_ON;
  }
  int old = cursor;
  cursor = w;
  draw_cell(track, old);
  draw_cell(track, w);
  draw_knobs();
  dirty = 1;
}

static void keys_pattern(void) {
  for (int k = 0; k < KEY_COUNT; k++) {
    if (!key_pressed(k)) {
      continue;
    }
    int w = white_of[k], b = black_of[k];
    if (b >= 0 && b < TRACKS) {
      set_track(b);
      live_on(b, song.track[b].voice, 100);
    } else if (w >= 0 && w < song.length) {
      step_toggle(w);
    }
  }
}

static void keys_mix(void) {
  for (int k = 0; k < KEY_COUNT; k++) {
    if (!key_pressed(k)) {
      continue;
    }
    int w = white_of[k], b = black_of[k];
    if (b >= 0 && b < TRACKS) {
      set_track(b);
    } else if (w >= 0 && w < TRACKS) {
      song.mute ^= (uint16_t)(1u << w);
      dirty = 1;
      draw_strip(w);
      for (int i = 0; i < 4; i++) {
        if (knobs[i] == P_MUTE) {
          draw_knob(i);
        }
      }
    }
  }
}

/* a key or a pad held on a track: the last one down is what its roll plays (PITCH, bend_in) */
static uint8_t holder[TRACKS]; /* 1 + the key, or 1 + KEY_COUNT + the pad */
static void hold(int who, int t, int v, int vel) {
  holder[t] = (uint8_t)who;
  roll_hold(t, v, vel);
}
static void let_go(int who) {
  for (int t = 0; t < TRACKS; t++) {
    if (holder[t] == who) {
      holder[t] = 0;
      roll_let(t);
    }
  }
}

static void keys_play(void) {
  for (int k = 0; k < KEY_COUNT; k++) {
    if (key_pressed(k) && key_voice(track, k) >= 0) {
      play(track, key_voice(track, k), key_velocity(k));
      hold(1 + k, track, key_voice(track, k), key_velocity(k));
    }
  }
}

/* ---- the SMK-37's pads (16: 0..7 the top row, 8..15 the bottom one). On PATTERN (not recording) they are the 16
 * steps of the track chosen, as the white keys are; elsewhere (and recording) the bottom row plays tracks 1..8 with
 * the pad's velocity, and the top row picks the track. With a kit of one sample a key (a break's slices) on the track
 * chosen all 16 play it, 1..8 the top row, 9..16 the bottom one, until another track is chosen (SELECT) */
static int pads_slices(void) { return !kit_tab() && !machine_kit(machine_of(track)); }

/* ---- the song, by hand */
static uint32_t ask_until;  /* a question is up (clear the pattern?) until then: OCT+ yes, OCT- no */
static int ask_what; /* a question's: ASK_* */
enum { ASK_CLEAR, ASK_CLEAR_SONG, ASK_TAKE };
static void song_show(void) { /* (after its parts changed) */
  dirty = 1;
  if (page == PG_SONG) {
    draw_song();
    draw_knobs();
    draw_transport();
  }
}
static int part_add(int at, int pat, int times) { /* a part before part at. 0: there is no room */
  int n = song_parts();
  if (n >= PARTS) {
    toast("SONG IS FULL");
    return 0;
  }
  for (int i = n; i > at; i--) {
    song.part[i] = song.part[i - 1];
  }
  song.part[at] = (part_t){(uint8_t)(pat + 1), (uint8_t)times};
  if (song_part >= at) { /* (what plays stays what plays) */
    song_part++;
  }
  return 1;
}
static void part_remove(int at) {
  int n = song_parts();
  if (at >= n) {
    return;
  }
  if (playing && song_on && !song_away && song_part == at) { /* the one playing: it goes on, then the one after it */
    song_away = (uint8_t)(cur_pattern + 1);
  }
  if (song_part >= at) {
    song_part--;
  }
  for (int i = at; i < n - 1; i++) {
    song.part[i] = song.part[i + 1];
  }
  song.part[n - 1] = (part_t){0, 0};
  row_to(at < n - 1 ? at : n > 1 ? n - 2 : 0);
}

/* a pattern is playing round, started elsewhere: from here the song's pads and pedal lead it, the part chosen next */
static void song_join(void) {
  if (playing && !song_on) {
    song_part = (int8_t)(row - 1);
    song_away = (uint8_t)(cur_pattern + 1);
    song_time = 1;
    song_want = 0;
    song_on = 1;
  }
}
static void song_ask(int what) { /* what plays after this pattern: 1 + a pattern, or SONG_NEXT */
  char s[16] = "NEXT PART";
  song_join();
  song_want = (uint8_t)what;
  if (what != SONG_NEXT) {
    pat_name(s + 5, what - 1);
  }
  toast(s);
  draw_transport();
}
static void song_pad(int p) { /* playing: that pattern next. Stopped: it is added, or, tapped again, once more */
  if (playing) {
    song_ask(p + 1);
    return;
  }
  part_t *q = &song.part[row];
  if (q->pat == p + 1 && q->times) {
    q->times = (uint8_t)(q->times < TIMES ? q->times + 1 : TIMES);
    row_to(row);
  } else if (part_add(song_parts() ? row + 1 : 0, p, 1)) {
    row_to(song_parts() > 1 ? row + 1 : 0);
  }
  song_show();
}

static void set_playing(int on);
static void song_go(void) { /* the pedal, or a black key: the next part, or, stopped, the song from the part chosen */
  if (playing) {
    song_ask(SONG_NEXT);
  } else {
    set_playing(1);
  }
}
static void keys_song(void) { /* the white keys are the 16 patterns, as the pads are */
  for (int k = 0; k < KEY_COUNT; k++) {
    if (key_pressed(k) && white_of[k] >= 0) {
      song_pad(white_of[k]);
    } else if (key_pressed(k)) {
      song_go();
    }
  }
}

/* REC on SONG: each pattern as it goes by, and how often. When it stops they are the song (the one before is kept
 * until the question is answered) */
static part_t take[PARTS], before[PARTS];
static int taking, take_n;
static void parts_copy(part_t *to, const part_t *from) {
  for (int i = 0; i < PARTS; i++) {
    to[i] = from[i];
  }
}
static void take_end(void) {
  taking = song_rec = song_free = 0;
  if (take_n) {
    parts_copy(before, song.part);
    for (int i = take_n; i < PARTS; i++) {
      take[i] = (part_t){0, 0};
    }
    parts_copy(song.part, take);
    row = 0;
    if (playing) { /* (REC off on the way: it is in its last part) */
      song_away = 0;
      song_part = (int8_t)(take_n - 1);
      song_time = take[take_n - 1].times;
    } else {
      row_to(0);
    }
    ask_what = ASK_TAKE;
    ask_until = millis() + 8000;
    toast("KEEP? OCT-=NO");
    toast_until = ask_until;
  }
  song_show();
}
static uint8_t cue; /* the part the song was started from */
static void song_watch(void) {
  static uint32_t seen;
  static uint8_t was;
  uint32_t bars;
  int p, live = playing && song_on;
  do { /* (audio() may start a pattern meanwhile) */
    bars = song_bars;
    p = cur_pattern;
  } while (bars != song_bars);
  song_arm = page == PG_SONG;
  if (song_over) {
    clock_stop();
  }
  if (!live) {
    if (was) { /* back to where it was started */
      row = cue < song_parts() ? cue : 0;
    }
    song_cue = cue = (uint8_t)row;
  } else {
    song.pattern = (uint8_t)p;
  }
  was = (uint8_t)live;
  song_free = (uint8_t)song_rec;
  if (live && song_rec) {
    if (!taking) {
      taking = 1;
      take_n = 0;
      seen = play_step >= 0 && bars ? bars - 1 : bars;
    }
    for (; seen != bars; seen++) {
      if (take_n && take[take_n - 1].pat == p + 1 && take[take_n - 1].times < TIMES) {
        take[take_n - 1].times++;
      } else if (take_n < PARTS) {
        take[take_n++] = (part_t){(uint8_t)(p + 1), 1};
      }
    }
  } else if (taking) {
    take_end();
  }
  if (live && !song_away && song_part >= 0 && millis() - row_at > 3000) {
    row = song_part;
  }
  /* the page, when something on it changed */
  static uint32_t drawn;
  uint32_t now = (uint32_t)(live | song_rec << 1 | song_away << 2 | song_want << 8 | song_time << 16) ^ (uint32_t)(song_part * 64 + row) << 20;
  if (now != drawn) {
    drawn = now;
    if (page == PG_SONG) {
      draw_song();
      draw_knobs();
    }
    draw_transport();
  }
}

static void lane(int who, int t, int vel) { /* KIT: a track's drum, played and chosen */
  set_track(t);
  play(t, song.track[t].voice, vel);
  hold(who, t, song.track[t].voice, vel);
}
static void keys_kit(void) { /* the first eight white keys are the tracks */
  for (int k = 0; k < KEY_COUNT; k++) {
    if (key_pressed(k) && white_of[k] >= 0 && white_of[k] < TRACKS) {
      lane(1 + k, white_of[k], key_velocity(k));
    }
  }
}

static void pads(void) {
  for (int p = 0; p < PAD_COUNT; p++) {
    if (!pad_pressed(p)) {
      continue;
    }
    if (page == PG_SONG) {
      song_pad(p);
    } else if (page == PG_PATTERN && !rec) {
      if (p < song.length) {
        step_toggle(p);
      }
    } else if (pads_slices()) {
      if (machine_has(machine_of(track), p)) {
        play(track, p, pad_velocity(p));
        hold(1 + KEY_COUNT + p, track, p, pad_velocity(p));
      }
    } else if (kit_tab() && p >= 8) {
      lane(1 + KEY_COUNT + p, p - 8, pad_velocity(p));
    } else if (p >= 8) {
      play(p - 8, song.track[p - 8].voice, pad_velocity(p));
      hold(1 + KEY_COUNT + p, p - 8, song.track[p - 8].voice, pad_velocity(p));
    } else {
      set_track(p);
    }
  }
}

/* ---- MIDI controllers: channels 1..8 set tracks 1..8, channel 10 the track chosen, channel 16 the song.
 * A CC's 0..127 covers the parameter's whole range. With CC OUT on, a change made here is sent back, so a
 * controller's lights follow (not what came in: no echo) */
static const uint8_t TRACK_CC[][2] = {
    {7, P_LEVEL}, {9, P_MUTE}, {14, P_MACHINE}, {15, P_VOICE}, {94, P_SEND}, {91, P_RSEND}, {93, P_CSEND}, {89, P_DUCK}, {28, P_TUNE}, {29, P_DECAY}, {30, P_TONE}, {31, P_EXTRA}};
enum { X_PLAY = PARAMS,
       X_PATTERN,
       X_TRACK };
static const uint8_t SONG_CC[][2] = {
    {20, P_BPM}, {21, P_SWING}, {22, P_LENGTH}, {23, P_THEME}, {24, P_DTIME}, {25, P_DFDBK}, {26, P_RSIZE}, {27, P_RDAMP}, {28, P_CRATE}, {29, P_CDEPTH}, {30, P_PUMP}, {31, P_FILTER}, {85, P_RESO}, {86, P_DRIVE}, {87, P_DTYPE}, {88, P_CLOCK}, {102, X_PLAY}, {103, X_PATTERN}, {104, X_TRACK}};
#define N_TRACK_CC (int)(sizeof TRACK_CC / sizeof TRACK_CC[0])
#define N_SONG_CC (int)(sizeof SONG_CC / sizeof SONG_CC[0])
static int from_midi; /* the change came in as a CC: don't send it back */

static void set_playing(int on) { /* the engine starts and stops with the clock (soon: the next block) */
  if (on != playing) {
    on ? clock_start() : clock_stop();
  }
}

static void set_pattern(int pt) {
  picking = -1;
  if (playing && song_on) { /* the song leads: as a pad on SONG */
    song_ask(pt + 1);
    return;
  }
  if (pt != song.pattern && pt >= 0 && pt < PATTERNS) {
    song.pattern = (uint8_t)pt;
    dirty = 1;
    if (!playing) { /* (playing, the screen changes with the sound, at the end of the pattern) */
      if (page == PG_PATTERN) {
        draw_body();
      }
      draw_knobs();
    }
  }
  draw_transport();
}

/* PRESETS: turning picks the next pattern. Stopped, it changes now; playing, it is chosen once the knob rests
 * (passing a pattern on the way doesn't queue it), and plays when the one playing ends */
#define PICK_MS 400
static void pick_pattern(int d) {
  int pt = (picking >= 0 ? picking : song.pattern) + d;
  if (!d || pt < 0 || pt >= PATTERNS) {
    return;
  }
  char s[20] = "PATTERN ", n[12];
  format_int(n, pt + 1);
  if (playing) {
    picking = pt;
    picked_at = millis();
    s[0] = 'N', s[1] = 'E', s[2] = 'X', s[3] = 'T', s[4] = ' ', s[5] = 0;
    draw_transport();
  } else {
    set_pattern(pt);
  }
  int i = 0;
  while (s[i]) {
    i++;
  }
  for (int k = 0; n[k]; k++) {
    s[i++] = n[k];
  }
  s[i] = 0;
  toast(s);
}

static int has_param(int id) { (void)id; return 1; } /* (every drum machine has every value) */

static int cc_of(int v, int lo, int hi) { return hi > lo ? ((v - lo) * 127 + (hi - lo) / 2) / (hi - lo) : 0; }

static void cc_send(int id) { /* the selected track's parameter (on its channel and 10), or the song's (16) */
  if (!song.ccout || from_midi) {
    return;
  }
  for (int i = 0; i < N_TRACK_CC; i++) {
    if (TRACK_CC[i][1] == id && has_param(id)) {
      int v = cc_of(pget(id), plo(id), phi(id));
      midi_out(0xB0 | track, TRACK_CC[i][0], v);
      midi_out(0xB9, TRACK_CC[i][0], v);
      return;
    }
  }
  for (int i = 0; i < N_SONG_CC; i++) {
    if (SONG_CC[i][1] == id) {
      midi_out(0xBF, SONG_CC[i][0], cc_of(pget(id), plo(id), phi(id)));
      return;
    }
  }
}

static void cc_dump(void) { /* all of the selected track's, on channel 10 */
  if (!song.ccout) {
    return;
  }
  for (int i = 0; i < N_TRACK_CC; i++) {
    int id = TRACK_CC[i][1];
    if (!has_param(id)) {
      continue;
    }
    midi_out(0xB9, TRACK_CC[i][0], cc_of(pget(id), plo(id), phi(id)));
  }
}

static void cc_in(int ch, int t, int cc, int val) { /* t: the track it is for, or -1 */
  int id = -1;
  for (int i = 0; t >= 0 && i < N_TRACK_CC; i++) {
    id = TRACK_CC[i][0] == cc ? TRACK_CC[i][1] : id;
  }
  for (int i = 0; ch == 15 && t < 0 && i < N_SONG_CC; i++) { /* channel 16: the song's */
    id = SONG_CC[i][0] == cc ? SONG_CC[i][1] : id;
  }
  if (id < 0) {
    return;
  }
  if (id == X_PLAY) {
    set_playing(val >= 64);
    return;
  }
  if (id == X_PATTERN) {
    set_pattern(val * PATTERNS / 128);
    return;
  }
  if (id == X_TRACK) {
    set_track(val * TRACKS / 128);
    return;
  }
  int was = track;
  track = t >= 0 ? t : track;
  if (!has_param(id)) {
    track = was;
    return;
  }
  int lo = plo(id), hi = phi(id), v = lo + (val * (hi - lo) + 63) / 127;
  if (id == P_VOICE) {
    v = nearest_voice(machine_of(track), v);
  }
  char s[24];
  if (v != pget(id)) {
    pset(id, v);
    from_midi = 1;
    if (track == was) {
      changed(id);
    } else { /* another track: what changed() does for it, then it is shown where it shows */
      dirty = 1;
      int other = track;
      track = was;
      if (page == PG_PATTERN) {
        draw_row(other);
      } else if (page == PG_MIX) {
        draw_strip(other);
      } else if (kit_tab()) {
        draw_tile(other);
      } else if (page == PG_FX && !sub) {
        draw_fx();
      }
      track = other;
    }
    from_midi = 0;
  }
  /* what it was, as it is now: "3 CUTOFF 64" */
  int n = 0;
  if (t >= 0) {
    s[n++] = (char)('1' + track), s[n++] = ' ';
  }
  for (const char *p = pname(id); *p && n < 12; p++) {
    s[n++] = *p;
  }
  s[n++] = ' ';
  char val_s[24];
  pformat(id, pget(id), val_s);
  for (int i = 0; val_s[i] && n < 23; i++) {
    s[n++] = val_s[i];
  }
  s[n] = 0;
  track = was;
  toast(s);
}

/* MIDI in: each track hears its channel (TRK CH, 1..8 at first), and SEL CH (10) plays the track chosen; a drum
 * machine takes General MIDI drum keys (a kit of samples: one a key from C2). Channel 16's CCs are the song's */
static void midi_note(int t, int on, int off, int d1, int d2) {
  static const int8_t GM[47] = {1, 0, 4, 2, 5, 3, 6, 9, 6, 9, 7, 10, 7, 8, 11, 8, 12, 11, 12, 15, 11, 13, 11, -1, 12,
                                18, 17, 18, 18, 16, 19, 19, 13, 14, 20, 20, -1, -1, -1, -1, 21, 21, 21, -1, -1, -1, -1};
  (void)off;
  if (on) {
    int v = d1 >= 35 && d1 <= 81 ? GM[d1 - 35] : -1;
    if (!machine_kit(machine_of(t))) {
      v = d1 - 36; /* a kit of samples: one a key from C */
    }
    if (v >= 0 && machine_has(machine_of(t), v)) {
      play(t, v, d2);
    }
  }
}

/* ---- the SMK-37's wheel and pedal. PITCH sets how fast a held pad or key rolls: up a little 1/16, all the way 1/32,
 * down a little 1/8, all the way 1/4, let go none. A switch pedal is REC while it is down; an expression pedal closes
 * the master filter from the toe (open) to the heel. MOD makes every drum shorter */
static void bend_in(int v) { /* -8192 .. 8191 */
  static const uint8_t RATE[5] = {ROLL_4, ROLL_8, ROLL_OFF, ROLL_16, ROLL_32};
  static const char *const NAME[5] = {"ROLL 1/4", "ROLL 1/8", "", "ROLL 1/16", "ROLL 1/32"};
  static int zone;                         /* -2 .. 2 */
  int a = v < 0 ? -v : v, was = zone < 0 ? -zone : zone;
  int z = a > (was == 2 ? 5400 : 6000) ? 2 : a > (was ? 900 : 1300) ? 1 : 0; /* (a little apart, so no edge flutters) */
  if (z && (zone < 0) != (v < 0)) {
    was = 0;
  }
  zone = v < 0 ? -z : z;
  roll_rate = RATE[zone + 2];
  if (z > was) {
    toast(NAME[zone + 2]);
  }
}

static void rec_drums(int on) {
  if (rec != on) {
    rec = on;
    toast(rec ? "REC ON" : "REC OFF");
    draw_transport();
  }
}
static void set_rec(int on) {
  if (page == PG_SONG) { /* the song's own */
    if (song_rec != on) {
      song_rec = on;
      song_join();
      toast(on ? "SONG REC ON" : "SONG REC OFF");
      draw_transport();
    }
    return;
  }
  rec_drums(on);
}

static void tighten(int val) { /* the mod wheel: played, not saved with the song */
  char s[16];
  int n = 0;
  tight = (uint8_t)val;
  put(s, &n, "TIGHT ");
  if (val) {
    put_int(s, &n, val);
  } else {
    put(s, &n, "OFF");
  }
  s[n] = 0;
  toast(s);
}

static int pedals_in(int cc, int val) { /* 1: it was one's, or the mod wheel's */
  static int down;
  if (cc == 1) {
    tighten(val);
  } else if (cc == 11) {
    pedal_filter = (uint8_t)(val >= 126 ? 64 : 8 + val * 56 / 127);
  } else if (cc == 64) {
    if (down != (val >= 64)) {
      static int recs;
      down = val >= 64;
      if (down && ((playing && song_on) || page == PG_SONG)) { /* the song: on to the next part */
        song_go();
      } else if (down) {
        set_rec(recs = 1);
      } else if (recs) {
        rec_drums(recs = 0);
      }
    }
  }
  return cc == 1 || cc == 11 || cc == 64;
}

static void midi_in(void) {
  uint8_t st, d1, d2;
  while (midi_read(&st, &d1, &d2)) {
    mlog[mlog_n % MLOG][0] = st, mlog[mlog_n % MLOG][1] = d1, mlog[mlog_n % MLOG][2] = d2; /* for the MIDI IN page */
    mlog_n++;
    if ((st & 0xF0) == 0xE0) {
      bend_in((d1 | d2 << 7) - 8192);
      continue;
    }
    if ((st & 0xF0) == 0xB0 && pedals_in(d1, d2)) {
      continue;
    }
    int ch = st & 0x0F;
    int on = (st & 0xF0) == 0x90 && d2, off = (st & 0xF0) == 0x80 || ((st & 0xF0) == 0x90 && !d2);
    for (int t = 0; t < TRACKS; t++) {
      if (song.rxch[t] == ch + 1) {
        if ((st & 0xF0) == 0xB0) {
          cc_in(ch, t, d1, d2);
        } else {
          midi_note(t, on, off, d1, d2);
        }
      }
    }
    if (song.selch == ch + 1) {
      if ((st & 0xF0) == 0xB0) {
        cc_in(ch, track, d1, d2);
      } else {
        midi_note(track, on, off, d1, d2);
      }
    }
    if (ch == 15 && (st & 0xF0) == 0xB0) {
      cc_in(ch, -1, d1, d2);
    }
  }
}

/* ---- the song to start with: a kit on the 8 tracks, and six patterns to start from (THUMPKIN's presets table, in
 * place of a pattern generator): HOUSE, BOOM BAP, ROCK, BREAK, TRAP, BOSSA; the rest are empty */
/* a track's steps: "x" on, "X" accented, "2" "3" "4" a ratchet (accented), "?" a 50 % chance, "." a rest */
static void steps(pattern_t *p, int t, int v, const char *s) {
  for (int i = 0; i < STEPS && s[i]; i++) {
    char c = s[i];
    if (c == '.') {
      continue;
    }
    p->val[t][i] = (uint8_t)v;
    p->flag[t][i] = (uint8_t)(STEP_ON | (c == 'X' || (c >= '2' && c <= '4') ? STEP_ACC : 0) |
                              (c == '2' ? 1 << RAT_SHIFT : c == '3' ? 2 << RAT_SHIFT : c == '4' ? 3 << RAT_SHIFT : 0));
    p->prob[t][i] = (uint8_t)(c == '?' ? 4 : 0);
  }
}

static void midi_defaults(void) { /* channels 1..8: tracks 1..8; 10: the track chosen */
  song.sync = SYNC_AUTO;
  song.selch = 10;
  for (int t = 0; t < TRACKS; t++) {
    song.rxch[t] = (uint8_t)(t + 1);
  }
}

static void fx_defaults(void) {
  song.rsize = 80;
  song.rdamp = 50;
  song.crate = 20;
  song.cdepth = 60;
  song.pump = 40;
  song.filter = 64;
  song.reso = 20;
  song.dtype = D_SOFT;
  song.ccout = 0;
}

/* the kit: kick, snare, closed and open hat, clap, tom, rim, cymbal (a modeled machine where a kit isn't there) */
static const char *const KIT_MACHINE[TRACKS][2] = {{"909", "909"}, {"909", "909"}, {"808", "808"}, {"808", "808"},
                                                   {"909", "909"}, {"EFM", "909"}, {"EFM", "808"}, {"909", "909"}};
static const uint8_t KIT_VOICE[TRACKS] = {V_BD, V_SD, V_CH, V_OH, V_CP, V_LT, V_RS, V_CY};
static const char *const PRESET[6][TRACKS] = {
    /* HOUSE */ {"X...X...X...X...", "....x.......x...", "..x...x...x...x.", "..........?...x.", "....X.......X...", "................", "...x..x....x..?.", "X..............."},
    /* BOOM BAP */ {"X.....x...x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "...............x", "................", "..............?.", "........x.......", "................"},
    /* ROCK */ {"X.....X.x.......", "....X.......X...", "x.x.x.x.x.x.x.x.", "................", "................", ".............xxx", "................", "X..............."},
    /* BREAK */ {"X.x.......xx....", "....X..x.x..X..x", "x.x.x.x.x.x.x?x.", "..............x.", "................", "................", "...?....?.......", "................"},
    /* TRAP */ {"X......x..X.....", "........X.......", "x.x.3.x.x.x.2.4.", "..............x.", "........x.......", "...............x", "................", "X..............."},
    /* BOSSA */ {"X..x....X..x....", "................", "xxxxxxxxxxxxxxxx", "................", "................", "..........x...x.", "x..x..x...x..x..", "................"},
};
static const uint8_t PRESET_BPM = 120;

static void default_song(void) {
  for (uint32_t i = 0; i < sizeof song; i++) {
    ((uint8_t *)&song)[i] = 0;
  }
  song.version = SONG_VERSION;
  song.bpm = PRESET_BPM;
  song.swing = 0;
  song.length = 16;
  song.dtime = 3;
  song.dfdbk = 60;
  song.drive = 24;
  fx_defaults();
  midi_defaults();
  for (int t = 0; t < TRACKS; t++) {
    track_t *d = &song.track[t];
    d->machine = (uint8_t)machine_find(KIT_MACHINE[t][0], machine_find(KIT_MACHINE[t][1], 0));
    d->voice = (uint8_t)nearest_voice(d->machine, KIT_VOICE[t]);
    d->tune = d->decay = d->tone = d->extra = 64;
    d->level = 100;
    d->send = 0;
  }
  song.track[6].rsend = 30; /* (the rim and the cymbal a little reverb) */
  song.track[7].rsend = 40;
  for (int k = 0; k < 6; k++) {
    for (int t = 0; t < TRACKS; t++) {
      steps(&song.pat[k], t, song.track[t].voice, PRESET[k][t]);
    }
  }
  song.track[1].duck = 0;
}

/* < >: a whole kit on the eight tracks, the one before or after; between the last and the first, the mix of machines
 * there was. The steps stay: every drum kit has the same voices */
static uint8_t mixed[TRACKS], mixed_known;
static void set_kit(int k) { /* -1: the mix there was */
  if (whole_kit() < 0) { /* (kept, to come back to) */
    for (int t = 0; t < TRACKS; t++) {
      mixed[t] = (uint8_t)machine_of(t);
    }
    mixed_known = 1;
  }
  for (int t = 0; t < TRACKS; t++) {
    track_t *q = &song.track[t];
    int was = machine_kit(q->machine);
    q->machine = k >= 0 ? (uint8_t)k : mixed_known ? mixed[t] : (uint8_t)machine_find(KIT_MACHINE[t][0], 0);
    q->keyed = (uint8_t)!machine_kit(q->machine);
    q->voice = (uint8_t)nearest_voice(q->machine, was || q->keyed ? q->voice : KIT_VOICE[t]);
  }
}
static void pick_kit(int d) {
  int n = machine_count(), k = whole_kit();
  do {
    k += d;
    k = k < -1 ? n - 1 : k >= n ? -1 : k;
  } while (k >= 0 && (machine_empty(k) || !machine_kit(k)));
  set_kit(k);
  dirty = 1;
  cc_dump();
  char s[16];
  append(s, append(s, 0, "KIT "), k < 0 ? "MIXED" : machine_name(k));
  toast(s);
  draw_body();
  draw_knobs();
}

/* a pad held and < >: that track's kit alone, heard at once. -1: no pad is held that is a track's */
static int pad_track(void) {
  for (int p = 0; p < PAD_COUNT; p++) {
    if (pad_held(p) && page != PG_SONG && !(page == PG_PATTERN && !rec) && !pads_slices()) {
      return p & 7;
    }
  }
  return -1;
}
static void pick_one(int t, int d) {
  int n = machine_count(), k = song.track[t].machine;
  set_track(t);
  do {
    k += d;
    k = k < 0 ? n - 1 : k >= n ? 0 : k;
  } while (machine_empty(k) || !machine_kit(k));
  pset(P_MACHINE, k);
  changed(P_MACHINE);
  live_on(t, song.track[t].voice, 100);
  dirty = 1;
  char s[16];
  int i = append(s, 0, machine_name(k));
  i = append(s, i, " ");
  append(s, i, voice_name(k, song.track[t].voice));
  toast(s);
}

/* SEL (KNOB BANK) on SONG: the other song. Stopped, now; playing, when the pattern playing ends (again: not after all) */
static void ask_swap(void) {
  if (song_rec) { /* (the take is this song's) */
    toast("REC IS ON");
    return;
  }
  song_swap = !song_swap;
  if (playing) {
    draw_song();
  }
}
static void swap_watch(void) {
  static uint8_t in_use;
  if (song_swap && !playing) {
    song_swap = 0;
    songs_swap();
  }
  if (in_use == song_at()) {
    return;
  }
  in_use = (uint8_t)song_at();
  int d = dirty;
  dirty = other_dirty;
  other_dirty = d;
  row = cue = 0;
  picking = -1;
  mixed_known = 0;
  if (ask_until) { /* (it was about the song before) */
    ask_until = toast_until = 0;
  }
  clock_setup();
  engine_tempo();
  cc_dump();
  draw_all();
  toast(in_use ? "SONG 2" : "SONG 1");
}

static void sanitize(void) {
  for (int t = 0; t < TRACKS; t++) { /* a track on a kit that isn't there now keeps its slot, for when it is again */
    track_t *d = &song.track[t];
    if (d->machine >= machine_slots()) {
      d->machine = (uint8_t)machine_find("909", 0);
    }
    if (machine_empty(d->machine)) {
      machine_missing(d->machine, d->keyed);
    } else {
      d->keyed = (uint8_t)!machine_kit(d->machine);
    }
  }
  for (int id = 0; id < PARAMS; id++) { /* each saved value back into its range */
    for (int t = 0; t < TRACKS; t++) {
      int was = track;
      track = t;
      uint8_t *b = pbyte(id);
      if (b && id != P_MACHINE) {
        *b = (uint8_t)(*b < PARAM[id].lo ? PARAM[id].lo : *b > phi(id) ? phi(id)
                                                                       : *b);
      }
      track = was;
    }
  }
  song.pattern = song.pattern < PATTERNS ? song.pattern : 0;
  for (int i = 0, end = 0; i < PARTS; i++) {
    end |= !song.part[i].pat || song.part[i].pat > PATTERNS;
    song.part[i] = end ? (part_t){0, 0} : (part_t){song.part[i].pat, song.part[i].times > TIMES ? TIMES : song.part[i].times};
  }
  for (int t = 0; t < TRACKS; t++) {
    song.track[t].voice = (uint8_t)nearest_voice(machine_of(t), song.track[t].voice);
  }
  for (int p = 0; p < PATTERNS; p++) {
    for (int t = 0; t < TRACKS; t++) {
      for (int s = 0; s < STEPS; s++) {
        pattern_t *q = &song.pat[p];
        q->prob[t][s] = q->prob[t][s] < PROBS ? q->prob[t][s] : 0;
        q->ltune[t][s] &= 127;
        q->ldecay[t][s] &= 127;
        if (step_two(p, t, s) >= USER_MAX) {
          step_set_two(q, t, s, -1, 0);
        }
        if (q->val[t][s] >= USER_MAX) { /* (a pack's kit's steps stay while it's away: one a key, up to 27) */
          step_clear(q, t, s);
        }
      }
    }
  }
}

static int song_load(int slot) { /* into the song in use. 0: there was none (it is a new one) */
  int loaded = !settings_load(slot, &song, sizeof song);
  if (loaded && song.version == 1) { /* before MI was taken out: its tracks to the 909, EFM and the kits one down */
    for (int t = 0; t < TRACKS; t++) {
      uint8_t *m = &song.track[t].machine;
      *m = *m == M_MODELLED ? (uint8_t)machine_find("909", 0) : *m > M_MODELLED ? (uint8_t)(*m - 1) : *m;
    }
    song.version = SONG_VERSION;
  }
  loaded = loaded && song.version == SONG_VERSION;
  if (!loaded) {
    default_song();
  }
  sanitize();
  return loaded;
}

void setup(void) {
  for (int k = 0, w = 0, b = 0; k < KEY_COUNT; k++) {
    static const uint8_t IS_BLACK[12] = {0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0}; /* from F */
    white_of[k] = IS_BLACK[k % 12] ? -1 : (int8_t)w++;
    black_of[k] = IS_BLACK[k % 12] ? (int8_t)b++ : -1;
  }
  drums_store(); /* (before the song: its kits' steps) */
  int have[SONGS];
  for (int k = 0; k < SONGS; k++) {
    song_now = &songs[k];
    have[k] = song_load(k);
  }
  song_now = &songs[have[1] && (!have[0] || (int8_t)(songs[1].order - songs[0].order) > 0)]; /* the one saved last */
  clock_setup();
  engine_tempo();
  draw_all();
}

/* ---- the SMK-37's faders: the four on-screen controls, like KNOB1-4 (K5-K8), but each sets its whole range. FADER
 * BANK turns them into a mixer instead: the levels of tracks 1-4 or 5-8, then into the effects (the master FILTER and
 * DRIVE, the track's REVERB and DELAY), then back. A fader takes over only once
 * it moves (also after what it controls changes: page, track, bank), so nothing jumps. (The FM-1 has none) */
#define FB_FX (1 + (TRACKS + FADER_COUNT - 1) / FADER_COUNT) /* 0: the screen; 1..: the mixer; then the effects */
#define FBANKS (FB_FX + 1)
static int fbank;
static void fader_set(int id, int val) { /* a fader's 0..127 over the parameter's range, as a CC (cc_in) */
  int lo = plo(id), hi = phi(id), v = lo + (val * (hi - lo) + 63) / 127;
  if (id == P_VOICE || id == P_DRUM || is_step_voice(id)) {
    v = is_step_voice(id) && val < 4 ? -1 : nearest_voice(machine_of(track), v < 0 ? 0 : v); /* (the bottom: a rest) */
  }
  if (v != pget(id)) {
    pset(id, v);
    changed(id);
  }
}
static void faders(void) {
  static int last[FADER_COUNT] = {-1, -1, -1, -1}, what[FADER_COUNT];
  for (int i = 0; i < FADER_COUNT; i++) {
    int v = fader(i), t = (fbank - 1) * FADER_COUNT + i;
    static const uint8_t FXS[FADER_COUNT] = {P_FILTER, P_DRIVE, P_RSEND, P_SEND};
    int w = fbank == FB_FX ? 2000 + i + (i >= 2 ? track * 8 : 0) : fbank ? 1000 + t : knobs[i] << 8 | track; /* what it controls now */
    if (w != what[i]) {
      what[i] = w;
      last[i] = -1;
    }
    if (v < 0 || v == last[i]) {
      continue;
    }
    int moved = last[i] >= 0;
    last[i] = v;
    if (!moved) {
      continue;
    }
    if (fbank == FB_FX) {
      fader_set(FXS[i], v);
    } else if (fbank && t < TRACKS) {
      cc_in(0, t, 7, v); /* as CC 7 does: the track's LEVEL, shown where it shows */
    } else if (!fbank && knobs[i] != P_NONE && has_param(knobs[i])) {
      fader_set(knobs[i], v);
    }
  }
}

/* ---- the LEDs: the FM-1's keys (on PATTERN its steps, on MIX its mutes) and buttons; the SMK-37's pads, in the
 * screen's own colors, the theme's:
 *   steps     (PATTERN) each as its cell: its sound's color, dimmer the softer, the playhead bright; the beats faint
 *   drums     the bottom row plays the tracks, each its label's color, bright for a moment when it sounds; the top row
 *             picks one, the one chosen bright. A muted track is nearly dark
 *   slices    a break's, the colors their steps have in the grid; the last one played brighter
 * A host without colors (before HB_PAD_RGB) has dark, amber and teal only: a step teal, the playhead amber; the low
 * drums (kicks, toms, congas) amber, the rest teal, each dark for a moment when it plays; the track or slice chosen amber */
static uint32_t pad_flash[TRACKS];
static int low_drum(int v) { return v == V_BD || v == V_BD2 || v == V_LT || v == V_MT || v == V_HT || v == V_LC || v == V_MC || v == V_HC; }
/* a screen color for a pad, its brightest part at peak (0..255). The LEDs are linear, the screen isn't: squared, a color
 * looks the same on both */
static uint32_t pad_rgb(uint16_t c, int peak) {
  for (int i = 0; i < 9 && !song.theme; i++) { /* THUMPKIN's shades would be pale there */
    if (c == th->track[i]) {
      c = BRIGHT[i];
      break;
    }
  }
  uint32_t r = (c >> 11) * 255u / 31u, g = (c >> 5 & 63) * 255u / 63u, b = (c & 31) * 255u / 31u;
  r *= r, g *= g, b *= b;
  uint32_t top = r > g ? (r > b ? r : b) : (g > b ? g : b);
  if (!top) {
    return 0;
  }
  return r * (uint32_t)peak / top << 16 | g * (uint32_t)peak / top << 8 | b * (uint32_t)peak / top;
}
enum { PAD_FAINT = 10, PAD_IDLE = 44, PAD_CHOSEN = 130, PAD_HIT = 255 }; /* how bright */

static void leds(void) {
  pattern_t *p = pat();
  uint16_t steps = 0;
  uint32_t now = millis();
  for (int s = 0; s < STEPS; s++) {
    steps |= (uint16_t)((p->flag[track][s] & STEP_ON) << s);
  }
  uint32_t held = keys();
  for (int k = 0; k < KEY_COUNT; k++) {
    int w = white_of[k], b = black_of[k], on;
    if (page == PG_SONG) { /* in the song or with steps lit, the one playing or asked for blinking */
      int live = playing && song_on, want = live ? song_want : 0;
      on = w < 0 ? want == SONG_NEXT && (now >> 7 & 1)
           : (playing && w == shown()) ? (int)(now >> 8 & 1)
           : want == w + 1 ? (int)(now >> 6 & 1)
                           : pattern_used(w);
    } else if (keys_edit()) {
      on = b >= 0           ? b == track
           : page == PG_MIX ? (w < TRACKS && !(song.mute >> w & 1))
                            : w < song.length && ((steps >> w & 1) ^ (w == play_step));
    } else if (kit_tab()) { /* the tracks', the one chosen and any sounding blinking off */
      on = w >= 0 && w < TRACKS && now - pad_flash[w] >= 70 && !(w == track && (now >> 8 & 1));
    } else {
      on = held >> k & 1;
    }
    led_key(k, on);
  }
  for (int i = 0; i < PAD_COUNT; i++) {
    int lvl;
    uint32_t rgb = 0;
    if (page == PG_SONG) { /* a pattern each: playing, asked for (it blinks), in the song, with steps, empty */
      int live = playing && song_on, now_on = live ? i == cur_pattern : playing ? i == shown() : song.part[row].pat == i + 1;
      int asked = live && song_want == i + 1 && (now >> 7 & 1), in = 0;
      for (int k = 0; k < PARTS && song.part[k].pat; k++) {
        in |= song.part[k].pat == i + 1;
      }
      int used = in || pattern_used(i);
      lvl = now_on || asked ? 1 : used ? 2 : 0;
      rgb = pad_rgb(PAT_COLOR[i], now_on || asked ? PAD_HIT : in ? 90 : used ? 24 : 0);
    } else if (page == PG_PATTERN && !rec) {
      lvl = i >= song.length ? 0 : i == play_step ? 1 : (steps >> i & 1) ? 2 : 0;
      if (i >= song.length) {
        rgb = 0;
      } else if (steps >> i & 1) {
        rgb = pad_rgb(voice_color(track, p->val[track][i]), i == play_step ? PAD_HIT : 24 + step_vel(shown(), track, i) * 5 / 6);
      } else {
        rgb = i == play_step ? pad_rgb(th->accent, PAD_IDLE) : (i & 3) ? 0 : pad_rgb(th->dim, PAD_FAINT);
      }
    } else if (pads_slices()) {
      lvl = !machine_has(machine_of(track), i) || (i == song.track[track].voice && now - pad_flash[track] < 70) ? 0
            : i == song.track[track].voice                                                                      ? 1
                                                                                                                : 2;
      if (machine_has(machine_of(track), i)) {
        int last = i == song.track[track].voice;
        rgb = pad_rgb(voice_color(track, i), last && now - pad_flash[track] < 70 ? PAD_HIT : last ? PAD_CHOSEN : PAD_IDLE);
      }
    } else if (i < 8) {
      lvl = i == track ? 1 : 0;
      rgb = pad_rgb(tcolor(i), i == track ? PAD_CHOSEN : PAD_FAINT);
    } else {
      int t = i - 8;
      int v = song.track[t].voice;
      lvl = (song.mute >> t & 1) || (int32_t)(now - pad_flash[t]) < 70 ? 0 : machine_kit(machine_of(t)) && low_drum(v) ? 1 : 2;
      rgb = pad_rgb(tcolor(t), song.mute >> t & 1 ? PAD_FAINT : now - pad_flash[t] < 70 ? PAD_HIT : PAD_IDLE);
    }
    pad_light(i, lvl, rgb);
  }
  for (int i = 0; i < PAGES; i++) {
    led_button(page_btn(i), page_btn(i) == page_btn(page));
  }
  led_button(BTN_ENV, ask_until != 0);
  led_button(BTN_ARP, 0);
  led_button(BTN_LFO, board_smk && page == PG_PATTERN && (pat()->flag[track][cursor] & (STEP_ON | STEP_RAT)) > STEP_ON);
  led_button(BTN_SEL, subpages() > 1 && sub);
  led_button(BTN_PLAY, playing && (play_step & 3) != 3);
  led_button(BTN_REC, page == PG_SONG ? song_rec : rec);
  led_button(BTN_SAVE, dirty || other_dirty);
  led_button(BTN_OCT_DOWN, ask_until || page == PG_SONG ? 1 : song.pattern > 0); /* both lit: they answer */
  led_button(BTN_OCT_UP, ask_until || page == PG_SONG ? 1 : song.pattern < PATTERNS - 1);
  led_button(BTN_KNOB_BANK, subpages() > 1);
  led_button(BTN_FADER_BANK, fbank != 0);
  led_button(BTN_LEFT, 1);
  led_button(BTN_RIGHT, 1);
}

static void next_tab(void) { /* the page's next page of knobs */
  sub = (sub + 1) % subpages();
  draw_knobs();
  if (page == PG_SOUND) {
    draw_sound();
  } else if (page == PG_GLOBAL) {
    draw_global();
  } else if (page == PG_FX) {
    draw_fx();
  } else if (page == PG_PATTERN) {
    toast(sub == 2 ? "2ND SOUND" : sub ? "PROB TUNE DECAY" : "STEP KNOBS");
  }
}

/* DUPLICATE: the pattern on screen (on SONG: the part's), whole, in the next empty one, so nothing is written over. It is
 * the one in use then, to be changed: stopped, now; playing, when this one ends, so nothing is heard of it. While the
 * song plays it stays on its way. On SONG a part that plays the new one comes after the part chosen, as many times */
static void duplicate(void) {
  int from = page == PG_SONG ? pget(P_PPAT) : shown(), n = song_parts(), to = -1;
  if (!pattern_used(from)) {
    toast("NO STEPS");
    return;
  }
  if (page == PG_SONG && n >= PARTS) {
    toast("SONG IS FULL");
    return;
  }
  for (int i = 1; i < PATTERNS && to < 0; i++) { /* (one in the song is taken, though it is empty: a bar's rest) */
    int p = (from + i) % PATTERNS, in = playing && p == cur_pattern;
    for (int k = 0; k < n; k++) {
      in |= song.part[k].pat == p + 1;
    }
    to = in || pattern_used(p) ? -1 : p;
  }
  if (to < 0) {
    toast("ALL 16 USED");
    return;
  }
  const uint8_t *a = (const uint8_t *)&song.pat[from], *am = (const uint8_t *)&song.more[from];
  uint8_t *b = (uint8_t *)&song.pat[to], *bm = (uint8_t *)&song.more[to];
  for (unsigned i = 0; i < sizeof(more_t); i++) { /* (first: the steps come on whole) */
    bm[i] = am[i];
  }
  for (unsigned i = 0; i < sizeof(pattern_t); i++) {
    b[i] = a[i];
  }
  dirty = 1;
  if (page == PG_SONG) {
    if (n && part_add(row + 1, to, song.part[row].times)) {
      row_to(row + 1);
    }
    song_show();
  } else if (!(playing && song_on)) {
    set_pattern(to);
  }
  char s[16] = "NEW: P"; /* (11 letters fit beside PATTERN; where it isn't on screen next, which one it is) */
  format_int(s + 6, to + 1);
  toast(page != PG_SONG && playing && song_on ? s : "DUPLICATED");
}

/* a page's own button: the page, and, pressed again, its next tab */
static void page_or_tab(int p) {
  if (page == p) {
    next_tab();
  } else {
    set_page(p);
  }
}

/* SAVE: the song in use, and the other one if it was changed too */
static void save_songs(void) {
  int here = song_at(), both = other_dirty;
  song.order = (uint8_t)(songs[!here].order + 1);
  int bad = settings_save(here, &song, sizeof song);
  dirty = bad ? dirty : 0;
  if (both) {
    int b = settings_save(!here, &songs[!here], sizeof song);
    other_dirty = b != 0;
    bad = bad ? bad : b;
  }
  toast(bad == -2 ? "DOCK IS FULL" : bad ? "SAVE FAILED" : both ? "BOTH SAVED" : here ? "SONG 2 SAVED" : "SONG 1 SAVED");
}

void loop(void) {
  static int8_t step_drawn = -1;
  static uint8_t pattern_drawn, playing_drawn;
  static uint16_t hits_seen[TRACKS];
  uint32_t now = millis();
  /* the buttons */
  if (button_pressed(BTN_SEQ)) { /* PATTERN, and again: SONG */
    if (page == PG_PATTERN) {
      rec_drums(0);
      set_page(PG_SONG);
    } else {
      set_page(PG_PATTERN);
    }
  }
  if (button_pressed(B_SOUND)) {
    page_or_tab(PG_SOUND);
  }
  if (button_pressed(B_MIX)) { /* SCOPE (play right away), then MIX, then MIDI IN, then SCOPE */
    set_page(page == PG_SCOPE ? PG_MIX : page == PG_MIX ? PG_MIDI
                                                        : PG_SCOPE);
  }
  if (button_pressed(BTN_FX)) {
    page_or_tab(PG_FX);
  }
  if (button_pressed(BTN_GLO)) {
    page_or_tab(PG_GLOBAL);
  }
  int answered = 0;                              /* an OCT press that answered a question does not change the octave */
  if (ask_until && ask_what != ASK_CLEAR && (button_pressed(BTN_OCT_UP) || button_pressed(BTN_OCT_DOWN) || (int32_t)(now - ask_until) >= 0)) {
    int yes = button_pressed(BTN_OCT_UP), no = button_pressed(BTN_OCT_DOWN);
    answered = yes || no;
    ask_until = 0;
    if (ask_what == ASK_CLEAR_SONG && yes) {
      for (int i = 0; i < PARTS; i++) {
        song.part[i] = (part_t){0, 0};
      }
      row = 0;
      song_away = (uint8_t)(cur_pattern + 1);
      toast("SONG CLEARED");
    } else if (ask_what == ASK_TAKE && no) {
      parts_copy(song.part, before);
      row = 0;
      toast("OLD SONG BACK");
    } else {
      toast("KEPT");
    }
    song_show();
  } else if (ask_until && button_pressed(BTN_OCT_UP)) { /* yes: clear the pattern */
    pattern_t *p = pat();
    for (int t = 0; t < TRACKS; t++) {
      for (int k = 0; k < STEPS; k++) {
        step_clear(p, t, k);
      }
    }
    ask_until = 0;
    answered = dirty = 1;
    toast("CLEARED");
    if (page == PG_PATTERN) {
      draw_body();
    }
    draw_knobs();
  } else if (ask_until && (button_pressed(BTN_OCT_DOWN) || (int32_t)(now - ask_until) >= 0)) { /* no */
    answered = button_pressed(BTN_OCT_DOWN);
    ask_until = 0;
    toast("KEPT");
  }
  if (button_pressed(BTN_ENV)) { /* clear the pattern? */
    ask_what = page == PG_SONG ? ASK_CLEAR_SONG : ASK_CLEAR;
    ask_until = now + 4000;
    toast("CLEAR? OCT+");
    toast_until = ask_until;
  }
  if (button_pressed(BTN_ARP)) {
    duplicate();
  }
  if (board_smk && button_pressed(BTN_LFO) && page == PG_PATTERN) { /* NOTE REPEAT: the cursor's step's ratchet, x1 .. x8, round */
    int v = pget(P_STRAT) + 1, rest = !(pat()->flag[track][cursor] & STEP_ON);
    char m[16] = "RATCHET X";
    v = rest ? 1 : v >= RATCHETS ? 0 : v; /* on a rest: the step comes on with the track's voice */
    pset(P_STRAT, v);
    changed(P_STRAT);
    format_int(m + 9, RATCHET[v]);
    toast(m);
  }
  if (button_pressed(BTN_SEL) || button_pressed(BTN_KNOB_BANK)) { /* KNOB BANK: the SMK-37's */
    if (page == PG_SONG) {
      ask_swap();
    } else if (subpages() > 1) {
      next_tab();
    }
  }
  swap_watch();
  if (button_pressed(BTN_PLAY)) {
    set_playing(!playing);
  }
  if (button_pressed(BTN_FADER_BANK)) { /* the SMK-37's own buttons */
    static const char *const BANK[FBANKS] = {"FADERS ON SCREEN", "FADERS LEVEL 1-4", "FADERS LEVEL 5-8", "FADERS FX"};
    fbank = (fbank + 1) % FBANKS;
    toast(BANK[fbank]);
  }
  if (!board_smk && button_pressed(BTN_LFO)) { /* (an FM-1 has no < >: LFO is >) */
    pick_kit(1);
  }
  if (button_pressed(BTN_LEFT) != button_pressed(BTN_RIGHT)) {
    int d = button_pressed(BTN_RIGHT) ? 1 : -1, one = pad_track();
    if (one >= 0) {
      pick_one(one, d);
    } else {
      pick_kit(d);
    }
  }
  if (button_pressed(BTN_REC)) {
    set_rec(page == PG_SONG ? !song_rec : !rec);
  }
  if (button_pressed(BTN_SAVE)) {
    if (playing) {
      save_pending = 1;
      toast("SAVE ON STOP");
    } else {
      save_pending = 1;
      stopped_at = now - 1000;
    }
  }
  if (!ask_until && !answered && page == PG_SONG) { /* OCT+: another part after this one, OCT-: this one out */
    if (button_pressed(BTN_OCT_UP) && part_add(song_parts() ? row + 1 : 0, pget(P_PPAT), 1)) {
      row_to(song_parts() > 1 ? row + 1 : 0);
      toast("PART ADDED");
      song_show();
    } else if (button_pressed(BTN_OCT_DOWN) && song_parts()) {
      part_remove(row);
      toast("PART REMOVED");
      song_show();
    }
  } else if (!ask_until && !answered) { /* OCT- OCT+: the pattern before, after (a drum machine has no octave) */
    pick_pattern(button_pressed(BTN_OCT_UP) - button_pressed(BTN_OCT_DOWN));
  }

  /* the encoders: the same on every page */
  int t = track + encoder(ENC_SELECT);
  set_track(t < 0 ? 0 : t >= TRACKS ? TRACKS - 1
                                    : t);
  pick_pattern(encoder(ENC_PRESETS));
  if (picking >= 0 && (!playing || millis() - picked_at >= PICK_MS)) {
    set_pattern(picking);
  }
  turn(P_BPM, ENC_ALGORITHM);
  for (int k = 0; k < 4; k++) {
    turn(knobs[k], ENC_KNOB1 + k);
  }

  /* the keys and MIDI */
  if (page == PG_PATTERN && !rec) {
    keys_pattern();
  } else if (page == PG_SONG) {
    keys_song();
  } else if (page == PG_MIX) {
    keys_mix();
  } else if (kit_tab()) {
    keys_kit();
  } else {
    keys_play();
  }
  pads();
  for (int k = 0; k < KEY_COUNT; k++) {
    if (key_released(k)) {
      let_go(1 + k);
    }
  }
  for (int i = 0; i < PAD_COUNT; i++) {
    if (pad_released(i)) {
      let_go(1 + KEY_COUNT + i);
    }
  }
  midi_in();
  record_rolls();
  song_watch();
  faders();
  if (page == PG_SCOPE) {
    draw_scope(0);
  } else if (page == PG_MIDI) {
    draw_midi(0);
  }

  /* what the sound side did */
  for (int i = 0; i < TRACKS; i++) {
    if (hits[i] != hits_seen[i]) {
      hits_seen[i] = hits[i];
      pad_flash[i] = now;
      if (!flash_until[i] && (page == PG_PATTERN || page == PG_MIX || kit_tab())) {
        flash_until[i] = now + 70;
        kit_tab() ? draw_tile(i) : draw_label(i);
      }
    } else if (flash_until[i] && (int32_t)(now - flash_until[i]) >= 0) {
      flash_until[i] = 0;
      if (kit_tab()) {
        draw_tile(i);
      } else if (page == PG_PATTERN || page == PG_MIX) {
        draw_label(i);
      }
    }
  }
  int8_t ps = play_step;
  if (ps != step_drawn) {
    step_drawn = ps;
    if (page == PG_PATTERN) {
      draw_playhead(ps);
    }
  }
  static uint32_t tempo_drawn, tempo_at;
  uint32_t ext = clock_following() ? ext_bpm() : 0;
  if (ext != tempo_drawn && (now - tempo_at > 250 || !ext)) { /* following a clock: its tempo */
    tempo_drawn = ext;
    tempo_at = now;
    engine_tempo(); /* (the delay follows it) */
    draw_transport();
    if (page == PG_GLOBAL) {
      draw_global();
    }
  }
  if (playing != playing_drawn && !playing) { /* (a clock in can stop it too) */
    stopped_at = now;
  }
  if (shown() != pattern_drawn || playing != playing_drawn) { /* the next pattern started: show it */
    if (shown() != pattern_drawn) {
      if (page == PG_PATTERN) {
        draw_body();
      }
      draw_knobs();
    }
    pattern_drawn = (uint8_t)shown();
    playing_drawn = playing;
    draw_transport();
  }
  static uint32_t cpu_at;
  if (page == PG_GLOBAL && sub != 3 && now - cpu_at > 500) {
    cpu_at = now;
    draw_cpu();
  }
  if (toast_until && (int32_t)(now - toast_until) >= 0) {
    toast_until = 0;
    draw_track_chip();
  }

  /* saving stalls the sound: only when stopped and quiet */
  if (save_pending && !playing && now - stopped_at > 600) {
    save_pending = 0;
    save_songs();
  }
  leds();
}
