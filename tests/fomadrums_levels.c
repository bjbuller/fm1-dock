/* SPDX-License-Identifier: GPL-3.0-only */
/* How loud each drum of each FOMADRUMS kit is, at the default knobs, full velocity and level: its peak, and its
 * loudest 40 ms (rms), the mean of 8 hits (some are noise, new on each), as shares of full scale, before the mixer. tests/fomadrums_check.py checks them; voices.c's
 * TRIM comes from them. Prints: kit voice peak rms */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "drums.h"
#include "groove.h"

#define CTL 32
#define HITS 8
/* what drums.c needs of the rest */
song_t songs[SONGS], *song_now = songs;
volatile uint16_t hits[TRACKS];
const uint8_t *pack_data(const char *name, uint32_t *n) { return 0; }
int32_t sine(uint32_t ph) { return (int32_t)lrint(32767 * sin(ph * (2 * M_PI / 4294967296.0))); }

int main(int argc, char **argv)
{
    static int32_t b[44100];
    int tune = argc > 1 ? atoi(argv[1]) : 64, decay = argc > 2 ? atoi(argv[2]) : 64, tone = argc > 3 ? atoi(argv[3]) : 64,
        extra = argc > 4 ? atoi(argv[4]) : 64;
    for (int m = 0; m <= M_MODELLED; m++)
        for (int v = 0; v < V_COUNT; v++) {
            track_t *t = &song.track[0];
            double pks = 0, rms = 0;
            int n = (int)(sizeof b / sizeof *b);
            if (!machine_has(m, v))
                continue;
            t->machine = (uint8_t)m, t->level = 127, t->tune = (uint8_t)tune, t->decay = (uint8_t)decay;
            t->tone = (uint8_t)tone, t->extra = (uint8_t)extra;
            for (int h = 0; h < HITS; h++) {
                double e = 0, best = 0;
                int pk = 0;
                for (int i = 0; i < 44100 * 7; i += CTL) {  /* the one before rings out */
                    int32_t o[CTL] = {0};
                    drums_render(0, o, CTL);
                }
                for (int i = 0; i < n; i++)
                    b[i] = 0;
                drums_hit(0, v, 127, NO_LOCK, NO_LOCK);
                for (int i = 0; i + CTL <= n; i += CTL)
                    drums_render(0, b + i, CTL);
                for (int i = 0; i < n; i++) {
                    double x = b[i] / 32768.0, o = i >= 1764 ? b[i - 1764] / 32768.0 : 0;
                    pk = abs(b[i]) > pk ? abs(b[i]) : pk;
                    e += x * x - o * o;
                    best = e > best ? e : best;
                }
                pks += pk / 32768.0 / HITS;
                rms += sqrt(best / 1764) / HITS;
            }
            printf("%s %s %.4f %.4f\n", machine_name(m), VOICE_NAME[v], pks, rms);
        }
    return 0;
}
