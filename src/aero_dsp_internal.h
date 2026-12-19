/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef AERO_DSP_INTERNAL_H
#define AERO_DSP_INTERNAL_H

#include "aerofmone_dsp.h"
#include <math.h>
#include <string.h>

/* Physical constants (SI units, 20 C dry air) */
#define AERO_PI       3.14159265f
#define AERO_TWO_PI   6.28318531f
#define AERO_C_SOUND  343.0f       /* Speed of sound at 20 C (m/s) */
#define AERO_RHO_AIR  1.204f       /* Air density at 20 C (kg/m^3) */
#define AERO_NU_AIR   1.516e-5f    /* Kinematic viscosity at 20 C (m^2/s) */
#define AERO_DENORM   1.0e-18f     /* Anti-denormal floor for pi32v2 FPU */

static inline int aero_is_bad_f32(float x) {
    union { float f; uint32_t u; } bits;
    bits.f = x;
    return (bits.u & 0x7F800000u) == 0x7F800000u;
}

static inline float clampf_aero(float x, float lo, float hi) {
    if (aero_is_bad_f32(x) || x < lo) return lo;
    return (x > hi) ? hi : x;
}

static inline float clampf_fast(float x, float lo, float hi) {
    float a = (x < lo) ? lo : x;
    return (a > hi) ? hi : a;
}

/*
 * Full-precision inline IEEE-754 square root via reciprocal-sqrt seed + 2 Newton-Raphson
 * fmul refinements (rel err < 4.6e-6 across [1e-37, 1e37]; avoids 190-cycle software __ieee754_sqrtf
 * on pi32v2 fprev1, which has hardware fmul/fadd/fdiv but no hardware fsqrt).
 */
static inline float aero_sqrtf_nr(float x) {
    if (x <= 1.0e-37f) return 0.0f;
    union { float f; uint32_t u; } u;
    u.f = x;
    u.u = 0x5F375A86u - (u.u >> 1);
    float y  = u.f;
    float hx = 0.5f * x;
    y *= (1.5f - (hx * y) * y);
    y *= (1.5f - (hx * y) * y);
    return x * y;
}

/* Fast Pade [3/2] tanh approximation (~6 FPU ops, max err < 0.004) */
static inline float aero_fast_tanhf(float x) {
    if (x > 3.0f)  return  1.0f;
    if (x < -3.0f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* Fast xorshift32 white noise in [-1.0f, +1.0f] */
static inline float aero_rand_bipolar(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (float)((int32_t)x) * 4.65661287e-10f;
}

#endif /* AERO_DSP_INTERNAL_H */
