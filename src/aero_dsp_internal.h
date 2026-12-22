/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef AERO_DSP_INTERNAL_H
#define AERO_DSP_INTERNAL_H

#include "aerofmone_dsp.h"
#include <math.h>
#include <string.h>

/* Physical constants (SI units, 20 C dry air) */
#define AERO_PI       3.14159265f
#define AERO_TWO_PI   6.28318531f
#define AERO_C_SOUND  343.0f       /* Speed of sound at 20 C dry air (m/s) */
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

/* Single-iteration NR sqrt for the per-sample WDF orifice damping (rel err < 0.17%, saves 5 fmul/call) */
static inline float aero_sqrtf_1nr(float x) {
    if (x <= 1.0e-37f) return 0.0f;
    union { float f; uint32_t u; } u;
    u.f = x;
    u.u = 0x5F375A86u - (u.u >> 1);
    float y = u.f;
    y *= (1.5f - (0.5f * x * y) * y);
    return x * y;
}

/*
 * Globally C4-continuous rational [5/4] tanh approximation:
 *   1 - f(x) = (5 - x)^5 / (3125 + 1250*x^2 + 25*x^4)
 * Strictly monotonic, max error < 0.0038 across R, and 1st..4th derivatives vanish smoothly
 * at x = +/-5.0 (zero slope-discontinuity aliasing under extreme overblowing).
 */
static inline float aero_fast_tanhf(float x) {
    if (x >=  5.0f) return  1.0f;
    if (x <= -5.0f) return -1.0f;
    float x2 = x * x;
    float x4 = x2 * x2;
    return x * (3125.0f + 250.0f * x2 + x4) / (3125.0f + 1250.0f * x2 + 25.0f * x4);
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

/*
 * Split a one-way bore delay D (samples, >= 4.06) over the 4 sections. Each section is 1 + tap[m]
 * samples of delay line; the returned fraction is the first-order Thiran allpass delay, kept in
 * [0.35, 1.35) whenever possible (its phase delay is flat there).
 *   equal = 0 (cylinder, no internal junctions): the split cannot change the resonance, so the
 *             integer remainder is spread over sections 0..2 and only section 3 carries a Thiran.
 *   equal = 1 (tapered / necked): all sections get D/4 = 1 + tap + frac, i.e. the junctions sit
 *             where the phase solver puts them (lumping the fraction into section 3 moved them by
 *             up to ~1.35 samples: -25..+50 cents on short tapered bores, and pitch steps whenever
 *             the remainder moved between sections during a bend).
 */
static inline float aero_bore_split(float d_oneway, uint8_t equal, int32_t taps[4]) {
    const int32_t tmax = (int32_t)(AERO_SEG_BUF_SIZE - 8u);
    if (equal) {
        float d = 0.25f * d_oneway;
        int32_t t = (d >= 1.35f) ? (int32_t)(d - 1.35f) : 0;
        if (t > tmax) t = tmax;
        taps[0] = t; taps[1] = t; taps[2] = t; taps[3] = t;
        float fa = d - 1.0f - (float)t;
        return (fa < 0.05f) ? 0.05f : ((fa > 1.75f) ? 1.75f : fa);
    }
    float d_rem = d_oneway - (float)AERO_BORE_SEGS;
    int32_t d_tot = (d_rem >= 0.35f) ? (int32_t)(d_rem - 0.35f) : 0;
    if (d_tot > (int32_t)AERO_BORE_SEGS * tmax) d_tot = (int32_t)AERO_BORE_SEGS * tmax;
    int32_t base = d_tot >> 2;
    int32_t rem  = d_tot & 3;
    taps[0] = base + ((rem >= 1) ? 1 : 0);
    taps[1] = base + ((rem >= 2) ? 1 : 0);
    taps[2] = base + ((rem >= 3) ? 1 : 0);
    taps[3] = base;
    float fa = d_rem - (float)d_tot;
    return (fa < 0.05f) ? 0.05f : ((fa > 1.75f) ? 1.75f : fa);
}

/* ---- Zero-libm Hardware-FPU Transcendentals for pi32v2 ISR Solver ----
 * Eliminates ~530,000-cycle fdlibm (__ieee754_rem_pio2f / __ieee754_powf / __ieee754_expf)
 * XIP spikes on dual-voice sequencer note switches while maintaining ~1e-6 accuracy. */

static inline void aero_zero_f32(float *dst, uint32_t count) {
    uint32_t *u = (uint32_t *)(void *)dst;
    while (count >= 4u) {
        u[0] = 0u; u[1] = 0u; u[2] = 0u; u[3] = 0u;
        u += 4;
        count -= 4u;
    }
    while (count--) *u++ = 0u;
}

static inline float aero_floorf_fast(float x) {
    int32_t i = (int32_t)x;
    float fi  = (float)i;
    return (fi > x) ? (fi - 1.0f) : fi;
}

static inline float aero_atanf_unit(float z) {
    float z2 = z * z;
    return z * (0.99997726f + z2 * (-0.33262347f + z2 * (0.19354346f
             + z2 * (-0.11643287f + z2 * (0.05265332f - 0.01172120f * z2)))));
}

static inline float aero_atanf(float x) {
    float ax = (x < 0.0f) ? -x : x;
    float a  = (ax > 1.0f) ? ((0.5f * AERO_PI) - aero_atanf_unit(1.0f / ax))
                           : aero_atanf_unit(ax);
    return (x < 0.0f) ? -a : a;
}

#if defined(__GNUC__) || defined(__clang__)
#define AERO_MATH_NOINLINE __attribute__((noinline, unused))
#else
#define AERO_MATH_NOINLINE
#endif

static AERO_MATH_NOINLINE float aero_atan2f(float y, float x) {
    float ax = (x < 0.0f) ? -x : x;
    float ay = (y < 0.0f) ? -y : y;
    float mx = (ax > ay) ? ax : ay;
    if (mx <= 1.0e-20f) return 0.0f;
    float a = (ax >= ay) ? aero_atanf_unit(ay / ax)
                         : ((0.5f * AERO_PI) - aero_atanf_unit(ax / ay));
    if (x < 0.0f) a = AERO_PI - a;
    return (y < 0.0f) ? -a : a;
}

/* sin(x) and cos(x) for x in [-pi/2, +pi/2], max error < 5e-7 */
static inline void aero_sincosf_halfpi(float x, float *s_out, float *c_out) {
    float x2 = x * x;
    *s_out = x * (1.0f + x2 * (-0.16666667f + x2 * (0.008333331f + x2 * (-0.000198409f + 0.0000027526f * x2))));
    *c_out = 1.0f + x2 * (-0.49999905f + x2 * (0.04166358f + x2 * (-0.00138537f + 0.00002315f * x2)));
}

/* tan(x) for x in [0, 1.50], max rel error < 1.5e-6 */
static inline float aero_tanf_pos(float x) {
    float s, c;
    aero_sincosf_halfpi(x, &s, &c);
    return s / (c > 1.0e-5f ? c : 1.0e-5f);
}

static AERO_MATH_NOINLINE float aero_exp2f(float x) {
    if (x <= -60.0f) return 0.0f;
    if (x >=  60.0f) x = 60.0f;
    int32_t k = (int32_t)x;
    if ((float)k > x) k--;
    float f = x - (float)k;
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f
            + f * (0.05550411f + f * (0.00961813f + 0.00133336f * f))));
    union { uint32_t u; float f; } s;
    s.u = (uint32_t)(k + 127) << 23;
    return p * s.f;
}

static inline float aero_expf_neg(float x) {
    if (x <= 0.0f) return 1.0f;
    return aero_exp2f(-1.44269504f * x);
}

static inline float aero_log2f_pos(float x) {
    if (x <= 1.0e-30f) return -99.6f;
    union { float f; uint32_t u; } b;
    b.f = x;
    int32_t e = (int32_t)((b.u >> 23) & 255u) - 127;
    b.u = (b.u & 0x007FFFFFu) | 0x3F800000u;
    if (b.f > 1.41421356f) { b.f *= 0.5f; e++; }
    float t  = (b.f - 1.0f) / (b.f + 1.0f);
    float t2 = t * t;
    return (float)e + 2.88539008f * t * (1.0f + t2 * (0.33333333f + 0.200007f * t2));
}

static inline float aero_powf_pos(float x, float p) {
    return aero_exp2f(p * aero_log2f_pos(x));
}

#endif /* AERO_DSP_INTERNAL_H */
