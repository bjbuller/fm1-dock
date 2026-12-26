/* SPDX-License-Identifier: GPL-3.0-only */
/* modules/drumtonic on this computer: a fake fm1-dock host (hb_host_t) that runs the module as the dock does (init,
 * ui events, draw passes, render blocks), from a script; out come the screen at the times SHOT asks (PPM), the sound
 * (WAV) and the pad lights. tests/drumtonic_check.sh builds and runs it.
 *
 *   drumtonic_host OUT [fm1|smk|rgb] < script      (rgb: an SMK-37 whose host has HB_PAD_RGB)
 *
 * The script, one command a line, at a time in ms that only goes up:
 *   T ms            run until then (draw every 10 ms, render 256-frame blocks)
 *   B id / b id     a button down / up (hb_module.h's ids: 11 SEQ, 12 PLAY, 3 SEL ...)
 *   K k vel / k k   a note key down / up
 *   E enc clicks    an encoder turned
 *   P pad vel       an SMK-37 pad struck and let go (0..7 the top row, 8..15 the bottom one): its note on channel 10
 *   D pad vel       a pad struck and held;  U pad  let go
 *   M st d1 d2      a MIDI message in
 *   SHOT name       the screen now, OUT-name.ppm; the pads' lights printed
 *   LEDS            the pads' lights printed
 *   CORE n          the second core: 0 none, 1 there (at the start), 2 there but its next job fails for good
 * With DT_BANKS=FILE in the environment the flash banks (the saved song) are read from FILE first and written back
 * at the end, so a second run starts with what the first saved. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hb_module.h"

extern const hb_module_t hb_module;
static uint32_t now_ms, frames;
static uint16_t screen[240 * 240];
static uint32_t pads[16];
static uint8_t leds[256];
static int core = 1, core_out;
static uint8_t bank[256][HB_BANK_MAX];
static int bank_n[256];
static uint32_t midi_out_n;

static uint32_t h_ms(void) { return now_ms; }
static uint32_t h_ticks(void) { return frames * 544u; }
static void h_log(const char *s) { fprintf(stderr, "log: %s\n", s); }
static void h_log_u32(const char *s, uint32_t v) { fprintf(stderr, "log: %s%08x\n", s, v); }
static void h_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    for (int32_t j = y; j < y + h; j++)
        for (int32_t i = x; i < x + w; i++)
            if (i >= 0 && i < 240 && j >= 0 && j < 240) screen[j * 240 + i] = c;
}
static void h_text(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t c) { (void)x, (void)y, (void)w, (void)big, (void)s, (void)fg, (void)c; }
static void h_cv_begin(int32_t w, int32_t h, uint16_t bg) { (void)w, (void)h, (void)bg; }
static void h_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { (void)x, (void)y, (void)w, (void)h, (void)c; }
static void h_cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) { (void)x0, (void)y0, (void)x1, (void)y1, (void)c; }
static void h_cv_pixel(int32_t x, int32_t y, uint16_t c) { (void)x, (void)y, (void)c; }
static void h_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { (void)x, (void)y, (void)big, (void)s, (void)fg; }
static void h_cv_blit(int32_t x, int32_t y) { (void)x, (void)y; }
static void h_led(uint32_t id, uint32_t on)
{
    if (id >= HB_LED_PAD(0) && id <= HB_LED_PAD(15)) pads[id - HB_LED_PAD(0)] = on;
    else if (id < 256) leds[id] = (uint8_t)on;
}
static uint32_t rs = 1;
static uint32_t h_rand(void) { rs = rs * 1103515245u + 12345u; return rs; }
static int h_load(void *p, uint32_t n) { (void)p, (void)n; return -1; }
static void h_save(const void *p, uint32_t n) { (void)p, (void)n; }
static void h_midi_send(uint32_t st, uint32_t d1, uint32_t d2) { midi_out_n++; if (st == 0x99u) printf("hit %u %u %u\n", now_ms, d1 - 36u, d2); }
static uint32_t h_master(void) { return 4096; }
static void h_blit(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *px)
{
    for (int32_t j = 0; j < h; j++)
        for (int32_t i = 0; i < w; i++) {
            uint16_t c = px[j * w + i];
            if (x + i < 240 && y + j < 240) screen[(y + j) * 240 + x + i] = (uint16_t)(c >> 8 | c << 8);
        }
}
static int32_t h_text_w(uint32_t big, const char *s) { return (int32_t)strlen(s) * (big ? 16 : 8); }
static int h_bank_load_n(uint32_t idx, void *p, uint32_t n)
{
    if (idx > 255 || bank_n[idx] <= 0) return -1;
    if (!n) return bank_n[idx];
    if (n < (uint32_t)bank_n[idx]) return -1;   /* (as the dock's) */
    memcpy(p, bank[idx], (uint32_t)bank_n[idx]);
    return bank_n[idx];
}
static int h_bank_save_n(uint32_t idx, const void *p, uint32_t n)
{
    if (idx > 255 || n > HB_BANK_MAX) return -1;
    memcpy(bank[idx], p, n);
    bank_n[idx] = (int)n;
    printf("bank %u saved: %u bytes\n", idx, n);
    return 0;
}
static int banks_other;                         /* banks other modules hold (BANKS_OTHER) */
static uint32_t h_bank_free(void)
{
    int k, n = 9 - banks_other;
    for (k = 1; k < 256; k++) n -= bank_n[k] > 0;
    return n > 0 ? (uint32_t)n : 0;
}
static void h_key_base(uint32_t n) { (void)n; }
static int h_c1_run(void (*fn)(uint32_t), uint32_t a)
{
    if (!core || core_out) return 0;
    if (core == 1) fn(a);
    core_out = 1;
    return 1;
}
static int h_c1_wait(void)
{
    core_out = 0;
    if (core == 2) { core = 0; return -1; }
    return 0;
}
static struct { hb_host_t h; uint32_t pad_rgb; } HX = {{
    .abi = HB_ABI, .size = sizeof(hb_host_t), .ms = h_ms, .ticks = h_ticks, .log = h_log, .log_u32 = h_log_u32,
    .fill = h_fill, .text = h_text, .cv_begin = h_cv_begin, .cv_rect = h_cv_rect, .cv_line = h_cv_line,
    .cv_pixel = h_cv_pixel, .cv_text = h_cv_text, .cv_blit = h_cv_blit, .led = h_led, .rand = h_rand, .load = h_load,
    .save = h_save, .midi_send = h_midi_send, .master = h_master, .blit = h_blit, .text_w = h_text_w,
    .bank_load_n = h_bank_load_n, .bank_save_n = h_bank_save_n, .bank_free = h_bank_free, .board = HB_BOARD_FM1,
    .key_base = h_key_base, .c1_run = h_c1_run, .c1_wait = h_c1_wait,
}, 0};
#define H HX.h

static FILE *wav;
static uint32_t wav_frames;
static int32_t peak;
static void wav_header(void)
{
    uint32_t data = wav_frames * 4u, riff = 36u + data, sr = 44100u, br = sr * 4u;
    uint16_t fmt[] = {1, 2};
    fseek(wav, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, wav); fwrite(&riff, 4, 1, wav); fwrite("WAVEfmt ", 1, 8, wav);
    uint32_t n16 = 16; fwrite(&n16, 4, 1, wav); fwrite(fmt, 2, 2, wav); fwrite(&sr, 4, 1, wav); fwrite(&br, 4, 1, wav);
    uint16_t ba[] = {4, 16}; fwrite(ba, 2, 2, wav); fwrite("data", 1, 4, wav); fwrite(&data, 4, 1, wav);
}
static void run_to(uint32_t t)
{
    static uint32_t next_draw;
    while (now_ms < t) {
        now_ms++;
        while ((uint64_t)frames * 1000u < (uint64_t)now_ms * 44100u) {
            int32_t blk[512] = {0};
            int16_t o[512];
            hb_module.render(blk, 256);
            for (int i = 0; i < 512; i++) {
                int32_t v = blk[i];
                if ((v < 0 ? -v : v) > peak) peak = v < 0 ? -v : v;
                o[i] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
            }
            fwrite(o, 2, 512, wav);
            wav_frames += 256;
            frames += 256;
        }
        if (now_ms >= next_draw) {
            hb_module.draw(0);
            next_draw = now_ms + 10;
        }
    }
}
static void shot(const char *out, const char *name)
{
    char p[512];
    snprintf(p, sizeof p, "%s-%s.ppm", out, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n240 240\n255\n");
    for (int i = 0; i < 240 * 240; i++) {
        uint16_t c = screen[i];
        uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
static void print_pads(const char *name)        /* each pad: 0 1 2, or its colour rrggbb; then the buttons lit */
{
    printf("pads %s:", name);
    for (int i = 0; i < 16; i++) {
        if (pads[i] >> 24) printf(" %06x", pads[i] & 0xFFFFFFu);
        else printf(" %u", pads[i]);
    }
    printf("\nleds %s:", name);
    for (int i = 0; i < 0x92; i++) if (leds[i]) printf(" %d=%d", i, leds[i]);
    printf("\n");
}

int main(int argc, char **argv)
{
    char line[256], p[512];
    if (argc < 2) return 2;
    if (argc > 2 && !strcmp(argv[2], "smk") || (argc > 2 && !strcmp(argv[2], "rgb"))) H.board = HB_BOARD_SMK37;
    if (argc > 2 && !strcmp(argv[2], "rgb")) { HX.pad_rgb = 1; H.size += 4; }
    if (getenv("BANKS_OTHER")) banks_other = atoi(getenv("BANKS_OTHER"));
    const char *banks = getenv("DT_BANKS");
    if (banks) {
        FILE *f = fopen(banks, "rb");
        if (f) {
            if (fread(bank_n, sizeof bank_n, 1, f) != 1 || fread(bank, sizeof bank, 1, f) != 1) memset(bank_n, 0, sizeof bank_n);
            fclose(f);
        }
    }
    snprintf(p, sizeof p, "%s.wav", argv[1]);
    wav = fopen(p, "wb");
    wav_header();
    if (hb_module.init(&H)) return 4;
    hb_module.draw(1);
    while (fgets(line, sizeof line, stdin)) {
        char cmd[16] = "", name[64] = "";
        int a = 0, b = 0, c = 0;
        if (sscanf(line, "%15s", cmd) != 1 || cmd[0] == '#') continue;
        if (!strcmp(cmd, "T") && sscanf(line, "%*s %d", &a) == 1) run_to((uint32_t)a);
        else if (!strcmp(cmd, "B") && sscanf(line, "%*s %d", &a) == 1) hb_module.ui(HB_EV_BTN_DOWN | (uint32_t)a, 0);
        else if (!strcmp(cmd, "b") && sscanf(line, "%*s %d", &a) == 1) hb_module.ui(HB_EV_BTN_UP | (uint32_t)a, 0);
        else if (!strcmp(cmd, "K") && sscanf(line, "%*s %d %d", &a, &b) >= 1) hb_module.ui(HB_EV_KEY_DOWN | (uint32_t)a, b);
        else if (!strcmp(cmd, "k") && sscanf(line, "%*s %d", &a) == 1) hb_module.ui(HB_EV_KEY_UP | (uint32_t)a, 0);
        else if (!strcmp(cmd, "E") && sscanf(line, "%*s %d %d", &a, &b) == 2) hb_module.ui(HB_EV_ENC | (uint32_t)a, b);
        else if (!strcmp(cmd, "P") && sscanf(line, "%*s %d %d", &a, &b) == 2) {
            uint32_t note = a < 8 ? 44u + (uint32_t)a : 36u + (uint32_t)a - 8u;
            hb_module.midi(0x99u, note, (uint32_t)b);
            hb_module.midi(0x89u, note, 0);
        } else if (!strcmp(cmd, "D") && sscanf(line, "%*s %d %d", &a, &b) == 2)
            hb_module.midi(0x99u, a < 8 ? 44u + (uint32_t)a : 36u + (uint32_t)a - 8u, (uint32_t)b);
        else if (!strcmp(cmd, "U") && sscanf(line, "%*s %d", &a) == 1)
            hb_module.midi(0x89u, a < 8 ? 44u + (uint32_t)a : 36u + (uint32_t)a - 8u, 0);
        else if (!strcmp(cmd, "CORE") && sscanf(line, "%*s %d", &a) == 1) core = a;
        else if (!strcmp(cmd, "M") && sscanf(line, "%*s %i %i %i", &a, &b, &c) == 3) hb_module.midi((uint32_t)a, (uint32_t)b, (uint32_t)c);
        else if (!strcmp(cmd, "SHOT") && sscanf(line, "%*s %63s", name) == 1) {
            shot(argv[1], name);
            print_pads(name);
        } else if (!strcmp(cmd, "LEDS")) print_pads("now");
    }
    hb_module.release();
    wav_header();
    fclose(wav);
    if (banks) {
        FILE *f = fopen(banks, "wb");
        fwrite(bank_n, sizeof bank_n, 1, f);
        fwrite(bank, sizeof bank, 1, f);
        fclose(f);
    }
    printf("frames %u, peak %d, midi out %u\n", wav_frames, peak, midi_out_n);
    return 0;
}
