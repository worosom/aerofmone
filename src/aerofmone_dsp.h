/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef AEROPHONE_DSP_H
#define AEROPHONE_DSP_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Let host benchmarks detect topological extensions */
#define AERO_HAS_TOPOLOGY   1

/* Native 1x acoustic rate (44.1 / 48 kHz): C^3 Bickley splitter + 2-pole K-H + Foster WDF (-48 dB/oct roll-off) */
#define AERO_OS             1
#define AERO_BORE_SEGS      4u
#define AERO_SEG_BUF_SIZE   128u
#define AERO_SEG_BUF_MASK   (AERO_SEG_BUF_SIZE - 1u)
#define AERO_HALF_BUF_SIZE  (AERO_BORE_SEGS * AERO_SEG_BUF_SIZE)
#define AERO_HALF_BUF_MASK  (AERO_HALF_BUF_SIZE - 1u)
#define AERO_STUB_BUF_SIZE  128u
#define AERO_STUB_BUF_MASK  (AERO_STUB_BUF_SIZE - 1u)
#define AERO_CORK_BUF_SIZE  32u
#define AERO_CORK_BUF_MASK  (AERO_CORK_BUF_SIZE - 1u)
#define AERO_TOF_BUF_SIZE   256u   /* far end's time of flight down to ~62 Hz (64 clamped it below F#3) */
#define AERO_TOF_BUF_MASK   (AERO_TOF_BUF_SIZE - 1u)
#define AERO_JET_BUF_SIZE   1024u
#define AERO_JET_BUF_MASK   (AERO_JET_BUF_SIZE - 1u)
#define AERO_XFADE_SAMPLES  24
#define AERO_BODY_MODES     4

/*
 * Nominal operating point of the jet-drive model: in-tune blowing puts the reduced jet velocity
 * theta = U_B / (W f1) near 4 / gamma (quarter-period jet convection, Auvray et al. JASA 131, 2012),
 * i.e. Strouhal St_W = f W / U_B ~ 0.11. Shared by the solver (lip scaling) and the firmware breath map.
 */
#define AERO_ST_NOM         0.11f

/*
 * Breath ceiling. The jet-drive operating point needs (0.245 / AERO_ST_NOM)^2 ~ 5x the pressure of the
 * earlier flux-source model for the same note, so every pressure range (this ceiling, the firmware's
 * breath-controller and fixed-breath scales) was scaled by that factor to keep the playing feel.
 */
#define AERO_PA_MAX         18000.0f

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
    float window_mm;        /* Voicing window cut-up length W at A4, [1.5, 24.0] mm (K2: shown as x factor of ref_window_mm); scaled per note by aero_window_scale() */
    float breath_pa;        /* Blowing pressure dP in [0.0, AERO_PA_MAX] Pa (in tune near theta = 1 / AERO_ST_NOM) */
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
    float air_temp_c;       /* Ambient gas temperature [-10.0, 50.0] C (20.0 = 343 m/s reference) */
    /* Vibro-acoustic shell material resonance & formants (EDIT / BODY page) */
    uint8_t body_material;  /* AERO_MAT_RIGID .. AERO_MAT_GLASS */
    float formant_scale;    /* Shell formant frequency shift [0.40, 2.50] (1.0 = SI geometry default) */
    float body_q_scale;     /* Shell modal Q / ring multiplier [0.25, 3.50] (1.0 = SI material loss) */
    float body_mix;         /* Shell radiation & bore-wall coupling [0.00, 1.50] (0.0 = rigid air only) */
    /* Bore topology, woodwind tonehole lattice, embouchure/cork & breath thermodynamics (PHYS 3/3) */
    float bore_taper;       /* Foot-to-head radius ratio r_L / r_0 in [0.25, 2.20] (0 or 1.0 = cylinder) */
    float hole_lattice;     /* 0.0 = end/vessel port, 1.0 = side tonehole + downstream lattice stub */
    float embouchure;       /* 0.0 = rigid fipple, 0.5 = notched lip, 1.0 = lip + headjoint cork */
    float breath_warmth;    /* 0.0 = isothermal air_temp_c, 1.0 = physiological 34.5C/95%RH drift */
    float neck_ratio;       /* Optional explicit vessel neck constriction (0 = auto) */
    /*
     * Carved body reference geometry:
     * When ref_window_mm > 0.5f, the bore length cav_l is carved once for (target_freq_hz,
     * ref_aperture, ref_window_mm, ref_wall_mm, ref_bore_scale, ref_taper, ref_lattice,
     * ref_embouchure) at 20 C air, and NEVER secretly re-carved when live knobs move!
     */
    float ref_aperture;
    float ref_window_mm;
    float ref_wall_mm;
    float ref_bore_scale;
    float ref_offset;
    float ref_taper;
    float ref_lattice;
    float ref_embouchure;
    float ref_vortex;       /* the maker's hole edge loss (preset VORTEX): voices open holes at playing level (0 = use vortex_scale) */
} AeroParams;

/* Control-rate precomputed 2-port + multi-section SI acoustic coefficients */
typedef struct {
    float oneway_delay_os;  /* Total 1-way bore propagation delay (x=0 <-> x=L) in samples at fs_os (= fs: AERO_OS = 1) */
    float z_c;              /* Headjoint characteristic impedance rho*c/S_0 (Pa*s/m^3) */
    float z_c_foot;         /* Foot/end characteristic impedance rho*c/S_L (Pa*s/m^3) */
    float s_w;              /* Voicing window open area bw * W (m^2) */
    float s_op;             /* Far-end / tonehole open area alpha_op * S_L (m^2) */
    float s_j;              /* Windway jet exit area b_jet * h_slit (m^2) */
    float kh_gain_sc;       /* User K-H instability multiplier */
    float dipole_k;         /* Verge mouth vortex-dipole pressure factor */
    float kh_c;             /* Primary K-H neutral-wavenumber LPF coeff (jet-scaled) */
    float kh_c2;            /* Secondary K-H roll-off pole coeff */
    float kh_delay_os;      /* Combined phase lag of 2-pole K-H receptivity at f_res (samples at fs_os) */
    /* Port 1 (x = 0): Inner neck + Foster (M_rad || R_inf) radiation + grazing/asymmetric vortex WDF */
    float g_in_w;           /* Pre-warped WDF inner collar/Karal conductance */
    float r_th_w;           /* Foster parallel (G_rad_w || R_inf_w) Thevenin resistance */
    float alpha_rad_w;      /* Foster state feedback R_inf_w / (G_rad_w + R_inf_w) in (0, 1) */
    float r_lin_w;          /* Window viscous series resistance */
    float r_graz_k;         /* Howe-Hirschberg grazing-flow resistance factor (rho * Sj / Sw^2) */
    float k_vort_w;         /* Outflow labium vortex-shedding coeff */
    float k_vort_w_in;      /* Inflow labium vortex-shedding coeff (vena-contracta asymmetry) */
    float rad_port_w;       /* Exact far-field 1/r scale for Port 1 Foster v_rad */
    /* Port 2 (x = L): Normalized WDF tonehole/end port + Foster (M_rad || R_inf) radiation */
    float eta_op;           /* Inverse port conductance 1 / (G_in_op + R_th_op) (0.0 when closed!) */
    float theta_in_op;      /* Normalized inner inductor share eta_op * G_in_op in [0, 1] */
    float theta_th_op;      /* Normalized Foster radiation share eta_op * R_th_op in [0, 1] */
    float alpha_rad_op;     /* Foster state feedback R_inf_op / (G_rad_op + R_inf_op) in (0, 1) */
    float a1_op;            /* 1 + eta_op * (Z_eff_L + R_visc_op) (>= 1 even when closed) */
    float kap_op;           /* eta_op * K_vort_op (bounded quadratic loss factor) */
    float rad_port_op;      /* Exact far-field 1/r scale for Port 2 Foster radiation */
    /* Unsteady windway fluid mechanics & closed-cavity zero-DC-flow self-centering */
    float flue_len_m;       /* Effective windway channel length (m) */
    float flue_visc_k;      /* Plane-Poiseuille viscous coefficient 12 * rho * nu * L_flue */
    float back_p_gain;      /* Mouth acoustic pressure -> flue exit back-pressure coupling */
    float cav_dc_alpha;     /* Cavity static pressure charging rate d(p_dc) / Q_net */
    float cav_dc_leak;      /* Open-port DC relief decay per 1x sample in [0, 1) */
    float cav_bias_scale;   /* Static cavity pressure -> outward jet deflection scale */
    float p_nom_pa;         /* Nominal Strouhal blowing pressure for lip-aperture scaling */
    /* 4-section tapered/stepped bore, tonehole lattice stub & headjoint cork cavity */
    float kl_r[3];          /* Internal passive Kelly-Lochbaum reflection coeffs in (-0.92, +0.92) */
    uint8_t seg_equal;      /* 1 = stepped (tapered/necked) bore: every section gets the same fractional delay */
    float bore_taper;       /* Active r_L / r_0 taper ratio */
    float hole_lattice;     /* Active [0..1] tonehole shunt topology */
    float embouchure;       /* Active [0..1] fipple -> lip + cork topology */
    float breath_warmth;    /* Active [0..1] physiological breath warm-up amount */
    float stub_delay_os;    /* Downstream open-hole lattice 1-way delay (samples at fs_os, 0 if end-port) */
    float stub_refl;        /* Downstream foot open-end reflection factor */
    float fc_cutoff_hz;     /* Solved Benade open-tonehole cutoff frequency (Hz, 0 if vessel) */
    float cork_delay_os;    /* Upstream headjoint cork 2-way delay (samples at fs_os, 0 if fipple) */
    float cork_coup;        /* Cork cavity shunt coupling coefficient */
    float cork_len_mm;      /* Physical cork distance from embouchure center (mm) */
    /* 2-pole diffusive Kirchhoff boundary-layer loss & phase-velocity dispersion */
    float shelf_g0;
    float shelf_ginf;
    float shelf_c;
    float disp_c2;          /* Second diffusive Kirchhoff pole coeff */
    float disp_g2;          /* Second diffusive Kirchhoff pole depth */
    /* Curle aeroacoustic dipole turbulence & inter-port time-of-flight stereo radiation */
    float turb_c;
    float turb_gain;
    float rad_scale;
    float bore_pa_sc;
    float tof_delay_1x;     /* Acoustic time-of-flight (L * cos(theta) / c) in 1x samples */
    float stereo_sep;       /* Physical headjoint-to-foot stereo separation [0..0.35] */
    float cav_vol_m3;       /* Physical internal bore air volume V_cav (m^3) */
    float air_temp_c;       /* Ambient air temperature (C) */
    float gas_rho;          /* Ambient gas density (kg/m^3) */
    float window_m;
    float b_w_m;
    float b_jet_m;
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
    /* 4-mode TPT SVF shell formant bank & SI shunt bore-wall admittance (at 1x rate fs) */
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
    float v_j_ms;           /* Current unsteady windway jet velocity (m/s) */
    float strouhal_target;  /* Active f_res * W / v_j (first register ~0.06..0.17, in tune near AERO_ST_NOM) */
    float jet_delay_ms;     /* Effective jet transit lag across window (ms) */
    float cav_len_mm;       /* Carved physical cavity/bore length (mm) */
    float rms;              /* Block output RMS */
    float meas_freq_hz;     /* Real-time measured acoustic oscillation frequency (Hz, 0 if silent) */
    float f_passive_hz;     /* Solved passive resonator fundamental for current holes/window (Hz) */
    float bore_diam_mm;     /* Solved headjoint internal bore diameter (mm) */
    float flue_h_mm;        /* Solved effective windway/lip slit height (mm) */
    float z_c_mpa;          /* Characteristic bore impedance Z_c (MPa*s/m^3) */
    float c_sound_ms;       /* Active warmed speed of sound c(T, RH) (m/s) */
    float reynolds;         /* Jet Reynolds number Re = vj * h_slit / nu */
    float eta_disp;         /* Normalized jet-to-labium deflection eta_norm for physics scope */
    float fc_cutoff_hz;     /* Benade open-tonehole lattice cutoff frequency (Hz, 0 if end/vessel) */
    float cork_len_mm;      /* Headjoint cork cavity distance (mm, 0 if fipple) */
    float cav_bias_pa;      /* Closed-cavity static self-centering pressure p_cav_dc (Pa) */
    float eff_temp_c;       /* Active bore gas temperature including breath warmth (C) */
    float bore_taper;       /* Active foot/head radius taper ratio */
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

    /* Smoothed per-1x-sample parameters */
    float sm_oneway_delay;
    float sm_z_c;
    float sm_z_c_foot;
    float sm_s_w;
    float sm_s_j;
    float sm_dipole_k;
    float sm_kh_c;
    float sm_kh_c2;
    float sm_kh_delay_os;
    float sm_g_in_w;
    float sm_r_th_w;
    float sm_alpha_rad_w;
    float sm_r_lin_w;
    float sm_r_graz_k;
    float sm_k_vort_w;
    float sm_k_vort_w_in;
    float sm_rad_port_w;
    float sm_eta_op;
    float sm_theta_in_op;
    float sm_theta_th_op;
    float sm_alpha_rad_op;
    float sm_a1_op;
    float sm_kap_op;
    float sm_rad_port_op;
    float sm_kl_r[3];
    float sm_shelf_g0;
    float sm_shelf_ginf;
    float sm_shelf_c;
    float sm_disp_c2;
    float sm_disp_g2;
    float sm_turb_c;
    float sm_stub_delay;
    float sm_tof_delay;
    float sm_bore_pa_sc;
    float sm_breath_pa;
    float sm_window_m;
    float sm_labium_offset;
    float sm_rad_mix;

    /* 4-section bore delay lines + downstream tonehole lattice stub + upstream cork cavity */
    float seg_fwd[AERO_BORE_SEGS][AERO_SEG_BUF_SIZE];
    float seg_rev[AERO_BORE_SEGS][AERO_SEG_BUF_SIZE];
    float stub_fwd[AERO_STUB_BUF_SIZE];
    float stub_rev[AERO_STUB_BUF_SIZE];
    float cork_buf[AERO_CORK_BUF_SIZE];
    float tof_buf[AERO_TOF_BUF_SIZE];
    uint32_t cav_wr;
    uint32_t stub_wr;
    uint32_t cork_wr;
    uint32_t tof_wr;

    int32_t seg_tap_a[AERO_BORE_SEGS];
    int32_t seg_tap_b[AERO_BORE_SEGS];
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
    /* Equal-section mode (stepped bores): Thiran states of sections 0..2 (section 3 uses *_thiran_a*),
     * and the old path's stateless linear-interpolation read during a re-split crossfade. */
    float seg_ap[12];       /* [0..2] fwd x, [3..5] fwd y, [6..8] rev x, [9..11] rev y (sections 0..2) */
    int32_t bore_kb;        /* Old-path integer read offset (equal mode) */
    float bore_fbf;         /* Old-path linear-interpolation fraction (equal mode) */
    uint8_t seg_equal_a;    /* Split mode of the current taps */
    uint8_t seg_equal_b;    /* Split mode of the crossfade's old taps */

    /* Jet convective delay line */
    float jet_buf[AERO_JET_BUF_SIZE];
    uint32_t jet_wr;

    /* Unsteady windway, Foster WDF radiation, closed-cavity DC bias & boundary states */
    float v_j_state;
    float mouth_p_state;
    float cav_p_dc;
    float bore_temp_c;
    float wdf_s_w;
    float wdf_s_rad_w;
    float wdf_s_op;         /* far-end inertance state, in pascals like wdf_s_w (it used to be stored / g_tot) */
    float wdf_s_rad_op;
    float stub_lp;
    float cork_lp;
    float shelf_fwd_lp;
    float shelf_rev_lp;
    float disp_rev_lp2;
    float dc_prev_x;
    float dc_prev_y;
    float kh_lp;
    float kh_lp2;
    float kh_lp3;           /* 4-pole jet receptivity: stages 3..4 repeat the corners of 1..2 */
    float kh_lp4;
    float turb_lp1;
    float turb_lp2;
    float out_dc_lx;
    float out_dc_ly;
    float out_dc_rx;
    float out_dc_ry;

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

    float jet_split_prev;   /* previous jet flux split: the jet-drive source is d/dt of the flux into the pipe */
    float jet_gain_prev;    /* jet parameters at the end of the last sub-block: ramped, never stepped, because */
    float jet_y0_prev;      /* the d/dt source turns any step in the deflection into an impulse */
    float jet_seed_prev;
    float jet_pdrive_prev;
    float trans_damp_prev;  /* wave damping at the end of the last sub-block (1 when idle): ramped, not stepped */
    float jet_ponset_prev;
    float jet_dly_prev;     /* convection delay (samples) the last sub-block ended on: read on a per-sample ramp */
    float jet_spr_prev;     /* ... and the half-width of its spread */
    float jet_msq;          /* mean square of the filtered window velocity at the labium over the last sub-block */
    float jet_amp2;         /* ... and its squared amplitude, smoothed over about one period: jet-wave saturation */
    float sm_h_slit;        /* flue height, smoothed with the window so the cut-up ratio W/h holds through a glide */
    /* Port coefficients the last sub-block ended on (0 = none yet): each is ramped per sample to its next value */
    float ramp_inv_a_w, ramp_kv4n_out, ramp_kv4n_in;
    float ramp_inv_a1_op, ramp_kap4n_op, ramp_foot_rad;
    float ramp_stub_dly, ramp_cork_dly, ramp_tof;

    AeroTelemetry telemetry;
} AeroVoice;

void aero_params_default(AeroParams *p);

/*
 * Window-length family scaling: window_mm / ref_window_mm are the lengths at A4 (440 Hz); the instrument carved
 * for a note uses W * r_base(f) / r_base(A4), the carved bore's own radius law (f^-0.75 with its clamps), so one
 * preset behaves like a consistently voiced family. With W fixed across five octaves the jet-drive loop gain fell ~10x from C6 to C3
 * (middle-C attacks of ~200 ms); see AERO_FAMILY_EXP in aero_dsp_solver.c. The UI shows window_mm / ref_window_mm as a factor (x1.00 = maker's voicing).
 */
float aero_window_scale(float f_note_hz);
void aero_voice_init(AeroVoice *v, float sample_rate_hz);
void aero_voice_reset(AeroVoice *v);
void aero_voice_snap_smoothed(AeroVoice *v);

/* Control-rate multi-section + Foster WDF physical target solver */
void aero_voice_compute_targets(const AeroParams *p, float fs_os, AeroTargets *out_targets);

/* Control-rate: how far the opening moves the carved body's fundamental from its reference (1.0 at the reference) */
float aero_fingering_ratio(const AeroParams *p, float fs_os);

/* Control-rate update */
void aero_voice_set_params(AeroVoice *v, const AeroParams *p);

/* Fast audio-ISR breath-only update (<1 us, zero libm calls) */
void aero_voice_update_breath_fast(AeroVoice *v, float breath_pa);

/* Real-time audio callback (outputs mono float in [-1, 1]) */
void aero_voice_process_block_f32(AeroVoice *v, float *out_mono, size_t num_frames);

/* Real-time stereo spatial audio callback (separate L & R float buffers in [-1, 1]) */
void aero_voice_process_block_stereo_f32(AeroVoice *v, float *out_l, float *out_r, size_t num_frames);

/* Real-time audio callback directly to interleaved stereo int16 */
void aero_voice_process_block_i16_stereo(AeroVoice *v, int16_t *out_lr, size_t num_frames);

void aero_voice_get_telemetry(const AeroVoice *v, AeroTelemetry *out);

#ifdef __cplusplus
}
#endif

#endif /* AEROPHONE_DSP_H */
