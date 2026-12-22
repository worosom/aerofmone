/* SPDX-License-Identifier: GPL-3.0-only */
/* Pressure ADSR, LFO wave/delay, LFO ADSR & Dual Modulation Matrix UI canvases. */
#ifndef AERO_UI_MOD_H
#define AERO_UI_MOD_H

#include "aero_ui_bore.h"

static float smooth_seg_ms(uint16_t ms) {
    if (ms == 0u) return 0.0f;
    return (sqrtf_approx_ui((float)ms + 4.0f) - 2.0f) * 1.85f;
}

static void compute_adsr_seg_x(uint16_t dly_ms, uint16_t atk_ms, uint16_t dec_ms, uint16_t rel_ms,
                               int32_t gx0, int32_t gx1,
                               int32_t *x_a0, int32_t *x_a1, int32_t *x_d1, int32_t *x_s1) {
    int32_t total = gx1 - gx0; /* 204 px */
    float wd = smooth_seg_ms(dly_ms) * 0.85f;
    if (wd > 32.0f) wd = 32.0f + (wd - 32.0f) * 0.25f;
    float wa = smooth_seg_ms(atk_ms);
    float wc = smooth_seg_ms(dec_ms);
    float wr = smooth_seg_ms(rel_ms);
    float t_sum = wd + wa + wc + wr;
    float ws    = 18.0f + 0.22f * t_sum;
    float sum   = t_sum + ws;

    int32_t w_dly = (int32_t)((float)total * (wd / sum) + 0.5f);
    int32_t w_atk = (int32_t)((float)total * (wa / sum) + 0.5f);
    int32_t w_dec = (int32_t)((float)total * (wc / sum) + 0.5f);
    int32_t w_rel = (int32_t)((float)total * (wr / sum) + 0.5f);
    if (dly_ms > 0u && w_dly < 1) w_dly = 1;
    if (atk_ms > 0u && w_atk < 1) w_atk = 1;
    if (dec_ms > 0u && w_dec < 1) w_dec = 1;
    if (rel_ms > 0u && w_rel < 1) w_rel = 1;
    int32_t w_sus = total - w_dly - w_atk - w_dec - w_rel;
    if (w_sus < 24) w_sus = 24;

    *x_a0 = gx0 + w_dly;
    *x_a1 = *x_a0 + w_atk;
    *x_d1 = *x_a1 + w_dec;
    *x_s1 = *x_d1 + w_sus;
    if (*x_s1 > gx1) *x_s1 = gx1;
}

static float eval_adsr_px(int32_t x, int32_t x_a0, int32_t x_a1, int32_t x_d1,
                          int32_t x_s1, int32_t gx1, float sus_frac) {
    if (x < x_a0) return 0.0f;
    if (x < x_a1) {
        float u = (float)(x - x_a0) / (float)(x_a1 - x_a0);
        float inv = 1.0f - u;
        return 1.0f - inv * inv;
    }
    if (x == x_a1 && x_d1 > x_a1) return 1.0f;
    if (x < x_d1) {
        float u = (float)(x - x_a1) / (float)(x_d1 - x_a1);
        float inv = 1.0f - u;
        return sus_frac + (1.0f - sus_frac) * (inv * inv);
    }
    if (x <= x_s1) return sus_frac;
    if (gx1 <= x_s1) return 0.0f;
    float u = (float)(x - x_s1) / (float)(gx1 - x_s1);
    float inv = 1.0f - u;
    return sus_frac * (inv * inv);
}

static void draw_adsr_canvas(float peak_pa, float rms_disp) {
    char t1[40], num[16];
    uint32_t fv = focus_pipe_idx();
    const AeroPipePatch *fp = &set.pipe[fv];
    cv_begin(240u, 114u, C_BG);

    const int32_t gx0 = 12, gx1 = 216; /* 204 px width */
    const int32_t gy0 = 20, gy1 = 92;  /* 72 px height */
    const int32_t gh  = gy1 - gy0;

    float sus_frac = clampf_ui((float)fp->sustain_pct * 0.01f, 0.0f, 1.0f);
    int32_t y_sus  = gy1 - (int32_t)(sus_frac * (float)gh + 0.5f);

    int32_t x_a0, x_a1, x_d1, x_s1;
    compute_adsr_seg_x(0u, fp->attack_ms, fp->decay_ms, fp->release_ms,
                       gx0, gx1, &x_a0, &x_a1, &x_d1, &x_s1);
    int32_t w_atk = x_a1 - x_a0;
    int32_t w_dec = x_d1 - x_a1;
    int32_t w_sus = x_s1 - x_d1;
    int32_t w_rel = gx1  - x_s1;
    int32_t x_r1  = gx1;

    /* Subtle grid frame & Sustain reference line */
    cv_line(gx0, gy0, gx1, gy0, C_CARD);
    cv_line(gx0, gy1, gx1, gy1, C_BORDER);
    cv_line(gx0, gy0, gx0, gy1, C_BORDER);
    if (x_a1 > x_a0) cv_line(x_a1, gy0, x_a1, gy1, C_CARD);
    if (x_d1 > x_a1) cv_line(x_d1, gy0, x_d1, gy1, C_CARD);
    if (x_s1 < gx1)  cv_line(x_s1, gy0, x_s1, gy1, C_CARD);
    for (int32_t x = gx0; x <= gx1; x += 4) {
        cv_pset(x, y_sus, C_CYAN_DK);
    }

    /* Shaded fill + smooth curved segments (convex Attack, exponential Decay & Release) */
    uint16_t c_fill = RGB(12, 30, 44);
    int32_t prev_y = gy1;
    uint8_t lead_st = vslot[fv].env_stage;
    for (int32_t x = x_a0; x <= x_r1; x++) {
        float lvl   = eval_adsr_px(x, x_a0, x_a1, x_d1, x_s1, x_r1, sus_frac);
        uint16_t lc = C_CYAN;
        if (x < x_a1 || (x == x_a1 && x_d1 > x_a1)) {
            if (lead_st == ENV_ATK) lc = C_GREEN;
        } else if (x < x_d1) {
            if (lead_st == ENV_DEC) lc = C_GREEN;
        } else if (x <= x_s1) {
            lc = (lead_st == ENV_SUS) ? C_GREEN : C_AMBER;
        } else {
            if (lead_st == ENV_REL) lc = C_AMBER;
        }
        int32_t y = gy1 - (int32_t)(clampf_ui(lvl, 0.0f, 1.0f) * (float)gh + 0.5f);
        if (y < gy1) cv_rect(x, y, 1, gy1 - y, c_fill);
        if (x > x_a0) cv_line(x - 1, prev_y, x, y, lc);
        else if (y < gy1) cv_line(x, gy1, x, y, (lead_st == ENV_ATK) ? C_GREEN : C_CYAN);
        else cv_pset(x, y, lc);
        if (x == x_r1 && x_s1 == x_r1 && y < gy1) {
            cv_line(x, y, x, gy1, (lead_st == ENV_REL) ? C_AMBER : C_CYAN);
        }
        prev_y = y;
    }

    /* Breakpoint handles */
    int32_t y_pk = (w_atk > 0 || w_dec > 0) ? gy0 : y_sus;
    cv_rect(x_a0 - 1, gy1 - 1,   3, 3, C_CYAN);
    cv_rect(x_a1 - 1, y_pk - 1,  3, 3, C_WHITE);
    cv_rect(x_d1 - 1, y_sus - 1, 3, 3, C_AMBER);
    cv_rect(x_s1 - 1, y_sus - 1, 3, 3, C_AMBER);
    cv_rect(x_r1 - 1, gy1 - 1,   3, 3, C_CYAN);

    /* Live playhead dots tracking both voices' active breath stages */
    for (uint32_t v = 0u; v < NVOICES; v++) {
        uint8_t st = vslot[v].env_stage;
        if (st != ENV_IDLE) {
            int32_t px = x_a0;
            float lv    = clampf_ui(vslot[v].env_lvl, 0.0f, 1.0f);
            float v_sus = clampf_ui((float)set.pipe[v].sustain_pct * 0.01f, 0.0f, 1.0f);
            if (st == ENV_ATK) {
                float u = 1.0f - sqrtf_approx_ui(clampf_ui(1.0f - lv, 0.0f, 1.0f));
                px = x_a0 + (int32_t)(u * (float)w_atk + 0.5f);
            } else if (st == ENV_DEC) {
                float span = (1.0f - v_sus > 0.01f) ? (1.0f - v_sus) : 0.01f;
                float u = 1.0f - sqrtf_approx_ui(clampf_ui((lv - v_sus) / span, 0.0f, 1.0f));
                px = x_a1 + (int32_t)(u * (float)w_dec + 0.5f);
            } else if (st == ENV_SUS) {
                px = (x_d1 + x_s1) / 2 + ((v == 1u) ? 4 : -4);
            } else {
                float base = (vslot[v].env_rel_start > 0.01f) ? vslot[v].env_rel_start : 0.01f;
                float u = 1.0f - sqrtf_approx_ui(clampf_ui(lv / base, 0.0f, 1.0f));
                px = x_s1 + (int32_t)(u * (float)w_rel + 0.5f);
            }
            if (px < gx0) px = gx0;
            if (px > gx1) px = gx1;
            int32_t py = gy1 - (int32_t)(lv * (float)gh + 0.5f);
            uint16_t dc = (v == 0u) ? C_GREEN : C_CYAN;
            if (py < gy1) cv_line(px, py, px, gy1, dc);
            cv_rect(px - 2, py - 2, 5, 5, C_WHITE);
            cv_rect(px - 1, py - 1, 3, 3, dc);
        }
    }

    /* Title, Peak/Sustain Pa readout, and A D S R segment labels */
    cv_text(12, 4, &FONT_XS, "PRESSURE ADSR", C_CYAN);
    str_cpy(t1, "PK ", sizeof t1);
    fmt_f2(num, peak_pa, (peak_pa > 0.05f && peak_pa < 10.0f) ? 1 : 0, "PA  SUS ");
    str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
    float sus_pa = peak_pa * sus_frac;
    fmt_f2(num, sus_pa, (sus_pa > 0.05f && sus_pa < 10.0f) ? 1 : 0, "PA");
    str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
    cv_text_align(96, 4, 122, &FONT_XS, t1, C_SUB, 2);

    if (w_atk >= 8) cv_text_align(x_a0, 99, w_atk, &FONT_XS, "A", (lead_st == ENV_ATK) ? C_GREEN : C_SUB, 1);
    if (w_dec >= 8) cv_text_align(x_a1, 99, w_dec, &FONT_XS, "D", (lead_st == ENV_DEC) ? C_GREEN : C_SUB, 1);
    cv_text_align(x_d1, 99, w_sus, &FONT_XS, "S", (lead_st == ENV_SUS) ? C_GREEN : C_SUB, 1);
    if (w_rel >= 8) cv_text_align(x_s1, 99, w_rel, &FONT_XS, "R", (lead_st == ENV_REL) ? C_AMBER : C_SUB, 1);

    /* RMS meter bar */
    cv_rect(229, 14, 5, 80, C_CARD);
    int32_t meter_h = (int32_t)(clampf_ui(rms_disp * 2.5f, 0.0f, 1.0f) * 78.0f);
    if (meter_h > 0) {
        cv_rect(230, 93 - meter_h, 3, meter_h, (rms_disp > 0.35f) ? C_AMBER : C_GREEN);
    }

    cv_blit(0u, 15u);
}

static int32_t lfo_playhead_px(uint32_t v, int32_t gx0, int32_t x_a0, int32_t x_a1,
                               int32_t x_d1, int32_t x_s1, int32_t gx1) {
    uint8_t st = vslot[v].lfo_env_stage;
    float lv   = clampf_ui(vslot[v].lfo_env_lvl, 0.0f, 1.0f);
    const AeroPipePatch *vp = &set.pipe[v];
    float v_sus = clampf_ui((float)vp->lfo_sus_pct * 0.01f, 0.0f, 1.0f);
    int32_t px = gx0;
    if (st == LFO_ENV_DLY) {
        float dmax = (vp->lfo_delay_ms > 0u) ? (float)vp->lfo_delay_ms : 1.0f;
        float u = clampf_ui(vslot[v].lfo_dly_ms / dmax, 0.0f, 1.0f);
        px = gx0 + (int32_t)(u * (float)(x_a0 - gx0) + 0.5f);
    } else if (st == LFO_ENV_ATK) {
        float u = 1.0f - sqrtf_approx_ui(clampf_ui(1.0f - lv, 0.0f, 1.0f));
        px = x_a0 + (int32_t)(u * (float)(x_a1 - x_a0) + 0.5f);
    } else if (st == LFO_ENV_DEC) {
        float span = (1.0f - v_sus > 0.01f) ? (1.0f - v_sus) : 0.01f;
        float u = 1.0f - sqrtf_approx_ui(clampf_ui((lv - v_sus) / span, 0.0f, 1.0f));
        px = x_a1 + (int32_t)(u * (float)(x_d1 - x_a1) + 0.5f);
    } else if (st == LFO_ENV_SUS) {
        px = (x_d1 + x_s1) / 2 + ((v == 1u) ? 4 : -4);
    } else if (st == LFO_ENV_REL) {
        float base = (vslot[v].lfo_rel_start > 0.01f) ? vslot[v].lfo_rel_start : 0.01f;
        float u = 1.0f - sqrtf_approx_ui(clampf_ui(lv / base, 0.0f, 1.0f));
        px = x_s1 + (int32_t)(u * (float)(gx1 - x_s1) + 0.5f);
    }
    if (px < gx0) px = gx0;
    if (px > gx1) px = gx1;
    return px;
}

static void fmt_mod_dest_live(char *out, uint8_t dest, uint32_t fv) {
    const AeroParams *p = &vslot[fv].params;
    if (dest == MOD_DEST_OFF) {
        str_cpy(out, "OFF", 16u);
    } else if (dest == MOD_DEST_PRESSURE) {
        fmt_f2(out, p->breath_pa, (p->breath_pa > 0.05f && p->breath_pa < 10.0f) ? 1 : 0, "PA");
    } else if (dest == MOD_DEST_OPENING) {
        if (p->aperture_ratio <= 0.0005f) str_cpy(out, "CLOSED", 16u);
        else fmt_f2(out, p->aperture_ratio, (p->aperture_ratio < 0.10f) ? 3 : 2, "");
    } else if (dest == MOD_DEST_WINDOW) {
        fmt_f2(out, p->window_mm / ((p->ref_window_mm > 0.5f) ? p->ref_window_mm : p->window_mm), 2, "X");
    } else if (dest == MOD_DEST_BORE_D) {
        fmt_f2(out, p->bore_scale, 2, "X");
    } else if (dest == MOD_DEST_VOICING) {
        if (p->labium_offset > 0.005f) {
            out[0] = '+';
            fmt_f2(out + 1, p->labium_offset, 2, "");
        } else {
            fmt_f2(out, p->labium_offset, 2, "");
        }
    } else if (dest == MOD_DEST_PITCH) {
        float ms = vslot[fv].mod_pitch_semi;
        if (ms > 0.05f) {
            out[0] = '+';
            fmt_f2(out + 1, ms, 1, "ST");
        } else {
            fmt_f2(out, ms, 1, "ST");
        }
    } else if (dest == MOD_DEST_FORMANT) {
        fmt_int(out, (int32_t)(p->formant_scale * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else if (dest == MOD_DEST_BODY_Q) {
        fmt_f2(out, p->body_q_scale, 2, "X");
    } else if (dest == MOD_DEST_BODY_MIX) {
        fmt_int(out, (int32_t)(p->body_mix * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else if (dest == MOD_DEST_WALL_THK) {
        fmt_f2(out, p->wall_thick_mm, 1, "MM");
    } else if (dest == MOD_DEST_MIC_POS) {
        fmt_int(out, (int32_t)(p->rad_mix * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else if (dest == MOD_DEST_TURB) {
        fmt_int(out, (int32_t)(p->turb_scale * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else if (dest == MOD_DEST_FLUE) {
        fmt_f2(out, p->flue_scale, 2, "X");
    } else if (dest == MOD_DEST_VORTEX) {
        fmt_f2(out, p->vortex_scale, 2, "X");
    } else if (dest == MOD_DEST_KH_GAIN) {
        fmt_f2(out, p->kh_gain, 2, "X");
    } else if (dest == MOD_DEST_DAMPING) {
        fmt_f2(out, p->wall_loss, 2, "");
    } else if (dest == MOD_DEST_JET_CONV) {
        fmt_f2(out, p->vc_ratio, 2, "");
    } else if (dest == MOD_DEST_TAPER) {
        fmt_f2(out, p->bore_taper, 2, "X");
    } else if (dest == MOD_DEST_TONEHOLE) {
        fmt_int(out, (int32_t)(p->hole_lattice * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else if (dest == MOD_DEST_EMBOUCH) {
        fmt_int(out, (int32_t)(p->embouchure * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else if (dest == MOD_DEST_LFO_FREQ) {
        fmt_f2(out, vslot[fv].eff_lfo_rate_hz, 1, "HZ");
    } else if (dest == MOD_DEST_LFO_DPTH) {
        float dp_live = (vslot[fv].lfo_env_stage != LFO_ENV_IDLE) ? vslot[fv].lfo_mod_depth : vslot[fv].eff_lfo_depth;
        fmt_int(out, (int32_t)(dp_live * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    } else {
        static const char *const SH_FULL[NLFO_SHAPE]      = {"SINE", "TRI", "SAW", "SQR", "RND"};
        static const char *const SH_MORPH[NLFO_SHAPE - 1] = {"SIN>TRI", "TRI>SAW", "SAW>SQR", "SQR>RND"};
        float sp   = clampf_ui(vslot[fv].eff_lfo_shape, 0.0f, (float)(NLFO_SHAPE - 1));
        uint8_t s0 = (uint8_t)sp;
        float fr   = sp - (float)s0;
        if (s0 >= (uint8_t)(NLFO_SHAPE - 1)) str_cpy(out, SH_FULL[NLFO_SHAPE - 1], 16u);
        else if (fr < 0.15f)                 str_cpy(out, SH_FULL[s0], 16u);
        else if (fr > 0.85f)                 str_cpy(out, SH_FULL[s0 + 1u], 16u);
        else                                 str_cpy(out, SH_MORPH[s0], 16u);
    }
}

static void draw_lfo_canvas(float base_pa, float lfo_val, float eff_depth, float lfo_mod_depth, float rms_disp) {
    static const float RND_PREVIEW[8] = {0.65f, -0.80f, 0.35f, -0.45f, 0.90f, -0.60f, 0.20f, -0.85f};
    char t0[24], t1[40], num[16];
    uint32_t fv = focus_pipe_idx();
    const AeroPipePatch *fp = &set.pipe[fv];
    uint8_t ld = (fp->lfo_dest < MOD_DEST_COUNT) ? fp->lfo_dest : MOD_DEST_PRESSURE;
    uint8_t ed = (fp->env_dest < MOD_DEST_COUNT) ? fp->env_dest : MOD_DEST_OFF;
    cv_begin(240u, 114u, C_BG);

    const int32_t gx0 = 12, gx1 = 216; /* 204 px width */
    float depth    = clampf_ui(eff_depth, 0.0f, 1.0f);
    float base_d   = (float)fp->lfo_depth_pct * 0.01f;
    float env_amt  = (float)fp->env_mod_pct * 0.01f;
    float rate_hz  = (float)fp->lfo_rate_d10 * 0.1f;
    float show_hz  = (vslot[fv].lfo_env_stage != LFO_ENV_IDLE) ? vslot[fv].eff_lfo_rate_hz : rate_hz;
    float sus_frac = clampf_ui((float)fp->lfo_sus_pct * 0.01f, 0.0f, 1.0f);
    int32_t x_a0, x_a1, x_d1, x_s1;
    compute_adsr_seg_x(fp->lfo_delay_ms, fp->lfo_atk_ms, fp->lfo_dec_ms, fp->lfo_rel_ms,
                       gx0, gx1, &x_a0, &x_a1, &x_d1, &x_s1);

    /* Wavelength depends strictly on rate_hz (>= 4.6 cycles across 204 px so >= 1 cycle fits in Sustain) */
    float n_cyc   = clampf_ui(4.6f + rate_hz * 0.14f, 4.6f, 7.6f);
    float cyc_inv = n_cyc * (1.0f / 204.0f);

    if (lfo_subpage == 0u) {
        /* 1/3 WAVE & DELAY: Bipolar LFO wave shaped by full Delay + ADSR envelope */
        const int32_t gy0 = 16, gy1 = 90;
        const int32_t y_mid  = (gy0 + gy1) / 2;
        const int32_t half_h = (gy1 - gy0) / 2;
        uint8_t muted = (depth < 0.005f || ld == MOD_DEST_OFF) ? 1u : 0u;
        float pk_patch_d = (ed == MOD_DEST_LFO_DPTH && env_amt > 0.0f) ? clampf_ui(base_d + env_amt, 0.0f, 1.0f) : base_d;
        float mw_est     = (depth > pk_patch_d) ? (depth - pk_patch_d) : 0.0f;

        cv_line(gx0, gy0, gx1, gy0, C_CARD);
        cv_line(gx0, gy1, gx1, gy1, C_BORDER);
        cv_line(gx0, gy0, gx0, gy1, C_BORDER);
        if (x_a0 > gx0)  cv_line(x_a0, gy0, x_a0, gy1, C_CARD);
        if (x_a1 > x_a0) cv_line(x_a1, gy0, x_a1, gy1, C_CARD);
        if (x_d1 > x_a1) cv_line(x_d1, gy0, x_d1, gy1, C_CARD);
        if (x_s1 < gx1)  cv_line(x_s1, gy0, x_s1, gy1, C_CARD);
        for (int32_t x = gx0; x <= gx1; x += 4) {
            cv_pset(x, y_mid, C_BORDER);
        }

        uint16_t c_fill = muted ? RGB(9, 17, 25) : RGB(12, 30, 44);
        uint16_t c_wave = muted ? C_BORDER : C_CYAN;
        uint16_t c_rail = muted ? C_WALL   : C_CYAN_DK;
        int32_t prev_y  = y_mid;
        float ph_acc    = (float)(gx0 - x_a0) * cyc_inv;
        float ph_d1     = (float)(x_d1 - x_a0) * cyc_inv;
        float cyc_sus   = cyc_inv;
        for (int32_t x = gx0; x <= gx1; x++) {
            float env_f = eval_adsr_px(x, x_a0, x_a1, x_d1, x_s1, gx1, sus_frac);
            float loc_cyc = cyc_inv;
            if (ed == MOD_DEST_LFO_FREQ && fp->env_mod_pct != 0) {
                float loc_hz = eval_lfo_rate_hz(rate_hz, env_amt * env_f);
                loc_cyc = clampf_ui(4.6f + loc_hz * 0.14f, 3.0f, 11.5f) * (1.0f / 204.0f);
            }
            float ph = ph_acc;
            if (x == x_d1) {
                ph_d1   = ph;
                cyc_sus = loc_cyc;
            }
            ph_acc += loc_cyc;

            float amp_x;
            if (muted) {
                amp_x = 0.44f * env_f;
            } else if (ed == MOD_DEST_LFO_DPTH) {
                amp_x = clampf_ui(base_d + env_amt * env_f + mw_est, 0.0f, 1.0f);
            } else {
                amp_x = depth * env_f;
            }

            float loc_shape = (ed == MOD_DEST_LFO_WAVE)
                            ? clampf_ui((float)fp->lfo_shape + env_amt * env_f * 4.0f, 0.0f, (float)(NLFO_SHAPE - 1))
                            : (float)fp->lfo_shape;
            float ph_eval = ph;
            if (ld == MOD_DEST_LFO_FREQ && !muted) {
                ph_eval += 0.14f * amp_x * eval_lfo_wave(LFO_SINE, ph - 0.25f, 0.0f);
            }
            int32_t r_idx = ((int32_t)((ph + 16.0f) * 2.0f)) & 7;
            float w = eval_lfo_wave_morph(loc_shape, ph_eval, RND_PREVIEW[r_idx]);
            if (ld == MOD_DEST_LFO_DPTH && !muted) {
                w = clampf_ui(w * (1.0f + 0.85f * amp_x * w), -1.0f, 1.0f);
            }
            float mod = amp_x * w;
            int32_t y = y_mid - (int32_t)(mod * (float)half_h + (mod >= 0.0f ? 0.5f : -0.5f));

            if (y < y_mid) cv_rect(x, y, 1, y_mid - y, c_fill);
            else if (y > y_mid) cv_rect(x, y_mid + 1, 1, y - y_mid, c_fill);

            if ((x & 1) == 0 && amp_x > 0.005f) {
                int32_t r_hi = y_mid - (int32_t)(amp_x * (float)half_h + 0.5f);
                int32_t r_lo = y_mid + (int32_t)(amp_x * (float)half_h + 0.5f);
                cv_pset(x, r_hi, c_rail);
                cv_pset(x, r_lo, c_rail);
            }

            if (x > gx0) cv_line(x - 1, prev_y, x, y, c_wave);
            else cv_pset(x, y, c_wave);
            prev_y = y;
        }

        if (ld == MOD_DEST_OFF) {
            cv_text_align(gx1 - 54, gy0 + 3, 52, &FONT_XS, "DEST OFF", C_SUB, 2);
        } else if (depth < 0.005f) {
            cv_text_align(gx1 - 54, gy0 + 3, 52, &FONT_XS, "0% DEPTH", C_SUB, 2);
        } else {
            cv_text_align(gx1 - 58, gy0 + 3, 56, &FONT_XS,
                          (show_hz >= 12.0f) ? "FRULLATO" : "VIBRATO", C_SUB, 2);
        }

        if (vslot[fv].lfo_env_stage != LFO_ENV_IDLE && !muted) {
            int32_t px;
            if (vslot[fv].lfo_env_stage == LFO_ENV_SUS) {
                float ph_fr = ph_d1 - (float)(int32_t)ph_d1;
                if (ph_fr < 0.0f) ph_fr += 1.0f;
                float d_ph  = clampf_ui(vslot[fv].lfo_phase, 0.0f, 0.999f) - ph_fr;
                if (d_ph < 0.0f) d_ph += 1.0f;
                px = x_d1 + (int32_t)(d_ph / (cyc_sus > 1.0e-4f ? cyc_sus : cyc_inv) + 0.5f);
                if (px > x_s1) px = x_s1;
            } else {
                px = lfo_playhead_px(fv, gx0, x_a0, x_a1, x_d1, x_s1, gx1);
            }
            float cur_mod = clampf_ui(lfo_mod_depth * lfo_val, -1.0f, 1.0f);
            int32_t py = y_mid - (int32_t)(cur_mod * (float)half_h);
            int32_t y0 = (py < y_mid) ? py : y_mid;
            int32_t yh = (py < y_mid) ? (y_mid - py) : (py - y_mid);
            uint16_t dc = (fv == 0u) ? C_GREEN : C_CYAN;
            if (yh > 0) cv_rect(px, y0, 1, yh, dc);
            cv_rect(px - 2, py - 2, 5, 5, C_WHITE);
            cv_rect(px - 1, py - 1, 3, 3, dc);
        }

        str_cpy(t0, "LFO > ", sizeof t0);
        str_cpy(t0 + str_len(t0), MOD_DEST_NAMES[ld], sizeof t0 - str_len(t0));
        cv_text(6, 3, &FONT_XS, t0, (ld == MOD_DEST_OFF) ? C_SUB : C_CYAN);

        if (ld == MOD_DEST_PRESSURE) {
            str_cpy(t1, "+/-", sizeof t1);
            float swing_pa = base_pa * lfo_mod_depth;
            fmt_f2(num, swing_pa, (swing_pa > 0.05f && swing_pa < 10.0f) ? 1 : 0, "PA  ");
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
        } else if (ld == MOD_DEST_OFF) {
            str_cpy(t1, "OFF  ", sizeof t1);
        } else {
            float d_show = (vslot[fv].lfo_env_stage != LFO_ENV_IDLE) ? lfo_mod_depth : depth;
            str_cpy(t1, "+/-", sizeof t1);
            fmt_int(num, (int32_t)(d_show * 100.0f + 0.5f));
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), "%  ", sizeof t1 - str_len(t1));
        }
        fmt_f2(num, show_hz, 1, "HZ");
        str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
        cv_text_align(96, 3, 128, &FONT_XS, t1, C_SUB, 2);

        cv_text(6, 101, &FONT_XS, "1/3 WAVE & DELAY", C_CYAN);
        cv_text_align(120, 101, 114, &FONT_XS, "LFO:PAGE  SEL:PIPE", C_SUB, 2);
    } else if (lfo_subpage == 1u) {
        /* 2/3 LFO ADSR: Unipolar [0..1] LFO envelope curve + dual-voice live playhead dots */
        const int32_t gy0 = 16, gy1 = 84;
        const int32_t gh  = gy1 - gy0;
        int32_t y_sus = gy1 - (int32_t)(sus_frac * (float)gh + 0.5f);
        uint8_t lead_st = vslot[fv].lfo_env_stage;

        cv_line(gx0, gy0, gx1, gy0, C_CARD);
        cv_line(gx0, gy1, gx1, gy1, C_BORDER);
        cv_line(gx0, gy0, gx0, gy1, C_BORDER);
        if (x_a0 > gx0)  cv_line(x_a0, gy0, x_a0, gy1, C_CARD);
        if (x_a1 > x_a0) cv_line(x_a1, gy0, x_a1, gy1, C_CARD);
        if (x_d1 > x_a1) cv_line(x_d1, gy0, x_d1, gy1, C_CARD);
        if (x_s1 < gx1)  cv_line(x_s1, gy0, x_s1, gy1, C_CARD);
        for (int32_t x = gx0; x <= gx1; x += 4) {
            cv_pset(x, y_sus, C_CYAN_DK);
        }

        uint16_t c_fill      = RGB(36, 26, 10);
        uint16_t c_fill_wave = RGB(22, 16, 8);
        int32_t prev_y = gy1;
        float ph_acc = (float)(gx0 - x_a0) * cyc_inv;
        for (int32_t x = gx0; x <= gx1; x++) {
            float lvl = eval_adsr_px(x, x_a0, x_a1, x_d1, x_s1, gx1, sus_frac);
            float loc_cyc = cyc_inv;
            if (ed == MOD_DEST_LFO_FREQ && fp->env_mod_pct != 0) {
                float loc_hz = eval_lfo_rate_hz(rate_hz, env_amt * lvl);
                loc_cyc = clampf_ui(4.6f + loc_hz * 0.14f, 3.0f, 11.5f) * (1.0f / 204.0f);
            }
            float ph = ph_acc;
            ph_acc += loc_cyc;
            uint16_t lc = C_AMBER;
            if (x < x_a0) {
                lc = (lead_st == LFO_ENV_DLY) ? C_GREEN : C_SUB;
            } else if (x < x_a1 || (x == x_a1 && x_d1 > x_a1)) {
                lc = (lead_st == LFO_ENV_ATK) ? C_GREEN : C_CYAN;
            } else if (x < x_d1) {
                lc = (lead_st == LFO_ENV_DEC) ? C_GREEN : C_CYAN;
            } else if (x <= x_s1) {
                lc = (lead_st == LFO_ENV_SUS) ? C_GREEN : C_AMBER;
            } else {
                lc = (lead_st == LFO_ENV_REL) ? C_WHITE : C_AMBER;
            }
            int32_t y = gy1 - (int32_t)(clampf_ui(lvl, 0.0f, 1.0f) * (float)gh + 0.5f);
            if (y < gy1) {
                float loc_shape = (ed == MOD_DEST_LFO_WAVE)
                                ? clampf_ui((float)fp->lfo_shape + env_amt * lvl * 4.0f, 0.0f, (float)(NLFO_SHAPE - 1))
                                : (float)fp->lfo_shape;
                int32_t r_idx = ((int32_t)((ph + 16.0f) * 2.0f)) & 7;
                float w = 0.5f + 0.5f * eval_lfo_wave_morph(loc_shape, ph, RND_PREVIEW[r_idx]);
                int32_t y_rip = gy1 - (int32_t)(clampf_ui(lvl * w, 0.0f, 1.0f) * (float)gh + 0.5f);
                cv_rect(x, y, 1, gy1 - y, c_fill_wave);
                if (y_rip < gy1) cv_rect(x, y_rip, 1, gy1 - y_rip, c_fill);
            }
            if (x > gx0) cv_line(x - 1, prev_y, x, y, lc);
            else if (x_a0 == gx0 && y < gy1) cv_line(x, gy1, x, y, (lead_st == LFO_ENV_ATK) ? C_GREEN : C_CYAN);
            else cv_pset(x, y, lc);
            if (x == gx1 && x_s1 == gx1 && y < gy1) {
                cv_line(x, y, x, gy1, (lead_st == LFO_ENV_REL) ? C_WHITE : C_AMBER);
            }
            prev_y = y;
        }

        /* Breakpoint handles */
        int32_t y_pk = (x_a1 > x_a0 || x_d1 > x_a1) ? gy0 : y_sus;
        if (x_a0 > gx0) cv_rect(gx0 - 1, gy1 - 1, 3, 3, C_SUB);
        cv_rect(x_a0 - 1, gy1 - 1,  3, 3, C_CYAN);
        cv_rect(x_a1 - 1, y_pk - 1, 3, 3, C_WHITE);
        cv_rect(x_d1 - 1, y_sus - 1, 3, 3, C_AMBER);
        cv_rect(x_s1 - 1, y_sus - 1, 3, 3, C_AMBER);
        cv_rect(gx1 - 1,  gy1 - 1,  3, 3, C_CYAN);

        /* Live dual-voice playhead dots */
        for (uint32_t v = 0u; v < NVOICES; v++) {
            if (vslot[v].lfo_env_stage != LFO_ENV_IDLE) {
                int32_t px = lfo_playhead_px(v, gx0, x_a0, x_a1, x_d1, x_s1, gx1);
                float lv   = clampf_ui(vslot[v].lfo_env_lvl, 0.0f, 1.0f);
                int32_t py = gy1 - (int32_t)(lv * (float)gh + 0.5f);
                uint16_t dc = (v == 0u) ? C_GREEN : C_CYAN;
                if (py < gy1) cv_line(px, py, px, gy1, dc);
                cv_rect(px - 2, py - 2, 5, 5, C_WHITE);
                cv_rect(px - 1, py - 1, 3, 3, dc);
            }
        }

        /* Segment labels above footer */
        if (x_a0 - gx0 >= 14) {
            cv_text_align(gx0, 89, x_a0 - gx0, &FONT_XS, "DL", (lead_st == LFO_ENV_DLY) ? C_GREEN : C_SUB, 1);
        }
        if (x_a1 - x_a0 >= 8) {
            cv_text_align(x_a0, 89, x_a1 - x_a0, &FONT_XS, "A", (lead_st == LFO_ENV_ATK) ? C_GREEN : C_SUB, 1);
        }
        if (x_d1 - x_a1 >= 8) {
            cv_text_align(x_a1, 89, x_d1 - x_a1, &FONT_XS, "D", (lead_st == LFO_ENV_DEC) ? C_GREEN : C_SUB, 1);
        }
        cv_text_align(x_d1, 89, x_s1 - x_d1, &FONT_XS, "S", (lead_st == LFO_ENV_SUS) ? C_GREEN : C_SUB, 1);
        if (gx1 - x_s1 >= 8) {
            cv_text_align(x_s1, 89, gx1 - x_s1, &FONT_XS, "R", (lead_st == LFO_ENV_REL) ? C_AMBER : C_SUB, 1);
        }

        if (ed != MOD_DEST_OFF) {
            str_cpy(t0, "ADSR > ", sizeof t0);
            str_cpy(t0 + str_len(t0), MOD_DEST_NAMES[ed], sizeof t0 - str_len(t0));
            cv_text(6, 3, &FONT_XS, t0, C_AMBER);
        } else {
            cv_text(6, 3, &FONT_XS, "LFO ADSR", C_AMBER);
        }
        float ref_pa = (base_pa > vslot[fv].peak_pa) ? base_pa : vslot[fv].peak_pa;
        if (ed != MOD_DEST_OFF) {
            str_cpy(t1, "AMT ", sizeof t1);
            if (fp->env_mod_pct > 0) {
                t1[str_len(t1) + 1u] = 0;
                t1[str_len(t1)]      = '+';
            }
            fmt_int(num, (int32_t)fp->env_mod_pct);
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), "%  S ", sizeof t1 - str_len(t1));
            fmt_int(num, (int32_t)fp->lfo_sus_pct);
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), "%", sizeof t1 - str_len(t1));
        } else if (ld == MOD_DEST_PRESSURE && ref_pa > 0.05f && depth > 0.005f) {
            float pk_sw  = ref_pa * depth;
            float sus_sw = pk_sw * sus_frac;
            str_cpy(t1, "PK ", sizeof t1);
            fmt_f2(num, pk_sw, (pk_sw < 10.0f) ? 1 : 0, "PA  SUS ");
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            fmt_f2(num, sus_sw, (sus_sw > 0.05f && sus_sw < 10.0f) ? 1 : 0, "PA");
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
        } else {
            str_cpy(t1, "DP ", sizeof t1);
            fmt_int(num, (int32_t)(depth * 100.0f + 0.5f));
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), "%  SUS ", sizeof t1 - str_len(t1));
            fmt_int(num, (int32_t)fp->lfo_sus_pct);
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), "%", sizeof t1 - str_len(t1));
        }
        cv_text_align(98, 3, 126, &FONT_XS, t1, C_SUB, 2);

        cv_text(6, 101, &FONT_XS, "2/3 LFO ADSR", C_AMBER);
        cv_text_align(120, 101, 114, &FONT_XS, "LFO:PAGE  SEL:PIPE", C_SUB, 2);
    } else {
        /* 3/3 MOD ROUTING: Dual modulation matrix (Bus A: LFO*ADSR, Bus B: direct ADSR ENV) */
        static const char *const ST_NM[6] = {"IDLE", "DLY", "ATK", "DEC", "SUS", "REL"};
        const int32_t b_mid = 115;
        uint8_t st_idx  = (vslot[fv].lfo_env_stage < 6u) ? vslot[fv].lfo_env_stage : 0u;
        uint8_t env_act = (st_idx != LFO_ENV_IDLE) ? 1u : 0u;
        uint8_t lfo_on  = (ld != MOD_DEST_OFF && depth > 0.005f) ? 1u : 0u;
        uint8_t env_on  = (ed != MOD_DEST_OFF && fp->env_mod_pct != 0) ? 1u : 0u;

        cv_text(6, 3, &FONT_XS, "MOD MATRIX", C_GREEN);
        if (env_act) {
            str_cpy(t1, "ENV ", sizeof t1);
            str_cpy(t1 + str_len(t1), ST_NM[st_idx], sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), " ", sizeof t1 - str_len(t1));
            fmt_int(num, (int32_t)(clampf_ui(vslot[fv].lfo_env_lvl, 0.0f, 1.0f) * 100.0f + 0.5f));
            str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
            str_cpy(t1 + str_len(t1), "%", sizeof t1 - str_len(t1));
            cv_text_align(92, 3, 132, &FONT_XS, t1, C_AMBER, 2);
        } else {
            cv_text_align(92, 3, 132, &FONT_XS, "DUAL LFO + ADSR", C_SUB, 2);
        }

        /* Card 1: LFO * ADSR -> Destination */
        cv_rect(10, 14, 212, 39, C_CARD);
        cv_rect(10, 14, 2,   39, lfo_on ? C_CYAN : C_BORDER);
        str_cpy(t0, "LFO*ADSR > ", sizeof t0);
        str_cpy(t0 + str_len(t0), MOD_DEST_NAMES[ld], sizeof t0 - str_len(t0));
        cv_text(16, 18, &FONT_XS, t0, (ld != MOD_DEST_OFF) ? C_CYAN : C_SUB);
        if (ld == MOD_DEST_OFF) {
            cv_text_align(132, 18, 84, &FONT_XS, "OFF", C_SUB, 2);
        } else if (!lfo_on) {
            cv_text_align(132, 18, 84, &FONT_XS, "0% DEPTH", C_SUB, 2);
        } else {
            fmt_mod_dest_live(num, ld, fv);
            cv_text_align(132, 18, 84, &FONT_XS, num, env_act ? C_WHITE : C_CYAN, 2);
        }

        cv_rect(16, 34, 199, 12, C_BG);
        cv_line(16, 34, 214, 34, C_WALL);
        cv_line(16, 45, 214, 45, C_WALL);
        cv_line(16, 34, 16,  45, C_WALL);
        cv_line(214, 34, 214, 45, C_WALL);
        cv_pset(b_mid - 49, 35, C_WALL); cv_pset(b_mid - 49, 44, C_WALL);
        cv_pset(b_mid + 49, 35, C_WALL); cv_pset(b_mid + 49, 44, C_WALL);
        if (lfo_on) {
            int32_t span = (int32_t)(depth * 98.0f + 0.5f);
            if (span > 0) {
                cv_rect(b_mid - span, 36, 2 * span + 1, 8, RGB(10, 26, 38));
                cv_line(b_mid - span, 35, b_mid - span, 44, C_CYAN_DK);
                cv_line(b_mid + span, 35, b_mid + span, 44, C_CYAN_DK);
            }
            if (env_act) {
                int32_t span_e = (int32_t)(clampf_ui(lfo_mod_depth, 0.0f, 1.0f) * 98.0f + 0.5f);
                if (span_e > 0) {
                    cv_line(b_mid - span_e, 36, b_mid - span_e, 43, C_AMBER);
                    cv_line(b_mid + span_e, 36, b_mid + span_e, 43, C_AMBER);
                }
            }
            float sl   = clampf_ui(vslot[fv].sig_lfo, -1.0f, 1.0f);
            int32_t dx = (int32_t)(sl * 98.0f + (sl >= 0.0f ? 0.5f : -0.5f));
            if (dx > 0) cv_rect(b_mid + 1, 36, dx, 8, C_CYAN);
            else if (dx < 0) cv_rect(b_mid + dx, 36, -dx, 8, C_CYAN);
            if (env_act) cv_rect(b_mid + dx - 1, 35, 3, 10, C_WHITE);
        }
        cv_line(b_mid, 33, b_mid, 46, C_SUB);

        /* Card 2: ADSR ENV -> Destination */
        cv_rect(10, 57, 212, 39, C_CARD);
        cv_rect(10, 57, 2,   39, env_on ? C_GREEN : C_BORDER);
        str_cpy(t0, "ADSR ENV > ", sizeof t0);
        str_cpy(t0 + str_len(t0), MOD_DEST_NAMES[ed], sizeof t0 - str_len(t0));
        cv_text(16, 61, &FONT_XS, t0, (ed != MOD_DEST_OFF) ? C_GREEN : C_SUB);
        if (ed == MOD_DEST_OFF) {
            cv_text_align(132, 61, 84, &FONT_XS, "OFF", C_SUB, 2);
        } else if (!env_on) {
            cv_text_align(132, 61, 84, &FONT_XS, "0% AMT", C_SUB, 2);
        } else {
            fmt_mod_dest_live(num, ed, fv);
            cv_text_align(132, 61, 84, &FONT_XS, num, env_act ? C_WHITE : C_GREEN, 2);
        }

        cv_rect(16, 77, 199, 12, C_BG);
        cv_line(16, 77, 214, 77, C_WALL);
        cv_line(16, 88, 214, 88, C_WALL);
        cv_line(16, 77, 16,  88, C_WALL);
        cv_line(214, 77, 214, 88, C_WALL);
        cv_pset(b_mid - 49, 78, C_WALL); cv_pset(b_mid - 49, 87, C_WALL);
        cv_pset(b_mid + 49, 78, C_WALL); cv_pset(b_mid + 49, 87, C_WALL);
        if (env_on) {
            float env_amt  = (float)fp->env_mod_pct * 0.01f;
            int32_t pk_dx  = (int32_t)(env_amt * 98.0f + (env_amt >= 0.0f ? 0.5f : -0.5f));
            int32_t sus_dx = (int32_t)(env_amt * sus_frac * 98.0f + (env_amt >= 0.0f ? 0.5f : -0.5f));
            if (pk_dx > 0) cv_rect(b_mid + 1, 79, pk_dx, 8, RGB(12, 34, 20));
            else if (pk_dx < 0) cv_rect(b_mid + pk_dx, 79, -pk_dx, 8, RGB(12, 34, 20));
            cv_line(b_mid + pk_dx,  78, b_mid + pk_dx,  87, RGB(36, 108, 64));
            cv_line(b_mid + sus_dx, 78, b_mid + sus_dx, 87, C_AMBER);

            float se   = clampf_ui(vslot[fv].sig_env, -1.0f, 1.0f);
            int32_t dx = (int32_t)(se * 98.0f + (se >= 0.0f ? 0.5f : -0.5f));
            if (dx > 0) cv_rect(b_mid + 1, 79, dx, 8, C_GREEN);
            else if (dx < 0) cv_rect(b_mid + dx, 79, -dx, 8, C_GREEN);
            if (env_act) cv_rect(b_mid + dx - 1, 78, 3, 10, C_WHITE);
        }
        cv_line(b_mid, 76, b_mid, 89, C_SUB);

        cv_text(6, 101, &FONT_XS, "3/3 MOD ROUTING", C_GREEN);
        cv_text_align(120, 101, 114, &FONT_XS, "LFO:PAGE  SEL:PIPE", C_SUB, 2);
    }

    /* RMS meter bar */
    cv_rect(229, 14, 5, 80, C_CARD);
    int32_t meter_h = (int32_t)(clampf_ui(rms_disp * 2.5f, 0.0f, 1.0f) * 78.0f);
    if (meter_h > 0) {
        cv_rect(230, 93 - meter_h, 3, meter_h, (rms_disp > 0.35f) ? C_AMBER : C_GREEN);
    }

    cv_blit(0u, 15u);
}

#endif /* AERO_UI_MOD_H */
