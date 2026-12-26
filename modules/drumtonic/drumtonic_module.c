/* SPDX-License-Identifier: GPL-3.0-only */
/* DRUMTONIC: Federico Ciapi's (fc79) Drumtonic, a drum machine of 10 synthesized channels with a 64-step sequencer
 * (github.com/fc79/drumtonic, GPL-3.0-only), as a fm1-dock module: his FM-1 app (drumtonic/, copied and changed by
 * take.py: what and why is listed there and in CHANGES.md) on fm1-dock's host (dt_platform.h, dt_store.h, dt_app.h),
 * with the SMK-37's pads, faders and extra buttons (dt_smk.h). An unofficial port: not his release. */
#include "drumtonic/drumtonic.c"

static void render(int32_t *out, uint32_t n) { if (n == 256u) app_audio(out, n); }
static void ui_ev(uint32_t ev, int32_t arg)
{
    const uint32_t id = HB_EV_ID(ev), kind = HB_EV_KIND(ev);
    if ((kind == HB_EV_BTN_DOWN || kind == HB_EV_BTN_UP) && id >= HB_BTN_KNOB_BANK) {
        if (kind == HB_EV_BTN_DOWN) smk_button(id);
        return;
    }
    dt_event(ev, arg);
}
static void midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (st >= 0xF8u) { dt_rt(st); return; }     /* (HB_F_MIDI_RT: in the audio interrupt, just before render) */
    if (!smk_midi(st, d1, d2)) hbf_midi(st, d1, d2);
}
static void note(uint32_t ch, uint32_t key, uint32_t vel) { midi(0x90u | (ch & 15u), key, vel); }
static void cc(uint32_t ch, uint32_t num, uint32_t val) { midi(0xB0u | (ch & 15u), num, val); }
static void draw(uint32_t full)
{
    if (full) app_redraw();
    app_loop();
    hb_key0(H, 53);
}
static int init(const hb_host_t *h)
{
    H = h;
    dt_smk = HB_HOST_HAS(h, board) && h->board == HB_BOARD_SMK37;
    dt_c1 = HB_HOST_HAS(h, c1_wait) && h->c1_run && h->c1_wait;
    app_init();
    H->log("drumtonic: fc79's Drumtonic, unofficial dock port");
    return 0;
}

HB_DESC = {HB_ABI, "DRUMTONIC", init, app_leave, note, cc, render, ui_ev, draw, 0, 0,
           HB_F_SCREEN | HB_F_PANEL | HB_F_MIDI_RT | HB_F_XBTN, midi};
