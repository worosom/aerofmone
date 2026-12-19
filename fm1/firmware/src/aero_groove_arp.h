/* SPDX-License-Identifier: GPL-3.0-only */
/* Arpeggiator & live-key pitch ownership engine for AeroFM-1, adapted from M-VAVE fm1_open. */
#ifndef AERO_GROOVE_ARP_H
#define AERO_GROOVE_ARP_H

#include "aero_groove_data.h"

static void grv_arp_pack_to_store(AeroGrooveStore *g) {
    g->arp[0] = (uint8_t)((grv_arp.rate & 3u) | ((grv_arp.mode & 3u) << 2)
              | ((grv_arp.octaves & 3u) << 4) | ((grv_arp.gate & 3u) << 6));
    g->arp[1] = (uint8_t)((grv_arp.swing & 63u) | ((grv_arp.hold & 1u) << 6)
              | ((grv_arp.enabled & 1u) << 7));
}

static void grv_arp_unpack_from_store(const AeroGrooveStore *g) {
    grv_arp.rate    = g->arp[0] & 3u;
    grv_arp.mode    = (g->arp[0] >> 2) & 3u;
    grv_arp.octaves = (g->arp[0] >> 4) & 3u;
    grv_arp.gate    = (g->arp[0] >> 6) & 3u;
    grv_arp.swing   = g->arp[1] & 63u;
    if (grv_arp.swing > 50u) grv_arp.swing = 50u;
    grv_arp.hold    = (g->arp[1] >> 6) & 1u;
    grv_arp.enabled = (g->arp[1] >> 7) & 1u;
}

static uint8_t grv_gen_holds_note(uint8_t note) {
    return (grv_arp.note == note || grv_clk.seq_note[0] == note || grv_clk.seq_note[1] == note) ? 1u : 0u;
}

/* Live key & Arpeggiator pitch ownership (fm1_open sound.c: groove_note_ex):
 * source: 0 = live key/MIDI, 2 = arpeggiator
 * (2-voice Sequencer uses dedicated per-pipe grv_release_seq_voice / grv_sequence_event.)
 */
static void grv_emit_note(const AeroGrooveStore *g, uint8_t note, uint8_t vel, uint8_t source, uint8_t force_slur, uint8_t send_live_midi) {
    if (note > 127u) return;
    uint8_t prev_gen = grv_gen_holds_note(note);
    uint8_t prev_on  = grv_sounded[note];

    if (source == 2u) {
        grv_arp.note = vel ? note : 0xFFu;
    } else {
        if (vel) {
            /* Fresh chord replaces latched chord once all physical keys were released (fm1_open sound.c:446) */
            if (grv_arp.enabled && grv_arp.hold && grv_arp.held == 0u) {
                if (grv_arp.note != 0xFFu) {
                    uint8_t old_n = grv_arp.note;
                    grv_arp.note = 0xFFu;
                    if (grv_sounded[old_n]) {
                        grv_sounded[old_n] = 0u;
                        aero_synth_note_off(old_n);
                        if (g->seq_midi_out && !grv_gen_holds_note(old_n)) {
                            aero_midi_note_out(0u, old_n, 0u);
                        }
                    }
                }
                grv_arp.cur_idx = 0xFFu;
                grv_arp.next = grv_arp.started = grv_arp.descending = grv_arp.odd = 0u;
                grv_arp.tick = 0u;
                grv_arp.phase = 0u;
                memset(grv_arp.velocity, 0, sizeof grv_arp.velocity);
                prev_on = grv_sounded[note];
            }
            if (grv_live[note] == 0u) grv_arp.held++;
            if (grv_live[note] < 255u) grv_live[note]++;
            grv_arp.velocity[note] = vel;
            grv_arp.latched = 1u;
        } else if (grv_live[note] > 0u) {
            grv_live[note]--;
            if (grv_live[note] == 0u && grv_arp.held > 0u) grv_arp.held--;
            if (grv_live[note] == 0u && !grv_arp.hold) {
                grv_arp.velocity[note] = 0u;
            }
        }
    }

    uint8_t next_gen    = grv_gen_holds_note(note);
    uint8_t live_direct = (!grv_arp.enabled || (grv_writing && !grv_clk.playing)) && (grv_live[note] > 0u);
    uint8_t next_on     = live_direct || (grv_arp.note == note);

    /* MIDI output: generated notes when seq_midi_out is on; live panel notes when ARP is off */
    if (source != 0u) {
        if (g->seq_midi_out && prev_gen != next_gen) {
            aero_midi_note_out(next_gen ? 1u : 0u, note, next_gen ? vel : 0u);
        }
    } else if (send_live_midi && !grv_arp.enabled) {
        aero_midi_note_out(vel ? 1u : 0u, note, vel);
    }

    if (!prev_on && next_on) {
        grv_sounded[note] = 1u;
        aero_synth_note_on(note, vel ? vel : 100u, force_slur);
    } else if (prev_on && !next_on) {
        grv_sounded[note] = 0u;
        aero_synth_note_off(note);
    } else if (prev_on && next_on && vel > 0u && source != 0u && !force_slur) {
        aero_synth_note_on(note, vel, 0u);
    }
}

static void grv_arp_restart(const AeroGrooveStore *g) {
    if (grv_arp.note != 0xFFu) {
        grv_emit_note(g, grv_arp.note, 0u, 2u, 0u, 0u);
    }
    grv_arp.cur_idx = 0xFFu;
    grv_arp.next = grv_arp.started = grv_arp.descending = grv_arp.odd = 0u;
    grv_arp.tick = 0u;
    grv_arp.phase = 0u;
}

static void grv_arp_reset(const AeroGrooveStore *g, uint8_t clear_latch) {
    uint32_t n;
    grv_arp_restart(g);
    if (clear_latch) {
        for (n = 0; n < 128u; n++) {
            if (!grv_live[n]) grv_arp.velocity[n] = 0u;
        }
        grv_arp.latched = (grv_arp.held != 0u) ? 1u : 0u;
    }
}

static void grv_release_seq_voice(const AeroGrooveStore *g, uint8_t v) {
    if (v >= GRV_VOICES) return;
    if (grv_clk.seq_note[v] != 0xFFu) {
        uint8_t old_n = grv_clk.seq_note[v];
        grv_clk.seq_note[v] = 0xFFu;
        aero_seq_voice_off(v);
        if (g->seq_midi_out && !grv_gen_holds_note(old_n)) {
            aero_midi_note_out(0u, old_n, 0u);
        }
    }
    grv_clk.gate_lim[v] = 0u;
    grv_clk.tied[v]     = 0u;
}

static void grv_release_seq(const AeroGrooveStore *g) {
    for (uint8_t v = 0u; v < GRV_VOICES; v++) {
        grv_release_seq_voice(g, v);
    }
    grv_lock_param = 0xFFu;
    grv_lock_voice = 0u;
}

static void grv_init(AeroGrooveStore *g) {
    memset(&grv_arp, 0, sizeof grv_arp);
    memset(&grv_clk, 0, sizeof grv_clk);
    memset(&grv_tap, 0, sizeof grv_tap);
    memset(&grv_clip, 0, sizeof grv_clip);
    memset(grv_live, 0, sizeof grv_live);
    memset(grv_sounded, 0, sizeof grv_sounded);
    memset(grv_rec_held, 0, sizeof grv_rec_held);

    grv_arp.note    = 0xFFu;
    grv_arp.cur_idx = 0xFFu;
    grv_arp.random  = 0x9E3779B9u;
    grv_arp_unpack_from_store(g);

    grv_clk.first       = 1u;
    grv_clk.random      = 0x6D2B79F5u;
    grv_clk.length      = g->seq_len;
    grv_clk.seq_note[0] = 0xFFu;
    grv_clk.seq_note[1] = 0xFFu;

    grv_writing          = 0u;
    grv_cursor           = 0u;
    grv_selected_note[0] = 67u;
    grv_selected_note[1] = 39u;
    grv_step_follow      = 1u;
    grv_lock_param       = 0xFFu;
    grv_lock_voice       = 0u;
}

static void grv_panic_all(const AeroGrooveStore *g) {
    uint32_t n;
    for (n = 0; n < 128u; n++) {
        if (grv_gen_holds_note((uint8_t)n)) {
            if (g->seq_midi_out) aero_midi_note_out(0u, (uint8_t)n, 0u);
        }
        grv_live[n] = 0u;
        grv_sounded[n] = 0u;
        grv_arp.velocity[n] = 0u;
    }
    grv_arp.note = 0xFFu;
    grv_arp.cur_idx = 0xFFu;
    grv_arp.held = 0u;
    grv_arp.latched = 0u;
    grv_arp.next = grv_arp.started = grv_arp.descending = grv_arp.odd = 0u;
    grv_arp.phase = grv_arp.tick = 0u;
    for (uint32_t v = 0u; v < GRV_VOICES; v++) {
        grv_clk.seq_note[v] = 0xFFu;
        grv_clk.gate_lim[v] = 0u;
        grv_clk.tied[v]     = 0u;
    }
    grv_lock_param = 0xFFu;
    grv_lock_voice = 0u;
    memset(grv_rec_held, 0, sizeof grv_rec_held);
    aero_synth_all_off();
}

/* Build expanded sorted ARP pitch list (for playback AND ARP visualizer!) */
static uint32_t grv_arp_collect_notes(uint8_t out_notes[128], uint8_t out_vel[128]) {
    uint32_t count = 0u, pitch, oct;
    if (!(grv_arp.held || (grv_arp.hold && grv_arp.latched))) return 0u;
    for (pitch = 0; pitch < 128u; pitch++) {
        for (oct = 0; oct <= grv_arp.octaves && oct * 12u <= pitch; oct++) {
            uint8_t v = grv_arp.velocity[pitch - oct * 12u];
            if (v) {
                out_notes[count] = (uint8_t)pitch;
                out_vel[count]   = v;
                count++;
                break;
            }
        }
    }
    return count;
}

static void grv_arp_next(const AeroGrooveStore *g) {
    uint8_t notes[128], vels[128];
    uint32_t count = grv_arp_collect_notes(notes, vels);
    if (!count) {
        grv_arp_restart(g);
        return;
    }

    uint32_t index = grv_arp.next;
    uint32_t mode  = grv_arp.mode;
    if (!grv_arp.started || index >= count) {
        index = (mode == 1u) ? (count - 1u) : 0u;
    }
    if (mode == 3u) {
        uint32_t r = grv_arp.random;
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        grv_arp.random = r;
        index = r % count;
    }

    uint8_t next_note = notes[index];
    uint8_t next_vel  = vels[index];
    uint8_t prev_note = grv_arp.note;
    uint8_t full_legato = (grv_arp.gate == 3u && prev_note != 0xFFu);
    grv_arp.cur_idx = (uint8_t)index;

    if (full_legato && next_note != prev_note) {
        /* 100% gate: overlap new pitch before releasing previous pitch for true wind slur */
        grv_emit_note(g, next_note, next_vel, 2u, 1u, 0u);
        if (!(grv_live[prev_note] && !grv_arp.enabled) && grv_sounded[prev_note]) {
            grv_sounded[prev_note] = 0u;
            aero_synth_note_off(prev_note);
            if (g->seq_midi_out && !grv_gen_holds_note(prev_note)) {
                aero_midi_note_out(0u, prev_note, 0u);
            }
        }
    } else {
        if (prev_note != 0xFFu && prev_note != next_note) {
            grv_emit_note(g, prev_note, 0u, 2u, 0u, 0u);
        }
        grv_emit_note(g, next_note, next_vel, 2u, full_legato, 0u);
    }

    grv_arp.started = 1u;
    if (mode == 1u) {
        index = index ? (index - 1u) : (count - 1u);
    } else if (mode == 2u && count > 1u) {
        if (index == 0u) grv_arp.descending = 0u;
        if (index == count - 1u) grv_arp.descending = 1u;
        index = grv_arp.descending ? (index - 1u) : (index + 1u);
    } else {
        index = (index + 1u) % count;
    }
    grv_arp.next = (uint8_t)index;
}

static uint32_t grv_arp_period(uint8_t external) {
    uint32_t base = 24u >> grv_arp.rate;
    uint32_t shift = (base * (uint32_t)grv_arp.swing + 50u) / 100u;
    if (shift > base / 2u) shift = base / 2u;
    if (!external) {
        base *= GRV_PERIOD;
        shift = (base / 100u) * (uint32_t)grv_arp.swing;
    }
    return grv_arp.odd ? (base - shift) : (base + shift);
}

#endif /* AERO_GROOVE_ARP_H */
