/* SPDX-License-Identifier: GPL-3.0-only */
/* Bottom 4-knob cell bar across all pages & subpages for AeroFM-1. */
#ifndef AERO_UI_KNOBS_H
#define AERO_UI_KNOBS_H

#include "aero_ui_pages.h"

static void draw_knobs(uint32_t page, uint32_t cpu_us) {
    char v1[16], v2[16], v3[16], v4[16];
    const AeroPipePatch *fp = &set.pipe[focus_pipe_idx()];
    cv_begin(240u, 91u, C_BG);
    if (page == 0u) {
        if (fp->aperture <= 0.0005f) str_cpy(v1, "CLOSED", sizeof v1);
        else fmt_f2(v1, fp->aperture, (fp->aperture < 0.10f) ? 3 : 2, "");
        fmt_f2(v2, fp->window_mm / pipe_ref_window_mm(fp), 2, "x");
        fmt_f2(v3, fp->bore_scale, 2, "x");
        if (fp->labium_offset > 0.005f) {
            v4[0] = '+';
            fmt_f2(v4 + 1, fp->labium_offset, 2, "");
        } else {
            fmt_f2(v4, fp->labium_offset, 2, "");
        }
        cv_knob_cell(4,   3,  "K1 OPENING",   v1, C_CYAN);
        cv_knob_cell(122, 3,  "K2 WINDOW",    v2, C_CYAN);
        cv_knob_cell(4,   47, "K3 BORE DIAM", v3, C_CYAN);
        cv_knob_cell(122, 47, "K4 VOICING",   v4, C_CYAN);
    } else if (page == PAGE_BODY) {
        if (body_subpage == 0u) {
            fmt_f2(v1, (fp->bore_taper > 0.05f) ? fp->bore_taper : 1.00f, 2, "x");
            fmt_int(v2, (int32_t)fp->hole_lattice_pct);
            str_cpy(v2 + str_len(v2), "%", sizeof v2 - str_len(v2));
            fmt_int(v3, (int32_t)fp->embouchure_pct);
            str_cpy(v3 + str_len(v3), "%", sizeof v3 - str_len(v3));
            fmt_f2(v4, fp->wall_thick_mm, 1, "mm");
            cv_knob_cell(4,   3,  "K1 TAPER",    v1, C_CYAN);
            cv_knob_cell(122, 3,  "K2 TONEHOLE", v2, C_CYAN);
            cv_knob_cell(4,   47, "K3 EMBOUCH",  v3, C_CYAN);
            cv_knob_cell(122, 47, "K4 WALL THK", v4, C_CYAN);
        } else if (body_subpage == 1u) {
            uint8_t m = (fp->body_material < AERO_MAT_COUNT) ? fp->body_material : 0u;
            str_cpy(v1, MAT_NAMES[m], sizeof v1);
            fmt_f2(v2, fp->formant_scale, 2, "x");
            fmt_f2(v3, fp->body_q_scale, 2, "x");
            fmt_int(v4, (int32_t)fp->body_mix_pct);
            str_cpy(v4 + str_len(v4), "%", sizeof v4 - str_len(v4));
            cv_knob_cell(4,   3,  "K1 MATERIAL", v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 FORMANT",  v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 RING / Q", v3, C_AMBER);
            cv_knob_cell(122, 47, "K4 BODY MIX", v4, C_AMBER);
        } else {
            static const char *const VMODES[3] = {"DUO", "LAYER", "MONO"};
            str_cpy(v1, VMODES[set.voice_mode <= VMODE_MONO ? set.voice_mode : 0u], sizeof v1);
            str_cpy(v2, (fp->legato & 1u) ? "SLUR" : "TONGUE", sizeof v2);
            fmt_signed_unit(v3, (int32_t)fp->semi_ofs, "st");
            fmt_signed_unit(v4, (int32_t)fp->cent_ofs, "ct");
            cv_knob_cell(4,   3,  "K1 MODE",      v1, C_GREEN);
            cv_knob_cell(122, 3,  "K2 ARTICUL",   v2, C_GREEN);
            cv_knob_cell(4,   47, "K3 TUNE SEMI", v3, C_GREEN);
            cv_knob_cell(122, 47, "K4 FINE TUNE", v4, C_GREEN);
        }
    } else if (page == 2u) {
        fmt_int(v1, (int32_t)fp->attack_ms);
        str_cpy(v1 + str_len(v1), "ms", sizeof v1 - str_len(v1));
        fmt_int(v2, (int32_t)fp->decay_ms);
        str_cpy(v2 + str_len(v2), "ms", sizeof v2 - str_len(v2));
        fmt_int(v3, (int32_t)fp->sustain_pct);
        str_cpy(v3 + str_len(v3), "%", sizeof v3 - str_len(v3));
        fmt_int(v4, (int32_t)fp->release_ms);
        str_cpy(v4 + str_len(v4), "ms", sizeof v4 - str_len(v4));
        cv_knob_cell(4,   3,  "K1 ATTACK",   v1, C_CYAN);
        cv_knob_cell(122, 3,  "K2 DECAY",    v2, C_CYAN);
        cv_knob_cell(4,   47, "K3 SUSTAIN",  v3, C_CYAN);
        cv_knob_cell(122, 47, "K4 RELEASE",  v4, C_CYAN);
    } else if (page == PAGE_LFO) {
        if (lfo_subpage == 0u) {
            static const char *const SH[NLFO_SHAPE] = {"SINE", "TRI", "SAW", "SQR", "RND"};
            fmt_f2(v1, (float)fp->lfo_rate_d10 * 0.1f, 1, "Hz");
            fmt_int(v2, (int32_t)fp->lfo_depth_pct);
            str_cpy(v2 + str_len(v2), "%", sizeof v2 - str_len(v2));
            str_cpy(v3, SH[fp->lfo_shape < NLFO_SHAPE ? fp->lfo_shape : 0u], sizeof v3);
            fmt_int(v4, (int32_t)fp->lfo_delay_ms);
            str_cpy(v4 + str_len(v4), "ms", sizeof v4 - str_len(v4));
            cv_knob_cell(4,   3,  "K1 RATE",    v1, C_CYAN);
            cv_knob_cell(122, 3,  "K2 DEPTH",   v2, C_CYAN);
            cv_knob_cell(4,   47, "K3 SHAPE",   v3, C_CYAN);
            cv_knob_cell(122, 47, "K4 DELAY",   v4, C_CYAN);
        } else if (lfo_subpage == 1u) {
            fmt_int(v1, (int32_t)fp->lfo_atk_ms);
            str_cpy(v1 + str_len(v1), "ms", sizeof v1 - str_len(v1));
            fmt_int(v2, (int32_t)fp->lfo_dec_ms);
            str_cpy(v2 + str_len(v2), "ms", sizeof v2 - str_len(v2));
            fmt_int(v3, (int32_t)fp->lfo_sus_pct);
            str_cpy(v3 + str_len(v3), "%", sizeof v3 - str_len(v3));
            fmt_int(v4, (int32_t)fp->lfo_rel_ms);
            str_cpy(v4 + str_len(v4), "ms", sizeof v4 - str_len(v4));
            cv_knob_cell(4,   3,  "K1 ATTACK",  v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 DECAY",   v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 SUSTAIN", v3, C_AMBER);
            cv_knob_cell(122, 47, "K4 RELEASE", v4, C_AMBER);
        } else {
            uint8_t ld = (fp->lfo_dest < MOD_DEST_COUNT) ? fp->lfo_dest : MOD_DEST_PRESSURE;
            uint8_t ed = (fp->env_dest < MOD_DEST_COUNT) ? fp->env_dest : MOD_DEST_OFF;
            str_cpy(v1, MOD_DEST_NAMES[ld], sizeof v1);
            fmt_int(v2, (int32_t)fp->lfo_depth_pct);
            str_cpy(v2 + str_len(v2), "%", sizeof v2 - str_len(v2));
            str_cpy(v3, MOD_DEST_NAMES[ed], sizeof v3);
            fmt_signed_unit(v4, (int32_t)fp->env_mod_pct, "%");
            cv_knob_cell(4,   3,  "K1 LFO DEST",  v1, (ld == MOD_DEST_OFF) ? C_SUB : C_CYAN);
            cv_knob_cell(122, 3,  "K2 LFO DEPTH", v2, (ld != MOD_DEST_OFF && fp->lfo_depth_pct > 0u) ? C_CYAN : C_SUB);
            cv_knob_cell(4,   47, "K3 ENV DEST",  v3, (ed == MOD_DEST_OFF) ? C_SUB : C_GREEN);
            cv_knob_cell(122, 47, "K4 ENV AMT",   v4, (ed != MOD_DEST_OFF && fp->env_mod_pct != 0) ? C_GREEN : C_SUB);
        }
    } else if (page == PAGE_PHYS) {
        if (phys_subpage == 0u) {
            fmt_int(v1, (int32_t)fp->turb_pct);
            str_cpy(v1 + str_len(v1), "%", sizeof v1 - str_len(v1));
            fmt_f2(v2, fp->flue_scale, 2, "x");
            fmt_f2(v3, fp->vortex_scale, 2, "x");
            fmt_f2(v4, fp->kh_gain, 2, "x");
            cv_knob_cell(4,   3,  "K1 TURBULENCE", v1, C_CYAN);
            cv_knob_cell(122, 3,  "K2 FLUE SLIT",  v2, C_CYAN);
            cv_knob_cell(4,   47, "K3 VORTEX",     v3, C_CYAN);
            cv_knob_cell(122, 47, "K4 KH GAIN",    v4, C_CYAN);
        } else if (phys_subpage == 1u) {
            fmt_f2(v1, fp->wall_loss, 2, "");
            fmt_f2(v2, fp->vc_ratio, 2, "");
            fmt_f2(v3, fp->gas_rho, 2, "kg");
            int32_t tc = (int32_t)(fp->air_temp_c + (fp->air_temp_c >= 0.0f ? 0.5f : -0.5f));
            if (tc > 0) {
                v4[0] = '+';
                fmt_int(v4 + 1, tc);
            } else {
                fmt_int(v4, tc);
            }
            str_cpy(v4 + str_len(v4), "C", sizeof v4 - str_len(v4));
            cv_knob_cell(4,   3,  "K1 DAMPING",  v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 JET CONV", v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 GAS DENS", v3, C_AMBER);
            cv_knob_cell(122, 47, "K4 AIR TEMP", v4, C_AMBER);
        } else {
            fmt_int(v1, (int32_t)(fp->rad_mix * 100.0f + 0.5f));
            str_cpy(v1 + str_len(v1), "%", sizeof v1 - str_len(v1));
            fmt_int(v2, (int32_t)set.stereo_pct);
            str_cpy(v2 + str_len(v2), "%", sizeof v2 - str_len(v2));
            fmt_int(v3, (int32_t)fp->breath_warmth_pct);
            str_cpy(v3 + str_len(v3), "%", sizeof v3 - str_len(v3));
            str_cpy(v4, "TURN", sizeof v4);
            cv_knob_cell(4,   3,  "K1 MIC POS",  v1, C_GREEN);
            cv_knob_cell(122, 3,  "K2 STEREO",   v2, C_GREEN);
            cv_knob_cell(4,   47, "K3 WARMTH",   v3, C_GREEN);
            cv_knob_cell(122, 47, "K4 RESET FX", v4, C_SUB);
        }
    } else if (page == PAGE_ARP) {
        static const char *const RATES[4] = {"1/4", "1/8", "1/16", "1/32"};
        static const char *const DIRS[4]  = {"UP", "DOWN", "UP-DN", "RND"};
        static const char *const CLKS[3]  = {"AUTO", "INT", "MIDI"};
        if (arp_subpage == 0u) {
            str_cpy(v1, RATES[grv_arp.rate & 3u], sizeof v1);
            str_cpy(v2, DIRS[grv_arp.mode & 3u], sizeof v2);
            fmt_int(v3, (int32_t)grv_arp.octaves + 1);
            str_cpy(v3 + str_len(v3), "OCT", sizeof v3 - str_len(v3));
            fmt_int(v4, ((int32_t)grv_arp.gate + 1) * 25);
            str_cpy(v4 + str_len(v4), "%", sizeof v4 - str_len(v4));
            cv_knob_cell(4,   3,  "K1 RATE",      v1, C_CYAN);
            cv_knob_cell(122, 3,  "K2 DIRECTION", v2, C_CYAN);
            cv_knob_cell(4,   47, "K3 RANGE",     v3, C_CYAN);
            cv_knob_cell(122, 47, "K4 GATE",      v4, C_CYAN);
        } else {
            fmt_int(v1, (int32_t)grv_arp.swing);
            str_cpy(v1 + str_len(v1), "%", sizeof v1 - str_len(v1));
            str_cpy(v2, grv_arp.hold ? "ON" : "OFF", sizeof v2);
            if (grv_using_ext_clock(&set.grv)) {
                if (grv_clk.measured_tempo) fmt_int(v3, (int32_t)grv_clk.measured_tempo);
                else str_cpy(v3, "WAIT", sizeof v3);
            } else {
                fmt_int(v3, (int32_t)set.grv.tempo);
            }
            str_cpy(v4, CLKS[set.grv.clock_mode <= 2u ? set.grv.clock_mode : 0u], sizeof v4);
            cv_knob_cell(4,   3,  "K1 SWING", v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 HOLD",  v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 BPM",   v3, C_AMBER);
            cv_knob_cell(122, 47, "K4 CLOCK", v4, C_AMBER);
        }
    } else if (page == PAGE_SEQ || page == PAGE_SEQ_ACT) {
        uint32_t sv = seq_voice_idx();
        const AeroStep *st = &set.grv.steps[sv][grv_cursor];
        if (seq_subpage == 0u) {
            uint8_t disp_step = (grv_step_follow && grv_clk.playing) ? grv_clk.cur_step : grv_cursor;
            char n_aux[12];
            uint16_t nc = (sv == 1u) ? C_CYAN : C_GREEN;
            const char *n_lbl = (set.edit_target == EDIT_BOTH) ? "K2 P1/P2 NOTE"
                              : (sv == 1u) ? "K2 P2 NOTE" : "K2 P1 NOTE";
            fmt_int(v1, (int32_t)disp_step + 1);
            if (set.edit_target == EDIT_BOTH) {
                const AeroStep *d0 = &set.grv.steps[0][disp_step];
                const AeroStep *d1 = &set.grv.steps[1][disp_step];
                if (d0->velocity || d1->velocity) {
                    if (d0->velocity) fmt_note_name(v2, d0->note);
                    else              str_cpy(v2, "--", sizeof v2);
                    str_cpy(v2 + str_len(v2), "/", sizeof v2 - str_len(v2));
                    if (d1->velocity) fmt_note_name(n_aux, d1->note);
                    else              str_cpy(n_aux, "--", sizeof n_aux);
                    str_cpy(v2 + str_len(v2), n_aux, sizeof v2 - str_len(v2));
                    nc = C_CYAN;
                } else if (grv_step_follow && grv_clk.playing) {
                    str_cpy(v2, "--/--", sizeof v2);
                    nc = C_SUB;
                } else {
                    v2[0] = '(';
                    fmt_note_name(v2 + 1, grv_selected_note[0]);
                    str_cpy(v2 + str_len(v2), ")", sizeof v2 - str_len(v2));
                    nc = C_SUB;
                }
            } else {
                const AeroStep *dst = &set.grv.steps[sv][disp_step];
                if (dst->velocity) {
                    fmt_note_name(v2, dst->note);
                } else if (grv_step_follow && grv_clk.playing) {
                    str_cpy(v2, "--", sizeof v2);
                    nc = C_SUB;
                } else {
                    v2[0] = '(';
                    fmt_note_name(v2 + 1, grv_selected_note[sv]);
                    str_cpy(v2 + str_len(v2), ")", sizeof v2 - str_len(v2));
                    nc = C_SUB;
                }
            }
            fmt_int(v3, (int32_t)set.grv.seq_len);
            if (grv_using_ext_clock(&set.grv)) {
                if (grv_clk.measured_tempo) fmt_int(v4, (int32_t)grv_clk.measured_tempo);
                else str_cpy(v4, "WAIT", sizeof v4);
            } else {
                fmt_int(v4, (int32_t)set.grv.tempo);
            }
            cv_knob_cell(4,   3,  (grv_step_follow && grv_clk.playing) ? "K1 PLAY" : "K1 STEP", v1, C_CYAN);
            cv_knob_cell(122, 3,  n_lbl, v2, nc);
            cv_knob_cell(4,   47, "K3 LENGTH", v3, C_CYAN);
            cv_knob_cell(122, 47, "K4 BPM",    v4, C_CYAN);
        } else if (seq_subpage == 1u) {
            uint32_t g_raw = st->flags & 15u;
            uint32_t p_raw = (st->flags >> 4) & 7u;
            uint32_t tied  = (st->flags >> 7) & 1u;
            fmt_int(v1, (int32_t)st->velocity);
            fmt_int(v2, g_raw ? (g_raw == 15u ? 100 : (int32_t)((g_raw * 100u + 8u) / 16u)) : 50);
            str_cpy(v2 + str_len(v2), "%", sizeof v2 - str_len(v2));
            fmt_int(v3, p_raw ? (int32_t)((p_raw * 100u + 4u) / 8u) : 100);
            str_cpy(v3 + str_len(v3), "%", sizeof v3 - str_len(v3));
            str_cpy(v4, tied ? "ON" : "OFF", sizeof v4);
            cv_knob_cell(4,   3,  "K1 VELOCITY", v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 GATE",     v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 PROB",     v3, C_AMBER);
            cv_knob_cell(122, 47, "K4 TIE",      v4, C_AMBER);
        } else if (seq_subpage == 2u) {
            static const char *const CLICKS[3] = {"OFF", "REC", "ON"};
            fmt_int(v1, (int32_t)set.grv.seq_swing);
            str_cpy(v1 + str_len(v1), "%", sizeof v1 - str_len(v1));
            str_cpy(v2, CLICKS[set.grv.metronome <= 2u ? set.grv.metronome : 0u], sizeof v2);
            str_cpy(v3, set.grv.count_in ? "1 BAR" : "OFF", sizeof v3);
            fmt_int(v4, (int32_t)set.grv.seq_len);
            cv_knob_cell(4,   3,  "K1 SWING",    v1, C_CYAN);
            cv_knob_cell(122, 3,  "K2 CLICK",    v2, C_CYAN);
            cv_knob_cell(4,   47, "K3 COUNT IN", v3, C_CYAN);
            cv_knob_cell(122, 47, "K4 LENGTH",   v4, C_CYAN);
        } else if (seq_subpage == 3u) {
            static const char *const LKS[GRV_LOCK_COUNT] = {
                "OPENING", "WINDOW", "DAMPING", "VOICING", "DRIVE",
                "WALL THK", "MIC POS", "TURBUL", "VORTEX", "BORE D",
                "FORMANT", "BODY MIX", "TAPER", "TONEHOLE", "EMBOUCH"
            };
            static const char *const LKV[3] = {"1+2", "PIPE 1", "PIPE 2"};
            int32_t lk = grv_find_lock(&set.grv, grv_cursor);
            if (lk < 0) {
                str_cpy(v1, "OFF", sizeof v1);
                str_cpy(v2, "--",  sizeof v2);
                str_cpy(v3, "--",  sizeof v3);
            } else {
                uint8_t lp = set.grv.locks[lk].param;
                uint8_t lv = set.grv.locks[lk].voice;
                str_cpy(v1, LKS[lp < GRV_LOCK_COUNT ? lp : 0u], sizeof v1);
                fmt_lock_val(v2, lp, set.grv.locks[lk].value);
                str_cpy(v3, LKV[lv <= 2u ? lv : 0u], sizeof v3);
            }
            fmt_int(v4, (int32_t)grv_cursor + 1);
            cv_knob_cell(4,   3,  "K1 LOCK",  v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 VALUE", v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 PIPE",  v3, C_AMBER);
            cv_knob_cell(122, 47, "K4 STEP",  v4, C_AMBER);
        } else {
            static const char *const CLKS[3] = {"AUTO", "INT", "MIDI"};
            str_cpy(v1, CLKS[set.grv.clock_mode <= 2u ? set.grv.clock_mode : 0u], sizeof v1);
            if (grv_using_ext_clock(&set.grv)) {
                if (grv_clk.measured_tempo) fmt_int(v2, (int32_t)grv_clk.measured_tempo);
                else str_cpy(v2, "WAIT", sizeof v2);
            } else {
                fmt_int(v2, (int32_t)set.grv.tempo);
            }
            fmt_int(v3, (int32_t)set.grv.seq_len);
            str_cpy(v4, set.grv.seq_midi_out ? "ON" : "OFF", sizeof v4);
            cv_knob_cell(4,   3,  "K1 CLOCK",    v1, C_GREEN);
            cv_knob_cell(122, 3,  "K2 BPM",      v2, C_GREEN);
            cv_knob_cell(4,   47, "K3 LENGTH",   v3, C_GREEN);
            cv_knob_cell(122, 47, "K4 MIDI OUT", v4, C_GREEN);
        }
    } else {
        fmt_int(v4, (int32_t)cpu_us);
        str_cpy(v4 + str_len(v4), "us", sizeof v4 - str_len(v4));
        if (glo_subpage == 0u) {
            static const char *const BM[3] = {"AUTO", "CC2", "FIXED"};
            if (set.ch == 0u) str_cpy(v1, "OMNI", sizeof v1);
            else fmt_int(v1, (int32_t)set.ch);
            str_cpy(v2, BM[set.breath_mode <= BREATH_FIXED ? set.breath_mode : 0u], sizeof v2);
            fmt_int(v3, (int32_t)set.vib_pct);
            str_cpy(v3 + str_len(v3), "%", sizeof v3 - str_len(v3));
            cv_knob_cell(4,   3,  "K1 MIDI CH", v1, C_GREEN);
            cv_knob_cell(122, 3,  "K2 BREATH",  v2, C_GREEN);
            cv_knob_cell(4,   47, "K3 VIBRATO", v3, C_GREEN);
            cv_knob_cell(122, 47, "ISR CPU",    v4, (cpu_us > 4200u) ? C_AMBER : C_WHITE);
        } else {
            static const char *const ET[3] = {"1+2", "PIPE 1", "PIPE 2"};
            fmt_int(v1, (int32_t)fp->vel_sens);
            str_cpy(v1 + str_len(v1), "%", sizeof v1 - str_len(v1));
            str_cpy(v2, ET[set.edit_target <= EDIT_PIPE2 ? set.edit_target : 0u], sizeof v2);
            str_cpy(v3, "1>2 / 2>1", sizeof v3);
            cv_knob_cell(4,   3,  "K1 VEL SENS",  v1, C_AMBER);
            cv_knob_cell(122, 3,  "K2 EDIT PIPE", v2, C_AMBER);
            cv_knob_cell(4,   47, "K3 COPY PIPE", v3, C_AMBER);
            cv_knob_cell(122, 47, "ISR CPU",      v4, (cpu_us > 4200u) ? C_AMBER : C_WHITE);
        }
    }
    cv_blit(0u, 149u);
}

#endif /* AERO_UI_KNOBS_H */
