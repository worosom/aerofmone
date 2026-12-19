/* SPDX-License-Identifier: GPL-3.0-only */
/* Animated 3D Aerophone Cutaway Boot Splash Screen ("Aerofmone"). */
#ifndef AERO_UI_SPLASH_H
#define AERO_UI_SPLASH_H

#include "aero_ui_knobs.h"

static uint32_t font_s_nib(const uint8_t *gd, uint32_t bpr, uint32_t w, uint32_t h, int32_t gx, int32_t gy) {
    if (gx < 0 || gy < 0 || (uint32_t)gx >= w || (uint32_t)gy >= h) return 0u;
    uint32_t v = gd[(uint32_t)gy * bpr + (uint32_t)gx / 2u];
    return ((uint32_t)gx & 1u) ? (v & 15u) : (v >> 4);
}

static int32_t cv_text_2x(int32_t x, int32_t y, const char *s, uint16_t c) {
    const felucca_font_t *f = &FONT_S;
    uint16_t ramp[16];
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u, a;
    for (a = 0; a < 16u; a++) {
        uint32_t boost = (a * 18u > 15u * 15u) ? 15u : ((a >= 10u) ? 15u : a);
        ramp[a] = (uint16_t)(((r * boost / 15u) << 11) | ((g * boost / 15u) << 5) | (b * boost / 15u));
    }
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s);
        uint32_t w = f->bw[gi], h = f->h, bpr = (w + 1u) / 2u;
        const uint8_t *gd = f->data + f->off[gi];
        for (uint32_t gy = 0; gy < h; gy++) {
            for (uint32_t gx = 0; gx < w; gx++) {
                uint32_t v00 = font_s_nib(gd, bpr, w, h, (int32_t)gx, (int32_t)gy);
                uint32_t v10 = font_s_nib(gd, bpr, w, h, (int32_t)gx + 1, (int32_t)gy);
                uint32_t v01 = font_s_nib(gd, bpr, w, h, (int32_t)gx, (int32_t)gy + 1);
                uint32_t v11 = font_s_nib(gd, bpr, w, h, (int32_t)gx + 1, (int32_t)gy + 1);
                int32_t px = x + 2 * ((int32_t)gx - (int32_t)f->pad);
                int32_t py = y + 2 * (int32_t)gy;
                uint32_t p00 = v00;
                uint32_t p10 = (v00 + v10 + 1u) >> 1;
                uint32_t p01 = (v00 + v01 + 1u) >> 1;
                uint32_t p11 = (v00 + v10 + v01 + v11 + 2u) >> 2;
                if (p00) cv_pset(px,     py,     ramp[p00]);
                if (p10) cv_pset(px + 1, py,     ramp[p10]);
                if (p01) cv_pset(px,     py + 1, ramp[p01]);
                if (p11) cv_pset(px + 1, py + 1, ramp[p11]);
            }
        }
        x += 2 * (int32_t)f->adv[gi] + 2;
    }
    return x;
}

static IsoPt splash_pt(float x, float y, float z) {
    IsoPt p;
    p.x = 54 + (int32_t)(x * 0.94f - y * 0.44f);
    p.y = 82 + (int32_t)(-x * 0.14f - y * 0.28f - z);
    return p;
}

static void draw_splash_screen(float prog) {
    prog = clampf_ui(prog, 0.0f, 1.0f);
    int32_t glow = (int32_t)(clampf_ui((prog - 0.25f) * 1.35f, 0.0f, 1.0f) * 56.0f);

    /* ---- Top Strip (240 x 120 at y = 0): Frame + Animated 3D Aerophone Cutaway Emblem */
    cv_begin(240u, 120u, C_BG);

    cv_line(8, 8, 20, 8, C_CYAN_DK);   cv_line(8, 8, 8, 20, C_CYAN_DK);   cv_pset(8, 8, C_CYAN);
    cv_line(219, 8, 231, 8, C_CYAN_DK); cv_line(231, 8, 231, 20, C_CYAN_DK); cv_pset(231, 8, C_CYAN);
    cv_text_align(0, 10, 240, &FONT_XS, "PHYSICAL-MODELING AEROPHONE", C_SUB, 1);

    const float x0 = 0.0f, x_flue = 30.0f, x_edge = 50.0f, x_bev = 60.0f;
    const float x_end_in = 132.0f, x_end_out = 137.0f;
    const float z_top_out = +8.0f, z_cav_top = +3.5f, z_cav_bot = -17.5f, z_bot_out = -22.0f;
    const float z_mp_in = -9.5f, z_mp_out = -14.0f, z_op_top = +0.5f, z_op_bot = -11.5f;
    const float d_mp_in = 10.0f, d_mp_out = 14.5f, d_in = 14.5f, d_out = 19.0f;

    uint16_t c_back  = RGB(10 + glow / 4, 24 + glow / 2, 40 + glow);
    uint16_t c_floor = RGB(7 + glow / 5,  16 + glow / 3, 28 + glow / 2);
    uint16_t c_end   = RGB(16 + glow / 3, 34 + (glow * 2) / 3, 52 + glow);
    uint16_t c_roof  = RGB(24, 46, 70);
    uint16_t c_cut   = RGB(44, 80, 108);

    cv_fill_quad(splash_pt(x0, d_mp_in, +3.0f), splash_pt(x_flue, d_mp_in, +1.6f),
                 splash_pt(x_flue, d_mp_in, -1.6f), splash_pt(x0, d_mp_in, -3.0f), RGB(8, 16, 26));
    cv_fill_quad(splash_pt(x_flue, d_mp_in, z_top_out), splash_pt(x_edge, d_in, z_top_out),
                 splash_pt(x_edge, d_in, z_cav_bot), splash_pt(x_flue, d_mp_in, z_mp_in), c_back);
    cv_fill_quad(splash_pt(x_edge, d_in, z_cav_top), splash_pt(x_end_in, d_in, z_cav_top),
                 splash_pt(x_end_in, d_in, z_cav_bot), splash_pt(x_edge, d_in, z_cav_bot), c_back);
    cv_fill_quad(splash_pt(x0, d_mp_in, -3.0f), splash_pt(x_flue, d_mp_in, -1.6f),
                 splash_pt(x_flue, 0.0f, -1.6f), splash_pt(x0, 0.0f, -3.0f), RGB(14, 26, 40));
    cv_fill_quad(splash_pt(x_flue, d_mp_in, z_mp_in), splash_pt(x_edge, d_in, z_cav_bot),
                 splash_pt(x_edge, 0.0f, z_cav_bot), splash_pt(x_flue, 0.0f, z_mp_in), c_floor);
    cv_fill_quad(splash_pt(x_edge, d_in, z_cav_bot), splash_pt(x_end_in, d_in, z_cav_bot),
                 splash_pt(x_end_in, 0.0f, z_cav_bot), splash_pt(x_edge, 0.0f, z_cav_bot), c_floor);

    cv_fill_quad(splash_pt(x_end_in, d_in, z_op_top), splash_pt(x_end_in, 0.0f, z_op_top),
                 splash_pt(x_end_in, 0.0f, z_op_bot), splash_pt(x_end_in, d_in, z_op_bot), RGB(4, 8, 14));
    cv_fill_quad(splash_pt(x_end_in, d_in, z_cav_top), splash_pt(x_end_in, 0.0f, z_cav_top),
                 splash_pt(x_end_in, 0.0f, z_op_top), splash_pt(x_end_in, d_in, z_op_top), c_end);
    cv_fill_quad(splash_pt(x_end_in, d_in, z_op_bot), splash_pt(x_end_in, 0.0f, z_op_bot),
                 splash_pt(x_end_in, 0.0f, z_cav_bot), splash_pt(x_end_in, d_in, z_cav_bot), c_end);
    cv_line_p(splash_pt(x_end_in, d_in, z_op_top), splash_pt(x_end_in, d_in, z_op_bot), C_CYAN);
    cv_line_p(splash_pt(x_end_in, d_in, z_op_bot), splash_pt(x_end_in, 0.0f, z_op_bot), C_CYAN);

    float jet_x = clampf_ui(prog * 2.4f, 0.0f, 1.0f);
    if (jet_x > 0.05f) {
        float x_w = x0 + clampf_ui(jet_x * 1.6f, 0.0f, 1.0f) * x_flue;
        cv_fill_quad(splash_pt(x0, 6.5f, +0.9f), splash_pt(x_w, 6.5f, +0.7f),
                     splash_pt(x_w, 2.0f, -0.7f), splash_pt(x0, 2.0f, -0.9f), C_CYAN);
    }
    if (jet_x > 0.55f) {
        float j_u = clampf_ui((jet_x - 0.55f) * 2.22f, 0.0f, 1.0f);
        float x_j = x_flue + j_u * (x_edge - x_flue);
        cv_fill_quad(splash_pt(x_flue, 6.5f, 0.0f), splash_pt(x_j, 6.5f, 0.0f),
                     splash_pt(x_j, 1.5f, 0.0f), splash_pt(x_flue, 1.5f, 0.0f), C_GREEN);
    }
    if (prog > 0.42f) {
        float w_u = clampf_ui((prog - 0.42f) * 1.72f, 0.0f, 1.0f);
        cv_line_p(splash_pt(x_edge, 4.0f, -0.5f),
                  splash_pt(x_edge + 38.0f * w_u, 5.0f, -8.5f), C_GREEN);
        cv_line_p(splash_pt(x_edge, 2.5f, -0.5f),
                  splash_pt(x_edge + 30.0f * w_u, 3.0f, -6.0f), C_CYAN);
        if (w_u > 0.25f) {
            cv_line_p(splash_pt(x_end_out + 5.0f, 3.0f, -1.5f),
                      splash_pt(x_end_out + 6.5f, 3.0f, -9.5f), C_CYAN);
        }
        if (w_u > 0.55f) {
            cv_line_p(splash_pt(x_end_out + 10.5f, 3.0f, +0.5f),
                      splash_pt(x_end_out + 12.5f, 3.0f, -11.5f), C_CYAN);
        }
        if (w_u > 0.80f) {
            cv_line_p(splash_pt(x_end_out + 16.5f, 3.0f, +2.5f),
                      splash_pt(x_end_out + 18.5f, 3.0f, -13.5f), C_CYAN_DK);
        }
    }

    cv_fill_quad(splash_pt(x0, d_mp_out, z_top_out), splash_pt(x_flue, d_mp_out, z_top_out),
                 splash_pt(x_flue, 0.0f, z_top_out), splash_pt(x0, 0.0f, z_top_out), c_roof);
    cv_fill_quad(splash_pt(x_flue, d_mp_out, z_top_out), splash_pt(x_edge, d_out, z_top_out),
                 splash_pt(x_edge, d_in, z_top_out), splash_pt(x_flue, d_mp_in, z_top_out), c_roof);
    cv_fill_quad(splash_pt(x_edge, d_out, z_top_out), splash_pt(x_end_out, d_out, z_top_out),
                 splash_pt(x_end_out, 0.0f, z_top_out), splash_pt(x_edge, 0.0f, z_top_out), c_roof);

    IsoPt lb_bt = splash_pt(x_edge, d_in, -0.4f), lb_ft = splash_pt(x_edge, 0.0f, -0.4f);
    IsoPt lb_br = splash_pt(x_bev, d_in, z_top_out), lb_fr = splash_pt(x_bev, 0.0f, z_top_out);
    cv_fill_quad(lb_bt, lb_br, lb_fr, lb_ft, RGB(38, 82, 114));
    cv_line_p(lb_bt, lb_br, C_CYAN);
    cv_line_p(lb_bt, lb_ft, C_WHITE);

    if (prog > 0.42f) {
        cv_line_p(splash_pt(x_edge - 0.5f, 4.5f, +0.4f),
                  splash_pt(x_edge + 4.5f, 5.0f, z_top_out + 7.0f), C_AMBER);
        cv_line_p(splash_pt(x_edge - 0.5f, 2.5f, +0.4f),
                  splash_pt(x_edge + 3.5f, 3.0f, z_top_out + 5.5f), C_AMBER);
    }

    cv_fill_quad(splash_pt(x0, d_mp_out, z_top_out), splash_pt(x0, 0.0f, z_top_out),
                 splash_pt(x0, 0.0f, +3.0f), splash_pt(x0, d_mp_out, +3.0f), RGB(18, 34, 52));
    cv_fill_quad(splash_pt(x0, d_mp_in, +3.0f), splash_pt(x0, 0.0f, +3.0f),
                 splash_pt(x0, 0.0f, -3.0f), splash_pt(x0, d_mp_in, -3.0f), RGB(4, 8, 14));
    cv_fill_quad(splash_pt(x0, d_mp_out, -3.0f), splash_pt(x0, 0.0f, -3.0f),
                 splash_pt(x0, 0.0f, z_mp_out), splash_pt(x0, d_mp_out, z_mp_out), RGB(18, 34, 52));
    IsoPt a0 = splash_pt(x0 - 10.0f, 4.0f, 0.0f), a1 = splash_pt(x0 - 1.5f, 4.0f, 0.0f);
    cv_line_p(a0, a1, C_CYAN);
    cv_line(a1.x - 3, a1.y - 2, a1.x, a1.y, C_CYAN);
    cv_line(a1.x - 3, a1.y + 3, a1.x, a1.y, C_CYAN);

    IsoPt u0 = splash_pt(x0, 0.0f, z_top_out), u1 = splash_pt(x_flue, 0.0f, z_top_out);
    IsoPt u2 = splash_pt(x_flue, 0.0f, +1.6f), u3 = splash_pt(x0, 0.0f, +3.0f);
    cv_fill_quad(u0, u1, u2, u3, c_cut);
    cv_line_p(u0, u1, C_CYAN); cv_line_p(u1, u2, C_CYAN);
    cv_line_p(u2, u3, C_CYAN); cv_line_p(u3, u0, C_CYAN);

    IsoPt f_tl = splash_pt(x0, 0.0f, -3.0f),     f_tr  = splash_pt(x_flue, 0.0f, -1.6f);
    IsoPt f_dp = splash_pt(x_flue, 0.0f, z_mp_in), f_bl = splash_pt(x0, 0.0f, z_mp_out);
    IsoPt f_bm = splash_pt(x_flue, 0.0f, z_mp_out);
    IsoPt b_il = splash_pt(x_edge, 0.0f, z_cav_bot), b_ir = splash_pt(x_end_in, 0.0f, z_cav_bot);
    IsoPt b_or = splash_pt(x_end_out, 0.0f, z_cav_bot);
    IsoPt b_obr = splash_pt(x_end_out, 0.0f, z_bot_out), b_obl = splash_pt(x_edge, 0.0f, z_bot_out);
    IsoPt e_bl = splash_pt(x_end_in, 0.0f, z_op_bot), e_br = splash_pt(x_end_out, 0.0f, z_op_bot);
    cv_fill_quad(f_tl, f_tr, f_bm, f_bl, c_cut);
    cv_fill_quad(f_dp, b_il, b_obl, f_bm, c_cut);
    cv_fill_quad(b_il, b_or, b_obr, b_obl, c_cut);
    cv_fill_quad(e_bl, e_br, b_or, b_ir, c_cut);
    cv_line_p(f_bl, f_tl, C_CYAN); cv_line_p(f_tl, f_tr, C_CYAN);
    cv_line_p(f_tr, f_dp, C_CYAN); cv_line_p(f_dp, b_il, C_CYAN);
    cv_line_p(b_il, b_ir, C_CYAN); cv_line_p(b_ir, e_bl, C_CYAN);
    cv_line_p(e_bl, e_br, C_CYAN); cv_line_p(e_br, b_obr, C_CYAN);
    cv_line_p(b_obr, b_obl, C_CYAN); cv_line_p(b_obl, f_bm, C_CYAN);
    cv_line_p(f_bm, f_bl, C_CYAN);

    IsoPt t_tip = splash_pt(x_edge, 0.0f, -0.4f);
    IsoPt t_bt  = splash_pt(x_bev, 0.0f, z_top_out), t_bb = splash_pt(x_bev, 0.0f, z_cav_top);
    IsoPt t_ot  = splash_pt(x_end_out, 0.0f, z_top_out);
    IsoPt t_ic  = splash_pt(x_end_in, 0.0f, z_cav_top), t_oc = splash_pt(x_end_out, 0.0f, z_cav_top);
    IsoPt e_tl  = splash_pt(x_end_in, 0.0f, z_op_top), e_tr = splash_pt(x_end_out, 0.0f, z_op_top);
    cv_fill_tri(t_tip, t_bt, t_bb, c_cut);
    cv_fill_quad(t_bt, t_ot, t_oc, t_bb, c_cut);
    cv_fill_quad(t_ic, t_oc, e_tr, e_tl, c_cut);
    cv_line_p(t_tip, t_bt, C_CYAN); cv_line_p(t_bt, t_ot, C_CYAN);
    cv_line_p(t_ot, e_tr, C_CYAN);  cv_line_p(e_tr, e_tl, C_CYAN);
    cv_line_p(e_tl, t_ic, C_CYAN);  cv_line_p(t_ic, t_bb, C_CYAN);
    cv_line_p(t_bb, t_tip, C_CYAN); cv_pset(t_tip.x, t_tip.y, C_WHITE);

    cv_blit(0u, 0u);

    /* ---- Bottom Strip (240 x 120 at y = 120): "Aerofmone" Logotype & Specs */
    cv_begin(240u, 120u, C_BG);

    int32_t sx = cv_text_2x(42, 10, "Aero", RGB(10, 36, 52));
    cv_text_2x(sx, 10, "fmone", RGB(10, 36, 52));
    int32_t nx = cv_text_2x(40, 8, "Aero", C_CYAN);
    cv_text_2x(nx, 8, "fmone", C_WHITE);

    int32_t span = 24 + (int32_t)(prog * 68.0f + 0.5f);
    cv_line(120 - span, 49, 115, 49, C_CYAN_DK);
    cv_line(125, 49, 120 + span, 49, C_CYAN_DK);
    cv_rect(119, 48, 3, 3, C_AMBER);

    cv_text_align(0, 60, 240, &FONT_XS, "SI STROUHAL JET * WDF RESONATOR", C_SUB, 1);
    cv_text_align(0, 75, 240, &FONT_XS, "M-VAVE FM-1 // 2X OVERSAMPLED", RGB(68, 92, 114), 1);

    cv_rect(52, 95, 136, 3, C_CARD);
    int32_t fill_w = (int32_t)(prog * 136.0f + 0.5f);
    if (fill_w > 0) {
        cv_rect(52, 95, fill_w, 3, (prog > 0.75f) ? C_GREEN : C_CYAN);
    }
    cv_line(8, 111, 20, 111, C_CYAN_DK);   cv_line(8, 99, 8, 111, C_CYAN_DK);   cv_pset(8, 111, C_CYAN);
    cv_line(219, 111, 231, 111, C_CYAN_DK); cv_line(231, 99, 231, 111, C_CYAN_DK); cv_pset(231, 111, C_CYAN);

    cv_blit(0u, 120u);
}

#endif /* AERO_UI_SPLASH_H */
