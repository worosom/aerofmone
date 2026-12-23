/* SPDX-License-Identifier: GPL-3.0-only */
#include "aero_dsp_internal.h"

/* Window acoustic velocity at playing level relative to the jet velocity. It is set by the jet's saturation
 * (measured in this model: 0.12..0.21 over all presets and notes) and anchors the playing-level voicing of the
 * far-end hole (aero_op_play_resistance). */
#ifndef AERO_PLAY_VAC
#define AERO_PLAY_VAC 0.17f
#endif

/*
 * Family scaling of the cross dimensions (bore radius, windway breadth, flue height, window length):
 * r ~ f^-0.75, the organ builders' normal scale (Toepfer: diameter halves every 16 semitones) and what recorder
 * and flute families measure (soprano 12.5 mm ... contrabass 50 mm). The jet-drive loop gain goes as
 * mu * omega with mu ~ cross dimension, i.e. f^(1 - exp): with the earlier 0.42 it fell by sqrt(2) per octave
 * downwards (GEMSHORN C3 at |G| = 1.03, silent; middle-C attacks 95..120 ms), which the flux-source engine had
 * hidden behind an empirical low-register jet gain boost.
 */
#ifndef AERO_FAMILY_EXP
#define AERO_FAMILY_EXP 0.75f
#endif
/* Treble bores stop shrinking at 4.8 mm radius (reached near C6), the organ builders' "addition constant" idea:
 * a pure 0.75 law makes a G6 instrument a 7 mm tube, lossy enough to play 10..20 cents flat. */
#ifndef AERO_R_BASE_MIN
#define AERO_R_BASE_MIN 0.0048f
#define AERO_R_BASE_MAX 0.0450f
#endif

/* Per-note loudness normalisation (microphone distance ~ f^AERO_MIC_EXP, bore pickup ~ f^-AERO_BORE_MIC_EXP):
 * was f^1.46 / f^-1.64 for the skinny-bass geometry. Realistically scaled small instruments radiate much less, so
 * the fitted normalisation brings the microphone closer for high notes. Fitted against the original per-preset
 * levels (C3..C6, residual 1.5 dB rms) and the demo's bass patch at Eb2/Eb3/Eb4.
 * Closed bodies have their own pickup law: the pressure inside a Helmholtz vessel goes as U_w / (omega C), which
 * with the family scaling falls ~f^0.6 towards the bass, while a tube's mouth sits near a pressure node. With one
 * law for both, vessels lost 5..9 dB below C4 (the bass of the built-in sequence); AERO_CLOSED_ATT (0.54 when
 * closed vessels still rang at Q ~1000) is the closed-body pickup level at A4. */
#ifndef AERO_MIC_EXP
#define AERO_MIC_EXP (-0.40f)
#define AERO_BORE_MIC_EXP (-0.25f)
#endif
#ifndef AERO_CLOSED_ATT
#define AERO_CLOSED_ATT 0.93f
#endif
#ifndef AERO_BORE_MIC_EXP_CLOSED
#define AERO_BORE_MIC_EXP_CLOSED 0.50f
#endif


#if defined(__clang__)
#define AERO_SOLV_NOUNROLL _Pragma("clang loop unroll(disable)")
#else
#define AERO_SOLV_NOUNROLL
#endif

static AERO_MATH_NOINLINE float solv_sqrtf(float x) {
    return aero_sqrtf_nr(x);
}
static AERO_MATH_NOINLINE float solv_clampf(float x, float lo, float hi) {
    return clampf_aero(x, lo, hi);
}
#define aero_sqrtf_nr solv_sqrtf
#define clampf_aero   solv_clampf

/* Family radius law r_base(f), shared by the bore and (as a ratio to A4) by the window */
static float aero_family_radius(float f_note_hz) {
    float f = clampf_aero(f_note_hz, 60.0f, 1800.0f);
    return clampf_aero(0.0115f * aero_powf_pos(330.0f / f, AERO_FAMILY_EXP), AERO_R_BASE_MIN, AERO_R_BASE_MAX);
}

float aero_window_scale(float f_note_hz) {
    /* the window follows the carved bore exactly, clamps included: W(f) / W(A4) = r_base(f) / r_base(A4) */
    return aero_family_radius(f_note_hz) * (1.0f / (0.0115f * 0.80590f));   /* (330/440)^0.75 = 0.80590 */
}

void aero_params_default(AeroParams *p) {
    memset(p, 0, sizeof(*p));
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
    p->bore_taper     = 1.00f;
    p->hole_lattice   = 0.00f;
    p->embouchure     = 0.00f;
    p->breath_warmth  = 0.00f;
    p->neck_ratio     = 0.00f;
    p->ref_aperture   = 0.008f;
    p->ref_window_mm  = 5.5f;
    p->ref_wall_mm    = 5.5f;
    p->ref_bore_scale = 2.05f;
    p->ref_offset     = 0.08f;
    p->ref_taper      = 1.00f;
    p->ref_lattice    = 0.00f;
    p->ref_embouchure = 0.00f;
    p->ref_vortex     = 1.00f;
}

void aero_voice_reset(AeroVoice *v) {
    aero_zero_f32(&v->seg_fwd[0][0], AERO_BORE_SEGS * AERO_SEG_BUF_SIZE);
    aero_zero_f32(&v->seg_rev[0][0], AERO_BORE_SEGS * AERO_SEG_BUF_SIZE);
    aero_zero_f32(v->stub_fwd, AERO_STUB_BUF_SIZE);
    aero_zero_f32(v->stub_rev, AERO_STUB_BUF_SIZE);
    aero_zero_f32(v->cork_buf, AERO_CORK_BUF_SIZE);
    aero_zero_f32(v->tof_buf,  AERO_TOF_BUF_SIZE);
    aero_zero_f32(v->jet_buf,  AERO_JET_BUF_SIZE);
    v->cav_wr          = 0u;
    v->stub_wr         = 0u;
    v->cork_wr         = 0u;
    v->tof_wr          = 0u;
    v->jet_wr          = 0u;
    for (uint32_t m = 0u; m < AERO_BORE_SEGS; ++m) {
        v->seg_tap_a[m] = 3;
        v->seg_tap_b[m] = 3;
    }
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
    for (int m = 0; m < 3; ++m) {
        v->seg_ap[0 + m] = 0.0f; v->seg_ap[3 + m] = 0.0f;
        v->seg_ap[6 + m] = 0.0f; v->seg_ap[9 + m] = 0.0f;
    }
    v->bore_kb         = 0;
    v->bore_fbf        = 0.0f;
    v->jet_split_prev  = 0.0f;
    v->jet_gain_prev   = 0.0f;
    v->jet_y0_prev     = 0.0f;
    v->jet_seed_prev   = 0.0f;
    v->jet_pdrive_prev = 0.0f;
    v->trans_damp_prev = 1.0f;
    v->jet_ponset_prev = 0.0f;
    v->jet_dly_prev    = 0.0f;
    v->jet_spr_prev    = 0.0f;
    v->jet_msq         = 0.0f;
    v->jet_amp2        = 0.0f;
    v->ramp_inv_a_w    = 0.0f;
    v->ramp_kv4n_out   = 0.0f;
    v->ramp_kv4n_in    = 0.0f;
    v->ramp_inv_a1_op  = 0.0f;
    v->ramp_kap4n_op   = 0.0f;
    v->ramp_foot_rad   = 0.0f;
    v->ramp_stub_dly   = 0.0f;
    v->ramp_cork_dly   = 0.0f;
    v->ramp_tof        = 0.0f;
    v->v_j_state       = 0.0f;
    v->mouth_p_state   = 0.0f;
    v->cav_p_dc        = 0.0f;
    float amb_t = v->targets.air_temp_c;
    float wrm   = v->targets.breath_warmth;
    v->bore_temp_c     = amb_t + ((amb_t < 35.8f) ? (0.72f * wrm * (35.8f - amb_t)) : 0.0f);
    v->wdf_s_w         = 0.0f;
    v->wdf_s_rad_w     = 0.0f;
    v->wdf_s_op        = 0.0f;
    v->wdf_s_rad_op    = 0.0f;
    v->stub_lp         = 0.0f;
    v->cork_lp         = 0.0f;
    v->shelf_fwd_lp    = 0.0f;
    v->shelf_rev_lp    = 0.0f;
    v->disp_rev_lp2    = 0.0f;
    v->dc_prev_x       = 0.0f;
    v->dc_prev_y       = 0.0f;
    v->kh_lp           = 0.0f;
    v->kh_lp2          = 0.0f;
    v->kh_lp3          = 0.0f;
    v->kh_lp4          = 0.0f;
    v->turb_lp1        = 0.0f;
    v->turb_lp2        = 0.0f;
    v->out_dc_lx       = 0.0f;
    v->out_dc_ly       = 0.0f;
    v->out_dc_rx       = 0.0f;
    v->out_dc_ry       = 0.0f;
    aero_zero_f32(v->body_s1,  AERO_BODY_MODES);
    aero_zero_f32(v->body_s2,  AERO_BODY_MODES);
    aero_zero_f32(v->body_env, AERO_BODY_MODES);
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
    v->sm_z_c_foot      = v->targets.z_c_foot;
    v->sm_s_w           = v->targets.s_w;
    v->sm_s_j           = v->targets.s_j;
    v->sm_dipole_k      = v->targets.dipole_k;
    v->sm_kh_c          = v->targets.kh_c;
    v->sm_kh_c2         = v->targets.kh_c2;
    v->sm_kh_delay_os   = v->targets.kh_delay_os;
    v->sm_g_in_w        = v->targets.g_in_w;
    v->sm_r_th_w        = v->targets.r_th_w;
    v->sm_alpha_rad_w   = v->targets.alpha_rad_w;
    v->sm_r_lin_w       = v->targets.r_lin_w;
    v->sm_r_graz_k      = v->targets.r_graz_k;
    v->sm_k_vort_w      = v->targets.k_vort_w;
    v->sm_k_vort_w_in   = v->targets.k_vort_w_in;
    v->sm_rad_port_w    = v->targets.rad_port_w;
    v->sm_eta_op        = v->targets.eta_op;
    v->sm_theta_in_op   = v->targets.theta_in_op;
    v->sm_theta_th_op   = v->targets.theta_th_op;
    v->sm_alpha_rad_op  = v->targets.alpha_rad_op;
    v->sm_a1_op         = v->targets.a1_op;
    v->sm_kap_op        = v->targets.kap_op;
    v->sm_rad_port_op   = v->targets.rad_port_op;
    for (int m = 0; m < 3; ++m) v->sm_kl_r[m] = v->targets.kl_r[m];
    v->sm_shelf_g0      = v->targets.shelf_g0;
    v->sm_shelf_ginf    = v->targets.shelf_ginf;
    v->sm_shelf_c       = v->targets.shelf_c;
    v->sm_disp_c2       = v->targets.disp_c2;
    v->sm_disp_g2       = v->targets.disp_g2;
    v->sm_turb_c        = v->targets.turb_c;
    v->sm_stub_delay    = v->targets.stub_delay_os;
    v->sm_tof_delay     = v->targets.tof_delay_1x;
    v->sm_bore_pa_sc    = v->targets.bore_pa_sc;
    v->sm_breath_pa     = v->targets.breath_pa;
    v->sm_window_m      = v->targets.window_m;
    v->sm_h_slit        = v->targets.h_slit_m;
    v->sm_labium_offset = v->targets.labium_offset;
    v->sm_rad_mix       = v->targets.rad_mix;
    v->sm_body_mix      = v->targets.body_active ? v->targets.body_mix : 0.0f;
    float amb_t = v->targets.air_temp_c;
    float wrm   = v->targets.breath_warmth;
    v->bore_temp_c      = amb_t + ((amb_t < 35.8f) ? (0.78f * wrm * (35.8f - amb_t)) : 0.0f);
    v->v_j_state        = aero_sqrtf_nr(v->sm_breath_pa * v->targets.two_over_rho);
    v->cav_p_dc         = 0.0f;

    v->seg_equal_a = v->targets.seg_equal;
    v->seg_equal_b = v->seg_equal_a;
    if (v->sm_oneway_delay < 4.06f) {
        for (uint32_t m = 0u; m < AERO_BORE_SEGS; ++m) v->seg_tap_a[m] = 0;
    } else {
        (void)aero_bore_split(v->sm_oneway_delay, v->seg_equal_a, v->seg_tap_a);
    }
    for (uint32_t m = 0u; m < AERO_BORE_SEGS; ++m) v->seg_tap_b[m] = v->seg_tap_a[m];
    for (int m = 0; m < 3; ++m) {
        v->seg_ap[0 + m] = 0.0f; v->seg_ap[3 + m] = 0.0f;
        v->seg_ap[6 + m] = 0.0f; v->seg_ap[9 + m] = 0.0f;
    }
    v->bore_kb  = 0;
    v->bore_fbf = 0.0f;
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

typedef struct {
    float r_seg[AERO_BORE_SEGS];
    float z_seg[AERO_BORE_SEGS];
    float kl_r[3];
    float r_head;
    float r_foot;
    float r_body;
    float r_avg;
    float b_w0;
    float b_w;
    float s_w;
    float leff_w;
    float m_in_w;
    float m_rad_w;
    float r_inf_w;
    float s_op;
    float leff_op;
    float m_in_op;
    float m_rad_op;
    float r_inf_op;
    float z_c0;
    float z_cL;
    float lattice;
    float stub_ratio;
    float cork_coup;
    float cork_len_m;
    float cav_area_avg;
    float r_op_play;        /* orifice flow-separation resistance at playing amplitude (describing function) */
    uint8_t is_cyl;
} AeroPortGeom;

static void aero_geom_impedances(float f_note, float bore_sc, float taper, float neck_rat,
                                 float lattice, float embouch, float alpha_op,
                                 float w_mm, float thick_m, float offset, float rho, float c_snd,
                                 AeroPortGeom *g) {
    float r_base = aero_family_radius(f_note);
    float r_body = bore_sc * r_base;
    float tap    = clampf_aero(taper, 0.25f, 2.20f);

    /* Narrow-necked bottle geometry when neck_ratio > 0 or wide closed lip-blown vessel */
    float neck = (neck_rat > 0.05f) ? clampf_aero(neck_rat, 0.30f, 1.0f) : 1.0f;
    if (neck_rat <= 0.05f && bore_sc > 1.95f && alpha_op < 0.03f && embouch > 0.50f) {
        neck = 0.44f;
    }
    float dtap = (tap > 1.0f) ? (tap - 1.0f) : (1.0f - tap);
    g->is_cyl  = (dtap < 1.0e-4f && neck > 0.999f) ? 1u : 0u;

    /*
     * Each of the 4 equal-length cylindrical sections takes the profile radius at its own midpoint
     * u = (m + 0.5) / 4. Sampling the section end points (0, 1/3, 2/3, 1) stretches the taper and
     * puts tapered bores 10..60 cents away from the continuous frustum (cross-checked against
     * Openwind input impedance); midpoint sampling brings mild tapers to within a few cents.
     * The window (head) and orifice (foot) keep the physical end radii r_body and r_body * taper.
     */
    float area_sum = 0.0f, rad_sum = 0.0f;
    AERO_SOLV_NOUNROLL
    for (int m = 0; m < (int)AERO_BORE_SEGS; ++m) {
        float u  = ((float)m + 0.5f) * (1.0f / (float)AERO_BORE_SEGS);
        float rm = r_body * (1.0f + (tap - 1.0f) * u);
        if (m == 0 && neck < 0.99f) rm *= neck;
        if (rm < 0.0020f) rm = 0.0020f;
        float sm = AERO_PI * rm * rm;
        g->r_seg[m] = rm;
        g->z_seg[m] = (rho * c_snd) / sm;
        area_sum += sm;
        rad_sum  += rm;
    }
    for (int m = 0; m < 3; ++m) {
        float z_a = g->z_seg[m];
        float z_b = g->z_seg[m + 1];
        g->kl_r[m] = clampf_aero((z_b - z_a) / (z_b + z_a), -0.92f, 0.92f);
    }

    float r_0  = r_body * ((neck < 0.99f) ? neck : 1.0f);
    float r_L  = r_body * tap;
    if (r_0 < 0.0020f) r_0 = 0.0020f;
    if (r_L < 0.0020f) r_L = 0.0020f;
    float s_0  = AERO_PI * r_0 * r_0;
    float s_L  = AERO_PI * r_L * r_L;
    float z_c0 = g->z_seg[0];
    float z_cL = g->z_seg[3];
    float rad_avg  = 0.25f * rad_sum;
    float area_avg = 0.25f * area_sum;

    /* Mouthpiece windway breadth b_w0 & 2D window area Sw = bw(W) * W * v_open(offset) */
    float b_w0   = clampf_aero(0.82f * r_base, 0.82f * AERO_R_BASE_MIN, 0.82f * AERO_R_BASE_MAX);
    /* breadth follows the cut-up relative to the family (A4) window; the family scaling is already in b_w0 */
    float w_rat  = clampf_aero(w_mm / (6.0f * aero_window_scale(f_note)), 0.45f, 2.2f);
    float b_w    = b_w0 * aero_sqrtf_nr(w_rat * aero_sqrtf_nr(w_rat));
    float w_m    = w_mm * 1.0e-3f;
    float v_open = clampf_aero(1.0f + 0.12f * offset - 0.022f * offset * offset, 0.50f, 1.24f);
    float s_w    = b_w * w_m * v_open;
    if (s_w > 0.78f * s_0) s_w = 0.78f * s_0;
    float a_w     = aero_sqrtf_nr(s_w * (1.0f / AERO_PI));
    float ratio_w = clampf_aero(s_w / s_0, 0.0f, 0.95f);

    /* Port 1: Inner neck M_in_w + Foster outer (M_rad_w || R_inf_w) */
    float l_col_w  = 0.52f * thick_m * (1.0f - 0.4f * ratio_w);
    if (neck < 0.95f) l_col_w += 0.012f * (1.0f - neck);
    float dl_w_in  = 0.80f * a_w * (1.0f - aero_sqrtf_nr(ratio_w));
    float lin_w    = l_col_w + dl_w_in;
    if (lin_w < 8.0e-5f) lin_w = 8.0e-5f;
    float dl_w_out = 0.78f * a_w;
    float m_in_w   = (rho * lin_w) / s_w;
    {
        /*
         * Evanescent-mode (discontinuity) inertance of the first section step, Kergomard & Garcia 1987 in
         * Taillard's form (the one Openwind uses): m = rho / r_min * P(r_min / r_max), P(1) = 0. The first
         * section is acoustically short wherever this matters (bottle / vessel necks), so its flow is the
         * window flow and the mass is simply in series with the window's inner mass. Without it BOTTLE sat
         * +35..+60 cents above Openwind. Mild taper steps give P < 0.03 (negligible), so steps 1..2 are left out.
         */
        float ra = g->r_seg[0], rb = g->r_seg[1];
        float r_mn = (ra < rb) ? ra : rb, r_mx = (ra < rb) ? rb : ra;
        float al = r_mn / r_mx;
        float al2 = al * al, al3 = al2 * al;
        float pk = 0.09616f * al3 * al3 - 0.12386f * al3 * al2 + 0.03816f * al2 * al2 + 0.0809f * al3 - 0.353f * al + 0.26164f;
        if (pk > 0.0f) m_in_w += rho * pk / r_mn;
    }
    float m_rad_w  = (rho * dl_w_out) / s_w;
    float r_inf_w  = (4.0f * AERO_PI * c_snd * m_rad_w * m_rad_w) / (1.72f * rho);

    /* Port 2 (x = L): Tonehole / foot opening */
    float s_op = 0.0f, leff_op = thick_m, m_in_op = 1.0e12f, m_rad_op = 1.0e12f, r_inf_op = 1.0e12f;
    float lat  = clampf_aero(lattice, 0.0f, 1.0f);
    if (alpha_op > 1.0e-5f) {
        s_op = alpha_op * s_L;
        float sqrt_al  = aero_sqrtf_nr(alpha_op);
        float a_op     = r_L * sqrt_al;
        float end_fade = (1.0f - alpha_op) * (1.0f - alpha_op);
        float l_col_o  = thick_m * (end_fade + lat * 0.55f * (1.0f - end_fade));
        float dl_o_in  = 0.85f * a_op * (1.0f - (1.0f - 0.35f * lat) * sqrt_al);
        float lin_op   = l_col_o + dl_o_in;
        if (lin_op < 6.0e-5f) lin_op = 6.0e-5f;
        float dl_o_out = (0.6133f + 0.208f * (1.0f - (1.0f - 0.5f * lat) * alpha_op)) * a_op;
        if (dl_o_out < 6.0e-5f) dl_o_out = 6.0e-5f;
        leff_op  = lin_op + dl_o_out;
        m_in_op  = (rho * lin_op) / s_op;
        m_rad_op = (rho * dl_o_out) / s_op;
        float gamma_fl_op = 1.0f + 0.72f * (1.0f - (1.0f - 0.6f * lat) * alpha_op);
        r_inf_op = (4.0f * AERO_PI * c_snd * m_rad_op * m_rad_op) / (gamma_fl_op * rho);
    }

    float stub_rat  = (lat > 0.01f) ? (0.36f * lat) : 0.0f;
    float emb       = clampf_aero(embouch, 0.0f, 1.0f);
    float cork_amt  = clampf_aero((emb - 0.60f) * (1.0f / 0.40f), 0.0f, 1.0f);
    float cork_coup = 0.55f * cork_amt;
    float cork_len  = (cork_amt > 0.01f) ? clampf_aero(1.12f * r_0 * cork_amt, 0.004f, 0.038f) : 0.0f;

    g->r_head       = r_0;
    g->r_foot       = r_L;
    g->r_body       = r_body;
    g->r_avg        = rad_avg;
    g->b_w0         = b_w0;
    g->b_w          = b_w;
    g->s_w          = s_w;
    g->leff_w       = lin_w + dl_w_out;
    g->m_in_w       = m_in_w;
    g->m_rad_w      = m_rad_w;
    g->r_inf_w      = r_inf_w;
    g->s_op         = s_op;
    g->leff_op      = leff_op;
    g->m_in_op      = m_in_op;
    g->m_rad_op     = m_rad_op;
    g->r_inf_op     = r_inf_op;
    g->z_c0         = z_c0;
    g->z_cL         = z_cL;
    g->lattice      = lat;
    g->stub_ratio   = stub_rat;
    g->cork_coup    = cork_coup;
    g->cork_len_m   = cork_len;
    g->cav_area_avg = area_avg;
    g->r_op_play = 0.0f;   /* set by aero_op_play_resistance once the standing wave is known */
}

static inline float aero_foster_eff_m(float m_in, float m_rad, float r_inf, float omega) {
    float x = (omega * m_rad) / (r_inf > 1.0f ? r_inf : 1.0f);
    return m_in + m_rad / (1.0f + x * x);
}

static float aero_bore_phase_residual(float omega, float cav_l, const AeroPortGeom *g,
                                      uint8_t op_open, float c_snd, float fs_os) {
    float mop = op_open ? aero_foster_eff_m(g->m_in_op, g->m_rad_op, g->r_inf_op, omega) : 1.0e12f;
    float x_op = omega * mop;
    float gop = op_open ? (g->z_cL * x_op / (g->r_op_play * g->r_op_play + x_op * x_op)) : 0.0f;

    if (g->lattice > 0.01f && g->stub_ratio > 0.005f) {
        float l_stub  = g->stub_ratio * cav_l + 0.613f * g->r_foot;
        float th_stub = clampf_aero((omega * l_stub) / c_snd, 1.0e-4f, 1.48f);
        gop += g->lattice / aero_tanf_pos(th_stub);
    }

    float alpha = -aero_atanf(gop);
    if (g->is_cyl) {
        alpha += (omega * cav_l) / c_snd;
    } else if ((cav_l * fs_os) < (4.15f * c_snd)) {
        /* Exact match for ultra-short (< 4.06 sample) 2-segment neck-to-chamber fallback */
        float l_0 = c_snd / fs_os;
        if (l_0 > 0.55f * cav_l) l_0 = 0.55f * cav_l;
        float l_3 = cav_l - l_0;
        alpha += (omega * l_3) / c_snd;
        float k_wrap = aero_floorf_fast((alpha + 0.5f * AERO_PI) * (1.0f / AERO_PI));
        float delta  = alpha - k_wrap * AERO_PI;
        float s_d, c_d;
        aero_sincosf_halfpi(delta, &s_d, &c_d);
        alpha = k_wrap * AERO_PI + aero_atan2f(g->z_seg[0] * s_d, g->z_seg[3] * c_d);
        alpha += (omega * l_0) / c_snd;
    } else {
        float th_s = (omega * cav_l) / ((float)AERO_BORE_SEGS * c_snd);
        AERO_SOLV_NOUNROLL
        for (int m = (int)AERO_BORE_SEGS - 1; m >= 0; --m) {
            alpha += th_s;
            if (m > 0) {
                float k_wrap = aero_floorf_fast((alpha + 0.5f * AERO_PI) * (1.0f / AERO_PI));
                float delta  = alpha - k_wrap * AERO_PI;
                float s_d, c_d;
                aero_sincosf_halfpi(delta, &s_d, &c_d);
                alpha = k_wrap * AERO_PI + aero_atan2f(g->z_seg[m - 1] * s_d, g->z_seg[m] * c_d);
            }
        }
    }

    float mw = aero_foster_eff_m(g->m_in_w, g->m_rad_w, g->r_inf_w, omega);
    float gw = g->z_c0 / (omega * mw);
    if (g->cork_coup > 0.01f && g->cork_len_m > 0.001f) {
        float th_cork = clampf_aero((omega * g->cork_len_m) / c_snd, 0.0f, 1.35f);
        gw -= g->cork_coup * aero_tanf_pos(th_cork);
    }
    return alpha - aero_atanf(gw);
}

/*
 * |P_L / U_0|: pressure amplitude at the far end per unit window flow on the lossless standing wave. Same section
 * walk as aero_bore_phase_residual, tracking the amplitude as well as the phase (p = A cos(alpha),
 * u = (A / Z) sin(alpha); p and u are continuous across each impedance step).
 */
static float aero_bore_tip_transfer(float omega, float cav_l, const AeroPortGeom *g, uint8_t op_open, float c_snd) {
    float mop  = op_open ? aero_foster_eff_m(g->m_in_op, g->m_rad_op, g->r_inf_op, omega) : 1.0e12f;
    float x_op = omega * mop;
    float gop  = op_open ? (g->z_cL * x_op / (g->r_op_play * g->r_op_play + x_op * x_op)) : 0.0f;
    if (g->lattice > 0.01f && g->stub_ratio > 0.005f) {
        float l_stub  = g->stub_ratio * cav_l + 0.613f * g->r_foot;
        float th_stub = clampf_aero((omega * l_stub) / c_snd, 1.0e-4f, 1.48f);
        gop += g->lattice / aero_tanf_pos(th_stub);
    }
    float alpha = -aero_atanf(gop);
    float s_d, c_d;
    aero_sincosf_halfpi(alpha, &s_d, &c_d);
    float p_tip = c_d;                       /* section-3 amplitude = 1 */
    float amp   = 1.0f;
    float u_0   = 1.0e-30f;
    float th_s  = (omega * cav_l) / ((float)AERO_BORE_SEGS * c_snd);
    AERO_SOLV_NOUNROLL
    for (int m = (int)AERO_BORE_SEGS - 1; m >= 0; --m) {
        alpha += th_s;
        float k_wrap = aero_floorf_fast((alpha + 0.5f * AERO_PI) * (1.0f / AERO_PI));
        aero_sincosf_halfpi(alpha - k_wrap * AERO_PI, &s_d, &c_d);
        float as_d = (s_d < 0.0f) ? -s_d : s_d;
        float ac_d = (c_d < 0.0f) ? -c_d : c_d;
        if (m > 0) {
            float a_new = aero_atan2f(g->z_seg[m - 1] * s_d, g->z_seg[m] * c_d);
            float s_n, c_n;
            aero_sincosf_halfpi(a_new, &s_n, &c_n);
            float as_n = (s_n < 0.0f) ? -s_n : s_n;
            float ac_n = (c_n < 0.0f) ? -c_n : c_n;
            amp = (ac_d > as_d) ? (amp * ac_d / (ac_n > 1.0e-6f ? ac_n : 1.0e-6f))
                                : (amp * as_d * g->z_seg[m - 1] / (g->z_seg[m] * (as_n > 1.0e-6f ? as_n : 1.0e-6f)));
            alpha = k_wrap * AERO_PI + a_new;
        } else {
            u_0 = amp * as_d / g->z_seg[0];
        }
    }
    return p_tip / (u_0 > 1.0e-30f ? u_0 : 1.0e-30f);
}

/*
 * Voice the far-end hole at playing level. A hole's flow-separation loss dp = K (rho / 2) v|v| (K ~ 1, the middle
 * of measured tonehole values; Dalmont 2002, Atig 2004) acts on a sinusoid of amplitude v like a resistance
 * R = (8 / 3 pi) K (rho / 2) v / S (describing function). The pressure amplitude across the hole comes from the
 * window flow at playing level (AERO_PLAY_VAC x U_B x S_w, set by jet saturation) carried down the lossless
 * standing wave; the hole velocity then solves v sqrt(X^2 + (k v)^2) = p in closed form (X = rho omega l_eff).
 * Open pipe ends sit at a pressure node (v ~ 0.05 U_B: R is negligible); pinholes in vessels sit at a pressure
 * antinode and choke (v ~ 0.2..0.7 U_B: R rivals X, the hole is "less open" and the resonance drops 30..130 c).
 * Call with g->r_op_play = 0 (small-signal standing wave).
 */
static float aero_op_play_resistance(const AeroPortGeom *g, float omega, float cav_l, uint8_t op_open, float c_snd,
                                     float rho, float u_nom, float vort) {
    if (!op_open || g->s_op < 1.0e-9f) return 0.0f;
    float p_tip = AERO_PLAY_VAC * u_nom * g->s_w * aero_bore_tip_transfer(omega, cav_l, g, op_open, c_snd);
    float p_max = 1.2f * 0.5f * rho * u_nom * u_nom;           /* never above ~the blowing pressure */
    if (p_tip > p_max) p_tip = p_max;
    float mop = aero_foster_eff_m(g->m_in_op, g->m_rad_op, g->r_inf_op, omega);
    float xs  = omega * mop * g->s_op;                           /* specific reactance rho omega l_eff */
    float k   = 0.8488263f * 0.5f * rho * vort;                  /* (8 / 3 pi) K rho / 2, K = 1 */
    float xs2 = xs * xs;
    float v   = aero_sqrtf_nr((2.0f * p_tip * p_tip) / (xs2 + aero_sqrtf_nr(xs2 * xs2 + 4.0f * k * k * p_tip * p_tip) + 1.0e-20f));
    return k * v / g->s_op;
}

static float aero_solve_passive_f1(float cav_l, const AeroPortGeom *g, uint8_t op_open, float c_snd, float fs_os) {
    float m_w0    = g->m_in_w + g->m_rad_w;
    float m_op0   = g->m_in_op + g->m_rad_op;
    float inv_m   = (1.0f / m_w0) + (op_open ? (1.0f / m_op0) : 0.0f);
    float c_vol   = (cav_l * g->cav_area_avg) / (AERO_RHO_AIR * c_snd * c_snd);
    float w_helm  = aero_sqrtf_nr(inv_m / (c_vol + 1.0e-12f));
    uint8_t eff_open = (op_open || g->lattice > 0.05f || g->r_foot < 0.55f * g->r_head) ? 1u : 0u;
    float w_pipe  = ((eff_open ? AERO_PI : (0.5f * AERO_PI)) * c_snd) / cav_l;
    float w0      = (w_helm < w_pipe) ? w_helm : (0.85f * w_pipe);
    w0 = clampf_aero(w0, 25.0f * AERO_TWO_PI, 3200.0f * AERO_TWO_PI);

    float f0 = aero_bore_phase_residual(w0, cav_l, g, op_open, c_snd, fs_os);
    if (f0 > -2.0e-5f && f0 < 2.0e-5f) return w0 * (1.0f / AERO_TWO_PI);

    float w1 = clampf_aero(w0 * ((f0 < 0.0f) ? 1.015f : 0.985f), 15.0f * AERO_TWO_PI, 4800.0f * AERO_TWO_PI);
    for (int it = 0; it < 6; ++it) {
        float f1 = aero_bore_phase_residual(w1, cav_l, g, op_open, c_snd, fs_os);
        if (f1 > -2.0e-5f && f1 < 2.0e-5f) break;
        float df = f1 - f0;
        float adf = (df < 0.0f) ? -df : df;
        if (adf < 1.0e-8f) break;
        float step = clampf_aero(f1 * (w1 - w0) / df, -0.45f * w1, 0.55f * w1);
        w0 = w1;
        f0 = f1;
        w1 = clampf_aero(w1 - step, 15.0f * AERO_TWO_PI, 4800.0f * AERO_TWO_PI);
    }
    return w1 * (1.0f / AERO_TWO_PI);
}

/*
 * Shortest carved bore, in one-way samples. Below ~4.2 samples the 4-section waveguide cannot hold
 * one sample + a stable fractional allpass per section and falls back to a 2-section neck/body model
 * whose phase law is not continuous with the 4-section one, so a carve landing near that boundary
 * has no root (e.g. OCARINA/XUN top octave were carved +130..+200 cents off). Vessels that need a
 * smaller cavity than this keep the floor length and shrink their cross-section instead.
 */
#define AERO_CARVE_MIN_DLY  5.0f

/*
 * Jet receptivity / instability bandwidth: the 2-pole K-H low-pass corner sits at a fixed jet Strouhal number
 * St_h = f h / U_B. De la Cuadra (2005) measured the strongest jet growth at St_h ~ 0.02..0.05; above it the
 * amplification falls off. Without this roll-off the jet-drive source (gain ~ omega) let stopped pipes jump to
 * their 5th/7th modes at normal blowing; with it the register maps follow Auvray et al. (2012).
 */
#ifndef AERO_JET_PULL
#define AERO_JET_PULL (-0.00204f)
#endif

#ifndef AERO_KH_STH
#define AERO_KH_STH 0.06f
#endif
/* Numerical floors of the two receptivity corners (Hz). They were 280 / 600 Hz, which below about C4 kept the
 * bandwidth of a slowing jet open: the corner is a Strouhal number and has to fall with the breath. */
#ifndef AERO_KH_FMIN
#define AERO_KH_FMIN 12.0f
#endif

/* Carve physical bore length cav_l at maker's voiced playing temperature & Coltman jet pull */
static float aero_carve_bore_len(float f_note, const AeroPortGeom *g0, uint8_t ref_open,
                                 float c_carve, float fs_os, float *out_f_carve) {
    float min_l = (AERO_CARVE_MIN_DLY * c_carve) / fs_os;
    float max_l = ((float)(AERO_HALF_BUF_SIZE - 16u) * AERO_C_SOUND) / fs_os;

    float omega_0 = AERO_TWO_PI * f_note;
    float mw0  = aero_foster_eff_m(g0->m_in_w, g0->m_rad_w, g0->r_inf_w, omega_0);
    float mop0 = ref_open ? aero_foster_eff_m(g0->m_in_op, g0->m_rad_op, g0->r_inf_op, omega_0) : 1.0e12f;
    float gw0  = g0->z_c0 / (omega_0 * mw0);
    float gop0 = ref_open ? (g0->z_cL / (omega_0 * mop0)) : 0.0f;
    float kl0  = aero_atan2f(gw0 + gop0, 1.0f - gw0 * gop0);
    /* Jet-drive model at its operating point: the jet sits on its quarter-period optimum, so the note sounds on
     * the passive resonance (Auvray 2012: f/f1 ~ 0.98..1.01 on the first-register plateau). AERO_JET_PULL is the
     * measured median residual over 16 presets x 8 notes (-3.5 cents): a calibration, not a physics term. The old
     * Coltman-style law (1.1..4.8 % pull from sigma_a) belonged to the flux-source jet and is gone. */
    float jet_pull = AERO_JET_PULL;

    float f_carve     = f_note * (1.0f - jet_pull);
    float omega_carve = AERO_TWO_PI * f_carve;
    if (out_f_carve) *out_f_carve = f_carve;

    float l0 = clampf_aero(kl0 / (omega_carve * (1.0f / c_carve)), min_l, max_l);
    float f0 = aero_bore_phase_residual(omega_carve, l0, g0, ref_open, c_carve, fs_os);
    if (f0 > -2.0e-5f && f0 < 2.0e-5f) return l0;

    float l1 = clampf_aero(l0 * ((f0 < 0.0f) ? 1.015f : 0.985f), min_l, max_l);
    if (l1 - l0 > -5.0e-5f && l1 - l0 < 5.0e-5f) {
        l1 = clampf_aero(l0 + ((l0 < 0.5f * max_l) ? 2.0e-4f : -2.0e-4f), min_l, max_l);
    }
    for (int it = 0; it < 6; ++it) {
        float f1 = aero_bore_phase_residual(omega_carve, l1, g0, ref_open, c_carve, fs_os);
        if (f1 > -2.0e-5f && f1 < 2.0e-5f) break;
        float df = f1 - f0;
        float adf = (df < 0.0f) ? -df : df;
        if (adf < 1.0e-8f) break;
        float step = clampf_aero(f1 * (l1 - l0) / df, -0.45f * l1, 0.55f * l1);
        l0 = l1;
        f0 = f1;
        l1 = clampf_aero(l1 - step, min_l, max_l);
    }
    return l1;
}

typedef struct {
    float bore_sc, taper, neck_r, lattice, embouch, alpha, w_mm, thick_m, offset, vort;
} AeroCarveRef;

/*
 * Carve the reference body: bore length first; if the note needs a shorter bore than the floor
 * (small high vessels), keep the floor length and solve the radius scale (cavity volume) instead.
 * Returns cav_l; writes the reference geometry, the carve frequency and the radius scale applied.
 */
static float aero_carve_body(float f_note, const AeroCarveRef *r, float c_carve, float fs_os,
                             AeroPortGeom *g0, float *out_f_carve, float *out_rad_sc, float *out_neck_r) {
    uint8_t ref_open = (r->alpha > 1.0e-5f) ? 1u : 0u;
    aero_geom_impedances(f_note, r->bore_sc, r->taper, r->neck_r, r->lattice, r->embouch,
                         r->alpha, r->w_mm, r->thick_m, r->offset, AERO_RHO_AIR, c_carve, g0);
    float f_carve = f_note;
    float u_nom   = f_note * (r->w_mm * 1.0e-3f) / AERO_ST_NOM;
    float cav_l   = aero_carve_bore_len(f_note, g0, ref_open, c_carve, fs_os, &f_carve);
    if (ref_open) {
        /* second pass with the hole voiced at playing level on the first pass's standing wave */
        g0->r_op_play = aero_op_play_resistance(g0, AERO_TWO_PI * f_carve, cav_l, ref_open, c_carve, AERO_RHO_AIR, u_nom, r->vort);
        cav_l = aero_carve_bore_len(f_note, g0, ref_open, c_carve, fs_os, &f_carve);
    }
    *out_rad_sc   = 1.0f;
    *out_neck_r   = r->neck_r;
    *out_f_carve  = f_carve;

    float l_floor = (AERO_CARVE_MIN_DLY * c_carve) / fs_os;
    if (cav_l > 1.0005f * l_floor) return cav_l;
    float om = AERO_TWO_PI * f_carve;
    float r0 = aero_bore_phase_residual(om, l_floor, g0, ref_open, c_carve, fs_os);
    if (r0 > -2.0e-5f && r0 < 2.0e-5f) return l_floor;

    /* Bracketed solve of the radius scale s in [0.22, 1] (a smaller section = smaller cavity = higher f1) by the
     * Illinois method: false position that halves the retained end's weight, so it keeps the bracket (it cannot
     * jump past the root and stick on the limit) yet converges superlinearly; an unconverged scale jitters from
     * tick to tick and steps the pitch during a glide. An explicit neck keeps its own radius (a small bottle
     * still has a playable neck): only the body shrinks. */
    AeroPortGeom gs;
    const AeroPortGeom g_full = *g0;                                          /* unscaled body, for the no-root case */
    float s_a = 0.22f, s_b = 1.0f, r_a = 0.0f, r_b = r0;
    int side = 0;
    for (int it = 0; it < 14; ++it) {
        float s1 = s_a;                                                       /* it == 0: establish the bracket */
        if (it > 0) {
            float den = r_a - r_b;
            s1 = (den > 1.0e-9f || den < -1.0e-9f) ? ((r_a * s_b - r_b * s_a) / den) : (0.5f * (s_a + s_b));
            s1 = clampf_aero(s1, s_a, s_b);
        }
        float nk = (r->neck_r > 0.05f) ? ((r->neck_r / s1 < 1.0f) ? (r->neck_r / s1) : 1.0f) : r->neck_r;
        aero_geom_impedances(f_note, r->bore_sc * s1, r->taper, nk, r->lattice, r->embouch,
                             r->alpha, r->w_mm, r->thick_m, r->offset, AERO_RHO_AIR, c_carve, &gs);
        gs.r_op_play = aero_op_play_resistance(&gs, om, l_floor, ref_open, c_carve, AERO_RHO_AIR, u_nom, r->vort);
        float r1 = aero_bore_phase_residual(om, l_floor, &gs, ref_open, c_carve, fs_os);
        *g0 = gs;
        *out_rad_sc = s1;
        *out_neck_r = nk;
        if (r1 > -1.0e-5f && r1 < 1.0e-5f) break;
        if (it == 0) {
            r_a = r1;
            if ((r_a > 0.0f) == (r_b > 0.0f)) {
                /* No root in the bracket: keep the nearer end. In the hair-wide band where the true bore is just
                 * longer than the floor that is the unscaled body, not the smallest one. */
                float ar_a = (r_a < 0.0f) ? -r_a : r_a, ar_b = (r_b < 0.0f) ? -r_b : r_b;
                if (ar_b <= ar_a) { *g0 = g_full; *out_rad_sc = 1.0f; *out_neck_r = r->neck_r; }
                break;
            }
            continue;
        }
        if ((r1 > 0.0f) == (r_b > 0.0f)) { s_b = s1; r_b = r1; if (side == -1) r_a *= 0.5f; side = -1; }
        else                             { s_a = s1; r_a = r1; if (side == +1) r_b *= 0.5f; side = +1; }
        if (s_b - s_a < 2.0e-6f) break;
    }
    return l_floor;
}

typedef struct {
    float cl_ms;
    float rho_mat;
    float q0;
    float f1_base_hz;
    float ratios[AERO_BODY_MODES];
    float weights[AERO_BODY_MODES];
    float compliance;
    float wall_abs;   /* visco-thermal loss of the bore wall relative to a smooth rigid one (porous, unglazed: > 1) */
} AeroMaterialSpec;

/*
 * Bore-wall loss of the porous body materials. The bore's Kirchhoff loss is the smooth-rigid-wall value (it agrees
 * with Openwind's visco-thermal bore); the presets were voiced when the engine counted it about 1.5x too high.
 * For pipes that only made everything a little more resonant. In the vessels the fundamental is damped by the
 * window, not the wall, so only their upper air modes rang longer (VESSEL: Q 47/65/85 -> 61/93/118 at 2.8, 5 and
 * 7 f1), and on short low notes the 3rd and 5th partials beat against them. Unglazed clay and gourd are porous:
 * their wall takes the difference, which leaves the fundamental's Q alone.
 */
#ifndef AERO_WALL_CLAY
#define AERO_WALL_CLAY    1.35f
#define AERO_WALL_CERAMIC 1.30f
#define AERO_WALL_GOURD   1.40f
#endif

static const AeroMaterialSpec AERO_MATERIALS[AERO_MAT_COUNT] = {
    /* 0: RIGID   */ {   0.0f,  2000.0f,  0.0f,    0.0f, {1.00f, 1.80f, 2.90f, 4.20f}, {0.00f, 0.00f, 0.00f, 0.00f}, 0.00f, 1.00f},
    /* 1: CLAY    */ {2180.0f,  1850.0f, 18.0f,  680.0f, {1.00f, 1.78f, 2.86f, 4.22f}, {1.00f, 0.78f, 0.45f, 0.22f}, 0.78f, AERO_WALL_CLAY},
    /* 2: CERAMIC */ {4500.0f,  2400.0f, 34.0f,  920.0f, {1.00f, 1.92f, 3.16f, 4.78f}, {0.92f, 0.85f, 0.56f, 0.30f}, 0.48f, AERO_WALL_CERAMIC},
    /* 3: BAMBOO  */ {1820.0f,   680.0f, 13.0f,  560.0f, {1.00f, 1.68f, 2.74f, 3.96f}, {1.00f, 0.82f, 0.52f, 0.24f}, 0.90f, 1.00f},
    /* 4: BOXWOOD */ {1400.0f,   920.0f, 10.0f,  520.0f, {1.00f, 1.84f, 2.95f, 4.30f}, {1.00f, 0.74f, 0.42f, 0.18f}, 0.72f, 1.00f},
    /* 5: GOURD   */ {1440.0f,   560.0f,  9.5f,  360.0f, {1.00f, 1.62f, 2.54f, 3.70f}, {1.15f, 0.76f, 0.38f, 0.15f}, 1.25f, AERO_WALL_GOURD},
    /* 6: BRASS   */ {3650.0f,  8500.0f, 42.0f, 1180.0f, {1.00f, 2.18f, 3.65f, 5.40f}, {0.80f, 0.90f, 0.68f, 0.44f}, 0.62f, 1.00f},
    /* 7: SILVER  */ {2950.0f, 10490.0f, 52.0f, 1320.0f, {1.00f, 2.12f, 3.55f, 5.20f}, {0.76f, 0.88f, 0.72f, 0.48f}, 0.58f, 1.00f},
    /* 8: GLASS   */ {5450.0f,  2500.0f, 65.0f, 1480.0f, {1.00f, 2.05f, 3.42f, 5.10f}, {0.78f, 0.92f, 0.75f, 0.52f}, 0.42f, 1.00f},
};

#ifdef AERO_BUILDER
#define AERO_ECHO_MAX 4096
/* Desktop only (tools/pipe.c): solve a pipe of given dimensions instead of carving one for a note. */
typedef struct {
    float bore_len_m, window_w_m, window_h_m, flue_h_m;   /* labium to foot; cut-up W; breadth H; flue height h */
    float window_cd;        /* vena-contracta factor of the window, both directions */
    float jet_speed;        /* convection speed of the jet wave over the jet velocity */
    float feedback, source; /* direct jet feedback and source distance, 1 = as published */
    float windway_m;        /* effective length of the windway; 0 = the jet speed does not pulse */
    AeroPortGeom g;
    float dp, dp_dc, du, pulse, vh_dc;          /* state: mouth pressure, its mean, jet speed ripple, ripple / U, feedback mean */
    float tap[AERO_JET_BUF_SIZE];               /* window velocity alone, indexed like the jet buffer */
    float f_res;                                /* first resonance of bore and window together */
    int   echo_n, wr;                           /* the bore as seen from the mouth: returning wave = echo * outgoing wave */
    float echo[AERO_ECHO_MAX], hist[2 * AERO_ECHO_MAX];
} AeroBuilderPipe;
static AeroBuilderPipe *aero_builder_pipe;
#endif

void aero_voice_compute_targets(const AeroParams *p, float fs_os, AeroTargets *out_targets) {
    if (fs_os < 16000.0f) fs_os = 44100.0f * (float)AERO_OS;
    float fs_1x  = fs_os * (1.0f / (float)AERO_OS);
    float f_note = clampf_aero(p->target_freq_hz, 60.0f, 1800.0f);
    float alpha  = clampf_aero(p->aperture_ratio, 0.00f, 1.00f);
    float w_scale = aero_window_scale(p->target_freq_hz);
    float w_mm   = clampf_aero(p->window_mm, 1.5f, 24.0f) * w_scale;
    float loss   = clampf_aero(p->wall_loss, 0.0f, 1.0f);
    float thick  = clampf_aero(p->wall_thick_mm, 2.0f, 12.0f) * 1.0e-3f;
    float p_pa   = clampf_aero(p->breath_pa, 0.0f, AERO_PA_MAX);
    float offset = clampf_aero(p->labium_offset, -2.50f, 2.50f);
    float rmix   = clampf_aero(p->rad_mix, 0.0f, 1.0f);

    float turb_sc = clampf_aero(p->turb_scale, 0.0f, 3.0f);
    float flue_sc = (p->flue_scale   > 0.05f) ? clampf_aero(p->flue_scale,   0.40f, 2.20f) : 1.0f;
    float vort_sc = (p->vortex_scale > 0.05f) ? clampf_aero(p->vortex_scale, 0.15f, 3.00f) : 1.0f;
    float kh_sc   = (p->kh_gain      > 0.05f) ? clampf_aero(p->kh_gain,      0.35f, 2.50f) : 1.0f;
    float bore_sc = (p->bore_scale   > 0.05f) ? clampf_aero(p->bore_scale,   0.50f, 2.60f) : 1.0f;
    float vc_rat  = (p->vc_ratio     > 0.05f) ? clampf_aero(p->vc_ratio,     0.22f, 0.58f) : 0.45f;
#ifdef AERO_BUILDER
    if (aero_builder_pipe) vc_rat = aero_builder_pipe->jet_speed;
#endif
    float rho     = (p->gas_rho      > 0.05f) ? clampf_aero(p->gas_rho,      0.20f, 2.40f) : AERO_RHO_AIR;
    float temp_c  = clampf_aero(p->air_temp_c, -10.0f, 50.0f);
    float taper   = (p->bore_taper   > 0.05f) ? clampf_aero(p->bore_taper,   0.25f, 2.20f) : 1.0f;
    float lattice = clampf_aero(p->hole_lattice,  0.0f, 1.0f);
    float embouch = clampf_aero(p->embouchure,    0.0f, 1.0f);
    float warmth  = clampf_aero(p->breath_warmth, 0.0f, 1.0f);
    float neck_r  = clampf_aero(p->neck_ratio,    0.0f, 1.0f);

    /* 1. Carve physical bore length cav_l from REFERENCE geometry (voiced by maker at nominal breath warmth) */
    uint8_t has_ref   = (p->ref_window_mm > 0.5f) ? 1u : 0u;
    float ref_alpha   = has_ref ? clampf_aero(p->ref_aperture,   0.00f, 1.00f) : alpha;
    float ref_w_mm    = has_ref ? (clampf_aero(p->ref_window_mm,  1.5f, 24.0f) * w_scale) : w_mm;
    float ref_thk     = (has_ref ? clampf_aero(p->ref_wall_mm,   2.0f, 12.0f)  : clampf_aero(p->wall_thick_mm, 2.0f, 12.0f)) * 1.0e-3f;
    float ref_bore    = (has_ref && p->ref_bore_scale > 0.05f) ? clampf_aero(p->ref_bore_scale, 0.50f, 2.60f) : bore_sc;
    float ref_off     = has_ref ? clampf_aero(p->ref_offset, -2.50f, 2.50f) : offset;
    float ref_taper   = (has_ref && p->ref_taper > 0.05f) ? clampf_aero(p->ref_taper, 0.25f, 2.20f) : taper;
    float ref_lattice = has_ref ? clampf_aero(p->ref_lattice,    0.0f, 1.0f) : lattice;
    float ref_embouch = has_ref ? clampf_aero(p->ref_embouchure, 0.0f, 1.0f) : embouch;

    float t_carve = 20.0f + 0.78f * warmth * (35.8f - 20.0f);
    float c_carve = AERO_C_SOUND * aero_sqrtf_nr((273.15f + t_carve) * (1.0f / 293.15f));

    AeroPortGeom g0;
    float ref_vort = (p->ref_vortex > 0.05f) ? clampf_aero(p->ref_vortex, 0.15f, 3.00f) : vort_sc;
    AeroCarveRef cref = { ref_bore, ref_taper, neck_r, ref_lattice, ref_embouch, ref_alpha, ref_w_mm, ref_thk, ref_off, ref_vort };
    float f_carve = f_note, rad_sc = 1.0f, neck_c = neck_r;
    float cav_l   = aero_carve_body(f_note, &cref, c_carve, fs_os, &g0, &f_carve, &rad_sc, &neck_c);

    /* 2. Base ambient gas properties c(T_amb) and nu(T_amb, rho) (breath warmth applied dynamically in loop) */
    float t_nom    = temp_c + ((temp_c < 35.8f) ? (0.78f * warmth * (35.8f - temp_c)) : 0.0f);
    float temp_rat = (273.15f + t_nom) * (1.0f / 293.15f);
    float sqrt_tr  = aero_sqrtf_nr(temp_rat);
    float c_sound  = AERO_C_SOUND * sqrt_tr;
    float nu_eff   = AERO_NU_AIR * (temp_rat * sqrt_tr) * (AERO_RHO_AIR / rho);

    /* 3. Live geometry on the fixed carved bore cav_l -> skip duplicate solve when identical to reference */
    AeroPortGeom g;
    uint8_t op_open = (alpha > 1.0e-5f) ? 1u : 0u;
    float d_eq = fabsf(alpha - ref_alpha) + fabsf(w_mm - ref_w_mm) * 0.1f + fabsf(thick - ref_thk) * 100.0f
               + fabsf(bore_sc - ref_bore) + fabsf(offset - ref_off) + fabsf(taper - ref_taper)
               + fabsf(lattice - ref_lattice) + fabsf(embouch - ref_embouch)
               + fabsf(rho - AERO_RHO_AIR) + fabsf(c_sound - c_carve) * 0.02f + fabsf(vort_sc - ref_vort);
    float f_res;
    if (d_eq < 1.0e-4f) {
        g     = g0;
        f_res = f_carve;
    } else {
        aero_geom_impedances(f_note, bore_sc * rad_sc, taper, neck_c, lattice, embouch,
                             alpha, w_mm, thick, offset, rho, c_sound, &g);
        f_res = aero_solve_passive_f1(cav_l, &g, op_open, c_sound, fs_os);
        if (op_open) {
            float u_nom = f_note * (ref_w_mm * 1.0e-3f) / AERO_ST_NOM;   /* the breath map follows the voiced window */
            g.r_op_play = aero_op_play_resistance(&g, AERO_TWO_PI * f_res, cav_l, op_open, c_sound, rho, u_nom, vort_sc);
            f_res = aero_solve_passive_f1(cav_l, &g, op_open, c_sound, fs_os);
        }
    }
#ifdef AERO_BUILDER
    if (aero_builder_pipe) {
        g        = aero_builder_pipe->g;
        cav_l    = aero_builder_pipe->bore_len_m;
        w_mm     = aero_builder_pipe->window_w_m * 1000.0f;
        ref_w_mm = w_mm;
        f_res    = aero_builder_pipe->f_res;
    }
#endif
    float omega_res = AERO_TWO_PI * f_res;

    /* 4. Pre-warped trapezoidal Foster WDF port parameters at active resonance omega_res */
    float half_w_ts   = clampf_aero(0.5f * omega_res / fs_os, 1.0e-4f, 1.4f);
    float tan_hw      = aero_tanf_pos(half_w_ts);
    float w_over_tan  = omega_res / tan_hw;

    float g_in_w      = w_over_tan * g.m_in_w;
    float g_rad_w     = w_over_tan * g.m_rad_w;
    float alpha_rad_w = clampf_aero(g.r_inf_w / (g_rad_w + g.r_inf_w), 1.0e-4f, 0.9995f);
    float r_th_w      = g_rad_w * alpha_rad_w;

    float b_jet  = (g.b_w < g.b_w0) ? g.b_w : g.b_w0;
    /* Flue height follows the family scaling of the windway breadth (h ~ r_base ~ f^-AERO_FAMILY_EXP, like the window), so the
     * cut-up ratio W/h and with it the jet gain e^{beta W/h} stay constant across the keyboard. The old 0.7..1.5 mm
     * clamp froze h on low notes while W kept growing, and they overblew. */
    float h_slit = flue_sc * clampf_aero(0.135f * g.b_w0, 0.00035f, 0.00480f);
#ifdef AERO_BUILDER
    if (aero_builder_pipe) { h_slit = aero_builder_pipe->flue_h_m; b_jet = aero_builder_pipe->window_h_m; }
#endif
    float s_j    = b_jet * h_slit;
    if (s_j > 0.42f * g.s_w) s_j = 0.42f * g.s_w;

    float w_m      = w_mm * 1.0e-3f;
    float dipole_k = 0.34f * rho * (b_jet / (g.b_w > 1.0e-4f ? g.b_w : 1.0e-4f))
                   * aero_sqrtf_nr(h_slit / (2.0f * w_m));

    /* 2-pole jet receptivity / instability-bandwidth filter at St_h = AERO_KH_STH + exact phase lag */
    float vj_ref  = aero_sqrtf_nr((2.0f * (p_pa > 1.0f ? p_pa : 1.0f)) / rho);
    float f_kh1   = clampf_aero(AERO_KH_STH * vj_ref / (h_slit > 1.0e-5f ? h_slit : 1.0e-5f), AERO_KH_FMIN, 0.28f * fs_os);
    float f_kh2   = clampf_aero(2.10f * f_kh1, 2.10f * AERO_KH_FMIN, 0.40f * fs_os);
    float c_kh1   = 1.0f - aero_expf_neg(AERO_TWO_PI * f_kh1 / fs_os);
    float c_kh2   = 1.0f - aero_expf_neg(AERO_TWO_PI * f_kh2 / fs_os);
    float w_ts    = clampf_aero(omega_res / fs_os, 1.0e-4f, 1.50f);
    float sin_w, cos_w;
    aero_sincosf_halfpi(w_ts, &sin_w, &cos_w);
    float r_kh1   = 1.0f - c_kh1;
    float r_kh2   = 1.0f - c_kh2;
    float kh_delay_os = 2.0f * ((aero_atan2f(r_kh1 * sin_w, 1.0f - r_kh1 * cos_w)
                       + aero_atan2f(r_kh2 * sin_w, 1.0f - r_kh2 * cos_w)) / w_ts);

    /* Port 1 viscous + Howe-Hirschberg grazing-flow resistance + asymmetric vena-contracta vortex loss */
    float a_w      = aero_sqrtf_nr(g.s_w * (1.0f / AERO_PI));
    float visc_k   = aero_sqrtf_nr(2.0f * rho * rho * nu_eff * omega_res);
    float r_visc_w = (g.leff_w / a_w) * visc_k / g.s_w;
    float r_lin_w  = (1.0f + 1.5f * loss) * r_visc_w;
    float r_graz_k = vort_sc * 0.24f * (rho * s_j) / (g.s_w * g.s_w);

    float cd_out     = 0.92f - 0.14f * loss;
    float cd_in      = 1.18f - 0.14f * loss;
#ifdef AERO_BUILDER
    if (aero_builder_pipe) cd_out = cd_in = aero_builder_pipe->window_cd;
#endif
    float k_vort_w   = vort_sc * (rho / (2.0f * cd_out * cd_out * g.s_w * g.s_w));
    float k_vort_win = vort_sc * (rho / (2.0f * cd_in  * cd_in  * g.s_w * g.s_w));

    /* Port 2 Normalized 3-Port Tonehole Tee + Foster WDF */
    float z_th_port2 = g.z_cL / (1.0f + g.lattice);
    float eta_op = 0.0f, theta_in_op = 1.0f, theta_th_op = 0.0f, alpha_rad_op = 0.5f;
    float a1_op = 1.0f, kap_op = 0.0f;
    if (op_open) {
        float g_in_op  = w_over_tan * g.m_in_op;
        float g_rad_op = w_over_tan * g.m_rad_op;
        alpha_rad_op   = clampf_aero(g.r_inf_op / (g_rad_op + g.r_inf_op), 1.0e-4f, 0.9995f);
        float r_th_op  = g_rad_op * alpha_rad_op;
        float g_tot_op = g_in_op + r_th_op;
        eta_op         = 1.0f / (g_tot_op > 1.0f ? g_tot_op : 1.0f);
        theta_in_op    = clampf_aero(eta_op * g_in_op, 0.0f, 1.0f);
        theta_th_op    = 1.0f - theta_in_op;

        float a_op      = g.r_foot * aero_sqrtf_nr(alpha);
        float a_op_safe = (a_op > 0.0004f) ? a_op : 0.0004f;
        float r_visc_op = (g.leff_op / a_op_safe) * visc_k / g.s_op;
        a1_op = 1.0f + eta_op * (z_th_port2 + (1.0f + 1.5f * loss) * r_visc_op);

        float cd_op     = 1.00f - 0.10f * loss;   /* K = 1/cd^2 ~ 1.0: middle of measured tonehole values (Dalmont 2002; Atig 2004: ~0.6..1.6) */
        float s_op_safe = (g.s_op > 1.0e-6f) ? g.s_op : 1.0e-6f;
        float k_vort_op = vort_sc * (rho / (2.0f * cd_op * cd_op * s_op_safe * s_op_safe));
        kap_op = eta_op * k_vort_op;
    }

    float stub_delay_os = 0.0f, stub_refl = 0.0f, fc_cutoff_hz = 0.0f;
    if (g.lattice > 0.01f && g.stub_ratio > 0.005f) {
        float l_stub = g.stub_ratio * cav_l + 0.613f * g.r_foot;
        stub_delay_os = clampf_aero((l_stub / c_sound) * fs_os, 1.5f, (float)(AERO_STUB_BUF_SIZE - 4u));
        stub_refl     = clampf_aero(0.92f - 0.12f * loss, 0.70f, 0.95f);
        float al_h    = (alpha > 0.36f * g.lattice) ? alpha : (0.36f * g.lattice);
        if (al_h > 1.0e-4f) {
            float s_bore_L = AERO_PI * g.r_foot * g.r_foot;
            float s_hole   = al_h * s_bore_L;
            float l_eh     = op_open ? g.leff_op : (thick + 1.45f * g.r_foot * aero_sqrtf_nr(al_h));
            float s_space  = clampf_aero(0.14f * cav_l + 0.014f, 0.015f, 0.085f);
            float denom_fc = s_bore_L * l_eh * s_space;
            fc_cutoff_hz   = clampf_aero((c_sound / AERO_TWO_PI) * aero_sqrtf_nr(s_hole / (denom_fc > 1.0e-12f ? denom_fc : 1.0e-12f)),
                                         350.0f, 14000.0f);
        }
    }

    float cork_delay_os = 0.0f;
    if (g.cork_coup > 0.01f && g.cork_len_m > 0.001f) {
        cork_delay_os = clampf_aero((2.0f * g.cork_len_m / c_sound) * fs_os, 1.5f, (float)(AERO_CORK_BUF_SIZE - 4u));
    }

    float flue_len_m   = clampf_aero(0.010f + 1.1f * thick, 0.011f, 0.024f);
    float flue_visc_k  = 12.0f * rho * nu_eff * 0.0018f;
    float cav_vol      = clampf_aero(g.cav_area_avg * cav_l, 8.0e-6f, 0.015f);
    float c_cav_ac     = cav_vol / (rho * c_sound * c_sound);
    float cav_dc_alpha = clampf_aero(1.0f / ((c_cav_ac * 18.0f + 2.5e-7f) * fs_1x), 50.0f, 28000.0f);
    float eff_open_rel = alpha + 0.35f * g.lattice;
    float g_leak_op    = (eff_open_rel * 18.0f + 0.025f) / fs_1x;
    float cav_dc_leak  = aero_expf_neg(clampf_aero(g_leak_op * 95.0f, 0.0003f, 0.65f));
    float vj_nom_ref   = (f_note * (ref_w_mm * 1.0e-3f)) / AERO_ST_NOM;
    float p_nom_pa     = clampf_aero(0.5f * rho * vj_nom_ref * vj_nom_ref, 20.0f, 6000.0f);
    float cav_bias_sc  = clampf_aero(1.45f / (p_nom_pa + 90.0f), 0.00024f, 0.065f);   /* offsets x5 with AERO_PA_MAX */
    float back_p_gain  = clampf_aero(0.28f * (1.0f - 0.55f * eff_open_rel), 0.06f, 0.30f);

    /*
     * 2-Pole Diffusive Kirchhoff Boundary-Layer Filter (Phase 3):
     *   Pole 1 (c_shelf) shapes sqrt(omega) high-frequency attenuation + globular mode scattering;
     *   Pole 2 (disp_c2 near 0.9*f_res) captures Kirchhoff low-frequency phase-velocity slowing
     *   v_p(omega) = c_0 * (1 - delta_v / r_c), stretching f2/f1 slightly in narrow bores.
     */
    uint32_t wall_mat = (uint32_t)p->body_material;
    if (wall_mat >= (uint32_t)AERO_MAT_COUNT) wall_mat = (uint32_t)AERO_MAT_RIGID;
    float wall_mult  = (1.0f + 3.5f * loss) * AERO_MATERIALS[wall_mat].wall_abs;
    float alpha_f1   = wall_mult * 1.045f * aero_sqrtf_nr(omega_res * nu_eff) / (c_sound * g.r_avg);
    float g0_1w      = aero_expf_neg(clampf_aero(alpha_f1 * cav_l, 0.0003f, 0.08f));

    float f_hf       = clampf_aero(6.0f * f_res + 1200.0f, 2200.0f, 12000.0f);
    float alpha_hf   = wall_mult * 1.045f * aero_sqrtf_nr((AERO_TWO_PI * f_hf) * nu_eff) / (c_sound * g.r_avg);
    float aspect     = clampf_aero(cav_l / (2.0f * g.r_body), 0.4f, 16.0f);
    float kl_res     = (omega_res * cav_l) / c_sound;
    float cone_open  = clampf_aero((0.80f - taper) * 2.5f, 0.0f, 1.0f);
    float helm_kl    = clampf_aero((1.42f - kl_res) * 2.4f, 0.0f, 1.0f) * (1.0f - cone_open);
    float wide_chamb = clampf_aero((bore_sc - 1.18f) * 1.35f, 0.0f, 1.0f) * (1.0f - cone_open);
    float helm_v     = helm_kl * wide_chamb;
    float vesselness = clampf_aero(1.0f - (aspect - 1.2f) * 0.16f, 0.0f, 1.0f) * (1.0f - cone_open);
    if (helm_v > vesselness) vesselness = helm_v;
    float f_duct     = clampf_aero((1.8412f * c_sound) / (AERO_TWO_PI * g.r_body), 1400.0f, 14000.0f);
    float ginf_1w    = aero_expf_neg(clampf_aero(alpha_hf * cav_l + 0.05f * vesselness + 0.10f * loss, 0.012f, 0.45f));
    if (ginf_1w > g0_1w - 0.008f) ginf_1w = g0_1w - 0.008f;

    float f_shelf_pipe = clampf_aero(6.5f * f_res + 900.0f, 1200.0f, 0.36f * fs_os);
    float f_shelf_helm = clampf_aero(0.90f * f_duct, 1800.0f, 0.36f * fs_os);
    float f_shelf      = f_shelf_pipe + helm_v * (f_shelf_helm - f_shelf_pipe);
    float c_shelf      = 1.0f - aero_expf_neg(AERO_TWO_PI * f_shelf / fs_os);

    float f_disp2    = clampf_aero(0.92f * f_res, 55.0f, 3200.0f);
    float disp_c2    = 1.0f - aero_expf_neg(AERO_TWO_PI * f_disp2 / fs_os);
    /* Single lumped round-trip dispersion pole on return path (2x depth = identical round-trip dispersion) */
    float disp_g2    = clampf_aero(2.50f * alpha_f1 * cav_l, 0.0008f, 0.088f);

    /* Exact combined 1-way phase delay of Kirchhoff boundary poles at omega_res */
    float rs     = 1.0f - c_shelf;
    float ds_re  = 1.0f - rs * cos_w;
    float ds_im  = rs * sin_w;
    float ds_m2  = ds_re * ds_re + ds_im * ds_im;
    float hs_re  = ginf_1w + (g0_1w - ginf_1w) * c_shelf * (ds_re / ds_m2);
    float hs_im  = -(g0_1w - ginf_1w) * c_shelf * (ds_im / ds_m2);

    float rd2    = 1.0f - disp_c2;
    float d2_re  = 1.0f - rd2 * cos_w;
    float d2_im  = rd2 * sin_w;
    float d2_m2  = d2_re * d2_re + d2_im * d2_im;
    float hd2_re = (1.0f - disp_g2) + disp_g2 * disp_c2 * (d2_re / d2_m2);
    float hd2_im = -disp_g2 * disp_c2 * (d2_im / d2_m2);

    float shelf_delay_1w = (-aero_atan2f(hs_im, hs_re) - 0.5f * aero_atan2f(hd2_im, hd2_re)) / w_ts;

    /*
     * Kirchhoff propagation exp(-(1+i) alpha L): the dispersion pole should add the phase term, not a
     * second helping of attenuation. Its low-pass blend also costs |Hd2(w_res)| ~ 1 - 1.25 alpha L per
     * round trip, which left the digital pipes ~1.5x more damped than Openwind's visco-thermal bore
     * (Q1 30 vs 47 on FLUTE). Rescale the shelf so the round trip at w_res is exactly exp(-2 alpha L).
     * Pure scale: phase (and the delay compensation above) is unchanged; DC loop gain stays < 1.
     */
    {
        float hs_mag  = aero_sqrtf_nr(hs_re * hs_re + hs_im * hs_im);
        float hd2_mag = aero_sqrtf_nr(hd2_re * hd2_re + hd2_im * hd2_im);
        float k_norm  = g0_1w / ((hs_mag > 1.0e-6f ? hs_mag : 1.0e-6f) * aero_sqrtf_nr(hd2_mag > 1.0e-6f ? hd2_mag : 1.0e-6f));
        if (k_norm * g0_1w > 0.9995f) k_norm = 0.9995f / g0_1w;
        if (k_norm < 1.0f) k_norm = 1.0f;
        g0_1w   *= k_norm;
        ginf_1w *= k_norm;
    }

    float oneway_os = (cav_l / c_sound) * fs_os - shelf_delay_1w;
    oneway_os = clampf_aero(oneway_os, 2.06f, (float)(AERO_HALF_BUF_SIZE - 16u));

    /* turbulence band corner: 0.65 U / W at the flux-source operating point (St 0.245) = 2.65 f1; kept there */
    float f_turb = clampf_aero(0.65f * (AERO_ST_NOM / 0.245f) * vj_ref / w_m, 350.0f, 5800.0f);
    /* Turbulence generator runs at 1x rate (fs_1x = 44.1 kHz, f_turb <= 5.8 kHz << Nyquist) */
    float c_turb = 1.0f - aero_expf_neg(AERO_TWO_PI * f_turb / fs_1x);

    /* Calibrated Rayleigh 1/r far-field radiation scale & inter-port time-of-flight L*cos(theta)/c */
    float w_norm      = (ref_w_mm / w_scale) * (1.0f / 6.2f);   /* preset size factor from the A4 window */
    float w_pow125    = w_norm * aero_sqrtf_nr(aero_sqrtf_nr(w_norm));
    float size_mic    = clampf_aero(w_pow125 * aero_powf_pos(ref_bore, 0.28f), 0.44f, 2.75f);
    float lg2_fn      = aero_log2f_pos(f_note * (1.0f / 440.0f));
    float r_mic       = 0.026f * size_mic * clampf_aero(aero_exp2f(AERO_MIC_EXP * lg2_fn), 0.055f, 3.8f);
    float rad_k0      = 0.66f * (rho * w_over_tan) / (4.0f * AERO_PI * r_mic);
    float rad_port_w  = 0.96f * rad_k0 * alpha_rad_w;
    float rad_port_op = (op_open || g.lattice > 0.02f) ? (0.44f * rad_k0 * alpha_rad_op) : 0.0f;
    float rad_scale   = 0.66f * (rho * fs_os) / (4.0f * AERO_PI * r_mic);
    float open_w      = clampf_aero(eff_open_rel * 25.0f, 0.0f, 1.0f);
    float closed_att  = AERO_CLOSED_ATT + (1.0f - AERO_CLOSED_ATT) * open_w;
    float bore_exp    = AERO_BORE_MIC_EXP_CLOSED + (AERO_BORE_MIC_EXP - AERO_BORE_MIC_EXP_CLOSED) * open_w;
    float bore_pa_sc  = (0.044f * closed_att / size_mic) * clampf_aero(aero_exp2f(-bore_exp * lg2_fn), 0.13f, 18.0f);

    float l_phys_tot  = cav_l * (1.0f + g.stub_ratio);
    float tof_1x      = clampf_aero((0.55f * l_phys_tot / c_sound) * fs_1x, 0.0f, (float)(AERO_TOF_BUF_SIZE - 6u));
    float stereo_sep  = clampf_aero(l_phys_tot * 0.48f, 0.02f, 0.28f);

    /* 4-mode vibro-acoustic shell formant & SI shunt bore-wall admittance solver */
    uint8_t mat_id = (p->body_material < AERO_MAT_COUNT) ? p->body_material : AERO_MAT_RIGID;
    float f_shift  = (p->formant_scale > 0.05f) ? clampf_aero(p->formant_scale, 0.40f, 2.50f) : 1.0f;
    float q_mult   = (p->body_q_scale  > 0.05f) ? clampf_aero(p->body_q_scale,  0.25f, 3.50f) : 1.0f;
    float b_mix    = clampf_aero(p->body_mix, 0.0f, 1.50f);
    const AeroMaterialSpec *ms = &AERO_MATERIALS[mat_id];

    float thick_mm = thick * 1000.0f;
    float s_thk_f  = aero_sqrtf_nr(thick_mm * (1.0f / 4.5f));
    float s_thk_c  = (4.5f / thick_mm) * (0.72f + 0.28f * s_thk_f);
    float inv_bsc  = 1.20f / bore_sc;
    float s_bore_f = aero_sqrtf_nr(inv_bsc) * (0.85f + 0.15f * inv_bsc);
    float fn_rat   = f_note * (1.0f / 440.0f);
    float s_reg    = aero_sqrtf_nr(aero_sqrtf_nr(aero_sqrtf_nr(fn_rat)));

    AeroTargets t;
    memset(&t, 0, sizeof(t));
    t.body_active     = (mat_id != AERO_MAT_RIGID && b_mix > 0.001f) ? 1u : 0u;
    t.body_mix        = (mat_id != AERO_MAT_RIGID) ? b_mix : 0.0f;
    t.body_cl_ms      = ms->cl_ms;
    t.body_compliance = (mat_id != AERO_MAT_RIGID) ? clampf_aero(ms->compliance * s_thk_c, 0.10f, 2.80f) : 0.0f;
    t.body_q1         = (mat_id != AERO_MAT_RIGID) ? clampf_aero(ms->q0 * q_mult, 1.8f, 160.0f) : 0.0f;

    if (mat_id != AERO_MAT_RIGID) {
        float f_base   = ms->f1_base_hz * s_thk_f * s_bore_f * s_reg * f_shift;
        float f_max_1x = 0.43f * fs_1x;
        float comp_rad = clampf_aero(0.55f + 0.45f * t.body_compliance, 0.40f, 1.55f);
        /* SI fluid-structure shunt coupling ratio: (rho_gas * c * S_wall) / (2 * rho_mat * h_wall * S_bore * omega_1) */
        float s_wall   = AERO_TWO_PI * g.r_avg * cav_l + (1.0f - alpha) * (AERO_PI * g.r_foot * g.r_foot);
        float m_areal  = ms->rho_mat * thick;
        float si_beta  = (rho * c_sound * s_wall) / (2.0f * m_areal * g.cav_area_avg * AERO_TWO_PI * (f_base > 80.0f ? f_base : 80.0f));
        float yield_si = clampf_aero((0.012f + 1.80f * si_beta) * t.body_compliance * b_mix, 0.0f, 0.055f);
        float w_sum    = ms->weights[0] + ms->weights[1] + ms->weights[2] + ms->weights[3];
        float inv_wsum = (w_sum > 0.01f) ? (1.0f / w_sum) : 0.25f;

        AERO_SOLV_NOUNROLL
        for (int k = 0; k < AERO_BODY_MODES; ++k) {
            float fk = clampf_aero(f_base * ms->ratios[k], 85.0f, f_max_1x);
            float qk = clampf_aero(ms->q0 * q_mult * (1.0f - 0.10f * (float)k), 1.8f, 160.0f);
            float r2 = 1.0f / qk;
            float gk = aero_tanf_pos(clampf_aero((AERO_PI * fk) / fs_1x, 1.0e-4f, 1.45f));
            float a1 = 1.0f / (1.0f + gk * (gk + r2));
            float a2 = gk * a1;
            float a3 = gk * a2;
            float q_tame  = clampf_aero(1.10f / aero_sqrtf_nr(aero_sqrtf_nr(qk * (1.0f / 12.0f))), 0.60f, 1.20f);
            float rad_eff = clampf_aero(0.75f + 0.30f * aero_sqrtf_nr(fk * (1.0f / 700.0f)), 0.75f, 1.55f);
            t.body_f_hz[k]       = fk;
            t.body_a1[k]         = a1;
            t.body_a2[k]         = a2;
            t.body_a3[k]         = a3;
            t.body_r2[k]         = r2;
            t.body_rad_gain[k]   = r2 * ms->weights[k] * comp_rad * q_tame * rad_eff * 0.45f;
            t.body_yield_gain[k] = yield_si * (ms->weights[k] * inv_wsum) * r2;
        }
    } else {
        uint8_t keep_prev = (out_targets && out_targets->body_a1[0] > 0.0f) ? 1u : 0u;
        AERO_SOLV_NOUNROLL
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
    t.z_c             = g.z_c0;
    t.z_c_foot        = g.z_cL;
    t.s_w             = g.s_w;
    t.s_op            = g.s_op;
    t.s_j             = s_j;
    t.kh_gain_sc      = kh_sc;
    t.dipole_k        = dipole_k;
    t.kh_c            = c_kh1;
    t.kh_c2           = c_kh2;
    t.kh_delay_os     = kh_delay_os;
    t.g_in_w          = g_in_w;
    t.r_th_w          = r_th_w;
    t.alpha_rad_w     = alpha_rad_w;
    t.r_lin_w         = r_lin_w;
    t.r_graz_k        = r_graz_k;
    t.k_vort_w        = k_vort_w;
    t.k_vort_w_in     = k_vort_win;
    t.rad_port_w      = rad_port_w;
    t.eta_op          = eta_op;
    t.theta_in_op     = theta_in_op;
    t.theta_th_op     = theta_th_op;
    t.alpha_rad_op    = alpha_rad_op;
    t.a1_op           = a1_op;
    t.kap_op          = kap_op;
    t.rad_port_op     = rad_port_op;
    t.flue_len_m      = flue_len_m;
    t.flue_visc_k     = flue_visc_k;
    t.back_p_gain     = back_p_gain;
    t.cav_dc_alpha    = cav_dc_alpha;
    t.cav_dc_leak     = cav_dc_leak;
    t.cav_bias_scale  = cav_bias_sc;
    t.p_nom_pa        = p_nom_pa;
    t.kl_r[0]         = g.kl_r[0];
    t.kl_r[1]         = g.kl_r[1];
    t.kl_r[2]         = g.kl_r[2];
    t.seg_equal       = g.is_cyl ? 0u : 1u;
    t.bore_taper      = taper;
    t.hole_lattice    = g.lattice;
    t.embouchure      = embouch;
    t.breath_warmth   = warmth;
    t.stub_delay_os   = stub_delay_os;
    t.stub_refl       = stub_refl;
    t.fc_cutoff_hz    = fc_cutoff_hz;
    t.cork_delay_os   = cork_delay_os;
    t.cork_coup       = g.cork_coup;
    t.cork_len_mm     = g.cork_len_m * 1000.0f;
    t.shelf_g0        = g0_1w;
    t.shelf_ginf      = ginf_1w;
    t.shelf_c         = c_shelf;
    t.disp_c2         = disp_c2;
    t.disp_g2         = disp_g2;
    t.turb_c          = c_turb;
    t.turb_gain       = 0.064f * turb_sc;
    t.rad_scale       = rad_scale;
    t.bore_pa_sc      = bore_pa_sc;
    t.tof_delay_1x    = tof_1x;
    t.stereo_sep      = stereo_sep;
    t.cav_vol_m3      = cav_vol;
    t.air_temp_c      = temp_c;
    t.gas_rho         = rho;
    t.window_m        = w_m;
    t.b_w_m           = g.b_w;
    t.b_jet_m         = b_jet;
    t.breath_pa       = p_pa;
    t.labium_offset   = offset;
    t.rad_mix         = rmix;
    t.vc_ratio        = vc_rat;
    t.two_over_rho    = 2.0f / rho;
    t.h_slit_m        = h_slit;
    t.nu_eff          = nu_eff;
    t.bore_diam_mm    = 2000.0f * g.r_body;
    t.c_sound_ms      = c_sound;
    t.cav_len_mm      = cav_l * 1000.0f;
    t.l_eff_mm        = g.leff_w * 1000.0f;
    t.f1_hz           = f_res;

    *out_targets = t;
}

float aero_fingering_ratio(const AeroParams *p, float fs_os) {
    if (fs_os < 16000.0f) fs_os = 44100.0f * (float)AERO_OS;
    if (p->ref_window_mm <= 0.5f) return 1.0f;
    float f_note      = clampf_aero(p->target_freq_hz, 60.0f, 1800.0f);
    float alpha       = clampf_aero(p->aperture_ratio, 0.00f, 1.00f);
    float ref_alpha   = clampf_aero(p->ref_aperture,   0.00f, 1.00f);
    if (fabsf(alpha - ref_alpha) < 1.0e-6f) return 1.0f;
    float ref_w_mm    = clampf_aero(p->ref_window_mm,  1.5f, 24.0f) * aero_window_scale(p->target_freq_hz);
    float ref_thk     = clampf_aero(p->ref_wall_mm,    2.0f, 12.0f) * 1.0e-3f;
    float ref_bore    = (p->ref_bore_scale > 0.05f) ? clampf_aero(p->ref_bore_scale, 0.50f, 2.60f) : 1.0f;
    float ref_off     = clampf_aero(p->ref_offset, -2.50f, 2.50f);
    float ref_taper   = (p->ref_taper > 0.05f) ? clampf_aero(p->ref_taper, 0.25f, 2.20f) : 1.0f;
    float ref_lattice = clampf_aero(p->ref_lattice,    0.0f, 1.0f);
    float ref_embouch = clampf_aero(p->ref_embouchure, 0.0f, 1.0f);
    float neck_r      = clampf_aero(p->neck_ratio,     0.0f, 1.0f);

    float d_alpha = (alpha > ref_alpha) ? (alpha - ref_alpha) : (ref_alpha - alpha);
    if (d_alpha <= 1.0e-5f) return 1.0f;

    AeroPortGeom g0, g_now;
    float ref_vort    = (p->ref_vortex > 0.05f) ? clampf_aero(p->ref_vortex, 0.15f, 3.00f) : 1.0f;
    AeroCarveRef cref = { ref_bore, ref_taper, neck_r, ref_lattice, ref_embouch, ref_alpha, ref_w_mm, ref_thk, ref_off, ref_vort };
    float f_ref = f_note, rad_sc = 1.0f, neck_c = neck_r;
    float cav_l = aero_carve_body(f_note, &cref, AERO_C_SOUND, fs_os, &g0, &f_ref, &rad_sc, &neck_c);

    aero_geom_impedances(f_note, ref_bore * rad_sc, ref_taper, neck_c, ref_lattice, ref_embouch,
                         alpha, ref_w_mm, ref_thk, ref_off, AERO_RHO_AIR, AERO_C_SOUND, &g_now);
    uint8_t now_open = (alpha > 1.0e-5f) ? 1u : 0u;
    float f_now = aero_solve_passive_f1(cav_l, &g_now, now_open, AERO_C_SOUND, fs_os);
    if (now_open) {
        float u_nom = f_note * (ref_w_mm * 1.0e-3f) / AERO_ST_NOM;
        g_now.r_op_play = aero_op_play_resistance(&g_now, AERO_TWO_PI * f_now, cav_l, now_open, AERO_C_SOUND, AERO_RHO_AIR, u_nom, ref_vort);
        f_now = aero_solve_passive_f1(cav_l, &g_now, now_open, AERO_C_SOUND, fs_os);
    }
    if (f_ref < 20.0f || f_now < 20.0f) return 1.0f;
    return clampf_aero(f_now / f_ref, 0.25f, 4.0f);
}

void aero_voice_set_params(AeroVoice *v, const AeroParams *p) {
    aero_voice_compute_targets(p, v->fs_os, &v->targets);
}

void aero_voice_update_breath_fast(AeroVoice *v, float breath_pa) {
    if (!v) return;
    float p_pa = clampf_aero(breath_pa, 0.0f, AERO_PA_MAX);
    v->targets.breath_pa = p_pa;

    float two_rho = (v->targets.two_over_rho > 0.1f) ? v->targets.two_over_rho : (2.0f / AERO_RHO_AIR);
    float h_slit  = (v->targets.h_slit_m > 1.0e-5f) ? v->targets.h_slit_m : 0.001f;
    float win_m   = (v->targets.window_m > 1.0e-4f) ? v->targets.window_m : 0.0055f;
    float fs_cur  = (v->fs_os > 16000.0f) ? v->fs_os : (44100.0f * (float)AERO_OS);
    float inv_fs  = 1.0f / fs_cur;

    float vj_ref  = aero_sqrtf_nr((p_pa > 1.0f ? p_pa : 1.0f) * two_rho);

    float f_kh1   = clampf_aero(AERO_KH_STH * vj_ref / (h_slit > 1.0e-5f ? h_slit : 1.0e-5f), AERO_KH_FMIN, 0.28f * fs_cur);
    float f_kh2   = clampf_aero(2.10f * f_kh1, 2.10f * AERO_KH_FMIN, 0.40f * fs_cur);
    float c_kh1   = 1.0f - aero_expf_neg(AERO_TWO_PI * f_kh1 * inv_fs);
    float c_kh2   = 1.0f - aero_expf_neg(AERO_TWO_PI * f_kh2 * inv_fs);
    v->targets.kh_c        = c_kh1;
    v->targets.kh_c2       = c_kh2;
    /* Same exact phase delay at the resonance as aero_voice_compute_targets (the DC group-delay
     * shortcut (1-c)/c ran up to ~0.4 sample long near 2 kHz, so the pitch moved whenever the
     * firmware switched between the full solve and this fast path). */
    float w_ts    = clampf_aero(AERO_TWO_PI * ((v->targets.f1_hz > 20.0f) ? v->targets.f1_hz : 440.0f) * inv_fs,
                                1.0e-4f, 1.50f);
    float sin_w, cos_w;
    aero_sincosf_halfpi(w_ts, &sin_w, &cos_w);
    float r_kh1   = 1.0f - c_kh1;
    float r_kh2   = 1.0f - c_kh2;
    v->targets.kh_delay_os = 2.0f * ((aero_atan2f(r_kh1 * sin_w, 1.0f - r_kh1 * cos_w)
                            + aero_atan2f(r_kh2 * sin_w, 1.0f - r_kh2 * cos_w)) / w_ts);

    float f_turb  = clampf_aero(0.65f * (AERO_ST_NOM / 0.245f) * vj_ref / win_m, 350.0f, 5800.0f);
    v->targets.turb_c = 1.0f - aero_expf_neg(AERO_TWO_PI * f_turb * (inv_fs * (float)AERO_OS));
}
