/* SPDX-License-Identifier: GPL-3.0-only */
/* Drumtonic's saves in the module's flash banks (app_fm1.c includes it). The dock has 9 banks of 8 KB for all its
 * modules together, so few are used:
 *   bank 1       the settings, the 8 songs, the sound playing and the 16 kits (one record, 8,080 B)
 *   banks 2..4   the patterns with their motion, LFOs and marks (Drumtonic's own SNG7 record, packed by runs): one bank
 *                for most, more as they fill
 *   bank 5       the user's sound library, once a sound is saved there
 * A write stops the sound for about 0.1 s a bank, so all of them wait until nothing plays (dt_app.h), or for the module
 * to be left (release). */
#define DT_BANK_SND 1u
#define DT_BANK_SONG 2u
#define DT_SONG_BANKS 3u
#define DT_BANK_LIB 5u
#define DT_SND_FMT 0x314B5444u                  /* "DTK1" */
#define DT_SONG_FMT 0x31505444u                 /* "DTP1" */

typedef struct {
    uint32_t fmt;
    uint8_t set[sizeof set];
    arr_t arr[ARR_NSONG];
    snd_t cur, kits[NKIT];
    uint16_t used;
    uint8_t kc, rsv;
} dt_snd_t;
_Static_assert(sizeof(dt_snd_t) <= HB_BANK_MAX && sizeof(dt_snd_t) <= sizeof(io_buf_t), "the kits and songs do not fit a bank");
typedef struct { uint32_t fmt, raw, crc; } dt_song_hdr_t;

static uint8_t dt_snd_req;                      /* a kit saved or erased: written once nothing plays */
static uint8_t dt_noroom;                       /* the last save found no free bank */

static int dt_banks(void) { return HB_HOST_HAS(H, bank_free) && H->bank_load_n && H->bank_save_n; }
static int dt_put(uint32_t idx, const void *p, uint32_t n)
{
    dt_noroom = 0;
    if (!dt_banks()) return -1;
    if (H->bank_load_n(idx, 0, 0) < 0 && !H->bank_free()) { dt_noroom = 1; return -1; }
    return H->bank_save_n(idx, p, n);
}

/* ---- the settings, the songs, the sound */
static int snd_write(void)
{
    dt_snd_t *b = (dt_snd_t *)(void *)io_scratch();
    memset(b, 0, sizeof *b);
    b->fmt = DT_SND_FMT;
    memcpy(b->set, &set, sizeof set);
    memcpy(b->arr, arr, sizeof arr);
    b->cur.k = kit;
    memcpy(b->cur.x, kitx, SND_NX);
    memcpy(b->kits, kits, sizeof kits);
    b->used = kits_used;
    b->kc = (uint8_t)(kit_cur + 1u);
    if (dt_put(DT_BANK_SND, b, sizeof *b)) return -1;
    memcpy(set_saved, &set, sizeof set);
    arr_dirty = 0;
    dt_snd_req = 0;
    return 0;
}
static int snd_save(void) { dt_snd_req = 1; return 0; }   /* (a kit's key: asked for now, dt_app.h writes it) */
static void snd_load(void)                      /* with the settings and the songs */
{
    dt_snd_t *b = (dt_snd_t *)(void *)io_scratch();
    uint32_t k;
    if (dt_banks() && H->bank_load_n(DT_BANK_SND, b, sizeof *b) == (int)sizeof *b && b->fmt == DT_SND_FMT) {
        memcpy(&set, b->set, sizeof set);
        memcpy(set_saved, &set, sizeof set);
        memcpy(arr, b->arr, sizeof arr);
        arr_check();
        kit = b->cur.k;
        memcpy(kitx, b->cur.x, SND_NX);
        memcpy(kits, b->kits, sizeof kits);
        kits_used = b->used;
        snd_kc = b->kc;
        return;
    }
    for (k = 0; k < NKIT; k++) {                /* the factory kits in the first places */
        kit_from8(&kits[k].k, &DRUM_KITS[k < DRUM_NKITS ? k : 0]);
        snd_x_defaults(kits[k].x);
    }
    kits_used = (uint16_t)((1u << DRUM_NKITS) - 1u);
    kit = kits[0].k;
    snd_x_defaults(kitx);
    memcpy(set_saved, &set, sizeof set);        /* (a first start: nothing to save yet) */
}

/* ---- the patterns: song_pack's bytes by runs (a count byte: 0..127, that many + 1 bytes as they are; 129..255, the
 * next byte 257 - count times), after a header */
static uint32_t dt_crc(const uint8_t *p, uint32_t n)
{
    uint32_t c = ~0u, k;
    while (n--) for (c ^= *p++, k = 0; k < 8u; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    return ~c;
}
static uint32_t dt_rle(uint8_t *d, const uint8_t *s, uint32_t n)   /* (s after d in one buffer: far enough, see song_save) */
{
    uint32_t o = 0, i = 0, r, l;
    while (i < n) {
        for (r = 1; r < 128u && i + r < n && s[i + r] == s[i]; r++) {}
        if (r >= 3u) { uint8_t v = s[i]; d[o++] = (uint8_t)(257u - r); d[o++] = v; i += r; continue; }
        for (l = 1; l < 128u && i + l < n && !(i + l + 2u < n && s[i + l] == s[i + l + 1u] && s[i + l] == s[i + l + 2u]); l++) {}
        d[o++] = (uint8_t)(l - 1u);
        memmove(d + o, s + i, l);
        o += l; i += l;
    }
    return o;
}
static uint32_t dt_unrle(uint8_t *d, uint32_t max, const uint8_t *s, uint32_t n)   /* 0: not one */
{
    uint32_t o = 0, i = 0, c;
    while (i < n) {
        c = s[i++];
        if (c == 128u) return 0;
        if (c < 128u) {
            if (i + c + 1u > n || o + c + 1u > max) return 0;
            memmove(d + o, s + i, c + 1u);
            i += c + 1u; o += c + 1u;
        } else {
            uint8_t v;
            if (i >= n || o + 257u - c > max) return 0;
            v = s[i++];
            memset(d + o, v, 257u - c);
            o += 257u - c;
        }
    }
    return o;
}
/* the canvas holds both: the record's own bytes at its end, the packed ones from its start (a run code grows a byte in
 * 128 at worst, far less than what the canvas has to spare) */
#define DT_BUF ((uint8_t *)(void *)cv_px)
_Static_assert(sizeof cv_px >= SONG_MAX + SONG_MAX / 64u + 1024u && SONG_MAX + SONG_MAX / 64u + 64u <= DT_SONG_BANKS * HB_BANK_MAX,
               "the patterns, packed, do not fit");
static int song_save(void)
{
    dt_song_hdr_t h = {DT_SONG_FMT, 0, 0};
    uint32_t n, m, k, nb, need = 0;
    uint8_t *raw;
    dt_noroom = 0;
    if (!dt_banks()) return -1;
    h.raw = n = song_pack(song_io);
    raw = DT_BUF + sizeof cv_px - n;
    memmove(raw, song_io, n);
    m = dt_rle(DT_BUF + sizeof h, raw, n);
    h.crc = dt_crc(DT_BUF + sizeof h, m);
    memcpy(DT_BUF, &h, sizeof h);
    m += sizeof h;
    nb = (m + HB_BANK_MAX - 1u) / HB_BANK_MAX;
    for (k = 0; k < nb; k++) need += H->bank_load_n(DT_BANK_SONG + k, 0, 0) < 0;
    if (need > H->bank_free()) { dt_noroom = 1; return -1; }   /* (before anything of the old save is touched) */
    for (k = nb; k-- > 0;) {                    /* (the first last: it says what the others must add up to) */
        uint32_t at = k * HB_BANK_MAX, l = m - at < HB_BANK_MAX ? m - at : HB_BANK_MAX;
        if (H->bank_save_n(DT_BANK_SONG + k, DT_BUF + at, l)) return -1;
    }
    for (k = nb; k < DT_SONG_BANKS; k++) if (H->bank_load_n(DT_BANK_SONG + k, 0, 0) >= 0) H->bank_save_n(DT_BANK_SONG + k, DT_BUF, 0);
    return 0;
}
static int song_read(void)                      /* the saved record into song_io: its length, 0 none */
{
    dt_song_hdr_t h;
    uint32_t k, t = 0, at;
    int l[DT_SONG_BANKS];
    uint8_t *p;
    if (!dt_banks()) return 0;
    for (k = 0; k < DT_SONG_BANKS; k++) {
        l[k] = H->bank_load_n(DT_BANK_SONG + k, 0, 0);
        if (l[k] <= 0) { l[k] = 0; break; }
        t += (uint32_t)l[k];
        if ((uint32_t)l[k] < HB_BANK_MAX) { k++; break; }
    }
    if (t <= sizeof h || t > sizeof cv_px) return 0;
    p = DT_BUF + sizeof cv_px - t;
    for (at = 0; at < t; at += HB_BANK_MAX)
        if (H->bank_load_n(DT_BANK_SONG + at / HB_BANK_MAX, p + at, HB_BANK_MAX < t - at ? HB_BANK_MAX : t - at) < 0) return 0;
    memcpy(&h, p, sizeof h);
    if (h.fmt != DT_SONG_FMT || h.raw > SONG_MAX || dt_crc(p + sizeof h, t - sizeof h) != h.crc) return 0;
    return dt_unrle(song_io, SONG_MAX, p + sizeof h, t - sizeof h) == h.raw ? (int)h.raw : 0;
}

/* ---- the user's sound library */
static void lib_load(void)
{
    if (dt_banks() && H->bank_load_n(DT_BANK_LIB, &lib_user, sizeof lib_user) == (int)sizeof lib_user && lib_user.fmt == LIB_FMT) return;
    memset(&lib_user, 0, sizeof lib_user);
    lib_user.fmt = LIB_FMT;
}
static int lib_write(void)
{
    int rc = lib_user.used ? dt_put(DT_BANK_LIB, &lib_user, sizeof lib_user)
                           : dt_banks() ? H->bank_save_n(DT_BANK_LIB, &lib_user, 0) : -1;   /* (empty: its bank back) */
    if (rc) lib_load();
    return rc;
}
