/* SPDX-License-Identifier: GPL-3.0-only */
/* Drumtonic's app_main (app_fm1.c, fc79) as a module runs it: app_init once, app_loop a pass at a time from draw(). Its
 * order is app_main's; the saves wait until nothing plays (dt_store.h). */
static void app_init(void)
{
    uint32_t f;
    snd_load();                                 /* (with the settings and the songs) */
    if (set.fmt != SET_FMT || set.bpm < 40u || set.bpm > 250u || set.pat >= SEQ_NPAT || set.ch > DRUM_NCH || set.kit >= NKIT) {
        memset(&set, 0, sizeof set);
        set.fmt = SET_FMT;
        set.bpm = 120;
        memcpy(set_saved, &set, sizeof set);
    }
    if (set.rec_free > 1u) set.rec_free = 0;
    lib_load();
    song_load();
    kit_cur = snd_kc && snd_kc <= NKIT ? snd_kc - 1u : set.kit;
    drum_init();
    mot_release();
    kit_apply();
    fx_init();
    sound_apply();
    seq.bpm = set.bpm;
    seq.ext = set.ext;
    seq_pattern(set.pat);
    ui_init();
    smk.vel = 100;
    for (f = 0; f < 4u; f++) smk.fside[f] = 2;
    smk_again();
}
static void dt_said(int rc, const char *ok)     /* a save's end */
{
    say(!rc ? ok : dt_noroom ? "NO ROOM IN THE DOCK" : "SAVE FAILED");
}
static void app_loop(void)
{
    static uint32_t cpu_t;
    static float delay_bpm;
    if (!seq.restart && seq.ended && seq.run && !seq.ext) transport(0);   /* a list stopped at its end: STOP */
    smk_input();
    ui_input();
    if ((lib_save_req || save_req || dt_snd_req) && !seq.run && quiet()) {   /* one a pass */
        if (lib_save_req) {
            lib_save_req = 0;
            if (lib_write()) dt_said(-1, 0); else ui_lib_saved(0);
        } else if (save_req) dt_said(save_all(), "SAVED");
        else { dt_snd_req = 0; dt_said(snd_write(), "KITS SAVED"); }
    }
    midi_in();
    midi_out_due();
    {                                           /* the clock's tempo, or CLOCK, changed: the delay's time */
        float b = fx_bpm();
        if (b != delay_bpm && kit_swaps == kit_swaps_seen) { delay_bpm = b; fx_apply(); }
    }
    if (fm1_ms - cpu_t >= 1000u) {
        cpu_t = fm1_ms;
        ui.cpu = cpu_us_max * 100u / 5805u;     /* of a block's time (256 frames) */
        cpu_us_max = 0;
    }
    ui_leds();
    smk_leds();
    ui_draw();
}
static void app_redraw(void)                    /* all of the screen and the lights again */
{
    lcd_fill(0, 0, 240, 240, B_BG);
    ui.h_top = ui.h_mid = ui.h_bot = ~0u;
    mid_half = 0;
    leds_shown = 0;
    smk_again();
}
static void app_leave(void)                     /* switched away: what was still to save, now */
{
    if (seq.run) transport(0);
    if (lib_save_req) lib_write();
    if (save_req) save_all();
    else if (dt_snd_req) snd_write();
    lib_save_req = save_req = dt_snd_req = 0;
}
