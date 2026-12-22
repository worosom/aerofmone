/* SPDX-License-Identifier: GPL-3.0-only */
/* Instrument Edit (Bore Topology & Shell Formants), FX (SI Jet/Loss/Room), ARP & SEQ UI canvases. */
#ifndef AERO_UI_PAGES_H
#define AERO_UI_PAGES_H

#include "aero_ui_mod.h"

/* Map [125 Hz .. 8000 Hz] (6 octaves) -> pixel x in [9 .. 105] without libm */
static int32_t freq_to_body_px(float f_hz) {
    if (f_hz <= 125.0f) return 9;
    if (f_hz >= 8000.0f) return 105;
    float r = f_hz * (1.0f / 125.0f);
    float oct = 0.0f;
    while (r >= 2.0f) { r *= 0.5f; oct += 1.0f; }
    float frac = (r - 1.0f) * (1.346f - 0.346f * r);
    int32_t px = 9 + (int32_t)((oct + frac) * 16.0f + 0.5f);
    if (px < 9) px = 9;
    if (px > 105) px = 105;
    return px;
}

static void draw_bore_topology_scope(const AeroTelemetry *tel, const AeroParams *p, float rms_disp) {
    char num[20];
    const int32_t y_mid = 53;

    cv_text(6, 3, &FONT_XS, "BORE TOPOLOGY", C_CYAN);
    cv_text_align(114, 3, 110, &FONT_XS, "CROSS-SECTION", C_SUB, 2);

    /* Left scope: anchored longitudinal cross-section (x = 12..101, zero jumping) */
    cv_rect(6, 14, 103, 79, C_CARD);
    cv_line(6, 14, 108, 14, C_BORDER);
    cv_line(6, 92, 108, 92, C_BORDER);

    float tap  = clampf_ui((p->bore_taper > 0.05f) ? p->bore_taper : 1.0f, 0.25f, 2.20f);
    float lat  = clampf_ui(p->hole_lattice, 0.0f, 1.0f);
    float emb  = clampf_ui(p->embouchure, 0.0f, 1.0f);
    float neck = (p->neck_ratio > 0.05f) ? clampf_ui(p->neck_ratio, 0.35f, 1.0f) : 1.0f;
    if (p->neck_ratio <= 0.05f && p->bore_scale > 1.95f && p->aperture_ratio < 0.03f && emb > 0.50f) {
        neck = 0.44f;
    }

    /* Normalize head radius so even 2.2x flare + thick wall stays cleanly inside y = 17..89 */
    float r_raw  = clampf_ui(7.2f + p->bore_scale * 4.0f, 8.5f, 16.5f);
    float pk_mul = (tap > 1.0f) ? (1.0f + 0.72f * (tap - 1.0f)) : 1.0f;
    if (r_raw * pk_mul > 24.5f) r_raw = 24.5f / pk_mul;
    int32_t w_thk = (int32_t)(clampf_ui(1.6f + p->wall_thick_mm * 0.28f, 2.0f, 5.0f) + 0.5f);

    /* Continuous morphing weights for fipple (0..0.44), rim (0.44..0.60), cork (0.60..1.0) */
    float fipple_u = clampf_ui((0.44f - emb) * (1.0f / 0.44f), 0.0f, 1.0f);
    float cork_u   = clampf_ui((emb - 0.60f) * (1.0f / 0.40f), 0.0f, 1.0f);
    int32_t x_fip_end  = 12 + (int32_t)(fipple_u * 9.5f + 0.5f);
    int32_t x_cork_end = 12 + (int32_t)(cork_u * 9.5f + 0.5f);

    /* 3 downstream tonehole chimneys opening smoothly along x = 92, 83, 74 */
    float h_open[3];
    h_open[0] = clampf_ui((lat - 0.50f) * 2.0f, 0.0f, 1.0f); /* x = 74 */
    h_open[1] = clampf_ui((lat - 0.22f) * 2.1f, 0.0f, 1.0f); /* x = 83 */
    h_open[2] = clampf_ui(lat * 2.5f,           0.0f, 1.0f); /* x = 92 */
    static const int32_t h_cx[3] = {74, 83, 92};

    float x_refl = 100.0f - 25.0f * lat;
    float rms_boost = clampf_ui(rms_disp * 2.2f, 0.0f, 1.0f);

    int32_t prev_yt_in = y_mid, prev_yb_in = y_mid;
    int32_t prev_yt_out = y_mid, prev_yb_out = y_mid;
    int32_t r_foot_in = 8, r_head_in = 8;

    for (int32_t px = 12; px <= 101; px++) {
        float u = (px <= 25) ? 0.0f : ((float)(px - 25) * (1.0f / 76.0f));
        float r_cone = r_raw * (1.0f + 0.72f * (tap - 1.0f) * u);
        /* Gentle barrel curvature for closed ovoid vessels (ocarina/gourd/xun) */
        if (p->aperture_ratio < 0.06f && lat < 0.15f && neck > 0.90f && tap < 0.85f) {
            r_cone += r_raw * 0.22f * (4.0f * u * (1.0f - u));
        }
        if (neck < 0.98f) {
            float un = clampf_ui(u * (1.0f / 0.36f), 0.0f, 1.0f);
            float s  = un * un * (3.0f - 2.0f * un);
            r_cone *= (neck + (1.0f - neck) * s);
        }
        int32_t r_in = (int32_t)(clampf_ui(r_cone, 3.5f, 25.0f) + 0.5f);
        int32_t yt_in = y_mid - r_in, yb_in = y_mid + r_in;
        int32_t yt_out = yt_in - w_thk, yb_out = yb_in + w_thk;
        if (yt_out < 16) yt_out = 16;
        if (yb_out > 90) yb_out = 90;
        if (px == 12) r_head_in = r_in;
        if (px == 101) r_foot_in = r_in;

        /* Check if top wall is open here (voicing window / embouchure or open tonehole) */
        uint8_t top_gap = 0u;
        if (px >= 23 && px <= 27) {
            top_gap = 1u;
        }
        for (int hk = 0; hk < 3; hk++) {
            if (h_open[hk] > 0.06f) {
                int32_t hw = (int32_t)(0.6f + 1.8f * h_open[hk] + 0.5f);
                if (px >= h_cx[hk] - hw && px <= h_cx[hk] + hw) top_gap = 2u;
            }
        }

        /* Interior air column standing-wave shading */
        if (px >= 13 && px <= 100 && yb_in > yt_in + 1) {
            if (cork_u > 0.02f && px <= x_cork_end) {
                cv_line(px, yt_in, px, yb_in, RGB(112, 74, 28));
            } else if (fipple_u > 0.02f && px < x_fip_end) {
                /* Fipple block with narrow cyan windway channel along upper bore */
                int32_t ww_y0 = yt_in + 1;
                int32_t ww_y1 = yt_in + 3;
                if (ww_y1 > y_mid) ww_y1 = y_mid;
                cv_line(px, yt_in, px, ww_y0 - 1, RGB(44, 64, 84));
                cv_line(px, ww_y0, px, ww_y1, RGB(28, 128, 152));
                if (yb_in > ww_y1) cv_line(px, ww_y1 + 1, px, yb_in, RGB(36, 52, 68));
            } else {
                float env_x = 1.0f;
                if ((float)px > x_refl) {
                    env_x = clampf_ui(1.0f - ((float)px - x_refl) * 0.085f, 0.18f, 1.0f);
                } else if (px < 24) {
                    env_x = 0.55f + 0.45f * ((float)(px - 12) * (1.0f / 12.0f));
                }
                /* Subtle longitudinal antinode belly */
                float bell = 4.0f * u * (1.0f - 0.65f * u);
                if (bell < 0.25f) bell = 0.25f;
                if (bell > 1.0f)  bell = 1.0f;
                float glow = env_x * (0.45f + 0.55f * bell) * (0.65f + 0.35f * rms_boost);
                uint8_t g_ch = (uint8_t)(18.0f + 54.0f * glow);
                uint8_t b_ch = (uint8_t)(28.0f + 74.0f * glow);
                cv_line(px, yt_in + 1, px, yb_in - 1, RGB(10, g_ch, b_ch));
            }
        }

        /* Shaded double walls (bottom wall continuous; top wall punched by window & toneholes) */
        cv_line(px, yb_in, yb_out > yb_in ? px : px, yb_out, RGB(30, 52, 72));
        if (!top_gap) {
            /* Labium splitter wedge bevel on downstream edge of window when fipple_u > 0 */
            int32_t yt_fill = yt_out;
            if (fipple_u > 0.10f && px >= 28 && px <= 31) {
                int32_t bev = (int32_t)((float)(31 - px) * 0.8f * fipple_u + 0.5f);
                yt_fill = yt_out + bev;
                if (yt_fill > yt_in) yt_fill = yt_in;
            }
            cv_line(px, yt_fill, px, yt_in, RGB(30, 52, 72));
            if (px > 12) {
                cv_line(px - 1, prev_yt_out, px, yt_fill, C_BORDER);
                cv_line(px - 1, prev_yt_in,  px, yt_in,   C_CYAN);
            }
            prev_yt_out = yt_fill;
            prev_yt_in  = yt_in;
        } else {
            if (top_gap == 2u) {
                /* Subtle radiation shimmer above open tonehole chimney */
                cv_line(px, yt_out, px, yt_in, RGB(12, 42, 56));
            }
            prev_yt_out = yt_out;
            prev_yt_in  = yt_in;
        }

        if (px > 12) {
            cv_line(px - 1, prev_yb_in,  px, yb_in,  C_CYAN);
            cv_line(px - 1, prev_yb_out, px, yb_out, C_BORDER);
        } else {
            prev_yt_out = yt_out; prev_yt_in = yt_in;
        }
        prev_yb_in  = yb_in;
        prev_yb_out = yb_out;
    }

    /* Center acoustic axis + 4-section Kelly-Lochbaum waveguide junction ticks */
    for (int32_t ax = 24; ax <= 99; ax += 4) cv_pset(ax, y_mid, C_WALL);
    for (int32_t jx = 44; jx <= 82; jx += 19) {
        cv_line(jx, y_mid - 3, jx, y_mid + 3, C_BORDER);
    }

    /* Crisp sidewalls on voicing/embouchure chimney (x = 22, 28) & cork crown */
    {
        int32_t yt_h = y_mid - r_head_in;
        int32_t yt_ho = yt_h - w_thk;
        if (yt_ho < 16) yt_ho = 16;
        cv_line(22, yt_ho, 22, yt_h, C_CYAN);
        cv_line(28, yt_ho + (int32_t)(2.0f * fipple_u), 28, yt_h, C_WHITE);
        /* Jet/airstream cue across voicing window */
        if (fipple_u > 0.15f) {
            cv_line(x_fip_end, yt_h + 2, 27, yt_h + 1, C_CYAN);
        } else {
            cv_line(19, yt_ho - 3, 27, yt_h, C_CYAN);
        }
        if (cork_u > 0.02f) {
            cv_line(12, yt_ho, 12, y_mid + r_head_in + w_thk, C_BORDER);
            cv_line(x_cork_end, yt_h, x_cork_end, y_mid + r_head_in, C_AMBER);
        } else if (fipple_u > 0.02f) {
            cv_line(12, yt_ho, 12, y_mid + r_head_in + w_thk, C_BORDER);
        }
    }

    /* Crisp chimney sidewalls (or closed pad markers) at the 3 toneholes */
    for (int hk = 0; hk < 3; hk++) {
        float u = (float)(h_cx[hk] - 25) * (1.0f / 76.0f);
        float rc = r_raw * (1.0f + 0.72f * (tap - 1.0f) * u);
        int32_t ri = (int32_t)(clampf_ui(rc, 3.5f, 25.0f) + 0.5f);
        int32_t yti = y_mid - ri, yto = yti - w_thk;
        if (yto < 16) yto = 16;
        if (h_open[hk] > 0.06f) {
            int32_t hw = (int32_t)(0.6f + 1.8f * h_open[hk] + 0.5f);
            cv_line(h_cx[hk] - hw - 1, yto, h_cx[hk] - hw - 1, yti, C_CYAN);
            cv_line(h_cx[hk] + hw + 1, yto, h_cx[hk] + hw + 1, yti, C_CYAN);
        } else {
            cv_line(h_cx[hk] - 1, yto - 1, h_cx[hk] + 1, yto - 1, C_WALL);
        }
    }

    /* Smooth foot end-baffle / open bell at x = 101 */
    {
        float foot_open = clampf_ui(p->aperture_ratio + 0.65f * lat, 0.0f, 1.0f);
        int32_t gap = (int32_t)(foot_open * (float)r_foot_in + 0.5f);
        int32_t yft = y_mid - r_foot_in, yfb = y_mid + r_foot_in;
        int32_t yfto = yft - w_thk, yfbo = yfb + w_thk;
        if (yfto < 16) yfto = 16;
        if (yfbo > 90) yfbo = 90;
        if (gap < r_foot_in) {
            cv_rect(100, yfto, 2, (y_mid - gap) - yfto + 1, RGB(30, 52, 72));
            cv_rect(100, y_mid + gap, 2, yfbo - (y_mid + gap) + 1, RGB(30, 52, 72));
            uint16_t fc = (gap == 0) ? C_AMBER : C_CYAN;
            cv_line(100, yft, 100, y_mid - gap, fc);
            cv_line(100, y_mid + gap, 100, yfb, fc);
            cv_line(101, yfto, 101, y_mid - gap, C_BORDER);
            cv_line(101, y_mid + gap, 101, yfbo, C_BORDER);
        }
    }

    const char *topo_lbl = (neck < 0.90f) ? "BOTTLE NECK"
                         : (tap < 0.60f)  ? "CLOSED CONE"
                         : (tap < 0.93f)  ? "INV CONE"
                         : (tap > 1.07f)  ? "FLARED CONE"
                         : (lat > 0.20f)  ? "LATTICE PIPE"
                         : (p->aperture_ratio < 0.06f) ? "CLOSED VESSEL" : "OPEN PIPE";
    cv_text(10, 17, &FONT_XS, topo_lbl, C_CYAN);

    const char *emb_lbl = (emb < 0.35f) ? "FIPPLE" : (emb <= 0.61f) ? "RIM/LIP" : "CORK+EMB";
    cv_text(10, 83, &FONT_XS, emb_lbl, (emb > 0.61f) ? C_AMBER : C_SUB);
    fmt_f2(num, tap, 2, "X");
    cv_text_align(64, 83, 41, &FONT_XS, num, C_SUB, 2);

    /* Right panel: solved SI bore geometry & lattice cutoff */
    cv_rect(114, 14, 110, 79, C_CARD);
    cv_line(114, 14, 223, 14, C_BORDER);
    cv_line(114, 92, 223, 92, C_BORDER);

    cv_text(118, 18, &FONT_XS, "CUTOFF", C_SUB);
    if (tel->fc_cutoff_hz > 50.0f) fmt_f2(num, tel->fc_cutoff_hz, 0, "HZ");
    else str_cpy(num, (p->aperture_ratio < 0.06f) ? "CLOSED" : "END", sizeof num);
    cv_text_align(154, 18, 66, &FONT_XS, num, (tel->fc_cutoff_hz > 50.0f) ? C_CYAN : C_SUB, 2);

    cv_text(118, 33, &FONT_XS, "CORK L", C_SUB);
    if (tel->cork_len_mm > 0.5f) fmt_f2(num, tel->cork_len_mm, 1, "MM");
    else str_cpy(num, (emb >= 0.35f) ? "OPEN" : "DUCT", sizeof num);
    cv_text_align(154, 33, 66, &FONT_XS, num, (tel->cork_len_mm > 0.5f) ? C_AMBER : C_WHITE, 2);

    cv_text(118, 48, &FONT_XS, "BORE L", C_SUB);
    fmt_f2(num, tel->cav_len_mm, 0, "MM");
    cv_text_align(154, 48, 66, &FONT_XS, num, C_WHITE, 2);

    cv_text(118, 63, &FONT_XS, "HEAD D", C_SUB);
    fmt_f2(num, tel->bore_diam_mm * neck, 1, "MM");
    cv_text_align(154, 63, 66, &FONT_XS, num, (neck < 0.95f) ? C_CYAN : C_WHITE, 2);

    cv_text(118, 78, &FONT_XS, "FOOT D", C_SUB);
    fmt_f2(num, tel->bore_diam_mm * tap, 1, "MM");
    cv_text_align(154, 78, 66, &FONT_XS, num, (tap < 0.97f || tap > 1.03f) ? C_CYAN : C_WHITE, 2);
}

static void draw_body_canvas(const AeroTelemetry *tel, const AeroParams *p, float rms_disp, float sec_meas_hz) {
    static const float MODE_W_VIS[AERO_BODY_MODES] = {1.00f, 0.85f, 0.65f, 0.48f};
    char num[20];
    cv_begin(240u, 114u, C_BG);

    uint16_t sub_col = (body_subpage == 0u) ? C_CYAN : (body_subpage == 1u ? C_AMBER : C_GREEN);

    if (body_subpage == 0u) {
        draw_bore_topology_scope(tel, p, rms_disp);
    } else {
        cv_text(6, 3, &FONT_XS, "SHELL FORMANTS", sub_col);
        cv_text_align(114, 3, 110, &FONT_XS, "MATERIAL SI", C_SUB, 2);

        /* Left scope: 6-octave log-frequency shell modal response (125 Hz .. 8 kHz) */
        cv_rect(6, 14, 103, 79, C_CARD);
        cv_line(6, 14, 108, 14, C_BORDER);
        cv_line(6, 92, 108, 92, C_BORDER);
        cv_line(8, 78, 106, 78, C_WALL);
        for (int32_t gx = 25; gx <= 89; gx += 16) {
            cv_line(gx, 75, gx, 80, C_BORDER);
        }

        uint8_t mat = (p->body_material < AERO_MAT_COUNT) ? p->body_material : 0u;
        float bmix  = clampf_ui(p->body_mix, 0.0f, 1.50f);
        uint8_t active = (mat != AERO_MAT_RIGID && bmix > 0.005f) ? 1u : 0u;
        uint16_t curve_col = !active ? C_BORDER : sub_col;
        uint16_t fill_col  = (body_subpage == 1u) ? RGB(40, 28, 10) : RGB(12, 38, 22);

        if (mat == AERO_MAT_RIGID) {
            cv_line(9, 78, 105, 78, C_SUB);
            cv_text_align(10, 42, 95, &FONT_XS, "RIGID WALL", C_WHITE, 1);
            cv_text_align(10, 54, 95, &FONT_XS, "PURE AIR BORE", C_SUB, 1);
        } else {
            float q1   = (tel->body_q1 > 1.5f) ? tel->body_q1 : 10.0f;
            float q_sc = clampf_ui(0.55f + 0.14f * sqrtf_approx_ui(q1), 0.55f, 1.75f);
            float vis_scale = active ? clampf_ui(0.42f + 0.52f * bmix, 0.35f, 1.25f) : 0.65f;
            float f = 125.0f;
            int32_t prev_x = 9, prev_y = 78;

            for (int32_t px = 9; px <= 105; px++) {
                float e_sum = 0.0f;
                for (int k = 0; k < AERO_BODY_MODES; k++) {
                    float fk = tel->body_f_hz[k];
                    if (fk > 40.0f) {
                        float qk = q1 * (1.0f - 0.10f * (float)k);
                        float d  = (f / fk) - (fk / f);
                        float qd = qk * d;
                        float h2 = 1.0f / (1.0f + qd * qd);
                        e_sum += MODE_W_VIS[k] * h2;
                    }
                }
                float mag = sqrtf_approx_ui(e_sum) * q_sc * vis_scale;
                float norm_y = mag / (1.0f + 0.65f * mag);
                int32_t py = 78 - (int32_t)(clampf_ui(norm_y, 0.0f, 1.0f) * 56.0f + 0.5f);
                if (active && py < 78) cv_rect(px, py, 1, 78 - py, fill_col);
                if (px > 9) cv_line(prev_x, prev_y, px, py, curve_col);
                else cv_pset(px, py, curve_col);
                prev_x = px;
                prev_y = py;
                f *= 1.0442738f;
            }

            /* Live per-mode excitation glow bars at F1..F4 */
            for (int k = 0; k < AERO_BODY_MODES; k++) {
                float fk = tel->body_f_hz[k];
                if (fk >= 90.0f && fk <= 8500.0f) {
                    int32_t mx = freq_to_body_px(fk);
                    float env = clampf_ui(tel->body_env[k], 0.0f, 1.0f);
                    int32_t bh = (int32_t)(env * 50.0f + 0.5f);
                    if (active && bh > 0) {
                        uint16_t bc = (env > 0.65f) ? C_AMBER : C_GREEN;
                        cv_rect(mx - 1, 78 - bh, 3, bh, bc);
                        cv_pset(mx, 78 - bh, C_WHITE);
                    } else {
                        cv_line(mx, 76, mx, 79, C_SUB);
                    }
                }
            }

            /* Live played note fundamental f_meas (+ 2nd voice & 2nd harmonic ticks) on frequency axis */
            if (sec_meas_hz >= 80.0f) {
                int32_t nx_sec = freq_to_body_px(sec_meas_hz);
                for (int32_t y = 22; y <= 76; y += 4) cv_pset(nx_sec, y, C_CYAN);
                cv_rect(nx_sec - 1, 79, 3, 3, C_CYAN);
            }
            if (tel->meas_freq_hz >= 80.0f) {
                int32_t nx1 = freq_to_body_px(tel->meas_freq_hz);
                for (int32_t y = 20; y <= 76; y += 4) cv_pset(nx1, y, C_WHITE);
                cv_rect(nx1 - 1, 79, 3, 3, C_GREEN);
                if (sec_meas_hz < 80.0f && tel->meas_freq_hz * 2.0f <= 8000.0f) {
                    int32_t nx2 = freq_to_body_px(tel->meas_freq_hz * 2.0f);
                    cv_line(nx2, 79, nx2, 81, C_CYAN);
                }
            }
        }

        cv_text_align(56, 17, 49, &FONT_XS, MAT_NAMES[mat],
                      (mat == AERO_MAT_RIGID) ? C_SUB : sub_col, 2);
        cv_text(10, 83, &FONT_XS, "125..8KHZ", C_SUB);

        /* Right panel: real-time solved SI vibro-acoustic shell properties */
        cv_rect(114, 14, 110, 79, C_CARD);
        cv_line(114, 14, 223, 14, C_BORDER);
        cv_line(114, 92, 223, 92, C_BORDER);

        cv_text(118, 18, &FONT_XS, "MODE F1", C_SUB);
        if (mat == AERO_MAT_RIGID) str_cpy(num, "OFF", sizeof num);
        else fmt_f2(num, tel->body_f_hz[0], 0, "HZ");
        cv_text_align(158, 18, 62, &FONT_XS, num, (body_subpage == 1u) ? C_AMBER : C_WHITE, 2);

        cv_text(118, 33, &FONT_XS, "MODE F2", C_SUB);
        if (mat == AERO_MAT_RIGID) str_cpy(num, "OFF", sizeof num);
        else fmt_f2(num, tel->body_f_hz[1], 0, "HZ");
        cv_text_align(158, 33, 62, &FONT_XS, num, (body_subpage == 1u) ? C_AMBER : C_WHITE, 2);

        cv_text(118, 48, &FONT_XS, "SHELL Q", C_SUB);
        if (mat == AERO_MAT_RIGID) str_cpy(num, "--", sizeof num);
        else fmt_f2(num, tel->body_q1, 1, "");
        cv_text_align(158, 48, 62, &FONT_XS, num,
                      (p->body_q_scale < 0.98f || p->body_q_scale > 1.02f) ? C_AMBER : C_WHITE, 2);

        cv_text(118, 63, &FONT_XS, "WAVE CL", C_SUB);
        if (mat == AERO_MAT_RIGID) str_cpy(num, "INF", sizeof num);
        else fmt_f2(num, tel->body_cl_ms, 0, "M/S");
        cv_text_align(158, 63, 62, &FONT_XS, num, C_WHITE, 2);

        cv_text(118, 78, &FONT_XS, "YIELD", C_SUB);
        if (mat == AERO_MAT_RIGID) str_cpy(num, "0.00X", sizeof num);
        else fmt_f2(num, tel->body_compliance, 2, "X");
        cv_text_align(158, 78, 62, &FONT_XS, num, active ? C_GREEN : C_SUB, 2);
    }

    /* RMS meter bar */
    cv_rect(229, 14, 5, 80, C_CARD);
    int32_t meter_h = (int32_t)(clampf_ui(rms_disp * 2.5f, 0.0f, 1.0f) * 78.0f);
    if (meter_h > 0) {
        cv_rect(230, 93 - meter_h, 3, meter_h, (rms_disp > 0.35f) ? C_AMBER : C_GREEN);
    }

    static const char *const BODY_SUB[3] = {
        "1/3 BORE & HOLES", "2/3 SHELL MATERIAL", "3/3 VOICE & TUNING"
    };
    cv_text(6, 101, &FONT_XS, BODY_SUB[body_subpage < 3u ? body_subpage : 0u], sub_col);
    cv_text_align(112, 101, 122, &FONT_XS, "EDIT:PAGE SEL:PIPE", C_SUB, 2);

    cv_blit(0u, 15u);
}

static void draw_phys_canvas(const AeroTelemetry *tel, const AeroParams *p, float pipe_rms, float out_rms) {
    char num[20];
    cv_begin(240u, 114u, C_BG);

    uint16_t sub_col = (phys_subpage == 0u) ? C_CYAN : (phys_subpage == 1u ? C_AMBER : C_GREEN);

    if (phys_subpage == 2u) {
        /* 3/3 ROOM & THERM: Acoustic radiation ports, stereo field & dynamic breath warmth */
        cv_text(6, 3, &FONT_XS, "ROOM RADIATION", C_GREEN);
        cv_text_align(114, 3, 110, &FONT_XS, "THERMAL & TOF", C_SUB, 2);

        cv_rect(6, 14, 103, 79, C_CARD);
        cv_line(6, 14, 108, 14, C_BORDER);
        cv_line(6, 92, 108, 92, C_BORDER);

        float rmix = clampf_ui(p->rad_mix, 0.0f, 1.0f);
        float st_f = clampf_ui((float)set.stereo_pct * 0.01f, 0.0f, 1.50f);
        int32_t spread_px = (int32_t)(st_f * 26.0f + 0.5f);

        /* Stereo listener stage cone from pipe center (57, 68) up to (57 +- spread, 27) */
        cv_line(57, 26, 57, 68, C_WALL);
        if (spread_px > 1) {
            cv_line(57, 68, 57 - spread_px, 27, C_CYAN_DK);
            cv_line(57, 68, 57 + spread_px, 27, C_CYAN_DK);
            cv_line(57 - spread_px, 27, 57 + spread_px, 27, C_BORDER);
            cv_text(53 - spread_px, 18, &FONT_XS, "L", C_SUB);
            cv_text(55 + spread_px, 18, &FONT_XS, "R", C_SUB);
        } else {
            cv_text_align(42, 18, 30, &FONT_XS, "MONO", C_SUB, 1);
        }

        /* Radiating wavefront arcs from Mouth Port (x=34) & Foot/Lattice Port (x=80) */
        uint8_t has_port2 = (p->aperture_ratio > 0.02f || p->hole_lattice > 0.05f) ? 1u : 0u;
        if (rmix > 0.04f) {
            uint16_t wc1 = (rmix > 0.45f) ? C_CYAN : C_CYAN_DK;
            for (int r = 6; r <= 18; r += 6) {
                cv_line(34 - r / 2, 66 - r, 34 + r / 2, 66 - r, wc1);
                cv_pset(34 - r / 2 - 1, 67 - r, wc1);
                cv_pset(34 + r / 2 + 1, 67 - r, wc1);
                if (has_port2) {
                    uint16_t wc2 = (rmix > 0.45f) ? C_GREEN : RGB(18, 72, 42);
                    cv_line(80 - r / 2, 66 - r, 80 + r / 2, 66 - r, wc2);
                    cv_pset(80 - r / 2 - 1, 67 - r, wc2);
                    cv_pset(80 + r / 2 + 1, 67 - r, wc2);
                }
            }
        }

        /* Top-down pipe body at y = 66..73 with mouth & foot acoustic ports */
        cv_rect(26, 67, 62, 6, RGB(30, 52, 72));
        cv_line(26, 66, 87, 66, C_BORDER);
        cv_line(26, 73, 87, 73, C_BORDER);
        cv_rect(32, 65, 5, 3, C_CYAN);
        if (has_port2) cv_rect(78, 65, 5, 3, C_GREEN);
        else           cv_line(87, 66, 87, 73, C_AMBER);

        /* Virtual microphone marker sliding continuously from bore (y=70) to room (y=30) */
        int32_t mic_y = 70 - (int32_t)(rmix * 40.0f + 0.5f);
        cv_rect(54, mic_y - 3, 7, 7, C_BG);
        cv_rect(55, mic_y - 2, 5, 5, (pipe_rms > 0.02f) ? C_GREEN : C_AMBER);
        cv_pset(57, mic_y, C_WHITE);

        const char *mic_lbl = (rmix < 0.15f) ? "BORE" : (rmix > 0.85f) ? "ROOM" : "BLEND";
        cv_text(10, 82, &FONT_XS, mic_lbl, C_GREEN);
        fmt_int(num, (int32_t)set.stereo_pct);
        str_cpy(num + str_len(num), "%ST", sizeof num - str_len(num));
        cv_text_align(60, 82, 45, &FONT_XS, num, (set.stereo_pct == 0u) ? C_SUB : C_CYAN, 2);

        /* Right panel: real-time spatial TOF & breath-thermal SI readouts */
        cv_rect(114, 14, 110, 79, C_CARD);
        cv_line(114, 14, 223, 14, C_BORDER);
        cv_line(114, 92, 223, 92, C_BORDER);

        cv_text(118, 18, &FONT_XS, "MIC POS", C_SUB);
        fmt_int(num, (int32_t)(rmix * 100.0f + 0.5f));
        str_cpy(num + str_len(num), "%", sizeof num - str_len(num));
        cv_text_align(154, 18, 66, &FONT_XS, num, C_GREEN, 2);

        cv_text(118, 33, &FONT_XS, "TOF LAG", C_SUB);
        float c_ms = (tel->c_sound_ms > 100.0f) ? tel->c_sound_ms : 343.2f;
        float tof_ms = (has_port2 && st_f > 0.01f) ? ((tel->cav_len_mm / c_ms) * st_f) : 0.0f;
        fmt_f2(num, tof_ms, 2, "MS");
        cv_text_align(154, 33, 66, &FONT_XS, num, (tof_ms > 0.05f) ? C_CYAN : C_SUB, 2);

        cv_text(118, 48, &FONT_XS, "CAV DC", C_SUB);
        fmt_f2(num, tel->cav_bias_pa, 0, "PA");
        cv_text_align(154, 48, 66, &FONT_XS, num,
                      (tel->cav_bias_pa > 2.0f || tel->cav_bias_pa < -2.0f) ? C_CYAN : C_WHITE, 2);

        cv_text(118, 63, &FONT_XS, "BORE T", C_SUB);
        fmt_f2(num, tel->eff_temp_c, 1, "C");
        cv_text_align(154, 63, 66, &FONT_XS, num, (p->breath_warmth > 0.02f) ? C_AMBER : C_WHITE, 2);

        cv_text(118, 78, &FONT_XS, "SOUND C", C_SUB);
        fmt_f2(num, tel->c_sound_ms, 1, "M/S");
        cv_text_align(154, 78, 66, &FONT_XS, num, C_WHITE, 2);
    } else {
        cv_text(6, 3, &FONT_XS, "JET DIPOLE", C_CYAN);
        cv_text_align(114, 3, 110, &FONT_XS, "SI ACOUSTICS", C_SUB, 2);

        /* Left scope: live C3-smooth Bickley sech^2 + entrainment jet-labium curve */
        cv_rect(6, 14, 103, 79, C_CARD);
        cv_line(6, 14, 108, 14, C_BORDER);
        cv_line(6, 92, 108, 92, C_BORDER);
        cv_line(8, 53, 106, 53, C_WALL);
        cv_line(57, 16, 57, 90, C_WALL);

        float kh   = clampf_ui(p->kh_gain, 0.35f, 2.50f);
        float y0   = 0.72f * clampf_ui(p->labium_offset, -2.50f, 2.50f);
        float turb = clampf_ui(p->turb_scale, 0.0f, 3.0f);
        int32_t split_x = 57 + (int32_t)(clampf_ui((y0 / kh) * (48.0f / 3.2f), -45.0f, 45.0f));
        cv_line(split_x, 48, split_x, 58, C_BORDER);

        int32_t band_px = (int32_t)(turb * 5.0f + 0.5f);
        uint16_t curve_col = phys_subpage ? C_AMBER : C_CYAN;
        int32_t prev_x = 9, prev_y = 53;
        for (int32_t px = 9; px <= 105; px++) {
            float eta = (float)(px - 57) * (3.2f / 48.0f);
            float arg = kh * eta - y0;
            float val = -(0.82f * fast_tanh_ui(1.06f * arg) + 0.18f * fast_tanh_ui(0.38f * arg));
            int32_t py = 53 - (int32_t)(val * 31.0f);
            if (band_px > 0 && ((px & 1) == 0)) {
                int32_t b0 = py - band_px;
                int32_t b1 = py + band_px;
                if (b0 < 16) b0 = 16;
                if (b1 > 90) b1 = 90;
                cv_line(px, b0, px, b1, RGB(14, 42, 58));
            }
            if (px > 9) cv_line(prev_x, prev_y, px, py, curve_col);
            prev_x = px;
            prev_y = py;
        }

        const char *gas_lbl = (p->gas_rho < 0.45f) ? "HELIUM"
                            : (p->gas_rho < 0.95f) ? "LIGHT"
                            : (p->gas_rho <= 1.45f) ? "AIR"
                            : (p->gas_rho <= 2.05f) ? "CO2" : "HEAVY";
        cv_text_align(64, 18, 41, &FONT_XS, gas_lbl,
                      (p->gas_rho < 0.95f || p->gas_rho > 1.45f) ? C_AMBER : C_SUB, 2);

        fmt_f2(num, p->vc_ratio, 2, "VC");
        cv_text(10, 82, &FONT_XS, num, C_SUB);

        float eta_cur = clampf_ui(tel->eta_disp, -3.2f, 3.2f);
        float eta_raw = eta_cur + y0;
        int32_t dx = 57 + (int32_t)(clampf_ui((eta_raw / kh) * (48.0f / 3.2f), -46.0f, 46.0f));
        float cur_v = -(0.82f * fast_tanh_ui(1.06f * eta_cur) + 0.18f * fast_tanh_ui(0.38f * eta_cur));
        int32_t dy = 53 - (int32_t)(cur_v * 31.0f);
        uint16_t dc = (pipe_rms > 0.02f) ? C_GREEN : ((p->breath_pa > 0.05f) ? C_AMBER : C_SUB);
        cv_rect(dx - 2, dy - 2, 5, 5, dc);
        cv_pset(dx, dy, C_WHITE);

        /* Right panel: real-time SI acoustic quantities solved by the DSP */
        cv_rect(114, 14, 110, 79, C_CARD);
        cv_line(114, 14, 223, 14, C_BORDER);
        cv_line(114, 92, 223, 92, C_BORDER);

        cv_text(118, 18, &FONT_XS, "JET LAG", C_SUB);
        fmt_f2(num, tel->jet_delay_ms, 2, "MS");
        cv_text_align(154, 18, 66, &FONT_XS, num, phys_subpage ? C_AMBER : C_WHITE, 2);

        cv_text(118, 33, &FONT_XS, "FLUE H", C_SUB);
        fmt_f2(num, tel->flue_h_mm, 2, "MM");
        cv_text_align(154, 33, 66, &FONT_XS, num, !phys_subpage ? C_CYAN : C_WHITE, 2);

        cv_text(118, 48, &FONT_XS, "IMP Z0", C_SUB);
        fmt_f2(num, tel->z_c_mpa, 2, "MPA");
        cv_text_align(154, 48, 66, &FONT_XS, num, C_WHITE, 2);

        cv_text(118, 63, &FONT_XS, "SOUND C", C_SUB);
        fmt_f2(num, tel->c_sound_ms, 1, "M/S");
        cv_text_align(160, 63, 60, &FONT_XS, num,
                      (p->air_temp_c < 19.5f || p->air_temp_c > 20.5f) ? C_AMBER : C_WHITE, 2);

        cv_text(118, 78, &FONT_XS, "JET RE", C_SUB);
        fmt_int(num, (int32_t)(tel->reynolds + 0.5f));
        cv_text_align(154, 78, 66, &FONT_XS, num,
                      (tel->reynolds >= 150.0f) ? C_GREEN : C_SUB, 2);
    }

    /* RMS meter bar */
    cv_rect(229, 14, 5, 80, C_CARD);
    int32_t meter_h = (int32_t)(clampf_ui(out_rms * 2.5f, 0.0f, 1.0f) * 78.0f);
    if (meter_h > 0) {
        cv_rect(230, 93 - meter_h, 3, meter_h, (out_rms > 0.35f) ? C_AMBER : C_GREEN);
    }

    static const char *const PHYS_SUB[3] = {
        "1/3 JET & VORTEX", "2/3 LOSS & MEDIUM", "3/3 ROOM & THERM"
    };
    cv_text(6, 101, &FONT_XS, PHYS_SUB[phys_subpage < 3u ? phys_subpage : 0u], sub_col);
    cv_text_align(120, 101, 114, &FONT_XS, "FX:PAGE  SEL:PIPE", C_SUB, 2);

    cv_blit(0u, 15u);
}

static void draw_arp_canvas(float rms_disp) {
    static const char *const RATES[4] = {"1/4", "1/8", "1/16", "1/32"};
    static const char *const DIRS[4]  = {"UP", "DOWN", "UP-DN", "RANDOM"};
    uint8_t notes[128], vels[128];
    char b[44], nb[12];
    cv_begin(240u, 114u, C_BG);

    cv_text(8, 4, &FONT_XS, "ARPEGGIATOR", C_CYAN);
    if (!grv_arp.enabled) {
        cv_text_align(104, 4, 116, &FONT_XS, "OFF - TAP ARP ENABLE", C_SUB, 2);
    } else if (grv_arp.hold) {
        cv_text_align(104, 4, 116, &FONT_XS, grv_arp.latched ? "ON - CHORD LATCHED" : "ON - HOLD ARMED", C_AMBER, 2);
    } else {
        cv_text_align(104, 4, 116, &FONT_XS, "ON - LIVE KEYS", C_GREEN, 2);
    }

    uint32_t count = grv_arp_collect_notes(notes, vels);
    cv_rect(8, 16, 214, 78, C_CARD);
    cv_line(8, 16, 221, 16, C_BORDER);
    cv_line(8, 93, 221, 93, C_BORDER);

    if (count > 0u) {
        uint32_t show = (count > 16u) ? 16u : count;
        uint8_t lo = notes[0], hi = notes[show - 1u];
        int32_t span = (int32_t)hi - (int32_t)lo;
        if (span < 12) span = 12;
        int32_t slot_w = 200 / (int32_t)show;
        if (slot_w > 24) slot_w = 24;
        int32_t bar_w = (slot_w > 6) ? (slot_w - 3) : slot_w;
        int32_t x_start = 15 + (200 - (int32_t)show * slot_w) / 2;

        for (uint32_t i = 0; i < show; i++) {
            int32_t bx = x_start + (int32_t)i * slot_w;
            int32_t h  = 14 + (((int32_t)notes[i] - (int32_t)lo) * 44) / span;
            if (h > 58) h = 58;
            int32_t by = 88 - h;
            uint8_t is_step = (grv_arp.enabled && grv_arp.started && grv_arp.cur_idx == (uint8_t)i);
            uint8_t gate_open = (is_step && grv_arp.note != 0xFFu);
            cv_rect(bx, by, bar_w, h, gate_open ? C_GREEN : (is_step ? C_CYAN_DK : C_WALL));
            cv_rect(bx, by, bar_w, 2, is_step ? C_WHITE : C_CYAN);
            if (is_step || show <= 6u) {
                fmt_note_name(nb, notes[i]);
                cv_text_align(bx - 4, by - 9, bar_w + 8, &FONT_XS, nb, is_step ? C_WHITE : C_SUB, 1);
            }
        }
    } else {
        cv_text_align(12, 30, 206, &FONT_XS,
                      grv_arp.enabled ? "HOLD KEYS TO ARPEGGIATE" : "TAP ARP BUTTON TO ENABLE",
                      grv_arp.enabled ? C_WHITE : C_SUB, 1);
        str_cpy(b, RATES[grv_arp.rate & 3u], sizeof b);
        str_cpy(b + str_len(b), "  ", sizeof b - str_len(b));
        str_cpy(b + str_len(b), DIRS[grv_arp.mode & 3u], sizeof b - str_len(b));
        str_cpy(b + str_len(b), "  ", sizeof b - str_len(b));
        fmt_int(nb, (int32_t)grv_arp.octaves + 1);
        str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
        str_cpy(b + str_len(b), "OCT  GATE ", sizeof b - str_len(b));
        fmt_int(nb, ((int32_t)grv_arp.gate + 1) * 25);
        str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
        str_cpy(b + str_len(b), "%", sizeof b - str_len(b));
        cv_text_align(12, 50, 206, &FONT_XS, b, C_CYAN, 1);
        cv_text_align(12, 70, 206, &FONT_XS, "100% GATE = LEGATO WIND SLUR", C_SUB, 1);
    }

    cv_text(8, 101, &FONT_XS, arp_subpage ? "2/2 GROOVE / SYNC" : "1/2 NOTES", C_CYAN);
    cv_text_align(116, 101, 106, &FONT_XS, "ALGO:PAGE", C_SUB, 2);

    cv_rect(229, 16, 5, 78, C_CARD);
    int32_t meter_h = (int32_t)(clampf_ui(rms_disp * 2.5f, 0.0f, 1.0f) * 76.0f);
    if (meter_h > 0) {
        cv_rect(230, 93 - meter_h, 3, meter_h, (rms_disp > 0.35f) ? C_AMBER : C_GREEN);
    }
    cv_blit(0u, 15u);
}

static void draw_seq_canvas(void) {
    char nb0[12], nb1[12], tb[12];
    cv_begin(240u, 114u, C_BG);

    uint8_t first = grv_step_first(&set.grv);
    uint32_t sv   = seq_voice_idx();
    for (uint32_t p = 0; p < 8u; p++) {
        int32_t tx = 4 + (int32_t)p * 25;
        uint8_t cur_pg = ((uint32_t)(first >> 4) == p);
        uint8_t in_len = (p * 16u < set.grv.seq_len);
        uint16_t bg = cur_pg ? C_CYAN : (in_len ? C_CARD : C_BG);
        uint16_t fg = cur_pg ? C_BG : (in_len ? C_WHITE : C_BORDER);
        cv_rect(tx, 2, 23, 12, bg);
        if (!cur_pg && !in_len) {
            cv_line(tx, 2, tx + 22, 2, C_CARD);
            cv_line(tx, 13, tx + 22, 13, C_CARD);
        }
        tb[0] = 'B';
        tb[1] = (char)('1' + p);
        tb[2] = 0;
        cv_text_align(tx, 5, 23, &FONT_XS, tb, fg, 1);
    }
    tb[0] = 'L';
    fmt_int(tb + 1, (int32_t)set.grv.seq_len);
    cv_text_align(203, 5, 33, &FONT_XS, tb,
                  (grv_clk.playing && grv_clk.length != set.grv.seq_len) ? C_AMBER : C_SUB, 2);

    /* 4x4 grid of 16 steps with stacked 2-voice notes (Row 1 = Pipe 1, Row 2 = Pipe 2) */
    for (uint32_t i = 0; i < 16u; i++) {
        uint8_t step = (uint8_t)(first + i);
        int32_t x = 4 + (int32_t)(i & 3u) * 59;
        int32_t y = 18 + (int32_t)(i >> 2) * 23;
        const AeroStep *st0 = &set.grv.steps[0][step];
        const AeroStep *st1 = &set.grv.steps[1][step];
        const AeroStep *ste = (sv == 0u) ? st0 : st1;
        uint8_t on0  = (st0->velocity > 0u);
        uint8_t on1  = (st1->velocity > 0u);
        uint8_t on   = on0 || on1;
        uint8_t head = (grv_clk.playing && grv_clk.cur_step == step);
        uint8_t sel  = (step == grv_cursor);
        int32_t lk   = grv_find_lock(&set.grv, step);
        uint8_t tied = (set.edit_target == EDIT_BOTH)
                     ? (((st0->flags | st1->flags) >> 7) & 1u)
                     : ((ste->flags >> 7) & 1u);

        uint16_t bg = on ? ((lk >= 0) ? RGB(24, 62, 86) : C_WALL) : C_CARD;
        cv_rect(x, y, 55, 21, bg);
        if (sel) {
            cv_line(x, y, x + 54, y, C_WHITE);
            cv_line(x, y + 20, x + 54, y + 20, C_WHITE);
            cv_line(x, y, x, y + 20, C_WHITE);
            cv_line(x + 54, y, x + 54, y + 20, C_WHITE);
        }
        if (head) {
            cv_rect(x + 1, y + 1, 53, 2, C_GREEN);
        }

        if (step + 1u >= 100u) {
            fmt_int(tb, (int32_t)(step + 1u));
        } else {
            tb[0] = (char)('0' + ((step + 1u) / 10u));
            tb[1] = (char)('0' + ((step + 1u) % 10u));
            tb[2] = 0;
        }
        cv_text(x + 3, y + 3, &FONT_XS, tb, on ? C_CYAN : C_SUB);

        if (tied && lk >= 0) cv_text(x + 3, y + 12, &FONT_XS, "TL", C_AMBER);
        else if (tied)       cv_text(x + 3, y + 12, &FONT_XS, "T",  C_AMBER);
        else if (lk >= 0)    cv_text(x + 3, y + 12, &FONT_XS, "L",  C_CYAN);

        if (on0) fmt_note_name(nb0, st0->note);
        else     str_cpy(nb0, "-", sizeof nb0);
        if (on1) fmt_note_name(nb1, st1->note);
        else     str_cpy(nb1, "-", sizeof nb1);

        uint16_t c0 = (set.edit_target == EDIT_PIPE2)
                    ? (on0 ? C_SUB : C_BORDER)
                    : (on0 ? (head ? C_WHITE : C_GREEN) : C_BORDER);
        uint16_t c1 = (set.edit_target == EDIT_PIPE1)
                    ? (on1 ? C_SUB : C_BORDER)
                    : (on1 ? (head ? C_WHITE : C_CYAN) : C_BORDER);
        cv_text_align(x + 23, y + 3,  29, &FONT_XS, nb0, c0, 2);
        cv_text_align(x + 23, y + 12, 29, &FONT_XS, nb1, c1, 2);
    }

    cv_blit(0u, 15u);
}

static void draw_seq_act_canvas(void) {
    static const char *const ACT_NAMES[GRV_ACT_COUNT] = {
        "SAVE SCENE A (SND+SEQ)", "LOAD SCENE A (SND+SEQ)",
        "SAVE SCENE B (SND+SEQ)", "LOAD SCENE B (SND+SEQ)",
        "STEP DETAILS", "RHYTHM / RECORD", "PARAM LOCKS",
        "COPY STEP", "COPY PAGE (16)", "COPY PATTERN",
        "PASTE STEP", "PASTE PAGE (16)", "PASTE PATTERN",
        "CLEAR STEP", "CLEAR PAGE (16)", "CLEAR PATTERN",
        "REPEAT TO 32", "REPEAT TO 48", "REPEAT TO 64",
        "REPEAT TO 128", "LOAD LAMOUR DUO", "LOAD NO TYPE HOOK", "STOP / REWIND"
    };
    char tb[32], nb[12];
    cv_begin(240u, 114u, C_BG);

    if (act_confirm) {
        const char *q = (act_cursor == GRV_ACT_SAVE_SCENE_A || act_cursor == GRV_ACT_SAVE_SCENE_B)
                      ? "OVERWRITE SCENE SLOT?"
                      : (act_cursor == GRV_ACT_LOAD_SCENE_A || act_cursor == GRV_ACT_LOAD_SCENE_B)
                      ? "LOAD SCENE (SND+SEQ)?"
                      : "REPLACE PATTERN DATA?";
        cv_text(6, 3, &FONT_XS, q, C_AMBER);
    } else {
        cv_text(6, 3, &FONT_XS, "SEQ ACTIONS", C_CYAN);
        str_cpy(tb, (set.edit_target == EDIT_PIPE1) ? ">P1 S" :
                    (set.edit_target == EDIT_PIPE2) ? ">P2 S" : "1+2 S", sizeof tb);
        fmt_int(nb, (int32_t)grv_cursor + 1);
        str_cpy(tb + str_len(tb), nb, sizeof tb - str_len(tb));
        str_cpy(tb + str_len(tb), grv_clip.ready ? " CLIP:" : " NO CLIP", sizeof tb - str_len(tb));
        if (grv_clip.ready) {
            fmt_int(nb, (int32_t)grv_clip.count);
            str_cpy(tb + str_len(tb), nb, sizeof tb - str_len(tb));
        }
        cv_text_align(82, 3, 152, &FONT_XS, tb, C_SUB, 2);
    }

    uint32_t first = (act_cursor < 2u) ? 0u : (act_cursor > GRV_ACT_COUNT - 4u) ? (GRV_ACT_COUNT - 5u) : (act_cursor - 2u);
    for (uint32_t r = 0; r < 5u; r++) {
        uint32_t at = first + r;
        int32_t y = 16 + (int32_t)r * 17;
        uint8_t sel = (at == act_cursor);
        cv_rect(6, y, 228, 15, sel ? C_WALL : C_CARD);
        cv_text(12, y + 4, &FONT_XS, ACT_NAMES[at], sel ? C_CYAN : C_SUB);
        if (at <= GRV_ACT_LOAD_SCENE_B) {
            uint32_t sl = (at >= GRV_ACT_SAVE_SCENE_B) ? 1u : 0u;
            uint8_t occ = (scene_used_mask >> sl) & 1u;
            uint8_t is_load = (at == GRV_ACT_LOAD_SCENE_A || at == GRV_ACT_LOAD_SCENE_B) ? 1u : 0u;
            const char *st_lbl = occ ? (is_load ? "READY" : "SAVED") : "EMPTY";
            uint16_t st_col    = occ ? (is_load ? C_CYAN : C_GREEN) : C_BORDER;
            cv_text_align(172, y + 4, 56, &FONT_XS, st_lbl, st_col, 2);
        }
    }

    cv_text_align(6, 104, 228, &FONT_XS,
                  act_confirm ? "SAVE:CONFIRM   HOME:CANCEL" : "SEL:ACTION  PRESET:STEP  SAVE:DO",
                  act_confirm ? C_AMBER : C_SUB, 1);
    cv_blit(0u, 15u);
}

static void fmt_step_num_3(char *out, uint8_t step) {
    uint32_t s1 = (uint32_t)step + 1u;
    out[0] = 'S';
    if (s1 >= 100u) {
        fmt_int(out + 1, (int32_t)s1);
    } else {
        out[1] = (char)('0' + (s1 / 10u));
        out[2] = (char)('0' + (s1 % 10u));
        out[3] = 0;
    }
}

static void draw_seq_strip(uint32_t now_ms) {
    static const char *const SEQ_PG[5] = {
        "1/5 BASIC", "2/5 DETAIL", "3/5 RHYTHM", "4/5 P-LOCK", "5/5 SYNC"
    };
    char b[32], nb[12], nb2[12];
    cv_begin(240u, 19u, C_CARD);

    if (ui_notice && (int32_t)(ui_notice_until - now_ms) > 0) {
        cv_text_align(6, 6, 228, &FONT_XS, ui_notice, C_AMBER, 1);
    } else {
        if (set.edit_target == EDIT_PIPE1) {
            cv_text(5, 6, &FONT_XS, ">P1", C_GREEN);
        } else if (set.edit_target == EDIT_PIPE2) {
            cv_text(5, 6, &FONT_XS, ">P2", C_CYAN);
        } else {
            cv_text(5, 6, &FONT_XS, "1+2", C_CYAN);
        }
        cv_text(27, 6, &FONT_XS, SEQ_PG[seq_subpage < 5u ? seq_subpage : 0u], C_WHITE);

        uint8_t s_idx = (seq_subpage == 0u && grv_step_follow && grv_clk.playing)
                      ? grv_clk.cur_step : grv_cursor;
        int32_t lk = grv_find_lock(&set.grv, s_idx);

        if (grv_clk.countdown > 0u) {
            str_cpy(b, "COUNT ", sizeof b);
            fmt_int(nb, (int32_t)((grv_clk.countdown + 3u) / 4u));
            str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
            cv_text_align(96, 6, 139, &FONT_XS, b, C_AMBER, 2);
        } else if (grv_writing) {
            uint32_t sv = seq_voice_idx();
            const AeroStep *st = &set.grv.steps[sv][s_idx];
            str_cpy(b, grv_clk.playing ? "REC " : "STEP ", sizeof b);
            fmt_step_num_3(nb, s_idx);
            str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
            str_cpy(b + str_len(b), " ", sizeof b - str_len(b));
            fmt_note_name(nb, st->velocity ? st->note : grv_selected_note[sv]);
            str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
            cv_text_align(96, 6, 139, &FONT_XS, b, C_AMBER, 2);
        } else if (set.edit_target == EDIT_BOTH) {
            const AeroStep *s0 = &set.grv.steps[0][s_idx];
            const AeroStep *s1 = &set.grv.steps[1][s_idx];
            uint8_t tied = ((s0->flags | s1->flags) >> 7) & 1u;
            fmt_step_num_3(b, s_idx);
            str_cpy(b + str_len(b), " ", sizeof b - str_len(b));
            if (s0->velocity) fmt_note_name(nb, s0->note);
            else              str_cpy(nb, "--", sizeof nb);
            if (s1->velocity) fmt_note_name(nb2, s1->note);
            else              str_cpy(nb2, "--", sizeof nb2);
            str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
            str_cpy(b + str_len(b), "/", sizeof b - str_len(b));
            str_cpy(b + str_len(b), nb2, sizeof b - str_len(b));
            if (tied && lk >= 0) str_cpy(b + str_len(b), " TL", sizeof b - str_len(b));
            else if (tied)       str_cpy(b + str_len(b), " T",  sizeof b - str_len(b));
            else if (lk >= 0)    str_cpy(b + str_len(b), " L",  sizeof b - str_len(b));
            cv_text_align(96, 6, 139, &FONT_XS, b,
                          (s0->velocity || s1->velocity) ? C_CYAN : C_SUB, 2);
        } else {
            uint32_t sv = seq_voice_idx();
            const AeroStep *st = &set.grv.steps[sv][s_idx];
            uint8_t tied = (st->flags >> 7) & 1u;
            fmt_step_num_3(b, s_idx);
            str_cpy(b + str_len(b), " ", sizeof b - str_len(b));
            if (st->velocity > 0u) {
                fmt_note_name(nb, st->note);
                str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
                str_cpy(b + str_len(b), " V", sizeof b - str_len(b));
                fmt_int(nb, (int32_t)st->velocity);
                str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
                if (tied && lk >= 0) str_cpy(b + str_len(b), " TL", sizeof b - str_len(b));
                else if (tied)       str_cpy(b + str_len(b), " T",  sizeof b - str_len(b));
                else if (lk >= 0)    str_cpy(b + str_len(b), " L",  sizeof b - str_len(b));
                cv_text_align(96, 6, 139, &FONT_XS, b, (sv == 0u) ? C_GREEN : C_CYAN, 2);
            } else {
                if (seq_subpage == 0u && grv_step_follow && grv_clk.playing) {
                    str_cpy(b + str_len(b), "---", sizeof b - str_len(b));
                } else {
                    str_cpy(b + str_len(b), "--- (", sizeof b - str_len(b));
                    fmt_note_name(nb, grv_selected_note[sv]);
                    str_cpy(b + str_len(b), nb, sizeof b - str_len(b));
                    str_cpy(b + str_len(b), ")", sizeof b - str_len(b));
                }
                if (lk >= 0) str_cpy(b + str_len(b), " L", sizeof b - str_len(b));
                cv_text_align(96, 6, 139, &FONT_XS, b, C_SUB, 2);
            }
        }
    }

    cv_blit(0u, 129u);
    lcd_fill(0u, 148u, 240u, 1u, C_BORDER);
}

static uint32_t compute_seq_cv_sig(uint32_t page) {
    uint8_t first = grv_step_first(&set.grv);
    uint32_t h = (page * 2654435761u)
               ^ ((uint32_t)first << 2)
               ^ ((uint32_t)set.grv.seq_len << 9)
               ^ ((uint32_t)grv_clk.length << 17)
               ^ ((uint32_t)grv_clk.playing << 25)
               ^ ((uint32_t)set.edit_target << 26)
               ^ (grv_clk.playing ? ((uint32_t)grv_clk.cur_step * 2246822519u) : 0x5A5A5A5Au)
               ^ ((uint32_t)grv_cursor * 3266489917u)
               ^ ((uint32_t)act_cursor << 4)
               ^ ((uint32_t)act_confirm << 12)
               ^ ((uint32_t)grv_clip.ready << 13)
               ^ ((uint32_t)grv_clip.count << 18)
               ^ ((uint32_t)scene_used_mask << 22)
               ^ ((uint32_t)grv_clip.vmask << 28);
    for (uint32_t v = 0u; v < GRV_VOICES; v++) {
        for (uint32_t i = 0; i < 16u; i++) {
            const AeroStep *st = &set.grv.steps[v][first + i];
            uint32_t w = (uint32_t)st->note | ((uint32_t)st->velocity << 8) | ((uint32_t)st->flags << 16);
            h = ((h << 5) | (h >> 27)) ^ (w * 2654435761u);
        }
    }
    for (uint32_t i = 0; i < GRV_LOCKS; i++) {
        const AeroParamLock *lk = &set.grv.locks[i];
        uint32_t lw = (uint32_t)lk->step | ((uint32_t)lk->param << 8)
                    | ((uint32_t)lk->value << 16) | ((uint32_t)lk->voice << 24);
        h = ((h << 3) | (h >> 29)) ^ (lw * 1597334677u);
    }
    return h;
}

#endif /* AERO_UI_PAGES_H */
