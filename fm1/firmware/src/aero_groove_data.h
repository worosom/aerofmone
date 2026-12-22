/* SPDX-License-Identifier: GPL-3.0-only */
/* Groove data structures, preprogrammed patterns, defaults & validation for AeroFM-1. */
#ifndef AERO_GROOVE_DATA_H
#define AERO_GROOVE_DATA_H

#include <stdint.h>

#define GRV_VOICES  2u
#define GRV_STEPS   128u
#define GRV_LOCKS   16u
#define GRV_PERIOD  (FS * 60u) /* 44100 * 60 = 2,646,000 (fits cleanly in uint32_t) */

enum {
    GRV_CLK_AUTO = 0,
    GRV_CLK_INT  = 1,
    GRV_CLK_MIDI = 2
};

enum {
    GRV_CLK_WAIT   = 0,
    GRV_CLK_LOCKED = 1,
    GRV_CLK_LOST   = 2
};

enum {
    GRV_LOCK_OPENING  = 0,
    GRV_LOCK_WINDOW   = 1,
    GRV_LOCK_DAMPING  = 2,
    GRV_LOCK_VOICING  = 3,
    GRV_LOCK_DRIVE    = 4,
    GRV_LOCK_WALL_THK = 5,
    GRV_LOCK_MIC_POS  = 6,
    GRV_LOCK_TURB     = 7,
    GRV_LOCK_VORTEX   = 8,
    GRV_LOCK_BORE_D   = 9,
    GRV_LOCK_FORMANT  = 10,
    GRV_LOCK_BODY_MIX = 11,
    GRV_LOCK_TAPER    = 12,
    GRV_LOCK_TONEHOLE = 13,
    GRV_LOCK_EMBOUCH  = 14,
    GRV_LOCK_COUNT    = 15
};

enum {
    GRV_ACT_SAVE_SCENE_A = 0,
    GRV_ACT_LOAD_SCENE_A = 1,
    GRV_ACT_SAVE_SCENE_B = 2,
    GRV_ACT_LOAD_SCENE_B = 3,
    GRV_ACT_STEP_DETAIL  = 4,
    GRV_ACT_RHYTHM_REC   = 5,
    GRV_ACT_PARAM_LOCKS  = 6,
    GRV_ACT_COPY_STEP    = 7,
    GRV_ACT_COPY_PAGE    = 8,
    GRV_ACT_COPY_ALL     = 9,
    GRV_ACT_PASTE_STEP   = 10,
    GRV_ACT_PASTE_PAGE   = 11,
    GRV_ACT_PASTE_ALL    = 12,
    GRV_ACT_CLEAR_STEP   = 13,
    GRV_ACT_CLEAR_PAGE   = 14,
    GRV_ACT_CLEAR_ALL    = 15,
    GRV_ACT_REPEAT_32    = 16,
    GRV_ACT_REPEAT_48    = 17,
    GRV_ACT_REPEAT_64    = 18,
    GRV_ACT_REPEAT_128   = 19,
    GRV_ACT_LOAD_LAMOUR  = 20,
    GRV_ACT_LOAD_HOOK    = 21,
    GRV_ACT_STOP_REWIND  = 22,
    GRV_ACT_COUNT        = 23
};

/* Melodic step cell (4 bytes):
 *   flags bits 0..3: gate (0 = default 50%, 1..14 = 6..88%, 15 = 100% full step)
 *   flags bits 4..6: probability (0 = always 100%, 1..7 = 1/8 .. 7/8)
 *   flags bit  7   : tie (1 = hold breath gate into next step)
 */
typedef struct {
    uint8_t note;
    uint8_t velocity;
    uint8_t flags;
    uint8_t pad;
} AeroStep;

typedef struct {
    uint8_t step;  /* 0..127, or 0xFF = unused */
    uint8_t param; /* 0 .. GRV_LOCK_COUNT - 1 */
    uint8_t value; /* 0..127 */
    uint8_t voice; /* 0 = BOTH pipes, 1 = PIPE 1 only, 2 = PIPE 2 only */
} AeroParamLock;

/* Legacy v7..v11 single-track Groove store preserved for seamless Flash migration */
typedef struct {
    AeroStep steps[GRV_STEPS];
    AeroParamLock locks[GRV_LOCKS];
    uint16_t tempo;
    uint8_t seq_len;
    uint8_t seq_swing;
    uint8_t metronome;
    uint8_t count_in;
    uint8_t clock_mode;
    uint8_t seq_midi_out;
    uint8_t arp[2];
    uint8_t pad[2];
} AeroGrooveStoreV11;

/* Persisted ARP + Dual-Voice SEQ state inside AeroSettings (v12+) */
typedef struct {
    AeroStep steps[GRV_VOICES][GRV_STEPS];
    AeroParamLock locks[GRV_LOCKS];
    uint16_t tempo;       /* 30..300 BPM (default 150) */
    uint8_t seq_len;      /* 16..128 (multiple of 16) */
    uint8_t seq_swing;    /* 0..50 (%) */
    uint8_t metronome;    /* 0=OFF, 1=REC, 2=ON */
    uint8_t count_in;     /* 0=OFF, 1=1 BAR */
    uint8_t clock_mode;   /* GRV_CLK_AUTO, GRV_CLK_INT, GRV_CLK_MIDI */
    uint8_t seq_midi_out; /* 0=OFF, 1=ON */
    /* Packed fm1_open arp[2]:
     *   arp[0]: bits 0..1 rate, bits 2..3 mode, bits 4..5 octaves, bits 6..7 gate
     *   arp[1]: bits 0..5 swing (0..50), bit 6 hold, bit 7 enabled
     */
    uint8_t arp[2];
    uint8_t pad[2];
} AeroGrooveStore;

/* FM-1 16 white keys (key indices 0..26 -> F3..G5 white keys), straight from fm1_open */
static const uint8_t GRV_WHITE_KEYS[16] = {
    0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26
};

/* Provided by aero_synth.h */
static void aero_synth_note_on(uint8_t note, uint8_t vel, uint8_t force_slur);
static void aero_synth_note_off(uint8_t note);
static void aero_synth_all_off(void);
static void aero_seq_voice_on(uint8_t voice, uint8_t note, uint8_t vel, uint8_t force_slur);
static void aero_seq_voice_off(uint8_t voice);
static void aero_midi_note_out(uint8_t on, uint8_t note, uint8_t vel);
static void aero_trigger_click(uint8_t accent);

/* ---- Real-time MIDI clock / transport ring (written by MIDI_RT_HOOK, read by control loop) */
static volatile uint32_t grv_audio_frames;
static volatile uint8_t grv_rt_q[64];
static volatile uint32_t grv_rt_w, grv_rt_r;

static void grv_rt_hook(uint32_t st) {
    if (st == 0xF8u || st == 0xFAu || st == 0xFBu || st == 0xFCu) {
        uint32_t w = grv_rt_w;
        if ((uint32_t)(w - grv_rt_r) < 64u) {
            grv_rt_q[w & 63u] = (uint8_t)st;
            grv_rt_w = w + 1u;
        }
    }
}

/* ---- Runtime ARP + SEQ state (RAM) */
static struct {
    uint8_t enabled, note, cur_idx, next, held;
    uint8_t velocity[128];
    uint8_t rate, mode, octaves, gate, started, descending;
    uint8_t swing, hold, odd, latched;
    uint16_t tick;
    uint32_t phase, random;
} grv_arp;

static struct {
    uint32_t phase, age, intervals, random;
    uint32_t gate_lim[GRV_VOICES];
    uint16_t measured_tempo;
    uint8_t playing, first, seen, lost, measured, tick, pulse, countdown;
    uint8_t next_step, cur_step, length;
    uint8_t tied[GRV_VOICES];
    uint8_t seq_note[GRV_VOICES];
} grv_clk;

static struct {
    uint32_t last_ms;
    uint16_t interval[4];
    uint8_t armed, count, next;
} grv_tap;

static struct {
    AeroStep steps[GRV_VOICES][GRV_STEPS];
    AeroParamLock locks[GRV_LOCKS];
    uint8_t vmask; /* 1 = single voice in steps[0], 3 = both voices */
    uint8_t count, ready;
} grv_clip;

static uint8_t grv_live[128];         /* Held live keys/MIDI per note */
static uint8_t grv_sounded[128];      /* Live + ARP pitch ownership state */
static uint32_t grv_rec_held[4];      /* Held notes during step recording */
static uint8_t grv_writing;           /* REC armed */
static uint8_t grv_cursor;            /* Selected step 0..127 */
static uint8_t grv_selected_note[GRV_VOICES] = {67u, 39u};
static uint8_t grv_step_follow = 1u;
static uint8_t grv_lock_param = 0xFFu;
static uint8_t grv_lock_val;
static uint8_t grv_lock_voice;

static uint8_t grv_arp_active(void) {
    return (grv_arp.enabled && (grv_arp.held || (grv_arp.hold && grv_arp.latched))) ? 1u : 0u;
}

static uint8_t grv_using_ext_clock(const AeroGrooveStore *g) {
    if (g->clock_mode == GRV_CLK_INT) return 0u;
    if (g->clock_mode == GRV_CLK_MIDI) return 1u;
    return grv_clk.seen ? 1u : 0u; /* AUTO: follow MIDI clock while active */
}

/* ---- Preprogrammed 2-Voice Duet: Gigi D'Agostino - L'Amour Toujours (150 BPM, Eb/Cm)
 *      Pipe 1 (Track 0): Iconic synth lead hook + Bar 8 soaring C5 sustain
 *      Pipe 2 (Track 1): Pumping Italo-dance offbeat octave bassline (Eb - Gm - Cm - Ab)
 */
typedef struct {
    uint8_t step;
    uint8_t dur;
    uint8_t note;
} AeroLamourLead;

static const AeroLamourLead GRV_LAMOUR_LEAD[] = {
    /* Bar 1 (Eb): G4 .. G4 - G4 - Eb5 */
    {  0u,  2u, 67u}, {  8u,  2u, 67u}, { 12u,  2u, 67u}, { 14u,  2u, 75u},
    /* Bar 2 (Gm): D5 .. D5 - D5 - Eb5 */
    { 16u,  2u, 74u}, { 24u,  2u, 74u}, { 28u,  2u, 74u}, { 30u,  2u, 75u},
    /* Bar 3 (Cm): C5 .. C5 - C5 - Bb4 */
    { 32u,  2u, 72u}, { 40u,  2u, 72u}, { 44u,  2u, 72u}, { 46u,  2u, 70u},
    /* Bar 4 (Ab): C5 - C5 - Bb4 - C5 - Bb4 - C5 - Bb4 (turnaround) */
    { 48u,  2u, 72u}, { 52u,  2u, 72u}, { 54u,  2u, 70u},
    { 56u,  2u, 72u}, { 58u,  2u, 70u}, { 60u,  2u, 72u}, { 62u,  2u, 70u},
    /* Bar 5 (Eb): G4 .. G4 - G4 - Eb5 */
    { 64u,  2u, 67u}, { 72u,  2u, 67u}, { 76u,  2u, 67u}, { 78u,  2u, 75u},
    /* Bar 6 (Gm): D5 .. D5 - D5 - Eb5 */
    { 80u,  2u, 74u}, { 88u,  2u, 74u}, { 92u,  2u, 74u}, { 94u,  2u, 75u},
    /* Bar 7 (Cm): C5 .. C5 - C5 - Bb4 */
    { 96u,  2u, 72u}, {104u,  2u, 72u}, {108u,  2u, 72u}, {110u,  2u, 70u},
    /* Bar 8 (Ab): C5 sustained across all 4 beats over pumping Ab2/Ab3 bass */
    {112u, 16u, 72u},
};

static const uint8_t GRV_LAMOUR_BASS_ROOTS[8] = {
    39u, 43u, 48u, 44u, 39u, 43u, 48u, 44u /* Eb2, G2, C3, Ab2 x2 */
};

/* Bonus solo 8-bar (128-step) sequence from no_type_hook_full_dm.mid (120 BPM, Dm) */
typedef struct {
    uint8_t step;
    uint8_t note;
    uint8_t velocity;
    uint8_t flags;
} AeroHookCell;

static const AeroHookCell GRV_DEFAULT_HOOK[] = {
    /* Bar 1 (steps 0..11): G4, G4..., D4.., D4.., E4.... */
    {  0u,  67u, 100u, 0x0Du},
    {  1u,  67u,  98u, 0x8Fu}, {  2u,  67u,  98u, 0x8Fu}, {  3u,  67u,  98u, 0x0Du},
    {  4u,  62u,  95u, 0x8Fu}, {  5u,  62u,  95u, 0x0Du},
    {  6u,  62u,  95u, 0x8Fu}, {  7u,  62u,  95u, 0x0Du},
    {  8u,  64u, 102u, 0x8Fu}, {  9u,  64u, 102u, 0x8Fu}, { 10u,  64u, 102u, 0x8Fu}, { 11u,  64u, 102u, 0x0Du},
    /* Bar 3 (steps 32..47): F4...., F4, F4..., F4.., F4.., D4.., E4.. */
    { 32u,  65u, 102u, 0x8Fu}, { 33u,  65u, 102u, 0x8Fu}, { 34u,  65u, 102u, 0x8Fu}, { 35u,  65u, 102u, 0x0Du},
    { 36u,  65u,  95u, 0x0Du},
    { 37u,  65u,  98u, 0x8Fu}, { 38u,  65u,  98u, 0x8Fu}, { 39u,  65u,  98u, 0x0Du},
    { 40u,  65u,  95u, 0x8Fu}, { 41u,  65u,  95u, 0x0Du},
    { 42u,  65u,  95u, 0x8Fu}, { 43u,  65u,  95u, 0x0Du},
    { 44u,  62u,  95u, 0x8Fu}, { 45u,  62u,  95u, 0x0Du},
    { 46u,  64u,  98u, 0x8Fu}, { 47u,  64u,  98u, 0x0Du},
    /* Bar 4 (steps 48..59): E4...., E4.., D4.., A3.... */
    { 48u,  64u, 102u, 0x8Fu}, { 49u,  64u, 102u, 0x8Fu}, { 50u,  64u, 102u, 0x8Fu}, { 51u,  64u, 102u, 0x0Du},
    { 52u,  64u,  95u, 0x8Fu}, { 53u,  64u,  95u, 0x0Du},
    { 54u,  62u,  95u, 0x8Fu}, { 55u,  62u,  95u, 0x0Du},
    { 56u,  57u, 102u, 0x8Fu}, { 57u,  57u, 102u, 0x8Fu}, { 58u,  57u, 102u, 0x8Fu}, { 59u,  57u, 102u, 0x0Du},
    /* Bar 5 (steps 64..75): G4, A4..., D4.., D4.., F4.... */
    { 64u,  67u, 100u, 0x0Du},
    { 65u,  69u, 102u, 0x8Fu}, { 66u,  69u, 102u, 0x8Fu}, { 67u,  69u, 102u, 0x0Du},
    { 68u,  62u,  95u, 0x8Fu}, { 69u,  62u,  95u, 0x0Du},
    { 70u,  62u,  95u, 0x8Fu}, { 71u,  62u,  95u, 0x0Du},
    { 72u,  65u, 102u, 0x8Fu}, { 73u,  65u, 102u, 0x8Fu}, { 74u,  65u, 102u, 0x8Fu}, { 75u,  65u, 102u, 0x0Du},
    /* Bar 7 (steps 96..111): E4...., E4.., D4.., F4...., F4.., F4.. */
    { 96u,  64u, 102u, 0x8Fu}, { 97u,  64u, 102u, 0x8Fu}, { 98u,  64u, 102u, 0x8Fu}, { 99u,  64u, 102u, 0x0Du},
    {100u,  64u,  95u, 0x8Fu}, {101u,  64u,  95u, 0x0Du},
    {102u,  62u,  95u, 0x8Fu}, {103u,  62u,  95u, 0x0Du},
    {104u,  65u, 102u, 0x8Fu}, {105u,  65u, 102u, 0x8Fu}, {106u,  65u, 102u, 0x8Fu}, {107u,  65u, 102u, 0x0Du},
    {108u,  65u,  95u, 0x8Fu}, {109u,  65u,  95u, 0x0Du},
    {110u,  65u,  95u, 0x8Fu}, {111u,  65u,  95u, 0x0Du},
    /* Bar 8 (steps 112..123): F4.., F4.., F4.., E4.., A#3.... */
    {112u,  65u,  95u, 0x8Fu}, {113u,  65u,  95u, 0x0Du},
    {114u,  65u,  95u, 0x8Fu}, {115u,  65u,  95u, 0x0Du},
    {116u,  65u,  95u, 0x8Fu}, {117u,  65u,  95u, 0x0Du},
    {118u,  64u,  98u, 0x8Fu}, {119u,  64u,  98u, 0x0Du},
    {120u,  58u, 102u, 0x8Fu}, {121u,  58u, 102u, 0x8Fu}, {122u,  58u, 102u, 0x8Fu}, {123u,  58u, 102u, 0x0Du},
};

static void grv_clear_pattern_data(AeroGrooveStore *g) {
    uint32_t v, i;
    for (v = 0u; v < GRV_VOICES; v++) {
        uint8_t def_n = (v == 0u) ? 67u : 39u;
        for (i = 0u; i < GRV_STEPS; i++) {
            g->steps[v][i].note     = def_n;
            g->steps[v][i].velocity = 0u;
            g->steps[v][i].flags    = 0u;
            g->steps[v][i].pad      = 0u;
        }
    }
    for (i = 0u; i < GRV_LOCKS; i++) {
        g->locks[i].step  = 0xFFu;
        g->locks[i].param = 0u;
        g->locks[i].value = 64u;
        g->locks[i].voice = 0u;
    }
}

static void grv_load_lamour(AeroGrooveStore *g) {
    uint32_t i, d, bar, beat;
    grv_clear_pattern_data(g);

    /* Pipe 1 (Track 0): Gigi D'Agostino - L'Amour Toujours Lead Melody */
    for (i = 0u; i < (uint32_t)(sizeof(GRV_LAMOUR_LEAD) / sizeof(GRV_LAMOUR_LEAD[0])); i++) {
        uint32_t s0  = GRV_LAMOUR_LEAD[i].step;
        uint32_t dur = GRV_LAMOUR_LEAD[i].dur;
        uint8_t  nt  = GRV_LAMOUR_LEAD[i].note;
        for (d = 0u; d < dur && (s0 + d) < GRV_STEPS; d++) {
            g->steps[0][s0 + d].note     = nt;
            g->steps[0][s0 + d].velocity = 114u;
            g->steps[0][s0 + d].flags    = (d + 1u < dur) ? 0x8Fu : 0x0Du;
        }
    }

    /* Pipe 2 (Track 1): Pumping offbeat octave bassline (Eb - Gm - Cm - Ab) */
    for (bar = 0u; bar < 8u; bar++) {
        uint8_t root = GRV_LAMOUR_BASS_ROOTS[bar];
        for (beat = 0u; beat < 4u; beat++) {
            uint32_t s = bar * 16u + beat * 4u;
            g->steps[1][s].note         = root;
            g->steps[1][s].velocity     = 96u;
            g->steps[1][s].flags        = 0x0Bu; /* 69% gate kick-locked root */
            g->steps[1][s + 2u].note     = (uint8_t)(root + 12u);
            g->steps[1][s + 2u].velocity = 102u;
            g->steps[1][s + 2u].flags    = 0x8Fu; /* Tied offbeat octave */
            g->steps[1][s + 3u].note     = (uint8_t)(root + 12u);
            g->steps[1][s + 3u].velocity = 102u;
            g->steps[1][s + 3u].flags    = 0x0Du; /* 81% gate release before beat */
        }
    }

    g->tempo   = 150u;
    g->seq_len = 128u;
    grv_selected_note[0] = 67u;
    grv_selected_note[1] = 39u;
}

static void grv_load_default_hook(AeroGrooveStore *g) {
    uint32_t i;
    grv_clear_pattern_data(g);
    for (i = 0u; i < (uint32_t)(sizeof(GRV_DEFAULT_HOOK) / sizeof(GRV_DEFAULT_HOOK[0])); i++) {
        uint8_t s = GRV_DEFAULT_HOOK[i].step;
        if (s < GRV_STEPS) {
            g->steps[0][s].note     = GRV_DEFAULT_HOOK[i].note;
            g->steps[0][s].velocity = GRV_DEFAULT_HOOK[i].velocity;
            g->steps[0][s].flags    = GRV_DEFAULT_HOOK[i].flags;
        }
    }
    g->tempo   = 120u;
    g->seq_len = 128u;
    grv_selected_note[0] = 67u;
}

/* Detect untouched legacy v7..v11 pattern (empty or factory no_type_hook) for migration */
static uint8_t grv_is_legacy_default_steps(const AeroStep steps11[GRV_STEPS]) {
    uint8_t exp_vel[GRV_STEPS];
    uint8_t exp_note[GRV_STEPS];
    uint32_t i, any_vel = 0u;
    memset(exp_vel, 0, sizeof exp_vel);
    memset(exp_note, 60, sizeof exp_note);
    for (i = 0u; i < GRV_STEPS; i++) {
        if (steps11[i].velocity != 0u) any_vel = 1u;
    }
    if (!any_vel) return 1u;
    for (i = 0u; i < (uint32_t)(sizeof(GRV_DEFAULT_HOOK) / sizeof(GRV_DEFAULT_HOOK[0])); i++) {
        uint8_t s = GRV_DEFAULT_HOOK[i].step;
        exp_note[s] = GRV_DEFAULT_HOOK[i].note;
        exp_vel[s]  = GRV_DEFAULT_HOOK[i].velocity;
    }
    for (i = 0u; i < GRV_STEPS; i++) {
        if (steps11[i].velocity != exp_vel[i]) return 0u;
        if (exp_vel[i] != 0u && steps11[i].note != exp_note[i]) return 0u;
    }
    return 1u;
}

static void grv_defaults(AeroGrooveStore *g) {
    memset(g, 0, sizeof *g);
    grv_load_lamour(g);
    g->seq_swing    = 0u;
    g->metronome    = 1u; /* Click on REC by default */
    g->count_in     = 0u;
    g->clock_mode   = GRV_CLK_AUTO;
    g->seq_midi_out = 1u;
    g->arp[0]       = 2u | (1u << 6); /* 1/16, UP, 1 OCT, 50% gate (fm1_open default) */
    g->arp[1]       = 0u;             /* 0% swing, HOLD off, ARP off */
}

static void grv_store_check(AeroGrooveStore *g) {
    uint32_t v, i;
    if (g->tempo < 30u || g->tempo > 300u) g->tempo = 150u;
    if (g->seq_len < 16u || g->seq_len > GRV_STEPS || (g->seq_len & 15u) != 0u) g->seq_len = GRV_STEPS;
    if (g->seq_swing > 50u) g->seq_swing = 0u;
    if (g->metronome > 2u) g->metronome = 1u;
    if (g->count_in > 1u) g->count_in = 0u;
    if (g->clock_mode > GRV_CLK_MIDI) g->clock_mode = GRV_CLK_AUTO;
    if (g->seq_midi_out > 1u) g->seq_midi_out = 1u;
    if ((g->arp[1] & 63u) > 50u) g->arp[1] &= ~63u;
    for (v = 0u; v < GRV_VOICES; v++) {
        for (i = 0u; i < GRV_STEPS; i++) {
            if (g->steps[v][i].note > 127u) g->steps[v][i].note = 60u;
            if (g->steps[v][i].velocity > 127u) g->steps[v][i].velocity = 100u;
        }
    }
    for (i = 0u; i < GRV_LOCKS; i++) {
        if (g->locks[i].step != 0xFFu &&
            (g->locks[i].step >= GRV_STEPS || g->locks[i].param >= GRV_LOCK_COUNT ||
             g->locks[i].value > 127u || g->locks[i].voice > 2u)) {
            g->locks[i].step = 0xFFu;
        }
    }
}

#endif /* AERO_GROOVE_DATA_H */
