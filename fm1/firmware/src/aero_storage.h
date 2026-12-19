/* SPDX-License-Identifier: GPL-3.0-only */
/* Preset loading, settings validation, Flash persistence & Scene A/B slots for AeroFM-1. */
#ifndef AERO_STORAGE_H
#define AERO_STORAGE_H

#include "aero_migrate.h"

static void load_preset_body_material(AeroPipePatch *pp, uint8_t idx) {
    if (idx >= NPRESET) idx = 0u;
    const AeroPreset *p = &PRESETS[idx];
    pp->body_material = p->body_material;
    pp->body_mix_pct  = p->body_mix_pct;
    pp->formant_scale = p->formant_scale;
    pp->body_q_scale  = p->body_q_scale;
}

static void load_preset_physics(AeroPipePatch *pp, uint8_t idx) {
    if (idx >= NPRESET) idx = 0u;
    const AeroPreset *p = &PRESETS[idx];
    pp->turb_pct     = p->turb_pct;
    pp->flue_scale   = p->flue_scale;
    pp->vortex_scale = p->vortex_scale;
    pp->kh_gain      = p->kh_gain;
    pp->bore_scale   = p->bore_scale;
    pp->vc_ratio     = p->vc_ratio;
    pp->gas_rho      = p->gas_rho;
    pp->air_temp_c   = p->air_temp_c;
    load_preset_body_material(pp, idx);
}

static void load_preset_into_pipe(AeroPipePatch *pp, uint8_t idx) {
    if (idx >= NPRESET) idx = 0u;
    const AeroPreset *p = &PRESETS[idx];
    pp->preset        = idx;
    pp->ref_preset    = idx;
    pp->aperture      = p->aperture;
    pp->window_mm     = p->window_mm;
    pp->wall_loss     = p->wall_loss;
    pp->labium_offset = p->labium_offset;
    pp->wall_thick_mm = p->wall_thick_mm;
    pp->rad_mix       = p->rad_mix;
    pp->drive_scale   = p->drive_scale;
    pp->attack_ms     = p->attack_ms;
    pp->decay_ms      = p->decay_ms;
    pp->sustain_pct   = p->sustain_pct;
    pp->release_ms    = p->release_ms;
    pp->legato        = p->legato ? 1u : 0u;
    pp->lfo_rate_d10  = p->lfo_rate_d10;
    pp->lfo_depth_pct = p->lfo_depth_pct;
    pp->lfo_shape     = p->lfo_shape;
    pp->lfo_delay_ms  = p->lfo_delay_ms;
    pp->lfo_atk_ms    = p->lfo_atk_ms;
    pp->lfo_dec_ms    = p->lfo_dec_ms;
    pp->lfo_sus_pct   = p->lfo_sus_pct;
    pp->lfo_rel_ms    = p->lfo_rel_ms;
    pp->lfo_dest      = MOD_DEST_PRESSURE;
    pp->env_dest      = MOD_DEST_OFF;
    pp->env_mod_pct   = 0;
    load_preset_physics(pp, idx);
}

/* Punchy gourd-vessel bass patch for Pipe 2 (tight 1/8th offbeat response down to Eb2) */
static void setup_lamour_bass_pipe(AeroPipePatch *pp) {
    load_preset_into_pipe(pp, 5u); /* VESSEL (Gourd) */
    pp->attack_ms    = 14u;
    pp->decay_ms     = 110u;
    pp->sustain_pct  = 86u;
    pp->release_ms   = 60u;
    pp->legato       = 0u; /* Tongue each pumping octave bass note */
    pp->drive_scale  = 1.15f;
    pp->wall_loss    = 0.32f;
    pp->rad_mix      = 0.72f;
    pp->lfo_delay_ms = 0u;
    pp->lfo_atk_ms   = 80u;
    pp->lfo_dec_ms   = 140u;
    pp->lfo_sus_pct  = 85u;
    pp->lfo_rel_ms   = 60u;
}

static void set_defaults(void) {
    set.ver         = 17u;
    set.oct         = 0;
    set.ch          = 0u;
    set.breath_mode = BREATH_AUTO;
    set.vib_pct     = 25u;
    set.voice_mode  = VMODE_DUO;
    set.edit_target = EDIT_BOTH;
    set.pad0        = 0u;
    for (uint32_t v = 0u; v < NVOICES; v++) {
        set.pipe[v].vel_sens      = 60u;
        set.pipe[v].semi_ofs      = 0;
        set.pipe[v].cent_ofs      = 0;
        set.pipe[v].ref_preset    = 0u;
        set.pipe[v].pad0          = 0u;
        set.user_pipe[v].vel_sens = 60u;
        set.user_pipe[v].semi_ofs = 0;
        set.user_pipe[v].cent_ofs = 0;
        set.user_pipe[v].pad0     = 0u;
        load_preset_into_pipe(&set.user_pipe[v], PRESET_USER);
    }
    load_preset_into_pipe(&set.pipe[0], 0u); /* Pipe 1: OCARINA (Clay Lead) */
    setup_lamour_bass_pipe(&set.pipe[1]);    /* Pipe 2: VESSEL (Gourd Bass) */
    grv_defaults(&set.grv);
}

static void pipe_check(AeroPipePatch *pp) {
    if (pp->preset >= NPRESET) pp->preset = 0u;
    if (pp->ref_preset >= NPRESET) pp->ref_preset = pp->preset;
    if (pp->sustain_pct > 100u) pp->sustain_pct = 85u;
    pp->legato = pp->legato ? 1u : 0u;
    if (pp->vel_sens > 100u) pp->vel_sens = 60u;
    if (pp->lfo_depth_pct > 100u) pp->lfo_depth_pct = 0u;
    if (pp->lfo_shape >= NLFO_SHAPE) pp->lfo_shape = LFO_SINE;
    if (pp->semi_ofs < -24) pp->semi_ofs = -24;
    if (pp->semi_ofs >  24) pp->semi_ofs =  24;
    if (pp->cent_ofs < -50) pp->cent_ofs = -50;
    if (pp->cent_ofs >  50) pp->cent_ofs =  50;
    if (pp->attack_ms > 2500u) pp->attack_ms = 25u;
    if (pp->decay_ms > 2500u) pp->decay_ms = 100u;
    if (pp->release_ms > 2500u) pp->release_ms = 80u;
    if (pp->lfo_rate_d10 < 1u || pp->lfo_rate_d10 > 280u) pp->lfo_rate_d10 = 54u;
    if (pp->lfo_delay_ms > 2000u) pp->lfo_delay_ms = 0u;
    if (pp->lfo_atk_ms > 2500u) pp->lfo_atk_ms = 220u;
    if (pp->lfo_dec_ms > 2500u) pp->lfo_dec_ms = 260u;
    if (pp->lfo_sus_pct > 100u) pp->lfo_sus_pct = 85u;
    if (pp->lfo_rel_ms > 2500u) pp->lfo_rel_ms = 140u;
    if (pp->lfo_dest >= MOD_DEST_COUNT) pp->lfo_dest = MOD_DEST_PRESSURE;
    if (pp->env_dest >= MOD_DEST_COUNT) pp->env_dest = MOD_DEST_OFF;
    if (pp->env_mod_pct < -100) pp->env_mod_pct = -100;
    if (pp->env_mod_pct >  100) pp->env_mod_pct =  100;
    if (pp->turb_pct > 300u) pp->turb_pct = 100u;
    if (pp->body_material >= AERO_MAT_COUNT) pp->body_material = AERO_MAT_CLAY;
    if (pp->body_mix_pct > 150u) pp->body_mix_pct = 65u;
    pp->pad0          = 0u;
    pp->aperture      = clampf_ui(pp->aperture, 0.00f, 1.00f);
    pp->window_mm     = clampf_ui(pp->window_mm, 3.0f, 12.0f);
    pp->wall_loss     = clampf_ui(pp->wall_loss, 0.0f, 1.0f);
    pp->labium_offset = clampf_ui(pp->labium_offset, -2.50f, 2.50f);
    pp->wall_thick_mm = clampf_ui(pp->wall_thick_mm, 2.0f, 12.0f);
    pp->rad_mix       = clampf_ui(pp->rad_mix, 0.0f, 1.0f);
    pp->drive_scale   = clampf_ui(pp->drive_scale, 0.00f, 24.00f);
    pp->flue_scale    = clampf_ui(pp->flue_scale, 0.40f, 2.20f);
    pp->vortex_scale  = clampf_ui(pp->vortex_scale, 0.15f, 3.00f);
    pp->kh_gain       = clampf_ui(pp->kh_gain, 0.35f, 2.50f);
    pp->bore_scale    = clampf_ui(pp->bore_scale, 0.50f, 2.60f);
    pp->vc_ratio      = clampf_ui(pp->vc_ratio, 0.22f, 0.58f);
    pp->gas_rho       = clampf_ui(pp->gas_rho, 0.20f, 2.40f);
    pp->air_temp_c    = clampf_ui(pp->air_temp_c, -10.0f, 50.0f);
    pp->formant_scale = clampf_ui(pp->formant_scale, 0.40f, 2.50f);
    pp->body_q_scale  = clampf_ui(pp->body_q_scale, 0.25f, 3.50f);
}

static void select_preset_for_pipe(uint32_t v, uint8_t idx) {
    if (v >= NVOICES) return;
    if (idx >= NPRESET) idx = 0u;
    if (idx == PRESET_USER) {
        set.pipe[v]        = set.user_pipe[v];
        set.pipe[v].preset = PRESET_USER;
        pipe_check(&set.pipe[v]);
    } else {
        load_preset_into_pipe(&set.pipe[v], idx);
    }
    pipe_tweaked_mask &= (uint8_t)~(1u << v);
}

static void set_check(void) {
    if (set.ver != 17u) { set_defaults(); return; }
    if (set.oct < -2) set.oct = -2;
    if (set.oct > 2)  set.oct = 2;
    if (set.ch > 16u) set.ch = 0u;
    if (set.breath_mode > BREATH_FIXED) set.breath_mode = BREATH_AUTO;
    if (set.vib_pct > 100u) set.vib_pct = 25u;
    if (set.voice_mode > VMODE_MONO) set.voice_mode = VMODE_DUO;
    if (set.edit_target > EDIT_PIPE2) set.edit_target = EDIT_BOTH;
    set.pad0 = 0u;
    for (uint32_t v = 0u; v < NVOICES; v++) {
        pipe_check(&set.pipe[v]);
        set.user_pipe[v].preset = PRESET_USER;
        pipe_check(&set.user_pipe[v]);
    }
    grv_store_check(&set.grv);
}

static void flash_quiet_audio(void) {
#ifndef DINGHY_HOST
    if (audio_ready && (vslot[0].awake || vslot[1].awake || click_left > 0u)) {
        flash_muted_halves = 0u;
        __asm__ volatile("" ::: "memory");
        flash_mute_req = 1u;
        uint32_t t0 = fm1_ms;
        /* Wait 3 half-buffers (~14.5 ms): 1st renders 256-sample fade-out, 2nd plays fade-out while
         * rendering silence, 3rd confirms fade-out finished playing and both DMA halves hold 0. */
        while (flash_muted_halves < 3u && (uint32_t)(fm1_ms - t0) < 28u) {
            platform_poll();
        }
    } else {
        flash_fade_q15 = 0;
        flash_mute_req = 1u;
    }
    memset(abuf, 0, sizeof abuf);
#endif
}

static void flash_resume_audio(void) {
#ifndef DINGHY_HOST
    __asm__ volatile("" ::: "memory");
    flash_mute_req = 0u;
#endif
}

static void scenes_probe(void) {
    scene_used_mask = 0u;
    for (uint32_t s = 0u; s < NSCENE_SLOTS; s++) {
        if ((!blob_load(s, &store_scratch.scene, sizeof store_scratch.scene) &&
             store_scratch.scene.magic == SCENE_BLOB_MAGIC &&
             store_scratch.scene.ver == 4u) ||
            (!blob_load(s, &store_scratch.scene_v3, sizeof store_scratch.scene_v3) &&
             store_scratch.scene_v3.magic == SCENE_BLOB_MAGIC &&
             store_scratch.scene_v3.ver == 3u) ||
            (!blob_load(s, &store_scratch.scene_v2, sizeof store_scratch.scene_v2) &&
             store_scratch.scene_v2.magic == SCENE_BLOB_MAGIC &&
             (store_scratch.scene_v2.ver == 1u || store_scratch.scene_v2.ver == 2u))) {
            scene_used_mask |= (uint8_t)(1u << s);
        }
    }
}

static int commit_settings_to_flash(uint32_t now, uint8_t save_user_preset,
                                    uint8_t *dirty_p, uint8_t *ui_dirty_p, const char *notice) {
    grv_arp_pack_to_store(&set.grv);
    if (save_user_preset) {
        uint8_t umask = pipe_tweaked_mask ? pipe_tweaked_mask : pipe_edit_mask();
        for (uint32_t v = 0u; v < NVOICES; v++) {
            if ((umask >> v) & 1u) {
                uint8_t rp = (set.pipe[v].ref_preset < NPRESET) ? set.pipe[v].ref_preset : set.pipe[v].preset;
                set.user_pipe[v]            = set.pipe[v];
                set.user_pipe[v].preset     = PRESET_USER;
                set.user_pipe[v].ref_preset = (rp < NPRESET) ? rp : 0u;
            }
        }
        pipe_tweaked_mask = 0u;
    }
    set_check();
    flash_quiet_audio();
    int rc = settings_save(&set, sizeof set);
    flash_resume_audio();
    if (rc == 0) {
        *dirty_p = 0u;
        if (notice) {
            ui_notice       = notice;
            ui_notice_until = now + 1800u;
        }
    } else if (notice) {
        ui_notice       = "FLASH SAVE FAILED";
        ui_notice_until = now + 1800u;
    }
    *ui_dirty_p = 1u;
    return rc;
}

static int scene_save(uint32_t slot, uint32_t now, uint8_t *dirty_p, uint8_t *ui_dirty_p) {
    if (slot >= NSCENE_SLOTS) return -1;
    grv_arp_pack_to_store(&set.grv);
    set_check();
    store_scratch.scene.magic       = SCENE_BLOB_MAGIC;
    store_scratch.scene.ver         = 4u;
    store_scratch.scene.oct         = set.oct;
    store_scratch.scene.voice_mode  = set.voice_mode;
    store_scratch.scene.edit_target = set.edit_target;
    store_scratch.scene.pipe[0]     = set.pipe[0];
    store_scratch.scene.pipe[1]     = set.pipe[1];
    store_scratch.scene.grv         = set.grv;
    flash_quiet_audio();
    int rc = blob_save(slot, &store_scratch.scene, sizeof store_scratch.scene);
    if (rc == 0) {
        scene_used_mask |= (uint8_t)(1u << slot);
        if (settings_save(&set, sizeof set) == 0) {
            *dirty_p = 0u;
        }
        ui_notice = (slot == 0u) ? "SCENE A SAVED" : "SCENE B SAVED";
    } else {
        ui_notice = "FLASH SAVE FAILED";
    }
    flash_resume_audio();
    ui_notice_until = now + 1800u;
    *ui_dirty_p = 1u;
    return rc;
}

static int scene_load(uint32_t slot, uint32_t now, uint8_t *dirty_p, uint8_t *ui_dirty_p) {
    if (slot >= NSCENE_SLOTS) return -1;
    uint8_t loaded_v4 = (blob_load(slot, &store_scratch.scene, sizeof store_scratch.scene) == 0 &&
                         store_scratch.scene.magic == SCENE_BLOB_MAGIC &&
                         store_scratch.scene.ver == 4u) ? 1u : 0u;
    uint8_t loaded_v3 = (!loaded_v4 &&
                         blob_load(slot, &store_scratch.scene_v3, sizeof store_scratch.scene_v3) == 0 &&
                         store_scratch.scene_v3.magic == SCENE_BLOB_MAGIC &&
                         store_scratch.scene_v3.ver == 3u) ? 1u : 0u;
    uint8_t loaded_v2 = (!loaded_v4 && !loaded_v3 &&
                         blob_load(slot, &store_scratch.scene_v2, sizeof store_scratch.scene_v2) == 0 &&
                         store_scratch.scene_v2.magic == SCENE_BLOB_MAGIC &&
                         (store_scratch.scene_v2.ver == 1u || store_scratch.scene_v2.ver == 2u)) ? 1u : 0u;
    if (!loaded_v4 && !loaded_v3 && !loaded_v2) {
        scene_used_mask &= (uint8_t)~(1u << slot);
        ui_notice = "SCENE SLOT IS EMPTY";
        ui_notice_until = now + 1800u;
        *ui_dirty_p = 1u;
        return -1;
    }
    scene_used_mask |= (uint8_t)(1u << slot);
    fm1_irq_off();
    grv_release_seq(&set.grv);
    if (loaded_v4) {
        set.oct         = store_scratch.scene.oct;
        set.voice_mode  = store_scratch.scene.voice_mode;
        set.edit_target = store_scratch.scene.edit_target;
        set.pipe[0]     = store_scratch.scene.pipe[0];
        set.pipe[1]     = store_scratch.scene.pipe[1];
        set.grv         = store_scratch.scene.grv;
    } else if (loaded_v3) {
        set.oct         = store_scratch.scene_v3.oct;
        set.voice_mode  = store_scratch.scene_v3.voice_mode;
        set.edit_target = store_scratch.scene_v3.edit_target;
        migrate_pipe_v16_to_cur(&set.pipe[0], &store_scratch.scene_v3.pipe[0]);
        migrate_pipe_v16_to_cur(&set.pipe[1], &store_scratch.scene_v3.pipe[1]);
        set.grv         = store_scratch.scene_v3.grv;
    } else {
        uint8_t sv2     = store_scratch.scene_v2.ver;
        set.oct         = store_scratch.scene_v2.oct;
        set.voice_mode  = store_scratch.scene_v2.voice_mode;
        set.edit_target = store_scratch.scene_v2.edit_target;
        migrate_pipe_v15_to_cur(&set.pipe[0], &store_scratch.scene_v2.pipe[0]);
        migrate_pipe_v15_to_cur(&set.pipe[1], &store_scratch.scene_v2.pipe[1]);
        if (sv2 == 1u) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                set.pipe[v].preset     = remap_v13_preset_idx(set.pipe[v].preset);
                set.pipe[v].ref_preset = remap_v13_preset_idx(set.pipe[v].ref_preset);
            }
        }
        set.grv         = store_scratch.scene_v2.grv;
    }
    set_check();
    grv_arp_unpack_from_store(&set.grv);
    grv_clk.length = set.grv.seq_len;
    if (!grv_clk.playing) {
        grv_clk.cur_step  = 0u;
        grv_clk.next_step = 0u;
    } else {
        grv_clk.cur_step  %= set.grv.seq_len;
        grv_clk.next_step %= set.grv.seq_len;
    }
    grv_cursor       %= set.grv.seq_len;
    grv_lock_param    = 0xFFu;
    grv_lock_voice    = 0u;
    if (set.edit_target == EDIT_PIPE2)      lead_voice = 1u;
    else if (set.edit_target == EDIT_PIPE1) lead_voice = 0u;
    pipe_tweaked_mask = 0u;
    ui_geom_dirty |= 0x03u;
    fm1_irq_on();

    flash_quiet_audio();
    if (settings_save(&set, sizeof set) == 0) {
        *dirty_p = 0u;
    } else {
        *dirty_p = 1u;
    }
    flash_resume_audio();
    ui_notice = (slot == 0u) ? "SCENE A LOADED" : "SCENE B LOADED";
    ui_notice_until = now + 1800u;
    *ui_dirty_p = 1u;
    return 0;
}

#endif /* AERO_STORAGE_H */
