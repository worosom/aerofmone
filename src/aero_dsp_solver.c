/* SPDX-License-Identifier: GPL-3.0-only */
#include "aero_dsp_internal.h"

void aero_params_default(AeroParams *p) {
    p->target_freq_hz = 440.0f;
    p->aperture_ratio = 0.008f;
    p->window_mm      = 5.5f;
    p->breath_pa      = 0.0f;
    p->wall_loss      = 0.35f;
    p->labium_offset  = 0.08f;
    p->wall_thick_mm  = 5.5f;
    p->rad_mix        = 0.88f;
    p->turb_scale     = 1.00f;
    p->flue_scale     = 1.00f;
    p->vortex_scale   = 1.00f;
    p->kh_gain        = 1.00f;
    p->bore_scale     = 2.05f;
    p->vc_ratio       = 0.45f;
    p->gas_rho        = AERO_RHO_AIR;
    p->air_temp_c     = 20.0f;
    p->body_material  = AERO_MAT_RIGID;
    p->formant_scale  = 1.00f;
    p->body_q_scale   = 1.00f;
    p->body_mix       = 0.00f;
    p->ref_aperture   = 0.008f;
    p->ref_window_mm  = 5.5f;
    p->ref_wall_mm    = 5.5f;
    p->ref_bore_scale = 2.05f;
    p->ref_offset     = 0.08f;
}

void aero_voice_reset(AeroVoice *v) {
    memset(v->fwd_buf, 0, sizeof(v->fwd_buf));
    memset(v->rev_buf, 0, sizeof(v->rev_buf));
    memset(v->jet_buf, 0, sizeof(v->jet_buf));
    v->cav_wr          = 0u;
    v->jet_wr          = 0u;
    v->bore_tap_a      = 12;
    v->bore_tap_b      = 12;
    v->bore_xfade      = 0;
    v->jump_damp_rem   = 0;
    v->bore_cb         = 0.0f;
    v->bore_xfade_inv  = 1.0f / (float)(AERO_XFADE_SAMPLES / AERO_OS);
    v->jump_damp_inv   = 0.0f;
    v->jump_damp_depth = 0.0f;
    v->prev_tgt_delay_os = 0.0f;
    v->tongue_pulse    = 0u;
    v->fwd_thiran_ax   = 0.0f;
    v->fwd_thiran_ay   = 0.0f;
    v->fwd_thiran_bx   = 0.0f;
    v->fwd_thiran_by   = 0.0f;
    v->rev_thiran_ax   = 0.0f;
    v->rev_thiran_ay   = 0.0f;
    v->rev_thiran_bx   = 0.0f;
    v->rev_thiran_by   = 0.0f;
    v->wdf_s_w         = 0.0f;
    v->prev_u_w        = 0.0f;
    v->wdf_s_op_norm   = 0.0f;
    v->prev_u_op       = 0.0f;
    v->shelf_fwd_lp    = 0.0f;
    v->shelf_rev_lp    = 0.0f;
    v->dc_prev_x       = 0.0f;
    v->dc_prev_y       = 0.0f;
    v->kh_lp           = 0.0f;
    v->turb_lp1        = 0.0f;
    v->turb_lp2        = 0.0f;
    v->rad_lp          = 0.0f;
    v->out_dc_x        = 0.0f;
    v->out_dc_y        = 0.0f;
    memset(v->dec_buf, 0, sizeof(v->dec_buf));
    v->dec_wr           = 0u;
    memset(v->body_s1, 0, sizeof(v->body_s1));
    memset(v->body_s2, 0, sizeof(v->body_s2));
    memset(v->body_env, 0, sizeof(v->body_env));
    v->wall_yield_pa    = 0.0f;
    v->pitch_dc_x       = 0.0f;
    v->pitch_dc_y       = 0.0f;
    v->pitch_lp1        = 0.0f;
    v->pitch_lp2        = 0.0f;
    v->pitch_env        = 0.0f;
    v->pitch_prev       = 0.0f;
    v->pitch_prev_frac  = 0.0f;
    v->meas_freq_hz     = 0.0f;
    v->pitch_period_cnt = 0u;
    v->pitch_armed      = 0u;
    v->denorm_sign      = 1.0f;
    memset(&v->telemetry, 0, sizeof(v->telemetry));
}

void aero_voice_snap_smoothed(AeroVoice *v) {
    v->sm_oneway_delay  = v->targets.oneway_delay_os;
    v->sm_z_c           = v->targets.z_c;
    v->sm_s_w           = v->targets.s_w;
    v->sm_s_j           = v->targets.s_j;
    v->sm_c_amp         = v->targets.c_amp;
    v->sm_kh_c          = v->targets.kh_c;
    v->sm_kh_delay_os   = v->targets.kh_delay_os;
    v->sm_g_l_w         = v->targets.g_l_w;
    v->sm_r_lin_w       = v->targets.r_lin_w;
    v->sm_k_vort_w      = v->targets.k_vort_w;
    v->sm_k_vort_w_in   = v->targets.k_vort_w_in;
    v->sm_eta_op        = v->targets.eta_op;
    v->sm_a1_op         = v->targets.a1_op;
    v->sm_kap_op        = v->targets.kap_op;
    v->sm_shelf_g0      = v->targets.shelf_g0;
    v->sm_shelf_ginf    = v->targets.shelf_ginf;
    v->sm_shelf_c       = v->targets.shelf_c;
    v->sm_turb_c        = v->targets.turb_c;
    v->sm_rad_c         = v->targets.rad_c;
    v->sm_rad_scale     = v->targets.rad_scale;
    v->sm_bore_pa_sc    = v->targets.bore_pa_sc;
    v->sm_breath_pa     = v->targets.breath_pa;
    v->sm_window_m      = v->targets.window_m;
    v->sm_labium_offset = v->targets.labium_offset;
    v->sm_rad_mix       = v->targets.rad_mix;
    v->sm_body_mix      = v->targets.body_active ? v->targets.body_mix : 0.0f;

    float d0f = (v->sm_oneway_delay - 1.0f) - 0.5f;
    int32_t d0 = (d0f >= 1.0f) ? (int32_t)d0f : 1;
    v->bore_tap_a = d0;
    v->bore_tap_b = d0;
    v->bore_xfade = 0;
    v->jump_damp_rem = 0;
    v->bore_cb    = 0.0f;
    v->bore_xfade_inv = 1.0f / (float)(AERO_XFADE_SAMPLES / AERO_OS);
    v->jump_damp_inv   = 0.0f;
    v->jump_damp_depth = 0.0f;
    v->prev_tgt_delay_os = v->targets.oneway_delay_os;
    v->tongue_pulse   = 0u;
}

void aero_voice_init(AeroVoice *v, float sample_rate_hz) {
    memset(v, 0, sizeof(*v));
    v->fs        = (sample_rate_hz > 8000.0f) ? sample_rate_hz : 48000.0f;
    v->fs_os     = v->fs * (float)AERO_OS;
    v->rng_state = 0x5A17C391u;

    AeroParams p;
    aero_params_default(&p);
    aero_voice_set_params(v, &p);

    aero_voice_reset(v);
    aero_voice_snap_smoothed(v);
}

/*
 * Compute physical 2-port bore, voicing-window (Port 1), and body/tonehole-opening (Port 2)
 * areas, effective neck lengths (with Karal inner + Levine-Schwinger/flanged outer end
 * corrections), acoustic inertances (Mw, Mop), and dimensionless conductances (gw, gop).
 */
static void aero_geom_impedances(float f_note, float bore_sc, float alpha_op, float w_mm, float thick_m,
                                 float offset, float rho, float c_snd, float omega,
                                 float *out_rc, float *out_bw0, float *out_bw,
                                 float *out_sw, float *out_leff_w, float *out_mw,
                                 float *out_sop, float *out_leff_op, float *out_mop,
                                 float *out_zc, float *out_gw, float *out_gop) {
    float r_base = clampf_aero(0.0115f * powf(330.0f / f_note, 0.42f), 0.0055f, 0.0260f);
    float r_c    = bore_sc * r_base;
    float s_c    = AERO_PI * r_c * r_c;
    float z_c    = (rho * c_snd) / s_c;

    /* Fixed mouthpiece windway breadth b_w0 vs 2D soundhole window aperture Sw = bw(W) * W,
     * modulated by vertical labium throat clearance (plunging labium < 0 shades the window like meri;
     * raising labium > 0 opens vertical window throat clearance like kari). */
    float b_w0   = clampf_aero(0.82f * r_base, 0.0042f, 0.0150f);
    float w_rat  = clampf_aero(w_mm * (1.0f / 6.0f), 0.45f, 2.2f);
    float b_w    = b_w0 * aero_sqrtf_nr(w_rat * aero_sqrtf_nr(w_rat));
    float w_m    = w_mm * 1.0e-3f;
    float v_open = clampf_aero(1.0f + 0.12f * offset - 0.022f * offset * offset, 0.50f, 1.24f);
    float s_w    = b_w * w_m * v_open;
    if (s_w > 0.78f * s_c) s_w = 0.78f * s_c;
    float a_w = aero_sqrtf_nr(s_w * (1.0f / AERO_PI));
    float ratio_w = clampf_aero(s_w / s_c, 0.0f, 0.95f);

    /* Voicing window effective neck length: 3-sided chimney collar + flanged outer + Karal inner */
    float l_col_w  = 0.52f * thick_m * (1.0f - 0.4f * ratio_w);
    float dl_w_out = 0.78f * a_w;
    float dl_w_in  = 0.80f * a_w * (1.0f - aero_sqrtf_nr(ratio_w));
    float leff_w   = l_col_w + dl_w_out + dl_w_in;
    float m_w      = (rho * leff_w) / s_w;
    float g_w      = z_c / (omega * m_w);

    /* Port 2 (x = L): Body / tonehole opening Sop = alpha_op * Sc (0 = completely closed!) */
    float s_op = 0.0f, leff_op = thick_m, m_op = 1.0e12f, g_op = 0.0f;
    if (alpha_op > 1.0e-5f) {
        s_op = alpha_op * s_c;
        float sqrt_al  = aero_sqrtf_nr(alpha_op);
        float a_op     = r_c * sqrt_al;
        float l_col_o  = thick_m * (1.0f - alpha_op) * (1.0f - alpha_op);
        float dl_o_out = (0.613f + 0.21f * (1.0f - alpha_op)) * a_op;
        float dl_o_in  = 0.85f * a_op * (1.0f - sqrt_al);
        leff_op = l_col_o + dl_o_out + dl_o_in;
        if (leff_op < 1.0e-4f) leff_op = 1.0e-4f;
        m_op = (rho * leff_op) / s_op;
        g_op = z_c / (omega * m_op);
    }

    *out_rc      = r_c;
    *out_bw0     = b_w0;
    *out_bw      = b_w;
    *out_sw      = s_w;
    *out_leff_w  = leff_w;
    *out_mw      = m_w;
    *out_sop     = s_op;
    *out_leff_op = leff_op;
    *out_mop     = m_op;
    *out_zc      = z_c;
    *out_gw      = g_w;
    *out_gop     = g_op;
}

/*
 * Exact 2-port passive fundamental solver for fixed carved bore length cav_l:
 * Finds unique positive root of (omega/c)*cav_l = atan(gw(omega)) + atan(gop(omega))
 * via 6 Newton-Raphson steps (monotonically increasing function, < 0.001 Hz error).
 */
static float aero_solve_passive_f1(float cav_l, float z_c, float m_w, float m_op, uint8_t op_open, float c_snd) {
    float k_max_w = (0.98f * AERO_PI * c_snd) / cav_l;
    float inv_m   = (1.0f / m_w) + (op_open ? (1.0f / m_op) : 0.0f);
    float c_vol   = cav_l / (c_snd * z_c);
    float w_helm  = aero_sqrtf_nr(inv_m / (c_vol + 1.0e-12f));
    float w_pipe  = ((op_open ? AERO_PI : (0.5f * AERO_PI)) * c_snd) / cav_l;
    float omega   = (w_helm < w_pipe) ? w_helm : (0.85f * w_pipe);
    omega = clampf_aero(omega, 20.0f * AERO_TWO_PI, k_max_w);

    for (int it = 0; it < 6; ++it) {
        float gw  = z_c / (omega * m_w);
        float gop = op_open ? (z_c / (omega * m_op)) : 0.0f;
        float phi = atan2f(gw + gop, 1.0f - gw * gop);
        float f   = (omega / c_snd) * cav_l - phi;
        float dphi_dw = -gw / (omega * (1.0f + gw * gw))
                      - (op_open ? (gop / (omega * (1.0f + gop * gop))) : 0.0f);
        float df  = (cav_l / c_snd) - dphi_dw;
        if (df > 1.0e-9f) omega -= f / df;
        omega = clampf_aero(omega, 15.0f * AERO_TWO_PI, 4500.0f * AERO_TWO_PI);
    }
    return omega * (1.0f / AERO_TWO_PI);
}

/* Physical shell material constants (SI wave speed c_L, intrinsic Q0, base shell F1 at 4.5mm/1.2x,
 * modal frequency ratios, relative radiation weights, and mechanical shell compliance) */
typedef struct {
    float cl_ms;
    float q0;
    float f1_base_hz;
    float ratios[AERO_BODY_MODES];
    float weights[AERO_BODY_MODES];
    float compliance;
} AeroMaterialSpec;

static const AeroMaterialSpec AERO_MATERIALS[AERO_MAT_COUNT] = {
    /* 0: RIGID   */ {   0.0f,  0.0f,    0.0f, {1.00f, 1.80f, 2.90f, 4.20f}, {0.00f, 0.00f, 0.00f, 0.00f}, 0.00f},
    /* 1: CLAY    */ {2180.0f, 18.0f,  680.0f, {1.00f, 1.78f, 2.86f, 4.22f}, {1.00f, 0.78f, 0.45f, 0.22f}, 0.78f},
    /* 2: CERAMIC */ {4500.0f, 34.0f,  920.0f, {1.00f, 1.92f, 3.16f, 4.78f}, {0.92f, 0.85f, 0.56f, 0.30f}, 0.48f},
    /* 3: BAMBOO  */ {1820.0f, 13.0f,  560.0f, {1.00f, 1.68f, 2.74f, 3.96f}, {1.00f, 0.82f, 0.52f, 0.24f}, 0.90f},
    /* 4: BOXWOOD */ {1400.0f, 10.0f,  520.0f, {1.00f, 1.84f, 2.95f, 4.30f}, {1.00f, 0.74f, 0.42f, 0.18f}, 0.72f},
    /* 5: GOURD   */ {1440.0f,  9.5f,  360.0f, {1.00f, 1.62f, 2.54f, 3.70f}, {1.15f, 0.76f, 0.38f, 0.15f}, 1.25f},
    /* 6: BRASS   */ {3650.0f, 42.0f, 1180.0f, {1.00f, 2.18f, 3.65f, 5.40f}, {0.80f, 0.90f, 0.68f, 0.44f}, 0.62f},
    /* 7: SILVER  */ {2950.0f, 52.0f, 1320.0f, {1.00f, 2.12f, 3.55f, 5.20f}, {0.76f, 0.88f, 0.72f, 0.48f}, 0.58f},
    /* 8: GLASS   */ {5450.0f, 65.0f, 1480.0f, {1.00f, 2.05f, 3.42f, 5.10f}, {0.78f, 0.92f, 0.75f, 0.52f}, 0.42f},
};

/*
 * Exact 2-port continuity solver:
 *   k * L = atan(gw) + atan(gop) = atan2(gw + gop, 1 - gw * gop)
 * Continuously spans closed Helmholtz vessels (gop = 0, gw << 1), multi-hole ocarinas
 * (gop > 0, gw << 1), stopped quarter-wave panpipes (gop = 0, gw >> 1), and open half-wave
 * flutes/whistles/shakuhachis (gop >> 1, gw >> 1) without a single mode branch!
 */
void aero_voice_compute_targets(const AeroParams *p, float fs_os, AeroTargets *out_targets) {
    if (fs_os < 16000.0f) fs_os = 88200.0f;
    float f_note = clampf_aero(p->target_freq_hz, 60.0f, 1800.0f);
    float alpha  = clampf_aero(p->aperture_ratio, 0.00f, 1.00f);
    float w_mm   = clampf_aero(p->window_mm, 3.0f, 12.0f);
    float loss   = clampf_aero(p->wall_loss, 0.0f, 1.0f);
    float thick  = clampf_aero(p->wall_thick_mm, 2.0f, 12.0f) * 1.0e-3f;
    float p_pa   = clampf_aero(p->breath_pa, 0.0f, 1800.0f);
    float offset = clampf_aero(p->labium_offset, -2.50f, 2.50f);
    float rmix   = clampf_aero(p->rad_mix, 0.0f, 1.0f);

    /* Extended SI physics parameters (with safe SI fallbacks if zero-initialized) */
    float turb_sc = clampf_aero(p->turb_scale, 0.0f, 3.0f);
    float flue_sc = (p->flue_scale   > 0.05f) ? clampf_aero(p->flue_scale,   0.40f, 2.20f) : 1.0f;
    float vort_sc = (p->vortex_scale > 0.05f) ? clampf_aero(p->vortex_scale, 0.15f, 3.00f) : 1.0f;
    float kh_sc   = (p->kh_gain      > 0.05f) ? clampf_aero(p->kh_gain,      0.35f, 2.50f) : 1.0f;
    float bore_sc = (p->bore_scale   > 0.05f) ? clampf_aero(p->bore_scale,   0.50f, 2.60f) : 1.0f;
    float vc_rat  = (p->vc_ratio     > 0.05f) ? clampf_aero(p->vc_ratio,     0.22f, 0.58f) : 0.45f;
    float rho     = (p->gas_rho      > 0.05f) ? clampf_aero(p->gas_rho,      0.20f, 2.40f) : AERO_RHO_AIR;
    float temp_c  = clampf_aero(p->air_temp_c, -10.0f, 50.0f);

    /*
     * 1. Carve physical bore length cav_l at 20 C dry air from REFERENCE geometry:
     *    If p->ref_window_mm > 0.5f, cav_l stays physically fixed when live knobs
     *    (WINDOW, OPENING, WALL THK, BORE DIAM, AIR TEMP, GAS DENS) are adjusted!
     */
    uint8_t has_ref = (p->ref_window_mm > 0.5f) ? 1u : 0u;
    float ref_alpha = has_ref ? clampf_aero(p->ref_aperture,   0.00f, 1.00f) : alpha;
    float ref_w_mm  = has_ref ? clampf_aero(p->ref_window_mm,  3.0f, 12.0f)  : w_mm;
    float ref_thk   = (has_ref ? clampf_aero(p->ref_wall_mm,   2.0f, 12.0f)  : clampf_aero(p->wall_thick_mm, 2.0f, 12.0f)) * 1.0e-3f;
    float ref_bore  = (has_ref && p->ref_bore_scale > 0.05f) ? clampf_aero(p->ref_bore_scale, 0.50f, 2.60f) : bore_sc;
    float ref_off   = has_ref ? clampf_aero(p->ref_offset, -2.50f, 2.50f) : offset;

    /* Instrument voiced by maker at nominal breath (~1% jet reactance offset -> 0 cents at 1.0x) */
    float omega_carve = AERO_TWO_PI * (f_note * 0.990f);
    float k_carve     = omega_carve * (1.0f / AERO_C_SOUND);
    float rc0, bw0_r, bw_r, sw0, lw0, mw0, sop0, lop0, mop0, zc0, gw0, gop0;
    aero_geom_impedances(f_note, ref_bore, ref_alpha, ref_w_mm, ref_thk, ref_off,
                         AERO_RHO_AIR, AERO_C_SOUND, omega_carve,
                         &rc0, &bw0_r, &bw_r, &sw0, &lw0, &mw0, &sop0, &lop0, &mop0, &zc0, &gw0, &gop0);

    float k_l_carved = atan2f(gw0 + gop0, 1.0f - gw0 * gop0);
    float cav_l      = k_l_carved / k_carve;
    float min_l      = (2.6f * AERO_C_SOUND) / fs_os;
    float max_l      = ((float)(AERO_HALF_BUF_SIZE - 8u) * AERO_C_SOUND) / fs_os;
    cav_l            = clampf_aero(cav_l, min_l, max_l);

    /* 2. Active gas properties c(T) and nu(T, rho) */
    float temp_rat = (273.15f + temp_c) * (1.0f / 293.15f);
    float sqrt_tr  = aero_sqrtf_nr(temp_rat);
    float c_sound  = AERO_C_SOUND * sqrt_tr;
    float nu_eff   = AERO_NU_AIR * (temp_rat * sqrt_tr) * (AERO_RHO_AIR / rho);

    /* 3. Live geometry on the fixed carved bore cav_l -> solve active passive resonance f_res */
    float r_c, b_w0, b_w, s_w, leff_w, m_w, s_op, leff_op, m_op, z_c, gw_tmp, gop_tmp;
    aero_geom_impedances(f_note, bore_sc, alpha, w_mm, thick, offset,
                         rho, c_sound, omega_carve,
                         &r_c, &b_w0, &b_w, &s_w, &leff_w, &m_w, &s_op, &leff_op, &m_op, &z_c, &gw_tmp, &gop_tmp);

    uint8_t op_open = (alpha > 1.0e-5f) ? 1u : 0u;
    float f_res     = aero_solve_passive_f1(cav_l, z_c, m_w, m_op, op_open, c_sound);
    float omega_res = AERO_TWO_PI * f_res;

    /* Pre-warped trapezoidal WDF conductances at active resonance omega_res */
    float half_w_ts = clampf_aero(0.5f * omega_res / fs_os, 1.0e-4f, 1.4f);
    float tan_hw    = tanf(half_w_ts);
    float g_l_w     = (omega_res * m_w) / tan_hw;

    /* Windway flue slit geometry (fixed in fipple block; clipped only if window narrower than windway) */
    float b_jet  = (b_w < b_w0) ? b_w : b_w0;
    float h_slit = flue_sc * clampf_aero(0.135f * b_w0, 0.00070f, 0.00150f);
    float s_j    = b_jet * h_slit;
    if (s_j > 0.42f * s_w) s_j = 0.42f * s_w;

    /* Bickley jet spreading across window W & spatial Kelvin-Helmholtz growth */
    float w_m   = w_mm * 1.0e-3f;
    float b_j   = 0.5f * h_slit + 0.038f * w_m;
    float c_amp = kh_sc * clampf_aero(2.60f * (w_m / b_j) * clampf_aero(powf(330.0f / f_res, 0.85f), 0.75f, 6.5f),
                                      10.0f, 75.0f);

    /* Jet-thickness-scaled Kelvin-Helmholtz receptivity LPF + exact phase lag at f_res */
    float vj_ref = aero_sqrtf_nr((2.0f * (p_pa > 1.0f ? p_pa : 1.0f)) / rho);
    float f_kh   = clampf_aero(0.16f * vj_ref / h_slit, 380.0f, 11000.0f);
    float c_kh   = 1.0f - expf(-AERO_TWO_PI * f_kh / fs_os);
    float w_ts   = omega_res / fs_os;
    float cos_w  = cosf(w_ts);
    float sin_w  = sinf(w_ts);
    float r_kh   = 1.0f - c_kh;
    float kh_delay_os = atan2f(r_kh * sin_w, 1.0f - r_kh * cos_w) / w_ts;

    /* Port 1 (x = 0): Voicing window linear viscous/radiation + single-edge labium vortex loss */
    float a_w      = aero_sqrtf_nr(s_w * (1.0f / AERO_PI));
    float r_rad_w  = (rho * omega_res * omega_res) / (4.0f * AERO_PI * c_sound);
    float visc_k   = aero_sqrtf_nr(2.0f * rho * rho * nu_eff * omega_res);
    float r_visc_w = (leff_w / a_w) * visc_k / s_w;
    float r_lin_w  = r_rad_w + (1.0f + 1.5f * loss) * r_visc_w;

    float cd_out     = 0.92f - 0.14f * loss;
    float cd_in      = 1.18f - 0.14f * loss;
    float k_vort_w   = vort_sc * (rho / (2.0f * cd_out * cd_out * s_w * s_w));
    float k_vort_win = vort_sc * (rho / (2.0f * cd_in  * cd_in  * s_w * s_w));

    /*
     * Port 2 (x = L): Normalized WDF body / tonehole opening (smooth all the way to alpha = 0.00!)
     *   eta_op = 1 / G_L_op = tan(w*Ts/2) * S_op / (w * rho * leff_op)  [-> 0 linearly as alpha -> 0]
     *   a1_op  = 1.002 + eta_op * (Z_c + R_lin_op)                      [strictly > 1 even when closed]
     *   kap_op = eta_op * K_vort_op
     */
    float eta_op = 0.0f, a1_op = 1.002f, kap_op = 0.0f;
    if (op_open) {
        float denom_m = omega_res * rho * leff_op;
        eta_op = (tan_hw * s_op) / (denom_m > 1.0e-9f ? denom_m : 1.0e-9f);
        float a_op      = r_c * aero_sqrtf_nr(alpha);
        float a_op_safe = (a_op > 0.0004f) ? a_op : 0.0004f;
        float r_rad_op  = r_rad_w;
        float r_visc_op = (leff_op / a_op_safe) * visc_k / s_op;
        float r_lin_op  = r_rad_op + (1.0f + 1.5f * loss) * r_visc_op;
        a1_op = 1.002f + eta_op * (z_c + r_lin_op);

        float cd_op     = 0.72f - 0.10f * loss;
        float s_op_safe = (s_op > 1.0e-6f) ? s_op : 1.0e-6f;
        float k_vort_op = vort_sc * (rho / (2.0f * cd_op * cd_op * s_op_safe * s_op_safe));
        kap_op = eta_op * k_vort_op;
    }

    /*
     * True SI Kirchhoff viscothermal boundary-layer attenuation scaled by physical bore length L
     * and bore radius r_c: alpha_k(w) = 1.045 * sqrt(w * nu) / (c * r_c) [Nepers/m],
     * applied symmetrically once on forward path and once on reverse path (= 2-pole round-trip).
     */
    float wall_mult  = 1.0f + 3.5f * loss;
    float alpha_f1   = wall_mult * 1.045f * aero_sqrtf_nr(omega_res * nu_eff) / (c_sound * r_c);
    float g0_1w      = expf(-clampf_aero(alpha_f1 * cav_l, 0.0003f, 0.08f));

    float f_hf       = clampf_aero(6.0f * f_res + 1200.0f, 2200.0f, 12000.0f);
    float alpha_hf   = wall_mult * 1.045f * aero_sqrtf_nr((AERO_TWO_PI * f_hf) * nu_eff) / (c_sound * r_c);
    float aspect     = clampf_aero(cav_l / (2.0f * r_c), 0.4f, 16.0f);
    float kl_res     = (omega_res * cav_l) / c_sound;
    float helm_kl    = clampf_aero((1.42f - kl_res) * 2.4f, 0.0f, 1.0f);
    float wide_chamb = clampf_aero((bore_sc - 1.18f) * 1.35f, 0.0f, 1.0f);
    float helm_v     = helm_kl * wide_chamb;
    float vesselness = clampf_aero(1.0f - (aspect - 1.2f) * 0.16f, 0.0f, 1.0f);
    if (helm_v > vesselness) vesselness = helm_v;
    float ginf_1w    = expf(-clampf_aero(alpha_hf * cav_l + 0.24f * vesselness + 0.12f * loss, 0.02f, 0.65f));
    if (ginf_1w > g0_1w - 0.01f) ginf_1w = g0_1w - 0.01f;

    /* Globular Helmholtz chambers scatter non-planar modes above ~2.3*f_res; cylindrical pipes keep full overtone shelf */
    float f_shelf_pipe = clampf_aero(6.5f * f_res + 900.0f, 1200.0f, 11000.0f);
    float f_shelf_helm = clampf_aero(2.30f * f_res, 165.0f, 4200.0f);
    float f_shelf      = f_shelf_pipe + helm_v * (f_shelf_helm - f_shelf_pipe);
    float c_shelf      = 1.0f - expf(-AERO_TWO_PI * f_shelf / fs_os);

    /* Exact 1-way phase delay of the Kirchhoff wall-loss shelf at f_res */
    float rs      = 1.0f - c_shelf;
    float ds_re   = 1.0f - rs * cos_w;
    float ds_im   = rs * sin_w;
    float ds_m2   = ds_re * ds_re + ds_im * ds_im;
    float hs_re   = ginf_1w + (g0_1w - ginf_1w) * c_shelf * (ds_re / ds_m2);
    float hs_im   = -(g0_1w - ginf_1w) * c_shelf * (ds_im / ds_m2);
    float shelf_delay_1w = -atan2f(hs_im, hs_re) / w_ts;

    float oneway_os = (cav_l / c_sound) * fs_os - shelf_delay_1w;
    oneway_os = clampf_aero(oneway_os, 2.25f, (float)(AERO_HALF_BUF_SIZE - 6u));

    /* Jet-velocity-scaled edge-tone turbulence filter cutoff */
    float f_turb = clampf_aero(0.65f * vj_ref / w_m, 350.0f, 5500.0f);
    float c_turb = 1.0f - expf(-AERO_TWO_PI * f_turb / fs_os);

    /* Levine-Schwinger open-port radiation cutoff & mouth/register-scaled Rayleigh monopole factor */
    float a_rad_eff  = aero_sqrtf_nr((s_w + s_op) * (1.0f / AERO_PI));
    float f_rad      = clampf_aero(c_sound / (AERO_TWO_PI * 0.613f * a_rad_eff), 1800.0f, 14000.0f);
    float c_rad      = 1.0f - expf(-AERO_TWO_PI * f_rad / fs_os);
    float size_mic   = clampf_aero(powf(ref_w_mm * (1.0f / 6.2f), 1.30f) * powf(ref_bore, 0.30f), 0.42f, 2.80f);
    float r_mic      = 0.026f * size_mic * clampf_aero(powf(f_note * (1.0f / 440.0f), 1.48f), 0.055f, 3.8f);
    float rad_scale  = (rho * fs_os) / (4.0f * AERO_PI * r_mic);
    float closed_att = 0.54f + 0.46f * clampf_aero(alpha * 25.0f, 0.0f, 1.0f);
    float bore_pa_sc = (0.052f * closed_att / size_mic) * clampf_aero(powf(440.0f / f_note, 1.64f), 0.13f, 18.0f);

    /* 4-mode vibro-acoustic shell formant & passive wall-yielding solver (1x rate fs_1x) */
    float fs_1x    = fs_os * (1.0f / (float)AERO_OS);
    uint8_t mat_id = (p->body_material < AERO_MAT_COUNT) ? p->body_material : AERO_MAT_RIGID;
    float f_shift  = (p->formant_scale > 0.05f) ? clampf_aero(p->formant_scale, 0.40f, 2.50f) : 1.0f;
    float q_mult   = (p->body_q_scale  > 0.05f) ? clampf_aero(p->body_q_scale,  0.25f, 3.50f) : 1.0f;
    float b_mix    = clampf_aero(p->body_mix, 0.0f, 1.50f);
    const AeroMaterialSpec *ms = &AERO_MATERIALS[mat_id];

    float thick_mm = thick * 1000.0f;
    /* Flexural shell scaling: thicker walls raise modal f & stiffen shell; wider bores lower modal f */
    float s_thk_f  = aero_sqrtf_nr(thick_mm * (1.0f / 4.5f));
    float s_thk_c  = (4.5f / thick_mm) * (0.72f + 0.28f * s_thk_f);
    float inv_bsc  = 1.20f / bore_sc;
    float s_bore_f = aero_sqrtf_nr(inv_bsc) * (0.85f + 0.15f * inv_bsc);
    float fn_rat   = f_note * (1.0f / 440.0f);
    float s_reg    = aero_sqrtf_nr(aero_sqrtf_nr(aero_sqrtf_nr(fn_rat))); /* (f_note/440)^0.125 */

    AeroTargets t;
    t.body_active     = (mat_id != AERO_MAT_RIGID && b_mix > 0.001f) ? 1u : 0u;
    t.body_mix        = (mat_id != AERO_MAT_RIGID) ? b_mix : 0.0f;
    t.body_cl_ms      = ms->cl_ms;
    t.body_compliance = (mat_id != AERO_MAT_RIGID) ? clampf_aero(ms->compliance * s_thk_c, 0.10f, 2.80f) : 0.0f;
    t.body_q1         = (mat_id != AERO_MAT_RIGID) ? clampf_aero(ms->q0 * q_mult, 1.8f, 160.0f) : 0.0f;

    if (mat_id != AERO_MAT_RIGID) {
        float f_base   = ms->f1_base_hz * s_thk_f * s_bore_f * s_reg * f_shift;
        float f_max_1x = 0.43f * fs_1x;
        float comp_rad = clampf_aero(0.55f + 0.45f * t.body_compliance, 0.40f, 1.55f);
        float yield_c  = clampf_aero(t.body_compliance * b_mix, 0.0f, 1.80f);
        float w_sum    = ms->weights[0] + ms->weights[1] + ms->weights[2] + ms->weights[3];
        float inv_wsum = (w_sum > 0.01f) ? (1.0f / w_sum) : 0.25f;

        for (int k = 0; k < AERO_BODY_MODES; ++k) {
            float fk = clampf_aero(f_base * ms->ratios[k], 85.0f, f_max_1x);
            float qk = clampf_aero(ms->q0 * q_mult * (1.0f - 0.10f * (float)k), 1.8f, 160.0f);
            float r2 = 1.0f / qk;
            float gk = tanf((AERO_PI * fk) / fs_1x);
            float a1 = 1.0f / (1.0f + gk * (gk + r2));
            float a2 = gk * a1;
            float a3 = gk * a2;
            /* Outer shell radiation gain: modal peak tamed at high Q * radiation efficiency sigma_rad(fk) */
            float q_tame  = clampf_aero(1.10f / aero_sqrtf_nr(aero_sqrtf_nr(qk * (1.0f / 12.0f))), 0.60f, 1.20f);
            float rad_eff = clampf_aero(0.75f + 0.30f * aero_sqrtf_nr(fk * (1.0f / 700.0f)), 0.75f, 1.55f);
            t.body_f_hz[k]       = fk;
            t.body_a1[k]         = a1;
            t.body_a2[k]         = a2;
            t.body_a3[k]         = a3;
            t.body_r2[k]         = r2;
            t.body_rad_gain[k]   = r2 * ms->weights[k] * comp_rad * q_tame * rad_eff * 0.45f;
            t.body_yield_gain[k] = 0.022f * yield_c * (ms->weights[k] * inv_wsum) * r2;
        }
    } else {
        uint8_t keep_prev = (out_targets && out_targets->body_a1[0] > 0.0f) ? 1u : 0u;
        for (int k = 0; k < AERO_BODY_MODES; ++k) {
            t.body_f_hz[k]       = 0.0f;
            t.body_a1[k]         = keep_prev ? out_targets->body_a1[k]         : 0.0f;
            t.body_a2[k]         = keep_prev ? out_targets->body_a2[k]         : 0.0f;
            t.body_a3[k]         = keep_prev ? out_targets->body_a3[k]         : 0.0f;
            t.body_r2[k]         = keep_prev ? out_targets->body_r2[k]         : 1.0f;
            t.body_rad_gain[k]   = keep_prev ? out_targets->body_rad_gain[k]   : 0.0f;
            t.body_yield_gain[k] = keep_prev ? out_targets->body_yield_gain[k] : 0.0f;
        }
    }

    t.oneway_delay_os = oneway_os;
    t.z_c             = z_c;
    t.s_w             = s_w;
    t.s_op            = s_op;
    t.s_j             = s_j;
    t.c_amp           = c_amp;
    t.kh_c            = c_kh;
    t.kh_delay_os     = kh_delay_os;
    t.g_l_w           = g_l_w;
    t.r_lin_w         = r_lin_w;
    t.k_vort_w        = k_vort_w;
    t.k_vort_w_in     = k_vort_win;
    t.eta_op          = eta_op;
    t.a1_op           = a1_op;
    t.kap_op          = kap_op;
    t.shelf_g0        = g0_1w;
    t.shelf_ginf      = ginf_1w;
    t.shelf_c         = c_shelf;
    t.turb_c          = c_turb;
    t.turb_gain       = 0.060f * turb_sc;
    t.rad_c           = c_rad;
    t.rad_scale       = rad_scale;
    t.bore_pa_sc      = bore_pa_sc;
    t.window_m        = w_m;
    t.breath_pa       = p_pa;
    t.labium_offset   = offset;
    t.rad_mix         = rmix;
    t.vc_ratio        = vc_rat;
    t.two_over_rho    = 2.0f / rho;
    t.h_slit_m        = h_slit;
    t.nu_eff          = nu_eff;
    t.bore_diam_mm    = 2000.0f * r_c;
    t.c_sound_ms      = c_sound;
    t.cav_len_mm      = cav_l * 1000.0f;
    t.l_eff_mm        = leff_w * 1000.0f;
    t.f1_hz           = f_res;

    *out_targets = t;
}

/*
 * How far the fingering moves the note: the passive fundamental of the carved REFERENCE body with only the
 * opening moved to p->aperture_ratio, over its fundamental at p->ref_aperture (20 C air, the reference window,
 * wall and bore). 1.0 exactly at the reference opening, and with no reference geometry.
 * A player blows for the note the fingering gives: a jet matched to the carved note cannot drive a resonance the
 * opening has moved a third or more away (its transit lag no longer fits the period), and the note dies.
 * Control rate only: two geometry solves and two Newton solves.
 */
float aero_fingering_ratio(const AeroParams *p, float fs_os) {
    if (fs_os < 16000.0f) fs_os = 88200.0f;
    if (p->ref_window_mm <= 0.5f) return 1.0f;
    float f_note    = clampf_aero(p->target_freq_hz, 60.0f, 1800.0f);
    float alpha     = clampf_aero(p->aperture_ratio, 0.00f, 1.00f);
    float ref_alpha = clampf_aero(p->ref_aperture,   0.00f, 1.00f);
    if (fabsf(alpha - ref_alpha) < 1.0e-6f) return 1.0f;
    float ref_w_mm  = clampf_aero(p->ref_window_mm,  3.0f, 12.0f);
    float ref_thk   = clampf_aero(p->ref_wall_mm,    2.0f, 12.0f) * 1.0e-3f;
    float ref_bore  = (p->ref_bore_scale > 0.05f) ? clampf_aero(p->ref_bore_scale, 0.50f, 2.60f) : 1.0f;
    float ref_off   = clampf_aero(p->ref_offset, -2.50f, 2.50f);

    /* The bore as aero_voice_compute_targets carves it */
    float omega_carve = AERO_TWO_PI * (f_note * 0.990f);
    float rc, bw0, bw, sw, lw, mw, sop, lop, mop, zc, gw, gop;
    aero_geom_impedances(f_note, ref_bore, ref_alpha, ref_w_mm, ref_thk, ref_off, AERO_RHO_AIR, AERO_C_SOUND, omega_carve,
                         &rc, &bw0, &bw, &sw, &lw, &mw, &sop, &lop, &mop, &zc, &gw, &gop);
    float cav_l = atan2f(gw + gop, 1.0f - gw * gop) / (omega_carve * (1.0f / AERO_C_SOUND));
    cav_l = clampf_aero(cav_l, (2.6f * AERO_C_SOUND) / fs_os, ((float)(AERO_HALF_BUF_SIZE - 8u) * AERO_C_SOUND) / fs_os);
    float f_ref = aero_solve_passive_f1(cav_l, zc, mw, mop, (ref_alpha > 1.0e-5f) ? 1u : 0u, AERO_C_SOUND);

    aero_geom_impedances(f_note, ref_bore, alpha, ref_w_mm, ref_thk, ref_off, AERO_RHO_AIR, AERO_C_SOUND, omega_carve,
                         &rc, &bw0, &bw, &sw, &lw, &mw, &sop, &lop, &mop, &zc, &gw, &gop);
    float f_now = aero_solve_passive_f1(cav_l, zc, mw, mop, (alpha > 1.0e-5f) ? 1u : 0u, AERO_C_SOUND);
    if (f_ref < 20.0f || f_now < 20.0f) return 1.0f;
    return clampf_aero(f_now / f_ref, 0.25f, 4.0f);
}

void aero_voice_set_params(AeroVoice *v, const AeroParams *p) {
    aero_voice_compute_targets(p, v->fs_os, &v->targets);
}

void aero_voice_update_breath_fast(AeroVoice *v, float breath_pa) {
    if (!v) return;
    float p_pa = clampf_aero(breath_pa, 0.0f, 1800.0f);
    v->targets.breath_pa = p_pa;

    float two_rho = (v->targets.two_over_rho > 0.1f) ? v->targets.two_over_rho : (2.0f / AERO_RHO_AIR);
    float h_slit  = (v->targets.h_slit_m > 1.0e-5f) ? v->targets.h_slit_m : 0.001f;
    float win_m   = (v->targets.window_m > 1.0e-4f) ? v->targets.window_m : 0.0055f;
    float inv_fs  = 1.0f / ((v->fs_os > 16000.0f) ? v->fs_os : 88200.0f);

    float vj_ref  = aero_sqrtf_nr((p_pa > 1.0f ? p_pa : 1.0f) * two_rho);
    float f_kh    = clampf_aero(0.16f * vj_ref / h_slit, 380.0f, 11000.0f);
    float x_kh    = AERO_TWO_PI * f_kh * inv_fs;
    float c_kh    = (2.0f * x_kh) / (2.0f + x_kh);
    v->targets.kh_c        = c_kh;
    v->targets.kh_delay_os = (1.0f - c_kh) / (c_kh > 0.02f ? c_kh : 0.02f);

    float f_turb  = clampf_aero(0.65f * vj_ref / win_m, 350.0f, 5500.0f);
    float x_turb  = AERO_TWO_PI * f_turb * inv_fs;
    v->targets.turb_c = (2.0f * x_turb) / (2.0f + x_turb);
}
