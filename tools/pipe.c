/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Forward mode: plays a flue pipe of given dimensions with the Aerofmone engine and reports what it does.
 *   cc -O2 -Isrc -o build/pipe tools/pipe.c -lm
 *   build/pipe length=265 bore=19 window=4 breadth=12 flue=1 [foot=19] [open=1] [edge=15] [ears=5.6] [offset=0.1]
 *              [correction=mm] [temp=20] [loss=1] [vena=0.6]
 *              [speed=0.62] [feedback=1] [windway=27] [source=1] [pressures=140,400] [ramp=50,1200,24] [wav=out.wav]
 *              [profile=0:19,120:17,265:14] [holes=150:6:4,180:7:4:closed] [holeend=0]
 *   build/pipe tune=D5,E5,F#5,G5,A5,B5,C#6 bore=13 window=4.5 breadth=8 flue=0.9 wall=1.5 [breath=150,350]
 *              [length=275] [holesize=6,7,...] [sizes=4,9] [gap=18,32] [a4=440]
 *   build/pipe check
 * Lengths in mm, angles in degrees, pressures in Pa. length runs from the mouth to the foot, inside; positions count
 * from the mouth. profile gives position:diameter points, straight in between, and replaces bore and foot. holes gives
 * position:diameter:height, each open unless followed by :closed. open=0 stops the foot. loss scales the wall losses (1 =
 * theory for smooth walls). holeend sets the holes' outer end correction in hole radii (0 = by Dalmont's formula).
 * correction replaces the window formula with a measured one: the length of bore the window acts like, which is
 * c / (2 f1) - length - 0.61 * foot radius for an open pipe sounding its passive resonance f1.
 * vena is the window's vena-contracta factor (0.6 published; the instrument engine is voiced at 0.92 out, 1.18 in).
 * speed is that of the wave on the jet over the jet's own (0.62: Ernoult 2016, fitted with the direct feedback); feedback
 * scales that feedback; windway is the windway's effective length, which sets how much the jet pulses (0 = not at all);
 * source scales the published source distance.
 * tune looks for the holes that play the given notes (names or Hz): all closed first, then one more hole opened at a
 * time from the foot up. It solves the length too unless that is given (a profile is stretched). breath is the pressure
 * of the lowest and highest note. gap is the allowed spacing of neighbouring holes; a hole keeps a middle size within
 * sizes unless the spacing needs another. holesize fixes the diameters instead, lowest hole first. wall is the height.
 * Scope: linear bore and holes; no loss from the flow through small holes, no pads or undercutting, no hole-to-hole
 * coupling outside the pipe.
 */
#define AERO_BUILDER 1
/* The jet of a real short windway, from published theory rather than the instrument's voicing: half-width 3/4 h, and a
 * receptivity corner at f h / U = 0.20, which follows the spatial growth of a Bickley jet (Rayleigh equation) of that
 * width within about 1.5 dB up to f h / U = 0.23. */
#define AERO_JET_HALFWIDTH 0.75f
#define AERO_KH_STH 0.20f
#include "aero_dsp_solver.c"
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#undef aero_sqrtf_nr
#undef clampf_aero
#include "aerofmone_dsp.c"

#define FS 44100.0f
typedef struct { double length, bore, foot, window, breadth, flue, open, edge, ears, offset, temp, loss, vena, correction, speed, feedback, windway, source, holeend; } Pipe;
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

/* ---- The bore: a chain of cylinders with exact viscothermal losses, and side holes ---- */
#define MAXPT 64
typedef struct { double x, d, h; int open; } Hole;
static double prof_x[MAXPT], prof_d[MAXPT]; static int nprof;
static Hole holes[MAXPT]; static int nholes;

/* 2 J1(x) / (x J0(x)) for x = sqrt(-j) y, y > 0 */
static double complex bessel_f(double y) {
    double complex x = y * cexp(-I * M_PI / 4), x2 = x * x;
    if (y > 40) {       /* q = J1/J0 obeys q' = 1 + q^2 - q/x; its slowly varying root */
        double complex q = (1 / x - csqrt(1 / x2 - 4)) / 2;
        if (cimag(q) > 0) q = 1 / x - q;
        q += -1 / (2 * x2) / (2 * q);
        return 2 * q / x;
    }
    int top = (int)y + 15;
    double complex d = 2 * top;
    for (int n = top - 1; n >= 1; --n) d = 2 * n - x2 / d;
    return 2 / d;
}
typedef struct { double rho, c, mu, loss; } Gas;
/* impedance seen through a cylinder of radius r and length l that ends in Z (or is stopped: Z = INFINITY) */
static double complex through(double complex Z, int stopped, double r, double l, double w, const Gas *g) {
    double S = M_PI * r * r, rv = r * sqrt(w * g->rho / g->mu) / (g->loss > 1e-3 ? g->loss : 1e-3);
    double complex zs = I * w * g->rho / S / (1 - bessel_f(rv));
    double complex yp = I * w * S / (g->rho * g->c * g->c) * (1 + 0.402 * bessel_f(rv * sqrt(0.71)));
    double complex zc = csqrt(zs / yp), t = ctanh(csqrt(zs * yp) * l);
    if (creal(zc) < 0) zc = -zc, t = -t;
    return stopped ? zc / t : zc * (Z + zc * t) / (zc + Z * t);
}
/* open end: end correction d radii, radiation resistance b (k r)^2, first-order Pade */
static double complex open_end(double r, double d, double b, double w, const Gas *g) {
    double kr = w / g->c * r;
    return g->rho * g->c / (M_PI * r * r) * I * kr / (1 / d + I * kr * b / (d * d));
}
static double radius_at(double x) {
    int i = 1; while (i < nprof - 1 && x > prof_x[i]) ++i;
    double t = (x - prof_x[i - 1]) / (prof_x[i] - prof_x[i - 1]);
    return 0.5 * (prof_d[i - 1] + t * (prof_d[i] - prof_d[i - 1]));
}
static double complex bore_impedance(const Pipe *q, double w, const Gas *g) {
    double L = q->length * 1e-3, x = L, ra = radius_at(L);
    int stopped = q->open < 0.5;
    double complex Z = stopped ? 0 : open_end(ra, 0.6133, 0.25, w, g);
    for (int h = nholes, p = nprof - 1; x > 1e-9;) {
        while (p > 0 && prof_x[p] > x - 1e-9) --p;
        double to = p >= 0 ? prof_x[p] : 0;
        if (h > 0 && holes[h - 1].x > to) to = holes[h - 1].x;
        if (x - to > 1e-9) {
            double r1 = radius_at(x), r0 = radius_at(to + 1e-9);
            if (fabs(r1 - r0) < 1e-7) { Z = through(Z, stopped, r1, x - to, w, g); stopped = 0; }
            else {
                int n = (int)ceil((x - to) / 0.002);
                for (int i = n - 1; i >= 0; --i) { Z = through(Z, stopped, r0 + (r1 - r0) * (i + 0.5) / n, (x - to) / n, w, g); stopped = 0; }
            }
            x = to;
        }
        while (h > 0 && holes[h - 1].x > x - 1e-9) {
            /* side hole: Dubos et al. 1999 (Acta Acustica 85:153), inner corrections and matching volume; outer end of an
             * open hole after Dalmont, Nederveen & Joly 2001 (cylindrical flange) */
            const Hole *o = &holes[--h];
            double a = radius_at(x), b = o->d / 2, e = b / a, out = q->holeend > 0 ? q->holeend : 0.82 - 0.47 * pow(b / (a + o->h), 0.8);
            double ms = g->rho / (M_PI * b) * (0.82 - e * (0.193 + e * (1.09 - e * (1.27 - 0.71 * e))) + e / 8 * (1 + 0.207 * e * e * e));
            double ma = g->rho * b / (M_PI * a * a) * (-0.37 + 0.087 * e) * e * e;
            double complex zh = through(o->open ? open_end(b, out, 0.25, w, g) : 0, !o->open, b, o->h, w, g);
            double complex sh = I * w * (ms - ma / 4) + zh, arm = I * w * ma / 2;
            Z = stopped ? sh + arm : arm + sh * (Z + arm) / (sh + Z + arm); stopped = 0;
        }
    }
    return Z;
}

static AeroBuilderPipe B;
static AeroParams P;
static AeroVoice V;

static double sound_speed(double t) { return 343.99 * sqrt((273.15 + t) / 293.15); }      /* air at 50 % humidity */

static Gas gas; static Window win; static double modes[8], modes_q[8]; static double echo_peak;
static double answer(const Pipe *q, double f) {       /* flow through the window for a unit source: |1 / (Z bore + Z window)| */
    double w = 2 * M_PI * f;
    return cabs(1 / (bore_impedance(q, w, &gas) + I * w * win.total + gas.rho * w * w / (2 * M_PI * gas.c)));
}
static void find_modes(const Pipe *q) {
    double st = gas.c / (4 * q->length * 1e-3) / 60, a = INFINITY, b = answer(q, st), f = st;
    memset(modes, 0, sizeof modes); memset(modes_q, 0, sizeof modes_q);
    for (int n = 0; n < 8 && f < 9000;) {
        double c = answer(q, f + st);
        if (b > a && b >= c) {
            double lo = f - st, hi = f + st;
            for (int i = 0; i < 50; ++i) { double m1 = lo + (hi - lo) * 0.382, m2 = lo + (hi - lo) * 0.618; if (answer(q, m1) > answer(q, m2)) hi = m2; else lo = m1; }
            double fm = (lo + hi) / 2, half = answer(q, fm) * M_SQRT1_2, u = fm, v = fm, d = fm * 1e-4;
            while (answer(q, u) > half && u > 0.5 * fm) u -= d;
            while (answer(q, v) > half && v < 1.5 * fm) v += d;
            modes[n] = fm; modes_q[n++] = fm / (v - u);
        }
        a = b; b = c; f += st;
    }
}
/* reflection of the bore against its own mouth section, faded out from 10 to 18 kHz, as an impulse response */
static void make_echo(const Pipe *q) {
    enum { N = 16384 };
    static double complex R[N / 2 + 1]; static double ct[N], sn[N];
    double r0 = radius_at(0), zc = gas.rho * gas.c / (M_PI * r0 * r0), e[AERO_ECHO_MAX + 1], early = 0;
    for (int k = 0; k < N; ++k) { ct[k] = cos(2 * M_PI * k / N); sn[k] = sin(2 * M_PI * k / N); }
    R[0] = q->open < 0.5 ? 1 : -1;
    for (int i = 0; i < nholes; ++i) if (holes[i].open) R[0] = -1;
    int top = 0;
    for (int k = 1; k <= N / 2; ++k) {
        double f = k * 44100.0 / N, t = f < 10000 ? 1 : f > 18000 ? 0 : 0.5 + 0.5 * cos(M_PI * (f - 10000) / 8000);
        if (t <= 0) break;
        double complex Z = bore_impedance(q, 2 * M_PI * f, &gas); R[k] = t * (Z - zc) / (Z + zc); top = k;
    }
    for (int n = -64; n <= AERO_ECHO_MAX; ++n) {
        double s = creal(R[0]);
        for (int k = 1; k <= top; ++k) { int i = (int)(((long)k * (n + N)) % N); s += 2 * (creal(R[k]) * ct[i] - cimag(R[k]) * sn[i]); }
        s /= N;
        if (n < 1) early += s; else e[n] = s;           /* what the fade smears before the first sample is kept there */
    }
    e[1] += early;
    double big = 0; for (int n = 1; n <= AERO_ECHO_MAX; ++n) big = fmax(big, fabs(e[n]));
    int last = 1; for (int n = 1; n <= AERO_ECHO_MAX; ++n) if (fabs(e[n]) > 2e-5 * big) last = n;
    B.echo_n = (last + 7) / 8 * 8; if (B.echo_n > AERO_ECHO_MAX) B.echo_n = AERO_ECHO_MAX;
    for (int n = 0; n < AERO_ECHO_MAX; ++n) B.echo[n] = n < B.echo_n ? (float)e[n + 1] : 0;
    echo_peak = 0;                                      /* must not exceed 1, or the bore would create energy */
    for (int k = 0; k <= N / 2; k += 7) {
        double a = 0, b = 0; for (int n = 0; n < B.echo_n; ++n) { int i = (int)(((long)k * (n + 1)) % N); a += B.echo[n] * ct[i]; b += B.echo[n] * sn[i]; }
        echo_peak = fmax(echo_peak, hypot(a, b));
    }
}

static void set_pipe(const Pipe *q, Window *wout) {
    double rho = AERO_RHO_AIR * 293.15 / (273.15 + q->temp), c = sound_speed(q->temp);
    double W = q->window * 1e-3, H = q->breadth * 1e-3, r = q->bore * 0.5e-3, L = q->length * 1e-3;
    Window w = window_inertance(W, H, M_PI * r * r, q->edge * M_PI / 180, q->ears * 1e-3, rho);
    if (q->correction > 0) {      /* the radiation part stays; the bend and edge take up the difference */
        double k = (q->correction * 1e-3 * rho / (M_PI * r * r) - w.mr) / (w.mra + w.ma);
        w.mra *= k; w.ma *= k; w.total = w.mra + w.ma + w.mr;
    }
    gas = (Gas){ rho, c, 1.81e-5 * pow((273.15 + q->temp) / 293.15, 0.7), q->loss }; win = w;
    find_modes(q); make_echo(q);
    double f = modes[0]; B.f_res = (float)f;
    aero_params_default(&P);
    P.ref_window_mm = 0; P.gas_rho = (float)rho; P.air_temp_c = (float)q->temp; P.wall_loss = 0;
    B.jet_speed = (float)q->speed; B.feedback = (float)q->feedback; B.windway_m = (float)(q->windway * 1e-3); B.source = (float)q->source;
    B.window_cd = (float)q->vena; P.aperture_ratio = 1;
    P.labium_offset = (float)(q->offset * 1e-3 / (0.4 * q->flue * 1e-3) / 0.72);   /* y0 / b, b = 2h/5 */
    P.window_mm = 5.5f; P.bore_scale = 1.0f; P.bore_taper = 1; P.rad_mix = 1.0f;
    P.turb_scale = 1.0f; P.target_freq_hz = (float)f;
    AeroPortGeom *g = &B.g;
    B.bore_len_m = (float)L; B.window_w_m = (float)W; B.window_h_m = (float)H; B.flue_h_m = (float)(q->flue * 1e-3);
    float rb = aero_family_radius((float)f);
    aero_geom_impedances((float)f, (float)r / rb, P.bore_taper, 1.0f, 0, 0, 1.0f, (float)q->window, 0.002f, 0,
                         (float)rho, (float)c, g);
    g->b_w0 = g->b_w = (float)H; g->s_w = (float)(W * H);
    g->m_in_w = (float)(w.mra + w.ma); g->m_rad_w = (float)w.mr;
    g->leff_w = (float)(w.total * W * H / rho);
    g->r_inf_w = (float)(2 * M_PI * c * w.mr * w.mr / rho);            /* Re Z = rho w^2 / (2 pi c): beta = 1, eq. 10 */
    aero_builder_pipe = &B;
    *wout = w;
}

#define BLK 16
static void start(double pa) {
    P.breath_pa = (float)pa;
    memset(B.hist, 0, sizeof B.hist);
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
    double re = 0, im = 0, sw = 0, c = 1, s = 0, wc = 1, ws = 0;       /* rotating phasors instead of cos and sin calls */
    double dc = cos(2 * M_PI * f / FS), ds = sin(2 * M_PI * f / FS), ec = cos(2 * M_PI / n), es = sin(2 * M_PI / n);
    for (int i = 0; i < n; ++i) {
        double w = 0.5 - 0.5 * wc, t;
        re += w * x[i] * c; im += w * x[i] * s; sw += w;
        t = c * dc - s * ds; s = s * dc + c * ds; c = t;
        t = wc * ec - ws * es; ws = ws * ec + wc * es; wc = t;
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

enum { T = 88192, N = 16384 };
static float x[T];
static double play(double pa, double f1, double *a) {       /* sounding frequency, 0 if silent */
    start(pa);
    for (int i = 0; i + BLK <= T; i += BLK) run(pa * fmin(1.0, i / (0.03 * FS)), x + i, 0);
    double f = pitch(x + T - N, N, f1, a);
    return *a < 1e-3 * sqrt(2 * pa / gas.rho) ? 0 : f;
}
static void steady(double pa, double f1, double rho) {
    double a, U = sqrt(2 * pa / rho), f = play(pa, f1, &a);
    if (f <= 0) { printf("%7.0f   silent\n", pa); return; }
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

/* ---- Search for the holes ---- */
#define MAXNOTE 16
static double notes[MAXNOTE], sizes[MAXNOTE]; static int nnotes, nsizes;
static double breath[2] = { 200, 0 }, size_rng[2], gap_rng[2] = { 18, 32 }, wall = 0, a4 = 440;

static int parse_note(const char *s, double *hz, int *used) {   /* D5, F#5, Bb4 or a frequency; names in semitones, below 0 */
    static const int semi[7] = { 9, 11, 0, 2, 4, 5, 7 };
    int m = 0, oct, i = 1, st;
    if (*s >= 'A' && *s <= 'G') {
        st = semi[*s - 'A'];
        if (s[i] == '#') { st++; i++; } else if (s[i] == 'b') { st--; i++; }
        if (s[i] < '0' || s[i] > '9' || sscanf(s + i, "%d%n", &oct, &m) != 1) return 0;
        *hz = -(1000 + st + 12 * oct); *used = i + m; return 1;
    }
    if (sscanf(s, "%lf%n", hz, &m) != 1 || !(*hz > 0)) return 0;
    *used = m; return 1;
}
static int parse_list(const char *s, double *v, int max, int *n) {
    for (*n = 0; *s; s += *s == ',') { int m = 0; if (*n >= max || sscanf(s, "%lf%n", &v[*n], &m) != 1 || (s[m] && s[m] != ',')) return 0; ++*n; s += m; }
    return *n > 0;
}
static double first_mode(const Pipe *q) {
    double st = gas.c / (4 * q->length * 1e-3) / 12, a = INFINITY, b = answer(q, st), f = st;
    for (; f < 9000; f += st) {
        double c = answer(q, f + st);
        if (b > a && b >= c) {
            double lo = f - st, hi = f + st;
            for (int i = 0; i < 26; ++i) { double u = lo + (hi - lo) * 0.382, v = lo + (hi - lo) * 0.618; if (answer(q, u) > answer(q, v)) hi = v; else lo = u; }
            return (lo + hi) / 2;
        }
        a = b; b = c;
    }
    return 0;
}
static void set_length(Pipe *q, double mm) { for (int i = 0; i < nprof; ++i) prof_x[i] *= mm / q->length; q->length = mm; }
static void finger(int open) { for (int i = 0; i < nholes; ++i) holes[i].open = i >= nholes - open; }
/* position (m) of hole h, between lo and hi, that brings the first mode to f; higher up is sharper */
static double place(const Pipe *q, Hole *h, double lo, double hi, double f) {
    for (int i = 0; i < 24; ++i) { h->x = (lo + hi) / 2; if (first_mode(q) > f) lo = h->x; else hi = h->x; }
    return h->x = (lo + hi) / 2;
}
static double widen(const Pipe *q, Hole *h, double lo, double hi, double f) {     /* the same with its diameter */
    for (int i = 0; i < 20; ++i) { h->d = (lo + hi) / 2; if (first_mode(q) > f) hi = h->d; else lo = h->d; }
    return h->d = (lo + hi) / 2;
}
static double cents(double a, double b) { return 1200 * log2(a / b); }

static int design(Pipe *q, int fixed_length) {
    int n = nnotes - 1;
    double want[MAXNOTE], pa[MAXNOTE], got[MAXNOTE], amp, lo_d = size_rng[0] * 1e-3, hi_d = size_rng[1] * 1e-3, g0 = gap_rng[0] * 1e-3, g1 = gap_rng[1] * 1e-3;
    Window w;
    for (int k = 0; k <= n; ++k) {
        want[k] = notes[k];
        pa[k] = breath[1] > 0 && n ? breath[0] * pow(breath[1] / breath[0], log(notes[k] / notes[0]) / log(notes[n] / notes[0])) : breath[0];
    }
    nholes = n;
    if (!fixed_length) set_length(q, fmax(20, sound_speed(q->temp) / notes[0] * (q->open > 0.5 ? 500 : 250) - 2 * q->bore));
    for (int i = 0; i < n; ++i) holes[i] = (Hole){ q->length * 1e-3 * (0.45 + 0.45 * (i + 1) / (n + 1)), nsizes ? sizes[n - 1 - i] * 1e-3 : (lo_d + hi_d) / 2, wall * 1e-3, 0 };
    finger(0); set_pipe(q, &w);
    for (int round = 0; round < 6; ++round) {
        for (int inner = 0; inner < (round ? 3 : 6); ++inner) {
            if (!fixed_length) {
                finger(0);
                for (int i = 0; i < 6; ++i) {        /* the holes move with the foot, as fractions of the length */
                    double f = first_mode(q), old = q->length, eff = sound_speed(q->temp) / f * (q->open > 0.5 ? 500 : 250);
                    set_length(q, old + eff * (f / want[0] - 1));
                    for (int j = 0; j < n; ++j) holes[j].x *= q->length / old;
                }
            }
            for (int k = 1; k <= n; ++k) {
                Hole *h = &holes[n - k];
                double L = q->length * 1e-3, below = k > 1 ? holes[n - k + 1].x : 0;
                double lo = 0.06 * L, hi = k > 1 ? below - 0.001 : L - h->d / 2 - 0.001;
                finger(k);
                if (!nsizes) h->d = (lo_d + hi_d) / 2;
                double keep[MAXNOTE]; for (int j = 0; j < n - k; ++j) keep[j] = holes[j].x;
                place(q, h, lo, hi, want[k]);
                if (!nsizes && k > 1) {
                    double gap = below - h->x;
                    if (gap < g0 || gap > g1) {
                        h->x = below - (gap < g0 ? g0 : g1);
                        double d = widen(q, h, lo_d, hi_d, want[k]);
                        if (d < lo_d * 1.001 || d > hi_d * 0.999) place(q, h, lo, hi, want[k]);     /* pitch before spacing */
                    }
                }
                for (int j = 0; j < n - k; ++j) holes[j].x = keep[j];
                for (int j = n - k - 1; j >= 0; --j) if (holes[j].x > holes[j + 1].x - 0.002) holes[j].x = holes[j + 1].x - 0.002;
            }
        }
        double worst = 0;
        for (int k = 0; k <= n; ++k) {
            finger(k); set_pipe(q, &w);
            got[k] = play(pa[k], modes[0], &amp);
            if (got[k] > 0 && got[k] < 1.5 * modes[0]) {
                if (k || !fixed_length) worst = fmax(worst, fabs(cents(got[k], notes[k])));
                want[k] *= notes[k] / got[k];
                double off = cents(want[k], notes[k]); if (fabs(off) > 150) want[k] = notes[k] * pow(2, copysign(150, off) / 1200);
            } else worst = 1e9;
        }
        if (worst < 0.5) break;
    }
    int bad = 0;
    printf("length %.1f mm%s\n\n  hole   from mouth   from foot   diameter   gap below   10%% smaller drill\n", q->length, fixed_length ? " (given)" : "");
    for (int k = 1; k <= n; ++k) {
        Hole *h = &holes[n - k]; double d = h->d, gap = k > 1 ? (holes[n - k + 1].x - h->x) * 1e3 : 0, f, f2;
        finger(k); f = first_mode(q); h->d = 0.9 * d; f2 = first_mode(q); h->d = d;
        printf("%5d %10.1f %11.1f %10.2f %11.1f %+13.0f cents", k, h->x * 1e3, q->length - h->x * 1e3, d * 1e3, gap, cents(f2, f));
        if (k > 1 && gap < gap_rng[0] - 0.05) { printf("   closer than the gap allows"); bad = 1; }
        if (k > 1 && gap > gap_rng[1] + 0.05) { printf("   wider than the gap allows"); bad = 1; }
        printf("\n");
    }
    printf("\n  open   wanted Hz   plays Hz   cents      Pa   2nd resonance\n");
    for (int k = 0; k <= n; ++k) {
        finger(k); set_pipe(q, &w);
        double f = play(pa[k], modes[0], &amp);
        printf("%6d %11.1f ", k, notes[k]);
        if (f <= 0) { printf("    silent       - %7.0f", pa[k]); bad = 1; }
        else { printf("%10.1f %+7.1f %7.0f", f, cents(f, notes[k]), pa[k]); if (fabs(cents(f, notes[k])) > 3) bad = 1; }
        printf("  %+6.0f cents from the octave%s\n", cents(modes[1], modes[0] * (q->open > 0.5 || k ? 2 : 3)), f > 1.5 * modes[0] ? "   OVERBLOWS" : "");
    }
    if (bad) printf("\nnot every note or gap could be met: try other sizes=, gap=, breath= or bore=\n");
    printf("\nto play it: length=%.2f%s", q->length, n ? " holes=" : "");
    for (int i = 0; i < n; ++i) printf("%s%.2f:%.2f:%.2f", i ? "," : "", holes[i].x * 1e3, holes[i].d * 1e3, wall);
    printf("\n");
    return bad;
}

int main(int argc, char **argv) {
    Pipe q = { 0, 0, 0, 0, 0, 0, 1, 15, 0, 0.1, 20, 1, 0.6, 0, 0.62, 1, 27, 1, 0 };
    const char *press = "", *rmp = NULL, *wv = NULL;
    static const char *names[] = { "length", "bore", "foot", "window", "breadth", "flue", "open", "edge", "ears", "offset", "temp", "loss", "vena", "correction", "speed", "feedback", "windway", "source", "holeend" };
    if (argc == 2 && !strcmp(argv[1], "check")) return check();
    int ears = 0;
    for (int i = 1; i < argc; ++i) {
        char *e = strchr(argv[i], '='); int ok = 0;
        if (e) {
            size_t n = (size_t)(e - argv[i]);
            for (int k = 0; k < 19; ++k) if (strlen(names[k]) == n && !strncmp(names[k], argv[i], n)) {
                char *end; ((double *)&q)[k] = strtod(e + 1, &end); ok = end != e + 1 && !*end; if (k == 8) ears = 1; }
            if (!strncmp(argv[i], "pressures=", 10)) { press = e + 1; ok = 1; }
            if (!strncmp(argv[i], "ramp=", 5)) { rmp = e + 1; ok = 1; }
            if (!strncmp(argv[i], "profile=", 8)) {
                ok = 1; nprof = 0;
                for (const char *s = e + 1; ok && *s; s += *s == ',') { int m = 0; ok = nprof < MAXPT && sscanf(s, "%lf:%lf%n", &prof_x[nprof], &prof_d[nprof], &m) == 2 && (!s[m] || s[m] == ','); nprof++; s += m; }
            }
            if (!strncmp(argv[i], "holes=", 6)) {
                ok = 1; nholes = 0;
                for (const char *s = e + 1; ok && *s; s += *s == ',') {
                    int m = 0; Hole *o = &holes[nholes < MAXPT ? nholes : 0]; o->open = 1;
                    ok = nholes < MAXPT && sscanf(s, "%lf:%lf:%lf%n", &o->x, &o->d, &o->h, &m) == 3; if (!ok) break;
                    if (!strncmp(s + m, ":closed", 7)) { o->open = 0; m += 7; } else if (!strncmp(s + m, ":open", 5)) m += 5;
                    ok = !s[m] || s[m] == ','; nholes++; s += m;
                }
            }
            if (!strncmp(argv[i], "tune=", 5)) {
                ok = 1; nnotes = 0;
                for (const char *s = e + 1; ok && *s; s += *s == ',') { int m = 0; ok = nnotes < MAXNOTE && parse_note(s, &notes[nnotes], &m) && (!s[m] || s[m] == ','); nnotes++; s += m; }
            }
            int c = 0; double two[2];
            if (!strncmp(argv[i], "holesize=", 9)) ok = parse_list(e + 1, sizes, MAXNOTE, &nsizes);
            if (!strncmp(argv[i], "breath=", 7) && (ok = parse_list(e + 1, two, 2, &c))) { breath[0] = two[0]; breath[1] = c > 1 ? two[1] : 0; }
            if (!strncmp(argv[i], "sizes=", 6) && (ok = parse_list(e + 1, two, 2, &c) && c == 2)) { size_rng[0] = two[0]; size_rng[1] = two[1]; }
            if (!strncmp(argv[i], "gap=", 4) && (ok = parse_list(e + 1, two, 2, &c) && c == 2)) { gap_rng[0] = two[0]; gap_rng[1] = two[1]; }
            if (!strncmp(argv[i], "wall=", 5)) ok = parse_list(e + 1, &wall, 1, &c);
            if (!strncmp(argv[i], "a4=", 3)) ok = parse_list(e + 1, &a4, 1, &c);
            if (!strncmp(argv[i], "wav=", 4)) { wv = e + 1; ok = 1; }
        }
        if (!ok) { fprintf(stderr, "cannot read '%s'; see the top of tools/pipe.c\n", argv[i]); return 2; }
    }
    int fixed_length = q.length > 0 || !nnotes;
    if (nnotes) {
        const char *bad = nholes ? "give either tune or holes" : NULL;
        for (int i = 0; i < nnotes; ++i) if (notes[i] < 0) notes[i] = a4 * pow(2, (-notes[i] - 1000 - 57) / 12);
        for (int i = 0; i < nnotes; ++i) if (notes[i] < 60 || notes[i] > 4000 || (i && notes[i] <= notes[i - 1])) bad = "tune needs rising notes between 60 and 4000 Hz";
        if (nnotes > 1 && !(wall > 0.1 && wall < 100)) bad = "tune needs wall=, the height of the holes";
        if (nsizes == 1) for (; nsizes < nnotes - 1; ++nsizes) sizes[nsizes] = sizes[0];
        if (nsizes && nsizes != nnotes - 1) bad = "holesize needs one diameter, or one for each hole";
        double narrow = q.bore; for (int i = 0; i < nprof; ++i) narrow = i ? fmin(narrow, prof_d[i]) : prof_d[i];
        if (!nprof && q.foot > 0) narrow = fmin(narrow, q.foot);
        if (!(size_rng[1] > 0)) { size_rng[0] = 0.25 * narrow; size_rng[1] = fmin(0.7 * narrow, 11); }
        if (!(size_rng[0] > 0.2 && size_rng[1] >= size_rng[0] && size_rng[1] <= narrow)) bad = "sizes must rise and stay within the bore";
        for (int i = 0; i < nsizes; ++i) if (!(sizes[i] > 0.2 && sizes[i] <= narrow)) bad = "holesize must stay within the bore";
        if (!(gap_rng[0] > 0 && gap_rng[1] > gap_rng[0]) || !(breath[0] > 0) || breath[1] < 0) bad = "gap must rise and breath be positive";
        if (bad) { fprintf(stderr, "%s\n", bad); return 2; }
        if (!fixed_length && !nprof) q.length = 300;        /* a start; design() finds it */
    }
    if (q.foot <= 0) q.foot = q.bore;
    if (!nprof) { nprof = 2; prof_x[0] = 0; prof_d[0] = q.bore; prof_x[1] = q.length; prof_d[1] = q.foot; }
    else { q.bore = prof_d[0]; q.foot = prof_d[nprof - 1]; if (q.length <= 0) q.length = prof_x[nprof - 1]; }
    const char *shape = nprof < 2 || prof_x[0] != 0 || fabs(prof_x[nprof - 1] - q.length) > 1e-6 ? "profile must run from 0 to length" : NULL;
    for (int i = 0; i < nprof; ++i) { if (!(prof_d[i] > 1 && prof_d[i] < 200)) shape = "profile diameters must be 1 .. 200 mm"; if (i && !(prof_x[i] > prof_x[i - 1])) shape = "profile positions must increase"; prof_x[i] *= 1e-3; prof_d[i] *= 1e-3; }
    for (int i = 0; i < nholes && !shape; ++i) {
        if (!(holes[i].x > 0 && holes[i].x < q.length) || (i && !(holes[i].x > holes[i - 1].x))) shape = "holes must lie inside the length, from the mouth down";
        holes[i].x *= 1e-3; holes[i].d *= 1e-3; holes[i].h *= 1e-3;
        if (!shape && !(holes[i].d > 2e-4 && holes[i].d <= 2 * radius_at(holes[i].x) && holes[i].h > 1e-4)) shape = "holes need a height and a diameter no larger than the bore's";
    }
    if (!ears) q.ears = 0.3 * q.bore;                  /* recorder-like: 0.23 .. 0.32 of the bore in the paper's table */
    double L = q.length, D = q.bore, sp = M_PI * D * D / 4;
    const char *err = !(L > 0 && D > 0 && q.window > 0 && q.breadth > 0 && q.flue > 0) ? "length and bore (or profile), window, breadth and flue are needed" :
        shape ? shape :
        q.window * q.breadth > 0.78 * sp ? "the window is larger than 0.78 of the bore's section" :
        q.foot / D < 0.25 || q.foot / D > 2.2 ? "foot / bore must be 0.25 .. 2.2" :
        q.window / q.flue > 12 ? "window / flue above 12 is outside the jet model" :
        q.edge < 1 || q.edge > 90 || q.ears <= 0 ? "edge must be 1 .. 90 degrees and ears above 0" :
        q.temp < -10 || q.temp > 50 || (q.open != 0 && q.open != 1) || q.loss < 0 || q.loss > 10 || q.vena < 0.3 || q.vena > 1.5 ? "temp must be -10 .. 50, open 0 or 1, loss 0 .. 10 and vena 0.3 .. 1.5" :
        q.speed < 0.2 || q.speed > 1 || q.feedback < 0 || q.feedback > 3 || q.source < 0.1 || q.source > 4 || q.windway < 0 || (q.windway > 0 && q.windway < 2) ?
            "speed must be 0.2 .. 1, feedback 0 .. 3, source 0.1 .. 4 and windway 0 or above 2 mm" :
        L < 40 || L > 2500 ? "length must be 40 .. 2500 mm" : NULL;
    if (err) { fprintf(stderr, "%s\n", err); return 2; }

    if (nnotes) return design(&q, fixed_length);
    Window w; set_pipe(&q, &w);
    if (w.mra <= 0) { fprintf(stderr, "correction is smaller than the window's radiation alone\n"); return 2; }
    double rho = P.gas_rho, f1 = P.target_freq_hz;
    printf("window inertance %.0f kg/m^4 (bend %.0f, edge and ears %.0f, radiation %.0f) = %.1f mm of bore\n",
           w.total, w.mra, w.ma, w.mr, w.total * sp * 1e-6 / rho * 1000);
    if (2 * M_PI * f1 / sound_speed(q.temp) * D * 0.5e-3 > 0.5) printf("note: k r > 0.5, beyond the window model's stated range\n");
    printf("resonances, Hz (Q)");
    for (int n = 0; n < 5 && modes[n] > 0; ++n) { printf("  %.1f", modes[n]); if (n) printf(" x%.3f", modes[n] / modes[0]); printf(" (%.0f)", modes_q[n]); }
    printf("\n");
    if (echo_peak > 1.001) printf("note: the bore's echo exceeds 1 (%.4f); do not trust the played results\n", echo_peak);
    if (*press) {
        printf("\n     Pa       Hz   cents  register v_ac/U    h2    h3    h4    h5   odd/even dB\n");
        for (const char *s = press; *s;) { char *e; double pa = strtod(s, &e); if (e == s) break; steady(pa, f1, rho); s = *e ? e + 1 : e; }
    }
    double lo, hi, secs;
    if (rmp) { if (sscanf(rmp, "%lf,%lf,%lf", &lo, &hi, &secs) != 3 || secs < 2) { fprintf(stderr, "ramp=low,high,seconds\n"); return 2; } ramp(lo, hi, secs, f1); }
    if (wv) { double pa = *press ? strtod(press, NULL) : 0; if (pa <= 0) { fprintf(stderr, "wav needs pressures=\n"); return 2; } wav(wv, pa); }
    return 0;
}
