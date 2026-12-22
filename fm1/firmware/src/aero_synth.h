/* SPDX-License-Identifier: GPL-3.0-only */
/* 2-Voice allocator, MIDI I/O, modulation control loop & ALNK0 audio ISR for AeroFM-1. */
#ifndef AERO_SYNTH_H
#define AERO_SYNTH_H

#include "aero_storage.h"

static void start_lfo_env(AeroSlot *s, const AeroPipePatch *pp, uint8_t was_active) {
    s->lfo_dly_ms = 0.0f;
    if (!was_active) {
        if (s->env_lvl < 0.02f || s->lfo_env_stage == LFO_ENV_IDLE) {
            s->lfo_env_lvl = 0.0f;
        } else {
            s->lfo_env_lvl *= 0.25f;
        }
    } else {
        s->lfo_env_lvl *= 0.20f;
        if (s->lfo_env_lvl < 0.01f) s->lfo_env_lvl = 0.0f;
    }
    if (pp->lfo_delay_ms > 0u) {
        s->lfo_env_stage = LFO_ENV_DLY;
    } else if (pp->lfo_atk_ms == 0u) {
        s->lfo_env_lvl   = 1.0f;
        s->lfo_env_stage = LFO_ENV_DEC;
    } else {
        s->lfo_env_stage = LFO_ENV_ATK;
    }
}

static void release_voice_slot(uint32_t v) {
    AeroSlot *s = &vslot[v];
    const AeroPipePatch *pp = &set.pipe[v];
    s->gate = (s->live_gate || s->seq_gate) ? 1u : 0u;
    if (!s->gate && !s->hold) {
        if (s->env_stage != ENV_IDLE && s->env_stage != ENV_REL) {
            if (pp->release_ms == 0u || s->env_lvl <= 0.001f) {
                s->env_lvl   = 0.0f;
                s->env_stage = ENV_IDLE;
            } else {
                s->env_rel_start = (s->env_lvl > 0.02f) ? s->env_lvl : 0.02f;
                s->env_stage = ENV_REL;
            }
        }
        if (set.breath_mode != BREATH_CC2 &&
            s->lfo_env_stage != LFO_ENV_IDLE && s->lfo_env_stage != LFO_ENV_REL) {
            if (pp->lfo_rel_ms == 0u || s->lfo_env_lvl <= 0.001f) {
                s->lfo_env_lvl   = 0.0f;
                s->lfo_env_stage = LFO_ENV_IDLE;
            } else {
                s->lfo_rel_start = (s->lfo_env_lvl > 0.02f) ? s->lfo_env_lvl : 0.02f;
                s->lfo_env_stage = LFO_ENV_REL;
            }
        }
    }
}

static void trigger_voice_slot_ex(uint32_t v, uint8_t note, uint8_t vel, uint8_t force_slur, uint8_t any_gate_before, uint8_t is_seq) {
    AeroSlot *s = &vslot[v];
    const AeroPipePatch *pp = &set.pipe[v];
    uint8_t was_active = (s->gate || s->hold) ? 1u : 0u;
    uint8_t slur = ((pp->legato & 1u) != 0u) || (force_slur != 0u);
    uint8_t en = pipe_eff_note(note, pp->semi_ofs);

    uint8_t prev_en = s->eff_note;
    uint8_t truly_silent = (!s->awake || (s->env_lvl < 0.002f && voices[v].telemetry.rms < 1.5e-4f)) ? 1u : 0u;
    if (!was_active && (!s->awake || (truly_silent && prev_en != en))) {
        s->snap_silent = 1u;
    }
    s->note         = note;
    s->eff_note     = en;
    s->vel          = vel ? vel : 100u;
    if (is_seq) s->seq_gate  = 1u;
    else        s->live_gate = 1u;
    s->gate         = 1u;
    s->awake        = 1u;
    s->quiet_blocks = 0u;
    s->age          = ++voice_age_seq;

    if (!was_active || !slur) {
        if (!force_slur) {
            if (prev_en != en && !truly_silent) {
                voices[v].tongue_pulse = 1u;
                s->env_lvl *= 0.25f;
            } else if (s->env_lvl > 0.40f) {
                s->env_lvl *= 0.35f; /* Brief tongue-articulation dip ("tu") */
            }
        }
        s->env_stage = ENV_ATK;
        start_lfo_env(s, pp, was_active);
        if (!any_gate_before) {
            s->lfo_phase = (v == 1u && set.voice_mode == VMODE_LAYER &&
                            set.pipe[0].lfo_rate_d10 == set.pipe[1].lfo_rate_d10) ? 0.12f : 0.0f;
        }
    }
}

static void trigger_voice_slot(uint32_t v, uint8_t note, uint8_t vel, uint8_t force_slur, uint8_t any_gate_before) {
    trigger_voice_slot_ex(v, note, vel, force_slur, any_gate_before, 0u);
}

static void play_ex(uint32_t note, uint32_t vel, uint8_t force_slur) {
    uint32_t i;
    if (note > 127u) return;
    for (i = 0; i < note_cnt; i++) {
        if (note_stack[i] == (uint8_t)note) {
            for (; i + 1u < note_cnt; i++) {
                note_stack[i] = note_stack[i + 1u];
                note_vel[i]   = note_vel[i + 1u];
            }
            note_cnt--;
            break;
        }
    }
    if (note_cnt == NOTE_STACK_MAX) {
        for (i = 0; i + 1u < NOTE_STACK_MAX; i++) {
            note_stack[i] = note_stack[i + 1u];
            note_vel[i]   = note_vel[i + 1u];
        }
        note_cnt--;
    }
    uint8_t v_vel = (uint8_t)(vel ? vel : 100u);
    uint8_t any_gate_before = (vslot[0].gate || vslot[1].gate) ? 1u : 0u;
    note_stack[note_cnt] = (uint8_t)note;
    note_vel[note_cnt]   = v_vel;
    note_cnt++;

    if (set.voice_mode == VMODE_MONO) {
        uint32_t solo_v = (set.edit_target == EDIT_PIPE2) ? 1u : 0u;
        uint32_t oth_v  = 1u - solo_v;
        if (vslot[oth_v].gate || vslot[oth_v].hold) {
            vslot[oth_v].live_gate = 0u;
            vslot[oth_v].seq_gate  = 0u;
            vslot[oth_v].hold      = 0u;
            release_voice_slot(oth_v);
        }
        trigger_voice_slot(solo_v, (uint8_t)note, v_vel, force_slur, any_gate_before);
        lead_voice = (uint8_t)solo_v;
        return;
    }

    if (set.voice_mode == VMODE_LAYER) {
        trigger_voice_slot(0u, (uint8_t)note, v_vel, force_slur, any_gate_before);
        trigger_voice_slot(1u, (uint8_t)note, v_vel, force_slur, any_gate_before);
        lead_voice = (set.edit_target == EDIT_PIPE2) ? 1u : 0u;
        return;
    }

    /* True 2-Voice Duophonic allocation */
    uint32_t chosen = 0u;
    uint8_t a0 = (vslot[0].gate || vslot[0].hold) ? 1u : 0u;
    uint8_t a1 = (vslot[1].gate || vslot[1].hold) ? 1u : 0u;
    if (a0 && vslot[0].note == (uint8_t)note) {
        chosen = 0u;
    } else if (a1 && vslot[1].note == (uint8_t)note) {
        chosen = 1u;
    } else if (!a0 && !a1) {
        /* When sculpting >1 or >2, single-key audition always blows that selected pipe! */
        if (set.edit_target == EDIT_PIPE1) {
            chosen = 0u;
        } else if (set.edit_target == EDIT_PIPE2) {
            chosen = 1u;
        } else if (vslot[0].env_stage == ENV_IDLE && vslot[1].env_stage != ENV_IDLE) {
            chosen = 0u;
        } else if (vslot[1].env_stage == ENV_IDLE && vslot[0].env_stage != ENV_IDLE) {
            chosen = 1u;
        } else {
            chosen = (vslot[1].env_lvl + 0.001f < vslot[0].env_lvl) ? 1u
                   : (vslot[0].env_lvl + 0.001f < vslot[1].env_lvl) ? 0u
                   : ((vslot[1].age < vslot[0].age) ? 1u : 0u);
        }
    } else if (!a0) {
        chosen = 0u;
    } else if (!a1) {
        chosen = 1u;
    } else {
        /* Both voices active: protect a latched drone or anchor note_stack[0] so LH drone + RH melody works! */
        if (vslot[0].hold && !vslot[1].hold) chosen = 1u;
        else if (vslot[1].hold && !vslot[0].hold) chosen = 0u;
        else if (note_cnt >= 2u && vslot[0].note == note_stack[0]) chosen = 1u;
        else if (note_cnt >= 2u && vslot[1].note == note_stack[0]) chosen = 0u;
        else chosen = (vslot[1].age < vslot[0].age) ? 1u : 0u;
    }
    trigger_voice_slot(chosen, (uint8_t)note, v_vel, force_slur, any_gate_before);
    lead_voice = (uint8_t)chosen;
}

static void stop(uint32_t note) {
    uint32_t i;
    for (i = 0; i < note_cnt; i++) {
        if (note_stack[i] == (uint8_t)note) {
            for (; i + 1u < note_cnt; i++) {
                note_stack[i] = note_stack[i + 1u];
                note_vel[i]   = note_vel[i + 1u];
            }
            note_cnt--;
            break;
        }
    }

    if (set.voice_mode == VMODE_LAYER) {
        if ((vslot[0].live_gate && vslot[0].note == (uint8_t)note) ||
            (vslot[1].live_gate && vslot[1].note == (uint8_t)note)) {
            if (note_cnt > 0u) {
                uint8_t fn = note_stack[note_cnt - 1u];
                uint8_t fv = note_vel[note_cnt - 1u];
                trigger_voice_slot(0u, fn, fv, (set.pipe[0].legato & 1u) ? 1u : 0u, 1u);
                trigger_voice_slot(1u, fn, fv, (set.pipe[1].legato & 1u) ? 1u : 0u, 1u);
            } else {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    vslot[v].live_gate = 0u;
                    if (vslot[v].seq_gate && grv_clk.seq_note[v] != 0xFFu) {
                        trigger_voice_slot_ex(v, grv_clk.seq_note[v], 100u, 1u, 1u, 1u);
                    } else {
                        release_voice_slot(v);
                    }
                }
            }
        }
        return;
    }

    for (uint32_t v = 0u; v < NVOICES; v++) {
        if (vslot[v].live_gate && vslot[v].note == (uint8_t)note) {
            int32_t fallback = -1;
            uint32_t oth = 1u - v;
            for (int32_t k = (int32_t)note_cnt - 1; k >= 0; k--) {
                uint8_t cand = note_stack[k];
                if (set.voice_mode == VMODE_MONO || !(vslot[oth].live_gate && vslot[oth].note == cand)) {
                    fallback = k;
                    break;
                }
            }
            if (fallback >= 0) {
                trigger_voice_slot(v, note_stack[fallback], note_vel[fallback],
                                   (set.pipe[v].legato & 1u) ? 1u : 0u, 1u);
                lead_voice = (uint8_t)v;
            } else {
                vslot[v].live_gate = 0u;
                if (vslot[v].seq_gate && grv_clk.seq_note[v] != 0xFFu) {
                    trigger_voice_slot_ex(v, grv_clk.seq_note[v], 100u, 1u, 1u, 1u);
                } else {
                    release_voice_slot(v);
                    if (vslot[oth].gate || vslot[oth].hold) {
                        lead_voice = (uint8_t)oth;
                    }
                }
            }
        }
    }
}

static void all_off(void) {
    note_cnt = 0u;
    cc2_pa   = 0.0f;
    for (uint32_t v = 0u; v < NVOICES; v++) {
        vslot[v].gate          = 0u;
        vslot[v].live_gate     = 0u;
        vslot[v].seq_gate      = 0u;
        vslot[v].hold          = 0u;
        vslot[v].env_stage     = ENV_IDLE;
        vslot[v].lfo_env_stage = LFO_ENV_IDLE;
        vslot[v].env_lvl       = 0.0f;
        vslot[v].env_pa        = 0.0f;
        vslot[v].lfo_dly_ms     = 0.0f;
        vslot[v].lfo_env_lvl    = 0.0f;
        vslot[v].lfo_val        = 0.0f;
        vslot[v].sig_lfo        = 0.0f;
        vslot[v].sig_env        = 0.0f;
        vslot[v].sm_sig_lfo     = 0.0f;
        vslot[v].sm_sig_env     = 0.0f;
        vslot[v].mod_pitch_semi = 0.0f;
    }
    drone_hold = 0u;
}

static void aero_synth_note_on(uint8_t note, uint8_t vel, uint8_t force_slur) {
    play_ex(note, vel, force_slur);
}

static void aero_synth_note_off(uint8_t note) {
    stop(note);
}

static void aero_synth_all_off(void) {
    all_off();
}

/* Dedicated 2-Voice Sequencer routing: Track 0 -> Pipe 1 (Lead), Track 1 -> Pipe 2 (Bass) */
static void aero_seq_voice_on(uint8_t voice, uint8_t note, uint8_t vel, uint8_t force_slur) {
    if (voice >= NVOICES || note > 127u) return;
    uint8_t any_gate_before = (vslot[0].gate || vslot[1].gate) ? 1u : 0u;

    if (set.voice_mode == VMODE_MONO) {
        uint32_t solo_v = (set.edit_target == EDIT_PIPE2) ? 1u : 0u;
        uint32_t oth_v  = 1u - solo_v;
        if (vslot[oth_v].gate || vslot[oth_v].hold) {
            vslot[oth_v].seq_gate  = 0u;
            vslot[oth_v].live_gate = 0u;
            vslot[oth_v].hold      = 0u;
            release_voice_slot(oth_v);
        }
        if (voice != solo_v) return;
        if (vslot[solo_v].live_gate) {
            vslot[solo_v].seq_gate = 1u;
        } else {
            trigger_voice_slot_ex(solo_v, note, vel, force_slur, any_gate_before, 1u);
            lead_voice = (uint8_t)solo_v;
        }
        return;
    }

    if (vslot[voice].live_gate) {
        vslot[voice].seq_gate = 1u;
    } else {
        trigger_voice_slot_ex(voice, note, vel, force_slur, any_gate_before, 1u);
        if (set.edit_target == EDIT_BOTH && voice == 0u) lead_voice = 0u;
    }

    /* In LAYER mode, if Track 1 has no independent bass note on this step, layer Pipe 2 onto Track 0 */
    if (set.voice_mode == VMODE_LAYER && voice == 0u &&
        grv_clk.seq_note[1] == 0xFFu && set.grv.steps[1][grv_clk.cur_step].velocity == 0u) {
        if (vslot[1].live_gate) vslot[1].seq_gate = 1u;
        else trigger_voice_slot_ex(1u, note, vel, force_slur, any_gate_before, 1u);
    }
}

static void aero_seq_voice_off(uint8_t voice) {
    if (voice >= NVOICES) return;
    vslot[voice].seq_gate = 0u;
    release_voice_slot(voice);
    if (set.voice_mode == VMODE_LAYER && voice == 0u && grv_clk.seq_note[1] == 0xFFu && vslot[1].seq_gate) {
        vslot[1].seq_gate = 0u;
        release_voice_slot(1u);
    }
}

static void aero_trigger_click(uint8_t accent) {
    click_ph   = 0u;
    click_inc  = accent ? 233740360u : 155826907u; /* 2.4 kHz bar accent, 1.6 kHz beat */
    click_left = 265u; /* ~6 ms */
}

/* ---- MIDI Input & Lock-Free USB-MIDI Output Queue */
static void on_midi_cc(uint8_t cc, uint8_t val) {
    if (cc == 2u || cc == 11u) {
        /* CC2 Breath Control / CC11 Expression -> 0..1600 Pa with fine low-pressure curve */
        float u = (float)val * (1.0f / 127.0f);
        cc2_pa = 8000.0f * (0.08f * u + 0.92f * u * u);   /* x5 with the jet-drive operating point (see AERO_PA_MAX) */
    } else if (cc == 74u) {
        /* MPE / Timbre -> physical tonehole / body opening [0.00 .. 1.00] on focused pipe(s) */
        uint8_t mask = pipe_edit_mask();
        float ap = (float)val * (1.0f / 127.0f);
        for (uint32_t v = 0u; v < NVOICES; v++) {
            if ((mask >> v) & 1u) set.pipe[v].aperture = ap;
        }
        ui_geom_dirty |= mask;
    }
}

#define MIDI_NOTE(on, note, vel) do { \
    fm1_irq_off(); \
    uint8_t chg_ = grv_input_note(&set.grv, (uint8_t)seq_voice_idx(), (uint8_t)(on), (uint8_t)(note), (uint8_t)(vel), 0u); \
    fm1_irq_on(); \
    if (chg_) midi_grv_dirty = 1u; \
} while (0)
#define MIDI_CC(cc, val)         do { fm1_irq_off(); on_midi_cc((cc), (val)); fm1_irq_on(); } while (0)
#define MIDI_PROGRAM(p)          do { preset_pending = (uint8_t)((p) % NPRESET); } while (0)
#define MIDI_PANIC()             do { fm1_irq_off(); grv_panic_all(&set.grv); fm1_irq_on(); } while (0)
#include "kit_midi.h"

/* Lock-free SPSC MIDI-out queue so app_audio() never calls USB midi_send() from ISR */
static volatile uint32_t aero_mo_q[64];
static volatile uint32_t aero_mo_w, aero_mo_r;

static void aero_midi_note_out(uint8_t on, uint8_t note, uint8_t vel) {
    uint32_t w = aero_mo_w;
    if ((uint32_t)(w - aero_mo_r) < 64u) {
        aero_mo_q[w & 63u] = (uint32_t)(on ? 1u : 0u)
                           | ((uint32_t)(note & 127u) << 8)
                           | ((uint32_t)(on ? (vel & 127u) : 0u) << 16);
        __asm__ volatile("" ::: "memory");
        aero_mo_w = w + 1u;
    }
}

static void drain_midi_out(void) {
    while (aero_mo_r != aero_mo_w) {
        uint32_t pk  = aero_mo_q[aero_mo_r & 63u];
        aero_mo_r++;
        uint32_t on  = pk & 1u;
        uint32_t nt  = (pk >> 8) & 127u;
        uint32_t vel = (pk >> 16) & 127u;
        midi_send((on ? 0x90u : 0x80u) | midi_out_ch(), nt, vel);
    }
}

static int32_t click_sine(uint32_t ph) {
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x;
    int32_t y = (x * (32768 - ax)) >> 13;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}

/* ---- Control-Rate Modulation Scheduler & ALNK0 Audio ISR */
static uint32_t ctrl_vib_phase;
static uint8_t prev_lock_param = 0xFEu;
static uint8_t prev_lock_val = 0xFFu;
static uint8_t prev_lock_voice = 0xFFu;
static int32_t prev_pitch_s = 0x7FFFFFFF;
static uint32_t pitch_div_frames;

static uint8_t mod_dest_is_lfo(uint8_t d) {
    return (d == MOD_DEST_LFO_FREQ || d == MOD_DEST_LFO_DPTH || d == MOD_DEST_LFO_WAVE) ? 1u : 0u;
}

static uint8_t mod_dest_is_geom(uint8_t d) {
    return (d != MOD_DEST_OFF && d != MOD_DEST_PRESSURE &&
            d != MOD_DEST_MIC_POS && d != MOD_DEST_TURB &&
            d != MOD_DEST_JET_CONV && !mod_dest_is_lfo(d)) ? 1u : 0u;
}

/* Crystal-locked ARP + SEQ + Independent Dual-Pipe Breath ADSR + LFO + Physics control step */
static void audio_step_control(uint32_t nframes) {
    grv_step_audio(&set.grv, nframes);

    uint8_t eff_lock  = (grv_clk.playing && grv_lock_param < GRV_LOCK_COUNT) ? grv_lock_param : 0xFFu;
    uint8_t eff_lkv   = (eff_lock < GRV_LOCK_COUNT) ? grv_lock_voice : 0u;
    float lock_u = (float)grv_lock_val * (1.0f / 127.0f);

    ctrl_vib_phase += nframes * 535654u; /* ~5.5 Hz pitch mod-wheel LFO locked to 44.1 kHz */
    int32_t x = (int32_t)(ctrl_vib_phase >> 16);
    int32_t ax = x < 0 ? -x : x;
    int32_t lfo_q15 = (x * (32768 - ax)) >> 13;
    int32_t bend_s  = (midi_bend * BEND_RANGE) / 2;
    int32_t vib_s   = ((lfo_q15 * (int32_t)midi_mod * (int32_t)set.vib_pct) >> 18);
    int32_t pitch_s = bend_s + vib_s;

    float dt_f     = (float)nframes * (1000.0f / (float)FS);
    float mw_depth = ((float)midi_mod * (1.0f / 127.0f)) * ((float)set.vib_pct * 0.006f);

    pitch_div_frames += nframes;
    uint8_t ctrl_div_due = (pitch_div_frames >= 128u) ? 1u : 0u;
    if (ctrl_div_due) pitch_div_frames = 0u;
    uint8_t geom_mask = ui_geom_dirty;
    if (geom_mask) ui_geom_dirty = 0u;
    uint8_t lock_dirty = (eff_lock != prev_lock_param)
                       | (eff_lock < GRV_LOCK_COUNT && (grv_lock_val != prev_lock_val || eff_lkv != prev_lock_voice));
    uint8_t pitch_due  = (pitch_s != prev_pitch_s) && ctrl_div_due;
    if (lock_dirty || pitch_due) {
        prev_pitch_s    = pitch_s;
        prev_lock_param = eff_lock;
        prev_lock_val   = grv_lock_val;
        prev_lock_voice = eff_lkv;
    }

    uint8_t any_gh  = (vslot[0].gate || vslot[0].hold || vslot[1].gate || vslot[1].hold) ? 1u : 0u;
    uint32_t f_pipe = focus_pipe_idx();

    for (uint32_t v = 0u; v < NVOICES; v++) {
        AeroSlot *s = &vslot[v];
        const AeroPipePatch *pp = &set.pipe[v];
        uint8_t ref_idx         = (pp->ref_preset < NPRESET) ? pp->ref_preset : (pp->preset < NPRESET ? pp->preset : 0u);
        const AeroPreset *ref_p = &PRESETS[ref_idx];
        float sus               = (float)pp->sustain_pct * 0.01f;

        /* 1. Advance Breath ADSR envelope [0..1] */
        uint8_t hold_gate = (s->hold || (s->gate && set.breath_mode != BREATH_CC2)) ? 1u : 0u;
        if (hold_gate && (s->env_stage == ENV_IDLE || s->env_stage == ENV_REL)) {
            s->env_stage = ENV_ATK;
            s->awake     = 1u;
        } else if (!hold_gate && s->env_stage != ENV_IDLE && s->env_stage != ENV_REL) {
            if (pp->release_ms == 0u || s->env_lvl <= 0.001f) {
                s->env_lvl   = 0.0f;
                s->env_stage = ENV_IDLE;
            } else {
                s->env_rel_start = (s->env_lvl > 0.02f) ? s->env_lvl : 0.02f;
                s->env_stage = ENV_REL;
            }
        }

        if (s->env_stage == ENV_ATK) {
            if (pp->attack_ms == 0u) {
                s->env_lvl   = 1.0f;
                s->env_stage = ENV_DEC;
            } else {
                float tau = (float)pp->attack_ms * 0.45f;
                float a   = dt_f / (tau + dt_f);
                s->env_lvl += a * (1.12f - s->env_lvl);
                if (s->env_lvl >= 1.0f) {
                    s->env_lvl   = 1.0f;
                    s->env_stage = ENV_DEC;
                }
            }
        } else if (s->env_stage == ENV_DEC) {
            if (pp->decay_ms == 0u || s->env_lvl <= sus + 0.003f) {
                s->env_lvl   = sus;
                s->env_stage = ENV_SUS;
            } else {
                float tau = (float)pp->decay_ms * 0.33f;
                float a   = dt_f / (tau + dt_f);
                float tgt = sus - 0.015f * (1.0f - sus);
                s->env_lvl += a * (tgt - s->env_lvl);
                if (s->env_lvl <= sus + 0.003f) {
                    s->env_lvl   = sus;
                    s->env_stage = ENV_SUS;
                }
            }
        } else if (s->env_stage == ENV_SUS) {
            s->env_lvl += 0.08f * (sus - s->env_lvl);
        } else if (s->env_stage == ENV_REL) {
            if (pp->release_ms == 0u) {
                s->env_lvl   = 0.0f;
                s->env_stage = ENV_IDLE;
            } else {
                float tau = (float)pp->release_ms * 0.26f;
                float a   = dt_f / (tau + dt_f);
                s->env_lvl += a * (-0.02f - s->env_lvl);
                if (s->env_lvl <= 0.0f) {
                    s->env_lvl   = 0.0f;
                    s->env_stage = ENV_IDLE;
                }
            }
        } else {
            s->env_lvl = 0.0f;
        }

        /* 2. Advance LFO Delay + ADSR envelope [0..1] first so LFO params can be modulated */
        uint8_t cc2_idle_ok = (set.voice_mode == VMODE_LAYER) ? 1u : (v == f_pipe ? 1u : 0u);
        uint8_t cc2_for_v   = (cc2_pa > 0.1f && (s->gate || s->hold || (!any_gh && cc2_idle_ok))) ? 1u : 0u;
        if (cc2_for_v) s->awake = 1u;

        uint8_t lfo_gate = (hold_gate || (set.breath_mode == BREATH_CC2 && cc2_for_v)) ? 1u : 0u;
        if (lfo_gate && (s->lfo_env_stage == LFO_ENV_IDLE || s->lfo_env_stage == LFO_ENV_REL)) {
            start_lfo_env(s, pp, 0u);
        } else if (!lfo_gate && s->lfo_env_stage != LFO_ENV_IDLE && s->lfo_env_stage != LFO_ENV_REL) {
            if (pp->lfo_rel_ms == 0u || s->lfo_env_lvl <= 0.001f) {
                s->lfo_env_lvl   = 0.0f;
                s->lfo_env_stage = LFO_ENV_IDLE;
            } else {
                s->lfo_rel_start = (s->lfo_env_lvl > 0.02f) ? s->lfo_env_lvl : 0.02f;
                s->lfo_env_stage = LFO_ENV_REL;
            }
        }

        float lfo_sus = (float)pp->lfo_sus_pct * 0.01f;
        if (s->lfo_env_stage == LFO_ENV_DLY) {
            if (s->lfo_env_lvl > 0.0f) {
                float a_d = dt_f / (6.0f + dt_f);
                s->lfo_env_lvl -= a_d * s->lfo_env_lvl;
                if (s->lfo_env_lvl < 0.002f) s->lfo_env_lvl = 0.0f;
            }
            s->lfo_dly_ms += dt_f;
            if (s->lfo_dly_ms >= (float)pp->lfo_delay_ms) {
                s->lfo_env_lvl = 0.0f;
                if (pp->lfo_atk_ms == 0u) {
                    s->lfo_env_lvl   = 1.0f;
                    s->lfo_env_stage = LFO_ENV_DEC;
                } else {
                    s->lfo_env_stage = LFO_ENV_ATK;
                }
            } else {
                goto lfo_env_done;
            }
        }
        if (s->lfo_env_stage == LFO_ENV_ATK) {
            if (pp->lfo_atk_ms == 0u) {
                s->lfo_env_lvl   = 1.0f;
                s->lfo_env_stage = LFO_ENV_DEC;
            } else {
                float tau = (float)pp->lfo_atk_ms * 0.45f;
                float a   = dt_f / (tau + dt_f);
                s->lfo_env_lvl += a * (1.12f - s->lfo_env_lvl);
                if (s->lfo_env_lvl >= 1.0f) {
                    s->lfo_env_lvl   = 1.0f;
                    s->lfo_env_stage = LFO_ENV_DEC;
                }
            }
        } else if (s->lfo_env_stage == LFO_ENV_DEC) {
            if (pp->lfo_dec_ms == 0u || s->lfo_env_lvl <= lfo_sus + 0.002f) {
                s->lfo_env_lvl   = lfo_sus;
                s->lfo_env_stage = LFO_ENV_SUS;
            } else {
                float tau = (float)pp->lfo_dec_ms * 0.33f;
                float a   = dt_f / (tau + dt_f);
                float tgt = lfo_sus - 0.015f * (1.0f - lfo_sus);
                s->lfo_env_lvl += a * (tgt - s->lfo_env_lvl);
                if (s->lfo_env_lvl <= lfo_sus + 0.002f) {
                    s->lfo_env_lvl   = lfo_sus;
                    s->lfo_env_stage = LFO_ENV_SUS;
                }
            }
        } else if (s->lfo_env_stage == LFO_ENV_SUS) {
            s->lfo_env_lvl += 0.08f * (lfo_sus - s->lfo_env_lvl);
        } else if (s->lfo_env_stage == LFO_ENV_REL) {
            if (pp->lfo_rel_ms == 0u) {
                s->lfo_env_lvl   = 0.0f;
                s->lfo_env_stage = LFO_ENV_IDLE;
            } else {
                float tau = (float)pp->lfo_rel_ms * 0.26f;
                float a   = dt_f / (tau + dt_f);
                s->lfo_env_lvl += a * (-0.02f - s->lfo_env_lvl);
                if (s->lfo_env_lvl <= 0.0f) {
                    s->lfo_env_lvl   = 0.0f;
                    s->lfo_env_stage = LFO_ENV_IDLE;
                }
            }
        } else {
            s->lfo_env_lvl = 0.0f;
        }
    lfo_env_done:;

        /* 3. Modulate LFO oscillator (FREQ / DPTH / WAVE) & compute dual modulation buses */
        uint8_t ld     = (pp->lfo_dest < MOD_DEST_COUNT) ? pp->lfo_dest : MOD_DEST_PRESSURE;
        uint8_t ed     = (pp->env_dest < MOD_DEST_COUNT) ? pp->env_dest : MOD_DEST_OFF;
        float env_amt  = (float)pp->env_mod_pct * 0.01f;
        float sig_env  = (ed != MOD_DEST_OFF) ? (env_amt * s->lfo_env_lvl) : 0.0f;
        float base_d   = (float)pp->lfo_depth_pct * 0.01f;
        float eff_lfo_depth, lfo_mod_depth;
        if (ed == MOD_DEST_LFO_DPTH) {
            float d0 = clampf_ui(base_d + mw_depth, 0.0f, 1.0f);
            float d1 = clampf_ui(base_d + env_amt + mw_depth, 0.0f, 1.0f);
            eff_lfo_depth = (d1 > d0) ? d1 : d0;
            lfo_mod_depth = clampf_ui(base_d + sig_env + mw_depth, 0.0f, 1.0f);
        } else {
            eff_lfo_depth = clampf_ui(base_d + mw_depth, 0.0f, 1.0f);
            lfo_mod_depth = clampf_ui(base_d * s->lfo_env_lvl + mw_depth, 0.0f, 1.0f);
        }
        float prev_self_lfo = lfo_mod_depth * s->lfo_val;
        if (ld == MOD_DEST_LFO_DPTH) {
            lfo_mod_depth = clampf_ui(lfo_mod_depth * (1.0f + 0.85f * prev_self_lfo), 0.0f, 1.0f);
        }

        float freq_mod = ((ed == MOD_DEST_LFO_FREQ) ? sig_env : 0.0f)
                       + ((ld == MOD_DEST_LFO_FREQ) ? prev_self_lfo : 0.0f);
        float rate_hz = eval_lfo_rate_hz((float)pp->lfo_rate_d10 * 0.1f, freq_mod);

        float wave_mod = ((ed == MOD_DEST_LFO_WAVE) ? sig_env : 0.0f)
                       + ((ld == MOD_DEST_LFO_WAVE) ? prev_self_lfo : 0.0f);
        float eff_shape = clampf_ui((float)pp->lfo_shape + wave_mod * 4.0f, 0.0f, (float)(NLFO_SHAPE - 1));

        s->lfo_phase += rate_hz * (dt_f * 0.001f);
        if (s->lfo_phase >= 1.0f) {
            s->lfo_phase -= (float)(int32_t)s->lfo_phase;
            uint32_t r = s->lfo_rng ? s->lfo_rng : (0x9E3779B9u ^ (v * 0x517CC1B7u));
            r ^= r << 13;
            r ^= r >> 17;
            r ^= r << 5;
            s->lfo_rng     = r;
            s->lfo_rnd_tgt = (float)((int32_t)r) * 4.65661287e-10f;
        }
        float rnd_slew = clampf_ui(dt_f * rate_hz * 0.012f, 0.02f, 0.45f);
        s->lfo_rnd_cur += rnd_slew * (s->lfo_rnd_tgt - s->lfo_rnd_cur);

        float lv          = eval_lfo_wave_morph(eff_shape, s->lfo_phase, s->lfo_rnd_cur);
        float raw_sig_lfo = (ld != MOD_DEST_OFF) ? (lfo_mod_depth * lv) : 0.0f;
        if (ld != s->prev_lfo_dest) {
            s->prev_lfo_dest = ld;
            s->dest_ramp_lfo = 0.0f;
            s->sm_sig_lfo    = 0.0f;
        } else {
            s->dest_ramp_lfo += 0.075f * (1.0f - s->dest_ramp_lfo);
        }
        if (ed != s->prev_env_dest) {
            s->prev_env_dest = ed;
            s->dest_ramp_env = 0.0f;
            s->sm_sig_env    = 0.0f;
        } else {
            s->dest_ramp_env += 0.075f * (1.0f - s->dest_ramp_env);
        }
        s->sm_sig_lfo += 0.34f * (raw_sig_lfo * s->dest_ramp_lfo - s->sm_sig_lfo);
        s->sm_sig_env += 0.34f * (sig_env     * s->dest_ramp_env - s->sm_sig_env);
        float sig_lfo = s->sm_sig_lfo;
        float mod_env = s->sm_sig_env;

        float eff_aperture = pp->aperture;
        float eff_window   = pp->window_mm;
        float eff_loss     = pp->wall_loss;
        float eff_offset   = pp->labium_offset;
        float eff_drive    = pp->drive_scale;
        float eff_thick    = pp->wall_thick_mm;
        float eff_rad_mix  = pp->rad_mix;
        float eff_turb     = (float)pp->turb_pct * 0.01f;
        float eff_flue     = pp->flue_scale;
        float eff_vortex   = pp->vortex_scale;
        float eff_kh       = pp->kh_gain;
        float eff_bore_d   = pp->bore_scale;
        float eff_vc       = pp->vc_ratio;
        float eff_formant  = pp->formant_scale;
        float eff_body_q   = pp->body_q_scale;
        float eff_body_mix = (float)pp->body_mix_pct * 0.01f;
        float eff_taper    = (pp->bore_taper > 0.05f) ? pp->bore_taper : 1.00f;
        float eff_lattice  = (float)pp->hole_lattice_pct * 0.01f;
        float eff_embouch  = (float)pp->embouchure_pct * 0.01f;
        float eff_warmth   = (float)pp->breath_warmth_pct * 0.01f;

        if (eff_lock < GRV_LOCK_COUNT && (eff_lkv == 0u || eff_lkv == (uint8_t)(v + 1u))) {
            if (eff_lock == GRV_LOCK_OPENING)        eff_aperture = lock_u;
            else if (eff_lock == GRV_LOCK_WINDOW)    eff_window   = ref_p->window_mm * (WINDOW_FACTOR_MIN + (WINDOW_FACTOR_MAX - WINDOW_FACTOR_MIN) * lock_u);
            else if (eff_lock == GRV_LOCK_DAMPING)   eff_loss     = lock_u;
            else if (eff_lock == GRV_LOCK_VOICING)   eff_offset   = -2.50f + 5.00f * lock_u;
            else if (eff_lock == GRV_LOCK_DRIVE)     eff_drive    = 12.0f * lock_u * lock_u;
            else if (eff_lock == GRV_LOCK_WALL_THK)  eff_thick    = 2.0f + 10.0f * lock_u;
            else if (eff_lock == GRV_LOCK_MIC_POS)   eff_rad_mix  = lock_u;
            else if (eff_lock == GRV_LOCK_TURB)      eff_turb     = 3.0f * lock_u;
            else if (eff_lock == GRV_LOCK_VORTEX)    eff_vortex   = 0.15f + 2.85f * lock_u;
            else if (eff_lock == GRV_LOCK_BORE_D)    eff_bore_d   = 0.50f + 2.10f * lock_u;
            else if (eff_lock == GRV_LOCK_FORMANT)   eff_formant  = 0.40f + 2.10f * lock_u;
            else if (eff_lock == GRV_LOCK_BODY_MIX)  eff_body_mix = 1.50f * lock_u;
            else if (eff_lock == GRV_LOCK_TAPER)     eff_taper    = 0.25f + 1.95f * lock_u;
            else if (eff_lock == GRV_LOCK_TONEHOLE)  eff_lattice  = lock_u;
            else if (eff_lock == GRV_LOCK_EMBOUCH)   eff_embouch  = lock_u;
        }

        float press_mod     = ((ld == MOD_DEST_OFF || mod_dest_is_lfo(ld)) && mw_depth > 0.0f) ? (mw_depth * lv) : 0.0f;
        float ap_mod        = 0.0f;
        int32_t pitch_mod_s = 0;
        for (uint32_t mb = 0u; mb < 2u; mb++) {
            uint8_t dst = (mb == 0u) ? ld : ed;
            float sig   = (mb == 0u) ? sig_lfo : mod_env;
            if (dst == MOD_DEST_OFF || (sig > -1.0e-5f && sig < 1.0e-5f)) continue;
            if (dst == MOD_DEST_PRESSURE)      press_mod   += sig;
            else if (dst == MOD_DEST_OPENING)  ap_mod      += sig;
            else if (dst == MOD_DEST_WINDOW)   eff_window   = clampf_ui(eff_window * ((sig >= 0.0f) ? (1.0f + sig) : (1.0f / (1.0f - sig))),
                                                                     WINDOW_FACTOR_MIN * ref_p->window_mm, WINDOW_FACTOR_MAX * ref_p->window_mm);   /* x0.5..x2 at full depth */
            else if (dst == MOD_DEST_BORE_D)   eff_bore_d   = clampf_ui(eff_bore_d + sig * 1.00f, 0.50f, 2.60f);
            else if (dst == MOD_DEST_VOICING)  eff_offset   = clampf_ui(eff_offset + sig * 1.80f, -2.50f, 2.50f);
            else if (dst == MOD_DEST_PITCH)    pitch_mod_s += (int32_t)(sig * (12.0f * 4096.0f));
            else if (dst == MOD_DEST_FORMANT)  eff_formant  = clampf_ui(eff_formant * (1.0f + sig * (sig >= 0.0f ? 1.0f : 0.55f)), 0.40f, 2.50f);
            else if (dst == MOD_DEST_BODY_Q)   eff_body_q   = clampf_ui(eff_body_q + sig * 1.80f, 0.25f, 3.50f);
            else if (dst == MOD_DEST_BODY_MIX) eff_body_mix = clampf_ui(eff_body_mix + sig * 1.00f, 0.0f, 1.50f);
            else if (dst == MOD_DEST_WALL_THK) eff_thick    = clampf_ui(eff_thick + sig * 5.0f, 2.0f, 12.0f);
            else if (dst == MOD_DEST_MIC_POS)  eff_rad_mix  = clampf_ui(eff_rad_mix + sig * 0.80f, 0.0f, 1.0f);
            else if (dst == MOD_DEST_TURB)     eff_turb     = clampf_ui(eff_turb + sig * 2.00f, 0.0f, 3.00f);
            else if (dst == MOD_DEST_FLUE)     eff_flue     = clampf_ui(eff_flue + sig * 0.90f, 0.40f, 2.20f);
            else if (dst == MOD_DEST_VORTEX)   eff_vortex   = clampf_ui(eff_vortex + sig * 1.50f, 0.15f, 3.00f);
            else if (dst == MOD_DEST_KH_GAIN)  eff_kh       = clampf_ui(eff_kh + sig * 1.10f, 0.35f, 2.50f);
            else if (dst == MOD_DEST_DAMPING)  eff_loss     = clampf_ui(eff_loss + sig * 0.75f, 0.0f, 1.0f);
            else if (dst == MOD_DEST_JET_CONV) eff_vc       = clampf_ui(eff_vc + sig * 0.18f, 0.22f, 0.58f);
            else if (dst == MOD_DEST_TAPER)    eff_taper    = clampf_ui(eff_taper + sig * 0.85f, 0.25f, 2.20f);
            else if (dst == MOD_DEST_TONEHOLE) eff_lattice  = clampf_ui(eff_lattice + sig * 0.85f, 0.0f, 1.0f);
            else if (dst == MOD_DEST_EMBOUCH)  eff_embouch  = clampf_ui(eff_embouch + sig * 0.85f, 0.0f, 1.0f);
        }
        if (ap_mod != 0.0f) {
            float abs_ap = (ap_mod < 0.0f) ? -ap_mod : ap_mod;
            float ap_sc  = 0.06f + 0.50f * eff_aperture + 0.24f * abs_ap;
            eff_aperture = clampf_ui(eff_aperture + ap_mod * ap_sc, 0.0f, 1.0f);
        }

        int32_t raw_note     = (int32_t)s->note + (int32_t)pp->semi_ofs;
        uint8_t eff_note     = (raw_note < 0) ? 0u : (raw_note > 127) ? 127u : (uint8_t)raw_note;
        int32_t rem_semi     = raw_note - (int32_t)eff_note;
        int32_t pipe_pitch_s = pitch_s + pitch_mod_s + rem_semi * 4096 + ((int32_t)pp->cent_ofs * 4096) / 100;
        float pipe_factor    = (pipe_pitch_s != 0) ? ((float)pitch_q16(pipe_pitch_s) * (1.0f / 65536.0f)) : 1.0f;
        float note_hz        = MIDI_FREQ_HZ[eff_note] * pipe_factor;
        s->eff_note          = eff_note;

        float base_drive_pa;
        if (set.breath_mode == BREATH_FIXED) {
            base_drive_pa = clampf_ui(eff_drive * 500.0f, 0.0f, AERO_PA_MAX);
        } else {
            uint8_t ap_mod_on = ((ld == MOD_DEST_OPENING && sig_lfo != 0.0f) ||
                                 (ed == MOD_DEST_OPENING && mod_env != 0.0f)) ? 1u : 0u;
            float d_ap = eff_aperture - s->prev_finger_ap;
            if (d_ap < 0.0f) d_ap = -d_ap;
            float ap_tol = 0.002f + 0.015f * eff_aperture;
            uint8_t ap_chg = ap_mod_on ? (ctrl_div_due && d_ap > ap_tol) : (d_ap > 1.0e-5f);
            float d_ref_ap = eff_aperture - ref_p->aperture;
            if (d_ref_ap < 0.0f) d_ref_ap = -d_ref_ap;
            if (d_ref_ap <= 1.0e-5f) {
                s->finger_ratio       = 1.0f;
                s->prev_finger_ap     = eff_aperture;
                s->prev_finger_note   = eff_note;
                s->prev_finger_preset = ref_idx;
            } else if (((geom_mask >> v) & 1u) || ap_chg || eff_note != s->prev_finger_note || ref_idx != s->prev_finger_preset) {
                AeroParams fp;
                aero_params_default(&fp);
                fp.target_freq_hz = MIDI_FREQ_HZ[eff_note];
                fp.aperture_ratio = eff_aperture;
                fp.neck_ratio     = (ref_idx == 16u) ? 0.42f : 0.0f;
                fp.ref_aperture   = ref_p->aperture;
                fp.ref_window_mm  = ref_p->window_mm;
                fp.ref_wall_mm    = ref_p->wall_thick_mm;
                fp.ref_bore_scale = ref_p->bore_scale;
                fp.ref_offset     = ref_p->labium_offset;
                fp.ref_taper      = ref_p->bore_taper;
                fp.ref_lattice    = (float)ref_p->hole_lattice_pct * 0.01f;
                fp.ref_embouchure = (float)ref_p->embouchure_pct * 0.01f;
                fp.ref_vortex     = ref_p->vortex_scale;
                s->finger_ratio       = aero_fingering_ratio(&fp, voices[v].fs_os);
                s->prev_finger_ap     = eff_aperture;
                s->prev_finger_note   = eff_note;
                s->prev_finger_preset = ref_idx;
            }
            float vj_nom  = (note_hz * s->finger_ratio * (ref_p->window_mm * aero_window_scale(note_hz) * 0.001f)) / AERO_ST_NOM; /* jet-drive operating point, family-scaled window */
            base_drive_pa = clampf_ui(0.602f * vj_nom * vj_nom * eff_drive, 0.0f, AERO_PA_MAX);
        }

        float sens      = (float)pp->vel_sens * 0.01f;
        float vnorm     = (float)s->vel * (1.0f / 127.0f);
        float vel_scale = s->hold ? 1.0f : ((1.0f - 0.80f * sens) + (0.80f * sens) * vnorm);
        float peak_pa   = clampf_ui(base_drive_pa * vel_scale, 0.0f, AERO_PA_MAX);
        s->env_pa       = clampf_ui(s->env_lvl * peak_pa, 0.0f, AERO_PA_MAX);

        float use_cc2 = cc2_for_v ? cc2_pa : 0.0f;
        float base_pa = (set.breath_mode == BREATH_CC2)
                      ? use_cc2
                      : (use_cc2 > s->env_pa ? use_cc2 : s->env_pa);
        float mod_pa  = clampf_ui(base_pa * (1.0f + press_mod), 0.0f, AERO_PA_MAX);

        s->params.target_freq_hz = note_hz;
        s->params.aperture_ratio = eff_aperture;
        s->params.window_mm      = eff_window;
        s->params.breath_pa      = mod_pa;
        s->params.wall_loss      = eff_loss;
        s->params.labium_offset  = eff_offset;
        s->params.wall_thick_mm  = eff_thick;
        s->params.rad_mix        = eff_rad_mix;
        s->params.turb_scale     = eff_turb;
        s->params.flue_scale     = eff_flue;
        s->params.vortex_scale   = eff_vortex;
        s->params.kh_gain        = eff_kh;
        s->params.bore_scale     = eff_bore_d;
        s->params.vc_ratio       = eff_vc;
        s->params.gas_rho        = pp->gas_rho;
        s->params.air_temp_c     = pp->air_temp_c;
        s->params.body_material  = pp->body_material;
        s->params.formant_scale  = eff_formant;
        s->params.body_q_scale   = eff_body_q;
        s->params.body_mix       = eff_body_mix;
        s->params.bore_taper     = eff_taper;
        s->params.hole_lattice   = eff_lattice;
        s->params.embouchure     = eff_embouch;
        s->params.breath_warmth  = eff_warmth;
        s->params.neck_ratio     = (ref_idx == 16u) ? 0.42f : 0.0f;
        s->params.ref_aperture   = ref_p->aperture;
        s->params.ref_window_mm  = ref_p->window_mm;
        s->params.ref_wall_mm    = ref_p->wall_thick_mm;
        s->params.ref_bore_scale = ref_p->bore_scale;
        s->params.ref_offset     = ref_p->labium_offset;
        s->params.ref_taper      = ref_p->bore_taper;
        s->params.ref_lattice    = (float)ref_p->hole_lattice_pct * 0.01f;
        s->params.ref_embouchure = (float)ref_p->embouchure_pct * 0.01f;
        s->params.ref_vortex     = ref_p->vortex_scale;

        s->peak_pa        = peak_pa;
        s->base_pa        = base_pa;
        s->lfo_val         = lv;
        s->eff_lfo_depth   = eff_lfo_depth;
        s->lfo_mod_depth   = lfo_mod_depth;
        s->eff_lfo_rate_hz = rate_hz;
        s->eff_lfo_shape   = eff_shape;
        s->sig_lfo        = sig_lfo;
        s->sig_env        = mod_env;
        s->mod_pitch_semi = (float)pitch_mod_s * (1.0f / 4096.0f);
        s->eff_drive      = eff_drive;

        float cur_geom_lfo = mod_dest_is_geom(ld) ? sig_lfo : 0.0f;
        float cur_geom_env = mod_dest_is_geom(ed) ? mod_env : 0.0f;
        float dg_lfo       = cur_geom_lfo - s->prev_geom_lfo;
        float dg_env       = cur_geom_env - s->prev_geom_env;
        if (dg_lfo < 0.0f) dg_lfo = -dg_lfo;
        if (dg_env < 0.0f) dg_env = -dg_env;
        uint8_t geom_mod_due = 0u;
        if (cur_geom_lfo == 0.0f && cur_geom_env == 0.0f) {
            if (s->prev_geom_lfo != 0.0f || s->prev_geom_env != 0.0f) geom_mod_due = 1u;
        } else if (s->awake && ctrl_div_due && (dg_lfo > 1.0e-4f || dg_env > 1.0e-4f)) {
            geom_mod_due = 1u;
        }

        uint8_t v_dirty = ((geom_mask >> v) & 1u) | lock_dirty | pitch_due | geom_mod_due
                        | (eff_note != s->prev_ctrl_note) | s->snap_silent;
        if (v_dirty) {
            s->prev_ctrl_note = eff_note;
            s->prev_geom_lfo  = cur_geom_lfo;
            s->prev_geom_env  = cur_geom_env;
            aero_voice_compute_targets(&s->params, voices[v].fs_os, &voices[v].targets);
            voices[v].targets.stereo_sep *= (float)set.stereo_pct * 0.01f;
            if (s->snap_silent) {
                uint32_t saved_rng = voices[v].rng_state;
                aero_voice_reset(&voices[v]);
                voices[v].rng_state = saved_rng;
                aero_voice_snap_smoothed(&voices[v]);
                voices[v].sm_breath_pa = 0.0f;
                s->snap_silent = 0u;
            }
        } else if (s->awake) {
            voices[v].targets.turb_gain = 0.064f * eff_turb; /* same gain as aero_voice_compute_targets */
            voices[v].targets.rad_mix   = eff_rad_mix;
            voices[v].targets.vc_ratio  = eff_vc;
            aero_voice_update_breath_fast(&voices[v], mod_pa);
        }
    }
}

/* ---- Audio ISR (ALNK0, 44.1 kHz, 256 stereo frames) */
static float bus_lim_env = 0.82f;

static void app_audio(int32_t *out, uint32_t n) {
    if (!audio_ready) return;
#ifndef DINGHY_HOST
    uint32_t t0 = fm1_ticks();
#endif
    /* Hard real-time DMA safety guard (5,805 us budget): only shed if previous block exceeded 5,550 us */
    if (last_audio_us > 5550u && vslot[0].awake && vslot[1].awake) {
        uint32_t shed = (vslot[0].hold && !vslot[1].hold) ? 1u
                      : (vslot[1].hold && !vslot[0].hold) ? 0u
                      : ((vslot[0].age <= vslot[1].age) ? 0u : 1u);
        vslot[shed].live_gate = 0u;
        vslot[shed].seq_gate  = 0u;
        vslot[shed].hold      = 0u;
        release_voice_slot(shed);
    }

    float buf0_l[64], buf0_r[64], buf1_l[64], buf1_r[64];
    float lim_env = bus_lim_env;
    if (is_bad_f32_ui(lim_env) || lim_env < 0.82f) lim_env = 0.82f;
    int32_t vol = cur_vol_q15;
    uint32_t done = 0u;
    while (done < n) {
        uint32_t chunk = n - done;
        if (chunk > 64u) chunk = 64u;
        audio_step_control(chunk);

        uint8_t w0 = vslot[0].awake;
        uint8_t w1 = vslot[1].awake;
#ifndef DINGHY_HOST
        /* Intra-block emergency DMA guard (5,805 us budget, FM1_TICKS_PER_US = 24):
         * only triggers if elapsed time exceeds 5,450 us on the final chunk. */
        if (w0 && w1 && done >= 192u && (uint32_t)(fm1_ticks() - t0) > (5450u * FM1_TICKS_PER_US)) {
            uint32_t shed = (vslot[0].hold && !vslot[1].hold) ? 1u
                          : (vslot[1].hold && !vslot[0].hold) ? 0u
                          : ((vslot[0].age <= vslot[1].age) ? 0u : 1u);
            vslot[shed].live_gate = 0u;
            vslot[shed].seq_gate  = 0u;
            vslot[shed].hold      = 0u;
            release_voice_slot(shed);
        }
#endif
        if (w0) {
            aero_voice_process_block_stereo_f32(&voices[0], buf0_l, buf0_r, chunk);
            if (vslot[0].env_stage == ENV_IDLE && vslot[0].params.breath_pa <= 0.001f && voices[0].telemetry.rms < 1.0e-5f) {
                if (++vslot[0].quiet_blocks >= 8u) {
                    vslot[0].awake = 0u;
                    voices[0].telemetry.rms = 0.0f;
                    voices[0].telemetry.meas_freq_hz = 0.0f;
                }
            } else {
                vslot[0].quiet_blocks = 0u;
            }
        }
        if (w1) {
            aero_voice_process_block_stereo_f32(&voices[1], buf1_l, buf1_r, chunk);
            if (vslot[1].env_stage == ENV_IDLE && vslot[1].params.breath_pa <= 0.001f && voices[1].telemetry.rms < 1.0e-5f) {
                if (++vslot[1].quiet_blocks >= 8u) {
                    vslot[1].awake = 0u;
                    voices[1].telemetry.rms = 0.0f;
                    voices[1].telemetry.meas_freq_hz = 0.0f;
                }
            } else {
                vslot[1].quiet_blocks = 0u;
            }
        }

        if (w0 || w1) {
            const float st_w  = clampf_ui((float)set.stereo_pct * 0.01f, 0.0f, 1.50f);
            const float p_near = 0.93f + 0.09f * st_w;
            const float p_far  = 0.93f - 0.09f * st_w;
            for (uint32_t i = 0; i < chunk; i++) {
                float l0 = (w0 && !is_bad_f32_ui(buf0_l[i])) ? buf0_l[i] : 0.0f;
                float r0 = (w0 && !is_bad_f32_ui(buf0_r[i])) ? buf0_r[i] : 0.0f;
                float l1 = (w1 && !is_bad_f32_ui(buf1_l[i])) ? buf1_l[i] : 0.0f;
                float r1 = (w1 && !is_bad_f32_ui(buf1_r[i])) ? buf1_r[i] : 0.0f;
                if (st_w < 0.999f) {
                    float m0 = 0.5f * (l0 + r0);
                    float m1 = 0.5f * (l1 + r1);
                    l0 = m0 + st_w * (l0 - m0);
                    r0 = m0 + st_w * (r0 - m0);
                    l1 = m1 + st_w * (l1 - m1);
                    r1 = m1 + st_w * (r1 - m1);
                }
                /* Physical head-to-foot inter-port TOF stereo + dual-pipe stage placement */
                float sl = p_near * l0 + p_far  * l1;
                float sr = p_far  * r0 + p_near * r1;
                float pk = (sl < 0.0f) ? -sl : sl;
                float ar = (sr < 0.0f) ? -sr : sr;
                if (ar > pk) pk = ar;
                if (pk > lim_env) {
                    lim_env += 0.35f * (pk - lim_env);
                } else {
                    lim_env += 0.00055f * (0.82f - lim_env);
                }
                if (lim_env > 0.8201f) {
                    float g = 0.82f / lim_env;
                    sl *= g;
                    sr *= g;
                }
                if (sl >  0.85f) sl =  0.85f + 0.14f * fast_tanh_ui((sl - 0.85f) * (1.0f / 0.14f));
                if (sl < -0.85f) sl = -0.85f - 0.14f * fast_tanh_ui((-sl - 0.85f) * (1.0f / 0.14f));
                if (sr >  0.85f) sr =  0.85f + 0.14f * fast_tanh_ui((sr - 0.85f) * (1.0f / 0.14f));
                if (sr < -0.85f) sr = -0.85f - 0.14f * fast_tanh_ui((-sr - 0.85f) * (1.0f / 0.14f));
                int32_t ql = (((int32_t)(sl * 32767.0f)) * vol) >> 15;
                int32_t qr = (((int32_t)(sr * 32767.0f)) * vol) >> 15;
                out[2u * (done + i)     ] += ql;
                out[2u * (done + i) + 1u] += qr;
            }
        } else {
            lim_env = 0.82f;
        }
        done += chunk;
    }
    bus_lim_env = lim_env;
    uint32_t cl = click_left;
    if (cl > 0u) {
        uint32_t ci = click_inc;
        for (uint32_t i = 0; i < n && cl > 0u; i++, cl--) {
            click_ph += ci;
            int32_t cs = (((click_sine(click_ph) * (int32_t)cl) >> 10) * vol) >> 15;
            out[2u * i     ] += cs;
            out[2u * i + 1u] += cs;
        }
        click_left = cl;
    }
    uint8_t mute_req = flash_mute_req;
    int32_t ff = flash_fade_q15;
    if (mute_req || ff < 32768) {
        for (uint32_t i = 0; i < n; i++) {
            if (mute_req) {
                ff -= 128;
                if (ff < 0) ff = 0;
            } else {
                ff += 128;
                if (ff > 32768) ff = 32768;
            }
            out[2u * i     ] = (out[2u * i     ] * ff) >> 15;
            out[2u * i + 1u] = (out[2u * i + 1u] * ff) >> 15;
        }
        flash_fade_q15 = ff;
        if (mute_req && ff == 0 && flash_muted_halves < 250u) {
            flash_muted_halves++;
        }
    }
#ifndef DINGHY_HOST
    last_audio_us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
#endif
}

static void app_idle(void) {
    if (idle_ok) {
        midi_poll(1);
        drain_midi_out();
    }
}

#endif /* AERO_SYNTH_H */
