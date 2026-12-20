# 02 — Physical Modeling & Acoustic DSP Engine

[← Architecture & Hardware](01-architecture-and-hardware.md) · [Back to Index](README.md) · [Next: Duophonic Synthesis, Modulation & Sequencer →](03-synthesis-modulation-and-groove.md)

---

## 1. Acoustic Design Philosophy: Zero Synthetic Pitch Cheats

Early digital flute/ocarina models often simplify an aerophone into a 1-port delay line locked to $f_0 = f_s / N$, hiding closed-vessel Helmholtz physics behind lookup tables or hard-clamped filter cutoffs. When we first tested simplified waveguides on Aerofmone, two physical failures were immediately obvious:

1. **Globular vessels (ocarinas, gourds, xuns) could not coexist with open flutes** in a single model—and opening a tonehole or enlarging the voicing window failed to raise pitch naturally.
2. **Overblowing was artificially blocked or unstable**, preventing players from blowing harder into the 2nd/3rd waveguide registers or shading pitch via breath pressure and labium offset (*meri* / *kari*).

Aerofmone (`src/aero_dsp_solver.c`, `src/aerofmone_dsp.c`) solves this from first principles in **SI units** ($\text{Pa}$, $\text{m}$, $\text{m}^2$, $\text{kg/m}^3$, $\text{m/s}$):

- **Fixed Carved Body Reference:** Each note's bore length $L_{\text{cav}}$ is "carved" once at $20^\circ\text{C}$ dry air from its reference geometry (`ref_aperture`, `ref_window_mm`, `ref_wall_mm`, `ref_bore_scale`, `ref_offset`). Live changes to `OPENING`, `WINDOW`, `WALL THK`, `BORE DIAM`, `VOICING`, `GAS DENS`, or `AIR TEMP` **never** secretly re-carve $L_{\text{cav}}$—they physically alter the port impedances and speed of sound on that fixed body.
- **Branchless 2-Port Acoustic Continuity:** A single bore waveguide of characteristic impedance $Z_c = \rho c / S_c$ is terminated at $x = 0$ by the voicing window (`Port 1`, acoustic inertance $M_w$) and at $x = L$ by the body/tonehole opening (`Port 2`, acoustic inertance $M_{\text{op}}$, smoothly reaching $M_{\text{op}} \to \infty$ when $\alpha_{\text{op}} = 0$).

```mermaid
flowchart LR
    subgraph P1["Port 1 (x = 0): Voicing Window & Jet"]
        JET["Bernoulli Jet v_j = sqrt(2 dP / rho)"] --> JDL["Convective Jet Delay tau_j = 0.82 W / v_c"]
        JDL --> KH["Kelvin-Helmholtz LPF + Gain c_amp"]
        KH --> BICK["Bickley tanh + Shear Skirt Dipole + Edge Turbulence"]
        BICK --> WDF1["Nonlinear Window WDF (G_Lw, R_lin_w, Asymmetric Vortex)"]
    end

    subgraph BORE["2x Oversampled Bore Waveguide (88.2 kHz)"]
        FWD["Forward Delay Line fwd_buf + Thiran Allpass + Kirchhoff Shelf"]
        REV["Reverse Delay Line rev_buf + Thiran Allpass + Kirchhoff Shelf"]
    end

    subgraph P2["Port 2 (x = L): Body / Tonehole Opening"]
        WDF2["Normalized Opening WDF (eta_op, a1_op, kap_op)\nSmooth down to alpha_op = 0.00 (Closed)"]
    end

    subgraph POST["1x Post-Stage (44.1 kHz)"]
        RAD["Rayleigh 1/r Monopole Radiation + Bore Mic Mix"] --> FIR["11-Tap Kaiser Half-Band Decimator"]
        FIR --> BODY["4-Mode TPT SVF Shell Bank + Wall Yield Feedback"]
        WDF1 -. "Mouth Flow Antinode" .-> PDET["Sub-Sample Zero-Crossing Pitch Detector"]
    end

    WDF1 -->|p_0_out| FWD
    FWD -->|p_L_in| WDF2
    WDF2 -->|p_L_out| REV
    REV -->|p_0_in| WDF1
    WDF1 -. "DC-Blocked v_w = u_w / S_w" .-> JDL
    WDF1 --> RAD
    WDF2 --> RAD
    BODY -. "wall_yield_pa" .-> FWD
    BODY -. "wall_yield_pa" .-> REV
```

---

## 2. Unified 2-Port Continuity Equation & Newton-Raphson Solver

Consider a lossless 1D acoustic transmission line of length $L$ and characteristic impedance $Z_c = \rho c / S_c$, shunted at $x = 0$ by window inertance $j\omega M_w$ and at $x = L$ by opening inertance $j\omega M_{\text{op}}$. Define the dimensionless port conductances:

$$g_w(\omega) = \frac{Z_c}{\omega M_w}, \qquad g_{\text{op}}(\omega) = \frac{Z_c}{\omega M_{\text{op}}}$$

where $M_w = \rho \ell_{\text{eff},w} / S_w$ and $M_{\text{op}} = \rho \ell_{\text{eff},\text{op}} / S_{\text{op}}$ include the physical wall chimney collar, Levine-Schwinger flanged/unflanged outer radiation end corrections, and Karal inner bore-step end corrections (`aero_geom_impedances()` in `src/aero_dsp_solver.c:151-210`).

Setting the round-trip phase of the 2-port cavity to resonance yields the **exact 2-port continuity equation**:

$$\frac{\omega L}{c} = \arctan\bigl(g_w(\omega)\bigr) + \arctan\bigl(g_{\text{op}}(\omega)\bigr) = \operatorname{atan2}\!\bigl(g_w + g_{\text{op}},\; 1 - g_w g_{\text{op}}\bigr)$$

Without a single `if/else` mode switch, this equation continuously unifies every acoustic aerophone family:

| Aerophone Family | Port Conductance Regime | Physical Limit Recovered Automatically |
| :--- | :--- | :--- |
| **Closed Globular Vessel** (`VESSEL`, `BOTTLE`) | $g_{\text{op}} = 0$, $g_w \ll 1$, $kL \ll 1$ | $\omega L / c \approx g_w \implies \omega_0 = \sqrt{\frac{S_w}{\ell_{\text{eff},w} V_{\text{cav}}}} c$ (**Helmholtz resonator**) |
| **Multi-Hole Vessel Flute** (`OCARINA`, `XUN`, `GEMSHORN`) | $g_{\text{op}} > 0$, $g_w \ll 1$, $kL \ll 1$ | $\omega_0 = c \sqrt{\frac{S_w / \ell_{\text{eff},w} + S_{\text{op}} / \ell_{\text{eff},\text{op}}}{V_{\text{cav}}}}$ (**Additive tonehole compliance-inertance law**) |
| **Stopped Cylindrical Pipe** (`PANPIPE`, `GEDACKT`) | $g_{\text{op}} = 0$, $g_w \gg 1$ | $\arctan(g_w) \to \frac{\pi}{2} \implies L + \Delta\ell_w = \frac{\lambda}{4}$ (**Quarter-wave stopped pipe, odd harmonics**) |
| **Open Cylindrical Flute** (`FLUTE`, `SHAKU`, `RECORDER`, `WHISTLE`) | $g_{\text{op}} \gg 1$, $g_w \gg 1$ | $\arctan(g_w) + \arctan(g_{\text{op}}) \to \pi \implies L + \Delta\ell_w + \Delta\ell_{\text{op}} = \frac{\lambda}{2}$ (**Half-wave open pipe, full harmonic series**) |

### Control-Rate Newton-Raphson Calibration (`aero_solve_passive_f1`)

1. **Carving $L_{\text{cav}}$:** At `omega_carve = 2 * pi * (0.990 * f_note)` (accounting for the ~1% nominal air-jet reactance pull so `1.0x` breath plays at `0 cents`), $L_{\text{cav}} = \operatorname{atan2}(g_{w0} + g_{\text{op}0},\, 1 - g_{w0} g_{\text{op}0}) / k_{\text{carve}}$.
2. **Solving Live $f_{\text{res}}$:** On that fixed $L_{\text{cav}}$, `aero_solve_passive_f1()` (`aero_dsp_solver.c:217-238`) seeds $\omega$ with $\min(\omega_{\text{Helmholtz}},\, 0.85 \omega_{\text{pipe}})$ and runs **6 analytic Newton-Raphson iterations** on $f(\omega) = (\omega/c)L_{\text{cav}} - \phi(\omega) = 0$. Because $f(\omega)$ is strictly monotonically increasing ($f'(\omega) > L_{\text{cav}}/c > 0$), convergence is unconditionally quadratic to **`< 0.001 Hz`** across `[15 Hz, 4,500 Hz]`.
3. **Exact Phase-Delay Compensation:** Both the trapezoidal WDF inductors ($G_{L,w} = \omega_{\text{res}} M_w / \tan(\omega_{\text{res}} T_s / 2)$) and the 1-way Kirchhoff wall-loss shelf phase delay $\tau_{\text{shelf}}(\omega_{\text{res}})$ are pre-warped/subtracted at $\omega_{\text{res}}$ (`oneway_os = (cav_l / c_sound) * fs_os - shelf_delay_1w`), eliminating numerical dispersion detuning even on high piccolo notes.

---

## 3. `88.2 kHz` (`2x` Oversampled) Nonlinear WDF & Jet Loop

Running the waveguide at $1\times$ (`44.1 kHz`) causes severe Nyquist cramping on short-cavity vessels ($L_{\text{cav}} \approx 15\text{–}30\text{ mm} \implies \text{delay} < 4$ samples) and aliases nonlinear vortex/Bickley harmonics back into the audible band. Aerofmone runs the entire acoustic loop at **`2x` oversampling (`88.2 kHz` at `44.1 kHz` host rate, `96 kHz` at `48 kHz`)**, decimated to `1x` through a linear-phase **11-tap Kaiser half-band FIR** (`-55 dB` stopband attenuation, `4` non-zero symmetric tap pairs in `aerofmone_dsp.c:466-470`).

### 3.1 Port 2 ($x = L$): Singularity-Free Normalized Opening WDF

A naive WDF shunt inductor $G_{L,\text{op}} \propto S_{\text{op}} / \ell_{\text{eff},\text{op}}$ blows up or suffers division-by-zero when the player closes the body opening ($\alpha_{\text{op}} \to 0$). Aerofmone reformulates Port 2 in **normalized inverse conductance** $\eta_{\text{op}} = 1 / G_{L,\text{op}} \propto S_{\text{op}}$ (`aero_dsp_solver.c:373-393`, `aerofmone_dsp.c:338-346`):

- $\eta_{\text{op}} \to 0$ smoothly and linearly as $\alpha_{\text{op}} \to 0$.
- Including quadratic turbulent vortex-shedding loss $K_{\text{vort},\text{op}} u_{\text{op}} |u_{\text{op}}|$, the implicit WDF port equation solves analytically in closed form with **strict passivity** ($a_{1,\text{op}} \ge 1.002 + \eta_{\text{op}} Z_c > 1$):

$$b_{\text{op}} = 2 \eta_{\text{op}} p_{L,\text{in}} + s_{\text{op,norm}}, \qquad u_{\text{op}} = \frac{2 b_{\text{op}}}{a_{1,\text{op}} + \sqrt{a_{1,\text{op}}^2 + 4 \kappa_{\text{op}} |b_{\text{op}}|}}, \qquad p_{L,\text{out}} = p_{L,\text{in}} - Z_c u_{\text{op}}$$

When $\alpha_{\text{op}} = 0$ (`CLOSED`), $\eta_{\text{op}} = 0 \implies u_{\text{op}} = 0 \implies p_{L,\text{out}} = +p_{L,\text{in}}$, seamlessly recovering an exact rigid closed-end pressure reflection ($R = +1$) with zero branches!

### 3.2 Port 1 ($x = 0$): Uncheated Strouhal Jet, Bickley Dipole & Asymmetric Labium WDF

At the mouthpiece (`aerofmone_dsp.c:266-394`):

1. **Bernoulli Jet & Strouhal Transit Lag:** Blowing pressure $\Delta P$ (`breath_pa`) accelerates the flue sheet to $v_j = \sqrt{2 \Delta P / \rho}$. Transverse acoustic particle velocity at the window $v_w = u_w / S_w$ (DC-blocked at `18 Hz`) perturbs the jet at flue exit and convects across the cut-up $W$ at phase speed $v_c = r_{vc} v_j$ ($r_{vc} \approx 0.45$), giving transit delay $\tau_j = 0.82 W / v_c$. Oscillation locks naturally when the dimensionless **Strouhal number** $\text{St} = f_{\text{res}} W / v_j$ enters hydrodynamic Stage I ($\sim 0.18\text{–}0.32$)—or jumps cleanly to Stage II / overtone waveguide modes when $\Delta P$ increases!
2. **Kelvin-Helmholtz Receptivity & Bickley + Skirt Saturation:** Delayed velocity $v_{\text{ac}}(t - \tau_j)$ passes through a jet-thickness-scaled receptivity LPF ($f_{\text{KH}} = 0.16 v_j / h_{\text{slit}}$), scales by spatial growth $c_{\text{amp}} / v_j$, and subtracts labium offset $y_0 = 0.72 \cdot \text{labium\_offset}$ to form normalized deflection $\eta$. Jet switching uses a composite **Bickley $\operatorname{sech}^2$ integral ($\tanh$) + turbulent entrainment skirt**:
   $$\Psi(\eta) = \operatorname{clamp}\!\left(0.76 \tanh(\eta) + \frac{0.44\,\eta}{1.8 + |\eta|},\; -1,\; +1\right), \qquad p_{\text{coherent}} = -p_{\text{drive}}\,\Psi(\eta)$$
   The wide algebraic skirt preserves gentle oscillation onset at ultra-low breath pressures while `labium_offset` ($\in [-2.50, +2.50]$) introduces authentic even-harmonic asymmetry and *meri/kari* window shading.
3. **Reynolds-Scaled Edge Turbulence & Free Wind:** A fast `xorshift32` PRNG filtered into a velocity-tracking bandpass ($f_{\text{turb}} = 0.65 v_j / W$) injects both **edge-coupled cavity turbulence** (peaking when the jet straddles the labium, $\Psi^2 \approx 0$) and **audible free-air wind rush** (`free_wind`, peaking when extreme voicing offsets cause the jet to skim or miss the labium, $\Psi^2 \to 1$).
4. **Asymmetric Vena-Contracta Labium WDF:** Solving Port 1 uses distinct discharge coefficients for outflow ($C_{d,\text{out}} \approx 0.92$) vs. inflow ($C_{d,\text{in}} \approx 1.18$):
   $$b_w = 2 p_{0,\text{in}} + p_{\text{jet}} + s_w, \qquad u_w = \frac{2 b_w}{a_w + \sqrt{a_w^2 + 4 K_{\text{asym}}(b_w) |b_w|}}, \qquad p_{0,\text{out}} = p_{0,\text{in}} - Z_c u_w$$
   This nonlinear quadratic loss self-limits standing-wave amplitude passively—no artificial compressor is needed inside the resonator loop.

### 3.3 Kirchhoff Viscothermal Boundary-Layer Losses

Each half-bore path applies a 1-pole high-shelf filter (`shelf_fwd_lp`, `shelf_rev_lp`) calibrated to **Kirchhoff's viscothermal tube attenuation** $\alpha_K(\omega) = 1.045 \sqrt{\omega \nu_{\text{eff}}} / (c \, r_c)\;[\text{Np/m}]$. For wide, short globular chambers ($kL < 1.42$, high `bore_scale`), `vesselness` lowers the high-frequency shelf corner toward $2.3 f_{\text{res}}$ to model 3D non-planar mode scattering inside spherical cavities (`aero_dsp_solver.c:406-420`), giving ocarinas and gourds their signature pure, woody fundamental while cylindrical pipes retain bright upper overtones.

---

## 4. Transient-Free Octave Jumps & Adiabatic Waveguide Conservation

On physical hardware, rapid octave jumps (such as the pumping `D#2 <-> D#3` bassline in the sequencer) initially produced an audible metallic "ring" or pitch chirp. Sweeping a single Thiran allpass delay tap across dozens of samples walks through every intermediate integer tap (creating staircase clicks and Doppler sweeps), while abruptly halving bore delay traps excess standing-wave energy in a higher-impedance tube.

Aerofmone solves this with a three-part physical transition handler (`aerofmone_dsp.c:76-237`):

1. **Dual-Branch Hermite S-Curve Tap Crossfade:** Whenever `oneway_delay_os` steps by $> 4.5\%$ (or on a tongued re-articulation), Branch B freezes the outgoing integer tap and Thiran coefficient (`bore_tap_b`, `bore_cb_hold`), while Branch A immediately snaps to the exact new target tap (`bore_tap_a`), pre-seeded from the live ring buffer (`fwd_ax = fwd_ay = fwd_buf[seed_i]`). Over `~1.6 ms` (`>= 32` frames), a $C^1$-smooth cubic Hermite S-curve $w_{\text{old}}(u) = u^2(3 - 2u)$ crossfades cleanly between the two taps with **zero intermediate tap stepping and zero `fdiv`s inside the `88.2 kHz` loop**.
2. **Bell-Curve Port Absorption (`jump_damp_rem`):** Over exactly one acoustic round-trip (`56..200` frames), a smooth parabolic bell window $4w(1-w)$ gently absorbs the outgoing mode's trapped wave reflection (mimicking finger-pad venting during a fingering change) without dulling the new note's attack.
3. **Adiabatic WDF State Scaling:** Whenever $Z_c$, $G_{L,w}$, or $\eta_{\text{op}}$ decreases during a geometry shift, the stored WDF inductor wave states (`wdf_s_w`, `wdf_s_op_norm`) and traveling waves scale by $\sqrt{G_{\text{new}} / G_{\text{old}}}$ (`aerofmone_dsp.c:186-204`), strictly conserving stored reactive energy $E = \frac{1}{2} L u^2$ so parameter modulation can never pump synthetic energy into the bore.

---

## 5. Vibro-Acoustic Shell Formants & Passive Wall Yielding

Real aerophones do not have infinitely rigid walls: thin clay, gourd, bamboo, boxwood, silver, and glass walls flex under internal acoustic pressure, coloring radiated timbre and slightly yielding against the internal air column.

At `1x` sample rate (`44.1 kHz`), Aerofmone runs a **4-mode Topology-Preserving Transform (TPT) SVF bandpass bank** (`aero_dsp_solver.c:240-261, 448-510`; `aerofmone_dsp.c:472-496`) parameterized by 9 real material tables:

| ID | Material | Wave Speed $c_L$ ($\text{m/s}$) | Base $Q_0$ | Base $F_1$ ($\text{Hz}$) | Modal Ratios ($F_1 : F_2 : F_3 : F_4$) | Compliance |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: |
| `0` | **`RIGID`** | `0` | `0.0` | — | Pure air column (bypassed when faded out) | `0.00` |
| `1` | **`CLAY`** | `2,180` | `18.0` | `680` | `1.00 : 1.78 : 2.86 : 4.22` | `0.78` |
| `2` | **`CERAMIC`** | `4,500` | `34.0` | `920` | `1.00 : 1.92 : 3.16 : 4.78` | `0.48` |
| `3` | **`BAMBOO`** | `1,820` | `13.0` | `560` | `1.00 : 1.68 : 2.74 : 3.96` | `0.90` |
| `4` | **`BOXWOOD`** | `1,400` | `10.0` | `520` | `1.00 : 1.84 : 2.95 : 4.30` | `0.72` |
| `5` | **`GOURD`** | `1,440` | `9.5` | `360` | `1.00 : 1.62 : 2.54 : 3.70` | `1.25` |
| `6` | **`BRASS`** | `3,650` | `42.0` | `1,180` | `1.00 : 2.18 : 3.65 : 5.40` | `0.62` |
| `7` | **`SILVER`** | `2,950` | `52.0` | `1,320` | `1.00 : 2.12 : 3.55 : 5.20` | `0.58` |
| `8` | **`GLASS`** | `5,450` | `65.0` | `1,480` | `1.00 : 2.05 : 3.42 : 5.10` | `0.42` |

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
