/* SPDX-License-Identifier: GPL-3.0-only */
/* Dual-Voice 128-Step Sequencer, MIDI clock sync, step recording & pattern actions for AeroFM-1,
 * adapted from M-VAVE fm1_open (https://github.com/m-vave/fm1_open — GPL-3.0-only).
 */
#ifndef AERO_GROOVE_H
#define AERO_GROOVE_H

#include "aero_groove_data.h"
#include "aero_groove_arp.h"

static uint32_t grv_step_period(const AeroGrooveStore *g) {
    int32_t sw = (grv_clk.tick & 1u) ? -(int32_t)g->seq_swing : (int32_t)g->seq_swing;
    return (GRV_PERIOD / 100u) * (uint32_t)(100 + sw);
}

static uint32_t grv_step_pulses(const AeroGrooveStore *g) {
    uint32_t shift = ((uint32_t)g->seq_swing * 3u + 25u) / 50u;
    return (grv_clk.tick & 1u) ? (6u - shift) : (6u + shift);
}

static uint32_t grv_step_gate16(const AeroStep *v) {
    uint32_t g = v->flags & 15u;
    return g ? (g == 15u ? 16u : g) : 8u;
}

static void grv_sequence_event(const AeroGrooveStore *g, uint8_t ext_clk) {
    /* Quarter-note metronome click & count-in (fm1_open sequencer.c:170-177) */
    if ((grv_clk.tick & 3u) == 0u &&
        (grv_clk.countdown || g->metronome == 2u || (g->metronome == 1u && grv_writing))) {
        aero_trigger_click((grv_clk.tick & 15u) == 0u ? 1u : 0u);
    }
    if (grv_clk.countdown) {
        grv_clk.countdown--;
        if (grv_clk.countdown > 0u) return;
    }

    uint32_t s = grv_clk.next_step;
    if (s == 0u) grv_clk.length = g->seq_len;
    grv_clk.cur_step  = (uint8_t)s;
    grv_clk.next_step = (uint8_t)((s + 1u) % grv_clk.length);

    /* Restore & apply per-step acoustic parameter lock */
    grv_lock_param = 0xFFu;
    grv_lock_voice = 0u;
    for (uint32_t l = 0; l < GRV_LOCKS; l++) {
        if (g->locks[l].step == (uint8_t)s && g->locks[l].param < GRV_LOCK_COUNT) {
            grv_lock_param = g->locks[l].param;
            grv_lock_val   = g->locks[l].value;
            grv_lock_voice = g->locks[l].voice;
            break;
        }
    }

    uint32_t sp_pulses = ext_clk ? grv_step_pulses(g) : 0u;
    uint32_t sp_period = ext_clk ? 0u : grv_step_period(g);

    for (uint8_t v = 0u; v < GRV_VOICES; v++) {
        const AeroStep *st = &g->steps[v][s];
        uint32_t prob = (st->flags >> 4) & 7u;
        grv_clk.random ^= grv_clk.random << 13;
        grv_clk.random ^= grv_clk.random >> 17;
        grv_clk.random ^= grv_clk.random << 5;
        if (prob && (grv_clk.random & 7u) >= prob) {
            grv_release_seq_voice(g, v);
            continue;
        }

        if (st->velocity == 0u) {
            if (!grv_clk.tied[v]) grv_release_seq_voice(g, v);
            grv_clk.tied[v] = 0u;
            continue;
        }

        uint8_t prev_note = grv_clk.seq_note[v];
        uint8_t was_tied  = grv_clk.tied[v];
        if (was_tied && prev_note != 0xFFu && prev_note != st->note) {
            /* Tied step transitions pitch smoothly without closing breath gate */
            uint8_t already_on = grv_gen_holds_note(st->note);
            grv_clk.seq_note[v] = st->note;
            aero_seq_voice_on(v, st->note, st->velocity, 1u);
            if (g->seq_midi_out) {
                if (!already_on) aero_midi_note_out(1u, st->note, st->velocity);
                if (!grv_gen_holds_note(prev_note)) aero_midi_note_out(0u, prev_note, 0u);
            }
        } else if (was_tied && prev_note == st->note) {
            /* Same note tied across steps: sustain breath uninterrupted! */
            aero_seq_voice_on(v, st->note, st->velocity, 1u);
        } else {
            if (prev_note != 0xFFu) {
                grv_clk.seq_note[v] = 0xFFu;
                if (g->seq_midi_out && !grv_gen_holds_note(prev_note)) {
                    aero_midi_note_out(0u, prev_note, 0u);
                }
            }
            uint8_t already_on = grv_gen_holds_note(st->note);
            grv_clk.seq_note[v] = st->note;
            aero_seq_voice_on(v, st->note, st->velocity, 0u);
            if (g->seq_midi_out && !already_on) {
                aero_midi_note_out(1u, st->note, st->velocity);
            }
        }

        grv_clk.tied[v] = (st->flags >> 7) & 1u;
        uint32_t g16 = grv_step_gate16(st);
        grv_clk.gate_lim[v] = ext_clk
                            ? ((sp_pulses * g16 + 15u) / 16u)
                            : ((sp_period / 16u) * g16);
    }
}

static void grv_transport(const AeroGrooveStore *g, uint8_t status) {
    if (status == 0xFAu || status == 0xFFu) { /* START or REWIND-STOP */
        grv_release_seq(g);
        grv_arp_reset(g, status == 0xFFu ? 1u : 0u);
        grv_clk.phase = 0u;
        grv_clk.tick  = 0u;
        grv_clk.pulse = 0u;
        grv_clk.first = 1u;
        grv_clk.playing   = (status == 0xFAu) ? 1u : 0u;
        grv_clk.countdown = (status == 0xFAu && g->count_in && grv_writing) ? 17u : 0u;
        grv_clk.cur_step  = 0u;
        grv_clk.next_step = 0u;
        grv_clk.length    = g->seq_len;
        grv_clk.lost      = 0u;
        grv_clk.age       = 0u;
    } else if (status == 0xFBu) { /* CONTINUE */
        grv_clk.playing = 1u;
        grv_clk.lost    = 0u;
        grv_clk.age     = 0u;
    } else if (status == 0xFCu) { /* STOP */
        grv_clk.playing   = 0u;
        grv_clk.countdown = 0u;
        grv_release_seq(g);
        grv_arp_reset(g, 1u);
        grv_clk.length    = g->seq_len;
        grv_clk.next_step %= grv_clk.length;
        grv_clk.cur_step  %= grv_clk.length;
    }
}

static void grv_on_midi_clock_pulse(const AeroGrooveStore *g) {
    if (g->clock_mode == GRV_CLK_INT) return;
    if (grv_clk.seen && grv_clk.age < FS * 2u) {
        grv_clk.intervals += grv_clk.age;
        if (++grv_clk.measured == 24u) {
            uint32_t bpm = grv_clk.intervals ? (GRV_PERIOD + grv_clk.intervals / 2u) / grv_clk.intervals : 0u;
            grv_clk.measured_tempo = (uint16_t)(bpm > 300u ? 300u : bpm);
            grv_clk.intervals = 0u;
            grv_clk.measured  = 0u;
        }
    } else {
        grv_clk.intervals = 0u;
        grv_clk.measured  = 0u;
        grv_clk.measured_tempo = 0u;
    }
    grv_clk.seen = 1u;
    grv_clk.lost = 0u;
    grv_clk.age  = 0u;

    if (grv_clk.playing) {
        /* ARP external clock step */
        if (!grv_arp.enabled || !(grv_arp.held || (grv_arp.hold && grv_arp.latched))) {
            grv_arp_restart(g);
        } else {
            uint32_t p = grv_arp_period(1u);
            if (!grv_arp.started) {
                grv_arp.tick = 0u;
                grv_arp_next(g);
            } else if (++grv_arp.tick >= p) {
                grv_arp.tick = 0u;
                grv_arp.odd ^= 1u;
                grv_arp_next(g);
                p = grv_arp_period(1u);
            }
            if (grv_arp.gate < 3u && grv_arp.tick >= (p * ((uint32_t)grv_arp.gate + 1u) + 3u) / 4u && grv_arp.note != 0xFFu) {
                grv_emit_note(g, grv_arp.note, 0u, 2u, 0u, 0u);
            }
        }

        /* SEQ external clock step */
        if (grv_clk.first) {
            grv_clk.first = 0u;
            grv_sequence_event(g, 1u);
        } else {
            for (uint8_t v = 0u; v < GRV_VOICES; v++) {
                if (grv_clk.gate_lim[v] && !grv_clk.tied[v] &&
                    grv_step_gate16(&g->steps[v][grv_clk.cur_step]) < 16u) {
                    if (--grv_clk.gate_lim[v] == 0u) grv_release_seq_voice(g, v);
                }
            }
            if (++grv_clk.pulse >= grv_step_pulses(g)) {
                grv_clk.pulse = 0u;
                grv_clk.tick  = (uint8_t)((grv_clk.tick + 1u) & 127u);
                grv_sequence_event(g, 1u);
            }
        }
    }
}

/* Sample-synchronous ARP + Dual-Voice SEQ stepping called directly inside app_audio() */
static void grv_step_audio(const AeroGrooveStore *g, uint32_t nframes) {
    if (nframes == 0u) return;
    grv_audio_frames += nframes;

    if (grv_clk.age < FS * 2u) {
        grv_clk.age += nframes;
    }

    /* 1. Drain real-time MIDI clock / transport bytes (captured in TIMER5 via MIDI_RT_HOOK) */
    while (grv_rt_r != grv_rt_w) {
        uint8_t st = grv_rt_q[grv_rt_r & 63u];
        grv_rt_r++;
        if (g->clock_mode == GRV_CLK_INT) continue;
        if (st == 0xF8u) grv_on_midi_clock_pulse(g);
        else grv_transport(g, st);
    }

    /* 2. External MIDI clock timeout check (2 seconds, fm1_open sequencer.c:382-389) */
    if (grv_using_ext_clock(g)) {
        if (grv_clk.age >= FS * 2u && (grv_clk.playing || grv_clk.seen)) {
            grv_clk.seen = 0u;
            grv_clk.lost = 1u;
            grv_clk.measured_tempo = 0u;
            if (g->clock_mode == GRV_CLK_MIDI) {
                grv_transport(g, 0xFCu);
            }
        }
        if (grv_using_ext_clock(g)) return;
    }

    /* 3. Internal clock stepping in 32-frame (~0.725 ms) sub-slices locked to I2S sample rate */
    uint32_t bpm = (g->tempo >= 30u && g->tempo <= 300u) ? g->tempo : 150u;
    uint32_t dt_total = nframes;
    while (dt_total > 0u) {
        uint32_t blk = (dt_total > 32u) ? 32u : dt_total;
        dt_total -= blk;

        /* Arpeggiator runs on internal BPM even while SEQ transport is stopped (fm1_open sound.c:605) */
        if (!grv_arp.enabled || !(grv_arp.held || (grv_arp.hold && grv_arp.latched))) {
            grv_arp_restart(g);
        } else {
            uint32_t p = grv_arp_period(0u);
            if (!grv_arp.started) {
                grv_arp.phase = 0u;
                grv_arp_next(g);
            } else if (grv_arp.phase >= p) {
                grv_arp.phase -= p;
                grv_arp.odd ^= 1u;
                grv_arp_next(g);
                p = grv_arp_period(0u);
            }
            if (grv_arp.gate < 3u && grv_arp.phase >= (p / 4u) * ((uint32_t)grv_arp.gate + 1u) && grv_arp.note != 0xFFu) {
                grv_emit_note(g, grv_arp.note, 0u, 2u, 0u, 0u);
            }
            grv_arp.phase += bpm * 24u * blk;
        }

        /* Dual-Voice 128-Step Sequencer */
        if (grv_clk.playing) {
            uint32_t sp = grv_step_period(g);
            if (grv_clk.first || grv_clk.phase >= sp) {
                if (grv_clk.first) {
                    grv_clk.first = 0u;
                } else {
                    grv_clk.phase -= sp;
                    grv_clk.tick = (uint8_t)((grv_clk.tick + 1u) & 127u);
                }
                grv_sequence_event(g, 0u);
                sp = grv_step_period(g);
            }
            for (uint8_t v = 0u; v < GRV_VOICES; v++) {
                if (grv_clk.gate_lim[v] && !grv_clk.tied[v] &&
                    grv_step_gate16(&g->steps[v][grv_clk.cur_step]) < 16u &&
                    grv_clk.phase >= grv_clk.gate_lim[v]) {
                    grv_release_seq_voice(g, v);
                }
            }
            grv_clk.phase += bpm * 4u * blk;
        }
    }
}

/* Quantized record step index (fm1_open sequencer.c:427) */
static uint8_t grv_record_position(const AeroGrooveStore *g) {
    if (!grv_clk.playing) return 255u;
    if (grv_clk.countdown) return 254u;
    if (grv_clk.first) return grv_clk.next_step;
    uint8_t late = grv_using_ext_clock(g)
                 ? (grv_clk.pulse * 2u >= grv_step_pulses(g))
                 : (grv_clk.phase >= grv_step_period(g) / 2u);
    return late ? grv_clk.next_step : grv_clk.cur_step;
}

/* Live key / MIDI note input handler with per-voice step & live overdub recording */
static uint8_t grv_input_note(AeroGrooveStore *g, uint8_t rec_voice, uint8_t on, uint8_t note, uint8_t vel, uint8_t from_panel) {
    uint8_t changed = 0u;
    if (note > 127u) return 0u;
    if (rec_voice >= GRV_VOICES) rec_voice = 0u;

    if (grv_writing) {
        uint8_t pos = grv_record_position(g);
        if (pos != 254u) { /* Ignore during count-in */
            uint32_t w = note >> 5;
            uint32_t bit = 1u << (note & 31u);
            uint32_t was_held = grv_rec_held[w] & bit;
            if (on && vel > 0u) grv_rec_held[w] |= bit;
            else grv_rec_held[w] &= ~bit;

            uint8_t step = (pos == 255u) ? grv_cursor : pos;
            if (step < g->seq_len && on && vel > 0u) {
                g->steps[rec_voice][step].note     = note;
                g->steps[rec_voice][step].velocity = vel;
                grv_selected_note[rec_voice]       = note;
                changed = 1u;
            }
            /* Step-record while stopped advances cursor once all keys are released */
            uint32_t any_held = grv_rec_held[0] | grv_rec_held[1] | grv_rec_held[2] | grv_rec_held[3];
            if (pos == 255u && was_held && !any_held && (!on || vel == 0u)) {
                grv_cursor = (uint8_t)((grv_cursor + 1u) % g->seq_len);
                grv_step_follow = 0u;
                changed = 1u;
            }
        }
    } else if (on && vel > 0u) {
        grv_selected_note[rec_voice] = note;
    }

    grv_emit_note(g, note, on ? vel : 0u, 0u, 0u, from_panel);
    return changed;
}

/* Tap tempo (fm1_open sequencer.c:533-561) */
static int32_t grv_tap_tempo(AeroGrooveStore *g, uint32_t now_ms) {
    if (grv_using_ext_clock(g)) { grv_tap.armed = 0u; return -1; }
    uint32_t dt = now_ms - grv_tap.last_ms;
    if (!grv_tap.armed || dt > 2400u) {
        grv_tap.last_ms = now_ms;
        grv_tap.armed   = 1u;
        grv_tap.count   = 0u;
        grv_tap.next    = 0u;
        return 0;
    }
    if (dt < 160u) return 0;
    grv_tap.last_ms = now_ms;
    if (grv_tap.count > 0u) {
        uint32_t prev = grv_tap.interval[(grv_tap.next + 3u) & 3u];
        if (dt * 4u < prev * 3u || dt * 3u > prev * 4u) {
            grv_tap.count = 0u;
            grv_tap.next  = 0u;
        }
    }
    grv_tap.interval[grv_tap.next] = (uint16_t)dt;
    grv_tap.next = (grv_tap.next + 1u) & 3u;
    if (grv_tap.count < 4u) grv_tap.count++;
    uint32_t sum = 0u;
    for (uint32_t i = 0; i < grv_tap.count; i++) sum += grv_tap.interval[i];
    if (sum == 0u) return 0;
    uint32_t bpm = (60000u * grv_tap.count + sum / 2u) / sum;
    if (bpm < 30u) bpm = 30u;
    if (bpm > 300u) bpm = 300u;
    g->tempo = (uint16_t)bpm;
    return (int32_t)bpm;
}

static uint8_t grv_step_first(const AeroGrooveStore *g) {
    uint8_t ref = (grv_step_follow && grv_clk.playing) ? grv_clk.cur_step : grv_cursor;
    return (uint8_t)((ref % g->seq_len) & ~15u);
}

static void grv_toggle_step(AeroGrooveStore *g, uint8_t voice, uint8_t step) {
    if (voice >= GRV_VOICES || step >= GRV_STEPS) return;
    uint8_t enabled = g->steps[voice][step].velocity != 0u;
    if (enabled) {
        grv_selected_note[voice] = g->steps[voice][step].note;
        g->steps[voice][step].velocity = 0u;
    } else {
        g->steps[voice][step].note     = grv_selected_note[voice];
        g->steps[voice][step].velocity = 100u;
    }
    grv_cursor = step;
    grv_step_follow = 0u;
}

static int32_t grv_find_lock(const AeroGrooveStore *g, uint8_t step) {
    for (uint32_t i = 0; i < GRV_LOCKS; i++) {
        if (g->locks[i].step == step) return (int32_t)i;
    }
    return -1;
}

/* Copy / Paste / Clear / Repeat / Preset pattern actions (edit_target: 0=BOTH, 1=PIPE1, 2=PIPE2) */
static int grv_exec_action(AeroGrooveStore *g, uint32_t act, uint8_t edit_target) {
    uint32_t i, j, v;
    if (act >= GRV_ACT_COPY_STEP && act <= GRV_ACT_COPY_ALL) {
        uint32_t scope = act - GRV_ACT_COPY_STEP;
        uint32_t first = (scope == 2u) ? 0u : (scope == 1u) ? (grv_cursor & ~15u) : grv_cursor;
        uint32_t count = (scope == 2u) ? GRV_STEPS : (scope == 1u) ? 16u : 1u;
        if (edit_target == 0u) {
            for (v = 0u; v < GRV_VOICES; v++) {
                memcpy(grv_clip.steps[v], g->steps[v] + first, count * sizeof(AeroStep));
            }
            grv_clip.vmask = 3u;
        } else {
            uint32_t sv = (edit_target == 2u) ? 1u : 0u;
            memcpy(grv_clip.steps[0], g->steps[sv] + first, count * sizeof(AeroStep));
            grv_clip.vmask = 1u;
        }
        for (i = 0; i < GRV_LOCKS; i++) {
            grv_clip.locks[i] = g->locks[i];
            if (grv_clip.locks[i].step < first || grv_clip.locks[i].step >= first + count) {
                grv_clip.locks[i].step = 0xFFu;
            } else {
                grv_clip.locks[i].step = (uint8_t)(grv_clip.locks[i].step - first);
            }
        }
        grv_clip.count = (uint8_t)count;
        grv_clip.ready = 1u;
        return 0;
    }
    if (act >= GRV_ACT_PASTE_STEP && act <= GRV_ACT_PASTE_ALL) {
        uint32_t scope = act - GRV_ACT_PASTE_STEP;
        uint32_t first = (scope == 2u) ? 0u : (scope == 1u) ? (grv_cursor & ~15u) : grv_cursor;
        uint32_t count = (scope == 2u) ? GRV_STEPS : (scope == 1u) ? 16u : 1u;
        if (!grv_clip.ready || grv_clip.count != count) return -1;
        if (edit_target == 0u) {
            if (grv_clip.vmask == 3u) {
                for (v = 0u; v < GRV_VOICES; v++) {
                    memcpy(g->steps[v] + first, grv_clip.steps[v], count * sizeof(AeroStep));
                }
            } else {
                memcpy(g->steps[0] + first, grv_clip.steps[0], count * sizeof(AeroStep));
            }
        } else {
            uint32_t dv = (edit_target == 2u) ? 1u : 0u;
            uint32_t sv = (grv_clip.vmask == 3u) ? dv : 0u;
            memcpy(g->steps[dv] + first, grv_clip.steps[sv], count * sizeof(AeroStep));
        }
        for (i = 0; i < GRV_LOCKS; i++) {
            if (g->locks[i].step >= first && g->locks[i].step < first + count) {
                g->locks[i].step = 0xFFu;
            }
        }
        for (i = 0; i < GRV_LOCKS; i++) {
            if (grv_clip.locks[i].step != 0xFFu) {
                for (j = 0; j < GRV_LOCKS; j++) {
                    if (g->locks[j].step == 0xFFu) {
                        g->locks[j] = grv_clip.locks[i];
                        g->locks[j].step = (uint8_t)(grv_clip.locks[i].step + first);
                        break;
                    }
                }
            }
        }
        return 0;
    }
    if (act >= GRV_ACT_CLEAR_STEP && act <= GRV_ACT_CLEAR_ALL) {
        uint32_t scope = act - GRV_ACT_CLEAR_STEP;
        uint32_t first = (scope == 2u) ? 0u : (scope == 1u) ? (grv_cursor & ~15u) : grv_cursor;
        uint32_t count = (scope == 2u) ? GRV_STEPS : (scope == 1u) ? 16u : 1u;
        uint8_t vmask  = (edit_target == 1u) ? 0x01u : (edit_target == 2u) ? 0x02u : 0x03u;
        for (v = 0u; v < GRV_VOICES; v++) {
            if (!((vmask >> v) & 1u)) continue;
            uint8_t def_n = (v == 0u) ? 67u : 39u;
            for (i = 0; i < count; i++) {
                g->steps[v][first + i].note     = def_n;
                g->steps[v][first + i].velocity = 0u;
                g->steps[v][first + i].flags    = 0u;
            }
            if (scope == 2u) grv_release_seq_voice(g, (uint8_t)v);
        }
        if (edit_target == 0u) {
            for (i = 0; i < GRV_LOCKS; i++) {
                if (g->locks[i].step >= first && g->locks[i].step < first + count) {
                    g->locks[i].step = 0xFFu;
                }
            }
            if (scope == 2u) { grv_lock_param = 0xFFu; grv_lock_voice = 0u; }
        }
        return 0;
    }
    if (act >= GRV_ACT_REPEAT_32 && act <= GRV_ACT_REPEAT_128) {
        uint32_t target = (act == GRV_ACT_REPEAT_128) ? 128u : ((act - GRV_ACT_REPEAT_32 + 2u) * 16u);
        uint32_t src_len = g->seq_len;
        if (src_len >= target) return -1;
        for (v = 0u; v < GRV_VOICES; v++) {
            for (i = src_len; i < target; i++) {
                g->steps[v][i] = g->steps[v][i % src_len];
            }
        }
        g->seq_len = (uint8_t)target;
        if (!grv_clk.playing) grv_clk.length = (uint8_t)target;
        return 0;
    }
    if (act == GRV_ACT_LOAD_LAMOUR || act == GRV_ACT_LOAD_HOOK) {
        grv_release_seq(g);
        if (act == GRV_ACT_LOAD_LAMOUR) grv_load_lamour(g);
        else                            grv_load_default_hook(g);
        grv_clk.length = g->seq_len;
        if (!grv_clk.playing) {
            grv_clk.cur_step  = 0u;
            grv_clk.next_step = 0u;
        } else {
            grv_clk.cur_step  %= g->seq_len;
            grv_clk.next_step %= g->seq_len;
        }
        grv_cursor = 0u;
        return 0;
    }
    if (act == GRV_ACT_STOP_REWIND) {
        grv_writing = 0u;
        grv_transport(g, 0xFFu);
        return 0;
    }
    return -1;
}

#endif /* AERO_GROOVE_H */
