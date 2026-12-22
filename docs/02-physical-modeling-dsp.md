# 02 — Physical Modeling & Acoustic DSP Engine

[← Architecture & Hardware](01-architecture-and-hardware.md) · [Back to Index](README.md) · [Next: Duophonic Synthesis, Modulation & Sequencer →](03-synthesis-modulation-and-groove.md)

---

## 1. Acoustic Design Philosophy: Zero Synthetic Pitch Cheats

Early digital flute/ocarina models often simplify an aerophone into a 1-port delay line locked to $f_0 = f_s / N$, hiding closed-vessel Helmholtz physics behind lookup tables or hard-clamped filter cutoffs. When we first tested simplified waveguides on Aerofmone, two physical failures were immediately obvious:

1. **Globular vessels (ocarinas, gourds, xuns) could not coexist with open flutes** in a single model—and opening a tonehole or enlarging the voicing window failed to raise pitch naturally.
2. **Overblowing was artificially blocked or unstable**, preventing players from blowing harder into the 2nd/3rd waveguide registers or shading pitch via breath pressure and labium offset (*meri* / *kari*).

Aerofmone (`src/aero_dsp_solver.c`, `src/aerofmone_dsp.c`) solves this from first principles in **SI units** ($\text{Pa}$, $\text{m}$, $\text{m}^2$, $\text{kg/m}^3$, $\text{m/s}$):

- **Fixed Carved Body Reference:** Each note's bore length $L_{\text{cav}}$ is "carved" once at $20^\circ\text{C}$ dry air from its reference geometry (`ref_aperture`, `ref_window_mm`, `ref_wall_mm`, `ref_bore_scale`, `ref_offset`, `ref_taper`, `ref_lattice`, `ref_embouchure`). Live changes to `OPENING`, `WINDOW`, `WALL THK`, `BORE DIAM`, `VOICING`, `TAPER`, `TONEHOLE`, `EMBOUCH`, `WARMTH`, `GAS DENS`, or `AIR TEMP` **never** secretly re-carve $L_{\text{cav}}$—they physically alter the port impedances, conical profile, tonehole cutoff, cork termination, and speed of sound on that fixed body.
- **Branchless Multi-Section Acoustic Continuity:** A passive **4-section Kelly–Lochbaum tapered/stepped waveguide** ($Z_m = \rho c / S_m$, $m=0..3$) is terminated upstream ($x = 0$) by a **2-branch Foster WDF radiation network** (`Port 1`: $M_{\text{rad}} \parallel R_\infty$ + unsteady windway + optional transverse headjoint cork cavity) and downstream ($x = L$) by either a **3-port WDF shunt tonehole + open-hole lattice stub** (Benade tonehole cutoff $f_c$) or a normalized Foster end/vessel opening (`Port 2`, smoothly reaching $M_{\text{op}} \to \infty$ when $\alpha_{\text{op}} = 0$).

```mermaid
flowchart LR
    subgraph P1["Port 1 (x = 0): Windway, Cork & Bickley Jet"]
        WW["Unsteady Windway (M_ch, R_visc) + Lip/Fipple"] --> JET["Live Bernoulli Jet v_j(t)"]
        JET --> JDL["Convective Delay + 2-Pole Bickley K-H (wb/vj <= 1)"]
        JDL --> BICK["C3 Bickley Split + Jet-Drive d/dt Source (Verge/Auvray) + Curle vj^3"]
        CORK["Transverse Headjoint Cork Cavity (L_cork)"] --> WDF1
        BICK --> WDF1["Foster Window WDF (M_rad || R_inf + Grazing + Vortex + Zero-DC Cav)"]
    end

    subgraph BORE["Native 44.1 kHz 4-Section Kelly-Lochbaum Bore"]
        KL["4 Balanced Tapered/Bottle Sections (kl_r0..kl_r2) + Hermite Crossfader"]
        DISP["2-Pole Diffusive Kirchhoff Boundary Filter (sqrt(w) + Lumped Dispersion)"]
    end

    subgraph P2["Port 2 (x = L): Tonehole Lattice & Foster Opening"]
        WDF2["Normalized Foster Opening WDF + 3-Port Shunt Tonehole Tee"]
        STUB["Downstream Open-Hole Lattice Stub (Benade Cutoff f_c)"]
    end

    subgraph POST["Stereo Post-Stage (44.1 kHz)"]
        TOF["Inter-Port TOF Delay (L cos theta / c) -> Stereo L/R"] --> BODY["4-Mode TPT SVF Shell Bank + SI Wall Admittance"]
        WDF1 -. "Mouth Flow Antinode" .-> PDET["Sub-Sample Zero-Crossing Pitch Detector"]
    end

    WDF1 -->|p_0_out| KL --> DISP -->|p_L_in| WDF2
    WDF2 <--> STUB
    WDF2 -->|p_L_out| KL -->|p_0_in| WDF1
    WDF1 -. "v_w + Cav Bias" .-> JDL
    WDF1 --> TOF
    WDF2 --> TOF
    BODY -. "SI wall_yield_pa" .-> KL
```

---

## 2. 4-Section Tapered Waveguide, Tonehole Lattice & Unwrapped Root Solver

For a uniform cylinder ($r_m = r_0$) without cork or lattice stub, shunted at $x = 0$ by window inertance $j\omega M_w$ and at $x = L$ by opening inertance $j\omega M_{\text{op}}$ with dimensionless conductances:

$$g_w(\omega) = \frac{Z_c}{\omega M_w}, \qquad g_{\text{op}}(\omega) = \frac{Z_c}{\omega M_{\text{op}}}$$

setting round-trip cavity phase to resonance yields the classical 2-port limit:

$$\frac{\omega L}{c} = \arctan\bigl(g_w(\omega)\bigr) + \arctan\bigl(g_{\text{op}}(\omega)\bigr) = \operatorname{atan2}\!\bigl(g_w + g_{\text{op}},\; 1 - g_w g_{\text{op}}\bigr)$$

Aerofmone generalizes this to **conical, flared, bottle-necked, cork-stopped, and tonehole-lattice bores** by propagating the **exact unwrapped complex reflection phase** $\Phi(\omega, L)$ across all 4 waveguide sections (`aero_bore_phase_residual()` in `src/aero_dsp_solver.c`) using pure single-precision hardware-FPU minimax transcendentals (zero `fdlibm` calls):

- **Upstream Headjoint Cork Shunt ($x = 0$):** Transverse flutes (`EMBOUCH > 0.60`) place a stopped cork cavity of length $L_{\text{cork}} \approx 1.8 r_{\text{head}}$ (`~15–22 mm`) in parallel with the embouchure riser, introducing susceptance $B_{\text{cork}}(\omega) = \tan(\omega L_{\text{cork}} / c) / Z_0$ so overblown octaves stay naturally in tune (`FLUTE` `1.00x -> 1.99x -> 3.02x f1`).
- **4-Section Kelly–Lochbaum Taper, Balanced Taps & Bottle Neck:** Midpoint sampling $u_m = (m + 0.5)/4 \in \{1/8, 3/8, 5/8, 7/8\}$ shapes section radii $r_m = r_0 (1 + (\tau_{\text{taper}} - 1) u_m)$ (the window and end orifice keep the physical end radii $r_0$ and $r_0 \tau_{\text{taper}}$; sampling the section end points stretched the taper and put tapered bores `10–60 cents` away from the continuous frustum in Openwind) with passive 1-multiply reflection coefficients $k_m = (Z_{m+1} - Z_m)/(Z_{m+1} + Z_m) \in (-0.92, +0.92)$ (plus localized neck constriction `neck = 0.44` on narrow-necked `BOTTLE` vessels). On cylinders (no internal junctions) integer delay remainders `(d_tot & 3)` spread over segments `0..2` and segment `3` alone holds the `[0.35, 1.35]` Thiran fraction. On stepped (tapered / necked) bores every section gets exactly $D/4$ (equal integer taps + the same Thiran fraction on all four sections, `aero_bore_split`): lumping the fraction into section `3` moved the junctions by up to `1.35` samples, detuning short tapered bores by `-25..+50 cents` versus the phase solver and stepping the pitch whenever the remainder moved between sections during a bend. The carve never goes below `6` one-way samples (`AERO_CARVE_MIN_DLY`); a vessel that needs a smaller cavity keeps that length and shrinks its body section instead (an explicit bottle neck keeps its radius), so the 2-segment `short_bore` fallback below `4.06` samples is only a safety net for live geometry extremes.
- **3-Port Tonehole Lattice & Benade Cutoff $f_c$:** On open-hole woodwinds (`hole_lattice > 0`), Port 2 acts as the first open tonehole of chimney inertance $M_t$ in parallel with a downstream open-hole lattice stub of length $L_{\text{stub}}$, producing an authentic **Benade tonehole cutoff frequency** $f_c \approx \frac{c}{2\pi} \frac{r_h}{r_b \sqrt{t_e s}}$ (`~1.2–2.2 kHz`): partials below $f_c$ reflect back into the bore to sustain oscillation while partials above $f_c$ transmit down the open foot stub and radiate freely.

Without any `if/else` mode switch, this unified solver continuously spans seven distinct acoustic topologies:

| Aerophone Family | Topology Regime | Physical Limit Recovered Automatically |
| :--- | :--- | :--- |
| **Closed Globular Vessel** (`VESSEL`) | $\alpha_{\text{op}} = 0$, $g_w \ll 1$, $kL \ll 1$ | $\omega_0 = c \sqrt{\frac{S_w}{\ell_{\text{eff},w} V_{\text{cav}}}}$ (**Helmholtz gourd resonator**) |
| **Narrow-Necked Helmholtz Bottle** (`BOTTLE`) | $\alpha_{\text{op}} = 0$, `neck_ratio = 0.34` | Lumped neck-inertance / body-compliance **blown glass bottle** |
| **Multi-Hole Vessel Flute** (`OCARINA`, `XUN`) | $\alpha_{\text{op}} > 0$, `lattice = 0`, $kL \ll 1$ | $\omega_0 = c \sqrt{\frac{S_w / \ell_{\text{eff},w} + S_{\text{op}} / \ell_{\text{eff},\text{op}}}{V_{\text{cav}}}}$ (**Additive vessel holes**) |
| **Stopped Cylindrical Pipe** (`PANPIPE`, `GEDACKT`) | $\alpha_{\text{op}} = 0$, $\tau_{\text{taper}} = 1.00$ | $L + \Delta\ell_w = \lambda / 4$, **odd-harmonic series (`1 : 3 : 5`, overblows to 12th `3.01x f1`)** |
| **Closed Conical Horn** (`GEMSHORN`) | $\alpha_{\text{op}} = 0$ (closed tip), $\tau_{\text{taper}} = 0.28$ | Closed-tip conical horn: overblows near the octave (`~2.2x f1`, the 4-section cone's second mode) |
| **Inverse-Cone / Flared Fipple & Rim** (`RECORDER`, `SHAKU`) | $\tau_{\text{taper}} = 0.72$ or $1.18$, `lattice > 0` | Baroque inverse-cone sweetening (`RECORDER`) vs. flared root-end bell (`SHAKU`) |
| **Cork-Headjoint Transverse Woodwind** (`FLUTE`, `BANSURI`) | `embouch = 0.95..1.00`, `lattice = 0.78..0.85` | Upstream cork cavity + lip length scaling + Benade tonehole cutoff $f_c$ |

### Control-Rate Zero-`libm` Secant Calibration (`aero_solve_passive_f1`)

1. **Carving $L_{\text{cav}}$ (`aero_carve_bore_len`):** With the jet-drive source the note sounds on the passive resonance (Auvray: $f/f_1 \approx 0.98$–$1.01$ on the first-register plateau), so the carve targets $f_1 = f_{\text{note}}(1 - p)$ with a single measured calibration $p$ = `AERO_JET_PULL` $= -0.00216$ (the median residual over 16 presets × 8 notes, `-3.7 c`; the earlier Coltman-style law, `1.1–4.8 %` from $\sigma_a$, belonged to the flux-source jet), then solves $\Phi(\omega_{\text{carve}}, L_{\text{cav}}) = 0$ via fast Secant iteration (`<= 6` evaluations, zero `fdlibm` calls). If the root lies below the `6`-sample floor, `aero_carve_body` holds the floor length and runs a second Secant on the cavity radius scale (`<= 8` evaluations); the live solve and `aero_fingering_ratio` reuse the same carved body.
2. **Solving Live $f_{\text{res}}$ (`aero_solve_passive_f1`):** When live geometry matches the carved reference (`d_eq < 1e-4`), the duplicate root solve is bypassed completely (`~1,200` dynamic hardware-FPU instructions total per note onset!); when live knobs deviate from reference, Secant iteration solves $\Phi(\omega, L_{\text{cav}}) = 0$ across all 4 tapered sections, cork cavity, and lattice stub.
3. **Exact Phase-Delay Compensation:** Pre-warps the Foster radiation inductors at $\omega_{\text{res}}$ and subtracts the exact 1-way phase delay of the **2-pole diffusive Kirchhoff filter** so viscothermal phase-velocity slowing ($v_p(\omega) < c_0$) shifts upper overtone inharmonicity naturally without detuning $f_1$.

---

## 3. Native `44.1 kHz` (`1x`) Anti-Aliased Nonlinear WDF & Jet Loop

Early waveguides required `2x` (`88.2 kHz`) oversampling only because a hard or low-order jet nonlinearity generates strong high-order harmonics, and because naïve 4-section delay lines clamp below `4` samples on tiny `C6` Helmholtz bottles. Aerofmone solves **both** at native `1x` (`44.1 / 48 kHz`, `AERO_OS = 1`) while cutting real-hardware `pi32v2` load by `~2.5x`:

1. **`-48 dB/oct` Natural Physical Anti-Aliasing Cascade:** Acoustic mouth velocity enters a **4-pole Bickley Kelvin–Helmholtz receptivity low-pass** (`-24 dB/oct`; the jet-drive derivative gives `+6 dB/oct` back), drives a **$C^3$-continuous 7th-degree Bickley + turbulent-skirt polynomial** (`aero_bickley_split_c3`, vanishing 1st–3rd derivatives at saturation $\implies -30\text{ dB/oct}$ asymptotic harmonic decay), and excites the **inductive Foster WDF mouth port** (`-6 dB/oct`), suppressing foldback without a separate oversampling/FIR decimation pass.
2. **Equal-Section Sub-Sample Continuity:** Stepped bores carry the same Thiran fraction on all four sections, so the digital junctions sit where the phase solver puts them (passive ring-down vs. solver: `5.4` → `2.4 cents` mean over 17 presets × 5 notes) and pitch bends glide without the old `12–60 cent` steps when the integer split changed.
3. **16-Sample (`2.76 kHz`) Sub-Block Coefficient Ramping:** Control smoothers step every `16` samples (`0.363 ms`) while sensitive drive and radiation gains (`p_drive`, `trans_damp`, `rad_port_w`, `bore_sc`) interpolate linearly on every sample inside `aero_run_bore_sub()`.

### 3.1 Passive 2-Branch Foster WDF Radiation & Tonehole Lattice (`Port 2`)

Real acoustic orifices do not have constant radiation resistance: by Rayleigh/Levine–Schwinger diffraction, $R_{\text{rad}}(\omega) \approx Z_{\text{port}} \frac{(ka_{\text{eq}})^2}{4}$ grows as $\omega^2$ while effective end correction shortens at high $ka$. Aerofmone embeds a **strictly passive 2-branch Foster WDF network** ($M_{\text{chimney}} + (M_{\text{rad}} \parallel R_\infty)$, `R_inf = 0.56 * rho * c / S`) directly inside both Port 1 and Port 2:

- **Singularity-Free Closure ($\alpha_{\text{op}} \to 0$):** Port 2 remains formulated in normalized inverse conductance $\eta_{\text{op}} = 1 / G_{L,\text{op}} \propto S_{\text{op}}$, smoothly reaching $\eta_{\text{op}} = 0 \implies u_{\text{op}} = 0 \implies p_{L,\text{out}} = +p_{L,\text{in}}$ (exact rigid reflection $R = +1$) with zero branches.
- **3-Port Shunt Tonehole Tee + Lattice Stub:** When `hole_lattice > 0`, Port 2 couples the main bore (`Z_3`), the shunt tonehole Foster network, and the downstream open-hole lattice stub (`stub_fwd` / `stub_rev`), naturally high-pass filtering foot radiation above $f_c$ while reflecting fundamental standing-wave energy back into the bore.

### 3.2 Port 1 ($x = 0$): Unsteady Windway, Jet-Drive Source (Verge / Auvray) & Jet Receptivity

At the mouthpiece (`aerofmone_dsp.c`):

1. **Unsteady Windway Channel & Lip-Aperture Mechanics:** Instead of freezing jet speed from static $P_{\text{breath}}$, `v_j_state` integrates the unsteady Bernoulli + plane-Poiseuille exit-slit viscosity ($R_{\text{visc}} = 12 \mu \ell_{\text{slit}} / (h^3 b_w)$) + channel inertance ODE against live mouth back-pressure $P_{\text{breath}}(t) - \gamma p_0(t)$:
   - During rapid tonguing, windway inertance produces authentic **attack chiff** before locking into steady-state harmonic oscillation.
   - On lip-blown flutes (`EMBOUCH > 0`), higher blowing pressure narrows the player's lip slit $h_{\text{eff}}$ and shortens lip-to-edge distance $W_{\text{eff}}$, keeping overblown registers focused without re-carving the bore.
2. **Jet Convection, Amplification & Receptivity (Auvray et al., JASA 131, 2012, eq. 11):** The labium deflection in Bickley half-widths $b = 2h/5$ is $\eta/b = 2.5\,e^{\beta W/h}\, v_{ac}(t - \tau)/U_B$ with convection delay $\tau = W/(\gamma U_B)$ (`JET CONV` = $\gamma$, `0.44–0.45` in the presets; literature `0.3–0.5`) and spatial amplification $\beta = 0.36$ (`AERO_JET_BETA`; literature $\alpha_i h \approx 0.1$–$0.5$, Auvray uses `0.26–0.3`). A 4-pole low-pass (`kh_lp`..`kh_lp4`) at a fixed jet Strouhal number $St_h = f h / U_B = 0.06$ (`AERO_KH_STH`, the upper end of de la Cuadra's measured peak-growth range) models the jet's instability bandwidth (a Bickley jet stops amplifying at the neutral wavenumber $kb \approx 1$, $St_h \approx 0.16$: a steep edge, which a 2-pole slope could not reproduce against the $+6$ dB/oct of the derivative source, so low notes slid onto their 5th mode); its phase at $f_1$ is removed from the delay line (`kh_delay_os`), as is the small lead of the window-velocity DC blocker (fixed at `0.08 f1`). Jet gain, labium offset and noise seed are ramped per sample: the derivative source turns any step in $\eta$ into an impulse.

   **Saturation of the jet wave.** $e^{\beta W/h}$ is linear theory, and the deflection it predicts is unbounded: `11` half-widths on `BOTTLE` ($W/h = 9.4$), `20+` on any pipe during a release, when $U_B$ falls while the bore still rings. $\tanh$ of such a wave is a square wave, and its time derivative (the source below) a train of 4-sample spikes with a flat spectrum. A real jet rolls up into vortices once its displacement is about its own thickness (the regime the discrete-vortex models describe; the canonical recorder case, $W/h = 4$ and $v_{ac}/U_B \approx 0.15$–$0.25$, works out to `1–2` half-widths). The wave amplitude therefore follows the Stuart–Landau form
   $$\hat\eta = \frac{\hat\eta_{\text{lin}}}{\sqrt{1 + (\hat\eta_{\text{lin}}/\eta_s)^2}}, \qquad \eta_s = \frac{7\,b}{b_W / b}, \quad b_W = 0.4h + \big(0.036 + 0.034\,u_{\text{turb}}\big) W,$$
   with $\hat\eta_{\text{lin}}$ from the mean square of the filtered window velocity (one-period smoothing, `jet_amp2`) and $u_{\text{turb}} = Re^2/(580^2 + Re^2)$. The saturation level is counted in half-widths of the *spread* jet $b_W$ (the spreading law the flux-source engine used), so long cut-ups switch more softly: $\eta_s \approx 3.5$ on recorder-class presets, `2.7` on `BOTTLE`. `AERO_JET_SAT = 7` is the value at which the presets' mean spectral centroid equals the original voicing. Small-signal gain is untouched, so thresholds, growth rates and attack times do not move.

   **Spread of the convection delay.** Disturbances do not travel at one speed (measured $c_p/U_B$ runs `0.3–0.5`), so the labium sees the window velocity through a distribution of delays $\tau(1 \mp a)$, $a = 0.30$ (`AERO_JET_DISP`), as three taps weighted $\tfrac14, \tfrac12, \tfrac14$: response $\cos^2(\pi f \tau a)$. At the jet's first hydrodynamic mode ($f\tau \approx \tfrac14$, in any register) that costs `0.5 dB`; at the second ($f\tau \approx \tfrac54$, about `1.25` jet wavelengths in the window) `17 dB`. With a single delay the second mode drove the octave of long-cut-up pipes (`FLUTE`, `SHAKU`, `BANSURI`, `DIAPASON`) at full level once the breath had faded to `13–20%` of the playing pressure, and a vessel's second air mode at `25%`: over a slow release `16` of `128` preset/notes left their fundamental, now `1` (at `-19 dB`). A lower receptivity corner achieves the same but tilts the gain between registers (`OVERBLOW` lost its octave above G5). The delay itself is read on a per-sample ramp: the jet speed follows the mouth pressure and the envelope, and a tap stepped per sub-block moved up to a sample each time. The receptivity corners have no audible floor any more (`AERO_KH_FMIN`, was `280 Hz`): the corner is a Strouhal number and falls with the breath.
3. **Jet-Drive Source (Verge 1997; Auvray 2012, eq. 14):** The flux split uses the zero-division $C^3$ polynomial `aero_bickley_split_c3` ($\approx 0.82\tanh(1.06\eta) + 0.18\tanh(0.38\eta)$), and the resonator is driven by the **time derivative** of the flux entering the pipe:
   $$\Delta p_{\text{src}}(t) = \frac{\rho\, \delta_d\, b\, U_B}{W}\,\frac{d}{dt}\Psi_{C^3}\!\left(\frac{\eta(t) - y_0}{b}\right), \qquad \delta_d = \frac{4}{\pi}\sqrt{2hW}$$
   **Jet offset and even harmonics.** $\Psi$ is odd, so a jet centred on the labium ($y_0 = 0$) drives only odd harmonics (Fletcher & Douglas 1980), whatever the bore does. $y_0/b = 0.72\,\times$ `VOICING`. The open-pipe presets used to sit at `0.01–0.12`, which left their 2nd harmonic at `-16..-34 dB` re the fundamental; they are now voiced at `0.18–0.36` (`VOICING` `0.25` on `RECORDER`, `0.35` on `WHISTLE`, `0.40–0.50` on the others), which puts it at `-6..-13 dB` (`RECORDER` `-11..-18 dB`). Cost: `~2 ms` of mean attack; pitch moves by about a cent. `OVERBLOW`, the stopped pipes and the vessels keep their small offsets: in a stopped pipe or a vessel the even harmonics are weak because the resonator has no modes there.
   plus the jet-formation term $(\rho\delta_d b/W)(1+\Psi)\,dU_B/dt$ that Auvray's steady-jet form drops (zero in steady blowing; it kicks the resonator while the jet is being established, cutting middle-C attacks from `~160` to `~95 ms`), so oscillation sits where the jet delay is a quarter period ($\omega\tau = \pi/2$ at a resonance), i.e. $\theta = U_B/(W f_1) \approx 4/\gamma \approx 9$. The firmware breath map targets that operating point through `AERO_ST_NOM = 0.11` ($= 1/\theta$). The engine previously drove with $-\rho v_j^2\sqrt{h/2W}\,\Psi$ (the flux itself, same magnitude at typical $St_h$ but no $+90^\circ$) and a half-period delay, which put its first register at $\theta \approx 3.4$–$5.7$, about half the measured range.
4. **Closed-Cavity Zero-DC Self-Centering ($\langle u_w \rangle \to 0$):** On sealed vessels (`VESSEL`, `BOTTLE`, `GEDACKT`, `PANPIPE`), any net inward jet flow charges cavity static bias $p_{\text{cav,dc}}$, which physically pushes the jet sheet outward until mean mass flux $\langle u_w \rangle = 0$ (`CAV DC` telemetry on `FX 3/3`).
5. **Howe–Hirschberg Grazing Damping & Curle $v_j^3$ Dipole Noise:** Window damping includes linear grazing-flow vortex resistance $R_{\text{graz}} \propto \rho |v_j| S_j / S_w^2$ plus asymmetric inflow/outflow vena-contracta vortex shedding (`aero_sqrtf_1nr`), while edge turbulence scales with **Curle aeroacoustic dipole Mach scaling** and feeds a coherent velocity perturbation (`turb_eta_seed`) directly into the K-H shear layer for organic self-starting attacks.

### 3.3 2-Pole Diffusive Kirchhoff Dispersion, Stereo TOF & Breath Warmth

- **2-Pole Diffusive Kirchhoff Filter (`sqrt(w)` + Lumped Round-Trip Dispersion):** Combines forward and reverse high-frequency $\sqrt{\omega}$ boundary-layer shelves (`shelf_fwd_lp`, `shelf_rev_lp`) with a lumped `2x`-depth round-trip low-frequency dispersion pole (`disp_rev_lp2` near `0.92 f_res`), capturing Kirchhoff phase-velocity slowing $v_p(\omega) < c_0$ with one less IIR state per sample. Because $e^{-(1+i)\alpha L}$ has equal attenuation and excess phase, the dispersion pole must add phase, not a second helping of loss: the shelf is rescaled at control rate so the round trip at $\omega_{\text{res}}$ is exactly $e^{-2\alpha L}$ (before this, digital pipe `Q1` was `~0.7×` Openwind's visco-thermal value).
- **Inter-Port Time-of-Flight (TOF) Stereo Radiation:** Mouth (`Port 1`) and foot/tonehole (`Port 2`) monopole pressures (`u - s_rad` via passive Foster high-pass branches) arrive at stereo L/R listener ears with physical path-length delay $\Delta\tau = (L_{\text{eff}} \cos\theta) / c$ (`tof_buf`), creating authentic frequency-dependent radiation directivity on long open flutes while keeping compact vessels centered. The line holds `256` samples, enough for the mean delay down to `~60 Hz`; at `64` it clamped the delay below about F#3, which changed the interference between the two ends and took `9–17 dB` off the 3rd harmonic at C3 (`DIAPASON`, `FLUTE`). With the true delay the harmonic balance runs smoothly across the keyboard, and low open pipes sit up to `3 dB` lower in the left channel.
- **Coltman Breath Temperature & Humidity Drift (`WARMTH`):** Sustained playing warms bore air toward `35.8°C` dry-air equivalent ($33.5^\circ\text{C}$ saturated exhaled air + $\text{H}_2\text{O}$/$\text{CO}_2$ molar-mass shift) with volume/flow-scaled thermal time constants, gently sharpening sustained phrases (`BORE T` & `SOUND C` on `FX 3/3`).

---

## 4. Transient-Free Octave Jumps & Adiabatic Waveguide Conservation

On physical hardware, rapid octave jumps (such as the pumping `D#2 <-> D#3` bassline in the sequencer) initially produced an audible metallic "ring" or pitch chirp. Sweeping a single Thiran allpass delay tap across dozens of samples walks through every intermediate integer tap (creating staircase clicks and Doppler sweeps), while abruptly halving bore delay traps excess standing-wave energy in a higher-impedance tube.

Aerofmone solves this with a three-part physical transition handler (`aerofmone_dsp.c:76-237`):

1. **Dual-Branch Hermite S-Curve Tap Crossfade:** Whenever `oneway_delay_os` steps by $> 4.5\%$ (or on a tongued re-articulation), Branch B freezes the outgoing 4-section integer taps and Thiran coefficient (`seg_tap_b[0..3]`, `bore_cb`), while Branch A immediately snaps to the exact new balanced taps (`seg_tap_a[0..3]`), pre-seeded from the live ring buffer (`fwd_ax = fwd_ay = seg_fwd[3][seed_i]`). Over `~1.6 ms` (`>= 32` frames), a $C^1$-smooth cubic Hermite S-curve $w_{\text{old}}(u) = u^2(3 - 2u)$ crossfades cleanly between the two taps with **zero intermediate tap stepping and zero `fdiv`s inside the sample loop**.
2. **Bell-Curve Port Absorption (`jump_damp_rem`):** Over exactly one acoustic round-trip (`56..200` frames), a smooth parabolic bell window $4w(1-w)$ gently absorbs the outgoing mode's trapped wave reflection (mimicking finger-pad venting during a fingering change) without dulling the new note's attack.
3. **Per-Sample Port Coefficients:** A note change re-carves the whole instrument (an octave moves the bore area `x2.8` and the window's port resistance `x3`), and the smoothed geometry is evaluated once per 16-sample sub-block. Every coefficient that sets a port flow or a radiated pressure is therefore interpolated per sample from the value the last sub-block ended on: the inertances of both ports (the state update $s = (2g + \Delta g)\,u - s$ restates the trapezoidal state $s = g\,u[n-1] + p[n-1]$ for the next sample's port resistance, so the flow stays continuous while $g$ glides), $1/a$, the radiation resistances, the vortex-loss factors, the junction impedances $Z_c$, the radiation gains, the wave damping of a jump, and the delays that are read with a moving tap (jet, tonehole stub, cork cavity, inter-port time of flight). Stepped, each sub-block of a glide jumped the flows, which the radiation high-pass turned into a 2–3-sample spike: a click of `-9..-14 dB` re the tone on every open-pipe preset (`-25..-33 dB` now, on all presets), and a pulse train at `2.76 kHz` that pumped the bore modes near it. The far-end state is kept in pascals (it used to be stored divided by $g_{tot}$, which cannot be restated without a division per sample).

---

## 5. Vibro-Acoustic Shell Formants & Passive Wall Yielding

Real aerophones do not have infinitely rigid walls: thin clay, gourd, bamboo, boxwood, silver, and glass walls flex under internal acoustic pressure, coloring radiated timbre and slightly yielding against the internal air column.

At `1x` sample rate (`44.1 kHz`), Aerofmone runs a **4-mode Topology-Preserving Transform (TPT) SVF bandpass bank** (`aero_dsp_solver.c:240-261, 448-510`; `aerofmone_dsp.c:472-496`) parameterized by 9 real material tables:

| ID | Material | Wave Speed $c_L$ ($\text{m/s}$) | Base $Q_0$ | Base $F_1$ ($\text{Hz}$) | Modal Ratios ($F_1 : F_2 : F_3 : F_4$) | Compliance | Bore-Wall Absorption |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| `0` | **`RIGID`** | `0` | `0.0` | — | Pure air column (bypassed when faded out) | `0.00` | `1.00` |
| `1` | **`CLAY`** | `2,180` | `18.0` | `680` | `1.00 : 1.78 : 2.86 : 4.22` | `0.78` | `1.35` |
| `2` | **`CERAMIC`** | `4,500` | `34.0` | `920` | `1.00 : 1.92 : 3.16 : 4.78` | `0.48` | `1.30` |
| `3` | **`BAMBOO`** | `1,820` | `13.0` | `560` | `1.00 : 1.68 : 2.74 : 3.96` | `0.90` | `1.00` |
| `4` | **`BOXWOOD`** | `1,400` | `10.0` | `520` | `1.00 : 1.84 : 2.95 : 4.30` | `0.72` | `1.00` |
| `5` | **`GOURD`** | `1,440` | `9.5` | `360` | `1.00 : 1.62 : 2.54 : 3.70` | `1.25` | `1.40` |
| `6` | **`BRASS`** | `3,650` | `42.0` | `1,180` | `1.00 : 2.18 : 3.65 : 5.40` | `0.62` | `1.00` |
| `7` | **`SILVER`** | `2,950` | `52.0` | `1,320` | `1.00 : 2.12 : 3.55 : 5.20` | `0.58` | `1.00` |
| `8` | **`GLASS`** | `5,450` | `65.0` | `1,480` | `1.00 : 2.05 : 3.42 : 5.10` | `0.42` | `1.00` |

- **Bore-Wall Absorption:** The last column scales the bore's visco-thermal (Kirchhoff) wall loss relative to a smooth rigid wall, on top of `DAMPING`: unglazed clay, ceramic and gourd are porous (see [Porous walls](#cross-reference-against-prior-aerophone-simulations)).
- **Geometry-Coupled Flexural Scaling:** Modal frequencies scale automatically with wall thickness ($\propto \sqrt{h_{\text{wall}}}$), inverse bore diameter, and note size, plus user `FORMANT` (`0.40x..2.50x`) and `RING / Q` (`0.25x..3.50x`).
- **Bidirectional Bore-Wall Coupling (`wall_yield_pa`):** Internal bore pressure (`bore_pa_acc`) and mouth shear air (`wind_acc`) excite the 4 TPT SVF modes; their velocity outputs both radiate into the room (`p_shell`) and subtract a small passive compliance term `wall_yield_pa` from `p_fwd_raw` and `p_rev_raw` on the next frame (`aerofmone_dsp.c:327-328, 493`).
- **Click-Free `RIGID` Transitions:** Switching from high-$Q$ `GLASS` or `SILVER` to `RIGID` preserves the last active SVF modal coefficients while slewing `sm_body_mix` smoothly to `0.0` over `~8 ms` (`aero_dsp_solver.c:500-509`), preventing 1-sample cutoff clicks on ringing shells.

---

## 6. Real-Time Sub-Sample Acoustic Pitch Detector & Headroom

Because pitch is never hard-coded—it shifts dynamically with breath pressure, overblowing, opening, window size, and temperature—the UI displays **both** the carved reference target (`Hz`) and the **real measured acoustic oscillation frequency (`meas_freq_hz`)**.

At `44.1 kHz` (`aerofmone_dsp.c:421-463`), the mouth flow velocity antinode `(p_0_in - p_0_out)` is DC-blocked, 2-pole low-passed, and tracked by an adaptive peak envelope (`pitch_env`). Hysteresis-armed (`sig < -0.25 * pitch_env` before positive zero-crossing) linear sub-sample interpolation (`frac = -prev / (sig - prev)`) measures exact period length across `[20 Hz, 4,900 Hz]` with zero FFT latency and negligible CPU cost.

Finally, radiated acoustic Pascals pass through a `1x` DC blocker (`R = 0.9965`) and a **transparent two-zone output stage** (`aerofmone_dsp.c:504-507`): strictly linear (`0.0%` THD) up to `|y| <= 0.62`, transitioning with continuous slope into a Padé $\tanh$ ceiling at `±0.95`.

---

[← Architecture & Hardware](01-architecture-and-hardware.md) · [Back to Index](README.md) · [Next: Duophonic Synthesis, Modulation & Sequencer →](03-synthesis-modulation-and-groove.md)


---

## Cross-Reference Against Prior Aerophone Simulations

The passive resonator and the self-oscillating behaviour were checked against independent work rather than only against the model's own solver.

**Passive acoustics vs. [Openwind](https://openwind.inria.fr/) (Inria; 1D FEM input impedance with visco-thermal losses and radiation).** For 17 presets × 4 notes (C3–C6, smooth walls, 20 °C), the same carved geometry was given to Openwind as both the model's 4-cylinder profile and the physical continuous profile; the flue window (not an Openwind element) is the same lumped impedance in series for every reference, and modes are the minima of $|Z_{\text{window}} + Z_{\text{pipe}}|$.

| Mean deviation | Before | After |
| :--- | :---: | :---: |
| Cylinders: `Q1` digital / Openwind | `×0.73` (max `×1.14`) | `×0.95` (max `×1.01`) |
| Tapered & vessel: `Q1` digital / Openwind | `×1.10` (max `×4.6`) | `×0.91` (max `×1.07`) |
| `BOTTLE` `f1` vs. Openwind | `+35..+60 c` | `+1..+4 c` |
| Tapered & vessel: 4-section profile vs. continuous bore (`f1`) | `16.5 c` | `8.0 c` |
| Tapered & vessel: `f2/f1`, `f3/f1` vs. continuous bore | `25 c`, `51 c` | `9 c`, `19 c` |
| Passive digital ring-down vs. phase solver (`f1`) | `5.4 c` | `2.0 c` |
| Lossless passive loop (all losses removed), worst growth | `+156 dB/s` | `0.0 dB/s` |

**Port-solver passivity.** Both WDF ports solve their quadratic vortex loss as $u = 2b / (a + \sqrt{a^2 + k|b|})$. Evaluated literally with the one-Newton fast square root (always low, up to `0.17%`), the denominator stayed up to `0.085%` short even as $k|b| \to 0$: a hidden negative resistance of `~0.085% · a_w` (`~ -8.5 kΩ` on `VESSEL`, where the window inductor makes $a_w \approx 10^7$). It cancelled the window's viscous loss (vessel `Q1` `700–1500` vs. `~32` in Openwind) and made closed-pipe loops self-oscillate with no breath once the losses were removed; the `1.002` pad on port 2 had been masking the same error there. The flow is now computed as $u = (b/a)\,(1 - t/(1+q)^2)$ with $t = k|b|/a^2$, $q = \sqrt{1+t}$: algebraically identical, exact in the linear limit whatever the square-root error, and the loss factor stays $\le 1$.

**Neck discontinuity mass.** The first section step now carries the Kergomard & Garcia (1987) evanescent-mode inertance in Taillard's form, $m = \rho P(\alpha) / r_{\min}$, $\alpha = r_{\min}/r_{\max}$ (the formula Openwind uses), added in series with the window's inner mass (the neck is acoustically short wherever it matters).

Open items: strong closed cones (`GEMSHORN`, taper `0.28`) need 6–8 sections to converge; `OCARINA`/`XUN` read `+5..+16 c` above Openwind, largest at low notes, consistent with Kirchhoff dispersion, whose pitch effect the delay compensation removes by design (the carve absorbs it into $L_{\text{cav}}$, so it changes the reported length, not the sound).

**Self-oscillation vs. flue-instrument literature** (reduced jet velocity $\theta = U_B / (W f_1)$, $U_B = \sqrt{2p/\rho}$; quasi-static ramps of `~130 Pa/s`):

| Benchmark (`RECORDER` C5) | Flux-source jet (before) | Jet-drive (now) | Literature |
| :--- | :---: | :---: | :--- |
| In-tune operating point | $\theta \approx 4.3$ | $\theta \approx 8.8$ | $\theta \approx 8$ (Price et al., arXiv:1502.02170); normal playing $\theta \approx 6$–$16$ |
| Register 1→2 / 2→1 | $\theta$ `6.6` / `5.3` | $\theta$ `18.8` / `11.8` | $\theta$ `16` / `12.2` (Auvray 2012) |
| First-register pitch drift | `+104 c` / pressure doubling | `+40 c` | `~+15..+50 c` |
| $f / f_1$ at the operating point | `1.015` | `0.995` | `0.98–1.01` plateau |
| Above the first register | — | octave (open pipes), twelfth (`PANPIPE`), none (`OCARINA`, Helmholtz) | as observed in real instruments |

**Voicing a family, not one instrument.** One preset spans five octaves, so the carve is a maker voicing a family: bore radius, windway breadth, flue height and **window length** all follow $r \propto f^{-0.75}$ (`AERO_FAMILY_EXP`), the organ builders' normal scale (Töpfer: the diameter halves every 16 semitones) and what recorder and flute families measure; treble bores stop shrinking at `4.8 mm` radius (near C6, the "addition constant" idea), and the window follows the bore law exactly, clamps included (`aero_window_scale`). The jet-drive loop gain goes as $\mu\omega$ with $\mu$ proportional to the cross dimensions, i.e. $f^{1-0.75}$: growth per period is now flat across the keyboard (`RECORDER` `0.22–0.27` neper/period from C3 to C6; with the earlier exponent `0.42` it ran `0.10–0.37`, which the flux-source engine had hidden behind an empirical low-register jet-gain boost). On the panel, `WINDOW` is a factor of the maker's voicing (`x0.50..x2.00`, `x1.00` = as voiced); stored patches keep millimetres at A4.

**Open holes are voiced at playing level.** A hole's flow-separation loss ($\Delta p = K \tfrac{\rho}{2} v|v|$, $K \approx 1$, the middle of measured tonehole values, Dalmont 2002 / Atig 2004, times the preset's `VORTEX`) acts on a sinusoid like a resistance $R = \tfrac{8}{3\pi} K \tfrac{\rho}{2} v / S$. The carve gets the hole pressure from the window flow at playing level (window velocity $\approx 0.17\,U_B$, set by jet saturation; measured `0.12–0.21`) carried down the solver's own lossless standing wave (`aero_bore_tip_transfer`), and solves $v\sqrt{X^2 + (kv)^2} = p$ in closed form. Open pipe ends sit at a pressure node ($v \approx 0.05\,U_B$, negligible $R$); pinholes in vessels sit at an antinode and choke ($v \approx 0.2$–$0.7\,U_B$), which lowers a vessel's resonance `30–130 c` below its small-signal value. Predicted and measured hole velocities agree within `~0.05 U_B` on `OCARINA`, `XUN` and the pipes. `GEMSHORN`'s reference fingering is now the closed tip (as on the real instrument): with its former pinhole (`0.2%` of the body area) the oscillation choked on low notes (C3 at `-12 dB`).

**Output gain and breath noise.** Blown at realistic pressures, the instruments radiate more; `AERO_OUT_GAIN = 0.56` and a refitted per-note microphone law (`AERO_MIC_EXP = -0.40`, bore pickup $f^{0.25}$) restore the original gain staging: new / original RMS per note `1.19 / 0.95 / 0.94 / 0.96` (C3..C6), residual `1.5 dB` rms per preset and note, no preset inside the `0.62` per-voice soft knee except `OVERBLOW` (and `SHAKU` around F#5, `2%` of samples). Closed bodies have their own pickup law (`AERO_BORE_MIC_EXP_CLOSED`, $f^{-0.5}$): the pressure inside a Helmholtz vessel goes as $U_w/(\omega C)$, which with the family scaling falls towards the bass, while a tube's mouth sits near a pressure node; with one law for both, vessels had lost `5–9 dB` below C4 and the built-in sequence's bass sat level with the lead (original and now: `+4.2 dB`). The turbulence model's empirical references were set for jet speeds at the flux-source operating point; they now follow the operating-point ratio (Mach reference `13.5 → 30 m/s`, band corner `2.65 f1`), the in-window noise source is a fraction of the coherent jet-drive amplitude, and `AERO_TURB_BAL = 0.63` keeps the mean harmonic-to-noise ratio at the original voicing (`-0.7 dB` mean, `+0.4 dB` median; every preset within `±5.2 dB`). Spectral centroid against the original voicing: `+0.02` octave mean, `0.11` rms (without the jet-wave saturation: `+0.29`, `0.41`).

Intonation over 16 presets × 8 notes: `3.0 c` mean (pipes `1–4 c`, `BOTTLE` `1.2 c`, `GEMSHORN` `2.2 c`, `XUN` `3.7 c`, `OCARINA` `8.4 c`), no silent or wrong-register notes; mean attack (to `-6 dB`) `45 ms`, middle C `80–102 ms` on the slower pipes (real recorders `~20–60 ms`). In the built-in sequence's bass line (also at `210 ms` release), energy above `1 kHz` during a release stays `30 dB` under its former peak, the sub-block-rate line at `2.76 kHz` sits at `-62 dB` re the tone (`-43 dB` before the impedance ramp, `-49 dB` in the original engine) and the note-change click (`> 3 kHz`) at `-33 dB` (`-6 dB` before the state fix, `-13 dB` in the original engine); with the same bass line on each of the other presets the click is `-22..-34 dB` (original `-9..-21 dB`). A breath that fades slowly takes the pitch `~120 c` flat before the note drops out, as underblown flue pipes do. Checked and left as they are: the window's vortex loss uses contraction factors of `0.92 / 1.18`, weaker than the vena-contracta value of about `0.6` usually quoted; the stronger loss (`x2.7`) lowers the window velocity from `0.10–0.22` to `0.08–0.13` $U_B$ and the level by `3–5 dB`, and there is no measured amplitude here to choose between them. The shell modes and the in-bore pickup are voicing, not acoustics (the walls of real wooden and metal pipes radiate next to nothing): together they stay within `~3.5 dB` on most notes, but add `6 dB` on `RECORDER` C5 and `7.5 dB` on `GEMSHORN` C5, where a note meets a shell mode; `BODY MIX` `0` and `MIC POS` `100` give the pure air column. Open items: stopped pipes and vessels sit `5–10 c` flat as a family (`PANPIPE`, `OCARINA`, `VESSEL`); closed vessels top out near G6 (the bore cannot go below 5 samples); `NEY` G5 `+11 c`. On short low notes the stopped and vessel presets carry `4–8 dB` more of their 3rd and 5th partials than the original engine (`VESSEL` `-9 dB` re the fundamental against `-17 dB`, `XUN` `-15` / `-22`, `GEDACKT` `-6` / `-10`). These are forced harmonics of the derivative source, about `6 dB` stronger than in the original already in a held note and another `~6 dB` up while the fundamental is still building; they are not set by the damping of the upper air modes. Matching that damping to the original (below) shortened the modes' ring by `20%` and left the partial levels where they were.

**Porous walls.** The bore's Kirchhoff loss is the smooth-rigid-wall value (it agrees with Openwind); the presets were voiced when the engine counted it about `1.5x` too high. In the vessels the fundamental is damped by the window, so only the upper air modes had become more resonant (`VESSEL` A♭2: Q `47 / 65 / 85` at `2.8`, `5.0`, `7.2 f1` in the original, `61 / 93 / 118` after the correction). Unglazed clay, ceramic and gourd now carry a wall-absorption factor (`1.35`, `1.30`, `1.40`, `wall_abs` in the material table), which returns those modes to `49 / 74 / 95` without touching the fundamental: levels `-0.3 dB`, attacks unchanged, `OCARINA` `1.3 c` flatter. Choosing one of these as `BODY` material on any preset now also damps its bore.
