/* SPDX-License-Identifier: GPL-3.0-only */
/* Historical Flash (v4..v16) & Scene (v1..v3) migration for AeroFM-1. */
#ifndef AERO_MIGRATE_H
#define AERO_MIGRATE_H

#include "aero_types.h"

static void load_preset_body_material(AeroPipePatch *pp, uint8_t idx);
static void load_preset_physics(AeroPipePatch *pp, uint8_t idx);
static void load_preset_into_pipe(AeroPipePatch *pp, uint8_t idx);
static void setup_lamour_bass_pipe(AeroPipePatch *pp);
static void set_defaults(void);
static void set_check(void);

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t preset;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t pad0;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_fade_ms;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale;
} AeroSettingsV4;

typedef struct {
    AeroStep steps[64];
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
} AeroGrooveStore64;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t preset;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t pad0;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_fade_ms;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale;
    AeroGrooveStore64 grv;
} AeroSettingsV5;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t preset;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t pad0;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_fade_ms;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale;
    AeroGrooveStore64 grv;
    uint16_t turb_pct;
    uint16_t pad1;
    float flue_scale;
    float vortex_scale;
    float kh_gain;
    float bore_scale;
    float vc_ratio;
    float gas_rho;
    float air_temp_c;
} AeroSettingsV6;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t preset;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t pad0;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_fade_ms;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale;
    AeroGrooveStoreV11 grv;
    uint16_t turb_pct;
    uint16_t pad1;
    float flue_scale;
    float vortex_scale;
    float kh_gain;
    float bore_scale;
    float vc_ratio;
    float gas_rho;
    float air_temp_c;
} AeroSettingsV9;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t preset;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t pad0;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_fade_ms;
    float aperture;
    float window_mm;
    float wall_loss;
    float labium_offset;
    float wall_thick_mm;
    float rad_mix;
    float drive_scale;
    AeroGrooveStoreV11 grv;
    uint16_t turb_pct;
    uint16_t pad1;
    float flue_scale;
    float vortex_scale;
    float kh_gain;
    float bore_scale;
    float vc_ratio;
    float gas_rho;
    float air_temp_c;
    uint8_t body_material;
    uint8_t body_mix_pct;
    uint16_t pad2;
    float formant_scale;
    float body_q_scale;
} AeroSettingsV10;

typedef struct {
    uint8_t preset;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t body_material;
    uint8_t body_mix_pct;
    int8_t semi_ofs;
    int8_t cent_ofs;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_fade_ms;
    uint16_t turb_pct;
    uint8_t ref_preset;
    uint8_t pad0;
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
} AeroPipePatchV15;

typedef struct {
    uint8_t preset;
    uint8_t sustain_pct;
    uint8_t legato;
    uint8_t vel_sens;
    uint8_t lfo_depth_pct;
    uint8_t lfo_shape;
    uint8_t body_material;
    uint8_t body_mix_pct;
    int8_t semi_ofs;
    int8_t cent_ofs;
    uint16_t attack_ms;
    uint16_t decay_ms;
    uint16_t release_ms;
    uint16_t lfo_rate_d10;
    uint16_t lfo_delay_ms;
    uint16_t turb_pct;
    uint8_t ref_preset;
    uint8_t lfo_sus_pct;
    uint16_t lfo_atk_ms;
    uint16_t lfo_dec_ms;
    uint16_t lfo_rel_ms;
    uint16_t pad0;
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
} AeroPipePatchV16;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t voice_mode;
    uint8_t edit_target;
    uint8_t pad0;
    AeroPipePatchV15 pipe[NVOICES];
    AeroGrooveStoreV11 grv;
} AeroSettingsV11;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t voice_mode;
    uint8_t edit_target;
    uint8_t pad0;
    AeroPipePatchV15 pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSettingsV12;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t voice_mode;
    uint8_t edit_target;
    uint8_t pad0;
    AeroPipePatchV15 pipe[NVOICES];
    AeroPipePatchV15 user_pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSettingsV15;

typedef struct {
    uint8_t ver;
    int8_t oct;
    uint8_t ch;
    uint8_t breath_mode;
    uint8_t vib_pct;
    uint8_t voice_mode;
    uint8_t edit_target;
    uint8_t pad0;
    AeroPipePatchV16 pipe[NVOICES];
    AeroPipePatchV16 user_pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSettingsV16;

typedef struct {
    uint32_t magic;
    uint8_t ver;
    int8_t oct;
    uint8_t voice_mode;
    uint8_t edit_target;
    AeroPipePatchV15 pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSceneBlobV2;

typedef struct {
    uint32_t magic;
    uint8_t ver;
    int8_t oct;
    uint8_t voice_mode;
    uint8_t edit_target;
    AeroPipePatchV16 pipe[NVOICES];
    AeroGrooveStore grv;
} AeroSceneBlobV3;

/* Shared SRAM scratch for Flash migration & Scene blob I/O (avoids large stack frames) */
static union {
    AeroSceneBlob   scene;
    AeroSceneBlobV3 scene_v3;
    AeroSceneBlobV2 scene_v2;
    AeroSettingsV16 v16;
    AeroSettingsV15 v15;
    AeroSettingsV12 v12;
    AeroSettingsV11 v11;
    AeroSettingsV10 v10;
    AeroSettingsV9  v9;
    AeroSettingsV6  v6;
    AeroSettingsV5  v5;
    AeroSettingsV4  v4;
} store_scratch;

static void migrate_pipe_v16_to_cur(AeroPipePatch *dst, const AeroPipePatchV16 *src) {
    dst->preset        = src->preset;
    dst->sustain_pct   = src->sustain_pct;
    dst->legato        = src->legato;
    dst->vel_sens      = src->vel_sens;
    dst->lfo_depth_pct = src->lfo_depth_pct;
    dst->lfo_shape     = src->lfo_shape;
    dst->body_material = src->body_material;
    dst->body_mix_pct  = src->body_mix_pct;
    dst->semi_ofs      = src->semi_ofs;
    dst->cent_ofs      = src->cent_ofs;
    dst->attack_ms     = src->attack_ms;
    dst->decay_ms      = src->decay_ms;
    dst->release_ms    = src->release_ms;
    dst->lfo_rate_d10  = src->lfo_rate_d10;
    dst->lfo_delay_ms  = src->lfo_delay_ms;
    dst->lfo_atk_ms    = src->lfo_atk_ms;
    dst->lfo_dec_ms    = src->lfo_dec_ms;
    dst->lfo_sus_pct   = src->lfo_sus_pct;
    dst->lfo_rel_ms    = src->lfo_rel_ms;
    dst->lfo_dest      = MOD_DEST_PRESSURE;
    dst->env_dest      = MOD_DEST_OFF;
    dst->env_mod_pct   = 0;
    dst->turb_pct      = src->turb_pct;
    dst->ref_preset    = src->ref_preset;
    dst->pad0          = 0u;
    dst->aperture      = src->aperture;
    dst->window_mm     = src->window_mm;
    dst->wall_loss     = src->wall_loss;
    dst->labium_offset = src->labium_offset;
    dst->wall_thick_mm = src->wall_thick_mm;
    dst->rad_mix       = src->rad_mix;
    dst->drive_scale   = src->drive_scale;
    dst->flue_scale    = src->flue_scale;
    dst->vortex_scale  = src->vortex_scale;
    dst->kh_gain       = src->kh_gain;
    dst->bore_scale    = src->bore_scale;
    dst->vc_ratio      = src->vc_ratio;
    dst->gas_rho       = src->gas_rho;
    dst->air_temp_c    = src->air_temp_c;
    dst->formant_scale = src->formant_scale;
    dst->body_q_scale  = src->body_q_scale;
}

static void migrate_pipe_v15_to_cur(AeroPipePatch *dst, const AeroPipePatchV15 *src) {
    dst->preset        = src->preset;
    dst->sustain_pct   = src->sustain_pct;
    dst->legato        = src->legato;
    dst->vel_sens      = src->vel_sens;
    dst->lfo_depth_pct = src->lfo_depth_pct;
    dst->lfo_shape     = src->lfo_shape;
    dst->body_material = src->body_material;
    dst->body_mix_pct  = src->body_mix_pct;
    dst->semi_ofs      = src->semi_ofs;
    dst->cent_ofs      = src->cent_ofs;
    dst->attack_ms     = src->attack_ms;
    dst->decay_ms      = src->decay_ms;
    dst->release_ms    = src->release_ms;
    dst->lfo_rate_d10  = src->lfo_rate_d10;
    dst->lfo_delay_ms  = 0u;
    dst->lfo_atk_ms    = src->lfo_fade_ms;
    dst->lfo_dec_ms    = 250u;
    dst->lfo_sus_pct   = 100u;
    dst->lfo_rel_ms    = (src->release_ms > 2500u) ? 160u : src->release_ms;
    dst->lfo_dest      = MOD_DEST_PRESSURE;
    dst->env_dest      = MOD_DEST_OFF;
    dst->env_mod_pct   = 0;
    dst->turb_pct      = src->turb_pct;
    dst->ref_preset    = src->ref_preset;
    dst->pad0          = 0u;
    dst->aperture      = src->aperture;
    dst->window_mm     = src->window_mm;
    dst->wall_loss     = src->wall_loss;
    dst->labium_offset = src->labium_offset;
    dst->wall_thick_mm = src->wall_thick_mm;
    dst->rad_mix       = src->rad_mix;
    dst->drive_scale   = src->drive_scale;
    dst->flue_scale    = src->flue_scale;
    dst->vortex_scale  = src->vortex_scale;
    dst->kh_gain       = src->kh_gain;
    dst->bore_scale    = src->bore_scale;
    dst->vc_ratio      = src->vc_ratio;
    dst->gas_rho       = src->gas_rho;
    dst->air_temp_c    = src->air_temp_c;
    dst->formant_scale = src->formant_scale;
    dst->body_q_scale  = src->body_q_scale;
}

static uint8_t migrate_groove_v11(const AeroGrooveStoreV11 *og) {
    uint32_t i;
    set.grv.seq_swing    = og->seq_swing;
    set.grv.metronome    = og->metronome;
    set.grv.count_in     = og->count_in;
    set.grv.clock_mode   = og->clock_mode;
    set.grv.seq_midi_out = og->seq_midi_out;
    set.grv.arp[0]       = og->arp[0];
    set.grv.arp[1]       = og->arp[1];
    if (grv_is_legacy_default_steps(og->steps)) {
        grv_load_lamour(&set.grv);
        return 1u;
    }
    grv_clear_pattern_data(&set.grv);
    memcpy(set.grv.steps[0], og->steps, GRV_STEPS * sizeof(AeroStep));
    for (i = 0u; i < GRV_LOCKS; i++) {
        set.grv.locks[i]       = og->locks[i];
        set.grv.locks[i].voice = 0u;
    }
    set.grv.tempo   = og->tempo;
    set.grv.seq_len = og->seq_len;
    return 0u;
}

static uint8_t migrate_groove_64(const AeroGrooveStore64 *og) {
    uint32_t i, has_notes = 0u;
    for (i = 0; i < 64u; i++) {
        if (og->steps[i].velocity != 0u) { has_notes = 1u; break; }
    }
    set.grv.seq_swing    = og->seq_swing;
    set.grv.metronome    = og->metronome;
    set.grv.count_in     = og->count_in;
    set.grv.clock_mode   = og->clock_mode;
    set.grv.seq_midi_out = og->seq_midi_out;
    set.grv.arp[0]       = og->arp[0];
    set.grv.arp[1]       = og->arp[1];
    if (has_notes) {
        grv_clear_pattern_data(&set.grv);
        memcpy(set.grv.steps[0], og->steps, 64u * sizeof(AeroStep));
        for (i = 0u; i < GRV_LOCKS; i++) {
            set.grv.locks[i]       = og->locks[i];
            set.grv.locks[i].voice = 0u;
        }
        set.grv.tempo   = og->tempo;
        set.grv.seq_len = og->seq_len;
        return 0u;
    }
    grv_load_lamour(&set.grv);
    return 1u;
}

static void migrate_old_lfo_default_pipe(AeroPipePatch *pp) {
    static const uint8_t OLD_LFO_DEPTH[8] = {12u, 15u, 22u, 10u, 8u, 16u, 25u, 14u};
    uint8_t p = (pp->preset < 8u) ? pp->preset : 0u;
    if (pp->lfo_depth_pct == OLD_LFO_DEPTH[p]) {
        pp->lfo_depth_pct = 0u;
    }
}

static void migrate_1port_preset_body_pipe(AeroPipePatch *pp) {
    uint8_t idx = (pp->preset == 7u) ? PRESET_USER : ((pp->preset < 7u) ? pp->preset : 0u);
    const AeroPreset *p = &PRESETS[idx];
    pp->aperture      = p->aperture;
    pp->window_mm     = p->window_mm;
    pp->wall_loss     = p->wall_loss;
    pp->labium_offset = p->labium_offset;
    pp->wall_thick_mm = p->wall_thick_mm;
    pp->rad_mix       = p->rad_mix;
    pp->drive_scale   = p->drive_scale;
    load_preset_physics(pp, idx);
}

static void migrate_v4_header_into_set(const AeroSettingsV4 *o4) {
    AeroPipePatch *p0 = &set.pipe[0];
    set.oct         = o4->oct;
    set.ch          = o4->ch;
    set.breath_mode = o4->breath_mode;
    set.vib_pct     = o4->vib_pct;
    set.voice_mode  = (o4->legato >= 2u) ? VMODE_MONO : VMODE_DUO;
    set.edit_target = EDIT_BOTH;
    p0->preset        = o4->preset;
    p0->sustain_pct   = o4->sustain_pct;
    p0->legato        = o4->legato & 1u;
    p0->vel_sens      = o4->vel_sens;
    p0->lfo_depth_pct = o4->lfo_depth_pct;
    p0->lfo_shape     = o4->lfo_shape;
    p0->semi_ofs      = 0;
    p0->cent_ofs      = 0;
    p0->attack_ms     = o4->attack_ms;
    p0->decay_ms      = o4->decay_ms;
    p0->release_ms    = o4->release_ms;
    p0->lfo_rate_d10  = o4->lfo_rate_d10;
    p0->lfo_delay_ms  = 0u;
    p0->lfo_atk_ms    = o4->lfo_fade_ms;
    p0->lfo_dec_ms    = 250u;
    p0->lfo_sus_pct   = 100u;
    p0->lfo_rel_ms    = (o4->release_ms > 2500u) ? 160u : o4->release_ms;
    p0->lfo_dest      = MOD_DEST_PRESSURE;
    p0->env_dest      = MOD_DEST_OFF;
    p0->env_mod_pct   = 0;
    p0->aperture      = o4->aperture;
    p0->window_mm     = o4->window_mm;
    p0->wall_loss     = o4->wall_loss;
    p0->labium_offset = o4->labium_offset;
    p0->wall_thick_mm = o4->wall_thick_mm;
    p0->rad_mix       = o4->rad_mix;
    p0->drive_scale   = o4->drive_scale;
}

static uint8_t remap_v13_preset_idx(uint8_t p) {
    return (p == 7u) ? PRESET_USER : ((p < 7u) ? p : 0u);
}

static void finalize_migrated_user_pipes(void) {
    for (uint32_t v = 0u; v < NVOICES; v++) {
        uint8_t pr = remap_v13_preset_idx(set.pipe[v].preset);
        set.pipe[v].preset          = pr;
        set.pipe[v].ref_preset      = pr;
        set.user_pipe[v]            = set.pipe[v];
        set.user_pipe[v].ref_preset = pr;
        set.user_pipe[v].preset     = PRESET_USER;
    }
    set.ver = 17u;
    set_check();
}

static void settings_load_migrated(void) {
    set_defaults();
    if (!settings_load(&set, sizeof set) && set.ver == 17u) {
        set_check();
        return;
    }
    if (!settings_load(&store_scratch.v16, sizeof store_scratch.v16) && store_scratch.v16.ver == 16u) {
        set_defaults();
        set.oct         = store_scratch.v16.oct;
        set.ch          = store_scratch.v16.ch;
        set.breath_mode = store_scratch.v16.breath_mode;
        set.vib_pct     = store_scratch.v16.vib_pct;
        set.voice_mode  = store_scratch.v16.voice_mode;
        set.edit_target = store_scratch.v16.edit_target;
        for (uint32_t v = 0u; v < NVOICES; v++) {
            migrate_pipe_v16_to_cur(&set.pipe[v], &store_scratch.v16.pipe[v]);
            migrate_pipe_v16_to_cur(&set.user_pipe[v], &store_scratch.v16.user_pipe[v]);
        }
        set.grv = store_scratch.v16.grv;
        set.ver = 17u;
        set_check();
        return;
    }
    if (!settings_load(&store_scratch.v15, sizeof store_scratch.v15) &&
        (store_scratch.v15.ver >= 13u && store_scratch.v15.ver <= 15u)) {
        uint8_t ov = store_scratch.v15.ver;
        set_defaults();
        set.oct         = store_scratch.v15.oct;
        set.ch          = store_scratch.v15.ch;
        set.breath_mode = store_scratch.v15.breath_mode;
        set.vib_pct     = store_scratch.v15.vib_pct;
        set.voice_mode  = store_scratch.v15.voice_mode;
        set.edit_target = store_scratch.v15.edit_target;
        for (uint32_t v = 0u; v < NVOICES; v++) {
            migrate_pipe_v15_to_cur(&set.pipe[v], &store_scratch.v15.pipe[v]);
            migrate_pipe_v15_to_cur(&set.user_pipe[v], &store_scratch.v15.user_pipe[v]);
            if (ov == 13u) {
                set.pipe[v].preset          = remap_v13_preset_idx(set.pipe[v].preset);
                set.pipe[v].ref_preset      = remap_v13_preset_idx(set.pipe[v].ref_preset);
                set.user_pipe[v].ref_preset = remap_v13_preset_idx(set.user_pipe[v].ref_preset);
                set.user_pipe[v].preset     = PRESET_USER;
            } else if (ov == 14u) {
                uint8_t pr = set.pipe[v].preset;
                if (pr >= 7u && pr < PRESET_USER) {
                    load_preset_into_pipe(&set.pipe[v], pr);
                }
            }
        }
        set.grv = store_scratch.v15.grv;
        set.ver = 17u;
        set_check();
        return;
    }
    if (!settings_load(&store_scratch.v12, sizeof store_scratch.v12) && store_scratch.v12.ver == 12u) {
        set_defaults();
        set.oct         = store_scratch.v12.oct;
        set.ch          = store_scratch.v12.ch;
        set.breath_mode = store_scratch.v12.breath_mode;
        set.vib_pct     = store_scratch.v12.vib_pct;
        set.voice_mode  = store_scratch.v12.voice_mode;
        set.edit_target = store_scratch.v12.edit_target;
        migrate_pipe_v15_to_cur(&set.pipe[0], &store_scratch.v12.pipe[0]);
        migrate_pipe_v15_to_cur(&set.pipe[1], &store_scratch.v12.pipe[1]);
        set.grv         = store_scratch.v12.grv;
        finalize_migrated_user_pipes();
        return;
    }
    if (!settings_load(&store_scratch.v11, sizeof store_scratch.v11) && store_scratch.v11.ver == 11u) {
        set_defaults();
        set.oct         = store_scratch.v11.oct;
        set.ch          = store_scratch.v11.ch;
        set.breath_mode = store_scratch.v11.breath_mode;
        set.vib_pct     = store_scratch.v11.vib_pct;
        set.voice_mode  = store_scratch.v11.voice_mode;
        set.edit_target = store_scratch.v11.edit_target;
        migrate_pipe_v15_to_cur(&set.pipe[0], &store_scratch.v11.pipe[0]);
        migrate_pipe_v15_to_cur(&set.pipe[1], &store_scratch.v11.pipe[1]);
        if (migrate_groove_v11(&store_scratch.v11.grv) &&
            memcmp(&store_scratch.v11.pipe[0], &store_scratch.v11.pipe[1], sizeof(AeroPipePatchV15)) == 0) {
            setup_lamour_bass_pipe(&set.pipe[1]);
            set.voice_mode = VMODE_DUO;
        }
        finalize_migrated_user_pipes();
        return;
    }
    if (!settings_load(&store_scratch.v10, sizeof store_scratch.v10) && store_scratch.v10.ver == 10u) {
        set_defaults();
        migrate_v4_header_into_set((const AeroSettingsV4 *)&store_scratch.v10);
        uint8_t upg               = migrate_groove_v11(&store_scratch.v10.grv);
        set.pipe[0].turb_pct      = store_scratch.v10.turb_pct;
        set.pipe[0].flue_scale    = store_scratch.v10.flue_scale;
        set.pipe[0].vortex_scale  = store_scratch.v10.vortex_scale;
        set.pipe[0].kh_gain       = store_scratch.v10.kh_gain;
        set.pipe[0].bore_scale    = store_scratch.v10.bore_scale;
        set.pipe[0].vc_ratio      = store_scratch.v10.vc_ratio;
        set.pipe[0].gas_rho       = store_scratch.v10.gas_rho;
        set.pipe[0].air_temp_c    = store_scratch.v10.air_temp_c;
        set.pipe[0].body_material = store_scratch.v10.body_material;
        set.pipe[0].body_mix_pct  = store_scratch.v10.body_mix_pct;
        set.pipe[0].formant_scale = store_scratch.v10.formant_scale;
        set.pipe[0].body_q_scale  = store_scratch.v10.body_q_scale;
        if (upg) setup_lamour_bass_pipe(&set.pipe[1]);
        else     set.pipe[1] = set.pipe[0];
        finalize_migrated_user_pipes();
        return;
    }
    if (!settings_load(&store_scratch.v9, sizeof store_scratch.v9)) {
        if (store_scratch.v9.ver == 9u || store_scratch.v9.ver == 8u || store_scratch.v9.ver == 7u) {
            set_defaults();
            migrate_v4_header_into_set((const AeroSettingsV4 *)&store_scratch.v9);
            uint8_t upg              = migrate_groove_v11(&store_scratch.v9.grv);
            set.pipe[0].turb_pct     = store_scratch.v9.turb_pct;
            set.pipe[0].flue_scale   = store_scratch.v9.flue_scale;
            set.pipe[0].vortex_scale = store_scratch.v9.vortex_scale;
            set.pipe[0].kh_gain      = store_scratch.v9.kh_gain;
            set.pipe[0].bore_scale   = store_scratch.v9.bore_scale;
            set.pipe[0].vc_ratio     = store_scratch.v9.vc_ratio;
            set.pipe[0].gas_rho      = store_scratch.v9.gas_rho;
            set.pipe[0].air_temp_c   = store_scratch.v9.air_temp_c;
            if (store_scratch.v9.ver == 7u) migrate_old_lfo_default_pipe(&set.pipe[0]);
            if (store_scratch.v9.ver <= 8u) migrate_1port_preset_body_pipe(&set.pipe[0]);
            else load_preset_body_material(&set.pipe[0], set.pipe[0].preset);
            if (upg) setup_lamour_bass_pipe(&set.pipe[1]);
            else     set.pipe[1] = set.pipe[0];
            finalize_migrated_user_pipes();
            return;
        }
    }
    if (!settings_load(&store_scratch.v6, sizeof store_scratch.v6) && store_scratch.v6.ver == 6u) {
        set_defaults();
        migrate_v4_header_into_set((const AeroSettingsV4 *)&store_scratch.v6);
        migrate_old_lfo_default_pipe(&set.pipe[0]);
        uint8_t upg = migrate_groove_64(&store_scratch.v6.grv);
        migrate_1port_preset_body_pipe(&set.pipe[0]);
        if (upg) setup_lamour_bass_pipe(&set.pipe[1]);
        else     set.pipe[1] = set.pipe[0];
        finalize_migrated_user_pipes();
        return;
    }
    if (!settings_load(&store_scratch.v5, sizeof store_scratch.v5) && store_scratch.v5.ver == 5u) {
        set_defaults();
        migrate_v4_header_into_set((const AeroSettingsV4 *)&store_scratch.v5);
        migrate_old_lfo_default_pipe(&set.pipe[0]);
        uint8_t upg = migrate_groove_64(&store_scratch.v5.grv);
        migrate_1port_preset_body_pipe(&set.pipe[0]);
        if (upg) setup_lamour_bass_pipe(&set.pipe[1]);
        else     set.pipe[1] = set.pipe[0];
        finalize_migrated_user_pipes();
        return;
    }
    if (!settings_load(&store_scratch.v4, sizeof store_scratch.v4) && store_scratch.v4.ver == 4u) {
        set_defaults();
        migrate_v4_header_into_set(&store_scratch.v4);
        migrate_old_lfo_default_pipe(&set.pipe[0]);
        migrate_1port_preset_body_pipe(&set.pipe[0]);
        setup_lamour_bass_pipe(&set.pipe[1]);
        finalize_migrated_user_pipes();
        return;
    }
    set_defaults();
}

#endif /* AERO_MIGRATE_H */
