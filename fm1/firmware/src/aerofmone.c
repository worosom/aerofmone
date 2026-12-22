/* SPDX-License-Identifier: GPL-3.0-only */
/* AeroFM-1: Physical-modeling aerophone synthesizer firmware for the M-VAVE FM-1.
 * Built on the Dinghy/Felucca hardware platform (platform.c, kit_midi.h) and
 * the uncheated SI Strouhal + Wave Digital Filter cavity DSP (aerofmone_dsp.c).
 *
 * Module layout (firmware/src/):
 *   aero_types.h      — Presets, patch/settings/slot structs & shared math/fmt helpers
 *   aero_groove*.h    — Pattern data, Arpeggiator & 2-Voice 128-step Sequencer
 *   aero_storage.h    — Preset loading, Flash migration & Scene A/B slots
 *   aero_synth.h      — 2-Voice allocator, MIDI I/O, modulation loop & ALNK0 ISR
 *   aero_ui_bore.h    — Header, 3D isometric cutaway visualizer & telemetry strip
 *   aero_ui_mod.h     — Pressure ADSR, LFO wave/ADSR & Dual Mod Matrix canvases
 *   aero_ui_pages.h   — Shell Formants, SI Physics, ARP & SEQ canvases
 *   aero_ui_knobs.h   — Bottom 4-knob cell bar across all pages
 *   aero_ui_splash.h  — Animated 3D boot splash screen
 *   aero_input_btns.h — Panel buttons, gestures, Scene actions & 27-key input
 *   aero_input_enc.h  — Rotary encoder handlers across all pages
 */
#include <stdint.h>

static void app_idle(void);
static void grv_rt_hook(uint32_t st);
#define APP_NAME         "AEROFM1"
#define STORE_MAGIC      0x314D4641u /* "AFM1" */
#define CV_MAX           (240u * 120u)
#define LCD_IDLE         app_idle
#define MIDI_RT_HOOK(st) grv_rt_hook(st)
#define LCD_MIRROR       1
#include "platform.c"
#include "font_xs.h"
#include "kit_mirror.h"
#include "aerofmone_dsp.h"

#ifdef DINGHY_HOST
static unsigned str_len(const char *s) {
    unsigned n = 0;
    while (s[n]) n++;
    return n;
}
static void str_cpy(char *d, const char *s, unsigned max) {
    unsigned i = 0;
    while (s[i] && i + 1u < max) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static void fmt_fix(char *b, int32_t v, int decimals) {
    char t[12];
    int n = 0, neg = v < 0, i;
    uint32_t u = (uint32_t)(neg ? -v : v);
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
        if (n == decimals) t[n++] = '.';
    } while (u || n <= decimals);
    if (neg) t[n++] = '-';
    for (i = 0; i < n; i++) b[i] = t[n - 1 - i];
    b[n] = 0;
}
static void fmt_int(char *b, int32_t v) { fmt_fix(b, v, 0); }
#endif

#include "aero_input_enc.h"

static void app_init_voices(void) {
    AeroParams params;
    audio_ready = 0u;
    memset(vslot, 0, sizeof vslot);
    if (set.edit_target == EDIT_PIPE2) lead_voice = 1u;
    else                               lead_voice = 0u;

    for (uint32_t v = 0u; v < NVOICES; v++) {
        const AeroPipePatch *pp = &set.pipe[v];
        uint8_t ref_idx         = (pp->ref_preset < NPRESET) ? pp->ref_preset : (pp->preset < NPRESET ? pp->preset : 0u);
        const AeroPreset *rp    = &PRESETS[ref_idx];
        uint8_t def_n           = (v == 0u) ? 67u : 39u; /* Default G4 (Lead) / D#2 (Bass) */
        uint8_t eff_n           = pipe_eff_note(def_n, pp->semi_ofs);

        vslot[v].note               = def_n;
        vslot[v].eff_note           = eff_n;
        vslot[v].vel                = 100u;
        vslot[v].prev_ctrl_note     = 0xFFu;
        vslot[v].prev_finger_ap     = -1.0f;
        vslot[v].prev_finger_note   = 0xFFu;
        vslot[v].prev_finger_preset = 0xFFu;
        vslot[v].prev_lfo_dest      = (pp->lfo_dest < MOD_DEST_COUNT) ? pp->lfo_dest : MOD_DEST_PRESSURE;
        vslot[v].prev_env_dest      = (pp->env_dest < MOD_DEST_COUNT) ? pp->env_dest : MOD_DEST_OFF;
        vslot[v].dest_ramp_lfo      = 1.0f;
        vslot[v].dest_ramp_env      = 1.0f;
        vslot[v].finger_ratio       = 1.0f;
        vslot[v].lfo_rng            = (v == 0u) ? 0x9E3779B9u : 0x85EBCA6Bu;
        vslot[v].eff_lfo_rate_hz    = (float)pp->lfo_rate_d10 * 0.1f;
        vslot[v].eff_lfo_shape      = (float)(pp->lfo_shape < NLFO_SHAPE ? pp->lfo_shape : 0u);
        vslot[v].eff_drive          = pp->drive_scale;

        aero_params_default(&params);
        params.target_freq_hz = MIDI_FREQ_HZ[eff_n];
        params.aperture_ratio = pp->aperture;
        params.window_mm      = pp->window_mm;
        params.breath_pa      = 0.0f;
        params.wall_loss      = pp->wall_loss;
        params.labium_offset  = pp->labium_offset;
        params.wall_thick_mm  = pp->wall_thick_mm;
        params.rad_mix        = pp->rad_mix;
        params.turb_scale     = (float)pp->turb_pct * 0.01f;
        params.flue_scale     = pp->flue_scale;
        params.vortex_scale   = pp->vortex_scale;
        params.kh_gain        = pp->kh_gain;
        params.bore_scale     = pp->bore_scale;
        params.vc_ratio       = pp->vc_ratio;
        params.gas_rho        = pp->gas_rho;
        params.air_temp_c     = pp->air_temp_c;
        params.body_material  = pp->body_material;
        params.formant_scale  = pp->formant_scale;
        params.body_q_scale   = pp->body_q_scale;
        params.body_mix       = (float)pp->body_mix_pct * 0.01f;
        params.bore_taper     = (pp->bore_taper > 0.05f) ? pp->bore_taper : 1.00f;
        params.hole_lattice   = (float)pp->hole_lattice_pct * 0.01f;
        params.embouchure     = (float)pp->embouchure_pct * 0.01f;
        params.breath_warmth  = (float)pp->breath_warmth_pct * 0.01f;
        params.neck_ratio     = (ref_idx == 16u) ? 0.42f : 0.0f;
        params.ref_aperture   = rp->aperture;
        params.ref_window_mm  = rp->window_mm;
        params.ref_wall_mm    = rp->wall_thick_mm;
        params.ref_bore_scale = rp->bore_scale;
        params.ref_offset     = rp->labium_offset;
        params.ref_taper      = rp->bore_taper;
        params.ref_lattice    = (float)rp->hole_lattice_pct * 0.01f;
        params.ref_embouchure = (float)rp->embouchure_pct * 0.01f;
        params.ref_vortex     = rp->vortex_scale;

        aero_voice_init(&voices[v], (float)FS);
        vslot[v].params = params;
        aero_voice_set_params(&voices[v], &vslot[v].params);
        aero_voice_snap_smoothed(&voices[v]);
        aero_voice_reset(&voices[v]);
        /* Distinct PRNG seeds so Voice 0 & Voice 1 shear turbulence stay acoustically decorrelated */
        voices[v].rng_state = (v == 0u) ? 0x5A17C391u : 0xC3A5697Du;
    }
    ui_geom_dirty = 0x03u;
    __asm__ volatile("" ::: "memory");
    audio_ready = 1u;
}

static void update_panel_leds(const AeroAppState *app, uint32_t now, int32_t base) {
    uint32_t page = app->page;
    uint32_t k;
    if (app->splash_active) {
        uint32_t sweep = ((uint32_t)(now - app->t_boot) * 27u) / 1400u;
        if (sweep > 26u) sweep = 26u;
        for (k = 0; k < 27u; k++) fm1_led_key(KEY_LED(k), k == sweep);
        fm1_led_key(BTN_HOME, 0);
        fm1_led_key(BTN_EDIT, 0);
        fm1_led_key(BTN_ENV,  0);
        fm1_led_key(BTN_LFO,  0);
        fm1_led_key(BTN_FX,   0);
        fm1_led_key(BTN_GLO,  0);
        fm1_led_key(BTN_SEL,  0);
        fm1_led_key(BTN_ARP,  0);
        fm1_led_key(BTN_SEQ,  0);
        fm1_led_key(BTN_PLAY, 0);
        fm1_led_key(BTN_REC,  0);
    } else {
        uint32_t lit = 0u;
        uint8_t first = grv_step_first(&set.grv);
        if ((page == PAGE_SEQ && !grv_writing) || page == PAGE_SEQ_ACT) {
            uint32_t sv_l = seq_voice_idx();
            for (uint32_t i = 0; i < 16u; i++) {
                if (set.grv.steps[sv_l][first + i].velocity > 0u) lit |= 1u << GRV_WHITE_KEYS[i];
            }
            if (grv_clk.playing && (grv_clk.cur_step & ~15u) == first) {
                lit ^= 1u << GRV_WHITE_KEYS[grv_clk.cur_step & 15u];
            }
        } else {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((vslot[v].gate || vslot[v].hold) &&
                    (int32_t)vslot[v].eff_note >= base && (int32_t)vslot[v].eff_note < base + 27) {
                    lit |= 1u << ((int32_t)vslot[v].eff_note - base);
                }
            }
        }
        for (k = 0; k < 27u; k++) fm1_led_key(KEY_LED(k), (lit >> k) & 1u);

        uint8_t step_pages = (page == PAGE_SEQ || page == PAGE_SEQ_ACT);
        fm1_led_key(BTN_OCT_DOWN, step_pages ? (first > 0u) : (set.oct < 0));
        fm1_led_key(BTN_OCT_UP,   step_pages ? ((uint32_t)first + 16u < set.grv.seq_len) : (set.oct > 0));
        fm1_led_key(BTN_HOME,     page == PAGE_BORE);
        fm1_led_key(BTN_EDIT,     page == PAGE_BODY);
        fm1_led_key(BTN_ENV,      page == PAGE_ENV);
        fm1_led_key(BTN_LFO,      page == PAGE_LFO);
        fm1_led_key(BTN_FX,       page == PAGE_PHYS);
        fm1_led_key(BTN_GLO,      page == PAGE_GLO);
        fm1_led_key(BTN_SEL,      drone_hold);
        fm1_led_key(BTN_ARP,      grv_arp.enabled);
        fm1_led_key(BTN_SEQ,      page == PAGE_SEQ || page == PAGE_SEQ_ACT);
        fm1_led_key(BTN_PLAY,     grv_clk.playing);
        fm1_led_key(BTN_REC,      grv_writing);
    }
}

static void refresh_ui_screen(AeroAppState *app, uint32_t now) {
    uint32_t page = app->page;
    if (app->splash_active) {
        if ((uint32_t)(now - app->last_ui_ms) >= 45u) {
            app->last_ui_ms = now;
            idle_ok = 1u;
            draw_splash_screen((float)(uint32_t)(now - app->t_boot) * (1.0f / 1350.0f));
            idle_ok = 0u;
        }
        return;
    }
    if (!app->ui_dirty && (uint32_t)(now - app->last_ui_ms) < 50u) return;

    AeroTelemetry tel0, tel1, tel;
    AeroParams p0, p1, params;
    float peak_pa, base_pa, lfo_val, eff_lfo_depth, lfo_mod_depth, eff_drv0, eff_drv1, focus_rms;
    uint32_t fv_idx;
    uint8_t n0, n1, s0_on, s1_on;
    app->last_ui_ms = now;
    app->ui_dirty = 0u;

    fm1_irq_off();
    fv_idx        = focus_pipe_idx();
    p0            = vslot[0].params;
    p1            = vslot[1].params;
    params        = vslot[fv_idx].params;
    peak_pa       = vslot[fv_idx].peak_pa;
    base_pa       = vslot[fv_idx].base_pa;
    lfo_val       = vslot[fv_idx].lfo_val;
    eff_lfo_depth = vslot[fv_idx].eff_lfo_depth;
    lfo_mod_depth = vslot[fv_idx].lfo_mod_depth;
    eff_drv0      = vslot[0].eff_drive;
    eff_drv1      = vslot[1].eff_drive;
    n0            = vslot[0].eff_note;
    n1            = vslot[1].eff_note;
    s0_on         = (vslot[0].gate || vslot[0].hold || p0.breath_pa > 0.05f) ? 1u : 0u;
    s1_on         = (vslot[1].gate || vslot[1].hold || p1.breath_pa > 0.05f) ? 1u : 0u;
    fm1_irq_on();

    aero_voice_get_telemetry(&voices[0], &tel0);
    aero_voice_get_telemetry(&voices[1], &tel1);
    tel       = (fv_idx == 0u) ? tel0 : tel1;
    focus_rms = tel.rms;
    tel.rms   = sqrtf_approx_ui(tel0.rms * tel0.rms + tel1.rms * tel1.rms);
    if (set.edit_target == EDIT_BOTH) {
        for (int k_m = 0; k_m < AERO_BODY_MODES; k_m++) {
            if (tel1.body_env[k_m] > tel0.body_env[k_m]) tel.body_env[k_m] = tel1.body_env[k_m];
            else tel.body_env[k_m] = tel0.body_env[k_m];
        }
    }
    float sec_meas_hz = (fv_idx == 0u) ? (s1_on ? tel1.meas_freq_hz : 0.0f)
                                       : (s0_on ? tel0.meas_freq_hz : 0.0f);
    idle_ok = 1u;

    uint32_t bpm_disp = grv_using_ext_clock(&set.grv) ? grv_clk.measured_tempo : set.grv.tempo;
    uint32_t hsig = (page | ((uint32_t)(set.oct + 2) << 4) | ((uint32_t)drone_hold << 8)
                  | ((uint32_t)set.ch << 9) | ((uint32_t)app->dirty << 20)
                  | ((uint32_t)grv_arp.enabled << 21) | ((uint32_t)grv_clk.playing << 22)
                  | ((uint32_t)grv_writing << 23) | ((uint32_t)(grv_step_first(&set.grv) >> 4) << 24)
                  | ((uint32_t)set.edit_target << 28) | ((uint32_t)set.voice_mode << 30))
                  ^ ((uint32_t)glo_subpage * 1597334677u)
                  ^ ((((uint32_t)set.pipe[0].preset) | ((uint32_t)set.pipe[1].preset << 8)) * 2246822519u)
                  ^ (bpm_disp * 2654435761u) ^ ((uint32_t)set.grv.seq_len * 1597334677u);
    if (hsig != app->hdr_sig) {
        app->hdr_sig = hsig;
        draw_header(page, set.oct, drone_hold, set.ch, app->dirty);
    }

    if (page == PAGE_SEQ || page == PAGE_SEQ_ACT) {
        uint32_t scvsig = compute_seq_cv_sig(page);
        if (scvsig != app->seq_cv_sig) {
            app->seq_cv_sig = scvsig;
            if (page == PAGE_SEQ) draw_seq_canvas();
            else                  draw_seq_act_canvas();
        }
    } else {
        app->seq_cv_sig = ~0u;
        if (page == PAGE_BODY)      draw_body_canvas(&tel, &params, tel.rms, sec_meas_hz);
        else if (page == PAGE_ENV)  draw_adsr_canvas(peak_pa, tel.rms);
        else if (page == PAGE_LFO)  draw_lfo_canvas(base_pa, lfo_val, eff_lfo_depth, lfo_mod_depth, tel.rms);
        else if (page == PAGE_PHYS) draw_phys_canvas(&tel, &params, focus_rms, tel.rms);
        else if (page == PAGE_ARP)  draw_arp_canvas(tel.rms);
        else {
            /* both pipes selected (and both sounding voices): the other pipe's vessel sits behind the focused one */
            uint8_t both = (set.edit_target == EDIT_BOTH && set.voice_mode != VMODE_MONO) ? 1u : 0u;
            draw_bore_canvas(&tel, &params, focus_rms, tel.rms,
                             both ? ((fv_idx == 0u) ? &tel1 : &tel0) : NULL,
                             both ? ((fv_idx == 0u) ? &p1 : &p0) : NULL,
                             (fv_idx == 0u) ? tel1.rms : tel0.rms);
        }
    }

    if (page == PAGE_SEQ || page == PAGE_SEQ_ACT) {
        uint8_t has_notice = (ui_notice && (int32_t)(ui_notice_until - now) > 0) ? 1u : 0u;
        uint8_t s_disp = (seq_subpage == 0u && grv_step_follow && grv_clk.playing)
                       ? grv_clk.cur_step : grv_cursor;
        const AeroStep *ss0 = &set.grv.steps[0][s_disp];
        const AeroStep *ss1 = &set.grv.steps[1][s_disp];
        int32_t lk_cur = grv_find_lock(&set.grv, s_disp);
        uint32_t st_hash = ((uint32_t)ss0->note | ((uint32_t)ss0->velocity << 8) | ((uint32_t)ss0->flags << 16)) * 2246822519u
                         ^ (((uint32_t)ss1->note | ((uint32_t)ss1->velocity << 8) | ((uint32_t)ss1->flags << 16)) * 3266489917u)
                         ^ ((uint32_t)grv_selected_note[0] << 3)
                         ^ ((uint32_t)grv_selected_note[1] << 11);
        uint32_t ssig = (0x80000000u | ((uint32_t)seq_subpage << 2) | ((uint32_t)grv_writing << 6)
                      | ((uint32_t)grv_clk.playing << 7) | ((uint32_t)grv_clk.countdown << 8)
                      | ((uint32_t)has_notice << 14) | ((uint32_t)(lk_cur + 1) << 16)
                      | ((uint32_t)set.edit_target << 22) | ((uint32_t)grv_step_follow << 24))
                      ^ ((uint32_t)s_disp * 2654435761u)
                      ^ st_hash
                      ^ (has_notice ? (uint32_t)(uintptr_t)ui_notice : 0u);
        if (ssig != app->note_sig) {
            app->note_sig = ssig;
            draw_seq_strip(now);
        }
    } else {
        uint8_t has_notice = (ui_notice && (int32_t)(ui_notice_until - now) > 0) ? 1u : 0u;
        uint32_t m0_i    = (uint32_t)(tel0.meas_freq_hz + 0.5f);
        uint32_t m1_i    = (uint32_t)(tel1.meas_freq_hz + 0.5f);
        uint32_t t0_i    = (uint32_t)(p0.target_freq_hz + 0.5f);
        uint32_t t1_i    = (uint32_t)(p1.target_freq_hz + 0.5f);
        uint32_t pa0_d10 = (uint32_t)(p0.breath_pa * 10.0f + 0.5f);
        uint32_t pa1_d10 = (uint32_t)(p1.breath_pa * 10.0f + 0.5f);
        uint32_t drv0_c  = (uint32_t)(eff_drv0 * 100.0f + 0.5f);
        uint32_t drv1_c  = (uint32_t)(eff_drv1 * 100.0f + 0.5f);
        uint32_t nsig = (((uint32_t)n0) | ((uint32_t)n1 << 8)
                      | ((uint32_t)s0_on << 16) | ((uint32_t)s1_on << 17)
                      | ((uint32_t)set.edit_target << 18) | ((uint32_t)set.voice_mode << 20)
                      | ((uint32_t)has_notice << 22))
                      ^ (pa0_d10 * 2246822519u) ^ (pa1_d10 * 3266489917u)
                      ^ (drv0_c << 3) ^ (drv1_c << 13)
                      ^ ((m0_i ^ (m1_i << 11)) * 2654435761u)
                      ^ ((t0_i ^ (t1_i << 11)) * 1597334677u)
                      ^ (has_notice ? (uint32_t)(uintptr_t)ui_notice : 0u);
        if (nsig != app->note_sig) {
            app->note_sig = nsig;
            draw_note_strip(now,
                            n0, s0_on, p0.target_freq_hz, tel0.meas_freq_hz, p0.breath_pa, eff_drv0,
                            n1, s1_on, p1.target_freq_hz, tel1.meas_freq_hz, p1.breath_pa, eff_drv1);
        }
    }

    uint8_t kstep = (page == PAGE_SEQ && seq_subpage == 0u && grv_step_follow && grv_clk.playing)
                  ? grv_clk.cur_step : grv_cursor;
    const AeroStep *cst0 = &set.grv.steps[0][kstep];
    const AeroStep *cst1 = &set.grv.steps[1][kstep];
    uint32_t cst_hash = ((uint32_t)cst0->note | ((uint32_t)cst0->velocity << 8) | ((uint32_t)cst0->flags << 16)) * 2246822519u
                      ^ (((uint32_t)cst1->note | ((uint32_t)cst1->velocity << 8) | ((uint32_t)cst1->flags << 16)) * 3266489917u)
                      ^ ((uint32_t)grv_selected_note[0] << 7) ^ ((uint32_t)grv_selected_note[1] << 15);
    int32_t clk_idx = grv_find_lock(&set.grv, grv_cursor);
    uint32_t lk_hash = (clk_idx >= 0)
                     ? ((((uint32_t)set.grv.locks[clk_idx].param + 1u) << 8)
                        | set.grv.locks[clk_idx].value
                        | ((uint32_t)set.grv.locks[clk_idx].voice << 16))
                     : 0u;
    const AeroPipePatch *kfp = &set.pipe[fv_idx];
    uint32_t ksig = page ^ (fv_idx << 28) ^ ((uint32_t)set.edit_target << 22) ^ ((uint32_t)set.voice_mode << 24)
                  ^ ((uint32_t)(kfp->aperture * 1000.0f) << 2)
                  ^ ((uint32_t)(kfp->window_mm * 100.0f) << 8)
                  ^ ((uint32_t)(kfp->wall_loss * 100.0f) << 14)
                  ^ ((uint32_t)((kfp->labium_offset + 4.0f) * 100.0f) << 20)
                  ^ ((uint32_t)(kfp->wall_thick_mm * 10.0f) << 4)
                  ^ ((uint32_t)(kfp->rad_mix * 100.0f) << 10)
                  ^ ((uint32_t)kfp->legato << 6) ^ ((uint32_t)kfp->vel_sens << 9)
                  ^ ((uint32_t)(int32_t)(kfp->semi_ofs + 32) << 12)
                  ^ ((uint32_t)(int32_t)(kfp->cent_ofs + 64) << 18)
                  ^ ((uint32_t)kfp->attack_ms << 16) ^ ((uint32_t)kfp->decay_ms << 7)
                  ^ ((uint32_t)kfp->sustain_pct << 19) ^ ((uint32_t)kfp->release_ms << 24)
                  ^ ((uint32_t)kfp->lfo_rate_d10 << 3) ^ ((uint32_t)kfp->lfo_depth_pct << 12)
                  ^ ((uint32_t)kfp->lfo_shape << 17) ^ ((uint32_t)kfp->lfo_delay_ms << 21)
                  ^ (((uint32_t)kfp->lfo_atk_ms ^ ((uint32_t)kfp->lfo_dec_ms << 12)) * 2246822519u)
                  ^ (((uint32_t)kfp->lfo_sus_pct | ((uint32_t)kfp->lfo_rel_ms << 8) | ((uint32_t)lfo_subpage << 24)) * 1597334677u)
                  ^ (((uint32_t)kfp->lfo_dest | ((uint32_t)kfp->env_dest << 8) | ((uint32_t)(int32_t)(kfp->env_mod_pct + 128) << 16)) * 3266489917u)
                  ^ ((uint32_t)set.ch << 5) ^ ((uint32_t)set.breath_mode << 11)
                  ^ ((uint32_t)set.vib_pct << 13) ^ ((uint32_t)set.stereo_pct * 3266489917u)
                  ^ ((uint32_t)glo_subpage << 23)
                  ^ ((uint32_t)body_subpage << 26)
                  ^ ((uint32_t)phys_subpage << 27)
                  ^ ((uint32_t)kfp->body_material * 2246822519u)
                  ^ ((uint32_t)kfp->body_mix_pct << 10)
                  ^ ((uint32_t)(kfp->formant_scale * 100.0f + 0.5f) << 5)
                  ^ ((uint32_t)(kfp->body_q_scale * 100.0f + 0.5f) << 14)
                  ^ ((uint32_t)kfp->turb_pct * 1597334677u)
                  ^ ((uint32_t)(kfp->flue_scale * 100.0f + 0.5f) << 3)
                  ^ ((uint32_t)(kfp->vortex_scale * 100.0f + 0.5f) << 9)
                  ^ ((uint32_t)(kfp->kh_gain * 100.0f + 0.5f) << 15)
                  ^ ((uint32_t)(kfp->bore_scale * 100.0f + 0.5f) << 21)
                  ^ ((uint32_t)(kfp->vc_ratio * 100.0f + 0.5f) << 7)
                  ^ ((uint32_t)(kfp->gas_rho * 100.0f + 0.5f) << 13)
                  ^ ((uint32_t)((int32_t)(kfp->air_temp_c + 20.5f)) << 19)
                  ^ ((((uint32_t)(kfp->bore_taper * 100.0f + 0.5f)) | ((uint32_t)kfp->hole_lattice_pct << 8)
                     | ((uint32_t)kfp->embouchure_pct << 16) | ((uint32_t)kfp->breath_warmth_pct << 24)) * 2246822519u)
                  ^ ((uint32_t)arp_subpage << 1) ^ ((uint32_t)seq_subpage << 15)
                  ^ ((uint32_t)set.grv.arp[0] << 18) ^ ((uint32_t)set.grv.arp[1] << 22)
                  ^ ((uint32_t)bpm_disp << 9) ^ ((uint32_t)set.grv.clock_mode << 25)
                  ^ ((uint32_t)set.grv.seq_len * 1597334677u) ^ ((uint32_t)set.grv.seq_swing << 12)
                  ^ ((uint32_t)set.grv.metronome << 28) ^ ((uint32_t)set.grv.count_in << 29)
                  ^ ((uint32_t)set.grv.seq_midi_out << 30)
                  ^ ((uint32_t)grv_cursor * 2246822519u)
                  ^ ((page == PAGE_SEQ && grv_step_follow && grv_clk.playing) ? ((uint32_t)grv_clk.cur_step * 3266489917u) : 0u)
                  ^ ((uint32_t)grv_step_follow << 31)
                  ^ cst_hash
                  ^ (lk_hash * 2654435761u)
                  ^ ((page == PAGE_GLO) ? last_audio_us : 0u);
    if (ksig != app->knob_sig) {
        app->knob_sig = ksig;
        draw_knobs(page, last_audio_us);
    }
    idle_ok = 0u;
}

/* ---- Main loop (Core 0) */
static void app_main(void) {
    static AeroAppState app;
    memset(&app, 0, sizeof app);
    memset(app.panel_key_note, 0xFF, sizeof app.panel_key_note);
    app.page          = PAGE_BORE;
    app.splash_active = 1u;
    app.hdr_sig       = ~0u;
    app.note_sig      = ~0u;
    app.knob_sig      = ~0u;
    app.seq_cv_sig    = ~0u;

    settings_init_from_flash();
    scenes_probe();
    grv_init(&set.grv);
    app_init_voices();

    /* Subtle octave key landmark glow (F3, C4, F4, C5, F5) */
    fm1_led_key_glow(KEY_LED(0), 1);
    fm1_led_key_glow(KEY_LED(7), 1);
    fm1_led_key_glow(KEY_LED(12), 1);
    fm1_led_key_glow(KEY_LED(19), 1);
    fm1_led_key_glow(KEY_LED(24), 1);

    lcd_fill(0, 0, 240, 240, C_BG);
    app.t_boot   = fm1_ms;
    app.t_active = app.t_boot;
    idle_ok = 1u;
    draw_splash_screen(0.15f);
    idle_ok = 0u;

    for (;;) {
        uint32_t down = 0u, b = 0u, cur_btns = 0u, keys = 0u;
        uint8_t param_mask = 0u, preset_load_mask = 0u;
        int32_t base = 0;

        drain_midi_out();
        platform_poll();
        uint32_t now = fm1_ms;

        handle_panel_buttons_and_keys(&app, now, &down, &b, &cur_btns, &keys, &base);
        handle_panel_encoders(&app, now, &param_mask, &preset_load_mask);

        /* Poll MIDI (USB + TRS) & drain queued USB-MIDI out */
        midi_ch = set.ch;
        midi_poll(0);
        drain_midi_out();
        if (midi_grv_dirty) {
            midi_grv_dirty = 0u;
            app.dirty = 1u; app.t_change = now; app.ui_dirty = 1u;
        }

        if (preset_pending < NPRESET) {
            uint8_t pmask = pipe_edit_mask();
            fm1_irq_off();
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((pmask >> v) & 1u) select_preset_for_pipe(v, preset_pending);
            }
            ui_geom_dirty |= pmask;
            preset_pending = 0xFFu;
            fm1_irq_on();
            preset_load_mask |= pmask;
            param_mask |= pmask;
            app.dirty = 1u; app.t_change = now; app.ui_dirty = 1u;
        }
        if (param_mask) {
            ui_geom_dirty |= param_mask;
            pipe_tweaked_mask |= (uint8_t)(param_mask & ~preset_load_mask);
        }
        cur_vol_q15 = midi_vol_q15();

        /* Dismiss boot splash immediately on any key, button, encoder, or MIDI note, or after 1400 ms */
        if (app.splash_active) {
            uint8_t any_gate = (vslot[0].gate || vslot[1].gate) ? 1u : 0u;
            if (down != 0u || b != 0u || any_gate != 0u || app.ui_dirty != 0u || (uint32_t)(now - app.t_boot) >= 1400u) {
                app.splash_active = 0u;
                lcd_fill(0, 0, 240, 240, C_BG);
                app.hdr_sig = ~0u;
                app.note_sig = ~0u;
                app.knob_sig = ~0u;
                app.seq_cv_sig = ~0u;
                app.ui_dirty = 1u;
            }
        }

        update_panel_leds(&app, now, base);
        refresh_ui_screen(&app, now);

        /* Auto-save dirty settings ONLY when completely silent & stopped (NOR erase stalls XIP ~45 ms) */
        uint8_t any_active = (grv_clk.playing || grv_arp_active() || drone_hold ||
                              note_cnt > 0u || keys != 0u || cur_btns != 0u ||
                              app.seq_down || app.arp_down ||
                              vslot[0].gate || vslot[1].gate || vslot[0].hold || vslot[1].hold ||
                              vslot[0].env_stage != ENV_IDLE || vslot[1].env_stage != ENV_IDLE ||
                              vslot[0].awake || vslot[1].awake || click_left > 0u || cc2_pa >= 0.05f) ? 1u : 0u;
        if (any_active) {
            app.t_active = now;
        } else if (app.dirty && !grv_writing && app.page != PAGE_SEQ_ACT &&
                   (uint32_t)(now - app.t_change) > 2000u && (uint32_t)(now - app.t_active) > 1500u) {
            (void)commit_settings_to_flash(now, 0u, &app.dirty, &app.ui_dirty, 0);
        }
    }
}
