/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Forward mode: plays a flue pipe of given dimensions with the Aerofmone engine and reports what it does.
 *   cc -O2 -Isrc -o build/pipe tools/pipe.c -lm
 *   build/pipe length=265 bore=19 window=4 breadth=12 flue=1 [foot=19] [open=1] [edge=15] [ears=5.6] [offset=0.1]
 *              [correction=mm] [temp=20] [loss=0] [vena=0.6]
 *              [speed=0.62] [feedback=1] [windway=27] [source=1] [pressures=140,400] [ramp=50,1200,24] [wav=out.wav]
 *   build/pipe check
 * Lengths in mm, angles in degrees, pressures in Pa. length runs from the mouth to the foot, inside.
 * correction replaces the window formula with a measured one: the length of bore the window acts like, which is
 * c / (2 f1) - length - 0.61 * foot radius for an open pipe sounding its passive resonance f1.
 * vena is the window's vena-contracta factor (0.6 published; the instrument engine is voiced at 0.92 out, 1.18 in).
 * speed is that of the wave on the jet over the jet's own (0.62: Ernoult 2016, fitted with the direct feedback); feedback
 * scales that feedback; windway is the windway's effective length, which sets how much the jet pulses (0 = not at all);
 * source scales the published source distance.
 * Scope: one straight or evenly tapered bore, open or stopped at the foot; no finger holes.
 */
#define AERO_BUILDER 1
/* The jet of a real short windway, from published theory rather than the instrument's voicing: half-width 3/4 h, and a
 * receptivity corner at f h / U = 0.20, which follows the spatial growth of a Bickley jet (Rayleigh equation) of that
 * width within about 1.5 dB up to f h / U = 0.23. */
#define AERO_JET_HALFWIDTH 0.75f
#define AERO_KH_STH 0.20f
#include "aero_dsp_solver.c"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#undef aero_sqrtf_nr
#undef clampf_aero
#include "aerofmone_dsp.c"

#define FS 44100.0f
typedef struct { double length, bore, foot, window, breadth, flue, open, edge, ears, offset, temp, loss, vena, correction, speed, feedback, windway, source; } Pipe;
typedef struct { double mra, ma, mr, total; } Window;

/* Window inertance (kg/m^4): Ernoult & Fabre 2017, Acta Acust. united Ac. 103:106, eq. 16, 18 and 23. SI units. */
static Window window_inertance(double W, double H, double Sp, double alpha, double le, double rho) {
    Window w;
    double d = 2 * W * H / Sp, ta = tan(alpha), s = W * H;
    w.mra = 2 * rho / (M_PI * H) * (log((1 + d * d / 4) / (2 * d)) + 2 / d * (1 - d * d / 4) * atan(d / 2));
    w.ma  = rho / H * ta * log(1 + le / (W * ta)) + pow(32, -alpha) * 0.85 * rho / H * sqrt(le / H);
    w.mr  = rho * 0.695 * sqrt(s / M_PI) / s;
    w.total = w.mra + w.ma + w.mr;
    return w;
}

/* Against the published model bars for the paper's five recorders (Fig. 10, read off the plot to about +-3). */
static int check(void) {
    static const struct { const char *n; double a, le, rp, H, W, fig, meas; } R[5] = {
        {"bass", 17, 7.5, 16.0, 19.2, 7.5, 130, 127}, {"tenor", 17, 6.5, 11.2, 14.5, 4.5, 190, 196},
        {"alto", 15, 5.6, 8.8, 12.2, 4.45, 197, 240}, {"soprano", 15, 4.0, 6.6, 9.5, 3.0, 271, 263},
        {"sopranino", 13, 2.6, 5.3, 7.5, 3.0, 292, 268} };
    int bad = 0;
    printf("window inertance, kg/m^4\n             here   paper's model   measured\n");
    for (int i = 0; i < 5; ++i) {
        double m = window_inertance(R[i].W * 1e-3, R[i].H * 1e-3, M_PI * R[i].rp * R[i].rp * 1e-6,
                                    R[i].a * M_PI / 180, R[i].le * 1e-3, 1.2).total;
        int ok = fabs(m / R[i].fig - 1) < 0.04;
        bad += !ok;
        printf("%-10s %6.1f %12.0f %12.0f   %s\n", R[i].n, m, R[i].fig, R[i].meas, ok ? "ok" : "DIFFERS");
    }
    return bad != 0;
}

static AeroBuilderPipe B;
static AeroParams P;
static AeroVoice V;

static double sound_speed(double t) { return AERO_C_SOUND * sqrt((273.15 + t) / 293.15); }

static void set_pipe(const Pipe *q, Window *wout) {
    double rho = AERO_RHO_AIR * 293.15 / (273.15 + q->temp), c = sound_speed(q->temp);
    double W = q->window * 1e-3, H = q->breadth * 1e-3, r = q->bore * 0.5e-3, L = q->length * 1e-3;
    double f = c / (2 * (L + 3 * r)) * (q->open > 0 ? 1 : 0.5);      /* only a first guess, refined below */
    Window w = window_inertance(W, H, M_PI * r * r, q->edge * M_PI / 180, q->ears * 1e-3, rho);
    if (q->correction > 0) {      /* the radiation part stays; the bend and edge take up the difference */
        double k = (q->correction * 1e-3 * rho / (M_PI * r * r) - w.mr) / (w.mra + w.ma);
        w.mra *= k; w.ma *= k; w.total = w.mra + w.ma + w.mr;
    }
    aero_params_default(&P);
    P.ref_window_mm = 0; P.gas_rho = (float)rho; P.air_temp_c = (float)q->temp; P.wall_loss = (float)q->loss;
    B.jet_speed = (float)q->speed; B.feedback = (float)q->feedback; B.windway_m = (float)(q->windway * 1e-3); B.source = (float)q->source;
    B.window_cd = (float)q->vena; P.aperture_ratio = (float)q->open;
    P.labium_offset = (float)(q->offset * 1e-3 / (0.4 * q->flue * 1e-3) / 0.72);   /* y0 / b, b = 2h/5 */
    P.window_mm = 5.5f; P.bore_scale = 1.0f; P.bore_taper = (float)(q->foot / q->bore); P.rad_mix = 1.0f;
    P.turb_scale = 1.0f; P.target_freq_hz = (float)f;
    AeroPortGeom *g = &B.g;
    B.bore_len_m = (float)L; B.window_w_m = (float)W; B.window_h_m = (float)H; B.flue_h_m = (float)(q->flue * 1e-3);
    float rb = aero_family_radius((float)f);
    aero_geom_impedances((float)f, (float)r / rb, P.bore_taper, 1.0f, 0, 0, (float)q->open, (float)q->window, 0.002f, 0,
                         (float)rho, (float)c, g);
    g->b_w0 = g->b_w = (float)H; g->s_w = (float)(W * H);
    g->m_in_w = (float)(w.mra + w.ma); g->m_rad_w = (float)w.mr;
    g->leff_w = (float)(w.total * W * H / rho);
    g->r_inf_w = (float)(2 * M_PI * c * w.mr * w.mr / rho);            /* Re Z = rho w^2 / (2 pi c): beta = 1, eq. 10 */
    aero_builder_pipe = &B;
    P.target_freq_hz = aero_solve_passive_f1(B.bore_len_m, g, q->open > 1e-5, (float)c, FS);
    *wout = w;
}

/* n-th passive mode (lossless): the engine's own phase condition, residual = (n - 1) pi */
static double mode(const Pipe *q, int n, double f1) {
    double c = sound_speed(q->temp), prev = 0, pf = 0;
    for (double f = 0.5 * f1; f < (2 * n + 1) * f1; f += 0.01 * f1) {
        double e = aero_bore_phase_residual((float)(2 * M_PI * f), B.bore_len_m, &B.g, q->open > 1e-5, (float)c, FS) - (n - 1) * M_PI;
        if (pf > 0 && prev < 0 && e >= 0) return pf + (f - pf) * -prev / (e - prev);
        prev = e; pf = f;
    }
    return 0;
}

#define BLK 16
static void start(double pa) {
    P.breath_pa = (float)pa;
    B.dp = B.dp_dc = B.du = B.pulse = B.vh_dc = 0;
    aero_voice_init(&V, FS); aero_voice_set_params(&V, &P); aero_voice_reset(&V); aero_voice_snap_smoothed(&V);
    V.sm_breath_pa = 0;
}
/* one block; vac = velocity in the window, pin = its derivative's pressure is left to the caller */
static void run(double pa, float *vac, float *out) {
    float tmp[BLK];
    uint32_t w0 = V.jet_wr;
    aero_voice_update_breath_fast(&V, (float)pa);
    aero_voice_process_block_f32(&V, out ? out : tmp, BLK);
    for (int i = 0; i < BLK; ++i) vac[i] = B.tap[(w0 + 1 + i) & AERO_JET_BUF_MASK];
}
static double tone(const float *x, int n, double f) {   /* Hann-windowed amplitude at f */
    double re = 0, im = 0, sw = 0;
    for (int i = 0; i < n; ++i) {
        double w = 0.5 - 0.5 * cos(2 * M_PI * i / n), a = 2 * M_PI * f * i / FS;
        re += w * x[i] * cos(a); im += w * x[i] * sin(a); sw += w;
    }
    return 2 * hypot(re, im) / sw;
}
/* strongest line near k f1 (k = 1..5), refined */
static double pitch(const float *x, int n, double f1, double *amp) {
    double bf = 0, ba = 0, step = 0.5 * FS / n;
    for (double f = 0.6 * f1; f < 5.4 * f1; f += step) { double a = tone(x, n, f); if (a > ba) { ba = a; bf = f; } }
    for (step *= 0.5; step > 0.005; step *= 0.5) {
        double a = tone(x, n, bf - step), b = tone(x, n, bf + step);
        if (a > ba && a >= b) { ba = a; bf -= step; } else if (b > ba) { ba = b; bf += step; }
    }
    *amp = ba; return bf;
}
static double db(double x) { return 20 * log10(x > 1e-12 ? x : 1e-12); }

static void steady(double pa, double f1, double rho) {
    enum { T = 88192, N = 16384 };
    static float x[T];
    start(pa);
    for (int i = 0; i + BLK <= T; i += BLK) run(pa * fmin(1.0, i / (0.03 * FS)), x + i, 0);
    double a, U = sqrt(2 * pa / rho), f = pitch(x + T - N, N, f1, &a);
    if (a < 1e-3 * U) { printf("%7.0f   silent\n", pa); return; }
    double h[9], odd = 0, even = 0;
    /* pressure in the bore by the window is j w M U_w: each harmonic of the velocity weighted by its number */
    for (int k = 1; k <= 8; ++k) h[k] = tone(x + T - N, N, k * f) * k;
    for (int k = 2; k <= 7; ++k) { if (k & 1) odd += h[k] * h[k]; else even += h[k] * h[k]; }
    printf("%7.0f %8.1f %+7.0f %6d %7.3f ", pa, f, 1200 * log2(f / f1), (int)lrint(f / f1), a / U);
    for (int k = 2; k <= 5; ++k) printf("%6.1f", db(h[k] / h[1]));
    printf("  %+6.1f\n", 10 * log10(odd / even));
}

static void ramp(double lo, double hi, double secs, double f1) {
    enum { N = 2048 };
    static float hist[N];
    int total = (int)(secs * FS), fill = 0, reg = 0, cand = 0, held = 0; double at = 0;
    start(lo);
    printf("\nslow ramp %.0f -> %.0f -> %.0f Pa in %.0f s\n", lo, hi, lo, secs);
    for (int i = 0; i < total; i += BLK) {
        double u = (double)i / total, pa = lo + (hi - lo) * (u < 0.5 ? 2 * u : 2 - 2 * u);
        run(pa, hist + fill, 0); fill += BLK;
        if (fill < N) continue;
        fill = 0;
        double b = 0, bk = 0;
        for (int k = 1; k <= 4; ++k) { double m = 0; for (double r = 0.94; r < 1.07; r += 0.02) m = fmax(m, tone(hist, N, k * f1 * r)); if (m > b) { b = m; bk = k; } }
        int now = b < 0.01 ? 0 : (int)bk;
        if (now == cand) held++; else { cand = now; held = 1; at = pa; }
        if (held == 4 && cand != reg) { printf("  %s %5.0f Pa: register %d -> %d\n", u < 0.5 ? "rising, " : "falling,", at, reg, cand); reg = cand; }
    }
}

static void wav(const char *path, double pa) {
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); exit(1); }
    uint32_t n = (uint32_t)(2 * FS) / BLK * BLK, rate = (uint32_t)FS, v;
    uint16_t s; 
    #define U32(a) (v = (uint32_t)(a), fwrite(&v, 4, 1, f))
    #define U16(a) (s = (uint16_t)(a), fwrite(&s, 2, 1, f))
    fwrite("RIFF", 1, 4, f); U32(36 + 2 * n); fwrite("WAVEfmt ", 1, 8, f); U32(16); U16(1); U16(1); U32(rate); U32(2 * rate);
    U16(2); U16(16); fwrite("data", 1, 4, f); U32(2 * n);
    start(pa);
    for (uint32_t i = 0; i < n; i += BLK) {
        float a[BLK], o[BLK]; run(i < n * 4 / 5 ? pa * fmin(1.0, i / (0.03 * FS)) : 0, a, o);
        for (int k = 0; k < BLK; ++k) { int16_t y = (int16_t)(32000 * fmax(-1, fmin(1, o[k]))); fwrite(&y, 2, 1, f); }
    }
    fclose(f);
}

int main(int argc, char **argv) {
    Pipe q = { 0, 0, 0, 0, 0, 0, 1, 15, 0, 0.1, 20, 0, 0.6, 0, 0.62, 1, 27, 1 };
    const char *press = "", *rmp = NULL, *wv = NULL;
    static const char *names[] = { "length", "bore", "foot", "window", "breadth", "flue", "open", "edge", "ears", "offset", "temp", "loss", "vena", "correction", "speed", "feedback", "windway", "source" };
    if (argc == 2 && !strcmp(argv[1], "check")) return check();
    int ears = 0;
    for (int i = 1; i < argc; ++i) {
        char *e = strchr(argv[i], '='); int ok = 0;
        if (e) {
            size_t n = (size_t)(e - argv[i]);
            for (int k = 0; k < 18; ++k) if (strlen(names[k]) == n && !strncmp(names[k], argv[i], n)) {
                char *end; ((double *)&q)[k] = strtod(e + 1, &end); ok = end != e + 1 && !*end; if (k == 8) ears = 1; }
            if (!strncmp(argv[i], "pressures=", 10)) { press = e + 1; ok = 1; }
            if (!strncmp(argv[i], "ramp=", 5)) { rmp = e + 1; ok = 1; }
            if (!strncmp(argv[i], "wav=", 4)) { wv = e + 1; ok = 1; }
        }
        if (!ok) { fprintf(stderr, "cannot read '%s'; see the top of tools/pipe.c\n", argv[i]); return 2; }
    }
    if (q.foot <= 0) q.foot = q.bore;
    if (!ears) q.ears = 0.3 * q.bore;                  /* recorder-like: 0.23 .. 0.32 of the bore in the paper's table */
    double L = q.length, D = q.bore, sp = M_PI * D * D / 4;
    const char *err = !(L > 0 && D > 0 && q.window > 0 && q.breadth > 0 && q.flue > 0) ? "length, bore, window, breadth and flue are needed" :
        q.window * q.breadth > 0.78 * sp ? "the window is larger than 0.78 of the bore's section" :
        q.foot / D < 0.25 || q.foot / D > 2.2 ? "foot / bore must be 0.25 .. 2.2" :
        q.window / q.flue > 12 ? "window / flue above 12 is outside the jet model" :
        q.edge < 1 || q.edge > 90 || q.ears <= 0 ? "edge must be 1 .. 90 degrees and ears above 0" :
        q.temp < -10 || q.temp > 50 || q.open < 0 || q.open > 1 || q.vena < 0.3 || q.vena > 1.5 ? "temp must be -10 .. 50, open 0 .. 1 and vena 0.3 .. 1.5" :
        q.speed < 0.2 || q.speed > 1 || q.feedback < 0 || q.feedback > 3 || q.source < 0.1 || q.source > 4 || q.windway < 0 || (q.windway > 0 && q.windway < 2) ?
            "speed must be 0.2 .. 1, feedback 0 .. 3, source 0.1 .. 4 and windway 0 or above 2 mm" :
        L < 40 || L > 2500 ? "length must be 40 .. 2500 mm" : NULL;
    if (err) { fprintf(stderr, "%s\n", err); return 2; }

    Window w; set_pipe(&q, &w);
    if (w.mra <= 0) { fprintf(stderr, "correction is smaller than the window's radiation alone\n"); return 2; }
    double rho = P.gas_rho, f1 = P.target_freq_hz;
    printf("window inertance %.0f kg/m^4 (bend %.0f, edge and ears %.0f, radiation %.0f) = %.1f mm of bore\n",
           w.total, w.mra, w.ma, w.mr, w.total * sp * 1e-6 / rho * 1000);
    if (2 * M_PI * f1 / sound_speed(q.temp) * D * 0.5e-3 > 0.5) printf("note: k r > 0.5, beyond the window model's stated range\n");
    printf("passive modes (no wall losses)");
    for (int n = 1; n <= 4; ++n) { double f = mode(&q, n, f1); printf("  %.1f", f); if (n > 1) printf(" (x%.3f)", f / mode(&q, 1, f1)); }
    printf(" Hz\n");
    if (*press) {
        printf("\n     Pa       Hz   cents  register v_ac/U    h2    h3    h4    h5   odd/even dB\n");
        for (const char *s = press; *s;) { char *e; double pa = strtod(s, &e); if (e == s) break; steady(pa, f1, rho); s = *e ? e + 1 : e; }
    }
    double lo, hi, secs;
    if (rmp) { if (sscanf(rmp, "%lf,%lf,%lf", &lo, &hi, &secs) != 3 || secs < 2) { fprintf(stderr, "ramp=low,high,seconds\n"); return 2; } ramp(lo, hi, secs, f1); }
    if (wv) { double pa = *press ? strtod(press, NULL) : 0; if (pa <= 0) { fprintf(stderr, "wav needs pressures=\n"); return 2; } wav(wv, pa); }
    return 0;
}
