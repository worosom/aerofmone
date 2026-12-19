/* SPDX-License-Identifier: GPL-3.0-only */
#include "aerofmone_dsp.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void write_u16_le(FILE *f, uint16_t v) {
    uint8_t b[2] = { (uint8_t)(v & 0xFFu), (uint8_t)((v >> 8) & 0xFFu) };
    fwrite(b, 1, 2, f);
}

static void write_u32_le(FILE *f, uint32_t v) {
    uint8_t b[4] = {
        (uint8_t)(v & 0xFFu),
        (uint8_t)((v >> 8) & 0xFFu),
        (uint8_t)((v >> 16) & 0xFFu),
        (uint8_t)((v >> 24) & 0xFFu)
    };
    fwrite(b, 1, 4, f);
}

static void write_wav_header(FILE *f, uint32_t sample_rate, uint32_t num_samples) {
    uint32_t data_bytes = num_samples * 2u;
    fwrite("RIFF", 1, 4, f);
    write_u32_le(f, 36u + data_bytes);
    fwrite("WAVEfmt ", 1, 8, f);
    write_u32_le(f, 16u);
    write_u16_le(f, 1u);               /* PCM */
    write_u16_le(f, 1u);               /* Mono */
    write_u32_le(f, sample_rate);
    write_u32_le(f, sample_rate * 2u); /* Byte rate */
    write_u16_le(f, 2u);               /* Block align */
    write_u16_le(f, 16u);              /* Bits per sample */
    fwrite("data", 1, 4, f);
    write_u32_le(f, data_bytes);
}

int main(void) {
    const uint32_t fs          = 48000u;
    const uint32_t block_size  = 64u;
    const float    duration_s  = 10.0f;
    const uint32_t total_samp  = (uint32_t)(duration_s * (float)fs);

    FILE *fp = fopen("/Users/alex/.gemini/antigravity-cli/brain/fff5d5ba-54f6-4d60-af02-29bafbbd6ebb/scratch/aerophone_test.wav", "wb");
    if (!fp) {
        fprintf(stderr, "Failed to open scratch/aerophone_test.wav\n");
        return 1;
    }
    write_wav_header(fp, fs, total_samp);

    AeroVoice voice;
    AeroParams params;
    aero_voice_init(&voice, (float)fs);
    aero_params_default(&params);

    printf("sizeof(AeroVoice) = %zu bytes\n\n", sizeof(AeroVoice));
    printf("  t(s) | section     |  W(mm) |  dP(Pa) |  vj(m/s) |   St  |  L(mm) |  RMS(dB) | Meas(Hz)\n");
    printf("-------+-------------+--------+---------+----------+-------+--------+----------+---------\n");

    float buf[64];
    int16_t pcm[64];
    uint32_t nan_count = 0u;
    uint32_t next_log  = 0u;

    for (uint32_t pos = 0; pos < total_samp; pos += block_size) {
        uint32_t n = block_size;
        if (pos + n > total_samp) n = total_samp - pos;
        float t = (float)pos / (float)fs;
        const char *sec = "";

        aero_params_default(&params);
        if (t < 3.5f) {
            /* Section 1: Ocarina (C5) - Enlarge WINDOW 4.5 -> 7.5 mm at CONSTANT breath pressure! */
            sec = "OCA WIN UP ";
            float u = t / 3.5f;
            params.target_freq_hz = 523.25f;
            params.ref_aperture   = 0.008f;
            params.ref_window_mm  = 5.5f;
            params.ref_wall_mm    = 5.5f;
            params.ref_bore_scale = 2.05f;
            params.aperture_ratio = 0.008f;
            params.window_mm      = 4.5f + 3.0f * u;
            params.wall_loss      = 0.35f;
            params.bore_scale     = 2.05f;
            params.breath_pa      = 95.0f; /* Strictly constant pressure! */
        } else if (t < 7.0f) {
            /* Section 2: Ocarina (C5) - Open finger holes 0.00 -> 0.06 at CONSTANT breath pressure! */
            sec = "OCA HOLE UP";
            float u = (t - 3.5f) / 3.5f;
            params.target_freq_hz = 523.25f;
            params.ref_aperture   = 0.008f;
            params.ref_window_mm  = 5.5f;
            params.ref_wall_mm    = 5.5f;
            params.ref_bore_scale = 2.05f;
            params.aperture_ratio = 0.060f * u;
            params.window_mm      = 5.5f;
            params.wall_loss      = 0.35f;
            params.bore_scale     = 2.05f;
            params.breath_pa      = 95.0f;
        } else {
            /* Section 3: Open Flute (C4 = 261.63 Hz) breath ramp -> Octave (2f1) & Twelfth (3f1) overblow */
            sec = "FLUTE OVB  ";
            float u = (t - 7.0f) / 3.0f;
            params.target_freq_hz = 261.63f;
            params.ref_aperture   = 0.85f;
            params.ref_window_mm  = 7.5f;
            params.ref_wall_mm    = 2.5f;
            params.ref_bore_scale = 0.95f;
            params.aperture_ratio = 0.85f;
            params.window_mm      = 7.5f;
            params.wall_thick_mm  = 2.5f;
            params.bore_scale     = 0.95f;
            params.wall_loss      = 0.18f;
            params.labium_offset  = 0.04f;
            params.breath_pa      = 40.0f + 420.0f * u;
        }

        aero_voice_set_params(&voice, &params);
        aero_voice_process_block_f32(&voice, buf, n);

        for (uint32_t i = 0; i < n; ++i) {
            float s = buf[i];
            if (!isfinite(s)) {
                nan_count++;
                s = 0.0f;
            }
            if (s >  0.9999f) s =  0.9999f;
            if (s < -0.9999f) s = -0.9999f;
            pcm[i] = (int16_t)(s * 32767.0f);
        }
        fwrite(pcm, sizeof(int16_t), n, fp);

        if (pos >= next_log) {
            AeroTelemetry tel;
            aero_voice_get_telemetry(&voice, &tel);
            float db = 20.0f * log10f(tel.rms + 1.0e-6f);
            printf(" %5.2f | %s | %6.2f | %7.1f | %8.2f | %5.3f | %6.1f | %8.1f | %8.1f\n",
                   t, sec, params.window_mm, params.breath_pa,
                   tel.v_j_ms, tel.strouhal_target, tel.cav_len_mm, db, tel.meas_freq_hz);
            next_log = pos + (fs / 4u);
        }
    }

    fclose(fp);
    printf("\nDone: NaN/Inf samples: %u\n", nan_count);
    return (nan_count == 0u) ? 0 : 2;
}
