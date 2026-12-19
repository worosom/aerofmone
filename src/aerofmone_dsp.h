/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef AEROPHONE_DSP_H
#define AEROPHONE_DSP_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 2x oversampling: 96 kHz at 48 kHz host rate, 88.2 kHz at 44.1 kHz */
#define AERO_OS             2
#define AERO_HALF_BUF_SIZE  1024u
#define AERO_HALF_BUF_MASK  (AERO_HALF_BUF_SIZE - 1u)
#define AERO_JET_BUF_SIZE   2048u
#define AERO_JET_BUF_MASK   (AERO_JET_BUF_SIZE - 1u)
#define AERO_XFADE_SAMPLES  48
#define AERO_BODY_MODES     4

enum {
    AERO_MAT_RIGID   = 0,
    AERO_MAT_CLAY    = 1,
    AERO_MAT_CERAMIC = 2,
    AERO_MAT_BAMBOO  = 3,
    AERO_MAT_BOXWOOD = 4,
    AERO_MAT_GOURD   = 5,
    AERO_MAT_BRASS   = 6,
    AERO_MAT_SILVER  = 7,
    AERO_MAT_GLASS   = 8,
    AERO_MAT_COUNT   = 9
};

typedef struct {
    float target_freq_hz;   /* Carved note reference frequency (Hz) */
    float aperture_ratio;   /* Body / tonehole opening alpha_op in [0.00, 1.00] (K1, 0 = closed) */
    float window_mm;        /* Voicing window cut-up length W in [3.0, 12.0] mm (K2) */
    float breath_pa;        /* Blowing pressure dP in [0.0, 1800.0] Pa */
    float wall_loss;        /* Viscothermal bore wall roughness/damping in [0.0, 1.0] (K3) */
    float labium_offset;    /* Vertical voicing position in [-2.50, +2.50] (K4, +up / -down) */
    float wall_thick_mm;    /* Wall thickness [2.0, 12.0] mm */
    float rad_mix;          /* 0.0 = internal cavity mic, 1.0 = open-air radiated */
    /* Extended SI physics controls (FX / PHYS page) */
    float turb_scale;       /* Shear-layer edge turbulence gain [0.00, 3.00] (1.0 = SI default) */
    float flue_scale;       /* Windway flue slit height multiplier [0.40, 2.20] (1.0 = SI default) */
    float vortex_scale;     /* Nonlinear mouth/hole vortex-shedding loss [0.15, 3.00] (1.0 = SI default) */
    float kh_gain;          /* Kelvin-Helmholtz jet instability gain [0.35, 2.50] (1.0 = SI default) */
    float bore_scale;       /* Bore radius multiplier [0.50, 2.60] (~0.9 = pipe, ~2.1 = globular vessel) */
    float vc_ratio;         /* Jet convective wave speed ratio vc/vj [0.22, 0.58] (0.45 = SI default) */
    float gas_rho;          /* Gas mass density rho [0.20, 2.40] kg/m^3 (1.204 = 20C dry air) */
    float air_temp_c;       /* Gas temperature [-10.0, 50.0] C (20.0 = 343 m/s reference) */
    /* Vibro-acoustic shell material resonance & formants (EDIT / BODY page) */
    uint8_t body_material;  /* AERO_MAT_RIGID .. AERO_MAT_GLASS */
    float formant_scale;    /* Shell formant frequency shift [0.40, 2.50] (1.0 = SI geometry default) */
    float body_q_scale;     /* Shell modal Q / ring multiplier [0.25, 3.50] (1.0 = SI material loss) */
    float body_mix;         /* Shell radiation & bore-wall coupling [0.00, 1.50] (0.0 = rigid air only) */
    /*
     * Carved body reference geometry:
     * When ref_window_mm > 0.5f, the bore length cav_l is carved once for (target_freq_hz,
     * ref_aperture, ref_window_mm, ref_wall_mm, ref_bore_scale) at 20 C air, and NEVER
     * secretly re-carved when live window_mm, aperture_ratio, wall_thick_mm, or bore_scale move!
     */
    float ref_aperture;
    float ref_window_mm;
    float ref_wall_mm;
    float ref_bore_scale;
    float ref_offset;
} AeroParams;

/* Control-rate precomputed 2-port SI acoustic coefficients */
typedef struct {
    float oneway_delay_os;  /* 1-way bore propagation delay (x=0 <-> x=L) in 2x samples */
    float z_c;              /* Bore characteristic impedance rho*c/Sc (Pa*s/m^3) */
    float s_w;              /* Voicing window open area bw * W (m^2) */
    float s_op;             /* Far-end / tonehole open area alpha_op * Sc (m^2) */
    float s_j;              /* Windway jet exit area b_jet * h_slit (m^2) */
    float c_amp;            /* Kelvin-Helmholtz spatial jet amplification across W */
    float kh_c;             /* Kelvin-Helmholtz receptivity LPF coeff (jet-scaled) */
    float kh_delay_os;      /* Phase lag of kh_lp at f_res (2x samples) */
    /* Port 1 (x = 0): Voicing window WDF + asymmetric labium vortex shedding */
    float g_l_w;            /* Pre-warped WDF window neck conductance */
    float r_lin_w;          /* Window viscous + monopole radiation resistance */
    float k_vort_w;         /* Outflow labium vortex-shedding coeff */
    float k_vort_w_in;      /* Inflow labium vortex-shedding coeff (vena-contracta asymmetry) */
    /* Port 2 (x = L): Normalized WDF body/tonehole opening (smooth all the way to alpha_op = 0!) */
    float eta_op;           /* Inverse inductor conductance 1 / G_L_op (0.0 when closed!) */
    float a1_op;            /* 1 + eta_op * (Z_c + R_lin_op) (1.0 when closed) */
    float kap_op;           /* eta_op * K_vort_op (bounded quadratic loss factor) */
    /* Symmetric 1-way Kirchhoff viscothermal wall-loss shelf (applied on fwd & rev paths) */
    float shelf_g0;
    float shelf_ginf;
    float shelf_c;
    /* Turbulence & Rayleigh two-port monopole radiation */
    float turb_c;
    float turb_gain;
    float rad_c;
    float rad_scale;
    float bore_pa_sc;
    float window_m;
    float breath_pa;
    float labium_offset;
    float rad_mix;
    float vc_ratio;
    float two_over_rho;
    float h_slit_m;
    float nu_eff;
    float bore_diam_mm;
    float c_sound_ms;
    float cav_len_mm;       /* Carved physical bore/chamber length L (mm) */
    float l_eff_mm;         /* Voicing window effective neck length (mm) */
    float f1_hz;            /* Active passive acoustic resonance of current geometry (Hz) */
    /* 4-mode TPT SVF shell formant bank & passive wall-yielding targets (at 1x rate fs) */
    uint8_t body_active;
    float body_a1[AERO_BODY_MODES];
    float body_a2[AERO_BODY_MODES];
    float body_a3[AERO_BODY_MODES];
    float body_r2[AERO_BODY_MODES];
    float body_rad_gain[AERO_BODY_MODES];
    float body_yield_gain[AERO_BODY_MODES];
    float body_mix;
    float body_f_hz[AERO_BODY_MODES];
    float body_q1;
    float body_cl_ms;
    float body_compliance;
} AeroTargets;

typedef struct {
    float v_j_ms;           /* Current Bernoulli jet velocity (m/s) */
    float strouhal_target;  /* Active f_res * W / v_j (Stage I sweet spot ~0.18..0.32) */
    float jet_delay_ms;     /* Effective jet transit lag across window (ms) */
    float cav_len_mm;       /* Carved physical cavity/bore length (mm) */
    float rms;              /* Block output RMS */
    float meas_freq_hz;     /* Real-time measured acoustic oscillation frequency (Hz, 0 if silent) */
    float f_passive_hz;     /* Solved passive resonator fundamental for current holes/window (Hz) */
    float bore_diam_mm;     /* Solved internal bore diameter (mm) */
    float flue_h_mm;        /* Solved windway exit slit height (mm) */
    float z_c_mpa;          /* Characteristic bore impedance Z_c (MPa*s/m^3) */
    float c_sound_ms;       /* Active speed of sound c(T) (m/s) */
    float reynolds;         /* Jet Reynolds number Re = vj * h_slit / nu */
    float eta_disp;         /* Normalized jet-to-labium deflection eta_norm for physics scope */
    float body_f_hz[AERO_BODY_MODES]; /* Solved shell modal frequencies F1..F4 (Hz) */
    float body_env[AERO_BODY_MODES];  /* Live normalized excitation of modes F1..F4 [0..1] */
    float body_q1;          /* Solved primary shell modal Q */
    float body_cl_ms;       /* Material longitudinal wave speed c_L (m/s) */
    float body_compliance;  /* Effective thin-wall compliance factor */
} AeroTelemetry;

typedef struct {
    float fs;
    float fs_os;

    AeroTargets targets;

    /* Smoothed per-sample parameters */
    float sm_oneway_delay;
    float sm_z_c;
    float sm_s_w;
    float sm_s_j;
    float sm_c_amp;
    float sm_kh_c;
    float sm_kh_delay_os;
    float sm_g_l_w;
    float sm_r_lin_w;
    float sm_k_vort_w;
    float sm_k_vort_w_in;
    float sm_eta_op;
    float sm_a1_op;
    float sm_kap_op;
    float sm_shelf_g0;
    float sm_shelf_ginf;
    float sm_shelf_c;
    float sm_turb_c;
    float sm_rad_c;
    float sm_rad_scale;
    float sm_bore_pa_sc;
    float sm_breath_pa;
    float sm_window_m;
    float sm_labium_offset;
    float sm_rad_mix;

    /* Forward (x=0 -> L) and Reverse (x=L -> 0) bore delay lines + shared-tap Thiran allpasses */
    float fwd_buf[AERO_HALF_BUF_SIZE];
    float rev_buf[AERO_HALF_BUF_SIZE];
    uint32_t cav_wr;

    int32_t bore_tap_a;
    int32_t bore_tap_b;
    int32_t bore_xfade;
    int32_t jump_damp_rem;
    float bore_cb;
    float bore_xfade_inv;
    float jump_damp_inv;
    float jump_damp_depth;
    float prev_tgt_delay_os;
    uint8_t tongue_pulse;
    float fwd_thiran_ax;
    float fwd_thiran_ay;
    float fwd_thiran_bx;
    float fwd_thiran_by;
    float rev_thiran_ax;
    float rev_thiran_ay;
    float rev_thiran_bx;
    float rev_thiran_by;

    /* Jet convective delay line */
    float jet_buf[AERO_JET_BUF_SIZE];
    uint32_t jet_wr;

    /* Port 1 & Port 2 WDF inductor states & filter states */
    float wdf_s_w;
    float prev_u_w;
    float wdf_s_op_norm;
    float prev_u_op;
    float shelf_fwd_lp;
    float shelf_rev_lp;
    float dc_prev_x;
    float dc_prev_y;
    float kh_lp;
    float turb_lp1;
    float turb_lp2;
    float rad_lp;
    float out_dc_x;
    float out_dc_y;

    /* 11-tap half-band 2x decimation FIR state */
    float dec_buf[16];
    uint32_t dec_wr;

    /* 4-mode TPT SVF vibro-acoustic shell resonator states (at 1x rate fs) */
    float body_s1[AERO_BODY_MODES];
    float body_s2[AERO_BODY_MODES];
    float body_env[AERO_BODY_MODES];
    float wall_yield_pa;
    float sm_body_mix;

    /* Sub-sample fractional zero-crossing acoustic pitch detector state */
    float pitch_dc_x;
    float pitch_dc_y;
    float pitch_lp1;
    float pitch_lp2;
    float pitch_env;
    float pitch_prev;
    float pitch_prev_frac;
    float meas_freq_hz;
    uint32_t pitch_period_cnt;
    uint8_t pitch_armed;

    /* PRNG + anti-denormal toggle */
    uint32_t rng_state;
    float denorm_sign;

    AeroTelemetry telemetry;
} AeroVoice;

void aero_params_default(AeroParams *p);
void aero_voice_init(AeroVoice *v, float sample_rate_hz);
void aero_voice_reset(AeroVoice *v);
void aero_voice_snap_smoothed(AeroVoice *v);

/* Control-rate 2-port physical target solver */
void aero_voice_compute_targets(const AeroParams *p, float fs_os, AeroTargets *out_targets);

/* Control-rate: how far the opening moves the carved body's fundamental from its reference (1.0 at the reference) */
float aero_fingering_ratio(const AeroParams *p, float fs_os);

/* Control-rate update */
void aero_voice_set_params(AeroVoice *v, const AeroParams *p);

/* Fast audio-ISR breath-only update (<1 us, zero libm calls) */
void aero_voice_update_breath_fast(AeroVoice *v, float breath_pa);

/* Real-time audio callback (outputs float in [-1, 1]) */
void aero_voice_process_block_f32(AeroVoice *v, float *out_mono, size_t num_frames);

/* Real-time audio callback directly to interleaved stereo int16 */
void aero_voice_process_block_i16_stereo(AeroVoice *v, int16_t *out_lr, size_t num_frames);

void aero_voice_get_telemetry(const AeroVoice *v, AeroTelemetry *out);

#ifdef __cplusplus
}
#endif

#endif /* AEROPHONE_DSP_H */
