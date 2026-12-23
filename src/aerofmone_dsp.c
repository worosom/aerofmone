/* SPDX-License-Identifier: GPL-3.0-only */
#include "aero_dsp_internal.h"

#if defined(__GNUC__) || defined(__clang__)
#define AERO_NOINLINE __attribute__((noinline))
#define AERO_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define AERO_NOINLINE
#define AERO_UNLIKELY(x) (x)
#endif

/* Jet spatial amplification e^{beta W / h}, alpha_i = beta / h. Literature: alpha_i h ~ 0.1..0.5 (de la Cuadra
 * 2005), beta 0.26..0.3 in Auvray et al. 2012. 0.36: at 0.30 the lowest notes of the lattice presets sat at the
 * oscillation threshold (multiphonic with the n = 1 jet mode on acoustic mode 5) and middle-C attacks took
 * 250..340 ms to reach -6 dB; 0.42 started pushing notes into the wrong register. */
/*
 * Output ("microphone") gain from radiated pascals to full scale. The jet-drive operating point blows the
 * instruments at realistic pressures (~5x the earlier model), so they radiate ~2x more pressure; this restores
 * the original gain staging (mean steady RMS ~0.22, peaks under the 0.62 per-voice knee and the 0.82 bus limiter).
 */
#ifndef AERO_OUT_GAIN
#define AERO_OUT_GAIN 0.56f
#endif

/*
 * Breath-turbulence voicing. Its empirical references were set for jet speeds at the flux-source operating point
 * (St 0.245): the Mach reference 13.5 m/s becomes 13.5 * 0.245 / AERO_ST_NOM, and the in-window noise source is a
 * fraction of the coherent jet-drive amplitude (AERO_TURB_BAL calibrates the mean harmonic-to-noise ratio of the
 * presets back to the original voicing).
 */
#define AERO_TURB_U_REF (13.5f * 0.245f / AERO_ST_NOM)
#ifndef AERO_TURB_BAL
#define AERO_TURB_BAL 0.63f
#endif

#ifndef AERO_JET_BETA
#define AERO_JET_BETA 0.36f
#endif

/*
 * Bickley half-width of the jet over the flue height, b / h. Matching the jet's momentum to the flue exit gives 2/5 for
 * a developed (parabolic) exit profile and 3/4 for the flat profile of a short windway (Verge 1995, section 4.2.5).
 * The instrument is voiced at 2/5; tools/pipe.c uses 3/4, which fits measured pipes better (docs/05).
 */
#ifndef AERO_JET_HALFWIDTH
#define AERO_JET_HALFWIDTH 0.4f
#endif

/*
 * Saturation of the jet wave. e^{beta W/h} is linear theory: the deflection it predicts at the labium is unbounded
 * (11 half-widths on BOTTLE, 20+ on any pipe while the breath falls and the bore still rings), and tanh() of such
 * a wave is a square wave whose d/dt, the jet-drive source, is a train of 4-sample spikes with a flat spectrum. A
 * real jet rolls up once its displacement is about its own thickness (the regime the discrete-vortex models
 * describe; the canonical recorder case, W/h = 4 and v_ac/U_B ~ 0.15..0.25, works out to 1..2 half-widths), so the
 * wave amplitude follows the Stuart-Landau form A / sqrt(1 + (A/A_s)^2): the small-signal gain, and with it
 * thresholds and attack times, is untouched. A_s = AERO_JET_SAT flue-exit half-widths, seen by the labium in
 * half-widths of the SPREAD jet, b_W = 0.4 h + (AERO_JET_SPREAD_LAM + AERO_JET_SPREAD_TURB u_turb) W,
 * u_turb = Re^2 / (580^2 + Re^2): the spreading law of the flux-source engine. 7 is the value at which the
 * presets' mean spectral centroid equals the original voicing (3.5 spread half-widths on recorder-class
 * presets, 2.7 on BOTTLE).
 */
#ifndef AERO_JET_SAT
#define AERO_JET_SAT 7.0f
#endif

/*
 * Spread of the jet's convection delay. Disturbances do not all travel at one speed: measured c_p / U_B runs
 * 0.3..0.5 with frequency and position across the jet. The labium therefore sees the window velocity through a
 * distribution of delays tau (1 -+ a), here three taps weighted 1/4, 1/2, 1/4: response cos^2(pi f tau a). At the
 * first hydrodynamic mode of the jet (f tau ~ 1/4, in any register) that costs 0.5 dB; at the second (f tau ~ 5/4,
 * about 1.25 jet wavelengths in the window) 17 dB. With a single delay the second mode drove the octave of
 * long-cut-up pipes at full level once the breath faded to 13..20% of the playing pressure, and a vessel's second
 * air mode at 25%: in a slow release 16 of 128 preset/notes left their fundamental (now 1, at -19 dB).
 * Unlike a lower receptivity corner, this does not tilt the gain between the registers (OVERBLOW keeps its octave
 * up to C6); it costs ~7% in attack time.
 */
#ifndef AERO_JET_DISP
#define AERO_JET_DISP 0.30f
#endif
#ifndef AERO_JET_SPREAD_LAM
#define AERO_JET_SPREAD_LAM 0.036f
#endif
#ifndef AERO_JET_SPREAD_TURB
#define AERO_JET_SPREAD_TURB 0.034f
#endif

/* Globally C^3-continuous Bickley + turbulent-skirt flux-splitting polynomial (zero fdiv, 6 fmul + 3 fadd).
 * Matches 0.82*tanh(1.06*eta) + 0.18*tanh(0.38*eta) to < 0.014 across R with vanishing 1st..3rd derivatives at +-1. */
static inline float aero_bickley_split_c3(float eta) {
    float u  = clampf_fast(0.42857143f * eta, -1.0f, 1.0f);
    float u2 = u * u;
    return u * (2.1875f + u2 * (-2.1875f + u2 * (1.3125f - 0.3125f * u2)));
}

typedef struct {
    float ca;
    float trans_damp, d_trans_damp;
    float body_damp;
    float kl_r0, kl_r1, kl_r2, kl_r_short;
    float shelf_ginf, shelf_dg, shelf_c;
    float disp_c2, disp_g2, disp_1mg2;
    float lat, inv_1plat, stub_refl, foot_rad_sc;
    float stub_dly, d_stub_dly, cork_dly, d_cork_dly, d_tof_mid;   /* delays read on per-sample ramps, as the jet's */
    float eta_op, theta_th_op, alpha2_op, a1_op, inv_a1_op, kap4n_op, z_th_port2;
    float cork_g, inv_1pcork, z_th_0;
    float d_z_th_0, d_z_th_port2;   /* the junction impedances glide per sample: a step is a step in the bore wave */
    /* Per-sample ramps of everything that sets a port flow or its radiated pressure (value at the sub-block
     * start + increment). g2 = 2 g + dg: the inertance update s = g2 u - s restates the state for the next
     * sample's port resistance, so the flow stays continuous while the inertance glides. */
    float g2_w, d_g2_w, d_inv_a_w, d_r_th_w, d_kv4n_out, d_kv4n_in;
    float g2_op, d_g2_op, d_eta_op, d_theta_th_op, d_inv_a1_op, d_kap4n_op, d_rad_port_op, d_foot_rad_sc;
    float r_th_w, alpha2_w, a_w, inv_a_w, kv4n_out, kv4n_in, inv_sw;
    float rad_port_w, d_rad_w;
    float rad_port_op, bore_sc, d_bore_sc;
    float rad_mix, one_m_rmix;
    float kh_c1, kh_c2, turb_c, dc_r;
    float kh_eta_gain, p_drive, d_p_drive, turb_base, wind_base, turb_eta_seed, y0_eff;
    float d_kh_eta_gain, d_turb_eta_seed, d_y0_eff;
    float p_onset;       /* (rho delta_d b / W) dU/dt: jet-formation term of d/dt Q_in (zero in steady blowing) */
    float d_p_onset;
    float jet_dly, d_jet_dly;   /* convection delay in samples at the sub-block start, and its per-sample ramp */
    float jet_spr, d_jet_spr;   /* half-width of the convection-delay spread (samples), ramped likewise */
    float q_jet_scale;
    float tof_mid, st_sep, sm_body_mix;
    uint8_t short_bore;
    uint8_t seg_eq;      /* equal-section split: sections 0..2 also carry the Thiran fraction */
    uint8_t has_lat;
    uint8_t op_active;
    uint8_t has_cork;
    uint8_t jet_active;
    uint8_t run_body;
} AeroSubCoeffs;

/* Tight I-cache-resident native 44.1 kHz 4-section waveguide + Foster WDF + Bickley jet loop (sub <= 16 frames) */
static AERO_NOINLINE void aero_run_bore_sub(AeroVoice * __restrict v,
                                            const AeroSubCoeffs * __restrict sc,
                                            uint32_t sub,
                                            float * __restrict flow_out,
                                            float * __restrict wall_out,
                                            float * __restrict pw_out,
                                            float * __restrict pop_out) {
    float (* __restrict seg_fwd)[AERO_SEG_BUF_SIZE] = v->seg_fwd;
    float (* __restrict seg_rev)[AERO_SEG_BUF_SIZE] = v->seg_rev;

    uint32_t cav_wr   = v->cav_wr;
    uint32_t jet_wr   = v->jet_wr;
    uint32_t rng      = v->rng_state;
    float denorm_sign = v->denorm_sign;

    const uint32_t tap0 = (uint32_t)v->seg_tap_a[0];
    const uint32_t tap1 = (uint32_t)v->seg_tap_a[1];
    const uint32_t tap2 = (uint32_t)v->seg_tap_a[2];
    const uint32_t tap3 = (uint32_t)v->seg_tap_a[3];
    float fwd_ax = v->fwd_thiran_ax, fwd_ay = v->fwd_thiran_ay;
    float rev_ax = v->rev_thiran_ax, rev_ay = v->rev_thiran_ay;
    float * __restrict ap = v->seg_ap;      /* fx[3] fy[3] rx[3] ry[3] */
    const uint8_t seg_eq = sc->seg_eq;
    int32_t bore_xfade = v->bore_xfade;

    float shelf_fwd_lp  = v->shelf_fwd_lp;
    float shelf_rev_lp  = v->shelf_rev_lp;
    float disp_rev_lp2  = v->disp_rev_lp2;
    float wdf_s_w       = v->wdf_s_w;
    float wdf_s_rad_w   = v->wdf_s_rad_w;
    float kh_lp         = v->kh_lp;
    float kh_lp2        = v->kh_lp2;
    float kh_lp3        = v->kh_lp3;
    float kh_lp4        = v->kh_lp4;
    float turb_lp1      = v->turb_lp1;
    float turb_lp2      = v->turb_lp2;
    float dc_prev_x     = v->dc_prev_x;
    float dc_prev_y     = v->dc_prev_y;
    const float wall_yield_pa = v->wall_yield_pa;

    const float ca    = sc->ca;
    float trans_damp  = sc->trans_damp;
    float rad_port_w  = sc->rad_port_w;
    float bore_sc     = sc->bore_sc;
    float p_drive     = sc->p_drive;

    float p0_mouth_sum = 0.0f;
    float q_jet_sum    = 0.0f;
    float kh_sq_sum    = 0.0f;
    float last_eta     = -sc->y0_eff;
    float split_prev   = v->jet_split_prev;
    float kh_g = sc->kh_eta_gain, y0_e = sc->y0_eff, t_seed = sc->turb_eta_seed;
    float jet_d = sc->jet_dly, p_on = sc->p_onset, jet_s = sc->jet_spr;
    float z_th0 = sc->z_th_0, z_thL = sc->z_th_port2;
    float g2w = sc->g2_w, inv_aw = sc->inv_a_w, r_thw = sc->r_th_w, kvo = sc->kv4n_out, kvi = sc->kv4n_in;
    float g2o = sc->g2_op, eta_o = sc->eta_op, th_th_o = sc->theta_th_op, inv_a1o = sc->inv_a1_op;
    float kap_o = sc->kap4n_op, rad_o = sc->rad_port_op, foot_sc = sc->foot_rad_sc;
    float wdf_s_op = v->wdf_s_op;
    float stub_d = sc->stub_dly, cork_d = sc->cork_dly;

    for (uint32_t i = 0; i < sub; ++i) {
        trans_damp += sc->d_trans_damp;
        rad_port_w += sc->d_rad_w;
        bore_sc    += sc->d_bore_sc;
        p_drive    += sc->d_p_drive;
        z_th0      += sc->d_z_th_0;
        denorm_sign = -denorm_sign;
        float denorm = denorm_sign * AERO_DENORM;

        float w_old = 0.0f;
        const uint8_t do_xfade = AERO_UNLIKELY(bore_xfade > 0) ? 1u : 0u;
        if (AERO_UNLIKELY(do_xfade)) {
            float u = (float)bore_xfade * v->bore_xfade_inv;
            w_old   = u * u * (3.0f - 2.0f * u);
            bore_xfade--;
        }

        /* 1. Read 4-section waveguide segments with balanced segment delays */
        uint32_t idx0 = (cav_wr - tap0) & AERO_SEG_BUF_MASK;
        uint32_t idx1 = (cav_wr - tap1) & AERO_SEG_BUF_MASK;
        uint32_t idx2 = (cav_wr - tap2) & AERO_SEG_BUF_MASK;
        uint32_t idx3 = (cav_wr - tap3) & AERO_SEG_BUF_MASK;
        float f_out0 = seg_fwd[0][idx0];
        float f_out1 = seg_fwd[1][idx1];
        float f_out2 = seg_fwd[2][idx2];
        float r_out0 = seg_rev[0][idx0];
        float r_out1 = seg_rev[1][idx1];
        float r_out2 = seg_rev[2][idx2];

        float f_xa   = seg_fwd[3][idx3];
        float f_out3 = ca * (f_xa - fwd_ay) + fwd_ax + denorm;
        fwd_ax = f_xa;
        fwd_ay = f_out3;

        float r_xa   = seg_rev[3][idx3];
        float r_out3 = ca * (r_xa - rev_ay) + rev_ax + denorm;
        rev_ax = r_xa;
        rev_ay = r_out3;

        if (seg_eq) {
            /* Stepped bore: the same Thiran fraction on every section keeps the junctions at L/4 steps */
            /* States live in memory and are touched only here, so cylinder presets pay no register pressure */
            float y;
            y = ca * (f_out0 - ap[3])  + ap[0]  + denorm; ap[0]  = f_out0; ap[3]  = y; f_out0 = y;
            y = ca * (f_out1 - ap[4])  + ap[1]  + denorm; ap[1]  = f_out1; ap[4]  = y; f_out1 = y;
            y = ca * (f_out2 - ap[5])  + ap[2]  + denorm; ap[2]  = f_out2; ap[5]  = y; f_out2 = y;
            y = ca * (r_out0 - ap[9])  + ap[6]  + denorm; ap[6]  = r_out0; ap[9]  = y; r_out0 = y;
            y = ca * (r_out1 - ap[10]) + ap[7]  + denorm; ap[7]  = r_out1; ap[10] = y; r_out1 = y;
            y = ca * (r_out2 - ap[11]) + ap[8]  + denorm; ap[8]  = r_out2; ap[11] = y; r_out2 = y;
        }

        if (AERO_UNLIKELY(do_xfade && v->seg_equal_b)) {
            /* Old equal-section taps: stateless linear-interpolated read at the old per-section delay */
            uint32_t ib  = (cav_wr - (uint32_t)v->bore_kb) & AERO_SEG_BUF_MASK;
            uint32_t ib1 = (ib - 1u) & AERO_SEG_BUF_MASK;
            float fb = v->bore_fbf;
            f_out0 += w_old * (seg_fwd[0][ib] + fb * (seg_fwd[0][ib1] - seg_fwd[0][ib]) - f_out0);
            f_out1 += w_old * (seg_fwd[1][ib] + fb * (seg_fwd[1][ib1] - seg_fwd[1][ib]) - f_out1);
            f_out2 += w_old * (seg_fwd[2][ib] + fb * (seg_fwd[2][ib1] - seg_fwd[2][ib]) - f_out2);
            f_out3 += w_old * (seg_fwd[3][ib] + fb * (seg_fwd[3][ib1] - seg_fwd[3][ib]) - f_out3);
            r_out0 += w_old * (seg_rev[0][ib] + fb * (seg_rev[0][ib1] - seg_rev[0][ib]) - r_out0);
            r_out1 += w_old * (seg_rev[1][ib] + fb * (seg_rev[1][ib1] - seg_rev[1][ib]) - r_out1);
            r_out2 += w_old * (seg_rev[2][ib] + fb * (seg_rev[2][ib1] - seg_rev[2][ib]) - r_out2);
            r_out3 += w_old * (seg_rev[3][ib] + fb * (seg_rev[3][ib1] - seg_rev[3][ib]) - r_out3);
        } else if (AERO_UNLIKELY(do_xfade)) {
            uint32_t ib0 = (cav_wr - (uint32_t)v->seg_tap_b[0]) & AERO_SEG_BUF_MASK;
            uint32_t ib1 = (cav_wr - (uint32_t)v->seg_tap_b[1]) & AERO_SEG_BUF_MASK;
            uint32_t ib2 = (cav_wr - (uint32_t)v->seg_tap_b[2]) & AERO_SEG_BUF_MASK;
            uint32_t ib3 = (cav_wr - (uint32_t)v->seg_tap_b[3]) & AERO_SEG_BUF_MASK;
            f_out0 += w_old * (seg_fwd[0][ib0] - f_out0);
            f_out1 += w_old * (seg_fwd[1][ib1] - f_out1);
            f_out2 += w_old * (seg_fwd[2][ib2] - f_out2);
            r_out0 += w_old * (seg_rev[0][ib0] - r_out0);
            r_out1 += w_old * (seg_rev[1][ib1] - r_out1);
            r_out2 += w_old * (seg_rev[2][ib2] - r_out2);

            float cb   = v->bore_cb;
            float f_xb = seg_fwd[3][ib3];
            float f_yb = cb * (f_xb - v->fwd_thiran_by) + v->fwd_thiran_bx + denorm;
            v->fwd_thiran_bx = f_xb;
            v->fwd_thiran_by = f_yb;
            f_out3 += w_old * (f_yb - f_out3);

            float r_xb = seg_rev[3][ib3];
            float r_yb = cb * (r_xb - v->rev_thiran_by) + v->rev_thiran_bx + denorm;
            v->rev_thiran_bx = r_xb;
            v->rev_thiran_by = r_yb;
            r_out3 += w_old * (r_yb - r_out3);
        }

        /* Internal 1-multiply passive Kelly-Lochbaum conical/stepped junctions */
        float f_in1, f_in2, f_in3, r_in0, r_in1, r_in2;
        if (AERO_UNLIKELY(sc->short_bore)) {
            float s_kl = sc->kl_r_short * (f_out0 - r_out3);
            f_in3 = f_out0 + s_kl;
            r_in0 = r_out3 + s_kl;
            f_in1 = f_out0;
            f_in2 = f_out0;
            r_in1 = r_out3;
            r_in2 = r_out3;
        } else {
            float s_kl0 = sc->kl_r0 * (f_out0 - r_out1);
            f_in1 = f_out0 + s_kl0;
            r_in0 = r_out1 + s_kl0;

            float s_kl1 = sc->kl_r1 * (f_out1 - r_out2);
            f_in2 = f_out1 + s_kl1;
            r_in1 = r_out2 + s_kl1;

            float s_kl2 = sc->kl_r2 * (f_out2 - r_out3);
            f_in3 = f_out2 + s_kl2;
            r_in2 = r_out3 + s_kl2;
        }

        float p_fwd_raw = f_out3 * trans_damp - wall_yield_pa;
        float p_rev_raw = r_out0 * trans_damp - wall_yield_pa;

        /* Kirchhoff boundary loss + lumped round-trip low-frequency dispersion */
        shelf_fwd_lp += sc->shelf_c * (p_fwd_raw - shelf_fwd_lp) + denorm;
        float p_L_in  = sc->shelf_ginf * p_fwd_raw + sc->shelf_dg * shelf_fwd_lp;

        shelf_rev_lp += sc->shelf_c * (p_rev_raw - shelf_rev_lp) + denorm;
        float p_rev_s1 = sc->shelf_ginf * p_rev_raw + sc->shelf_dg * shelf_rev_lp;
        disp_rev_lp2 += sc->disp_c2 * (p_rev_s1 - disp_rev_lp2) + denorm;
        float p_0_in   = sc->disp_1mg2 * p_rev_s1 + sc->disp_g2 * disp_rev_lp2;

#ifdef AERO_BUILDER
        /* The bore of the forward mode, with its holes, replaces the four sections: they run on, unheard. */
        if (aero_builder_pipe) {
            AeroBuilderPipe *bp = aero_builder_pipe;
            const float *h = bp->hist + bp->wr;          /* h[0] = the last outgoing sample, h[1] the one before */
            float a[8] = { 0 };
            for (int k = 0; k < bp->echo_n; k += 8) for (int j = 0; j < 8; ++j) a[j] += bp->echo[k + j] * h[k + j];
            p_0_in = a[0] + a[1] + a[2] + a[3] + a[4] + a[5] + a[6] + a[7];
        }
#endif

        /* 2. Port 2 (x = L): 3-Port Shunt Tonehole Tee + Foster WDF (fast-pathed when closed) */
        float p_L_out  = p_L_in;
        float p_rad_op = 0.0f;
        if (sc->op_active) {
            float p_stub_in   = 0.0f;
            float p_foot_rad  = 0.0f;
            float p_foot_refl = 0.0f;
            if (sc->has_lat) {
                stub_d += sc->d_stub_dly;
                int32_t  si  = (int32_t)stub_d;
                float    sfr = stub_d - (float)si;
                uint32_t sp0 = (v->stub_wr - (uint32_t)si) & AERO_STUB_BUF_MASK;
                uint32_t sp1 = (sp0 - 1u) & AERO_STUB_BUF_MASK;
                float f_foot = (v->stub_fwd[sp0] + sfr * (v->stub_fwd[sp1] - v->stub_fwd[sp0])) * trans_damp;
                p_stub_in    = (v->stub_rev[sp0] + sfr * (v->stub_rev[sp1] - v->stub_rev[sp0])) * trans_damp;
                v->stub_lp  += 0.42f * (f_foot - v->stub_lp) + denorm;
                p_foot_refl  = -sc->stub_refl * v->stub_lp;
                p_foot_rad   = foot_sc * (f_foot - v->stub_lp);
                foot_sc     += sc->d_foot_rad_sc;
            }

            float p_j2_open = (2.0f * p_L_in + 2.0f * sc->lat * p_stub_in) * sc->inv_1plat;
            float b_op      = eta_o * (p_j2_open + wdf_s_op) + th_th_o * v->wdf_s_rad_op;
            /* u = 2b / (a + sqrt(a^2 + k|b|)) rewritten as (b/a)(1 - t/(1+q)^2), t = k|b|/a^2, q = sqrt(1+t):
             * exact linear part whatever the fast-sqrt error (see port 1 below), loss factor <= 1 */
            float t_op      = kap_o * fabsf(b_op);
            float qp_op     = 1.0f + aero_sqrtf_1nr(1.0f + t_op);
            float u_op      = (b_op * inv_a1o) * (1.0f - t_op / (qp_op * qp_op));
            p_rad_op        = rad_o * (u_op - v->wdf_s_rad_op) + p_foot_rad;
            wdf_s_op        = g2o * u_op - wdf_s_op + denorm;
            g2o += sc->d_g2_op; eta_o += sc->d_eta_op; th_th_o += sc->d_theta_th_op;
            inv_a1o += sc->d_inv_a1_op; kap_o += sc->d_kap4n_op; rad_o += sc->d_rad_port_op;
            v->wdf_s_rad_op += sc->alpha2_op * (u_op - v->wdf_s_rad_op) + denorm;
            z_thL          += sc->d_z_th_port2;
            float p_j2      = p_j2_open - z_thL * u_op;
            p_L_out         = p_j2 - p_L_in;
            if (sc->has_lat) {
                uint32_t sw = (v->stub_wr + 1u) & AERO_STUB_BUF_MASK;
                v->stub_wr      = sw;
                v->stub_fwd[sw] = p_j2 - p_stub_in;
                v->stub_rev[sw] = p_foot_refl;
            }
        }

        /* 3. Port 1 (x = 0): Headjoint Cork Tee + Bickley K-H Jet + Foster WDF Window */
        float p_jet     = 0.0f;
        float free_wind = 0.0f;
        if (sc->jet_active) {
            float white = aero_rand_bipolar(&rng);
            turb_lp1 += sc->turb_c * (white - turb_lp1) + denorm;
            turb_lp2 += sc->turb_c * (turb_lp1 - turb_lp2) - denorm;
            float noise_pre = turb_lp1 - 0.55f * turb_lp2;

            /* The convection delay follows the jet speed, which the mouth pressure and the breath envelope keep
             * moving: read per sample on a ramp. Stepped per sub-block, the tap jumped up to a sample each time
             * in a steady bass note and several during a release, a 2.76 kHz line under the tone. */
            jet_d += sc->d_jet_dly;
            jet_s += sc->d_jet_spr;
            int32_t  ji  = (int32_t)jet_d;
            float    jfr = jet_d - (float)ji;
            uint32_t jp0 = (jet_wr - (uint32_t)ji) & AERO_JET_BUF_MASK;
            uint32_t jp1 = (jp0 - 1u) & AERO_JET_BUF_MASK;
            float v_ac_del = v->jet_buf[jp0] + jfr * (v->jet_buf[jp1] - v->jet_buf[jp0]);
            /* Spread of convection delays (see AERO_JET_DISP): taps at tau (1 -+ a), weights 1/4, 1/2, 1/4 */
            float    dlo = jet_d - jet_s, dhi = jet_d + jet_s;
            int32_t  jl  = (int32_t)dlo, jh = (int32_t)dhi;
            float    lfr = dlo - (float)jl, hfr = dhi - (float)jh;
            uint32_t lp0 = (jet_wr - (uint32_t)jl) & AERO_JET_BUF_MASK, lp1 = (lp0 - 1u) & AERO_JET_BUF_MASK;
            uint32_t hp0 = (jet_wr - (uint32_t)jh) & AERO_JET_BUF_MASK, hp1 = (hp0 - 1u) & AERO_JET_BUF_MASK;
            float v_lo = v->jet_buf[lp0] + lfr * (v->jet_buf[lp1] - v->jet_buf[lp0]);
            float v_hi = v->jet_buf[hp0] + hfr * (v->jet_buf[hp1] - v->jet_buf[hp0]);
            v_ac_del = 0.5f * v_ac_del + 0.25f * (v_lo + v_hi);

            kh_lp  += sc->kh_c1 * (v_ac_del - kh_lp) + denorm;
            kh_lp2 += sc->kh_c2 * (kh_lp - kh_lp2) + denorm;
            kh_lp3 += sc->kh_c1 * (kh_lp2 - kh_lp3) + denorm;
            kh_lp4 += sc->kh_c2 * (kh_lp3 - kh_lp4) + denorm;
            kh_sq_sum += kh_lp4 * kh_lp4;

            kh_g += sc->d_kh_eta_gain; y0_e += sc->d_y0_eff; t_seed += sc->d_turb_eta_seed;
            float eta_norm = (kh_g * kh_lp4) + t_seed * noise_pre - y0_e;
            last_eta = eta_norm;

            float split_th   = aero_bickley_split_c3(eta_norm);
            /* Jet drive (Verge 1997; Auvray et al. 2012 eq. 14): dp = (rho delta_d b U_B / W) d/dt tanh((eta - y0)/b).
             * p_drive carries that coefficient times fs, so the backward difference is the time derivative. */
            p_on += sc->d_p_onset;
#ifdef AERO_BUILDER
            /* The mouth pressure makes the jet velocity pulse: rho l du/dt = -p - rho U u (Ernoult 2016, eq. 5.3). */
            if (aero_builder_pipe && aero_builder_pipe->windway_m > 0) {
                AeroBuilderPipe *bp = aero_builder_pipe;
                float u_j = (v->v_j_state > 1.0f) ? v->v_j_state : 1.0f, rho = v->targets.gas_rho;
                float share = 1.0f - bp->g.m_in_w / (bp->g.m_in_w + bp->g.m_rad_w);
                bp->dp_dc += 0.0007f * (bp->dp - bp->dp_dc);
                bp->du    -= (share * (bp->dp - bp->dp_dc) / rho + u_j * bp->du) / (bp->windway_m * v->fs);
                bp->pulse  = clampf_fast(bp->du / u_j, -0.6f, 0.6f);
                split_th  *= 1.0f + bp->pulse;
            }
#endif
            float p_coherent = p_drive * (split_th - split_prev) + p_on * (1.0f + split_th);
            split_prev = split_th;
            q_jet_sum += sc->q_jet_scale * split_th;

            float miss_amt   = split_th * split_th;
            float edge_hit   = 1.0f - miss_amt;
            float miss_in    = (eta_norm < 0.0f) ? (-split_th) : 0.0f;
            float edge_mod   = 0.26f + 0.24f * miss_in + 0.74f * edge_hit;
            float noise_hp   = clampf_fast(0.55f + 0.14f * split_th, 0.28f, 0.82f);
            float noise_band = turb_lp1 - noise_hp * turb_lp2;

            p_jet     = p_coherent + (sc->turb_base * edge_mod) * noise_band;
            free_wind = (sc->wind_base * miss_amt) * noise_band;
        }

        float p_j0_open = 2.0f * p_0_in;
        float p_cork_in = 0.0f;
        if (sc->has_cork) {
            cork_d += sc->d_cork_dly;
            int32_t  ci  = (int32_t)cork_d;
            float    cfr = cork_d - (float)ci;
            uint32_t cp0 = (v->cork_wr - (uint32_t)ci) & AERO_CORK_BUF_MASK;
            uint32_t cp1 = (cp0 - 1u) & AERO_CORK_BUF_MASK;
            p_cork_in = (v->cork_buf[cp0] + cfr * (v->cork_buf[cp1] - v->cork_buf[cp0])) * trans_damp;
            p_j0_open = (p_j0_open + 2.0f * sc->cork_g * p_cork_in) * sc->inv_1pcork;
        }

        float b_w_rhs = p_j0_open + p_jet + wdf_s_w + r_thw * wdf_s_rad_w;
        /*
         * Series-adaptor flow with quadratic vortex loss: u = 2b / (a + sqrt(a^2 + k|b|)). Evaluated that way,
         * the one-Newton fast sqrt (always low, up to 0.17%) left the denominator up to 0.085% short even
         * when k|b| -> 0, i.e. a hidden NEGATIVE resistance of ~0.085% * a_w (~ -8.5 kOhm on VESSEL, where
         * a_w ~ 1e7): it cancelled the window's viscous loss (vessel Q1 ~700-1500 vs ~32 in Openwind) and
         * made lossless closed-pipe loops self-oscillate. Rewritten exactly as (b/a)(1 - t/(1+q)^2) with
         * t = k|b|/a^2, q = sqrt(1+t): the sqrt error now only touches the (always dissipative) vortex term.
         */
        float t_w   = ((b_w_rhs >= 0.0f) ? kvo : kvi) * fabsf(b_w_rhs);
        float qp_w  = 1.0f + aero_sqrtf_1nr(1.0f + t_w);
        float u_w   = (b_w_rhs * inv_aw) * (1.0f - t_w / (qp_w * qp_w));

        float p_rad_w = rad_port_w * (u_w - wdf_s_rad_w);
        wdf_s_w       = g2w * u_w - wdf_s_w + denorm;
        g2w += sc->d_g2_w; inv_aw += sc->d_inv_a_w; r_thw += sc->d_r_th_w; kvo += sc->d_kv4n_out; kvi += sc->d_kv4n_in;
        wdf_s_rad_w  += sc->alpha2_w * (u_w - wdf_s_rad_w) + denorm;
        float p_j0    = p_j0_open - z_th0 * u_w;
        float p_0_out = p_j0 - p_0_in;
        p0_mouth_sum += p_j0;

        if (sc->has_cork) {
            uint32_t cw = (v->cork_wr + 1u) & AERO_CORK_BUF_MASK;
            v->cork_wr      = cw;
            v->cork_buf[cw] = 0.982f * (p_j0 - p_cork_in);
        }

        cav_wr = (cav_wr + 1u) & AERO_SEG_BUF_MASK;
        seg_fwd[0][cav_wr] = p_0_out;
        seg_fwd[1][cav_wr] = f_in1;
        seg_fwd[2][cav_wr] = f_in2;
        seg_fwd[3][cav_wr] = f_in3;
        seg_rev[0][cav_wr] = r_in0;
        seg_rev[1][cav_wr] = r_in1;
        seg_rev[2][cav_wr] = r_in2;
        seg_rev[3][cav_wr] = p_L_out;

        float v_w    = u_w * sc->inv_sw;
        float v_w_ac = v_w - dc_prev_x + sc->dc_r * dc_prev_y + denorm;
        dc_prev_x = v_w;
        dc_prev_y = v_w_ac;
        jet_wr = (jet_wr + 1u) & AERO_JET_BUF_MASK;
#ifdef AERO_BUILDER
        /* Direct feedback: the source also moves the air at the flue exit at once, by dp / (2 j w rho W) (Verge 1994;
         * Ernoult 2016, eq. 2.27 and 7.7) = delta_d b U split / (2 W^2). Its mean only shifts the edge and is left out. */
        if (aero_builder_pipe) {
            AeroBuilderPipe *bp = aero_builder_pipe;
            float hw = v->sm_h_slit / v->sm_window_m;
            float vh = bp->feedback * bp->source * 0.63661977f * sqrtf(2.0f * hw) * AERO_JET_HALFWIDTH * hw * v->v_j_state * split_prev;
            bp->tap[jet_wr] = v_w_ac;
            bp->dp     = p_j0;
            bp->wr     = (bp->wr + AERO_ECHO_MAX - 1) % AERO_ECHO_MAX;
            bp->hist[bp->wr] = bp->hist[bp->wr + AERO_ECHO_MAX] = p_0_out;
            bp->vh_dc += 0.0007f * (vh - bp->vh_dc);
            v_w_ac     = (v_w_ac + vh - bp->vh_dc) / (1.0f + bp->pulse);
        }
#endif
        v->jet_buf[jet_wr] = v_w_ac;

        float p_bore = p_j0 * bore_sc + 0.35f * free_wind;
        pw_out[i]    = sc->rad_mix * (p_rad_w + free_wind) + sc->one_m_rmix * p_bore;
        pop_out[i]   = sc->rad_mix * p_rad_op;
        flow_out[i]  = (p_0_in - p_0_out) * 0.0085f;
        wall_out[i]  = 0.50f * (p_0_in + p_L_in) + 1.10f * free_wind;
    }

    float inv_sub = 1.0f / (float)sub;
    v->mouth_p_state += 0.55f * (p0_mouth_sum * inv_sub - v->mouth_p_state);
    float cav_dc = v->cav_p_dc;
    float q_step = v->targets.cav_dc_alpha * (q_jet_sum * inv_sub);
    for (uint32_t i = 0; i < sub; ++i) {
        cav_dc = v->targets.cav_dc_leak * cav_dc + q_step;
    }
    v->cav_p_dc = clampf_fast(cav_dc, -650.0f, 650.0f);
    v->telemetry.eta_disp = clampf_aero(last_eta, -4.0f, 4.0f);

    v->jet_split_prev = split_prev;
    v->jet_msq       = kh_sq_sum * inv_sub;
    v->wdf_s_op      = wdf_s_op;
    v->cav_wr        = cav_wr;
    v->jet_wr        = jet_wr;
    v->rng_state     = rng;
    v->denorm_sign   = denorm_sign;
    v->bore_xfade    = bore_xfade;
    v->fwd_thiran_ax = fwd_ax; v->fwd_thiran_ay = fwd_ay;
    v->rev_thiran_ax = rev_ax; v->rev_thiran_ay = rev_ay;
    v->shelf_fwd_lp  = shelf_fwd_lp;
    v->shelf_rev_lp  = shelf_rev_lp;
    v->disp_rev_lp2  = disp_rev_lp2;
    v->wdf_s_w       = wdf_s_w;
    v->wdf_s_rad_w   = wdf_s_rad_w;
    v->kh_lp         = kh_lp;
    v->kh_lp2        = kh_lp2;
    v->kh_lp3        = kh_lp3;
    v->kh_lp4        = kh_lp4;
    v->turb_lp1      = turb_lp1;
    v->turb_lp2      = turb_lp2;
    v->dc_prev_x     = dc_prev_x;
    v->dc_prev_y     = dc_prev_y;
}

/* Separate I-cache-resident 44.1 kHz post-stage: Pitch Detector + Stereo TOF + 4-Mode Shell SVF */
static AERO_NOINLINE float aero_run_post_sub(AeroVoice * __restrict v,
                                             const AeroSubCoeffs * __restrict sc,
                                             uint32_t sub,
                                             const float * __restrict flow_in,
                                             const float * __restrict wall_in,
                                             const float * __restrict pw_in,
                                             const float * __restrict pop_in,
                                             float * __restrict out_l,
                                             float * __restrict out_r) {
    const AeroTargets * __restrict t = &v->targets;
    float * __restrict tof_buf = v->tof_buf;
    uint32_t tof_wr = v->tof_wr;
    float out_dc_lx = v->out_dc_lx, out_dc_ly = v->out_dc_ly;
    float out_dc_rx = v->out_dc_rx, out_dc_ry = v->out_dc_ry;
    float wall_yield_pa = v->wall_yield_pa;
    float sum_sq = 0.0f;

    const float fs       = v->fs;
    float tof_mid        = sc->tof_mid;
    const float sep_g    = 0.45f * sc->st_sep;
    const float g_near   = 1.0f + sep_g;
    const float g_far    = 1.0f - sep_g;
    for (uint32_t i = 0; i < sub; ++i) {
        /* 1. Sub-sample mouth velocity-antinode pitch detector */
        float flow_sig = flow_in[i];
        float b_ac = flow_sig - v->pitch_dc_x + 0.995f * v->pitch_dc_y;
        v->pitch_dc_x = flow_sig;
        v->pitch_dc_y = b_ac;
        v->pitch_lp1 += 0.25f * (b_ac - v->pitch_lp1) + AERO_DENORM;
        v->pitch_lp2 += 0.25f * (v->pitch_lp1 - v->pitch_lp2);
        float sig  = v->pitch_lp2;
        float asig = fabsf(sig);
        v->pitch_env = (asig > v->pitch_env)
                     ? (v->pitch_env + 0.15f * (asig - v->pitch_env))
                     : (v->pitch_env * 0.9985f);

        if (v->pitch_env <= 0.0012f || v->pitch_period_cnt > 2200u) {
            v->meas_freq_hz     = 0.0f;
            v->pitch_period_cnt = 0u;
            v->pitch_armed      = 0u;
        } else {
            v->pitch_period_cnt++;
            if (sig < -0.25f * v->pitch_env) v->pitch_armed |= 1u;
            if (AERO_UNLIKELY((v->pitch_armed & 1u) != 0u && v->pitch_prev <= 0.0f && sig > 0.0f)) {
                float denom = sig - v->pitch_prev;
                float frac  = (denom > 1.0e-7f) ? (-v->pitch_prev / denom) : 0.0f;
                if ((v->pitch_armed & 2u) != 0u) {
                    float period = (float)v->pitch_period_cnt + frac - v->pitch_prev_frac;
                    if (period >= 9.0f && period <= 2200.0f) {
                        float f_inst = fs / period;
                        if (v->meas_freq_hz < 20.0f) {
                            v->meas_freq_hz = f_inst;
                        } else {
                            float diff = fabsf(f_inst - v->meas_freq_hz);
                            float slew = (diff > 0.15f * v->meas_freq_hz) ? 0.40f : 0.14f;
                            v->meas_freq_hz += slew * (f_inst - v->meas_freq_hz);
                        }
                    }
                }
                v->pitch_prev_frac  = frac;
                v->pitch_period_cnt = 0u;
                v->pitch_armed      = 2u;
            }
        }
        v->pitch_prev = sig;

        /* 2. Inter-port TOF spatial radiation */
        tof_wr = (tof_wr + 1u) & AERO_TOF_BUF_MASK;
        tof_buf[tof_wr] = pop_in[i];

        float dec_l, dec_r;
        float pw_1x = pw_in[i];
        tof_mid += sc->d_tof_mid;      /* the far port's time of flight glides per sample too (it is read straight to the output) */
        if (out_r) {
            float tof_ldly = 1.28f * tof_mid, tof_rdly = 0.72f * tof_mid;
            if (tof_ldly > (float)(AERO_TOF_BUF_SIZE - 4u)) tof_ldly = (float)(AERO_TOF_BUF_SIZE - 4u);
            uint32_t tl_i0 = (uint32_t)(int32_t)tof_ldly, tr_i0 = (uint32_t)(int32_t)tof_rdly;
            float tl_fr = tof_ldly - (float)tl_i0, tr_fr = tof_rdly - (float)tr_i0;
            uint32_t tl0 = (tof_wr - tl_i0) & AERO_TOF_BUF_MASK;
            float op_l   = tof_buf[tl0] + tl_fr * (tof_buf[(tl0 - 1u) & AERO_TOF_BUF_MASK] - tof_buf[tl0]);
            uint32_t tr0 = (tof_wr - tr_i0) & AERO_TOF_BUF_MASK;
            float op_r   = tof_buf[tr0] + tr_fr * (tof_buf[(tr0 - 1u) & AERO_TOF_BUF_MASK] - tof_buf[tr0]);
            dec_l = g_near * pw_1x + g_far  * op_l;
            dec_r = g_far  * pw_1x + g_near * op_r;
        } else {
            uint32_t tm_i0 = (uint32_t)(int32_t)tof_mid;
            float tm_fr  = tof_mid - (float)tm_i0;
            uint32_t tm0 = (tof_wr - tm_i0) & AERO_TOF_BUF_MASK;
            float op_m   = tof_buf[tm0] + tm_fr * (tof_buf[(tm0 - 1u) & AERO_TOF_BUF_MASK] - tof_buf[tm0]);
            dec_l = pw_1x + op_m;
            dec_r = dec_l;
        }

        /* 3. 4-Mode TPT SVF vibro-acoustic shell formants + SI shunt bore-wall admittance */
        if (sc->run_body) {
            float d1x = (i & 1u) ? AERO_DENORM : -AERO_DENORM;
            float p_wall_in = wall_in[i];
            float p_shell = 0.0f;
            float y_pa    = 0.0f;
            for (int k = 0; k < AERO_BODY_MODES; ++k) {
                float s1 = v->body_s1[k] * sc->body_damp;
                float s2 = v->body_s2[k] * sc->body_damp;
                float v3 = p_wall_in - s2;
                float v1 = t->body_a1[k] * s1 + t->body_a2[k] * v3;
                float v2 = s2 + t->body_a2[k] * s1 + t->body_a3[k] * v3;
                v->body_s1[k] = 2.0f * v1 - s1 + d1x;
                v->body_s2[k] = 2.0f * v2 - s2 + d1x;
                float rad_k = (t->body_rad_gain[k] * sc->bore_sc) * v1;
                p_shell += rad_k;
                y_pa    += t->body_yield_gain[k] * v1;
                float env_in = fabsf(rad_k) * 3.20f;
                float be = v->body_env[k];
                v->body_env[k] = (env_in > be) ? (be + 0.12f * (env_in - be)) : (be * 0.996f);
            }
            wall_yield_pa = t->body_active ? y_pa : (y_pa * clampf_fast(sc->sm_body_mix, 0.0f, 1.0f));
            float air_w   = clampf_fast(1.0f - 0.16f * sc->sm_body_mix, 0.68f, 1.0f);
            float sh_add  = sc->sm_body_mix * p_shell;
            dec_l = air_w * dec_l + sh_add;
            dec_r = air_w * dec_r + sh_add;
        }

        /* 4. Normalize radiated Pascals with linear headroom (< 0.62) & soft ceiling */
        float yl = dec_l * (AERO_OUT_GAIN / 3.3f);
        float yl_dc = yl - out_dc_lx + 0.9965f * out_dc_ly;
        out_dc_lx = yl;
        out_dc_ly = yl_dc;
        float ayl = fabsf(yl_dc);
        float yl_lim = AERO_UNLIKELY(ayl > 0.62f)
                     ? ((yl_dc >= 0.0f ? 1.0f : -1.0f) * (0.62f + 0.33f * aero_fast_tanhf((ayl - 0.62f) * (1.0f / 0.33f))))
                     : yl_dc;
        out_l[i] = yl_lim;

        if (out_r) {
            float yr = dec_r * (AERO_OUT_GAIN / 3.3f);
            float yr_dc = yr - out_dc_rx + 0.9965f * out_dc_ry;
            out_dc_rx = yr;
            out_dc_ry = yr_dc;
            float ayr = fabsf(yr_dc);
            float yr_lim = AERO_UNLIKELY(ayr > 0.62f)
                         ? ((yr_dc >= 0.0f ? 1.0f : -1.0f) * (0.62f + 0.33f * aero_fast_tanhf((ayr - 0.62f) * (1.0f / 0.33f))))
                         : yr_dc;
            out_r[i] = yr_lim;
            sum_sq += 0.5f * (yl_lim * yl_lim + yr_lim * yr_lim);
        } else {
            sum_sq += yl_lim * yl_lim;
        }
    }

    v->tof_wr        = tof_wr;
    v->out_dc_lx     = out_dc_lx;
    v->out_dc_ly     = out_dc_ly;
    v->out_dc_rx     = out_dc_rx;
    v->out_dc_ry     = out_dc_ry;
    v->wall_yield_pa = wall_yield_pa;
    return sum_sq;
}

/* Fraction carried by the current taps at one-way delay d (see aero_bore_split). */
static inline float aero_bore_frac(float d, uint8_t equal, const int32_t taps[4]) {
    float fa = equal ? (0.25f * d - 1.0f - (float)taps[0])
                     : (d - (float)AERO_BORE_SEGS - (float)(taps[0] + taps[1] + taps[2] + taps[3]));
    return (fa < 0.05f) ? 0.05f : ((fa > 1.75f) ? 1.75f : fa);
}

/*
 * Move the bore taps from delay d_old to d_new with an xf-sample crossfade: the old taps become the
 * crossfade's "b" path (Thiran state copy for the lumped split, stateless linear read for the equal
 * split), the new taps are computed and their allpass states seeded from the delay lines.
 */
static void aero_bore_resplit(AeroVoice *v, float d_old, float d_new, uint8_t eq_new, int32_t xf) {
    uint8_t eq_old = (v->seg_equal_a && d_old >= 4.06f) ? 1u : 0u;
    for (int m = 0; m < 4; ++m) v->seg_tap_b[m] = v->seg_tap_a[m];
    v->seg_equal_b = eq_old;
    if (eq_old) {
        float fb = 0.25f * d_old - 1.0f - (float)v->seg_tap_a[0];
        fb = (fb < 0.0f) ? 0.0f : ((fb > 6.0f) ? 6.0f : fb);
        int32_t k = (int32_t)fb;
        v->bore_kb  = v->seg_tap_a[0] + k;
        v->bore_fbf = fb - (float)k;
    } else {
        float prev_n  = (d_old < 4.06f) ? 2.0f : (float)AERO_BORE_SEGS;
        int32_t cur   = v->seg_tap_a[0] + v->seg_tap_a[1] + v->seg_tap_a[2] + v->seg_tap_a[3];
        float prev_fb = clampf_fast(d_old - prev_n - (float)cur, 0.05f, 2.08f);
        v->bore_cb = (1.0f - prev_fb) / (1.0f + prev_fb);
        v->fwd_thiran_bx = v->fwd_thiran_ax; v->fwd_thiran_by = v->fwd_thiran_ay;
        v->rev_thiran_bx = v->rev_thiran_ax; v->rev_thiran_by = v->rev_thiran_ay;
    }

    uint8_t eq = (eq_new && d_new >= 4.06f) ? 1u : 0u;
    if (d_new < 4.06f) {
        for (int m = 0; m < 4; ++m) v->seg_tap_a[m] = 0;
    } else {
        (void)aero_bore_split(d_new, eq, v->seg_tap_a);
    }
    v->seg_equal_a = eq;
    uint32_t seed_i = (v->cav_wr - (uint32_t)v->seg_tap_a[3]) & AERO_SEG_BUF_MASK;
    v->fwd_thiran_ax = v->seg_fwd[3][seed_i]; v->fwd_thiran_ay = v->fwd_thiran_ax;
    v->rev_thiran_ax = v->seg_rev[3][seed_i]; v->rev_thiran_ay = v->rev_thiran_ax;
    for (int m = 0; m < 3; ++m) {
        uint32_t si = (v->cav_wr - (uint32_t)v->seg_tap_a[m]) & AERO_SEG_BUF_MASK;
        v->seg_ap[0 + m] = v->seg_fwd[m][si]; v->seg_ap[3 + m] = v->seg_ap[0 + m];
        v->seg_ap[6 + m] = v->seg_rev[m][si]; v->seg_ap[9 + m] = v->seg_ap[6 + m];
    }
    v->bore_xfade     = xf;
    v->bore_xfade_inv = 1.0f / (float)xf;
}

void aero_voice_process_block_stereo_f32(AeroVoice * __restrict v,
                                         float * __restrict out_l,
                                         float * __restrict out_r,
                                         size_t num_frames) {
    const float fs    = v->fs;
    const float fs_os = v->fs_os;
    if (fs_os < 16000.0f || v->targets.s_w <= 0.0f) {
        for (size_t i = 0; i < num_frames; ++i) {
            out_l[i] = 0.0f;
            if (out_r) out_r[i] = 0.0f;
        }
        return;
    }

    const AeroTargets * __restrict t = &v->targets;
    const float sm_geom    = 1.0f / (0.008f * fs);
    const float sm_breath  = 1.0f / (0.003f * fs);
    const float inv_fs_os  = 1.0f / fs_os;
    const float dc_r_min   = 1.0f - (AERO_TWO_PI * 18.0f * inv_fs_os);

    /* Physiological breath thermodynamics (Coltman 1966: 35.8 C dry-equivalent expired air) */
    const float amb_t  = t->air_temp_c;
    const float warmth = clampf_fast(t->breath_warmth, 0.0f, 1.0f);
    const float t_nom  = amb_t + ((amb_t < 35.8f) ? (0.78f * warmth * (35.8f - amb_t)) : 0.0f);
    float bore_temp_c  = v->bore_temp_c;
    if (warmth <= 0.001f) {
        bore_temp_c = amb_t;
    } else {
        float dt_blk = (float)num_frames / fs;
        if (v->sm_breath_pa > 0.2f && v->v_j_state > 0.1f) {
            float t_exp  = amb_t + warmth * ((amb_t < 35.8f) ? (35.8f - amb_t) : 0.0f);
            float q_in   = 0.5f * v->sm_s_j * v->v_j_state;
            float tau_w  = (t->cav_vol_m3 / (q_in + 1.5e-5f)) + 0.65f;
            float a_warm = clampf_fast(dt_blk / (tau_w + dt_blk), 0.0f, 0.25f);
            bore_temp_c += a_warm * (t_exp - bore_temp_c);
        } else {
            float a_cool = clampf_fast(dt_blk * (1.0f / 4.5f), 0.0f, 0.15f);
            bore_temp_c += a_cool * (amb_t - bore_temp_c);
        }
    }
    v->bore_temp_c = bore_temp_c;
    const float c_therm_scale  = aero_sqrtf_nr((273.15f + bore_temp_c) / (273.15f + t_nom));
    const float tgt_oneway_dly = clampf_fast(t->oneway_delay_os / (c_therm_scale > 0.8f ? c_therm_scale : 1.0f),
                                             2.06f, (float)(AERO_HALF_BUF_SIZE - 16u));

    const float vc_rat      = (t->vc_ratio > 0.05f) ? t->vc_ratio : 0.45f;
    const float two_over_rho = (t->two_over_rho > 0.1f) ? t->two_over_rho : (2.0f / AERO_RHO_AIR);
    const float rho_gas     = 2.0f / two_over_rho;
    const float h_slit_tgt  = (t->h_slit_m > 1.0e-5f) ? t->h_slit_m : 0.0009f;
    if (v->sm_h_slit < 1.0e-5f) v->sm_h_slit = h_slit_tgt;
    const float inv_nu      = 1.0f / ((t->nu_eff > 1.0e-7f) ? t->nu_eff : AERO_NU_AIR);
    const float c_live_ms   = t->c_sound_ms * c_therm_scale;
    const float inv_c_snd   = 1.0f / ((c_live_ms > 50.0f) ? c_live_ms : AERO_C_SOUND);
    const float inv_fs_wind = 0.3267f * inv_fs_os;
    const float turb_gain   = t->turb_gain;
    const float kh_gain_sc  = (t->kh_gain_sc > 0.05f) ? t->kh_gain_sc : 1.0f;
    const float f_res_est   = (t->f1_hz > 20.0f) ? t->f1_hz : 440.0f;
    /* Window-velocity DC blocker ahead of the jet: a fixed 0.08 f1 corner (it used to track 0.115 U/W,
     * which at the jet-drive operating point sits right on f1 and cut the fundamental by 3 dB / 45 deg).
     * Its phase lead at f1, atan(0.08), is added back to the convection delay. */
    const float f_hp_jet   = (f_res_est * 0.08f > 15.0f) ? (f_res_est * 0.08f) : 15.0f;
    const float dc_r_jet   = 1.0f / (1.0f + AERO_TWO_PI * f_hp_jet * inv_fs_os);
    const float hp_lead_os = aero_atanf(f_hp_jet / f_res_est) * fs_os / (AERO_TWO_PI * f_res_est);
    const float flue_len    = (t->flue_len_m > 0.005f) ? t->flue_len_m : 0.015f;
    const float flue_visc_k = t->flue_visc_k;
    const float back_p_gain = t->back_p_gain;
    const float cav_bias_sc = t->cav_bias_scale;
    const float p_nom_inv   = 1.0f / ((t->p_nom_pa > 4.0f) ? t->p_nom_pa : 40.0f);
    const float embouch     = clampf_fast(t->embouchure, 0.0f, 1.0f);
    const float lat         = clampf_fast(t->hole_lattice, 0.0f, 1.0f);
    const uint8_t has_lat   = (lat > 0.01f && t->stub_delay_os >= 1.5f) ? 1u : 0u;
    const float inv_1plat   = 1.0f / (1.0f + lat);
    const float cork_g      = clampf_fast(t->cork_coup, 0.0f, 0.65f);
    const uint8_t has_cork  = (cork_g > 0.01f && t->cork_delay_os >= 1.5f) ? 1u : 0u;
    const float inv_1pcork  = 1.0f / (1.0f + cork_g);
    const float cork_tgt    = clampf_fast(t->cork_delay_os - 1.0f, 0.0f, (float)(AERO_CORK_BUF_SIZE - 4u));
    const float tgt_bmix    = t->body_mix;

    /* Discrete interval / octave jump Hermite crossfade handler across all 4 bore segments */
    const uint8_t tongue = v->tongue_pulse;
    v->tongue_pulse = 0u;
    const float prev_tgt_dly = (v->prev_tgt_delay_os > 1.0f) ? v->prev_tgt_delay_os : v->sm_oneway_delay;
    const float tgt_step     = fabsf(tgt_oneway_dly - prev_tgt_dly);
    const float rem_err      = fabsf(tgt_oneway_dly - v->sm_oneway_delay);
    if ((tgt_step > 0.045f * prev_tgt_dly && rem_err > 0.65f) || (tongue && rem_err > 0.40f)) {
        int32_t xf = (int32_t)(0.0016f * fs);
        if (xf < 32) xf = 32;
        aero_bore_resplit(v, v->sm_oneway_delay, tgt_oneway_dly, t->seg_equal, xf);
        v->sm_oneway_delay = tgt_oneway_dly;

        float max_dly = (prev_tgt_dly > tgt_oneway_dly) ? prev_tgt_dly : tgt_oneway_dly;
        int32_t rt_1x = (int32_t)(2.0f * max_dly);
        if (rt_1x < 56)  rt_1x = 56;
        if (rt_1x > 200) rt_1x = 200;
        v->jump_damp_rem   = rt_1x;
        v->jump_damp_inv   = 1.0f / (float)rt_1x;
        float rel_step     = tgt_step / (prev_tgt_dly > 2.0f ? prev_tgt_dly : 2.0f);
        v->jump_damp_depth = tongue ? 0.44f : clampf_fast(0.10f + 0.52f * rel_step, 0.14f, 0.48f);
    } else if (tongue) {
        int32_t d_frames = (int32_t)(0.0014f * fs);
        if (d_frames < 24) d_frames = 24;
        v->jump_damp_rem   = d_frames;
        v->jump_damp_inv   = 1.0f / (float)d_frames;
        v->jump_damp_depth = 0.52f;
    }
    v->prev_tgt_delay_os = tgt_oneway_dly;

    float sum_sq     = 0.0f;
    float last_vj    = 0.0f;
    float last_tau_s = 0.0f;
    float last_h_eff = v->sm_h_slit;

    AeroSubCoeffs sc;
    sc.lat       = lat;
    sc.inv_1plat = inv_1plat;
    sc.stub_refl = t->stub_refl;
    sc.has_lat   = has_lat;
    sc.cork_g    = cork_g;
    sc.inv_1pcork = inv_1pcork;
    sc.has_cork  = has_cork;
    sc.st_sep    = t->stereo_sep;

    float flow_tmp[16], wall_tmp[16], pw_tmp[16], pop_tmp[16];
    size_t done = 0;

    /* Process in 16-sample (0.363 ms = 2.76 kHz) sub-blocks with linear per-sample gain/drive ramps */
    while (done < num_frames) {
        uint32_t sub = (uint32_t)(num_frames - done);
        if (sub > 16u) sub = 16u;
        const float fsub = (float)sub;

        const float prev_dly = v->sm_oneway_delay;
        const float prev_zc  = v->sm_z_c;
        const float prev_zcf = v->sm_z_c_foot;
        const float prev_gin = v->sm_g_in_w;
        const float prev_eta = v->sm_eta_op;
        const float prev_thi = v->sm_theta_in_op;
        const float prev_rth = v->sm_r_th_w;
        const float prev_tho = v->sm_theta_th_op;
        const float prev_rpo = v->sm_rad_port_op;
        const float dly_err  = fabsf(tgt_oneway_dly - prev_dly);
        const uint8_t fast_jump = (v->jump_damp_rem > 0 || dly_err > 0.11f * prev_dly) ? 1u : 0u;
        const float sg = clampf_fast((fast_jump ? (sm_geom * 4.0f) : sm_geom) * fsub, 0.0f, 0.48f);
        const float sb = clampf_fast((fast_jump
                       ? ((t->breath_pa < v->sm_breath_pa) ? (sm_geom * 7.5f) : (sm_geom * 2.2f))
                       : sm_breath) * fsub, 0.0f, 0.65f);
        const float sg_base = clampf_fast(sm_geom * fsub, 0.0f, 0.35f);

        v->sm_oneway_delay  += sg * (tgt_oneway_dly   - prev_dly);
        v->sm_z_c           += sg * (t->z_c           - prev_zc);
        v->sm_z_c_foot      += sg * (t->z_c_foot      - v->sm_z_c_foot);
        v->sm_s_w           += sg * (t->s_w           - v->sm_s_w);
        v->sm_s_j           += sg * (t->s_j           - v->sm_s_j);
        v->sm_dipole_k      += sg * (t->dipole_k      - v->sm_dipole_k);
        v->sm_kh_c          += sg * (t->kh_c          - v->sm_kh_c);
        v->sm_kh_c2         += sg * (t->kh_c2         - v->sm_kh_c2);
        v->sm_kh_delay_os   += sg * (t->kh_delay_os   - v->sm_kh_delay_os);
        v->sm_g_in_w        += sg * (t->g_in_w        - prev_gin);
        v->sm_r_th_w        += sg * (t->r_th_w        - v->sm_r_th_w);
        v->sm_alpha_rad_w   += sg * (t->alpha_rad_w   - v->sm_alpha_rad_w);
        v->sm_r_lin_w       += sg * (t->r_lin_w       - v->sm_r_lin_w);
        v->sm_r_graz_k      += sg * (t->r_graz_k      - v->sm_r_graz_k);
        v->sm_k_vort_w      += sg * (t->k_vort_w      - v->sm_k_vort_w);
        v->sm_k_vort_w_in   += sg * (t->k_vort_w_in   - v->sm_k_vort_w_in);
        v->sm_eta_op        += sg * (t->eta_op        - prev_eta);
        v->sm_theta_in_op   += sg * (t->theta_in_op   - v->sm_theta_in_op);
        v->sm_theta_th_op   += sg * (t->theta_th_op   - v->sm_theta_th_op);
        v->sm_alpha_rad_op  += sg * (t->alpha_rad_op  - v->sm_alpha_rad_op);
        v->sm_a1_op         += sg * (t->a1_op         - v->sm_a1_op);
        v->sm_kap_op        += sg * (t->kap_op        - v->sm_kap_op);
        v->sm_kl_r[0]       += sg * (t->kl_r[0]       - v->sm_kl_r[0]);
        v->sm_kl_r[1]       += sg * (t->kl_r[1]       - v->sm_kl_r[1]);
        v->sm_kl_r[2]       += sg * (t->kl_r[2]       - v->sm_kl_r[2]);
        v->sm_shelf_g0      += sg * (t->shelf_g0      - v->sm_shelf_g0);
        v->sm_shelf_ginf    += sg * (t->shelf_ginf    - v->sm_shelf_ginf);
        v->sm_shelf_c       += sg * (t->shelf_c       - v->sm_shelf_c);
        v->sm_disp_c2       += sg * (t->disp_c2       - v->sm_disp_c2);
        v->sm_disp_g2       += sg * (t->disp_g2       - v->sm_disp_g2);
        v->sm_turb_c        += sg * (t->turb_c        - v->sm_turb_c);
        v->sm_stub_delay    += sg * (t->stub_delay_os - v->sm_stub_delay);
        v->sm_tof_delay     += sg_base * (t->tof_delay_1x - v->sm_tof_delay);

        const float sm_up_att = clampf_fast(sg_base * 3.2f, 0.0f, 0.65f);
        const float sm_dn_rel = sg_base * 0.45f;
        const float prev_rad_w  = v->sm_rad_port_w;
        const float prev_bore_s = v->sm_bore_pa_sc;
        const float inv_fsub    = 1.0f / fsub;
        v->sm_rad_port_w    += ((t->rad_port_w  < prev_rad_w)  ? sm_up_att : sm_dn_rel) * (t->rad_port_w  - prev_rad_w);
        v->sm_rad_port_op   += ((t->rad_port_op < v->sm_rad_port_op) ? sm_up_att : sm_dn_rel) * (t->rad_port_op - v->sm_rad_port_op);
        v->sm_bore_pa_sc    += ((t->bore_pa_sc  < prev_bore_s) ? sm_up_att : sm_dn_rel) * (t->bore_pa_sc  - prev_bore_s);
        v->sm_window_m      += sg_base * (t->window_m      - v->sm_window_m);
        v->sm_h_slit        += sg_base * (h_slit_tgt       - v->sm_h_slit);
        v->sm_labium_offset += sg_base * (t->labium_offset - v->sm_labium_offset);
        v->sm_rad_mix       += sg_base * (t->rad_mix       - v->sm_rad_mix);
        v->sm_breath_pa     += sb      * (t->breath_pa     - v->sm_breath_pa);
        v->sm_body_mix      += sg_base * (tgt_bmix         - v->sm_body_mix);

        /* Adiabatic cavity & Foster WDF energy conservation during register shifts */
        float abs_dstep   = fabsf(v->sm_oneway_delay - prev_dly);
        float base_damp   = 1.0f;
        float body_damp   = 1.0f;
        if (abs_dstep > 0.08f && v->sm_oneway_delay > 2.0f) {
            float scatter = 1.0f - clampf_fast(abs_dstep / v->sm_oneway_delay, 0.0f, 0.35f);
            float z_rat   = (prev_zc > 1.0f && v->sm_z_c < prev_zc) ? aero_sqrtf_nr(v->sm_z_c / prev_zc) : 1.0f;
            base_damp     = scatter * z_rat;
            /* (jet filter states are not rescaled: with the d/dt source a step in the deflection is an impulse) */
        }
        float trans_damp0 = base_damp;
        float trans_damp1 = base_damp;
        if (v->jump_damp_rem > 0) {
            float w0    = (float)v->jump_damp_rem * v->jump_damp_inv;
            int32_t r1  = v->jump_damp_rem - (int32_t)sub;
            if (r1 < 0) r1 = 0;
            float w1    = (float)r1 * v->jump_damp_inv;
            float db0   = v->jump_damp_depth * (4.0f * w0 * (1.0f - w0));
            float db1   = v->jump_damp_depth * (4.0f * w1 * (1.0f - w1));
            trans_damp0 = base_damp * (1.0f - db0);
            trans_damp1 = base_damp * (1.0f - db1);
            body_damp   = 1.0f - 0.016f * db0;
            v->jump_damp_rem = r1;
        }
        /* 4-segment bore tap management with ultra-short (< 4.06 samples) 2-segment neck-body fallback */
        float fa;
        if (AERO_UNLIKELY(v->sm_oneway_delay < 4.06f)) {
            sc.short_bore = 1u;
            v->seg_tap_a[0] = 0;
            v->seg_tap_a[1] = 0;
            v->seg_tap_a[2] = 0;
            v->seg_tap_a[3] = 0;
            v->seg_equal_a  = 0u;
            fa = clampf_fast(v->sm_oneway_delay - 2.0f, 0.05f, 2.08f);
        } else {
            sc.short_bore = 0u;
            int32_t taps_tgt[4];
            (void)aero_bore_split(v->sm_oneway_delay, t->seg_equal, taps_tgt);
            uint8_t changed = (taps_tgt[0] != v->seg_tap_a[0] || taps_tgt[1] != v->seg_tap_a[1] ||
                               taps_tgt[2] != v->seg_tap_a[2] || taps_tgt[3] != v->seg_tap_a[3] ||
                               t->seg_equal != v->seg_equal_a) ? 1u : 0u;
            if (changed && v->bore_xfade == 0) {
                aero_bore_resplit(v, v->sm_oneway_delay, v->sm_oneway_delay, t->seg_equal, AERO_XFADE_SAMPLES);
            }
            fa = aero_bore_frac(v->sm_oneway_delay, v->seg_equal_a, v->seg_tap_a);
        }
        sc.seg_eq = sc.short_bore ? 0u : v->seg_equal_a;
        sc.ca = (1.0f - fa) / (1.0f + fa);

        float stub_dly = clampf_fast(v->sm_stub_delay - 1.0f, 0.0f, (float)(AERO_STUB_BUF_SIZE - 4u));
        sc.stub_dly    = (v->ramp_stub_dly > 0.0f) ? v->ramp_stub_dly : stub_dly;
        sc.d_stub_dly  = (stub_dly - sc.stub_dly) * (1.0f / fsub);
        v->ramp_stub_dly = stub_dly;
        /* the cork cavity's delay used to jump with the note; it glides with the bore and is read on a ramp */
        float cork_new = (v->ramp_cork_dly > 0.0f) ? (v->ramp_cork_dly + sg * (cork_tgt - v->ramp_cork_dly)) : cork_tgt;
        sc.cork_dly    = (v->ramp_cork_dly > 0.0f) ? v->ramp_cork_dly : cork_new;
        sc.d_cork_dly  = (cork_new - sc.cork_dly) * (1.0f / fsub);
        v->ramp_cork_dly = cork_new;

        /* Lip-blown embouchure aperture elasticity & unsteady windway ODE (dt = sub / fs) */
        const float dP = v->sm_breath_pa;
        float lip_narrow = 1.0f, lip_span = 1.0f;
        if (embouch > 0.01f && dP > t->p_nom_pa) {
            float pr     = clampf_fast(dP * p_nom_inv, 1.0f, 6.0f);
            float inv_q4 = 1.0f / aero_sqrtf_nr(aero_sqrtf_nr(pr));
            lip_narrow   = 1.0f + (0.55f * embouch) * (inv_q4 - 1.0f);
            lip_span     = 1.0f + (0.26f * embouch) * (inv_q4 - 1.0f);
        }
        const float h_eff = v->sm_h_slit * lip_narrow;
        const float w_eff = v->sm_window_m * lip_span;
        last_h_eff = h_eff;

        float dp_flue = dP - back_p_gain * clampf_fast(v->mouth_p_state, -0.75f * dP, 0.85f * dP);
#ifdef AERO_BUILDER
        if (aero_builder_pipe && aero_builder_pipe->windway_m > 0) dp_flue = dP;     /* the pulsing jet covers it */
#endif
        if (dp_flue < 0.0f) dp_flue = 0.0f;
        const float prev_vj = v->v_j_state;
        if (dP > 0.015f || prev_vj > 0.02f) {
            float flue_inert = (rho_gas * flue_len * fs) / fsub;
            float b_flue = flue_inert + flue_visc_k / (h_eff * h_eff);
            float c_flue = flue_inert * prev_vj + dp_flue;
            float disc_f = b_flue * b_flue + (2.0f * rho_gas) * c_flue;
            v->v_j_state = (2.0f * c_flue) / (b_flue + aero_sqrtf_nr(disc_f));
        } else {
            v->v_j_state = 0.0f;
            v->cav_p_dc *= 0.94f;
        }

        sc.jet_active = (v->v_j_state > 0.04f) ? 1u : 0u;
        sc.y0_eff     = clampf_fast(0.72f * v->sm_labium_offset + cav_bias_sc * v->cav_p_dc, -3.2f, 3.2f);
        float r_graz  = 0.0f;
        if (sc.jet_active) {
            float v_j = v->v_j_state;
            float v_c = vc_rat * v_j;
            if (v_c < 0.05f) v_c = 0.05f;
            /* Convection delay tau = W / c_p, c_p = gamma U_B (Auvray 2012 eq. 11). The buffer read is
             * tau minus: 1 sample of write/read latency, the receptivity filters' phase delay at f1, the half
             * sample of the backward-difference derivative, plus the DC blocker's phase lead at f1. */
            float tau_j = w_eff / v_c;
            float d_jet = clampf_fast(tau_j * fs_os - 1.5f - v->sm_kh_delay_os + hp_lead_os, 0.0f, (float)(AERO_JET_BUF_SIZE - 4u));
            /* ramp from the delay the last sub-block ended on; slew at most half a sample per sample, so the read
             * never runs backwards when the jet collapses (a fresh jet starts on its own delay) */
            float d_prev = (prev_vj > 0.04f && v->jet_dly_prev > 0.0f) ? v->jet_dly_prev : d_jet;
            float d_step = clampf_fast((d_jet - d_prev) * inv_fsub, -0.5f, 0.5f);
            sc.jet_dly   = d_prev;
            sc.d_jet_dly = d_step;
            v->jet_dly_prev = d_prev + d_step * fsub;
            /* delay spread +-AERO_JET_DISP tau around it, kept causal and inside the buffer */
            float tau_os = tau_j * fs_os;
            float room   = (float)(AERO_JET_BUF_SIZE - 4u) - v->jet_dly_prev;
            float s_cap  = (v->jet_dly_prev < room) ? v->jet_dly_prev : room;
            float s_new  = clampf_fast(AERO_JET_DISP * tau_os, 0.0f, (s_cap > 0.0f) ? s_cap : 0.0f);
            float s_prev = (prev_vj > 0.04f && v->jet_dly_prev > 0.0f) ? v->jet_spr_prev : s_new;
            if (s_prev > d_prev) s_prev = d_prev;
            sc.jet_spr   = s_prev;
            sc.d_jet_spr = (s_new - s_prev) * inv_fsub;
            v->jet_spr_prev = s_new;

            float re     = (v_j * h_eff) * inv_nu;
            /* Labium deflection in Bickley half-widths b = 2h/5: eta/b = (h e^{beta W/h} / (U_B b)) v_ac(t - tau)
             * = 2.5 e^{beta W/h} v_ac / U_B, beta ~ 0.3 (Auvray 2012 eq. 11; de la Cuadra 2005). */
            float amp_x  = clampf_fast(AERO_JET_BETA * w_eff / h_eff, 0.0f, 4.5f);
            float kh_lin = kh_gain_sc * 2.5f * aero_exp2f(1.44269504f * amp_x) / (v_j + 0.08f);
            /* Jet-wave saturation (see AERO_JET_SAT): linear-theory amplitude at the labium from the mean square
             * of the filtered window velocity, smoothed over ~1 period of f1, against A_s in spread half-widths */
            float re2    = re * re;
            float spread = AERO_JET_SPREAD_LAM + AERO_JET_SPREAD_TURB * (re2 / (336400.0f + re2));
            float b_rel  = 1.0f + spread * (2.5f * w_eff / h_eff);
            float sat_a  = clampf_fast(fsub * f_res_est * inv_fs_os, 0.0f, 1.0f);
            v->jet_amp2 += sat_a * (2.0f * v->jet_msq - v->jet_amp2);
            float a_rel  = kh_lin * b_rel * (1.0f / AERO_JET_SAT);
            sc.kh_eta_gain = kh_lin / aero_sqrtf_nr(1.0f + a_rel * a_rel * v->jet_amp2);
#ifdef AERO_BUILDER
            sc.kh_eta_gain *= 0.4f / AERO_JET_HALFWIDTH;   /* deflection and offset in half-widths of the wider jet */
            sc.y0_eff      *= 0.4f / AERO_JET_HALFWIDTH;
#endif

            /* Source coefficient rho delta_d b U_B / W, delta_d = (4/pi) sqrt(2 h W) (Verge), b = 2h/5; x fs. */
            float delta_d = 1.27323954f * aero_sqrtf_nr(2.0f * h_eff * w_eff);
            float k_jd    = rho_gas * delta_d * (AERO_JET_HALFWIDTH * h_eff) / w_eff * fs_os;
#ifdef AERO_BUILDER
            if (aero_builder_pipe) k_jd *= aero_builder_pipe->source;
#endif
            float pd_new  = k_jd * v_j;      /* ramped from the last sub-block's end value: k_jd moves in a glide too */
            sc.p_drive    = v->jet_pdrive_prev;
            sc.d_p_drive  = (pd_new - v->jet_pdrive_prev) * inv_fsub;
            v->jet_pdrive_prev = pd_new;
            /* Full d/dt of Q_in = b H U (1 + split): the (1 + split) dU/dt part is the jet-formation pulse that kicks
             * the resonator while the jet is being established (Auvray's eq. 14 assumes a steady U and drops it). */
            float po_new  = k_jd * (v_j - prev_vj) * inv_fsub;
            sc.p_onset    = v->jet_ponset_prev;
            sc.d_p_onset  = (po_new - v->jet_ponset_prev) * inv_fsub;
            v->jet_ponset_prev = po_new;

            /* Coherent jet-drive amplitude for a saturated split at f1 (k_jd U per unit d(split) per sample):
             * the scale the edge-turbulence source is voiced against (it used to be the flux-source dipole rho U^2) */
            float a_coh   = k_jd * v_j * (AERO_TWO_PI * f_res_est * inv_fs_os);
            sc.q_jet_scale = -0.5f * v->sm_s_j * v_j;
            r_graz         = v->sm_r_graz_k * v_j;

            float re_n   = re * (1.0f / 500.0f);
            float re_n3  = re_n * re_n * re_n;
            float t_re   = 0.035f + 0.965f * (re_n3 / (1.0f + re_n3));
            float mach_r = clampf_fast((v_j * inv_c_snd) * (343.0f / AERO_TURB_U_REF), 0.18f, 2.60f);
            float wind_dist = clampf_fast(t->rad_scale * inv_fs_wind, 0.12f, 3.2f);
            sc.turb_base     = (AERO_TURB_BAL * turb_gain * t_re * mach_r) * a_coh;
            sc.wind_base     = (AERO_TURB_BAL * turb_gain * t_re * mach_r) * (0.65f * v_j * wind_dist);
            sc.turb_eta_seed = 0.040f * turb_gain * t_re;

            sc.dc_r    = dc_r_jet;
            last_vj    = v_j;
            last_tau_s = tau_j;
        } else {
            sc.jet_dly = 0.0f; sc.d_jet_dly = 0.0f; sc.d_p_onset = 0.0f;
            sc.jet_spr = 0.0f; sc.d_jet_spr = 0.0f;
            v->jet_spr_prev = 0.0f;
            v->jet_ponset_prev = 0.0f;
            v->jet_dly_prev    = 0.0f;
            sc.kh_eta_gain = 0.0f; sc.p_drive = 0.0f; sc.d_p_drive = 0.0f; sc.q_jet_scale = 0.0f; sc.p_onset = 0.0f;
            v->jet_pdrive_prev = 0.0f;
            v->jet_amp2 *= 0.9f;
            sc.turb_base = 0.0f; sc.wind_base = 0.0f; sc.turb_eta_seed = 0.0f;
            sc.dc_r = dc_r_min;
            last_vj = 0.0f; last_tau_s = 0.0f;
        }

        /* Ramp the jet gain, labium offset and noise seed across the sub-block from last block's end values */
        {
            float g_new = sc.kh_eta_gain, y_new = sc.y0_eff, s_new = sc.turb_eta_seed;
            sc.kh_eta_gain     = v->jet_gain_prev;
            sc.y0_eff          = v->jet_y0_prev;
            sc.turb_eta_seed   = v->jet_seed_prev;
            sc.d_kh_eta_gain   = (g_new - v->jet_gain_prev) * inv_fsub;
            sc.d_y0_eff        = (y_new - v->jet_y0_prev) * inv_fsub;
            sc.d_turb_eta_seed = (s_new - v->jet_seed_prev) * inv_fsub;
            v->jet_gain_prev = g_new; v->jet_y0_prev = y_new; v->jet_seed_prev = s_new;
        }

        const float z_c        = v->sm_z_c;
        const float z_c_foot   = v->sm_z_c_foot;
        const float z_th_port2 = z_c_foot * inv_1plat;
        const float eta_op     = v->sm_eta_op;
        const float min_a1_op  = 1.0f + eta_op * z_th_port2;   /* no 0.2% pad: the port solve is exact now */
        const float a1_op      = (v->sm_a1_op > min_a1_op) ? v->sm_a1_op : min_a1_op;
        const float a_w        = v->sm_g_in_w + v->sm_r_th_w + z_c * inv_1pcork + v->sm_r_lin_w + r_graz;
        const float s_w_safe   = (v->sm_s_w > 1.0e-7f) ? v->sm_s_w : 1.0e-7f;

        /* ramped from the last sub-block's end value: the one-sub-block scatter/impedance dip of a jump used to
         * step the bore waves down to ~0.4 and back within 16 samples, the click of a note change */
        (void)trans_damp0;
        sc.trans_damp   = v->trans_damp_prev;
        sc.d_trans_damp = (trans_damp1 - v->trans_damp_prev) * inv_fsub;
        v->trans_damp_prev = trans_damp1;
        sc.body_damp    = body_damp;
        sc.kl_r0        = v->sm_kl_r[0];
        sc.kl_r1        = v->sm_kl_r[1];
        sc.kl_r2        = v->sm_kl_r[2];
        sc.kl_r_short   = clampf_fast((z_c_foot - z_c) / ((z_c_foot + z_c > 1.0f) ? (z_c_foot + z_c) : 1.0f), -0.92f, 0.92f);
        sc.shelf_ginf   = v->sm_shelf_ginf;
        sc.shelf_dg     = v->sm_shelf_g0 - v->sm_shelf_ginf;
        sc.shelf_c      = v->sm_shelf_c;
        sc.disp_c2      = v->sm_disp_c2;
        sc.disp_g2      = v->sm_disp_g2;
        sc.disp_1mg2    = 1.0f - v->sm_disp_g2;
        sc.alpha2_op    = 2.0f * v->sm_alpha_rad_op;
        sc.a1_op        = a1_op;
        {
            /* Port 2 on per-sample ramps from the values the last sub-block ended on (none across an opening hole) */
            const uint8_t was_open = (prev_eta > 1.0e-11f && v->ramp_inv_a1_op > 0.0f) ? 1u : 0u;
            float ia1_new = 1.0f / a1_op;
            float kap_new = 4.0f * v->sm_kap_op * ia1_new * ia1_new;
            float g_new   = (eta_op > 1.0e-11f) ? (v->sm_theta_in_op / eta_op) : 0.0f;
            float g_old   = was_open ? (prev_thi / prev_eta) : g_new;
            float dg      = (g_new - g_old) * inv_fsub;
            sc.g2_op         = 2.0f * g_old + dg;
            sc.d_g2_op       = 2.0f * dg;
            sc.eta_op        = was_open ? prev_eta : eta_op;
            sc.d_eta_op      = (eta_op - sc.eta_op) * inv_fsub;
            sc.theta_th_op   = was_open ? prev_tho : v->sm_theta_th_op;
            sc.d_theta_th_op = (v->sm_theta_th_op - sc.theta_th_op) * inv_fsub;
            sc.inv_a1_op     = was_open ? v->ramp_inv_a1_op : ia1_new;
            sc.d_inv_a1_op   = (ia1_new - sc.inv_a1_op) * inv_fsub;
            sc.kap4n_op      = was_open ? v->ramp_kap4n_op : kap_new;
            sc.d_kap4n_op    = (kap_new - sc.kap4n_op) * inv_fsub;
            v->ramp_inv_a1_op = ia1_new;
            v->ramp_kap4n_op  = kap_new;
        }
        /* scattering impedances on a per-sample ramp from the last sub-block's values (the loop solve keeps the
         * sub-block value: its share of a_w is ~1%). Stepped, each sub-block of a glide put a step of dz * u into
         * the bore wave: a 2.76 kHz pulse train that pumped the modes near 2.76 and 5.5 kHz, which then rang on. */
        sc.z_th_port2   = prev_zcf * inv_1plat;
        sc.d_z_th_port2 = (z_c_foot - prev_zcf) * inv_1plat * inv_fsub;
        sc.op_active    = (eta_op > 1.0e-11f || prev_eta > 1.0e-11f || has_lat) ? 1u : 0u;
        sc.z_th_0       = prev_zc * inv_1pcork;
        sc.d_z_th_0     = (z_c - prev_zc) * inv_1pcork * inv_fsub;
        sc.alpha2_w     = 2.0f * v->sm_alpha_rad_w;
        sc.a_w          = a_w;
        {
            /* Port 1 likewise */
            const uint8_t have = (v->ramp_inv_a_w > 0.0f) ? 1u : 0u;
            float ia_new  = 1.0f / ((a_w > 1.0f) ? a_w : 1.0f);
            float kvo_new = 4.0f * v->sm_k_vort_w    * ia_new * ia_new;
            float kvi_new = 4.0f * v->sm_k_vort_w_in * ia_new * ia_new;
            float g_old   = have ? prev_gin : v->sm_g_in_w;
            float dg      = (v->sm_g_in_w - g_old) * inv_fsub;
            sc.g2_w       = 2.0f * g_old + dg;
            sc.d_g2_w     = 2.0f * dg;
            sc.r_th_w     = have ? prev_rth : v->sm_r_th_w;
            sc.d_r_th_w   = (v->sm_r_th_w - sc.r_th_w) * inv_fsub;
            sc.inv_a_w    = have ? v->ramp_inv_a_w : ia_new;
            sc.d_inv_a_w  = (ia_new - sc.inv_a_w) * inv_fsub;
            sc.kv4n_out   = have ? v->ramp_kv4n_out : kvo_new;
            sc.d_kv4n_out = (kvo_new - sc.kv4n_out) * inv_fsub;
            sc.kv4n_in    = have ? v->ramp_kv4n_in : kvi_new;
            sc.d_kv4n_in  = (kvi_new - sc.kv4n_in) * inv_fsub;
            v->ramp_inv_a_w = ia_new; v->ramp_kv4n_out = kvo_new; v->ramp_kv4n_in = kvi_new;
        }
        sc.inv_sw       = 1.0f / s_w_safe;
        sc.rad_port_w   = prev_rad_w;
        sc.d_rad_w      = (v->sm_rad_port_w - prev_rad_w) * inv_fsub;
        sc.rad_port_op   = prev_rpo;
        sc.d_rad_port_op = (v->sm_rad_port_op - prev_rpo) * inv_fsub;
        {
            float fr_new = (v->sm_rad_port_op / (z_c_foot > 1.0f ? z_c_foot : 1.0f)) * 0.55f;
            sc.foot_rad_sc   = (v->ramp_foot_rad > 0.0f) ? v->ramp_foot_rad : fr_new;
            sc.d_foot_rad_sc = (fr_new - sc.foot_rad_sc) * inv_fsub;
            v->ramp_foot_rad = fr_new;
        }
        sc.bore_sc      = prev_bore_s;
        sc.d_bore_sc    = (v->sm_bore_pa_sc - prev_bore_s) * inv_fsub;
        sc.rad_mix     = v->sm_rad_mix;
        sc.one_m_rmix  = 1.0f - v->sm_rad_mix;
        sc.kh_c1       = v->sm_kh_c;
        sc.kh_c2       = v->sm_kh_c2;
        sc.turb_c      = v->sm_turb_c;
        {
            float tof_new = clampf_fast(v->sm_tof_delay, 0.0f, (float)(AERO_TOF_BUF_SIZE - 8u));
            sc.tof_mid    = (v->ramp_tof > 0.0f) ? v->ramp_tof : tof_new;
            sc.d_tof_mid  = (tof_new - sc.tof_mid) * inv_fsub;
            v->ramp_tof   = tof_new;
        }
        sc.sm_body_mix = v->sm_body_mix;
        sc.run_body    = (t->body_active || v->sm_body_mix > 0.0005f) ? 1u : 0u;
        if (!sc.run_body) v->wall_yield_pa = 0.0f;

        aero_run_bore_sub(v, &sc, sub, flow_tmp, wall_tmp, pw_tmp, pop_tmp);
        sum_sq += aero_run_post_sub(v, &sc, sub, flow_tmp, wall_tmp, pw_tmp, pop_tmp,
                                    out_l + done, out_r ? (out_r + done) : NULL);
        done += sub;
    }

    if (!t->body_active && v->sm_body_mix <= 0.0005f) {
        for (int k = 0; k < AERO_BODY_MODES; ++k) v->body_env[k] *= 0.85f;
    }

    if (aero_is_bad_f32(sum_sq) || aero_is_bad_f32(v->out_dc_ly) ||
        aero_is_bad_f32(v->wdf_s_w) || aero_is_bad_f32(v->wdf_s_op) ||
        aero_is_bad_f32(v->wall_yield_pa) || aero_is_bad_f32(v->v_j_state)) {
        aero_voice_reset(v);
        aero_voice_snap_smoothed(v);
        for (size_t i = 0; i < num_frames; ++i) {
            out_l[i] = 0.0f;
            if (out_r) out_r[i] = 0.0f;
        }
        sum_sq = 0.0f;
        last_vj = 0.0f;
        last_tau_s = 0.0f;
    }

    v->telemetry.v_j_ms          = last_vj;
    v->telemetry.jet_delay_ms    = last_tau_s * 1000.0f;
    v->telemetry.cav_len_mm      = t->cav_len_mm;
    v->telemetry.strouhal_target = (last_vj > 0.1f) ? (t->f1_hz * t->window_m / last_vj) : 0.0f;
    v->telemetry.rms             = (num_frames > 0 && sum_sq > 0.0f) ? aero_sqrtf_nr(sum_sq / (float)num_frames) : 0.0f;
    v->telemetry.meas_freq_hz    = v->meas_freq_hz;
    v->telemetry.f_passive_hz    = t->f1_hz;
    v->telemetry.bore_diam_mm    = t->bore_diam_mm;
    v->telemetry.flue_h_mm       = last_h_eff * 1000.0f;
    v->telemetry.z_c_mpa         = t->z_c * 1.0e-6f;
    v->telemetry.c_sound_ms      = c_live_ms;
    v->telemetry.reynolds        = (last_vj * last_h_eff) * inv_nu;
    v->telemetry.fc_cutoff_hz    = t->fc_cutoff_hz;
    v->telemetry.cork_len_mm     = t->cork_len_mm;
    v->telemetry.cav_bias_pa     = v->cav_p_dc;
    v->telemetry.eff_temp_c      = bore_temp_c;
    v->telemetry.bore_taper      = t->bore_taper;
    for (int k = 0; k < AERO_BODY_MODES; ++k) {
        v->telemetry.body_f_hz[k] = t->body_f_hz[k];
        v->telemetry.body_env[k]  = clampf_aero(v->body_env[k], 0.0f, 1.0f);
    }
    v->telemetry.body_q1         = t->body_q1;
    v->telemetry.body_cl_ms      = t->body_cl_ms;
    v->telemetry.body_compliance = t->body_compliance;
}

void aero_voice_process_block_f32(AeroVoice * __restrict v, float * __restrict out_mono, size_t num_frames) {
    aero_voice_process_block_stereo_f32(v, out_mono, NULL, num_frames);
}

void aero_voice_process_block_i16_stereo(AeroVoice *v, int16_t *out_lr, size_t num_frames) {
    float tmp_l[64], tmp_r[64];
    size_t done = 0;
    while (done < num_frames) {
        size_t chunk = num_frames - done;
        if (chunk > 64u) chunk = 64u;
        aero_voice_process_block_stereo_f32(v, tmp_l, tmp_r, chunk);
        for (size_t i = 0; i < chunk; ++i) {
            float sl = clampf_aero(tmp_l[i], -0.9999f, 0.9999f);
            float sr = clampf_aero(tmp_r[i], -0.9999f, 0.9999f);
            out_lr[2u * (done + i)     ] = (int16_t)(sl * 32767.0f);
            out_lr[2u * (done + i) + 1u] = (int16_t)(sr * 32767.0f);
        }
        done += chunk;
    }
}

void aero_voice_get_telemetry(const AeroVoice *v, AeroTelemetry *out) {
    *out = v->telemetry;
    out->cav_len_mm      = v->targets.cav_len_mm;
    out->f_passive_hz    = v->targets.f1_hz;
    out->bore_diam_mm    = v->targets.bore_diam_mm;
    out->z_c_mpa         = v->targets.z_c * 1.0e-6f;
    out->fc_cutoff_hz    = v->targets.fc_cutoff_hz;
    out->cork_len_mm     = v->targets.cork_len_mm;
    out->bore_taper      = v->targets.bore_taper;
    for (int k = 0; k < AERO_BODY_MODES; ++k) {
        out->body_f_hz[k] = v->targets.body_f_hz[k];
    }
    out->body_q1         = v->targets.body_q1;
    out->body_cl_ms      = v->targets.body_cl_ms;
    out->body_compliance = v->targets.body_compliance;
}
