/* SPDX-License-Identifier: GPL-3.0-only */
#include "aero_dsp_internal.h"

void aero_voice_process_block_f32(AeroVoice * __restrict v, float * __restrict out_mono, size_t num_frames) {
    const float fs    = v->fs;
    const float fs_os = v->fs_os;
    if (fs_os < 16000.0f || v->targets.s_w <= 0.0f) {
        for (size_t i = 0; i < num_frames; ++i) out_mono[i] = 0.0f;
        return;
    }

    const AeroTargets * __restrict t = &v->targets;
    float * __restrict fwd_buf = v->fwd_buf;
    float * __restrict rev_buf = v->rev_buf;
    float * __restrict jet_buf = v->jet_buf;
    float * __restrict dec_buf = v->dec_buf;

    /* Per-1x-sample smoothing coefficients (~8 ms geom slew, ~3 ms breath slew) */
    const float sm_geom   = 1.0f / (0.008f * fs);
    const float sm_breath = 1.0f / (0.003f * fs);

    /* DC blocker pole (~18 Hz at fs_os) */
    const float dc_r = 1.0f - (AERO_TWO_PI * 18.0f / fs_os);

    float sum_sq = 0.0f;
    float last_vj = 0.0f;
    float last_tau_s = 0.0f;
    float last_eta = -0.72f * t->labium_offset;
    const float vc_rat = (t->vc_ratio > 0.05f) ? t->vc_ratio : 0.45f;
    const float two_over_rho = (t->two_over_rho > 0.1f) ? t->two_over_rho : (2.0f / AERO_RHO_AIR);
    const float h_slit_m = (t->h_slit_m > 1.0e-5f) ? t->h_slit_m : 0.0009f;
    const float inv_nu = 1.0f / ((t->nu_eff > 1.0e-7f) ? t->nu_eff : AERO_NU_AIR);
    const float inv_fs_wind = 0.3267f / fs_os;
    const float turb_gain = t->turb_gain;

    /* Pull hot 2x waveguide/WDF states into locals so they stay register/stack-local across os & n */
    uint32_t cav_wr   = v->cav_wr;
    uint32_t jet_wr   = v->jet_wr;
    uint32_t dec_wr   = v->dec_wr;
    uint32_t rng      = v->rng_state;
    float denorm_sign = v->denorm_sign;

    int32_t bore_tap_a = v->bore_tap_a;
    int32_t bore_tap_b = v->bore_tap_b;
    int32_t bore_xfade = v->bore_xfade;
    int32_t jump_damp_rem = v->jump_damp_rem;
    float bore_cb_hold = v->bore_cb;
    float bore_xf_inv  = (v->bore_xfade_inv > 0.001f) ? v->bore_xfade_inv : (1.0f / (float)(AERO_XFADE_SAMPLES / AERO_OS));
    float jump_damp_inv   = v->jump_damp_inv;
    float jump_damp_depth = v->jump_damp_depth;
    float fwd_ax = v->fwd_thiran_ax, fwd_ay = v->fwd_thiran_ay;
    float fwd_bx = v->fwd_thiran_bx, fwd_by = v->fwd_thiran_by;
    float rev_ax = v->rev_thiran_ax, rev_ay = v->rev_thiran_ay;
    float rev_bx = v->rev_thiran_bx, rev_by = v->rev_thiran_by;

    float shelf_fwd_lp  = v->shelf_fwd_lp;
    float shelf_rev_lp  = v->shelf_rev_lp;
    float wdf_s_op_norm = v->wdf_s_op_norm;
    float prev_u_op     = v->prev_u_op;
    float wdf_s_w       = v->wdf_s_w;
    float prev_u_w      = v->prev_u_w;
    float kh_lp         = v->kh_lp;
    float turb_lp1      = v->turb_lp1;
    float turb_lp2      = v->turb_lp2;
    float dc_prev_x     = v->dc_prev_x;
    float dc_prev_y     = v->dc_prev_y;
    float rad_lp        = v->rad_lp;
    float out_dc_x      = v->out_dc_x;
    float out_dc_y      = v->out_dc_y;
    float wall_yield_pa = v->wall_yield_pa;
    float sm_body_mix   = v->sm_body_mix;
    const float tgt_bmix = t->body_mix;
    const uint8_t run_body = (t->body_active || sm_body_mix > 0.0005f) ? 1u : 0u;
    if (!run_body) wall_yield_pa = 0.0f;

    /*
     * Discrete interval / octave jump handler:
     * Crossfades directly from the outgoing tap (Branch B) to the exact new bore tap (Branch A)
     * via a C1-smooth Hermite S-curve while gently absorbing the outgoing standing wave over one
     * acoustic round-trip (avoids multi-tap Thiran staircase glitches & Doppler chirp).
     */
    const uint8_t tongue = v->tongue_pulse;
    v->tongue_pulse = 0u;
    const float prev_tgt_dly = (v->prev_tgt_delay_os > 1.0f) ? v->prev_tgt_delay_os : v->sm_oneway_delay;
    const float tgt_step     = fabsf(t->oneway_delay_os - prev_tgt_dly);
    const float rem_err      = fabsf(t->oneway_delay_os - v->sm_oneway_delay);
    if ((tgt_step > 0.045f * prev_tgt_dly && rem_err > 1.25f) || (tongue && rem_err > 0.75f)) {
        const uint8_t dn_jump = (t->oneway_delay_os > v->sm_oneway_delay) ? 1u : 0u;
        const float cur_u     = (bore_xfade > 0) ? ((float)bore_xfade * bore_xf_inv) : 0.0f;
        if (cur_u < 0.5f) {
            float d_eff_old = v->sm_oneway_delay - 1.0f;
            float prev_fb   = clampf_fast(d_eff_old - (float)bore_tap_a, 0.25f, 1.75f);
            bore_cb_hold = (1.0f - prev_fb) / (1.0f + prev_fb);
            bore_tap_b   = bore_tap_a;
            fwd_bx       = fwd_ax;
            fwd_by       = fwd_ay;
            rev_bx       = rev_ax;
            rev_by       = rev_ay;
        }
        const float min_dly = (t->oneway_delay_os < v->sm_oneway_delay) ? t->oneway_delay_os : v->sm_oneway_delay;
        const float max_dly = (t->oneway_delay_os > v->sm_oneway_delay) ? t->oneway_delay_os : v->sm_oneway_delay;
        const float rel_jmp = clampf_fast(rem_err / (min_dly > 2.0f ? min_dly : 2.0f), 0.0f, 1.2f);

        v->sm_oneway_delay = t->oneway_delay_os;
        float d_eff_new = t->oneway_delay_os - 1.0f;
        int32_t new_tap = (int32_t)(d_eff_new - 0.5f);
        if (new_tap < 1) new_tap = 1;
        bore_tap_a = new_tap;
        uint32_t seed_i = (cav_wr - (uint32_t)new_tap) & AERO_HALF_BUF_MASK;
        fwd_ax = fwd_buf[seed_i];
        fwd_ay = fwd_ax;
        rev_ax = rev_buf[seed_i];
        rev_ay = rev_ax;

        int32_t xf_len = (int32_t)(0.0016f * fs);
        if (xf_len < 32) xf_len = 32;
        bore_xfade  = xf_len;
        bore_xf_inv = 1.0f / (float)xf_len;

        int32_t rt_frames = (int32_t)(max_dly + 8.0f);
        if (rt_frames < 56)  rt_frames = 56;
        if (rt_frames > 200) rt_frames = 200;
        jump_damp_rem   = rt_frames;
        jump_damp_inv   = 1.0f / (float)rt_frames;
        jump_damp_depth = tongue  ? 0.76f
                        : dn_jump ? clampf_fast(0.28f + 0.34f * rel_jmp, 0.28f, 0.62f)
                                  : clampf_fast(0.16f + 0.26f * rel_jmp, 0.16f, 0.42f);
    } else if (tongue) {
        int32_t d_frames = (int32_t)(0.0014f * fs);
        if (d_frames < 32) d_frames = 32;
        jump_damp_rem   = d_frames;
        jump_damp_inv   = 1.0f / (float)d_frames;
        jump_damp_depth = 0.52f;
    }
    v->prev_tgt_delay_os = t->oneway_delay_os;

    for (size_t n = 0; n < num_frames; ++n) {
        /* 1. Smooth control parameters at 1x; crisp ~2ms finger-snap on large interval jumps */
        const float prev_dly = v->sm_oneway_delay;
        const float prev_zc  = v->sm_z_c;
        const float prev_glw = v->sm_g_l_w;
        const float prev_eta = v->sm_eta_op;
        const float dly_err  = fabsf(t->oneway_delay_os - prev_dly);
        const uint8_t fast_jump = (jump_damp_rem > 0 || dly_err > 0.11f * prev_dly) ? 1u : 0u;
        const float sg = fast_jump ? (sm_geom * 4.0f) : sm_geom;
        const float sb = fast_jump
                       ? ((t->breath_pa < v->sm_breath_pa) ? (sm_geom * 7.5f) : (sm_geom * 2.2f))
                       : sm_breath;

        v->sm_oneway_delay  += sg * (t->oneway_delay_os - prev_dly);
        v->sm_z_c           += sg * (t->z_c             - prev_zc);
        v->sm_s_w           += sg * (t->s_w             - v->sm_s_w);
        v->sm_s_j           += sg * (t->s_j             - v->sm_s_j);
        v->sm_c_amp         += sg * (t->c_amp           - v->sm_c_amp);
        v->sm_kh_c          += sg * (t->kh_c            - v->sm_kh_c);
        v->sm_kh_delay_os   += sg * (t->kh_delay_os     - v->sm_kh_delay_os);
        v->sm_g_l_w         += sg * (t->g_l_w           - prev_glw);
        v->sm_r_lin_w       += sg * (t->r_lin_w         - v->sm_r_lin_w);
        v->sm_k_vort_w      += sg * (t->k_vort_w        - v->sm_k_vort_w);
        v->sm_k_vort_w_in   += sg * (t->k_vort_w_in     - v->sm_k_vort_w_in);
        v->sm_eta_op        += sg * (t->eta_op          - prev_eta);
        v->sm_a1_op         += sg * (t->a1_op           - v->sm_a1_op);
        v->sm_kap_op        += sg * (t->kap_op          - v->sm_kap_op);
        v->sm_shelf_g0      += sg * (t->shelf_g0        - v->sm_shelf_g0);
        v->sm_shelf_ginf    += sg * (t->shelf_ginf      - v->sm_shelf_ginf);
        v->sm_shelf_c       += sg * (t->shelf_c         - v->sm_shelf_c);
        v->sm_turb_c        += sg * (t->turb_c          - v->sm_turb_c);
        v->sm_rad_c         += sg * (t->rad_c           - v->sm_rad_c);
        /* Smooth asymmetric mic distance slew (~2.5 ms up-attenuation, ~18 ms down-recovery: zero step clicks) */
        const float sm_up_att = sm_geom * 3.2f;
        const float sm_dn_rel = sm_geom * 0.45f;
        v->sm_rad_scale     += ((t->rad_scale  < v->sm_rad_scale)  ? sm_up_att : sm_dn_rel) * (t->rad_scale  - v->sm_rad_scale);
        v->sm_bore_pa_sc    += ((t->bore_pa_sc < v->sm_bore_pa_sc) ? sm_up_att : sm_dn_rel) * (t->bore_pa_sc - v->sm_bore_pa_sc);
        v->sm_window_m      += sm_geom * (t->window_m      - v->sm_window_m);
        v->sm_labium_offset += sm_geom * (t->labium_offset - v->sm_labium_offset);
        v->sm_rad_mix       += sm_geom * (t->rad_mix       - v->sm_rad_mix);
        v->sm_breath_pa     += sb      * (t->breath_pa     - v->sm_breath_pa);
        sm_body_mix         += sm_geom * (tgt_bmix         - sm_body_mix);

        /* Adiabatic cavity & WDF energy conservation + smooth bell-curve port absorption during register shifts */
        float abs_dstep = fabsf(v->sm_oneway_delay - prev_dly);
        float trans_damp = 1.0f;
        float body_damp  = 1.0f;
        if (abs_dstep > 0.02f && v->sm_oneway_delay > 2.0f) {
            float scatter = 1.0f - clampf_fast((abs_dstep * 8.0f) / v->sm_oneway_delay, 0.0f, 0.35f);
            float z_rat   = (prev_zc > 1.0f && v->sm_z_c < prev_zc) ? aero_sqrtf_nr(v->sm_z_c / prev_zc) : 1.0f;
            trans_damp    = scatter * z_rat;
            kh_lp        *= scatter;
        }
        if (jump_damp_rem > 0) {
            float w    = (float)jump_damp_rem * jump_damp_inv;
            float bell = 4.0f * w * (1.0f - w);
            float db   = jump_damp_depth * bell;
            trans_damp *= (1.0f - db);
            kh_lp      *= (1.0f - 0.12f * db);
            body_damp   = 1.0f - 0.016f * db;
            jump_damp_rem--;
        }
        if (prev_glw > 1.0f && v->sm_g_l_w < prev_glw) {
            wdf_s_w *= aero_sqrtf_nr(v->sm_g_l_w / prev_glw);
        }
        if (prev_eta > 1.0e-9f && v->sm_eta_op < prev_eta) {
            wdf_s_op_norm *= aero_sqrtf_nr(v->sm_eta_op / prev_eta);
        }

        /* Shared 1x bore Thiran tap management & C1-smooth Hermite S-curve crossfade (0 fdiv inside os loop) */
        float d_eff = v->sm_oneway_delay - 1.0f;
        int32_t d_int_target = (int32_t)(d_eff - 0.5f);
        if (d_int_target < 1) d_int_target = 1;
        if (d_int_target != bore_tap_a && bore_xfade == 0) {
            float prev_fb = clampf_fast(d_eff - (float)bore_tap_a, 0.25f, 1.75f);
            bore_cb_hold = (1.0f - prev_fb) / (1.0f + prev_fb);
            bore_tap_b   = bore_tap_a;
            fwd_bx       = fwd_ax;
            fwd_by       = fwd_ay;
            rev_bx       = rev_ax;
            rev_by       = rev_ay;
            bore_tap_a   = d_int_target;
            uint32_t seed_i = (cav_wr - (uint32_t)d_int_target) & AERO_HALF_BUF_MASK;
            fwd_ax       = fwd_buf[seed_i];
            fwd_ay       = fwd_ax;
            rev_ax       = rev_buf[seed_i];
            rev_ay       = rev_ax;
            bore_xfade   = (AERO_XFADE_SAMPLES / AERO_OS);
            bore_xf_inv  = 1.0f / (float)(AERO_XFADE_SAMPLES / AERO_OS);
        }
        const uint32_t tap_a_u = (uint32_t)bore_tap_a;
        const uint32_t tap_b_u = (uint32_t)bore_tap_b;
        const float fa = clampf_fast(d_eff - (float)bore_tap_a, 0.25f, 1.75f);
        const float ca = (1.0f - fa) / (1.0f + fa);
        float cb = bore_cb_hold, w_old = 0.0f;
        const uint8_t do_xfade = (bore_xfade > 0) ? 1u : 0u;
        if (do_xfade) {
            float u = (float)bore_xfade * bore_xf_inv;
            w_old   = u * u * (3.0f - 2.0f * u);
            bore_xfade--;
        }

        /* Shared 1x port WDF & jet kinematics terms (with strict Port-2 passivity bound) */
        const float z_c        = v->sm_z_c;
        const float shelf_ginf = v->sm_shelf_ginf;
        const float shelf_dg   = v->sm_shelf_g0 - shelf_ginf;
        const float shelf_c    = v->sm_shelf_c;
        const float eta_op     = v->sm_eta_op;
        const float min_a1_op  = 1.002f + eta_op * z_c;
        const float a1_op      = (v->sm_a1_op > min_a1_op) ? v->sm_a1_op : min_a1_op;
        const float a1_op_sq   = a1_op * a1_op;
        const float kap4_op    = 4.0f * v->sm_kap_op;
        const float g_l_w      = v->sm_g_l_w;
        const float a_w        = g_l_w + z_c + v->sm_r_lin_w;
        const float a_w_sq     = a_w * a_w;
        const float kv4_out    = 4.0f * v->sm_k_vort_w;
        const float kv4_in     = 4.0f * v->sm_k_vort_w_in;
        const float s_w_safe   = (v->sm_s_w > 1.0e-7f) ? v->sm_s_w : 1.0e-7f;
        const float inv_sw     = 1.0f / s_w_safe;
        const float rad_scale  = v->sm_rad_scale;
        const float rad_c      = v->sm_rad_c;
        const float bore_sc    = v->sm_bore_pa_sc;
        const float rad_mix    = v->sm_rad_mix;
        const float one_m_rmix = 1.0f - rad_mix;
        const float y0_off     = 0.72f * v->sm_labium_offset;
        const float kh_c       = v->sm_kh_c;
        const float turb_c     = v->sm_turb_c;
        const float dP         = v->sm_breath_pa;

        const uint8_t jet_active = (dP > 0.02f) ? 1u : 0u;
        uint32_t jet_i0 = 0u;
        float jet_frac = 0.0f, c_over_vj = 0.0f, p_drive = 0.0f, turb_base = 0.0f, wind_base = 0.0f;
        if (jet_active) {
            float v_j = aero_sqrtf_nr(dP * two_over_rho);
            float v_c = vc_rat * v_j;
            if (v_c < 0.05f) v_c = 0.05f;
            float tau_j = (0.82f * v->sm_window_m) / v_c;
            float d_jet = clampf_fast(tau_j * fs_os - 1.0f - v->sm_kh_delay_os, 0.0f, (float)(AERO_JET_BUF_SIZE - 4u));
            int32_t ji0 = (int32_t)d_jet;
            jet_i0    = (uint32_t)ji0;
            jet_frac  = d_jet - (float)ji0;
            c_over_vj = v->sm_c_amp / (v_j + 0.1f);
            p_drive   = (0.72f * v->sm_s_j * inv_sw) * dP;
            float re  = (v_j * h_slit_m) * inv_nu;
            float t_e = clampf_fast(0.08f + (re - 40.0f) * 0.00080f, 0.08f, 1.0f);
            float wind_dist = clampf_fast(rad_scale * inv_fs_wind, 0.12f, 3.2f);
            turb_base = (turb_gain * t_e) * p_drive;
            wind_base = (turb_gain * t_e) * (1.15f * v_j * wind_dist);
            last_vj    = v_j;
            last_tau_s = tau_j;
        } else {
            last_vj    = 0.0f;
            last_tau_s = 0.0f;
            last_eta   = -y0_off;
        }

        float flow_sig    = 0.0f;
        float bore_pa_acc = 0.0f;
        float wind_acc    = 0.0f;
        for (int os = 0; os < AERO_OS; ++os) {
            denorm_sign = -denorm_sign;
            float denorm = denorm_sign * AERO_DENORM;

            /* 2. Read forward (x=0 -> L) & reverse (x=L -> 0) bore waves + Kirchhoff wall loss + passive shell yield */
            uint32_t idx_a = (cav_wr - tap_a_u) & AERO_HALF_BUF_MASK;
            float f_xa = fwd_buf[idx_a];
            float p_fwd_raw = ca * (f_xa - fwd_ay) + fwd_ax + denorm;
            fwd_ax = f_xa;
            fwd_ay = p_fwd_raw;

            float r_xa = rev_buf[idx_a];
            float p_rev_raw = ca * (r_xa - rev_ay) + rev_ax + denorm;
            rev_ax = r_xa;
            rev_ay = p_rev_raw;

            if (do_xfade) {
                uint32_t idx_b = (cav_wr - tap_b_u) & AERO_HALF_BUF_MASK;
                float f_xb = fwd_buf[idx_b];
                float f_yb = cb * (f_xb - fwd_by) + fwd_bx + denorm;
                fwd_bx = f_xb;
                fwd_by = f_yb;
                p_fwd_raw += w_old * (f_yb - p_fwd_raw);

                float r_xb = rev_buf[idx_b];
                float r_yb = cb * (r_xb - rev_by) + rev_bx + denorm;
                rev_bx = r_xb;
                rev_by = r_yb;
                p_rev_raw += w_old * (r_yb - p_rev_raw);
            }

            p_fwd_raw = p_fwd_raw * trans_damp - wall_yield_pa;
            p_rev_raw = p_rev_raw * trans_damp - wall_yield_pa;

            shelf_fwd_lp += shelf_c * (p_fwd_raw - shelf_fwd_lp) + denorm;
            float p_L_in = shelf_ginf * p_fwd_raw + shelf_dg * shelf_fwd_lp;

            shelf_rev_lp += shelf_c * (p_rev_raw - shelf_rev_lp) + denorm;
            float p_0_in = shelf_ginf * p_rev_raw + shelf_dg * shelf_rev_lp;
            bore_pa_acc += (p_0_in + p_L_in);

            /* 3. Port 2 (x = L): Normalized WDF body/tonehole opening (smooth down to closed 0.00) */
            float b_op    = 2.0f * eta_op * p_L_in + wdf_s_op_norm;
            float disc_op = a1_op_sq + kap4_op * fabsf(b_op);
            float den_op  = a1_op + aero_sqrtf_nr(disc_op);
            if (den_op < 1.0f) den_op = 1.0f;
            float u_op      = (2.0f * b_op) / den_op;
            float du_op_rad = (u_op - prev_u_op) * rad_scale;
            prev_u_op     = u_op;
            wdf_s_op_norm = 2.0f * u_op - wdf_s_op_norm + denorm;
            float p_L_out = p_L_in - z_c * u_op;

            /* 4. Port 1 (x = 0): Uncheated SI Strouhal jet + Voicing Window WDF junction */
            float p_jet     = 0.0f;
            float free_wind = 0.0f;

            if (jet_active) {
                uint32_t jp0 = (jet_wr - jet_i0) & AERO_JET_BUF_MASK;
                uint32_t jp1 = (jp0 - 1u) & AERO_JET_BUF_MASK;
                float v_ac_del = jet_buf[jp0] + jet_frac * (jet_buf[jp1] - jet_buf[jp0]);
                kh_lp += kh_c * (v_ac_del - kh_lp) + denorm;

                float eta_norm = (c_over_vj * kh_lp) - y0_off;
                last_eta = eta_norm;

                /* Bickley core + turbulent entrainment shear skirt (unit slope at center, wide tail) */
                float core_th  = aero_fast_tanhf(eta_norm);
                float skirt_th = eta_norm / (1.8f + fabsf(eta_norm));
                float split_th = clampf_fast(0.76f * core_th + 0.44f * skirt_th, -1.0f, 1.0f);
                float p_coherent = -p_drive * split_th;

                /* Edge-coupled shear-layer turbulence + audible free-air wind rush when skimming/missing edge */
                float miss_amt = split_th * split_th;
                float edge_hit = 1.0f - miss_amt;
                float miss_in  = (eta_norm < 0.0f) ? (-split_th) : 0.0f;
                float edge_mod = 0.30f + 0.25f * miss_in + 0.70f * edge_hit;
                float white    = aero_rand_bipolar(&rng);
                turb_lp1 += turb_c * (white - turb_lp1) + denorm;
                turb_lp2 += turb_c * (turb_lp1 - turb_lp2) + denorm;
                float noise_hp   = clampf_fast(0.55f + 0.14f * split_th, 0.28f, 0.82f);
                float noise_band = turb_lp1 - noise_hp * turb_lp2;
                float p_turb     = (turb_base * edge_mod) * noise_band;

                p_jet     = p_coherent + p_turb;
                free_wind = (wind_base * miss_amt) * noise_band;
            }

            float b_w_rhs = 2.0f * p_0_in + p_jet + wdf_s_w;
            float k_asym4 = (b_w_rhs >= 0.0f) ? kv4_out : kv4_in;
            float disc_w  = a_w_sq + k_asym4 * fabsf(b_w_rhs);
            float denom_w = a_w + aero_sqrtf_nr(disc_w);
            if (denom_w < 1.0f) denom_w = 1.0f;
            float u_w = (2.0f * b_w_rhs) / denom_w;

            float du_w_rad = (u_w - prev_u_w) * rad_scale;
            prev_u_w = u_w;
            wdf_s_w  = 2.0f * g_l_w * u_w - wdf_s_w + denorm;
            float p_0_out = p_0_in - z_c * u_w;

            /* Advance 2-port bore delay lines */
            cav_wr = (cav_wr + 1u) & AERO_HALF_BUF_MASK;
            fwd_buf[cav_wr] = p_0_out;
            rev_buf[cav_wr] = p_L_out;

            /* Feed DC-blocked acoustic window velocity vw = uw / Sw into jet delay line */
            float v_w    = u_w * inv_sw;
            float v_w_ac = v_w - dc_prev_x + dc_r * dc_prev_y + denorm;
            dc_prev_x = v_w;
            dc_prev_y = v_w_ac;
            jet_wr = (jet_wr + 1u) & AERO_JET_BUF_MASK;
            jet_buf[jet_wr] = v_w_ac;

            /* 5. Headjoint-weighted 1/r Rayleigh monopole radiation + direct window shear air */
            float du_tot = 0.96f * du_w_rad + 0.36f * du_op_rad;
            rad_lp += rad_c * (du_tot - rad_lp) + denorm;
            flow_sig     = (p_0_in - p_0_out) * 0.0085f;
            float p_rad  = rad_lp + free_wind;
            float p_bore = (p_0_in + p_0_out) * bore_sc + 0.35f * free_wind;
            float p_out  = rad_mix * p_rad + one_m_rmix * p_bore;
            wind_acc += free_wind;

            dec_wr = (dec_wr + 1u) & 15u;
            dec_buf[dec_wr] = p_out;
        }

        /* 6. Sub-sample mouth velocity-antinode pitch detector (runs at 1x rate v->fs) */
        float b_ac = flow_sig - v->pitch_dc_x + 0.995f * v->pitch_dc_y;
        v->pitch_dc_x = flow_sig;
        v->pitch_dc_y = b_ac;
        v->pitch_lp1 += 0.25f * (b_ac - v->pitch_lp1) + (denorm_sign * AERO_DENORM);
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
            if (sig < -0.25f * v->pitch_env) {
                v->pitch_armed |= 1u;
            }
            if ((v->pitch_armed & 1u) != 0u && v->pitch_prev <= 0.0f && sig > 0.0f) {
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

        /* 11-tap Kaiser half-band 2x decimation FIR (linear phase, -55 dB stopband) */
        const uint32_t dw = dec_wr;
        float dec_pa = 0.50081132f * dec_buf[(dw - 5u) & 15u]
                     + 0.29134754f * (dec_buf[(dw - 4u) & 15u] + dec_buf[(dw -  6u) & 15u])
                     - 0.04409408f * (dec_buf[(dw - 2u) & 15u] + dec_buf[(dw -  8u) & 15u])
                     + 0.00234088f * (dec_buf[dw]              + dec_buf[(dw - 10u) & 15u]);

        /* 7. 4-Mode TPT SVF vibro-acoustic shell formants + passive bore-wall yielding (at 1x rate) */
        if (run_body) {
            float d1x = denorm_sign * AERO_DENORM;
            float p_wall_in = 0.25f * bore_pa_acc + 0.55f * wind_acc;
            float p_shell = 0.0f;
            float y_pa    = 0.0f;
            for (int k = 0; k < AERO_BODY_MODES; ++k) {
                float s1 = v->body_s1[k] * body_damp;
                float s2 = v->body_s2[k] * body_damp;
                float v3 = p_wall_in - s2;
                float v1 = t->body_a1[k] * s1 + t->body_a2[k] * v3;
                float v2 = s2 + t->body_a2[k] * s1 + t->body_a3[k] * v3;
                v->body_s1[k] = 2.0f * v1 - s1 + d1x;
                v->body_s2[k] = 2.0f * v2 - s2 + d1x;
                float rad_k = (t->body_rad_gain[k] * bore_sc) * v1;
                p_shell += rad_k;
                y_pa    += t->body_yield_gain[k] * v1;
                float env_in = fabsf(rad_k) * 3.20f;
                float be = v->body_env[k];
                v->body_env[k] = (env_in > be) ? (be + 0.12f * (env_in - be)) : (be * 0.996f);
            }
            wall_yield_pa = t->body_active ? y_pa : (y_pa * clampf_fast(sm_body_mix, 0.0f, 1.0f));
            float air_w   = clampf_fast(1.0f - 0.16f * sm_body_mix, 0.68f, 1.0f);
            dec_pa = air_w * dec_pa + sm_body_mix * p_shell;
        }

        /* Normalize radiated Pascals with linear headroom, DC-block, wide soft-ceiling */
        float y = dec_pa * (1.0f / 3.3f);
        float y_dc = y - out_dc_x + 0.9965f * out_dc_y;
        out_dc_x = y;
        out_dc_y = y_dc;

        /* Linear up to |y_dc| = 0.62 (zero THD on pure flutes), smooth ceiling at +/-0.95 */
        float ay = fabsf(y_dc);
        float y_lim = (ay <= 0.62f) ? y_dc : ((y_dc >= 0.0f ? 1.0f : -1.0f) * (0.62f + 0.33f * aero_fast_tanhf((ay - 0.62f) * (1.0f / 0.33f))));
        out_mono[n] = y_lim;
        sum_sq += y_lim * y_lim;
    }

    /* Commit hot local waveguide/WDF state back to AeroVoice */
    v->cav_wr        = cav_wr;
    v->jet_wr        = jet_wr;
    v->dec_wr        = dec_wr;
    v->rng_state     = rng;
    v->denorm_sign   = denorm_sign;
    v->bore_tap_a      = bore_tap_a;
    v->bore_tap_b      = bore_tap_b;
    v->bore_xfade      = bore_xfade;
    v->jump_damp_rem   = jump_damp_rem;
    v->bore_cb         = bore_cb_hold;
    v->bore_xfade_inv  = bore_xf_inv;
    v->jump_damp_inv   = jump_damp_inv;
    v->jump_damp_depth = jump_damp_depth;
    v->fwd_thiran_ax = fwd_ax; v->fwd_thiran_ay = fwd_ay;
    v->fwd_thiran_bx = fwd_bx; v->fwd_thiran_by = fwd_by;
    v->rev_thiran_ax = rev_ax; v->rev_thiran_ay = rev_ay;
    v->rev_thiran_bx = rev_bx; v->rev_thiran_by = rev_by;
    v->shelf_fwd_lp  = shelf_fwd_lp;
    v->shelf_rev_lp  = shelf_rev_lp;
    v->wdf_s_op_norm = wdf_s_op_norm;
    v->prev_u_op     = prev_u_op;
    v->wdf_s_w       = wdf_s_w;
    v->prev_u_w      = prev_u_w;
    v->kh_lp         = kh_lp;
    v->turb_lp1      = turb_lp1;
    v->turb_lp2      = turb_lp2;
    v->dc_prev_x     = dc_prev_x;
    v->dc_prev_y     = dc_prev_y;
    v->rad_lp        = rad_lp;
    v->out_dc_x      = out_dc_x;
    v->out_dc_y      = out_dc_y;
    v->wall_yield_pa = wall_yield_pa;
    v->sm_body_mix   = sm_body_mix;
    if (!run_body) {
        for (int k = 0; k < AERO_BODY_MODES; ++k) v->body_env[k] *= 0.85f;
    }

    /* Self-healing NaN/Inf check using integer exponent bits */
    if (aero_is_bad_f32(sum_sq) || aero_is_bad_f32(v->out_dc_y) ||
        aero_is_bad_f32(v->wdf_s_w) || aero_is_bad_f32(v->wdf_s_op_norm) ||
        aero_is_bad_f32(v->wall_yield_pa)) {
        aero_voice_reset(v);
        aero_voice_snap_smoothed(v);
        for (size_t i = 0; i < num_frames; ++i) out_mono[i] = 0.0f;
        sum_sq = 0.0f;
        last_vj = 0.0f;
        last_tau_s = 0.0f;
    }

    /* Update telemetry snapshot */
    v->telemetry.v_j_ms          = last_vj;
    v->telemetry.jet_delay_ms    = last_tau_s * 1000.0f;
    v->telemetry.cav_len_mm      = t->cav_len_mm;
    v->telemetry.strouhal_target = (last_vj > 0.1f) ? (t->f1_hz * t->window_m / last_vj) : 0.0f;
    v->telemetry.rms             = (num_frames > 0 && sum_sq > 0.0f) ? aero_sqrtf_nr(sum_sq / (float)num_frames) : 0.0f;
    v->telemetry.meas_freq_hz    = v->meas_freq_hz;
    v->telemetry.f_passive_hz    = t->f1_hz;
    v->telemetry.bore_diam_mm    = t->bore_diam_mm;
    v->telemetry.flue_h_mm       = h_slit_m * 1000.0f;
    v->telemetry.z_c_mpa         = t->z_c * 1.0e-6f;
    v->telemetry.c_sound_ms      = t->c_sound_ms;
    v->telemetry.reynolds        = (last_vj * h_slit_m) * inv_nu;
    v->telemetry.eta_disp        = clampf_aero(last_eta, -4.0f, 4.0f);
    for (int k = 0; k < AERO_BODY_MODES; ++k) {
        v->telemetry.body_f_hz[k] = t->body_f_hz[k];
        v->telemetry.body_env[k]  = clampf_aero(v->body_env[k], 0.0f, 1.0f);
    }
    v->telemetry.body_q1         = t->body_q1;
    v->telemetry.body_cl_ms      = t->body_cl_ms;
    v->telemetry.body_compliance = t->body_compliance;
}

void aero_voice_process_block_i16_stereo(AeroVoice *v, int16_t *out_lr, size_t num_frames) {
    float tmp[64];
    size_t done = 0;
    while (done < num_frames) {
        size_t chunk = num_frames - done;
        if (chunk > 64u) chunk = 64u;
        aero_voice_process_block_f32(v, tmp, chunk);
        for (size_t i = 0; i < chunk; ++i) {
            float s = clampf_aero(tmp[i], -0.9999f, 0.9999f);
            int16_t q = (int16_t)(s * 32767.0f);
            out_lr[2u * (done + i)     ] = q;
            out_lr[2u * (done + i) + 1u] = q;
        }
        done += chunk;
    }
}

void aero_voice_get_telemetry(const AeroVoice *v, AeroTelemetry *out) {
    *out = v->telemetry;
    out->cav_len_mm      = v->targets.cav_len_mm;
    out->f_passive_hz    = v->targets.f1_hz;
    out->bore_diam_mm    = v->targets.bore_diam_mm;
    out->flue_h_mm       = v->targets.h_slit_m * 1000.0f;
    out->z_c_mpa         = v->targets.z_c * 1.0e-6f;
    out->c_sound_ms      = v->targets.c_sound_ms;
    for (int k = 0; k < AERO_BODY_MODES; ++k) {
        out->body_f_hz[k] = v->targets.body_f_hz[k];
    }
    out->body_q1         = v->targets.body_q1;
    out->body_cl_ms      = v->targets.body_cl_ms;
    out->body_compliance = v->targets.body_compliance;
}
