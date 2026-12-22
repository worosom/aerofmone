/* SPDX-License-Identifier: GPL-3.0-only */
/* Common UI primitives, header, 3D isometric bore cutaway & dual-voice telemetry strip. */
#ifndef AERO_UI_BORE_H
#define AERO_UI_BORE_H

#include "aero_synth.h"

#define C_BG      RGB(8, 10, 14)
#define C_CARD    RGB(16, 22, 30)
#define C_WALL    RGB(30, 44, 58)
#define C_BORDER  RGB(44, 62, 82)
#define C_CYAN    RGB(64, 216, 240)
#define C_CYAN_DK RGB(20, 76, 94)
#define C_AMBER   RGB(255, 180, 48)
#define C_GREEN   RGB(96, 232, 128)
#define C_SUB     RGB(120, 136, 156)

static void cv_text_align(int32_t x, int32_t y, int32_t w, const felucca_font_t *f,
                          const char *s, uint16_t c, int align) {
    int32_t tw = text_w(f, s), tx = x;
    if (align == 1) tx = x + (w - tw) / 2;
    else if (align == 2) tx = x + w - tw;
    cv_text(tx, y, f, s, c);
}

static void cv_knob_cell(int32_t x, int32_t y, const char *lbl, const char *val, uint16_t vc) {
    cv_rect(x, y, 114, 41, C_CARD);
    cv_text_align(x + 6, y + 4, 102, &FONT_XS, lbl, C_SUB, 0);
    cv_text_align(x + 6, y + 18, 102, &FONT_S, val, vc, 2);
}

typedef struct { int32_t x, y; } IsoPt;

static int32_t iso_ox = 34, iso_oy = 70;   /* screen origin of the cutaway (moved for the second pipe's vessel) */

static IsoPt iso_pt(float x, float y, float z) {
    IsoPt p;
    p.x = iso_ox + (int32_t)(x * 0.92f - y * 0.44f);
    p.y = iso_oy + (int32_t)(-x * 0.14f - y * 0.28f - z);
    return p;
}

static void cv_fill_tri(IsoPt a, IsoPt b, IsoPt c, uint16_t col) {
    if (a.y > b.y) { IsoPt t = a; a = b; b = t; }
    if (a.y > c.y) { IsoPt t = a; a = c; c = t; }
    if (b.y > c.y) { IsoPt t = b; b = c; c = t; }
    int32_t total_h = c.y - a.y;
    if (total_h <= 0) return;
    for (int32_t y = a.y; y <= c.y; y++) {
        int second = (y > b.y || b.y == a.y);
        int32_t seg_h = second ? (c.y - b.y) : (b.y - a.y);
        if (seg_h <= 0) seg_h = 1;
        int32_t x1 = a.x + ((c.x - a.x) * (y - a.y)) / total_h;
        int32_t x2 = second ? (b.x + ((c.x - b.x) * (y - b.y)) / seg_h)
                            : (a.x + ((b.x - a.x) * (y - a.y)) / seg_h);
        if (x1 > x2) { int32_t t = x1; x1 = x2; x2 = t; }
        cv_rect(x1, y, x2 - x1 + 1, 1, col);
    }
}

static void cv_fill_quad(IsoPt a, IsoPt b, IsoPt c, IsoPt d, uint16_t col) {
    cv_fill_tri(a, b, c, col);
    cv_fill_tri(a, c, d, col);
}

static void cv_line_p(IsoPt a, IsoPt b, uint16_t col) {
    cv_line(a.x, a.y, b.x, b.y, col);
}

static void draw_header(uint32_t page, int8_t oct, uint8_t hold, uint8_t ch, uint8_t dirty_flag) {
    char b[24];
    uint8_t p0 = set.pipe[0].preset < NPRESET ? set.pipe[0].preset : 0u;
    uint8_t p1 = set.pipe[1].preset < NPRESET ? set.pipe[1].preset : 0u;
    uint16_t pc = C_CYAN;
    cv_begin(240u, 14u, C_CARD);

    if (set.edit_target == EDIT_PIPE1) {
        str_cpy(b, "1:", sizeof b);
        str_cpy(b + 2, PRESETS[p0].name, sizeof b - 2u);
        pc = C_GREEN;
    } else if (set.edit_target == EDIT_PIPE2) {
        str_cpy(b, "2:", sizeof b);
        str_cpy(b + 2, PRESETS[p1].name, sizeof b - 2u);
        pc = C_CYAN;
    } else if (p0 == p1) {
        str_cpy(b, "1+2:", sizeof b);
        str_cpy(b + 4, PRESETS[p0].name, sizeof b - 4u);
        pc = C_CYAN;
    } else {
        str_cpy(b, "1:", sizeof b);
        str_cpy(b + str_len(b), PRESET_SHORT[p0], sizeof b - str_len(b));
        str_cpy(b + str_len(b), " 2:", sizeof b - str_len(b));
        str_cpy(b + str_len(b), PRESET_SHORT[p1], sizeof b - str_len(b));
        pc = C_CYAN;
    }
    cv_text_align(4, 3, 78, &FONT_XS, b, pc, 0);

    static const char *const PG[9] = {"BORE", "EDIT", "ENV", "LFO", "FX", "ARP", "SEQ", "GLO", "ACT"};
    if (grv_writing) {
        cv_text_align(84, 3, 42, &FONT_XS, "REC", C_AMBER, 1);
    } else if (hold) {
        cv_text_align(84, 3, 42, &FONT_XS, "HOLD", C_AMBER, 1);
    } else if (page == PAGE_BORE && grv_clk.playing) {
        cv_text_align(84, 3, 42, &FONT_XS, "PLAY", C_GREEN, 1);
    } else if (page == PAGE_BORE && grv_arp.enabled) {
        cv_text_align(84, 3, 42, &FONT_XS, "ARP", C_CYAN, 1);
    } else if (page == PAGE_BORE && set.voice_mode == VMODE_LAYER) {
        cv_text_align(84, 3, 42, &FONT_XS, "LAYER", C_GREEN, 1);
    } else if (page == PAGE_BORE && set.voice_mode == VMODE_MONO) {
        cv_text_align(84, 3, 42, &FONT_XS, "MONO", C_AMBER, 1);
    } else if (page == PAGE_GLO) {
        cv_text_align(84, 3, 42, &FONT_XS, glo_subpage ? "GLO 2" : "GLO 1",
                      glo_subpage ? C_AMBER : C_GREEN, 1);
    } else {
        cv_text_align(84, 3, 42, &FONT_XS, PG[page < 9u ? page : 0u],
                      (page == PAGE_PHYS || page == PAGE_BODY || page == PAGE_LFO) ? C_CYAN : C_SUB, 1);
    }

    if (page == PAGE_SEQ || page == PAGE_SEQ_ACT) {
        uint8_t pg = (grv_step_first(&set.grv) >> 4) + 1u;
        b[0] = 'P'; b[1] = (char)('0' + pg); b[2] = '/';
        b[3] = (char)('0' + (set.grv.seq_len >> 4)); b[4] = 0;
        cv_text_align(128, 3, 36, &FONT_XS, b, C_CYAN, 1);
    } else {
        b[0] = 'O'; b[1] = oct < 0 ? '-' : '+'; b[2] = (char)('0' + (oct < 0 ? -oct : oct)); b[3] = 0;
        cv_text_align(128, 3, 36, &FONT_XS, b, oct ? C_WHITE : C_SUB, 1);
    }

    if (grv_clk.playing || page == PAGE_ARP || page == PAGE_SEQ) {
        uint32_t bpm = grv_using_ext_clock(&set.grv) ? grv_clk.measured_tempo : set.grv.tempo;
        if (grv_using_ext_clock(&set.grv) && bpm == 0u) {
            str_cpy(b, "EXT", sizeof b);
        } else {
            fmt_int(b, (int32_t)bpm);
            str_cpy(b + str_len(b), "BPM", sizeof b - str_len(b));
        }
        cv_text_align(168, 3, 56, &FONT_XS, b, grv_clk.playing ? C_GREEN : C_SUB, 2);
    } else {
        if (ch == 0u) str_cpy(b, "OMNI", sizeof b);
        else { b[0] = 'C'; b[1] = 'H'; fmt_int(b + 2, (int32_t)ch); }
        cv_text_align(168, 3, 56, &FONT_XS, b, C_SUB, 2);
    }

    if (dirty_flag) cv_rect(230, 4, 5, 5, C_AMBER);
    cv_blit(0u, 0u);
    lcd_fill(0u, 14u, 240u, 1u, C_BORDER);
}

/* One pipe's isometric cutaway at the current iso origin; labels = 0 leaves the callouts out (the vessel behind) */
static void bore_draw_vessel(const AeroTelemetry *tel, const AeroParams *p, float pipe_rms, uint8_t labels) {
    float alpha   = clampf_ui(p->aperture_ratio, 0.00f, 1.00f);
    float loss    = clampf_ui(p->wall_loss, 0.0f, 1.0f);
    float x0      = 0.0f;
    float x_flue  = 32.0f;
    float win_len = clampf_ui(9.0f + p->window_mm * 1.7f, 13.0f, 30.0f);
    float x_edge  = x_flue + win_len;

    float t_wall  = clampf_ui(2.6f + p->wall_thick_mm * 0.42f, 3.2f, 7.2f);
    float bev_len = clampf_ui(6.0f + p->wall_thick_mm * 0.60f, 7.0f, 13.5f);
    float x_bev   = x_edge + bev_len;

    float cav_len  = clampf_ui(32.0f + clampf_ui(tel->cav_len_mm, 15.0f, 420.0f) * 0.22f, 36.0f, 120.0f);
    float x_end_in = x_edge + cav_len;
    if (x_end_in < x_bev + 14.0f) x_end_in = x_bev + 14.0f;
    float x_end_out = x_end_in + t_wall;

    /* Vertical & depth coordinates driven physically by bore_scale, bore_taper & neck constriction */
    float flue_vis     = clampf_ui((p->flue_scale > 0.1f) ? p->flue_scale : 1.0f, 0.55f, 1.65f);
    float bore_sc      = clampf_ui((p->bore_scale > 0.1f) ? p->bore_scale : 1.0f, 0.50f, 2.60f);
    float taper_vis    = clampf_ui((p->bore_taper > 0.05f) ? p->bore_taper : 1.0f, 0.25f, 2.20f);
    float neck_vis     = (p->neck_ratio > 0.05f) ? clampf_ui(p->neck_ratio, 0.35f, 1.0f) : 1.0f;
    float belly_u      = clampf_ui((bore_sc - 0.80f) * 0.68f, 0.0f, 1.0f);
    float z_ww_top0    = +3.2f, z_ww_bot0 = -3.2f;
    float z_ww_top1    = +1.5f * flue_vis, z_ww_bot1 = -1.5f * flue_vis;
    float z_cav_top    = +3.5f;
    float z_top_out    = z_cav_top + t_wall;
    float z_mp_bot_in  = -9.5f;
    float z_mp_bot_out = z_mp_bot_in - t_wall;
    float z_cav_bot0   = -clampf_ui(9.0f + belly_u * 12.0f, 8.0f, 22.0f);
    float z_cav_bot    = (neck_vis < 0.95f) ? (z_cav_bot0 * (0.45f + 0.55f * neck_vis)) : z_cav_bot0;
    float h_head       = z_cav_top - z_cav_bot0;
    float h_foot       = clampf_ui(h_head * (0.35f + 0.65f * taper_vis), 5.0f, 28.5f);
    float z_cav_bot_end = z_cav_top - h_foot;
    float z_bot_out     = z_cav_bot - t_wall;
    float z_bot_out_end = z_cav_bot_end - t_wall;
    float voic         = clampf_ui(p->labium_offset, -2.50f, 2.50f);
    float z_edge       = (voic >= 0.0f)
                       ? ((voic * 0.40f) * (z_top_out - 1.0f))
                       : (voic * 2.60f);
    float in_frac      = clampf_ui(0.50f + voic * 0.28f, 0.0f, 1.0f);

    /* Half-section depths from y = 0 cut plane into the solid back half (y > 0) */
    float d_mp_in  = 10.0f, d_mp_out = d_mp_in + t_wall;
    float d_in0    = clampf_ui(9.5f + belly_u * 7.5f, 8.5f, 18.0f);
    float d_in     = (neck_vis < 0.95f) ? clampf_ui(d_in0 * (0.50f + 0.50f * neck_vis), 6.5f, 18.0f) : d_in0;
    float d_in_end = clampf_ui(d_in0 * (0.45f + 0.55f * taper_vis), 5.0f, 20.0f);
    float d_out     = d_in + t_wall;
    float d_out_end = d_in_end + t_wall;

    /* Right-end acoustic OPENING (solid closed wall at 0.00, finger-hole -> open pipe up to 1.00) */
    int is_closed   = (alpha <= 0.0005f);
    int has_baffle  = (!is_closed && alpha < 0.96f);
    float open_frac = is_closed ? 0.0f : clampf_ui(0.14f + 0.86f * sqrtf_approx_ui(alpha), 0.16f, 1.0f);
    float z_mid     = 0.5f * (z_cav_top + z_cav_bot_end);
    float h_half    = 0.5f * (z_cav_top - z_cav_bot_end);
    float z_op_top  = has_baffle ? (z_mid + open_frac * h_half) : z_cav_top;
    float z_op_bot  = has_baffle ? (z_mid - open_frac * h_half) : z_cav_bot_end;

    /* Distinct directional CAD lighting + acoustic glow + damping material tint */
    int32_t glow = (int32_t)(clampf_ui(pipe_rms * 2.5f, 0.0f, 1.0f) * 52.0f);
    int32_t warm = (int32_t)(loss * 48.0f);
    uint16_t c_int_back  = RGB(10 + glow / 4, 22 + glow / 2, 36 + glow);
    uint16_t c_int_floor = RGB(7 + glow / 5,  15 + glow / 3, 26 + glow / 2);
    uint16_t c_int_end   = RGB(15 + glow / 3, 32 + (glow * 2) / 3, 48 + glow);
    uint16_t c_roof      = RGB(24 + warm / 3, 44 - warm / 6, 66 - warm / 3);
    uint16_t c_left_face = RGB(18 + warm / 4, 34 - warm / 8, 52 - warm / 4);
    uint16_t c_bevel     = RGB(38, 78, 108);
    uint16_t c_cut_fill  = RGB(42 + warm, 74 - warm / 4, 100 - warm);
    uint16_t c_cut_line  = (loss > 0.55f) ? C_AMBER : C_CYAN;

    /* ---- Layer 1 & 2: Interior Back Wall (y = d_in -> d_in_end, facing -y) */
    cv_fill_quad(iso_pt(x0, d_mp_in, z_ww_top0), iso_pt(x_flue, d_mp_in, z_ww_top1),
                 iso_pt(x_flue, d_mp_in, z_ww_bot1), iso_pt(x0, d_mp_in, z_ww_bot0), RGB(8, 16, 26));
    cv_fill_quad(iso_pt(x_flue, d_mp_in, z_top_out), iso_pt(x_edge, d_in, z_top_out),
                 iso_pt(x_edge, d_in, z_cav_bot), iso_pt(x_flue, d_mp_in, z_mp_bot_in), c_int_back);
    cv_fill_quad(iso_pt(x_edge, d_in, z_cav_top), iso_pt(x_end_in, d_in_end, z_cav_top),
                 iso_pt(x_end_in, d_in_end, z_cav_bot_end), iso_pt(x_edge, d_in, z_cav_bot), c_int_back);
    cv_fill_quad(iso_pt(x_edge, d_in, z_top_out), iso_pt(x_bev, d_in, z_top_out),
                 iso_pt(x_bev, d_in, z_cav_top), iso_pt(x_edge, d_in, z_edge), RGB(16, 30, 46));

    /* Smoothly sliding upstream headjoint cork plug when embouchure > 0.60 */
    float cork_u = clampf_ui((p->embouchure - 0.60f) * (1.0f / 0.40f), 0.0f, 1.0f);
    if (cork_u > 0.02f) {
        float xc1 = x_flue - 9.5f + 6.0f * cork_u;
        float xc0 = xc1 - (1.5f + 5.0f * cork_u);
        cv_fill_quad(iso_pt(xc0, d_mp_in * 0.9f, z_mp_bot_in + 5.0f), iso_pt(xc1, d_mp_in * 0.9f, z_mp_bot_in + 5.0f),
                     iso_pt(xc1, 0.0f, z_mp_bot_in + 0.5f), iso_pt(xc0, 0.0f, z_mp_bot_in + 0.5f), RGB(112, 74, 28));
        cv_line_p(iso_pt(xc1, d_mp_in * 0.9f, z_mp_bot_in + 5.0f), iso_pt(xc1, 0.0f, z_mp_bot_in + 0.5f), C_AMBER);
    }

    /* ---- Layer 3: Interior Floors (facing +z, tapered z_cav_bot -> z_cav_bot_end) */
    cv_fill_quad(iso_pt(x0, d_mp_in, z_ww_bot0), iso_pt(x_flue, d_mp_in, z_ww_bot1),
                 iso_pt(x_flue, 0.0f, z_ww_bot1), iso_pt(x0, 0.0f, z_ww_bot0), RGB(14, 26, 40));
    cv_fill_quad(iso_pt(x_flue, d_mp_in, z_mp_bot_in), iso_pt(x_edge, d_in, z_cav_bot),
                 iso_pt(x_edge, 0.0f, z_cav_bot), iso_pt(x_flue, 0.0f, z_mp_bot_in), c_int_floor);
    cv_fill_quad(iso_pt(x_edge, d_in, z_cav_bot), iso_pt(x_end_in, d_in_end, z_cav_bot_end),
                 iso_pt(x_end_in, 0.0f, z_cav_bot_end), iso_pt(x_edge, 0.0f, z_cav_bot), c_int_floor);
    cv_line_p(iso_pt(x_flue, d_mp_in, z_mp_bot_in), iso_pt(x_edge, d_in, z_cav_bot), RGB(5, 12, 20));
    cv_line_p(iso_pt(x_edge, d_in, z_cav_bot), iso_pt(x_end_in, d_in_end, z_cav_bot_end), RGB(5, 12, 20));

    /* ---- Layer 4: Right End-Wall & 3D Acoustic OPENING (x = x_end_in, facing -x) */
    if (is_closed) {
        cv_fill_quad(iso_pt(x_end_in, d_in_end, z_cav_top), iso_pt(x_end_in, 0.0f, z_cav_top),
                     iso_pt(x_end_in, 0.0f, z_cav_bot_end), iso_pt(x_end_in, d_in_end, z_cav_bot_end), c_int_end);
        cv_line_p(iso_pt(x_end_in, d_in_end, z_cav_top), iso_pt(x_end_in, d_in_end, z_cav_bot_end), RGB(5, 12, 20));
    } else {
        cv_fill_quad(iso_pt(x_end_in, d_in_end, z_op_top), iso_pt(x_end_in, 0.0f, z_op_top),
                     iso_pt(x_end_in, 0.0f, z_op_bot), iso_pt(x_end_in, d_in_end, z_op_bot), RGB(4, 8, 14));
        cv_fill_quad(iso_pt(x_end_in, d_in_end, z_op_bot), iso_pt(x_end_out, d_in_end, z_op_bot),
                     iso_pt(x_end_out, 0.0f, z_op_bot), iso_pt(x_end_in, 0.0f, z_op_bot), RGB(22, 42, 60));
        if (has_baffle) {
            cv_fill_quad(iso_pt(x_end_in, d_in_end, z_cav_top), iso_pt(x_end_in, 0.0f, z_cav_top),
                         iso_pt(x_end_in, 0.0f, z_op_top), iso_pt(x_end_in, d_in_end, z_op_top), c_int_end);
            cv_fill_quad(iso_pt(x_end_in, d_in_end, z_op_bot), iso_pt(x_end_in, 0.0f, z_op_bot),
                         iso_pt(x_end_in, 0.0f, z_cav_bot_end), iso_pt(x_end_in, d_in_end, z_cav_bot_end), c_int_end);
        }
        cv_line_p(iso_pt(x_end_in, d_in_end, z_op_top), iso_pt(x_end_in, d_in_end, z_op_bot), C_CYAN);
        cv_line_p(iso_pt(x_end_in, d_in_end, z_op_bot), iso_pt(x_end_in, 0.0f, z_op_bot), C_CYAN);
        cv_line_p(iso_pt(x_end_in, d_in_end, z_op_top), iso_pt(x_end_in, 0.0f, z_op_top), C_CYAN);
    }

    /* ---- Layer 5A: Airflow Path & Inner Cavity Plume */
    if (p->breath_pa > 0.05f) {
        uint16_t jc = (pipe_rms > 0.02f) ? C_GREEN : C_AMBER;
        cv_fill_quad(iso_pt(x0, 6.5f, +0.9f), iso_pt(x_flue, 6.5f, +0.7f),
                     iso_pt(x_flue, 2.0f, -0.7f), iso_pt(x0, 2.0f, -0.9f), C_CYAN);
        cv_fill_quad(iso_pt(x_flue, 6.5f, 0.0f), iso_pt(x_edge, 6.5f, 0.0f),
                     iso_pt(x_edge, 1.5f, 0.0f), iso_pt(x_flue, 1.5f, 0.0f), jc);
        if (in_frac > 0.06f) {
            float z_in0 = (z_edge < 0.2f) ? (z_edge - 0.5f) : -0.2f;
            cv_line_p(iso_pt(x_edge, 4.0f, z_in0),
                      iso_pt(x_edge + cav_len * 0.42f, 5.0f, z_mid - 2.0f), jc);
            if (in_frac > 0.22f) {
                cv_line_p(iso_pt(x_edge, 2.5f, z_in0),
                          iso_pt(x_edge + cav_len * 0.35f, 3.0f, z_mid), C_CYAN);
            }
        }
        if (!is_closed && pipe_rms > 0.02f) {
            cv_line_p(iso_pt(x_end_out + 4.0f, 3.0f, z_mid + 3.0f),
                      iso_pt(x_end_out + 5.5f, 3.0f, z_mid - 3.0f), C_CYAN);
            cv_line_p(iso_pt(x_end_out + 8.5f, 3.0f, z_mid + 5.0f),
                      iso_pt(x_end_out + 10.0f, 3.0f, z_mid - 5.0f), C_CYAN_DK);
        }
    } else {
        cv_line_p(iso_pt(x0 - 7.0f, 4.0f, 0.0f), iso_pt(x_edge, 4.0f, 0.0f), C_CYAN_DK);
        cv_line_p(iso_pt(x_edge, 4.0f, z_edge), iso_pt(x_edge + 16.0f, 4.0f, z_mid), C_CYAN_DK);
    }

    /* ---- Layer 6: Outer Top Roof & 3D Labium Bevel Blade */
    cv_fill_quad(iso_pt(x0, d_mp_out, z_top_out), iso_pt(x_flue, d_mp_out, z_top_out),
                 iso_pt(x_flue, 0.0f, z_top_out), iso_pt(x0, 0.0f, z_top_out), c_roof);
    cv_fill_quad(iso_pt(x_flue, d_mp_out, z_top_out), iso_pt(x_edge, d_out, z_top_out),
                 iso_pt(x_edge, d_in, z_top_out), iso_pt(x_flue, d_mp_in, z_top_out), c_roof);
    cv_fill_quad(iso_pt(x_edge, d_out, z_top_out), iso_pt(x_bev, d_out, z_top_out),
                 iso_pt(x_bev, d_in, z_top_out), iso_pt(x_edge, d_in, z_top_out), c_roof);
    cv_fill_quad(iso_pt(x_bev, d_out, z_top_out), iso_pt(x_end_out, d_out_end, z_top_out),
                 iso_pt(x_end_out, 0.0f, z_top_out), iso_pt(x_bev, 0.0f, z_top_out), c_roof);

    /* Smoothly widening side-drilled woodwind tonehole port on roof as hole_lattice increases */
    float hole_u = clampf_ui(p->hole_lattice, 0.0f, 1.0f);
    if (hole_u > 0.04f && !is_closed) {
        float hw_x  = 0.8f + 3.2f * hole_u;
        float x_mid = x_end_in - 12.2f;
        float x_th0 = x_mid - hw_x;
        float x_th1 = x_mid + hw_x;
        if (x_th0 > x_bev + 4.0f) {
            float d_th = 0.5f * (d_in + d_in_end);
            float y_hw = 0.06f + 0.18f * hole_u;
            cv_fill_quad(iso_pt(x_th0, d_th * (0.50f + y_hw), z_top_out), iso_pt(x_th1, d_th * (0.50f + y_hw), z_top_out),
                         iso_pt(x_th1, d_th * (0.50f - y_hw), z_top_out), iso_pt(x_th0, d_th * (0.50f - y_hw), z_top_out), RGB(4, 10, 18));
            cv_line_p(iso_pt(x_th0, d_th * (0.50f + y_hw), z_top_out), iso_pt(x_th1, d_th * (0.50f + y_hw), z_top_out), C_CYAN);
            cv_line_p(iso_pt(x_th0, d_th * (0.50f - y_hw), z_top_out), iso_pt(x_th1, d_th * (0.50f - y_hw), z_top_out), C_CYAN);
        }
    }

    IsoPt lb_bt = iso_pt(x_edge, d_in, z_edge), lb_ft = iso_pt(x_edge, 0.0f, z_edge);
    IsoPt lb_br = iso_pt(x_bev, d_in, z_top_out), lb_fr = iso_pt(x_bev, 0.0f, z_top_out);
    cv_fill_quad(lb_bt, lb_br, lb_fr, lb_ft, c_bevel);
    cv_line_p(lb_bt, lb_br, C_CYAN);
    cv_line_p(lb_br, lb_fr, C_CYAN_DK);
    cv_line_p(lb_bt, lb_ft, C_WHITE);

    cv_line_p(iso_pt(x0, d_mp_out, z_top_out), iso_pt(x_flue, d_mp_out, z_top_out), C_CYAN_DK);
    cv_line_p(iso_pt(x_flue, d_mp_out, z_top_out), iso_pt(x_edge, d_out, z_top_out), C_CYAN_DK);
    cv_line_p(iso_pt(x_edge, d_out, z_top_out), iso_pt(x_end_out, d_out_end, z_top_out), C_CYAN_DK);
    cv_line_p(iso_pt(x_end_out, d_out_end, z_top_out), iso_pt(x_end_out, 0.0f, z_top_out), C_CYAN_DK);
    cv_line_p(iso_pt(x_flue, d_mp_in, z_top_out), iso_pt(x_flue, 0.0f, z_top_out), C_CYAN);
    cv_line_p(iso_pt(x_flue, d_mp_in, z_top_out), iso_pt(x_edge, d_in, z_top_out), C_CYAN_DK);

    /* ---- Layer 5B: Upper Exhaust Plume */
    if (p->breath_pa > 0.05f) {
        if (in_frac < 0.94f) {
            float z_ex0 = (z_edge > -0.2f) ? (z_edge + 0.6f) : +0.2f;
            if (z_edge < -0.9f) {
                uint16_t jc_ov = (pipe_rms > 0.02f) ? C_GREEN : C_AMBER;
                cv_line_p(iso_pt(x_edge - 1.0f, 4.5f, 0.0f), iso_pt(x_edge + 3.5f, 4.5f, +0.4f), jc_ov);
            }
            cv_line_p(iso_pt(x_edge - 0.5f, 4.5f, z_ex0),
                      iso_pt(x_edge + 4.5f, 5.0f, z_top_out + 7.0f), C_AMBER);
            if (in_frac < 0.78f) {
                cv_line_p(iso_pt(x_edge - 0.5f, 2.5f, z_ex0),
                          iso_pt(x_edge + 3.5f, 3.0f, z_top_out + 5.5f), C_AMBER);
            }
        }
    } else if (in_frac < 0.94f) {
        float z_ex_idle = (z_edge > -0.2f) ? (z_edge + 0.5f) : +0.2f;
        cv_line_p(iso_pt(x_edge - 0.5f, 4.0f, z_ex_idle),
                  iso_pt(x_edge + 4.0f, 4.0f, z_top_out + 4.5f), C_CYAN_DK);
    }

    /* ---- Layer 7: Left Mouthpiece 3D Inlet Face */
    cv_fill_quad(iso_pt(x0, d_mp_out, z_top_out), iso_pt(x0, 0.0f, z_top_out),
                 iso_pt(x0, 0.0f, z_ww_top0), iso_pt(x0, d_mp_out, z_ww_top0), c_left_face);
    cv_fill_quad(iso_pt(x0, d_mp_out, z_ww_top0), iso_pt(x0, d_mp_in, z_ww_top0),
                 iso_pt(x0, d_mp_in, z_ww_bot0), iso_pt(x0, d_mp_out, z_ww_bot0), c_left_face);
    cv_fill_quad(iso_pt(x0, d_mp_in, z_ww_top0), iso_pt(x0, 0.0f, z_ww_top0),
                 iso_pt(x0, 0.0f, z_ww_bot0), iso_pt(x0, d_mp_in, z_ww_bot0), RGB(4, 8, 14));
    cv_fill_quad(iso_pt(x0, d_mp_out, z_ww_bot0), iso_pt(x0, 0.0f, z_ww_bot0),
                 iso_pt(x0, 0.0f, z_mp_bot_out), iso_pt(x0, d_mp_out, z_mp_bot_out), c_left_face);
    cv_line_p(iso_pt(x0, d_mp_out, z_top_out), iso_pt(x0, d_mp_out, z_mp_bot_out), C_CYAN_DK);
    cv_line_p(iso_pt(x0, d_mp_out, z_mp_bot_out), iso_pt(x0, 0.0f, z_mp_bot_out), C_CYAN_DK);
    cv_line_p(iso_pt(x0, d_mp_in, z_ww_top0), iso_pt(x0, 0.0f, z_ww_top0), C_CYAN);
    cv_line_p(iso_pt(x0, d_mp_in, z_ww_top0), iso_pt(x0, d_mp_in, z_ww_bot0), C_CYAN_DK);
    if (p->breath_pa > 0.05f) {
        IsoPt a0 = iso_pt(x0 - 9.0f, 4.0f, 0.0f), a1 = iso_pt(x0 - 1.0f, 4.0f, 0.0f);
        cv_line_p(a0, a1, C_CYAN);
        cv_line(a1.x - 3, a1.y - 2, a1.x, a1.y, C_CYAN);
        cv_line(a1.x - 3, a1.y + 3, a1.x, a1.y, C_CYAN);
    }

    /* ---- Layer 8: Front Cutaway Section Face */
    IsoPt u0 = iso_pt(x0, 0.0f, z_top_out),    u1 = iso_pt(x_flue, 0.0f, z_top_out);
    IsoPt u2 = iso_pt(x_flue, 0.0f, z_ww_top1), u3 = iso_pt(x0, 0.0f, z_ww_top0);
    cv_fill_quad(u0, u1, u2, u3, c_cut_fill);
    cv_line_p(u0, u1, c_cut_line);
    cv_line_p(u1, u2, c_cut_line);
    cv_line_p(u2, u3, c_cut_line);
    cv_line_p(u3, u0, c_cut_line);

    IsoPt f_tl  = iso_pt(x0, 0.0f, z_ww_bot0),     f_tr  = iso_pt(x_flue, 0.0f, z_ww_bot1);
    IsoPt f_drp = iso_pt(x_flue, 0.0f, z_mp_bot_in), f_bl = iso_pt(x0, 0.0f, z_mp_bot_out);
    IsoPt f_bm  = iso_pt(x_flue, 0.0f, z_mp_bot_out);
    IsoPt b_il  = iso_pt(x_edge, 0.0f, z_cav_bot), b_ir  = iso_pt(x_end_in, 0.0f, z_cav_bot_end);
    IsoPt b_or  = iso_pt(x_end_out, 0.0f, z_cav_bot_end);
    IsoPt b_obr = iso_pt(x_end_out, 0.0f, z_bot_out_end), b_obl = iso_pt(x_edge, 0.0f, z_bot_out);

    cv_fill_quad(f_tl, f_tr, f_bm, f_bl, c_cut_fill);
    cv_fill_quad(f_drp, b_il, b_obl, f_bm, c_cut_fill);
    cv_fill_quad(b_il, b_or, b_obr, b_obl, c_cut_fill);
    if (!is_closed) {
        if (has_baffle) {
            IsoPt e_bl = iso_pt(x_end_in, 0.0f, z_op_bot), e_br = iso_pt(x_end_out, 0.0f, z_op_bot);
            cv_fill_quad(e_bl, e_br, b_or, b_ir, c_cut_fill);
            cv_line_p(b_ir, e_bl, c_cut_line);
            cv_line_p(e_bl, e_br, c_cut_line);
            cv_line_p(e_br, b_obr, c_cut_line);
        } else {
            cv_line_p(b_ir, b_or, c_cut_line);
            cv_line_p(b_or, b_obr, c_cut_line);
        }
    }
    cv_line_p(f_bl, f_tl, c_cut_line);
    cv_line_p(f_tl, f_tr, c_cut_line);
    cv_line_p(f_tr, f_drp, c_cut_line);
    cv_line_p(f_drp, b_il, c_cut_line);
    cv_line_p(b_il, b_ir, c_cut_line);
    cv_line_p(b_obr, b_obl, c_cut_line);
    cv_line_p(b_obl, f_bm, c_cut_line);
    cv_line_p(f_bm, f_bl, c_cut_line);

    IsoPt t_tip = iso_pt(x_edge, 0.0f, z_edge);
    IsoPt t_bt  = iso_pt(x_bev, 0.0f, z_top_out),  t_bb = iso_pt(x_bev, 0.0f, z_cav_top);
    IsoPt t_ot  = iso_pt(x_end_out, 0.0f, z_top_out);
    IsoPt t_ic  = iso_pt(x_end_in, 0.0f, z_cav_top), t_oc = iso_pt(x_end_out, 0.0f, z_cav_top);

    cv_fill_tri(t_tip, t_bt, t_bb, c_cut_fill);
    cv_fill_quad(t_bt, t_ot, t_oc, t_bb, c_cut_fill);
    if (is_closed) {
        cv_fill_quad(t_ic, t_oc, b_or, b_ir, c_cut_fill);
        cv_line_p(t_ic, b_ir, c_cut_line);
        cv_line_p(t_ot, b_obr, c_cut_line);
    } else if (has_baffle) {
        IsoPt e_tl = iso_pt(x_end_in, 0.0f, z_op_top), e_tr = iso_pt(x_end_out, 0.0f, z_op_top);
        cv_fill_quad(t_ic, t_oc, e_tr, e_tl, c_cut_fill);
        cv_line_p(t_ic, e_tl, c_cut_line);
        cv_line_p(e_tl, e_tr, c_cut_line);
        cv_line_p(t_ot, e_tr, c_cut_line);
    } else {
        cv_line_p(t_ic, t_oc, c_cut_line);
        cv_line_p(t_ot, t_oc, c_cut_line);
    }
    cv_line_p(t_tip, t_bt, c_cut_line);
    cv_line_p(t_bt, t_ot, c_cut_line);
    cv_line_p(t_tip, t_bb, c_cut_line);
    cv_line_p(t_bb, t_ic, c_cut_line);
    cv_pset(t_tip.x, t_tip.y, C_WHITE);

    if (!labels) return;

    /* ---- Layer 9: Clean Anatomical Labels & Dimension Callouts */
    IsoPt ww_anc = iso_pt(x_flue * 0.45f, d_mp_out * 0.5f, z_top_out);
    cv_text(4, 14, &FONT_XS, "WINDWAY", C_SUB);
    cv_line(24, 23, ww_anc.x, ww_anc.y - 2, C_BORDER);

    IsoPt wl = iso_pt(x_flue, d_mp_in * 0.55f, z_top_out + 5.5f);
    IsoPt wr = iso_pt(x_edge, d_in * 0.55f, z_top_out + 5.5f);
    cv_line(wl.x, wl.y, wr.x, wr.y, C_SUB);
    cv_line(wl.x, wl.y - 2, wl.x, wl.y + 2, C_SUB);
    cv_line(wr.x, wr.y - 2, wr.x, wr.y + 2, C_SUB);
    int32_t vcx = (wl.x + wr.x) / 2;
    if (vcx < 68) vcx = 68;
    int32_t top_br_y = (wr.y < wl.y) ? wr.y : wl.y;
    int32_t vcy = top_br_y - 11;
    if (vcy < 3) vcy = 3;
    cv_text_align(vcx - 22, vcy, 44, &FONT_XS, "VOICING", C_SUB, 1);

    IsoPt vol_anc = iso_pt(x_bev + (x_end_in - x_bev) * 0.50f, d_out, z_top_out);
    int32_t vol_x = vol_anc.x - 18;
    if (vol_x < 116) vol_x = 116;
    if (vol_x > 184) vol_x = 184;
    int32_t vol_y = vol_anc.y - 11;
    if (vol_y < 3) vol_y = 3;
    cv_text(vol_x, vol_y, &FONT_XS, "VOLUME", C_SUB);

    const char *op_lbl = is_closed ? "CLOSED" : "OPENING";
    IsoPt op_mid = iso_pt(x_end_out, 0.0f, z_mid);
    IsoPt op_bot = iso_pt(x_end_out, 0.0f, z_bot_out_end);
    if (op_mid.x <= 168) {
        if (is_closed || pipe_rms <= 0.02f) {
            cv_line(op_mid.x + 3, op_mid.y, op_mid.x + 10, op_mid.y, C_BORDER);
        }
        cv_text(op_mid.x + 13, op_mid.y - 3, &FONT_XS, op_lbl, C_SUB);
    } else {
        int32_t ox = op_bot.x - 28;
        if (ox > 182) ox = 182;
        int32_t oy = op_bot.y + 8;
        if (oy > 85) oy = 85;
        cv_line(op_mid.x, op_bot.y + 2, ox + 21, oy - 2, C_BORDER);
        cv_text(ox, oy, &FONT_XS, op_lbl, C_SUB);
    }
}

/* Fade everything drawn so far halfway to the background: the vessel behind reads as the second pipe */
static void bore_fade_canvas(void) {
    const uint16_t bg_sw = swap16(C_BG);
    const uint32_t bg_h  = ((uint32_t)C_BG & 0xF7DEu) >> 1;
    uint32_t n = cv_w * cv_h;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t px = cv_px[i];
        if (px != bg_sw) cv_px[i] = swap16((((uint32_t)swap16(px) & 0xF7DEu) >> 1) + bg_h);
    }
}

/* Bore page canvas. With both pipes selected (p_b != NULL) the other pipe's vessel is drawn first, faded and set
 * back up and to the right, and the focused pipe's vessel over it with the callouts. */
static void draw_bore_canvas(const AeroTelemetry *tel, const AeroParams *p, float pipe_rms, float out_rms,
                             const AeroTelemetry *tel_b, const AeroParams *p_b, float rms_b) {
    char t1[40];
    char num[16];
    cv_begin(240u, 114u, C_BG);

    if (p_b && tel_b) {
        iso_ox = 34 + 12; iso_oy = 70 - 15;
        bore_draw_vessel(tel_b, p_b, rms_b, 0u);
        bore_fade_canvas();
        iso_ox = 34; iso_oy = 70;
    }
    bore_draw_vessel(tel, p, pipe_rms, 1u);

    /* RMS meter bar */
    cv_rect(229, 14, 5, 80, C_CARD);
    int32_t meter_h = (int32_t)(clampf_ui(out_rms * 2.5f, 0.0f, 1.0f) * 78.0f);
    if (meter_h > 0) {
        cv_rect(230, 93 - meter_h, 3, meter_h, (out_rms > 0.35f) ? C_AMBER : C_GREEN);
    }

    /* Clear 3-column acoustic telemetry bar below the cutaway */
    cv_text(6, 97, &FONT_XS, "BORE L*D", C_SUB);
    fmt_f2(t1, tel->cav_len_mm, 0, "*");
    fmt_f2(num, tel->bore_diam_mm, 0, "MM");
    str_cpy(t1 + str_len(t1), num, sizeof t1 - str_len(t1));
    cv_text(6, 105, &FONT_XS, t1, RGB(168, 192, 216));

    cv_text_align(72, 97, 94, &FONT_XS, "STROUHAL", C_SUB, 1);
    uint16_t st_col = C_SUB;
    const char *st_tag = " IDLE";
    if (tel->v_j_ms > 0.1f) {
        float st = tel->strouhal_target;
        /* bands around the operating point f W / U = AERO_ST_NOM (they were written for 0.245) */
        const float k = AERO_ST_NOM * (1.0f / 0.245f);
        if (st < 0.140f * k)       { st_col = C_CYAN;  st_tag = " OVER"; }
        else if (st < 0.185f * k)  { st_col = C_AMBER; st_tag = " PUSH"; }
        else if (st <= 0.340f * k) { st_col = C_GREEN; st_tag = " SWEET"; }
        else                       { st_col = C_AMBER; st_tag = " UNDER"; }
    }
    fmt_f2(t1, tel->strouhal_target, 2, st_tag);
    cv_text_align(72, 105, 94, &FONT_XS, t1, st_col, 1);

    cv_text_align(170, 97, 64, &FONT_XS, "JET SPEED", C_SUB, 2);
    fmt_f2(num, tel->v_j_ms, (tel->v_j_ms > 0.05f && tel->v_j_ms < 10.0f) ? 1 : 0, "M/S");
    cv_text_align(170, 105, 64, &FONT_XS, num, (tel->v_j_ms > 0.1f) ? C_WHITE : C_SUB, 2);

    cv_blit(0u, 15u);
}

static uint16_t pitch_meas_color(float meas_hz, float target_hz) {
    if (meas_hz < 20.0f) return C_SUB;
    float ratio = (target_hz > 20.0f) ? (meas_hz / target_hz) : 1.0f;
    if (ratio > 1.55f) return C_CYAN;
    if (ratio >= 0.965f && ratio <= 1.036f) return C_WHITE;
    return C_AMBER;
}

static void draw_note_strip(uint32_t now_ms,
                            uint8_t n0, uint8_t snd0, float tgt0, float meas0, float pa0, float drv0,
                            uint8_t n1, uint8_t snd1, float tgt1, float meas1, float pa1, float drv1) {
    char nb[12], mb[16], tb[16], pb[16], db[16];
    cv_begin(240u, 19u, C_CARD);

    if (ui_notice && (int32_t)(ui_notice_until - now_ms) > 0) {
        cv_text_align(6, 6, 228, &FONT_XS, ui_notice, C_AMBER, 1);
    } else {
        uint8_t emask   = pipe_edit_mask();
        uint32_t mono_v = (set.edit_target == EDIT_PIPE2) ? 1u : 0u;

        if (set.edit_target == EDIT_BOTH) {
            cv_rect(3, 2, 2, 15, C_CYAN);
            cv_pset(5, 2,  C_CYAN);
            cv_pset(5, 16, C_CYAN);
            cv_text(8, 2,  &FONT_XS, "1", C_GREEN);
            cv_text(8, 11, &FONT_XS, "2", C_CYAN);
        } else if (set.edit_target == EDIT_PIPE1) {
            cv_text(3, 2,  &FONT_XS, ">1", C_GREEN);
            cv_text(9, 11, &FONT_XS, "2",  C_SUB);
        } else {
            cv_text(9, 2,  &FONT_XS, "1",  C_SUB);
            cv_text(3, 11, &FONT_XS, ">2", C_CYAN);
        }

        for (uint32_t v = 0u; v < NVOICES; v++) {
            int32_t ry    = (v == 0u) ? 2 : 11;
            uint8_t n     = (v == 0u) ? n0 : n1;
            uint8_t snd   = (v == 0u) ? snd0 : snd1;
            float   tgt   = (v == 0u) ? tgt0 : tgt1;
            float   meas  = (v == 0u) ? meas0 : meas1;
            float   pa    = (v == 0u) ? pa0 : pa1;
            float   drv   = (v == 0u) ? drv0 : drv1;
            uint8_t ed    = (emask >> v) & 1u;
            uint8_t muted = (set.voice_mode == VMODE_MONO && v != mono_v && !snd) ? 1u : 0u;
            uint16_t vcol = (v == 0u) ? C_GREEN : C_CYAN;

            if (muted) {
                cv_text(19, ry, &FONT_XS, "OFF", C_BORDER);
                cv_text_align(46, ry, 88, &FONT_XS, "---/---HZ", C_BORDER, 2);
            } else {
                fmt_note_name(nb, n);
                cv_text(19, ry, &FONT_XS, nb, snd ? vcol : (ed ? C_WHITE : C_SUB));

                tb[0] = '/';
                fmt_f2(tb + 1, tgt, 0, "HZ");
                if (meas >= 20.0f) fmt_f2(mb, meas, 0, "");
                else str_cpy(mb, "---", sizeof mb);

                int32_t tw_t = text_w(&FONT_XS, tb);
                int32_t tw_m = text_w(&FONT_XS, mb);
                int32_t x_t  = 134 - tw_t;
                int32_t x_m  = x_t - tw_m;
                cv_text(x_m, ry, &FONT_XS, mb, pitch_meas_color(meas, tgt));
                cv_text(x_t, ry, &FONT_XS, tb, snd ? RGB(140, 164, 188) : C_SUB);
            }

            fmt_f2(pb, pa, (pa > 0.05f && pa < 10.0f) ? 1 : 0, "PA");
            cv_text_align(138, ry, 48, &FONT_XS, pb,
                          (pa > 0.05f) ? C_AMBER : (muted ? C_BORDER : C_SUB), 2);

            fmt_f2(db, drv, (drv >= 10.0f) ? 1 : 2, "X");
            cv_text_align(190, ry, 46, &FONT_XS, db, ed ? C_CYAN : C_SUB, 2);
        }
    }

    cv_blit(0u, 129u);
    lcd_fill(0u, 148u, 240u, 1u, C_BORDER);
}

#endif /* AERO_UI_BORE_H */
