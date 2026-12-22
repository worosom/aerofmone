/* SPDX-License-Identifier: GPL-3.0-only */
/* Rotary encoder handlers across all pages & subpages for AeroFM-1. */
#ifndef AERO_INPUT_ENC_H
#define AERO_INPUT_ENC_H

#include "aero_input_btns.h"

static void handle_panel_encoders(AeroAppState *app, uint32_t now,
                                  uint8_t *out_param_mask, uint8_t *out_preset_load_mask) {
    uint8_t param_mask = 0u, preset_load_mask = 0u;
    uint32_t page = app->page;
    int32_t e;

    if ((e = fm1_enc_take(ENC_SELECT)) != 0) {
        if (page == PAGE_SEQ_ACT) {
            int32_t na = (int32_t)act_cursor + e;
            if (na < 0) na = 0;
            if (na >= (int32_t)GRV_ACT_COUNT) na = (int32_t)GRV_ACT_COUNT - 1;
            act_cursor = (uint8_t)na;
            act_confirm = 0u;
        } else {
            int32_t nt = ((int32_t)set.edit_target + e) % 3;
            if (nt < 0) nt += 3;
            fm1_irq_off();
            set.edit_target = (uint8_t)nt;
            if (nt == EDIT_PIPE1) lead_voice = 0u;
            else if (nt == EDIT_PIPE2) lead_voice = 1u;
            if (set.voice_mode == VMODE_MONO) {
                uint32_t sv = (set.edit_target == EDIT_PIPE2) ? 1u : 0u;
                uint32_t ov = 1u - sv;
                if (vslot[ov].gate || vslot[ov].hold) {
                    uint8_t hn = vslot[ov].note, hv = vslot[ov].vel;
                    uint8_t hh = vslot[ov].hold, hg = vslot[ov].live_gate;
                    vslot[ov].live_gate = 0u;
                    vslot[ov].seq_gate  = 0u;
                    vslot[ov].hold      = 0u;
                    release_voice_slot(ov);
                    if (hg) trigger_voice_slot(sv, hn, hv, 0u, 0u);
                    else if (grv_clk.playing && grv_clk.seq_note[sv] != 0xFFu) {
                        trigger_voice_slot_ex(sv, grv_clk.seq_note[sv], 100u, 1u, 0u, 1u);
                    }
                    if (hh) {
                        vslot[sv].note = hn;
                        vslot[sv].eff_note = pipe_eff_note(hn, set.pipe[sv].semi_ofs);
                        vslot[sv].vel  = hv ? hv : 100u;
                        vslot[sv].hold = 1u;
                        vslot[sv].awake = 1u;
                        vslot[sv].quiet_blocks = 0u;
                        if (vslot[sv].env_stage == ENV_IDLE || vslot[sv].env_stage == ENV_REL) {
                            vslot[sv].env_stage = ENV_ATK;
                        }
                    }
                    lead_voice = (uint8_t)sv;
                } else if (grv_clk.playing && grv_clk.seq_note[sv] != 0xFFu) {
                    trigger_voice_slot_ex(sv, grv_clk.seq_note[sv], 100u, 1u, 0u, 1u);
                    lead_voice = (uint8_t)sv;
                }
            }
            fm1_irq_on();
            app->dirty = 1u; app->t_change = now;
        }
        app->ui_dirty = 1u;
    }

    uint8_t emask   = pipe_edit_mask();
    uint32_t fp_idx = focus_pipe_idx();

    if ((e = fm1_enc_take(ENC_PRESETS)) != 0) {
        if (page == PAGE_SEQ || page == PAGE_SEQ_ACT) {
            if (grv_step_follow && grv_clk.playing) grv_cursor = grv_clk.cur_step;
            int32_t nc = (int32_t)grv_cursor + e;
            if (nc < 0) nc = 0;
            if (nc >= (int32_t)set.grv.seq_len) nc = (int32_t)set.grv.seq_len - 1;
            grv_cursor = (uint8_t)nc;
            grv_step_follow = 0u;
            act_confirm = 0u;
            app->ui_dirty = 1u;
        } else {
            int32_t np = ((int32_t)set.pipe[fp_idx].preset + e) % (int32_t)NPRESET;
            if (np < 0) np += (int32_t)NPRESET;
            fm1_irq_off();
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) select_preset_for_pipe(v, (uint8_t)np);
            }
            ui_geom_dirty |= emask;
            fm1_irq_on();
            preset_load_mask |= emask;
            param_mask |= emask;
            app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
    }
    if ((e = fm1_enc_take(ENC_ALGORITHM)) != 0) {
        if (page == PAGE_ARP) {
            int32_t sp = (int32_t)arp_subpage + e;
            arp_subpage = (uint8_t)(sp <= 0 ? 0 : 1);
            app->ui_dirty = 1u;
        } else if (page == PAGE_SEQ) {
            step_seq_note_pitch(e, now, &app->dirty, &app->t_change);
            app->ui_dirty = 1u;
        } else if (page != PAGE_SEQ_ACT) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].drive_scale = step_drive_scale(set.pipe[v].drive_scale, e);
            }
            param_mask |= emask;
            app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
    }

    if (page == PAGE_BORE) {
        if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].aperture = step_aperture(set.pipe[v].aperture, e);
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) {
                    float w_ref = pipe_ref_window_mm(&set.pipe[v]);   /* x0.02 of the maker's window per detent */
                    set.pipe[v].window_mm = clampf_ui(set.pipe[v].window_mm + (float)e * 0.02f * w_ref,
                                                      WINDOW_FACTOR_MIN * w_ref, WINDOW_FACTOR_MAX * w_ref);
                }
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].bore_scale = clampf_ui(set.pipe[v].bore_scale + (float)e * 0.05f, 0.50f, 2.60f);
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].labium_offset = step_voicing(set.pipe[v].labium_offset, e);
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
    } else if (page == PAGE_BODY) {
        if (body_subpage == 0u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        float cur_t = (set.pipe[v].bore_taper > 0.05f) ? set.pipe[v].bore_taper : 1.00f;
                        set.pipe[v].bore_taper = clampf_ui(cur_t + (float)e * 0.04f, 0.25f, 2.20f);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t lv = (int32_t)set.pipe[v].hole_lattice_pct + e * 5;
                        set.pipe[v].hole_lattice_pct = (uint8_t)(lv < 0 ? 0 : lv > 100 ? 100 : lv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t ev = (int32_t)set.pipe[v].embouchure_pct + e * 5;
                        set.pipe[v].embouchure_pct = (uint8_t)(ev < 0 ? 0 : ev > 100 ? 100 : ev);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].wall_thick_mm = clampf_ui(set.pipe[v].wall_thick_mm + (float)e * 0.5f, 2.0f, 12.0f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else if (body_subpage == 1u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t m = (int32_t)set.pipe[fp_idx].body_material + e;
                while (m < 0) m += (int32_t)AERO_MAT_COUNT;
                uint8_t nm = (uint8_t)(m % (int32_t)AERO_MAT_COUNT);
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].body_material = nm;
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].formant_scale = clampf_ui(set.pipe[v].formant_scale + (float)e * 0.05f, 0.40f, 2.50f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].body_q_scale = clampf_ui(set.pipe[v].body_q_scale + (float)e * 0.05f, 0.25f, 3.50f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t mv = (int32_t)set.pipe[v].body_mix_pct + e * 5;
                        set.pipe[v].body_mix_pct = (uint8_t)(mv < 0 ? 0 : mv > 150 ? 150 : mv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t vm = (int32_t)set.voice_mode + e;
                if (vm < 0) vm = 0;
                if (vm > (int32_t)VMODE_MONO) vm = (int32_t)VMODE_MONO;
                if ((uint8_t)vm != set.voice_mode) {
                    fm1_irq_off();
                    set.voice_mode = (uint8_t)vm;
                    if (vm == VMODE_MONO) {
                        uint32_t sv = (set.edit_target == EDIT_PIPE2) ? 1u : 0u;
                        uint32_t ov = 1u - sv;
                        vslot[ov].hold = 0u;
                        release_voice_slot(ov);
                        lead_voice = (uint8_t)sv;
                    } else if (vm == VMODE_LAYER) {
                        uint32_t src = (vslot[0].gate || vslot[0].hold) ? 0u : ((vslot[1].gate || vslot[1].hold) ? 1u : 2u);
                        if (src < 2u) {
                            uint32_t dst = 1u - src;
                            if (!vslot[dst].gate && !vslot[dst].hold) {
                                if (vslot[src].gate) trigger_voice_slot(dst, vslot[src].note, vslot[src].vel, 0u, 1u);
                                if (vslot[src].hold) {
                                    vslot[dst].note = vslot[src].note;
                                    vslot[dst].eff_note = pipe_eff_note(vslot[src].note, set.pipe[dst].semi_ofs);
                                    vslot[dst].vel  = vslot[src].vel ? vslot[src].vel : 100u;
                                    vslot[dst].hold = 1u;
                                    vslot[dst].awake = 1u;
                                    vslot[dst].quiet_blocks = 0u;
                                    if (vslot[dst].env_stage == ENV_IDLE || vslot[dst].env_stage == ENV_REL) {
                                        vslot[dst].env_stage = ENV_ATK;
                                    }
                                }
                            }
                        }
                    }
                    fm1_irq_on();
                    ui_geom_dirty |= 0x03u;
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t lg = (int32_t)(set.pipe[fp_idx].legato & 1u) + e;
                uint8_t nlg = (uint8_t)(lg <= 0 ? 0u : 1u);
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].legato = nlg;
                }
                pipe_tweaked_mask |= emask;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                fm1_irq_off();
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t so = (int32_t)set.pipe[v].semi_ofs + e;
                        if (so < -24) so = -24;
                        if (so >  24) so =  24;
                        set.pipe[v].semi_ofs = (int8_t)so;
                    }
                }
                fm1_irq_on();
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                fm1_irq_off();
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t co = (int32_t)set.pipe[v].cent_ofs + e;
                        if (co < -50) co = -50;
                        if (co >  50) co =  50;
                        set.pipe[v].cent_ofs = (int8_t)co;
                    }
                }
                fm1_irq_on();
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        }
    } else if (page == PAGE_ENV) {
        if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].attack_ms = step_zero_env_ms(set.pipe[v].attack_ms, e, 2500u);
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].decay_ms = step_zero_env_ms(set.pipe[v].decay_ms, e, 2500u);
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) {
                    int32_t sv = (int32_t)set.pipe[v].sustain_pct + e * 2;
                    set.pipe[v].sustain_pct = (uint8_t)(sv < 0 ? 0 : sv > 100 ? 100 : sv);
                }
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if ((emask >> v) & 1u) set.pipe[v].release_ms = step_zero_env_ms(set.pipe[v].release_ms, e, 2500u);
            }
            param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
    } else if (page == PAGE_LFO) {
        if (lfo_subpage == 0u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_rate_d10 = step_lfo_rate(set.pipe[v].lfo_rate_d10, e);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t lv = (int32_t)set.pipe[v].lfo_depth_pct + e * 2;
                        set.pipe[v].lfo_depth_pct = (uint8_t)(lv < 0 ? 0 : lv > 100 ? 100 : lv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                int32_t sh = ((int32_t)set.pipe[fp_idx].lfo_shape + e) % (int32_t)NLFO_SHAPE;
                if (sh < 0) sh += (int32_t)NLFO_SHAPE;
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_shape = (uint8_t)sh;
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_delay_ms = step_zero_env_ms(set.pipe[v].lfo_delay_ms, e, 2000u);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else if (lfo_subpage == 1u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_atk_ms = step_zero_env_ms(set.pipe[v].lfo_atk_ms, e, 2500u);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_dec_ms = step_zero_env_ms(set.pipe[v].lfo_dec_ms, e, 2500u);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t sv = (int32_t)set.pipe[v].lfo_sus_pct + e * 2;
                        set.pipe[v].lfo_sus_pct = (uint8_t)(sv < 0 ? 0 : sv > 100 ? 100 : sv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_rel_ms = step_zero_env_ms(set.pipe[v].lfo_rel_ms, e, 2500u);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t d = (int32_t)set.pipe[fp_idx].lfo_dest + e;
                if (d < 0) d = 0;
                if (d >= (int32_t)MOD_DEST_COUNT) d = (int32_t)MOD_DEST_COUNT - 1;
                fm1_irq_off();
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].lfo_dest = (uint8_t)d;
                }
                fm1_irq_on();
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t lv = (int32_t)set.pipe[v].lfo_depth_pct + e * 2;
                        set.pipe[v].lfo_depth_pct = (uint8_t)(lv < 0 ? 0 : lv > 100 ? 100 : lv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                int32_t d = (int32_t)set.pipe[fp_idx].env_dest + e;
                if (d < 0) d = 0;
                if (d >= (int32_t)MOD_DEST_COUNT) d = (int32_t)MOD_DEST_COUNT - 1;
                fm1_irq_off();
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].env_dest = (uint8_t)d;
                }
                fm1_irq_on();
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                fm1_irq_off();
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t cur = (int32_t)set.pipe[v].env_mod_pct;
                        int32_t nv  = cur + e * 2;
                        if ((cur > 0 && cur <= 4 && nv < 0) || (cur < 0 && cur >= -4 && nv > 0)) nv = 0;
                        if (nv < -100) nv = -100;
                        if (nv >  100) nv =  100;
                        set.pipe[v].env_mod_pct = (int8_t)nv;
                    }
                }
                fm1_irq_on();
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        }
    } else if (page == PAGE_PHYS) {
        if (phys_subpage == 0u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t tv = (int32_t)set.pipe[v].turb_pct + e * 5;
                        set.pipe[v].turb_pct = (uint16_t)(tv < 0 ? 0 : tv > 300 ? 300 : tv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].flue_scale = clampf_ui(set.pipe[v].flue_scale + (float)e * 0.05f, 0.40f, 2.20f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].vortex_scale = clampf_ui(set.pipe[v].vortex_scale + (float)e * 0.05f, 0.15f, 3.00f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].kh_gain = clampf_ui(set.pipe[v].kh_gain + (float)e * 0.05f, 0.35f, 2.50f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else if (phys_subpage == 1u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].wall_loss = clampf_ui(set.pipe[v].wall_loss + (float)e * 0.02f, 0.0f, 1.0f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].vc_ratio = clampf_ui(set.pipe[v].vc_ratio + (float)e * 0.01f, 0.22f, 0.58f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].gas_rho = clampf_ui(set.pipe[v].gas_rho + (float)e * 0.05f, 0.20f, 2.40f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].air_temp_c = clampf_ui(set.pipe[v].air_temp_c + (float)e * 1.0f, -10.0f, 50.0f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) set.pipe[v].rad_mix = clampf_ui(set.pipe[v].rad_mix + (float)e * 0.04f, 0.0f, 1.0f);
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t stp = (int32_t)set.stereo_pct + e * 5;
                set.stereo_pct = (uint8_t)(stp < 0 ? 0 : stp > 150 ? 150 : stp);
                param_mask |= 0x03u; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t wv = (int32_t)set.pipe[v].breath_warmth_pct + e * 5;
                        set.pipe[v].breath_warmth_pct = (uint8_t)(wv < 0 ? 0 : wv > 100 ? 100 : wv);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                fm1_irq_off();
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        uint8_t ref = set.pipe[v].ref_preset < PRESET_USER ? set.pipe[v].ref_preset : 0u;
                        reset_pipe_fx(&set.pipe[v], ref);
                    }
                }
                set.stereo_pct = 100u;
                fm1_irq_on();
                ui_notice = "FX RESET TO PRESET";
                ui_notice_until = now + 1500u;
                param_mask |= 0x03u; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        }
    } else if (page == PAGE_ARP) {
        if (arp_subpage == 0u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t v = (int32_t)grv_arp.rate + e;
                fm1_irq_off();
                grv_arp.rate = (uint8_t)(v < 0 ? 0 : v > 3 ? 3 : v);
                grv_arp_restart(&set.grv); grv_arp_pack_to_store(&set.grv);
                fm1_irq_on();
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t v = (int32_t)grv_arp.mode + e;
                fm1_irq_off();
                grv_arp.mode = (uint8_t)(v < 0 ? 0 : v > 3 ? 3 : v);
                grv_arp_restart(&set.grv); grv_arp_pack_to_store(&set.grv);
                fm1_irq_on();
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                int32_t v = (int32_t)grv_arp.octaves + e;
                fm1_irq_off();
                grv_arp.octaves = (uint8_t)(v < 0 ? 0 : v > 3 ? 3 : v);
                grv_arp_restart(&set.grv); grv_arp_pack_to_store(&set.grv);
                fm1_irq_on();
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                int32_t v = (int32_t)grv_arp.gate + e;
                fm1_irq_off();
                grv_arp.gate = (uint8_t)(v < 0 ? 0 : v > 3 ? 3 : v);
                grv_arp_restart(&set.grv); grv_arp_pack_to_store(&set.grv);
                fm1_irq_on();
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t v = (int32_t)grv_arp.swing + e * 2;
                grv_arp.swing = (uint8_t)(v < 0 ? 0 : v > 50 ? 50 : v);
                grv_arp_pack_to_store(&set.grv);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                fm1_irq_off();
                grv_arp.hold = (e > 0) ? 1u : 0u;
                if (!grv_arp.hold) grv_arp_reset(&set.grv, 1u);
                grv_arp_pack_to_store(&set.grv);
                fm1_irq_on();
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                if (!grv_using_ext_clock(&set.grv)) {
                    int32_t b_nxt = (int32_t)set.grv.tempo + e;
                    set.grv.tempo = (uint16_t)(b_nxt < 30 ? 30 : b_nxt > 300 ? 300 : b_nxt);
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                int32_t cm = (int32_t)set.grv.clock_mode + e;
                if (cm < 0) cm = 0;
                if (cm > 2) cm = 2;
                if ((uint8_t)cm != set.grv.clock_mode) {
                    fm1_irq_off();
                    grv_transport(&set.grv, 0xFCu);
                    set.grv.clock_mode = (uint8_t)cm;
                    fm1_irq_on();
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
        }
    } else if (page == PAGE_SEQ || page == PAGE_SEQ_ACT) {
        uint32_t sv = seq_voice_idx();
        AeroStep *st = &set.grv.steps[sv][grv_cursor];
        if (seq_subpage == 0u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                if (grv_step_follow && grv_clk.playing) grv_cursor = grv_clk.cur_step;
                int32_t nc = (int32_t)grv_cursor + e;
                if (nc < 0) nc = 0;
                if (nc >= (int32_t)set.grv.seq_len) nc = (int32_t)set.grv.seq_len - 1;
                grv_cursor = (uint8_t)nc;
                grv_step_follow = 0u;
                app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                step_seq_note_pitch(e, now, &app->dirty, &app->t_change);
                app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                step_seq_len(e);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                if (!grv_using_ext_clock(&set.grv)) {
                    int32_t b_nxt = (int32_t)set.grv.tempo + e;
                    set.grv.tempo = (uint16_t)(b_nxt < 30 ? 30 : b_nxt > 300 ? 300 : b_nxt);
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
        } else if (seq_subpage == 1u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t v = (int32_t)st->velocity + e * 4;
                if (v < 0) v = 0;
                if (v > 127) v = 127;
                if (st->velocity == 0u && v > 0) st->note = grv_selected_note[sv];
                st->velocity = (uint8_t)v;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t gv = (int32_t)(st->flags & 15u);
                if (gv == 0) gv = 8;
                gv += e;
                if (gv < 1) gv = 1;
                if (gv > 15) gv = 15;
                st->flags = (uint8_t)((st->flags & ~15u) | ((gv == 8) ? 0u : (uint32_t)gv));
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                int32_t pv = (int32_t)((st->flags >> 4) & 7u);
                int32_t pct8 = (pv == 0) ? 8 : pv;
                pct8 += e;
                if (pct8 < 1) pct8 = 1;
                if (pct8 > 8) pct8 = 8;
                st->flags = (uint8_t)((st->flags & ~(7u << 4)) | (((pct8 == 8) ? 0u : (uint32_t)pct8) << 4));
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                if (e > 0) st->flags |= 0x80u;
                else       st->flags &= ~0x80u;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else if (seq_subpage == 2u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t v = (int32_t)set.grv.seq_swing + e * 2;
                set.grv.seq_swing = (uint8_t)(v < 0 ? 0 : v > 50 ? 50 : v);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t v = (int32_t)set.grv.metronome + e;
                set.grv.metronome = (uint8_t)(v < 0 ? 0 : v > 2 ? 2 : v);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                set.grv.count_in = (e > 0) ? 1u : 0u;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                step_seq_len(e);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        } else if (seq_subpage == 3u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t lk = grv_find_lock(&set.grv, grv_cursor);
                int32_t sel = (lk < 0) ? 0 : ((int32_t)set.grv.locks[lk].param + 1);
                sel += e;
                if (sel < 0) sel = 0;
                if (sel > (int32_t)GRV_LOCK_COUNT) sel = (int32_t)GRV_LOCK_COUNT;
                if (sel == 0) {
                    if (lk >= 0) set.grv.locks[lk].step = 0xFFu;
                } else {
                    if (lk < 0) {
                        for (uint32_t i = 0; i < GRV_LOCKS; i++) {
                            if (set.grv.locks[i].step == 0xFFu) {
                                lk = (int32_t)i;
                                set.grv.locks[lk].step  = grv_cursor;
                                set.grv.locks[lk].value = 64u;
                                break;
                            }
                        }
                    }
                    if (lk >= 0) {
                        set.grv.locks[lk].param = (uint8_t)(sel - 1);
                        set.grv.locks[lk].voice = set.edit_target;
                        app->dirty = 1u; app->t_change = now;
                    } else {
                        ui_notice = "16 PARAM LOCKS FULL";
                        ui_notice_until = now + 1600u;
                    }
                }
                app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t lk = grv_find_lock(&set.grv, grv_cursor);
                if (lk >= 0) {
                    int32_t v = (int32_t)set.grv.locks[lk].value + e * 3;
                    set.grv.locks[lk].value = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                int32_t lk = grv_find_lock(&set.grv, grv_cursor);
                if (lk >= 0) {
                    int32_t lv = ((int32_t)set.grv.locks[lk].voice + e) % 3;
                    if (lv < 0) lv += 3;
                    set.grv.locks[lk].voice = (uint8_t)lv;
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                int32_t nc = (int32_t)grv_cursor + e;
                if (nc < 0) nc = 0;
                if (nc >= (int32_t)set.grv.seq_len) nc = (int32_t)set.grv.seq_len - 1;
                grv_cursor = (uint8_t)nc;
                grv_step_follow = 0u;
                app->ui_dirty = 1u;
            }
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t cm = (int32_t)set.grv.clock_mode + e;
                if (cm < 0) cm = 0;
                if (cm > 2) cm = 2;
                if ((uint8_t)cm != set.grv.clock_mode) {
                    fm1_irq_off();
                    grv_transport(&set.grv, 0xFCu);
                    set.grv.clock_mode = (uint8_t)cm;
                    fm1_irq_on();
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                if (!grv_using_ext_clock(&set.grv)) {
                    int32_t b_nxt = (int32_t)set.grv.tempo + e;
                    set.grv.tempo = (uint16_t)(b_nxt < 30 ? 30 : b_nxt > 300 ? 300 : b_nxt);
                    app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                step_seq_len(e);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                set.grv.seq_midi_out = (e > 0) ? 1u : 0u;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
        }
    } else {
        if (glo_subpage == 0u) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                int32_t c = (int32_t)set.ch + e;
                set.ch = (uint8_t)(c < 0 ? 0 : c > 16 ? 16 : c);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t bm = (int32_t)set.breath_mode + e;
                if (bm < 0) bm = 0;
                if (bm > (int32_t)BREATH_FIXED) bm = (int32_t)BREATH_FIXED;
                set.breath_mode = (uint8_t)bm;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                int32_t v = (int32_t)set.vib_pct + e * 5;
                set.vib_pct = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            (void)fm1_enc_take(ENC_KNOB4);
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                for (uint32_t v = 0u; v < NVOICES; v++) {
                    if ((emask >> v) & 1u) {
                        int32_t vs = (int32_t)set.pipe[v].vel_sens + e * 5;
                        set.pipe[v].vel_sens = (uint8_t)(vs < 0 ? 0 : vs > 100 ? 100 : vs);
                    }
                }
                param_mask |= emask; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                int32_t nt = ((int32_t)set.edit_target + e) % 3;
                if (nt < 0) nt += 3;
                fm1_irq_off();
                set.edit_target = (uint8_t)nt;
                if (nt == EDIT_PIPE1) lead_voice = 0u;
                else if (nt == EDIT_PIPE2) lead_voice = 1u;
                fm1_irq_on();
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {
                fm1_irq_off();
                if (e > 0) {
                    set.pipe[1] = set.pipe[0];
                    param_mask |= 0x02u;
                    ui_geom_dirty |= 0x02u;
                    ui_notice = "COPIED PIPE 1 -> PIPE 2";
                } else {
                    set.pipe[0] = set.pipe[1];
                    param_mask |= 0x01u;
                    ui_geom_dirty |= 0x01u;
                    ui_notice = "COPIED PIPE 2 -> PIPE 1";
                }
                fm1_irq_on();
                ui_notice_until = now + 1500u;
                app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
            }
            (void)fm1_enc_take(ENC_KNOB4);
        }
    }

    *out_param_mask       = param_mask;
    *out_preset_load_mask = preset_load_mask;
}

#endif /* AERO_INPUT_ENC_H */
