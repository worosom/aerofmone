/* SPDX-License-Identifier: GPL-3.0-only */
/* Panel buttons, multi-button gestures, Scene A/B actions & 27-key step/live input. */
#ifndef AERO_INPUT_BTNS_H
#define AERO_INPUT_BTNS_H

#include "aero_ui_splash.h"

typedef struct {
    uint8_t panel_key_note[27];
    uint32_t prev_keys;
    uint32_t blocked_keys;
    uint32_t held_btns;
    uint32_t page;
    uint32_t last_ui_ms;
    uint32_t t_change;
    uint32_t t_active;
    uint32_t t_boot;
    uint32_t arp_ms;
    uint32_t seq_ms;
    uint8_t arp_down;
    uint8_t arp_long;
    uint8_t seq_down;
    uint8_t seq_tap_cycle;
    uint8_t prev_grid_mode;
    uint8_t dirty;
    uint8_t ui_dirty;
    uint8_t splash_active;
    uint32_t hdr_sig;
    uint32_t note_sig;
    uint32_t knob_sig;
    uint32_t seq_cv_sig;
} AeroAppState;

static void step_seq_len(int32_t delta) {
    int32_t cur_pg = (int32_t)(set.grv.seq_len >> 4) + delta;
    if (cur_pg < 1) cur_pg = 1;
    if (cur_pg > 8) cur_pg = 8;
    uint8_t next_len = (uint8_t)(cur_pg * 16);
    if (next_len != set.grv.seq_len) {
        fm1_irq_off();
        set.grv.seq_len = next_len;
        if (!grv_clk.playing) {
            grv_clk.length = next_len;
            grv_clk.cur_step %= next_len;
            grv_clk.next_step %= next_len;
        }
        grv_cursor %= next_len;
        fm1_irq_on();
    }
}

static void step_seq_note_pitch(int32_t delta, uint32_t now, uint8_t *dirty_p, uint32_t *t_change_p) {
    if (grv_step_follow && grv_clk.playing) {
        grv_cursor = grv_clk.cur_step;
    }
    grv_step_follow = 0u;

    if (set.edit_target == EDIT_BOTH) {
        AeroStep *s0 = &set.grv.steps[0][grv_cursor];
        AeroStep *s1 = &set.grv.steps[1][grv_cursor];
        if (s0->velocity || s1->velocity) {
            if (s0->velocity) {
                int32_t n0 = (int32_t)s0->note + delta;
                if (n0 < 0) n0 = 0;
                if (n0 > 127) n0 = 127;
                s0->note = (uint8_t)n0;
                grv_selected_note[0] = (uint8_t)n0;
            }
            if (s1->velocity) {
                int32_t n1 = (int32_t)s1->note + delta;
                if (n1 < 0) n1 = 0;
                if (n1 > 127) n1 = 127;
                s1->note = (uint8_t)n1;
                grv_selected_note[1] = (uint8_t)n1;
            }
            *dirty_p    = 1u;
            *t_change_p = now;
        } else {
            int32_t n0 = (int32_t)grv_selected_note[0] + delta;
            if (n0 < 0) n0 = 0;
            if (n0 > 127) n0 = 127;
            grv_selected_note[0] = (uint8_t)n0;
        }
    } else {
        uint32_t sv = seq_voice_idx();
        AeroStep *st = &set.grv.steps[sv][grv_cursor];
        int32_t base_n = st->velocity ? (int32_t)st->note : (int32_t)grv_selected_note[sv];
        base_n += delta;
        if (base_n < 0) base_n = 0;
        if (base_n > 127) base_n = 127;
        grv_selected_note[sv] = (uint8_t)base_n;
        if (st->velocity > 0u) {
            st->note    = (uint8_t)base_n;
            *dirty_p    = 1u;
            *t_change_p = now;
        }
    }
}

static void handle_panel_buttons_and_keys(AeroAppState *app, uint32_t now,
                                          uint32_t *out_down, uint32_t *out_b,
                                          uint32_t *out_cur_btns, uint32_t *out_keys,
                                          int32_t *out_base) {
    uint32_t old_page = app->page;
    uint32_t rel = 0u, k;
    uint32_t b = fm1_input_edges(&rel);
    uint32_t cur_btns = (app->held_btns | b) & ~rel;
    app->held_btns = cur_btns;

    uint32_t keys = fm1_in.notes;
    (void)fm1_input_note_edges();
    uint32_t down = keys & ~app->prev_keys;
    app->prev_keys = keys;
    app->blocked_keys &= keys;

    if (b != 0u) ui_notice = 0;

    /* HOME + PLAY: Emergency stop + panic + rewind (fm1_open screen.c:1896) */
    if (((cur_btns & ((1u << BTN_HOME) | (1u << BTN_PLAY))) == ((1u << BTN_HOME) | (1u << BTN_PLAY))) &&
        (b & ((1u << BTN_HOME) | (1u << BTN_PLAY)))) {
        app->blocked_keys |= keys;
        for (k = 0; k < 27u; k++) app->panel_key_note[k] = 0xFFu;
        fm1_irq_off();
        grv_writing = 0u;
        grv_panic_all(&set.grv);
        grv_transport(&set.grv, 0xFFu);
        fm1_irq_on();
        app->arp_down = app->arp_long = app->seq_down = app->seq_tap_cycle = act_confirm = 0u;
        app->page = PAGE_BORE;
        app->ui_dirty = 1u;
        b = 0u;
    }

    /* HOME + SEQ: Tap tempo (fm1_open screen.c:1919) */
    if ((b & (1u << BTN_SEQ)) && (cur_btns & (1u << BTN_HOME))) {
        int32_t tbpm = grv_tap_tempo(&set.grv, now);
        ui_notice = (tbpm < 0) ? "EXT MIDI CLOCK ACTIVE" : (tbpm > 0) ? "TAP TEMPO APPLIED" : "TAP AGAIN: HOME+SEQ";
        ui_notice_until = now + 1600u;
        if (tbpm > 0) { app->dirty = 1u; app->t_change = now; }
        app->seq_down = app->seq_tap_cycle = 0u;
        app->ui_dirty = 1u;
        b &= ~(1u << BTN_SEQ);
    }

    /* SEQ + EDIT: Open Sequencer Actions menu (fm1_open screen.c:1940) */
    if (((cur_btns & ((1u << BTN_SEQ) | (1u << BTN_EDIT))) == ((1u << BTN_SEQ) | (1u << BTN_EDIT))) &&
        (b & ((1u << BTN_SEQ) | (1u << BTN_EDIT)))) {
        app->page = PAGE_SEQ_ACT;
        act_confirm = 0u;
        app->seq_down = app->seq_tap_cycle = 0u;
        grv_writing = 0u;
        app->ui_dirty = 1u;
        b = 0u;
    }

    /* ARP tap vs hold >= 450 ms */
    if (b & (1u << BTN_ARP)) {
        app->arp_down = 1u;
        app->arp_long = 0u;
        app->arp_ms   = now;
    }
    if (app->arp_down && !app->arp_long && (uint32_t)(now - app->arp_ms) >= 450u) {
        app->arp_long = 1u;
        if (app->page != PAGE_ARP) arp_subpage = 0u;
        app->page = PAGE_ARP;
        app->ui_dirty = 1u;
    }
    if (rel & (1u << BTN_ARP)) {
        if (app->arp_down && !app->arp_long) {
            fm1_irq_off();
            grv_arp.enabled ^= 1u;
            if (!grv_arp.enabled) grv_arp_reset(&set.grv, 1u);
            grv_arp_pack_to_store(&set.grv);
            fm1_irq_on();
            app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u;
        }
        app->arp_down = app->arp_long = 0u;
    }

    /* SEQ short tap cycles 1/5..5/5 on PAGE_SEQ; hold >= 550 ms opens Actions menu */
    if (b & (1u << BTN_SEQ)) {
        app->seq_down = 1u;
        app->seq_ms   = now;
        if (app->page != PAGE_SEQ) {
            uint32_t prev_p = app->page;
            app->page          = PAGE_SEQ;
            act_confirm        = 0u;
            app->seq_tap_cycle = 0u;
            if (prev_p != PAGE_SEQ_ACT) {
                if (seq_subpage == 0u) {
                    grv_step_follow = 1u;
                } else if ((seq_subpage == 1u || seq_subpage == 3u) && grv_step_follow && grv_clk.playing) {
                    grv_cursor      = grv_clk.cur_step;
                    grv_step_follow = 0u;
                }
            }
        } else {
            app->seq_tap_cycle = 1u;
        }
        app->ui_dirty = 1u;
    }
    if (app->seq_down && app->page == PAGE_SEQ && (uint32_t)(now - app->seq_ms) >= 550u) {
        app->seq_down      = 0u;
        app->seq_tap_cycle = 0u;
        grv_writing        = 0u;
        act_confirm        = 0u;
        app->page          = PAGE_SEQ_ACT;
        app->ui_dirty      = 1u;
    }
    if (rel & (1u << BTN_SEQ)) {
        if (app->seq_down && app->seq_tap_cycle && app->page == PAGE_SEQ) {
            seq_subpage = (uint8_t)((seq_subpage + 1u) % 5u);
            if (seq_subpage == 1u || seq_subpage == 3u) {
                grv_writing = 0u;
                if (grv_step_follow && grv_clk.playing) {
                    grv_cursor      = grv_clk.cur_step;
                    grv_step_follow = 0u;
                }
            }
            app->ui_dirty = 1u;
        }
        app->seq_down      = 0u;
        app->seq_tap_cycle = 0u;
    }

    /* Transport PLAY & REC */
    if (b & (1u << BTN_PLAY)) {
        fm1_irq_off();
        if (grv_clk.playing) {
            grv_transport(&set.grv, 0xFCu);
        } else if (grv_clk.first && grv_clk.cur_step == 0u) {
            grv_transport(&set.grv, 0xFAu);
        } else {
            grv_transport(&set.grv, 0xFBu);
        }
        fm1_irq_on();
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_REC)) {
        fm1_irq_off();
        grv_writing ^= 1u;
        if (!grv_writing) memset(grv_rec_held, 0, sizeof grv_rec_held);
        fm1_irq_on();
        if (app->page == PAGE_SEQ_ACT) app->page = PAGE_SEQ;
        app->ui_dirty = 1u;
    }

    /* OCT- / OCT+: step-page navigation on SEQ/ACT, keyboard octave elsewhere */
    if (app->page == PAGE_SEQ || app->page == PAGE_SEQ_ACT) {
        int32_t pg_d = ((b & (1u << BTN_OCT_UP)) ? 1 : 0) - ((b & (1u << BTN_OCT_DOWN)) ? 1 : 0);
        if (pg_d != 0) {
            int32_t max_pg = (int32_t)(set.grv.seq_len >> 4) - 1;
            int32_t cur_pg = (int32_t)(grv_cursor >> 4) + pg_d;
            if (cur_pg < 0) cur_pg = 0;
            if (cur_pg > max_pg) cur_pg = max_pg;
            grv_cursor = (uint8_t)((uint32_t)cur_pg * 16u + (grv_cursor & 15u));
            grv_step_follow = 0u;
            act_confirm = 0u;
            app->ui_dirty = 1u;
        }
    } else {
        if (b & (1u << BTN_OCT_DOWN)) {
            if (set.oct > -2) { set.oct--; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u; }
        }
        if (b & (1u << BTN_OCT_UP)) {
            if (set.oct < 2) { set.oct++; app->dirty = 1u; app->t_change = now; app->ui_dirty = 1u; }
        }
    }

    if (b & (1u << BTN_HOME)) {
        if (app->page == PAGE_SEQ_ACT && act_confirm) act_confirm = 0u;
        else if (app->page == PAGE_SEQ_ACT) app->page = PAGE_SEQ;
        else app->page = PAGE_BORE;
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_EDIT)) {
        if (app->page != PAGE_BODY) app->page = PAGE_BODY;
        else body_subpage = (uint8_t)((body_subpage + 1u) % 3u);
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_ENV))  { app->page = (app->page == PAGE_ENV)  ? PAGE_BORE : PAGE_ENV;  app->ui_dirty = 1u; }
    if (b & (1u << BTN_LFO)) {
        if (app->page != PAGE_LFO) app->page = PAGE_LFO;
        else lfo_subpage = (uint8_t)((lfo_subpage + 1u) % 3u);
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_FX)) {
        if (app->page != PAGE_PHYS) app->page = PAGE_PHYS;
        else phys_subpage = (uint8_t)((phys_subpage + 1u) % 3u);
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_GLO)) {
        if (app->page != PAGE_GLO) app->page = PAGE_GLO;
        else glo_subpage = (uint8_t)((glo_subpage + 1u) % 2u);
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_SEL)) {
        fm1_irq_off();
        drone_hold ^= 1u;
        if (drone_hold) {
            uint8_t latch_both = (set.voice_mode == VMODE_LAYER ||
                                 (set.voice_mode == VMODE_DUO && vslot[0].gate && vslot[1].gate)) ? 1u : 0u;
            uint32_t target_v  = (set.voice_mode == VMODE_MONO)
                               ? ((set.edit_target == EDIT_PIPE2) ? 1u : 0u)
                               : focus_pipe_idx();
            if (set.voice_mode == VMODE_LAYER) {
                uint8_t dn = vslot[lead_voice < NVOICES ? lead_voice : 0u].note;
                vslot[0].note = dn;
                vslot[1].note = dn;
            }
            for (uint32_t v = 0u; v < NVOICES; v++) {
                if (latch_both || v == target_v) {
                    if (!vslot[v].awake && !vslot[v].gate) vslot[v].snap_silent = 1u;
                    vslot[v].eff_note = pipe_eff_note(vslot[v].note, set.pipe[v].semi_ofs);
                    vslot[v].hold = 1u;
                    vslot[v].awake = 1u;
                    vslot[v].quiet_blocks = 0u;
                    if (vslot[v].env_stage == ENV_IDLE || vslot[v].env_stage == ENV_REL) {
                        vslot[v].env_stage = ENV_ATK;
                        start_lfo_env(&vslot[v], &set.pipe[v], 0u);
                    }
                }
            }
        } else {
            for (uint32_t v = 0u; v < NVOICES; v++) {
                vslot[v].hold = 0u;
                release_voice_slot(v);
            }
        }
        fm1_irq_on();
        app->ui_dirty = 1u;
    }
    if (b & (1u << BTN_SAVE)) {
        if (app->page == PAGE_SEQ_ACT) {
            if (act_cursor == GRV_ACT_SAVE_SCENE_A || act_cursor == GRV_ACT_SAVE_SCENE_B) {
                uint32_t slot = (act_cursor == GRV_ACT_SAVE_SCENE_B) ? 1u : 0u;
                if (((scene_used_mask >> slot) & 1u) && !act_confirm) {
                    act_confirm = 1u;
                } else {
                    act_confirm = 0u;
                    (void)scene_save(slot, now, &app->dirty, &app->ui_dirty);
                    app->page = PAGE_SEQ;
                }
            } else if (act_cursor == GRV_ACT_LOAD_SCENE_A || act_cursor == GRV_ACT_LOAD_SCENE_B) {
                uint32_t slot = (act_cursor == GRV_ACT_LOAD_SCENE_B) ? 1u : 0u;
                if (!((scene_used_mask >> slot) & 1u)) {
                    act_confirm     = 0u;
                    app->page       = PAGE_SEQ;
                    ui_notice       = "SCENE SLOT IS EMPTY";
                    ui_notice_until = now + 1800u;
                } else if (!act_confirm) {
                    act_confirm = 1u;
                } else {
                    act_confirm = 0u;
                    (void)scene_load(slot, now, &app->dirty, &app->ui_dirty);
                    app->page = PAGE_SEQ;
                }
            } else {
                uint8_t destructive = (act_cursor >= GRV_ACT_PASTE_STEP && act_cursor <= GRV_ACT_LOAD_HOOK);
                if (destructive && !act_confirm) {
                    act_confirm = 1u;
                } else {
                    act_confirm = 0u;
                    if (act_cursor >= GRV_ACT_STEP_DETAIL && act_cursor <= GRV_ACT_PARAM_LOCKS) {
                        seq_subpage = (uint8_t)(act_cursor - GRV_ACT_STEP_DETAIL + 1u);
                        if (seq_subpage == 1u || seq_subpage == 3u) grv_writing = 0u;
                        grv_step_follow = 0u;
                        app->page = PAGE_SEQ;
                    } else {
                        fm1_irq_off();
                        int rc = grv_exec_action(&set.grv, act_cursor, set.edit_target);
                        if (rc == 0 && act_cursor == GRV_ACT_LOAD_LAMOUR) {
                            set.voice_mode = VMODE_DUO;
                            if (memcmp(&set.pipe[0], &set.pipe[1], sizeof(AeroPipePatch)) == 0) {
                                setup_lamour_bass_pipe(&set.pipe[1]);
                            }
                            ui_geom_dirty |= 0x03u;
                        }
                        fm1_irq_on();
                        if (rc == 0 && act_cursor >= GRV_ACT_COPY_STEP && act_cursor <= GRV_ACT_COPY_ALL) {
                            act_cursor = (uint8_t)(act_cursor + 3u); /* Jump to matching PASTE */
                            ui_notice = "COPIED - CHOOSE PASTE DEST";
                        } else if (rc == 0 && act_cursor == GRV_ACT_LOAD_LAMOUR) {
                            app->dirty = 1u; app->t_change = now;
                            app->page = PAGE_SEQ;
                            ui_notice = "LAMOUR LEAD + BASS LOADED";
                        } else if (rc == 0) {
                            app->dirty = 1u; app->t_change = now;
                            app->page = PAGE_SEQ;
                            ui_notice = "ACTION APPLIED";
                        } else {
                            app->page = PAGE_SEQ;
                            ui_notice = "COPY MATCHING SCOPE FIRST";
                        }
                        ui_notice_until = now + 1800u;
                    }
                }
            }
            app->ui_dirty = 1u;
        } else {
            (void)commit_settings_to_flash(now, 1u, &app->dirty, &app->ui_dirty, "SAVED SOUND + SEQ");
        }
    }

    /* Handle panel keys: 16 white keys toggle/select steps on SEQ when REC is off */
    int32_t base = (int32_t)KEY0 + 12 * (int32_t)set.oct;
    uint8_t grid_mode = ((app->page == PAGE_SEQ && !grv_writing) || app->page == PAGE_SEQ_ACT) ? 1u : 0u;
    if (grid_mode != app->prev_grid_mode || app->page != old_page) {
        if (grid_mode) {
            for (k = 0; k < 27u; k++) {
                if (app->panel_key_note[k] != 0xFFu) {
                    fm1_irq_off();
                    (void)grv_input_note(&set.grv, (uint8_t)seq_voice_idx(), 0u, app->panel_key_note[k], 0u, 1u);
                    fm1_irq_on();
                    app->panel_key_note[k] = 0xFFu;
                }
            }
            app->blocked_keys |= keys;
        }
        app->prev_grid_mode = grid_mode;
    }

    uint32_t active_keys = keys & ~app->blocked_keys;
    if (app->page == PAGE_SEQ && !grv_writing) {
        uint8_t first = grv_step_first(&set.grv);
        uint8_t sv_k  = (uint8_t)seq_voice_idx();
        for (uint32_t i = 0; i < 16u; i++) {
            if ((down & active_keys) & (1u << GRV_WHITE_KEYS[i])) {
                if (seq_subpage == 1u || seq_subpage == 3u) {
                    grv_cursor = (uint8_t)(first + i);
                    grv_step_follow = 0u;
                } else {
                    fm1_irq_off();
                    grv_toggle_step(&set.grv, sv_k, (uint8_t)(first + i));
                    fm1_irq_on();
                    app->dirty = 1u; app->t_change = now;
                }
                app->ui_dirty = 1u;
            }
        }
    } else if (app->page == PAGE_SEQ_ACT) {
        for (uint32_t i = 0; i < 16u; i++) {
            if ((down & active_keys) & (1u << GRV_WHITE_KEYS[i])) {
                grv_cursor = (uint8_t)((grv_cursor & ~15u) + i);
                grv_step_follow = 0u;
                act_confirm = 0u;
                app->ui_dirty = 1u;
            }
        }
    } else {
        uint8_t sv_k = (uint8_t)seq_voice_idx();
        for (k = 0; k < 27u; k++) {
            int32_t mn = base + (int32_t)k;
            if (app->panel_key_note[k] != 0xFFu && !(active_keys & (1u << k))) {
                fm1_irq_off();
                uint8_t chg = grv_input_note(&set.grv, sv_k, 0u, app->panel_key_note[k], 0u, 1u);
                fm1_irq_on();
                if (chg) { app->dirty = 1u; app->t_change = now; }
                app->panel_key_note[k] = 0xFFu;
                app->ui_dirty = 1u;
            }
            if (mn >= 0 && mn <= 127 && (active_keys & (1u << k)) && app->panel_key_note[k] == 0xFFu) {
                app->panel_key_note[k] = (uint8_t)mn;
                fm1_irq_off();
                uint8_t chg = grv_input_note(&set.grv, sv_k, 1u, (uint8_t)mn, 108u, 1u);
                fm1_irq_on();
                if (chg) { app->dirty = 1u; app->t_change = now; }
                app->ui_dirty = 1u;
            }
        }
    }

    *out_down     = down;
    *out_b        = b;
    *out_cur_btns = cur_btns;
    *out_keys     = keys;
    *out_base     = base;
}

#endif /* AERO_INPUT_BTNS_H */
