/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared synth types, presets, runtime state & UI/math helpers for AeroFM-1. */
#ifndef AERO_TYPES_H
#define AERO_TYPES_H

/* ---- MIDI note frequencies (MIDI 0..127, A4 = 440 Hz, stored in XIP flash) */
static const float MIDI_FREQ_HZ[128] = {
    8.175799f, 8.661957f, 9.177024f, 9.722718f, 10.300861f, 10.913382f, 11.562326f, 12.249857f,
    12.978272f, 13.750000f, 14.567618f, 15.433853f, 16.351598f, 17.323914f, 18.354048f, 19.445436f,
    20.601722f, 21.826764f, 23.124651f, 24.499715f, 25.956544f, 27.500000f, 29.135235f, 30.867706f,
    32.703196f, 34.647829f, 36.708096f, 38.890873f, 41.203445f, 43.653529f, 46.249303f, 48.999429f,
    51.913087f, 55.000000f, 58.270470f, 61.735413f, 65.406391f, 69.295658f, 73.416192f, 77.781746f,
    82.406889f, 87.307058f, 92.498606f, 97.998859f, 103.826174f, 110.000000f, 116.540940f, 123.470825f,
    130.812783f, 138.591315f, 146.832384f, 155.563492f, 164.813778f, 174.614116f, 184.997211f, 195.997718f,
    207.652349f, 220.000000f, 233.081881f, 246.941651f, 261.625565f, 277.182631f, 293.664768f, 311.126984f,
    329.627557f, 349.228231f, 369.994423f, 391.995436f, 415.304698f, 440.000000f, 466.163762f, 493.883301f,
    523.251131f, 554.365262f, 587.329536f, 622.253967f, 659.255114f, 698.456463f, 739.988845f, 783.990872f,
    830.609395f, 880.000000f, 932.327523f, 987.766603f, 1046.502261f, 1108.730524f, 1174.659072f, 1244.507935f,
    1318.510228f, 1396.912926f, 1479.977691f, 1567.981744f, 1661.218790f, 1760.000000f, 1864.655046f, 1975.533205f,
    2093.004522f, 2217.461048f, 2349.318143f, 2489.015870f, 2637.020455f, 2793.825851f, 2959.955382f, 3135.963488f,
    3322.437581f, 3520.000000f, 3729.310092f, 3951.066410f, 4186.009045f, 4434.922096f, 4698.636287f, 4978.031740f,
    5274.040911f, 5587.651703f, 5919.910763f, 6271.926976f, 6644.875161f, 7040.000000f, 7458.620184f, 7902.132820f,
    8372.018090f, 8869.844191f, 9397.272573f, 9956.063479f, 10548.081821f, 11175.303406f, 11839.821527f, 12543.853951f
};

/* ---- Dual DSP instances in internal SRAM (.pool on target) for True 2-Voice Duophony */
#define NVOICES 2u
#ifdef DINGHY_HOST
static AeroVoice voices[NVOICES];
#else
static AeroVoice voices[NVOICES] __attribute__((section(".pool")));
#endif

static volatile uint32_t last_audio_us;
static volatile int32_t cur_vol_q15 = 32767;
static volatile uint8_t audio_ready;
static volatile uint8_t flash_mute_req;
static volatile uint8_t flash_muted_halves;
static int32_t flash_fade_q15 = 32768;
static volatile uint32_t click_left;
static volatile uint32_t click_inc;
static uint32_t click_ph;
static uint8_t preset_pending = 0xFFu;
static volatile uint8_t ui_geom_dirty = 0x03u;
static uint8_t midi_grv_dirty;

/* ---- Presets & Dual Modulation Routing */
enum { LFO_SINE = 0, LFO_TRI = 1, LFO_SAW = 2, LFO_SQR = 3, LFO_RND = 4, NLFO_SHAPE = 5 };

enum {
    MOD_DEST_OFF      = 0,
    MOD_DEST_PRESSURE = 1,
    MOD_DEST_OPENING  = 2,
    MOD_DEST_WINDOW   = 3,
    MOD_DEST_BORE_D   = 4,
    MOD_DEST_VOICING  = 5,
    MOD_DEST_PITCH    = 6,
    MOD_DEST_FORMANT  = 7,
    MOD_DEST_BODY_Q   = 8,
    MOD_DEST_BODY_MIX = 9,
    MOD_DEST_WALL_THK = 10,
    MOD_DEST_MIC_POS  = 11,
    MOD_DEST_TURB     = 12,
    MOD_DEST_FLUE     = 13,
    MOD_DEST_VORTEX   = 14,
    MOD_DEST_KH_GAIN  = 15,
    MOD_DEST_DAMPING  = 16,
    MOD_DEST_JET_CONV = 17,
    MOD_DEST_LFO_FREQ = 18,
    MOD_DEST_LFO_DPTH = 19,
    MOD_DEST_LFO_WAVE = 20,
    MOD_DEST_TAPER    = 21,
    MOD_DEST_TONEHOLE = 22,
    MOD_DEST_EMBOUCH  = 23,
    MOD_DEST_COUNT    = 24
};

static const char *const MOD_DEST_NAMES[MOD_DEST_COUNT] = {
    "OFF",      "PRESSURE", "OPENING",  "WINDOW",   "BORE D",   "VOICING",
    "PITCH",    "FORMANT",  "RING / Q", "BODY MIX", "WALL THK", "MIC POS",
    "TURBUL",   "FLUE SLT", "VORTEX",   "KH GAIN",  "DAMPING",  "JET CONV",
    "LFO FREQ", "LFO DPTH", "LFO WAVE", "TAPER",    "TONEHOLE", "EMBOUCH"
};

static const char *const MAT_NAMES[AERO_MAT_COUNT] = {
    "RIGID", "CLAY", "CERAMIC", "BAMBOO", "BOXWOOD", "GOURD", "BRASS", "SILVER", "GLASS"
};

typedef struct {
    const char *name;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale; /* Strouhal peak breath multiplier [0.00 .. 24.00] */
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint8_t sustain_pct;
    uint16_t release_ms;
    uint8_t legato;
    uint16_t lfo_rate_d10; /* 0.1 Hz units: 52 = 5.2 Hz */
    uint8_t lfo_depth_pct; /* 0..100% pressure LFO depth */
    uint8_t lfo_shape;     /* LFO_SINE .. LFO_RND */
    uint16_t lfo_delay_ms; /* 0..2000 ms pre-vibrato delay */
    uint16_t lfo_atk_ms;   /* 0..2500 ms LFO ADSR attack */
    uint16_t lfo_dec_ms;   /* 5..2500 ms LFO ADSR decay */
    uint8_t lfo_sus_pct;   /* 0..100% LFO ADSR sustain */
    uint16_t lfo_rel_ms;   /* 0..2500 ms LFO ADSR release */
    /* SI Physics extensions (FX / PHYS page) */
    uint16_t turb_pct;     /* 0..300% shear-layer edge turbulence */
    float flue_scale;      /* 0.40..2.20x windway flue slit height */
    float vortex_scale;    /* 0.15..3.00x mouth vortex-shedding loss */
    float kh_gain;         /* 0.35..2.50x Kelvin-Helmholtz instability gain */
    float bore_scale;      /* 0.50..2.60x internal bore radius multiplier */
    float vc_ratio;        /* 0.22..0.58 convective jet speed ratio vc/vj */
    float gas_rho;         /* 0.20..2.40 kg/m^3 gas density */
    float air_temp_c;      /* -10..+50 C gas temperature */
    /* Shell material resonance & formants (EDIT / BODY page) */
    uint8_t body_material; /* AERO_MAT_RIGID .. AERO_MAT_GLASS */
    uint8_t body_mix_pct;  /* 0..150% shell radiation + bore-wall coupling */
    float formant_scale;   /* 0.40..2.50x modal formant frequency shift */
    float body_q_scale;    /* 0.25..3.50x modal Q / ring multiplier */
    /* Bore topology, woodwind tonehole lattice, embouchure/cork & breath warmth (PHYS 3/3) */
    float bore_taper;         /* 0.25..2.20x foot-to-head radius ratio (1.00 = cylinder) */
    uint8_t hole_lattice_pct; /* 0..100% side tonehole + downstream lattice stub */
    uint8_t embouchure_pct;   /* 0..100% rigid fipple -> notched lip -> transverse cork+lip */
    uint8_t breath_warmth_pct;/* 0..100% physiological 34.5C/95%RH breath warm-up drift */
} AeroPreset;

#define NPRESET     18u
#define PRESET_USER (NPRESET - 1u)

static const char *const PRESET_SHORT[NPRESET] = {
    "OCA", "FLT", "SHA", "WHI", "PAN", "VES", "OVB",
    "REC", "BAN", "QUE", "XIA", "NEY", "XUN", "GEM", "GED", "DIA", "BOT", "USR"
};

static const AeroPreset PRESETS[NPRESET] = {
    {"OCARINA",  0.008f,  5.5f, 0.35f,  0.08f, 5.5f, 0.88f, 1.12f, 20u,  90u, 88u,  75u, 1u, 52u,  0u, LFO_SINE,  40u, 240u, 280u, 85u, 140u,  90u, 1.00f, 1.00f, 1.00f, 1.62f, 0.45f, 1.20f, 20.0f, AERO_MAT_CLAY,    65u, 1.00f, 1.00f, 0.48f,  0u,   0u, 45u},
    {"FLUTE",    0.850f,  7.5f, 0.18f,  0.04f, 2.5f, 0.92f, 1.08f, 28u, 120u, 84u,  95u, 1u, 56u,  0u, LFO_SINE,  50u, 220u, 260u, 82u, 160u, 105u, 1.00f, 0.95f, 1.00f, 0.95f, 0.44f, 1.20f, 20.0f, AERO_MAT_SILVER,  50u, 1.00f, 1.00f, 1.00f, 80u, 100u, 45u},
    {"SHAKU",    0.900f,  9.0f, 0.28f,  0.16f, 6.5f, 0.90f, 1.15f, 45u, 220u, 76u, 140u, 1u, 48u,  0u, LFO_SINE,  90u, 340u, 420u, 75u, 240u, 155u, 1.15f, 1.05f, 1.05f, 1.08f, 0.44f, 1.20f, 20.0f, AERO_MAT_BAMBOO,  75u, 1.00f, 1.05f, 1.24f, 68u,  60u, 45u},
    {"WHISTLE",  0.780f,  4.8f, 0.12f,  0.02f, 2.0f, 0.95f, 1.12f, 10u,  65u, 86u,  60u, 0u, 62u,  0u, LFO_SINE,  20u, 160u, 200u, 85u, 100u,  70u, 0.85f, 0.85f, 1.15f, 0.80f, 0.45f, 1.20f, 20.0f, AERO_MAT_BRASS,   55u, 1.00f, 1.00f, 1.00f, 60u,   0u, 50u},
    {"PANPIPE",  0.000f,  7.0f, 0.22f,  0.05f, 3.5f, 0.90f, 1.05f, 18u, 110u, 82u,  85u, 0u, 50u,  0u, LFO_TRI,   30u, 200u, 240u, 80u, 140u, 125u, 1.05f, 1.00f, 1.00f, 0.85f, 0.44f, 1.20f, 20.0f, AERO_MAT_BAMBOO,  65u, 1.10f, 1.00f, 1.00f,  0u,  50u, 35u},
    {"VESSEL",   0.000f,  6.5f, 0.45f,  0.10f, 7.5f, 0.82f, 1.05f, 55u, 180u, 90u, 150u, 1u, 42u,  0u, LFO_SINE,  70u, 360u, 400u, 88u, 220u,  80u, 1.10f, 1.10f, 1.00f, 1.82f, 0.45f, 1.20f, 20.0f, AERO_MAT_GOURD,   80u, 1.00f, 1.05f, 0.60f,  0u,   0u, 35u},
    {"OVERBLOW", 0.920f,  6.0f, 0.14f,  0.08f, 3.0f, 0.92f, 4.20f, 15u, 160u, 80u,  90u, 0u, 65u,  0u, LFO_SINE,   0u, 130u, 220u, 78u, 140u, 110u, 0.90f, 0.85f, 1.15f, 0.82f, 0.44f, 1.20f, 20.0f, AERO_MAT_SILVER,  45u, 1.05f, 1.10f, 1.00f, 70u,  85u, 40u},
    {"RECORDER", 0.760f,  4.8f, 0.18f,  0.03f, 4.2f, 0.90f, 1.08f, 14u,  95u, 86u,  70u, 0u, 54u,  0u, LFO_SINE,  35u, 200u, 240u, 86u, 120u,  58u, 0.78f, 0.92f, 1.08f, 0.88f, 0.45f, 1.20f, 20.0f, AERO_MAT_BOXWOOD, 65u, 1.00f, 1.00f, 0.74f, 72u,   0u, 45u},
    {"BANSURI",  0.880f,  8.4f, 0.24f,  0.08f, 2.4f, 0.92f, 1.06f, 38u, 180u, 84u, 130u, 1u, 50u,  0u, LFO_SINE,  65u, 280u, 340u, 80u, 200u, 115u, 0.94f, 1.12f, 1.02f, 1.24f, 0.44f, 1.20f, 20.0f, AERO_MAT_BAMBOO,  72u, 0.88f, 1.05f, 1.00f, 78u,  95u, 45u},
    {"QUENA",    0.860f,  6.2f, 0.18f,  0.10f, 3.2f, 0.93f, 1.12f, 16u, 110u, 82u,  80u, 0u, 58u,  0u, LFO_SINE,  25u, 180u, 230u, 80u, 130u, 135u, 0.90f, 0.88f, 1.18f, 0.90f, 0.45f, 1.20f, 20.0f, AERO_MAT_BOXWOOD, 65u, 1.18f, 1.15f, 1.08f, 70u,  55u, 45u},
    {"XIAO",     0.640f,  6.8f, 0.22f,  0.06f, 5.2f, 0.86f, 1.12f, 36u, 190u, 84u, 130u, 1u, 48u,  0u, LFO_SINE,  70u, 290u, 350u, 80u, 210u, 115u, 1.08f, 0.88f, 1.06f, 0.92f, 0.44f, 1.20f, 20.0f, AERO_MAT_BAMBOO,  70u, 0.96f, 1.05f, 0.88f, 65u,  55u, 45u},
    {"NEY",      0.820f,  8.0f, 0.20f,  0.08f, 3.4f, 0.88f, 1.16f, 32u, 180u, 84u, 120u, 1u, 46u,  0u, LFO_SINE,  60u, 260u, 320u, 82u, 190u, 175u, 1.10f, 0.88f, 1.12f, 0.88f, 0.44f, 1.20f, 20.0f, AERO_MAT_BAMBOO,  62u, 1.22f, 1.05f, 1.02f, 65u,  50u, 45u},
    {"XUN",      0.002f,  7.8f, 0.38f,  0.16f, 7.8f, 0.82f, 1.08f, 46u, 200u, 88u, 145u, 1u, 44u,  0u, LFO_SINE,  80u, 340u, 380u, 86u, 220u, 130u, 1.18f, 1.08f, 1.02f, 1.75f, 0.45f, 1.20f, 20.0f, AERO_MAT_CERAMIC, 72u, 0.84f, 1.10f, 0.54f,  0u,  45u, 35u},
    {"GEMSHORN", 0.000f,  5.6f, 0.24f,  0.05f, 5.0f, 0.82f, 1.14f, 22u, 120u, 88u,  95u, 1u, 50u,  0u, LFO_SINE,  45u, 240u, 280u, 86u, 150u,  65u, 1.12f, 0.82f, 1.06f, 1.08f, 0.45f, 1.20f, 20.0f, AERO_MAT_BOXWOOD, 70u, 0.92f, 1.00f, 0.28f,  0u,   0u, 40u},
    {"GEDACKT",  0.000f,  7.4f, 0.25f,  0.14f, 8.0f, 0.88f, 1.08f, 22u,  90u, 92u,  75u, 0u, 48u,  0u, LFO_SINE,  60u, 260u, 260u, 92u, 130u,  80u, 0.94f, 1.05f, 1.06f, 1.05f, 0.45f, 1.20f, 20.0f, AERO_MAT_BOXWOOD, 52u, 0.85f, 0.95f, 1.00f,  0u,   0u,  0u},
    {"DIAPASON", 0.940f,  6.4f, 0.15f,  0.06f, 2.8f, 0.92f, 1.18f, 26u, 110u, 92u,  90u, 0u, 52u,  0u, LFO_SINE,  55u, 240u, 260u, 90u, 150u,  80u, 0.86f, 0.92f, 1.14f, 0.98f, 0.44f, 1.20f, 20.0f, AERO_MAT_SILVER,  60u, 0.95f, 1.20f, 1.00f,  0u,   0u,  0u},
    {"BOTTLE",   0.000f,  9.4f, 0.28f,  0.18f, 4.2f, 0.88f, 1.06f, 40u, 170u, 86u, 135u, 1u, 44u,  0u, LFO_SINE,  65u, 300u, 340u, 84u, 200u, 165u, 0.98f, 1.24f, 1.02f, 2.18f, 0.45f, 1.20f, 20.0f, AERO_MAT_GLASS,   70u, 1.00f, 1.30f, 1.00f,  0u,  65u, 35u},
    {"USER",     0.030f,  6.0f, 0.30f,  0.06f, 4.5f, 0.88f, 1.05f, 25u, 100u, 85u,  80u, 1u, 54u,  0u, LFO_SINE,  35u, 220u, 260u, 85u, 140u, 100u, 1.00f, 1.00f, 1.00f, 1.65f, 0.45f, 1.20f, 20.0f, AERO_MAT_BOXWOOD, 60u, 1.00f, 1.00f, 1.00f,  0u,   0u, 35u},
};

/* ---- Mode & Page Enums */
enum { BREATH_AUTO = 0, BREATH_CC2 = 1, BREATH_FIXED = 2 };
enum { VMODE_DUO = 0, VMODE_LAYER = 1, VMODE_MONO = 2 };
enum { EDIT_BOTH = 0, EDIT_PIPE1 = 1, EDIT_PIPE2 = 2 };
enum { ENV_IDLE = 0, ENV_ATK = 1, ENV_DEC = 2, ENV_SUS = 3, ENV_REL = 4 };
enum { LFO_ENV_IDLE = 0, LFO_ENV_DLY = 1, LFO_ENV_ATK = 2, LFO_ENV_DEC = 3, LFO_ENV_SUS = 4, LFO_ENV_REL = 5 };
enum {
    PAGE_BORE    = 0,
    PAGE_BODY    = 1,
    PAGE_ENV     = 2,
    PAGE_LFO     = 3,
    PAGE_PHYS    = 4,
    PAGE_ARP     = 5,
    PAGE_SEQ     = 6,
    PAGE_GLO     = 7,
    PAGE_SEQ_ACT = 8
};

#include "aero_groove.h"

/* ---- Current Persisted Patch, Settings & Scene Structs */
typedef struct {
    uint8_t preset;
    uint8_t sustain_pct;   /* 0..100% */
    uint8_t legato;        /* 0 = TONGUE (retrig), 1 = SLUR (legato) */
    uint8_t vel_sens;      /* 0..100% velocity -> pressure depth */
    uint8_t lfo_depth_pct; /* 0..100% LFO*ADSR modulation depth */
    uint8_t lfo_shape;     /* LFO_SINE .. LFO_RND */
    uint8_t body_material; /* AERO_MAT_RIGID .. AERO_MAT_GLASS */
    uint8_t body_mix_pct;  /* 0..150% shell radiation + bore-wall coupling */
    int8_t semi_ofs;       /* -24..+24 semitones pipe transposition */
    int8_t cent_ofs;       /* -50..+50 cents fine detune */
    uint16_t attack_ms;    /* 0..2500 ms */
    uint16_t decay_ms;     /* 0..2500 ms */
    uint16_t release_ms;   /* 0..2500 ms */
    uint16_t lfo_rate_d10; /* 1..280 (0.1 .. 28.0 Hz) */
    uint16_t lfo_delay_ms; /* 0..2000 ms pre-envelope delay */
    uint16_t turb_pct;     /* 0..300% */
    uint8_t ref_preset;    /* 0..17 acoustic reference preset for fingering geometry */
    uint8_t lfo_sus_pct;   /* 0..100% LFO ADSR sustain */
    uint16_t lfo_atk_ms;   /* 0..2500 ms LFO ADSR attack */
    uint16_t lfo_dec_ms;   /* 0..2500 ms LFO ADSR decay */
    uint16_t lfo_rel_ms;   /* 0..2500 ms LFO ADSR release */
    uint8_t lfo_dest;         /* MOD_DEST_OFF .. MOD_DEST_EMBOUCH (default MOD_DEST_PRESSURE) */
    uint8_t env_dest;         /* MOD_DEST_OFF .. MOD_DEST_EMBOUCH (default MOD_DEST_OFF) */
    int8_t env_mod_pct;       /* -100 .. +100% direct LFO ADSR modulation amount */
    uint8_t hole_lattice_pct; /* 0..100% side tonehole + downstream lattice stub */
    uint8_t embouchure_pct;   /* 0..100% rigid fipple -> notched lip -> cork+lip */
    uint8_t breath_warmth_pct;/* 0..100% physiological breath warm-up drift */
    uint16_t pad1;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale;
    float flue_scale;
    float vortex_scale;
    float kh_gain;
    float bore_scale;
    float vc_ratio;
    float gas_rho;
    float air_temp_c;
    float formant_scale;
    float body_q_scale;
    float bore_taper;
} AeroPipePatch;

/*
 * WINDOW is shown and edited as a factor of the maker's voicing: window_mm / ref window (x1.00 = as voiced).
 * Both are lengths at A4; the DSP scales them per note (aero_window_scale), so the factor means the same on
 * every key. Stored patches keep their millimetre values, so old saves load unchanged.
 */
#define WINDOW_FACTOR_MIN 0.50f
#define WINDOW_FACTOR_MAX 2.00f
static inline float pipe_ref_window_mm(const AeroPipePatch *pp) {
    uint8_t r = (pp->ref_preset < NPRESET) ? pp->ref_preset : (pp->preset < NPRESET ? pp->preset : 0u);
    return PRESETS[r].window_mm;
}

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;            /* 0 = OMNI, 1..16 */
    uint8_t breath_mode;   /* BREATH_AUTO .. BREATH_FIXED */
    uint8_t vib_pct;       /* 0..100% Mod-wheel pitch vibrato */
    uint8_t voice_mode;    /* VMODE_DUO, VMODE_LAYER, VMODE_MONO */
    uint8_t edit_target;   /* EDIT_BOTH, EDIT_PIPE1, EDIT_PIPE2 */
    uint8_t stereo_pct;    /* 0..150% Spatial TOF + stage stereo width (100% = natural) */
    AeroPipePatch pipe[NVOICES];
    AeroPipePatch user_pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSettings;

#define AERO_SETTINGS_VER 20u
#define AERO_SCENE_VER    6u
#define SCENE_BLOB_MAGIC  0x314E4353u /* "SCN1" */
#define NSCENE_SLOTS      2u

typedef struct {
    uint32_t magic;
    uint8_t ver;
    int8_t oct;
    uint8_t voice_mode;
    uint8_t edit_target;
    AeroPipePatch pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSceneBlob;

_Static_assert(sizeof(AeroSettings) <= SECTOR_MAX, "AeroSettings fits in single 4KB flash sector");
_Static_assert(sizeof(AeroSceneBlob) <= SECTOR_MAX, "AeroSceneBlob fits in single 4KB blob sector");

static AeroSettings set;
static uint8_t scene_used_mask;
static uint8_t pipe_tweaked_mask;

/* ---- Per-Voice Runtime Slot & UI State */
#define KEY0 53u /* FM-1 lowest key = F3 (MIDI 53) */
#define NOTE_STACK_MAX 16u

typedef struct {
    uint8_t note;
    uint8_t eff_note;
    uint8_t vel;
    uint8_t gate;
    uint8_t live_gate;
    uint8_t seq_gate;
    uint8_t hold;
    uint8_t env_stage;      /* ENV_IDLE .. ENV_REL */
    uint8_t lfo_env_stage;  /* LFO_ENV_IDLE .. LFO_ENV_REL */
    uint8_t awake;          /* 1 = waveguide active, 0 = sleeping below -100 dBFS */
    uint8_t quiet_blocks;
    uint8_t snap_silent;    /* 1 = snap silent bore geometry before attack */
    uint8_t prev_ctrl_note;
    uint8_t prev_finger_note;
    uint8_t prev_finger_preset;
    uint8_t prev_lfo_dest;
    uint8_t prev_env_dest;
    uint32_t age;
    uint32_t lfo_rng;
    float env_lvl;          /* Normalized ADSR breath level [0.0 .. 1.0] */
    float env_rel_start;    /* Level at release onset for ADSR UI playhead */
    float env_pa;
    float peak_pa;
    float base_pa;
    float lfo_dly_ms;       /* Elapsed pre-vibrato delay [ms] */
    float lfo_env_lvl;      /* Normalized LFO ADSR level [0.0 .. 1.0] */
    float lfo_rel_start;    /* LFO ADSR level at release onset for UI playhead */
    float lfo_phase;        /* Per-voice pressure LFO phase [0.0 .. 1.0) */
    float lfo_rnd_cur;
    float lfo_rnd_tgt;
    float lfo_val;
    float eff_lfo_depth;
    float lfo_mod_depth;
    float eff_lfo_rate_hz;
    float eff_lfo_shape;
    float sig_lfo;
    float sig_env;
    float sm_sig_lfo;
    float sm_sig_env;
    float dest_ramp_lfo;
    float dest_ramp_env;
    float mod_pitch_semi;
    float prev_geom_lfo;
    float prev_geom_env;
    float eff_drive;
    float finger_ratio;
    float prev_finger_ap;
    AeroParams params;
} AeroSlot;

static AeroSlot vslot[NVOICES];
static uint32_t voice_age_seq;
static uint8_t lead_voice;
static uint8_t note_stack[NOTE_STACK_MAX];
static uint8_t note_vel[NOTE_STACK_MAX];
static uint32_t note_cnt;
static uint8_t drone_hold;
static float cc2_pa;

static uint8_t body_subpage;
static uint8_t lfo_subpage;
static uint8_t phys_subpage;
static uint8_t arp_subpage;
static uint8_t seq_subpage;
static uint8_t glo_subpage;
static uint8_t act_cursor;
static uint8_t act_confirm;
static const char *ui_notice;
static uint32_t ui_notice_until;
static uint8_t idle_ok;

/* ---- Shared Math, Encoder Stepping & Formatting Helpers */
static int is_bad_f32_ui(float x) {
    union { float f; uint32_t u; } bits;
    bits.f = x;
    return (bits.u & 0x7F800000u) == 0x7F800000u;
}

static float clampf_ui(float x, float lo, float hi) {
    if (is_bad_f32_ui(x) || x < lo) return lo;
    return (x > hi) ? hi : x;
}

/* Fast Pade tanh(x) for physics transfer-curve scope */
static float fast_tanh_ui(float x) {
    if (is_bad_f32_ui(x)) return 0.0f;
    if (x > 3.1f) return 1.0f;
    if (x < -3.1f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* Fast IEEE-seeded Newton sqrt (<0.001% error across full float range, UI only) */
static float sqrtf_approx_ui(float x) {
    if (is_bad_f32_ui(x) || x <= 0.0f) return 0.0f;
    union { float f; uint32_t u; } bits;
    bits.f = x;
    bits.u = 0x1FBD1DF5u + (bits.u >> 1);
    float r = bits.f;
    r = 0.5f * (r + x / r);
    r = 0.5f * (r + x / r);
    return r;
}

static uint8_t pipe_edit_mask(void) {
    if (set.edit_target == EDIT_PIPE1) return 0x01u;
    if (set.edit_target == EDIT_PIPE2) return 0x02u;
    return 0x03u;
}

static uint32_t seq_voice_idx(void) {
    return (set.edit_target == EDIT_PIPE2) ? 1u : 0u;
}

static uint8_t pipe_eff_note(uint8_t base_note, int8_t semi_ofs) {
    int32_t rn = (int32_t)base_note + (int32_t)semi_ofs;
    if (rn < 0) rn = 0;
    if (rn > 127) rn = 127;
    return (uint8_t)rn;
}

static uint32_t focus_pipe_idx(void) {
    if (set.edit_target == EDIT_PIPE1) return 0u;
    if (set.edit_target == EDIT_PIPE2) return 1u;
    if (set.voice_mode == VMODE_MONO) return 0u;
    return (lead_voice < NVOICES) ? (uint32_t)lead_voice : 0u;
}

static float step_aperture(float cur, int32_t delta) {
    int32_t m = (int32_t)(clampf_ui(cur, 0.0f, 1.0f) * 1000.0f + 0.5f);
    int32_t dir = (delta >= 0) ? 1 : -1;
    int32_t cnt = (delta >= 0) ? delta : -delta;
    while (cnt-- > 0) {
        int32_t st;
        if (dir > 0) {
            st = (m < 30) ? 2 : (m < 150) ? 5 : 20;
        } else {
            st = (m <= 30) ? 2 : (m <= 150) ? 5 : 20;
        }
        m += dir * st;
        if (m < 0) m = 0;
        if (m > 1000) m = 1000;
    }
    return (float)m * 0.001f;
}

static float step_voicing(float cur, int32_t delta) {
    float c = clampf_ui(cur, -2.50f, 2.50f);
    int32_t m = (int32_t)(c * 100.0f + (c >= 0.0f ? 0.5f : -0.5f));
    int32_t dir = (delta >= 0) ? 1 : -1;
    int32_t cnt = (delta >= 0) ? delta : -delta;
    while (cnt-- > 0) {
        int32_t am = (m >= 0) ? m : -m;
        int32_t moving_out = ((m > 0 && dir > 0) || (m < 0 && dir < 0) || m == 0);
        int32_t st;
        if (moving_out) {
            st = (am < 40) ? 2 : (am < 120) ? 5 : 10;
        } else {
            st = (am <= 40) ? 2 : (am <= 120) ? 5 : 10;
        }
        m += dir * st;
        if (m < -250) m = -250;
        if (m >  250) m =  250;
    }
    return (float)m * 0.01f;
}

static float step_drive_scale(float cur, int32_t delta) {
    int32_t m = (int32_t)(clampf_ui(cur, 0.0f, 24.0f) * 100.0f + 0.5f);
    int32_t dir = (delta >= 0) ? 1 : -1;
    int32_t cnt = (delta >= 0) ? delta : -delta;
    while (cnt-- > 0) {
        int32_t st;
        if (dir > 0) {
            st = (m < 20) ? 1 : (m < 60) ? 2 : (m < 200) ? 5 : (m < 800) ? 25 : 100;
        } else {
            st = (m <= 20) ? 1 : (m <= 60) ? 2 : (m <= 200) ? 5 : (m <= 800) ? 25 : 100;
        }
        m += dir * st;
        if (m < 0) m = 0;
        if (m > 2400) m = 2400;
    }
    return (float)m * 0.01f;
}

static uint16_t step_lfo_rate(uint16_t cur, int32_t delta) {
    int32_t v = (int32_t)cur;
    int32_t dir = (delta >= 0) ? 1 : -1;
    int32_t cnt = (delta >= 0) ? delta : -delta;
    while (cnt-- > 0) {
        int32_t st = (v < 20) ? 1 : (v < 80) ? 2 : (v < 160) ? 5 : 10;
        v += dir * st;
        if (v < 1) v = 1;
        if (v > 280) v = 280;
    }
    return (uint16_t)v;
}

static float eval_lfo_wave(uint8_t shape, float p, float rnd_val) {
    p = p - (float)(int32_t)p;
    if (p < 0.0f) p += 1.0f;
    if (shape == LFO_TRI) {
        if (p < 0.25f) return p * 4.0f;
        if (p < 0.75f) return 2.0f - p * 4.0f;
        return p * 4.0f - 4.0f;
    } else if (shape == LFO_SAW) {
        return 1.0f - 2.0f * p;
    } else if (shape == LFO_SQR) {
        return (p < 0.5f) ? 1.0f : -1.0f;
    } else if (shape == LFO_RND) {
        return rnd_val;
    } else {
        /* Refined parabola sine on [0, 1) -> [-1, +1] (<0.1% error) */
        float s = p * 2.0f;
        float sign = 1.0f;
        if (s >= 1.0f) { s -= 1.0f; sign = -1.0f; }
        float parab = 4.0f * s * (1.0f - s);
        return sign * parab * (0.775f + 0.225f * parab);
    }
}

static float eval_lfo_wave_morph(float shape_pos, float p, float rnd_val) {
    shape_pos = clampf_ui(shape_pos, 0.0f, (float)(NLFO_SHAPE - 1));
    uint8_t s0 = (uint8_t)shape_pos;
    float frac = shape_pos - (float)s0;
    if (frac <= 1.0e-4f || s0 >= (uint8_t)(NLFO_SHAPE - 1)) {
        return eval_lfo_wave(s0, p, rnd_val);
    }
    float w0 = eval_lfo_wave(s0, p, rnd_val);
    float w1 = eval_lfo_wave((uint8_t)(s0 + 1u), p, rnd_val);
    return w0 + frac * (w1 - w0);
}

static float exp2_mod_ui(float x) {
    x = clampf_ui(x, -4.0f, 4.0f);
    int32_t xi = (int32_t)x;
    if (x < (float)xi) xi--;
    float f = x - (float)xi;
    float p = 1.0f + f * (0.69315f + f * (0.24023f + f * 0.06662f));
    if (xi > 0) {
        p *= (float)(1u << (uint32_t)xi);
    } else if (xi < 0) {
        p *= 1.0f / (float)(1u << (uint32_t)(-xi));
    }
    return p;
}

static float eval_lfo_rate_hz(float base_hz, float freq_mod) {
    if (freq_mod == 0.0f) return clampf_ui(base_hz, 0.1f, 28.0f);
    float scaled = base_hz * exp2_mod_ui(2.25f * freq_mod);
    if (freq_mod > 0.0f) scaled += 2.0f * freq_mod * freq_mod;
    return clampf_ui(scaled, 0.1f, 28.0f);
}

static uint16_t step_zero_env_ms(uint16_t cur, int32_t delta, uint16_t hi) {
    int32_t v = (int32_t)cur;
    int32_t dir = (delta >= 0) ? 1 : -1;
    int32_t cnt = (delta >= 0) ? delta : -delta;
    while (cnt-- > 0) {
        int32_t st;
        if (dir > 0) {
            st = (v < 6) ? 1 : (v < 30) ? 2 : (v < 120) ? 5 : (v < 400) ? 15 : 50;
        } else {
            st = (v <= 6) ? 1 : (v <= 30) ? 2 : (v <= 120) ? 5 : (v <= 400) ? 15 : 50;
        }
        v += dir * st;
        if (v < 0) v = 0;
        if (v > (int32_t)hi) v = (int32_t)hi;
    }
    return (uint16_t)v;
}

static void fmt_note_name(char *out, uint8_t note) {
    static const char *const NM[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int oct = (int)(note / 12u) - 1;
    const char *s = NM[note % 12u];
    uint32_t k = 0;
    while (s[k]) { out[k] = s[k]; k++; }
    if (oct < 0) { out[k++] = '-'; oct = -oct; }
    out[k++] = (char)('0' + oct);
    out[k] = 0;
}

static void fmt_f2(char *out, float v, int decimals, const char *suffix) {
    char tmp[16];
    float scale = 1.0f;
    for (int i = 0; i < decimals; i++) scale *= 10.0f;
    int32_t iv = (int32_t)(v * scale + (v >= 0.0f ? 0.5f : -0.5f));
    fmt_fix(tmp, iv, decimals);
    if (tmp[0] == '.') {
        out[0] = '0';
        str_cpy(out + 1, tmp, 15u);
    } else if (tmp[0] == '-' && tmp[1] == '.') {
        out[0] = '-';
        out[1] = '0';
        str_cpy(out + 2, tmp + 1, 14u);
    } else {
        str_cpy(out, tmp, 16u);
    }
    if (suffix && *suffix) {
        unsigned len = str_len(out);
        if (len < 15u) str_cpy(out + len, suffix, 16u - len);
    }
}

static void fmt_signed_unit(char *out, int32_t val, const char *unit) {
    if (val > 0) {
        out[0] = '+';
        fmt_int(out + 1, val);
    } else {
        fmt_int(out, val);
    }
    str_cpy(out + str_len(out), unit, 16u - str_len(out));
}

static void fmt_lock_val(char *out, uint8_t param, uint8_t val) {
    float u = (float)val * (1.0f / 127.0f);
    if (param == GRV_LOCK_OPENING)       fmt_f2(out, u, (u > 0.0f && u < 0.10f) ? 3 : 2, "");
    else if (param == GRV_LOCK_WINDOW)   fmt_f2(out, WINDOW_FACTOR_MIN + (WINDOW_FACTOR_MAX - WINDOW_FACTOR_MIN) * u, 2, "x");
    else if (param == GRV_LOCK_DAMPING)  fmt_f2(out, u, 2, "");
    else if (param == GRV_LOCK_VOICING)  fmt_f2(out, -2.50f + 5.00f * u, 2, "");
    else if (param == GRV_LOCK_DRIVE)    fmt_f2(out, 12.0f * u * u, 2, "x");
    else if (param == GRV_LOCK_WALL_THK) fmt_f2(out, 2.0f + 10.0f * u, 1, "mm");
    else if (param == GRV_LOCK_TURB) {
        fmt_int(out, (int32_t)(u * 300.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    }
    else if (param == GRV_LOCK_VORTEX)   fmt_f2(out, 0.15f + 2.85f * u, 2, "x");
    else if (param == GRV_LOCK_BORE_D)   fmt_f2(out, 0.50f + 2.10f * u, 2, "x");
    else if (param == GRV_LOCK_FORMANT)  fmt_f2(out, 0.40f + 2.10f * u, 2, "x");
    else if (param == GRV_LOCK_BODY_MIX) {
        fmt_int(out, (int32_t)(u * 150.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    }
    else if (param == GRV_LOCK_TAPER)    fmt_f2(out, 0.25f + 1.95f * u, 2, "x");
    else {
        fmt_int(out, (int32_t)(u * 100.0f + 0.5f));
        str_cpy(out + str_len(out), "%", 16u - str_len(out));
    }
}

#endif /* AERO_TYPES_H */
