# 06 — Design Decisions, Bugs Solved & Lessons Learned

[← Build Pipeline, Simulator, Testing & Profiling](05-build-testing-and-profiling.md) · [Back to Documentation Index](README.md)

---

Building a true 2-voice physical-modeling aerophone on a bare-metal microcontroller originally intended for lookup-table FM synthesis involved a series of pivotal architectural trade-offs and hardware debugging investigations. This chapter documents the key engineering problems encountered, the alternatives considered, and why each final design was chosen.

---

## 1. Unlocking Hardware `float32` (`fprev1`) vs. Fixed-Point Q15/Q24

- **Context:** Upstream Dinghy (`fm1/docs/RULES.md`) mandated integer-only arithmetic (`Q15` / `Q12`) because default `pi32v2` builds lacked FPU compiler flags and math libraries.
- **Challenge:** A 2-port nonlinear WDF + Helmholtz/waveguide solver spans enormous dynamic scales simultaneously: bore cross-sections $S_c \sim 10^{-4}\;\text{m}^2$, acoustic impedances $Z_c \sim 10^6\;\text{Pa}\cdot\text{s/m}^3$, quadratic vortex discriminants $a_w^2 + 4 K_{\text{vort}} |b_w| \sim 10^{13}$, and decaying cavity pressure tails down to $10^{-6}\;\text{Pa}$. Fixed-point scaling either overflows during overblown attacks or quantizes low-level jet-edge limit cycles into harsh limit-cycle buzz.
- **Hardware Discovery & Solution:** Inspecting the `AC791N` silicon and JieLi `pi32v2` toolchain revealed `r3` hardware single-precision FPU support (`-mcpu=r3 -mfprev1`) alongside `pi32v2/lib/r3/libm.a` and `libcompiler-rt.a`.
- **Crucial Hardware Caveats Solved:**
  1. **Startup `*click*` and Silent Output on Real Hardware:** Early builds worked in the desktop emulator (`x86_64` / `arm64`) yet produced a full-scale power-on `*click*` followed by silence on the physical FM-1 (`~1,190 µs` idle / `~2,140 µs` key-down). On real silicon, unguarded NaN/Inf propagation from uninitialized filter/divider states or zero-divisor corner cases (remember `pi32v2` disables hardware divide-by-zero traps!) latched recursive IIR/WDF states permanently to `NaN`, pegging the DAC at rail on startup. Adding explicit `audio_ready` gating (`aerofmone.c:65, 130`), divisor floors, IEEE exponent-bit NaN guards (`aero_is_bad_f32`), alternating `±1e-18f` anti-denormal injection, and block-exit self-healing (`aerofmone_dsp.c:550-559`) made hardware bring-up completely clean and pop-free.
  2. **Strict `f`-Literal Discipline:** A single unsuffixed literal like `0.5` instead of `0.5f` promotes an entire expression to 64-bit `double`, silently pulling in slow software emulation routines.

---

## 2. Why Early Presets Were Silent on Low Keys & Could Not Overblow

- **Symptom:** In the earliest waveguide prototype, lower keys produced silence or faint hiss on most presets, only `OCARINA` and `VESSEL` spoke on higher keys, and turning up pressure on `OCARINA` hit an artificial ceiling instead of overblowing or going wild.
- **Root Causes:**
  1. **Mismatched Strouhal Jet Speed Across Octaves:** Using a static or weakly scaled blowing pressure meant low notes (`L` large, $f_0$ low) had far too high a jet speed ($v_j$ overshot Stage I hydrodynamic phase, blowing past the labium), or conversely narrow-flue presets starved of coherent dipole drive $p_{\text{drive}} \propto (S_j / S_w) \Delta P$.
  2. **Hard-Clamped Pressure & 1-Port Simplification:** Clamping $\Delta P$ and modeling vessels with a separate 1-mode filter prevented natural hydrodynamic regime jumps into higher waveguide modes.
- **Design Decision:** Replaced heuristic delay tuning with the **exact 2-port continuity equation** $\omega L / c = \operatorname{atan2}(g_w + g_{\text{op}},\, 1 - g_w g_{\text{op}})$ (`aero_dsp_solver.c:264-331`) paired with **Strouhal-matched `BREATH_AUTO` tracking** ($\text{St} = 0.245$) and a wide `[0.00x .. 24.00x]` non-linear `ALGORITHM` drive law (`step_drive_scale`). Every preset now speaks effortlessly across 5+ octaves at `1.0x`, whispers pure wind below `0.2x`, and overblows freely into upper registers when driven hard.

---

## 3. Keeping Carved Geometry Fixed (`ref_*`) for Authentic Hole & Window Physics

- **Question Raised During Testing:** *"On a real ocarina, if we make the window larger and keep pressure the same, the tone will get higher, yes? It's like opening a hole."*
- **Trap Avoided:** If `aero_voice_compute_targets()` recomputed bore length $L_{\text{cav}}$ from the *live* `window_mm` and `aperture_ratio` on every knob turn, the solver would secretly lengthen $L_{\text{cav}}$ to keep pitch pinned to `440 Hz`—destroying the real physics of an ocarina!
- **Solution (`AeroParams.ref_*` + `aero_fingering_ratio`):**
  - Each preset stores the luthier's **reference body geometry** (`ref_aperture`, `ref_window_mm`, `ref_wall_mm`, `ref_bore_scale`, `ref_offset`).
  - Step 1 of `aero_voice_compute_targets()` carves $L_{\text{cav}}$ **solely from those reference dimensions** at $20^\circ\text{C}$.
  - Step 3 solves the passive resonance $f_{\text{res}}$ on that **immutable $L_{\text{cav}}$** using the *live* knobs (`window_mm`, `aperture_ratio`, `wall_thick_mm`, `bore_scale`, `labium_offset`, `air_temp_c`, `gas_rho`). Enlarging `WINDOW` reduces window inertance $M_w = \rho \ell_{\text{eff},w} / S_w$, raising pitch naturally—while keeping constant breath pressure eventually starves $\text{St} = f_{\text{res}} W / v_j$ if cut up too far, matching a real physical ocarina!

---

## 4. Reclaiming 50% CPU to Unlock True 2-Voice Duophony

- **Problem:** After achieving full SI 2-port accuracy + `2x` (`88.2 kHz`) oversampling, a **single active voice consumed `~3,000 µs` (`52%`)** of the `5,805 µs` DMA budget—making a second voice impossible without audio dropouts.
- **Rejected Option:** Dropping from `88.2 kHz` back to `44.1 kHz` or linearizing the WDF ports was rejected because short vessels lost tuning accuracy and overblowing lost its organic nonlinear saturation.
- **Measured Disassembly Bottlenecks & Optimizations (`cpu_optimization_plan.md`):**
  1. **Eliminated `1,536` `libm` `__ieee754_sqrtf` calls/block (`-1,350 µs`):** `fprev1` has no hardware `fsqrt`; 3 calls $\times$ 512 oversampled steps hit a 190-cycle software loop. Replacing them with inline `aero_sqrtf_nr()` (`0x5F375A86` magic seed + 2 Newton-Raphson `fmul` steps, relative error `< 4.6e-6`) saved **`1.35 ms` per voice** with zero audible or numerical loss.
  2. **Algebraic Fractional Powers:** Replaced `powf(x, 0.75f)` and `powf(x, 0.125f)` in geometry/shell solvers with nested `aero_sqrtf_nr()` identities ($x^{3/4} = \sqrt{x\sqrt{x}}$).
  3. **Hoisted `3..8 ms` Smoothers, Bore Thiran `fdiv`s & Jet Kinematics from `88.2 kHz` to `44.1 kHz` (`-450 µs`):** Cut inner-loop `fdiv`s to **zero** inside the `os` loop while keeping every wave, WDF inductor, Kirchhoff shelf, KH filter, Bickley dipole, and turbulence state at full `88.2 kHz`.
  4. **Register-Resident Scalar State (`__restrict`, `-300 µs`):** Eliminated a `112 B` stack copy and `123` stack spills per step by holding hot WDF/waveguide states in local registers across the frame loop.
  5. **Throttled Continuous Vibrato Target Solves (`344.5 Hz`):** Kept `0`-sample latency for note/knob/P-lock edges while dividing continuous pitch-bend/mod-wheel Newton solves to every `128` frames (`> 60x` vibrato Nyquist).
- **Result:** Single-voice ISR time plunged from **`~3,000 µs` (`52%`)** to **`~1,350 – 1,500 µs` (`~25%`)**, unlocking **both** the **4-mode TPT SVF vibro-acoustic shell bank** *and* **True 2-Voice Duophony (`~2,600 – 2,900 µs` total)** within half the DMA budget!

---

## 5. Curing Hardware Sequencer Drift

- **Symptom:** The sequencer sounded tight in the desktop simulator, yet exhibited subtle rhythmic jitter on real FM-1 hardware during heavy UI animation.
- **Root Cause:** Advancing musical ticks from `fm1_ms` inside `app_main()` couples step onset timing to cooperative SPI LCD strip redraw durations (`5–25 ms`). In `host.c`, `lcd_blit` is an instant RAM `memcpy`, masking the bug!
- **Fix:** Moved internal groove and arpeggiator clock progression (`grv_step_audio(&set.grv, chunk)`) directly into the `32`-frame (`0.725 ms`) control scheduler inside `app_audio()` (`aero_synth.h:423`), crystal-locking every step and gate length to the `44.1 kHz` I2S sample clock, and added a lock-free SPSC ring (`aero_mo_q`) drained inside `LCD_IDLE` for MIDI OUT.

---

## 6. Eliminating Metallic Ringing on Rapid Octave Jumps

- **Symptom:** Fast octave jumps—especially the `D#2 <-> D#3` pumping gourd bassline in the sequencer—had a faint metallic ring/chirp on real hardware headphones.
- **Root Causes:**
  1. Slewing `sm_oneway_delay` continuously across a 2:1 delay ratio swept `bore_tap` across dozens of integer buffer indices, causing repeated 1st-order Thiran state resets and a brief Doppler pitch sweep.
  2. Halving bore length trapped high-amplitude low-register standing waves inside a smaller cavity before boundary-layer losses could decay them.
- **Fix (`aerofmone_dsp.c:76-205`):** Replaced multi-tap walking on intervals $> 4.5\%$ with a **direct 2-tap cubic Hermite S-curve crossfade** (`~1.6 ms`), paired with a **single-round-trip parabolic bell absorption window** (`jump_damp_rem`) and **adiabatic $\sqrt{G_{\text{new}}/G_{\text{old}}}$ WDF state scaling**. Octave basslines became punchy, woody, and completely artifact-free.

---

## 7. Eliminating Post-Interaction Audio Clicks (SPI NOR Flash vs. Live Audio)

- **Symptom:** Everything played cleanly, *except* ~5 seconds after tweaking an LFO or parameter while a sequence or drone continued playing, a single audible click/dropout occurred.
- **Root Cause:** An early `5.0 s` `playing_idle` auto-save timer triggered `settings_save()` while sound was still playing. On `AC791N`, `fl_erase4k_ram` suspends XIP Flash and holds `cli` (interrupts disabled) for **`35–50 ms`**, starving `6–9` consecutive `ALNK0` DMA buffers! Furthermore, `flash_quiet_audio()` originally called `memset(abuf, 0)` abruptly without ramping down.
- **Comprehensive Fix:**
  1. **Removed `playing_idle` auto-save completely:** `app.t_active` (`aerofmone.c:476-488`) tracks every active sound source; automatic NOR Flash commits now occur **only** after `>= 1.5 s` of continuous silence *and* `>= 2.0 s` since the last edit.
  2. **3-Half-Buffer (`~14.5 ms`) Lock-Free DMA Ramp Handshake:** For explicit manual `BTN_SAVE` / Scene operations while playing, `flash_quiet_audio()` (`aero_storage.h:184-209`) ramps `flash_fade_q15` smoothly down over `256` frames (`5.8 ms`), waits until the ramp finishes playing out to the DAC (`flash_muted_halves >= 3`), writes Flash during silence, and ramps smoothly back up over `5.8 ms`.
  3. **Hardened Modulation & Shell Transitions:** Added `dest_ramp_lfo`/`sm_sig_lfo` smoothing on live `LFO DEST` / `ENV DEST` switches and coefficient preservation during `RIGID` shell fade-outs—verified to `0` discontinuity spikes via second-difference (`d2`) waveform analysis.

---

## 8. USB Identity Caching & Modularity Refactoring

- **Refactoring Without Breaking `-Os` USB Timing:** Before adding LFO self-modulation and final click hardening, the monolithic `aerofmone.c` (>4,500 lines) was split into focused single-responsibility `aero_*.h` headers (`types`, `storage`, `groove*`, `synth`, `ui_*`, `input_*`) included into `aerofmone.c`. This gave clean modular boundaries (<750 lines per file) while preserving exact `-Os` unity-TU code generation so `usb.c` never suffers `-O2` SIE IN-endpoint babble.
- **USB Device Rename & Host Cache Busting (`usb.c`):** Renaming `STR1`/`STR2` from upstream `"Felucca"` to `"Aerofmone"` (`"Aerofmone OTA"` in loader mode) alone does not update macOS Audio MIDI Setup or Windows Device Manager if `(idVendor, idProduct, bcdDevice)` stay identical, because host OSes cache USB string descriptors in registry/plist stores by `bcdDevice`. Bumping `bcdDevice` (`0x03 -> 0x04`) alongside compile-time `_Static_assert` descriptor length checks forced immediate host re-indexing while keeping `fm1_install.py` (`PORT_RE`) compatible with both `"Aerofmone"` and `"Aerofmone OTA"`.

---

## 9. Bridging the `1.7x` Emulator-to-Silicon Gap: Native `44.1 kHz` $C^3$ Engine & Zero-`libm` Solver

- **Symptom:** After expanding the physical model across all 3 Tiers (4-section Kelly–Lochbaum bore, dual Foster WDF radiation ports, 3-port tonehole lattice stub, headjoint cork cavity, 2-pole Kirchhoff dispersion, Coltman breath warmth, and stereo TOF), the browser-based `240 MHz` `pi32v2` JIT emulator (`fm1-emu`) reported a comfortable **`~33%` CPU load**—yet on a **real physical M-VAVE FM-1**, playing the sequencer or bringing in Voice 2 immediately glitched and dropped the older voice!
- **Three Compounding Root Causes Uncovered:**
  1. **`~1.7x` Throughput Gap Between `fm1-emu` and Real `AC791N` Silicon:** Cross-checking our hardware `TIMER4` microsecond telemetry against `pi32v2` instruction counts proved that real `AC791N` execution inside `app_audio` retires **`~166` instructions/µs** (vs. `fm1-emu`'s idealized `240` 1-cycle instructions/µs) due to:
     - **Severe register spilling (`332` `[sp+offset]` loads/stores per sample)** because `pi32v2` shares only ~12 general-purpose registers between integers and floats while holding ~30 live waveguide/WDF states,
     - Multi-cycle hardware `fdiv` (~18 cycles) and SPI NOR XIP cache refills, and
     - **`~450–600 µs` per `5.8 ms` block of higher-priority ISR preemption** (`TIMER5` `10 kHz` LED charlieplexing + key scan with `FM1_SETTLE_US = 100` + USB Audio/MIDI).
  2. **Note-Onset `fdlibm` Spikes & 1-Byte `memset`:** Every note change called 25 `fdlibm` software-integer transcendentals (`atan2f`, `sinf`, `cosf`, `tanf`, `expf`, `powf`, `floorf` $\approx 530,000$ cycles!) plus a 1-byte `memset` loop in `libc.c` zeroing `34 KiB` of delay buffers (`~140,000` cycles).
  3. **Steady-State `2x` (`88.2 kHz`) Loop Growth Triggering Proactive Voice Shedding:** Running all 3 Tiers inside the `88.2 kHz` oversampled loop raised steady-state cost from `910` to `1,574` instructions/frame (`~2,500 µs` for 1 voice, **`~5,450 µs` for 2 voices**), crossing `app_audio`'s `5,000 µs` overload guard—which hard-zeroed `awake = 0` mid-buffer (the glitch) and called `release_voice_slot()` (the drop).
- **Architectural Fix (Zero Physics Compromised):**
  1. **Zero-`fdlibm` Hardware-FPU Solver & 32-Bit Unrolled `libc.c`:** Replaced all 25 `libm` calls in `aero_dsp_solver.c` with single-precision hardware-FPU minimax approximations, switched finite-difference Newton (`14` evals) to Secant (`<= 6` evals) + reference-geometry bypass, and upgraded `memset`/`memcpy` in `fm1/firmware/src/libc.c` to 32-bit 4x-unrolled word loops—cutting note-onset spikes by `>100x` (`~1,200` insns) and saving **`-7.6 KiB` XIP Flash**.
  2. **Native `44.1 kHz` (`AERO_OS = 1`) Engine with `-48 dB/oct` Natural Anti-Aliasing:** `2x` oversampling was originally introduced for a sharp `tanh` nonlinearity. With our **2-pole Bickley K-H filter (`-12 dB/oct`)** + **$C^3$-continuous Bickley polynomial (`-30 dB/oct` harmonic decay)** + **inductive Foster WDF mouth port (`-6 dB/oct`)**, plus **balanced 4-segment integer taps** and an **exact 2-segment neck-to-chamber path below `4.06` samples** (keeping `BOTTLE C6` within `+3.8 cents`), native `44.1 kHz` matches `88.2 kHz` pitch, RMS, and `OCARINA` overblowing (`1x -> 6x -> 16x`) within `< 0.2%`.
- **Result:** Steady-state cost dropped from `1,574` to **`~610` `pi32v2` instructions/frame/voice** (`~2,000–2,350 µs` for 2 full voices on real FM-1 hardware = `< 40%` load) while cutting `2 × AeroVoice` delay RAM down to **`20.8 KiB`** (`.pool` reduced from `98.4 KiB` to `78.9 KiB`).

### Validating Against Independent Simulations, Not Just the Model's Own Solver

- **Problem:** Every earlier accuracy check compared the waveguide against its own phase solver, so errors shared by both (a stretched taper profile, double-counted wall loss) were invisible, and the carve's empirical jet-pull law was tuned on top of them.
- **Cross-reference:** Running the carved geometries through Openwind (Inria) and the self-oscillating voice through published recorder benchmarks (Auvray 2012, Terrien 2013/2014, Price) exposed: carve non-convergence at the top of the vessel presets (`+110..+170 c`), section junctions up to `1.35` samples off on stepped bores (pitch steps during bends), endpoint-sampled section radii (`10–60 c` off the continuous cone), pipes `~1.4×` over-damped by the dispersion pole, and a first register sitting at about half the published jet-velocity range.
- **Solution:** Midpoint section radii, an equal-section fractional split for stepped bores, a 6-sample carve floor that shrinks the vessel body instead of the length, shelf rescaling so the round-trip loss equals $e^{-2\alpha L}$, and the exact K-H phase delay on the per-tick breath path. Played intonation over 16 presets × 8 notes went from `12.2` to `8.4 c` mean error, with no note more than `45 c` off (previously `170 c`); bend roughness on vessel presets fell from `5–63` to `<= 0.7 c rms`. Cost: about `+1%` per cylinder voice and `~+8%` per tapered/vessel voice. Damping turned out to hide a real defect: both WDF ports had a fast-sqrt-induced negative resistance (see [02](02-physical-modeling-dsp.md#cross-reference-against-prior-aerophone-simulations)) that let passive closed-pipe loops grow by up to `+156 dB/s` once losses were removed; with the exact rewrite every lossless loop is energy-conserving and `Q1` matches Openwind within `~10%` for every preset class. Lesson: test passivity with the losses switched *off*; a small active error hides behind real losses and shows up only as "a bit too resonant". The jet-drive formulation (flux vs. flux derivative) is the remaining structural gap. A drop-in derivative source pushed every pipe into its 3rd or 5th mode, because the receptivity filters, delay reference and gains were built around the flux source; a faithful port needs those re-derived together (see [02](02-physical-modeling-dsp.md#cross-reference-against-prior-aerophone-simulations)).

### Reworking the Jet to the Published Jet-Drive Model

- **Problem:** Against Auvray et al. (2012) and Price et al., the flux-proportional jet source put the recorder's first register at half the measured jet velocity ($\theta$ `3.4–5.7` vs. `~6–16`), with `+104 c` pitch drift per pressure doubling.
- **First attempt (failed):** Swapping in the time-derivative source alone sent every pipe to its 3rd or 5th mode. The rest of the jet path (sign convention, half-period delay reference, a velocity high-pass whose corner tracked `0.115 U/W`, empirical register-dependent gains) had been built around the old source.
- **Solution:** Rebuilt the path to Auvray's equations (convection delay $W/\gamma U$, amplification $2.5 e^{\beta W/h}/U$, source $\rho\delta_d b U/W \cdot d/dt$), with a jet-instability roll-off at $St_h = 0.06$, a fixed `0.08 f1` DC blocker, per-sample ramps of every jet parameter (a step under a derivative is an impulse: it had added a `2.76 kHz` sub-block buzz), and the firmware breath map moved to the new operating point (pressure ranges `x5`). The carve's `1–5 %` jet-pull law became a single measured `-3.7 c` constant. Result: first register $\theta$ `5.7–13.5`, `+38 c` drift, regime change `19.7 / 11.2`, intonation `5.5 c` mean over 16 presets × 8 notes with no silent or wrong-register notes, `+1–2 %` cost.
- **Lessons:** (1) A source term is not modular: its phase reference and frequency weighting are baked into every filter around it. (2) With a derivative source, mode selection is decided by the jet's instability bandwidth, so that filter is physics, not anti-aliasing. (3) Steady-tone `max |d2y|` caught a sub-block-rate artifact that pitch and RMS metrics missed.

### Slow Attacks and Flat Vessels: One Question, Two Mechanisms

- **Hypothesis:** both come from too little excess loop gain. **Measured:** only partly. Linear growth per period (steady jet, `1e-6 Pa` seed) put the pipes' low notes near threshold (`0.07` vs. `0.7` neper/period at C6), so their attacks were slow, and more jet gain sped them up without moving pitch. The vessels had *more* excess gain, and their pitch did not follow the gain at all.
- **Vessels:** driving the passive bore with the jet off showed the vessel resonance falling `30–130 c` with amplitude: the far-end hole's flow-separation loss (`K = 1.93`, top of the measured range) choked the hole at playing level, while the carve tuned it at a whisper. Fix: literature-midpoint `K = 1`, and the carve voices the hole at playing amplitude (describing function).
- **Attacks:** the shared root sat one level up, in the voicing geometry: window and flue did not scale with the carved bore, so `W/h` and the jet gain drifted across the keyboard. Family-scaling the window (shown as a factor) and the flue, a steeper jet-instability edge (4 poles) and the jet-formation term of $d/dt\,Q_{in}$ cut middle-C attacks from `~185` to `~95 ms` with every low note in its first register.
- **Lesson:** test the hypothesis that links two symptoms before fixing either; one measurement (growth rate vs. pitch error under a gain scan) separated them.

### A Silent Low Register, Hot Meters and Breath Noise: One Root in the Family Scaling

- **Symptoms:** after the jet rework the meters ran hot (levels `~2x`), `GEMSHORN`'s lowest notes went silent, middle-C attacks stayed slow and the pipes sounded breathier.
- **What the measurements said:** the open-loop gain of the jet-resonator loop (jet disconnected, small sine at the window) fell by about $\sqrt{2}$ per octave downwards on every preset (`GEMSHORN` C3: `1.03`). The jet-drive gain is $\mu\omega$ with $\mu$ proportional to the cross dimensions, which the carve scaled as $f^{-0.42}$; real families follow $f^{-0.75}$ (Töpfer). The original engine had hidden this with an empirical low-register jet-gain boost.
- **Fixes:** family exponent `0.75` (treble bores clamped at `4.8 mm`), window tied to the bore law; open holes voiced at playing level from the solver's standing wave instead of a constant velocity ratio; `GEMSHORN` closed at the tip; turbulence references moved to the jet-drive operating point; output gain and per-note microphone law refitted against the original levels.
- **Three measurement traps worth remembering:** (1) a growth test seeded at `1e-6 Pa` reported "no growth" for `GEMSHORN` because the seed vanished below single precision next to the labium offset; the open-loop gain was the trustworthy number. (2) An unwindowed DFT capped every harmonic-to-noise reading near `12 dB`; with a Blackman-Harris window the presets measure `23–44 dB`. (3) A bracketed root solve that exits "no root" must return the *nearer* end: returning the far end produced a one-tick impedance glitch exactly where a vessel's bore reaches its minimum length.

### A Buzzing Bottle and a "Digital" Bass Line: A Linear Jet Model Used Outside Its Range

- **Symptoms:** `BOTTLE` sounded harsh, and the sequencer's bass line had a bright burst on every release and a click on every note change.
- **Measured:** the jet deflection at the labium ran `2.4–5.7` half-widths on most presets, `11` on `BOTTLE`, `20+` during any release (jet gain goes as $1/U_B$ while the bore still rings). With a derivative source, a hard-switched jet is a train of 4-sample spikes: `BOTTLE`'s cavity mode at `1.8 kHz` sat `6 dB` under the fundamental (`43 dB` in the original engine) and release energy above `1 kHz` rose `30 dB`. The original flux-source engine had run at similar deflections without harm (its source followed the flux, `-6 dB/oct` relative to the derivative) and had modelled jet spreading, which the published recorder model ($W/h \approx 4$, laminar) does not need and the rework dropped.
- **Separately:** the click was one-sample spikes on each sub-block of the geometry glide. The WDF inertance states were kept (or energy-rescaled) while their port resistance moved, which steps the window flow; the family exponent `0.75` had made an octave's step `x3`.
- **Fixes:** Stuart–Landau saturation of the jet wave in half-widths of the spread jet (small-signal gain untouched); inertance states restated for flow continuity; flue height glides with the window; loudness law refitted with a closed-body pickup term (the bass had dropped `6 dB` against the original, `4 dB` against the lead).
- **Lessons:** (1) A published model carries its validity range with it ($W/h \approx 4$, $v_{ac}/U_B \lesssim 0.2$); the presets go to $W/h = 9$ and releases to $v_{ac}/U_B > 1$. (2) Steady notes at a few pitches are not a test of an instrument: releases, note changes and the bass octave of the built-in sequence were outside every harness. (3) Matching the mean loudness over presets hid a `7 dB` shift between families.

### A Longer Release Exposed Three More Things

- **Symptom:** with the bass patch's release at `210 ms`, a metallic ring and an unstable tail on every note.
- **Ring:** bands at `2.76` and `5.5 kHz`, exactly the sub-block rate and its double. Halving the sub-block moved them, so they were ours. Not the jet this time (ramping the convection delay changed nothing): the bore's junction impedance was stepped per sub-block, each step putting $\Delta Z\,u$ into the travelling wave, and a pulse train at exactly `fs/16` pumps whatever bore modes sit near it. The longer release only kept the note alive long enough to hear them ring.
- **Unstable tail:** a slow breath fade passed through the jet's second hydrodynamic mode ($f\tau \approx 5/4$). The model drove it almost as hard as the first, so `16` of `128` preset/notes flipped to their octave (or a vessel to its second air mode) at full level around `13–25%` of the playing pressure. A lower receptivity corner fixed it and cost `OVERBLOW` its top notes; a spread of convection delays (three taps, $\cos^2$ response in $f\tau$) removes the second mode and leaves the registers alone.
- **Then the other presets:** the same bass line on open pipes still clicked (`-9..-14 dB` re the tone). The vessel had hidden it: its window inertance dominates the port, and that one state had been fixed. On a pipe the bore impedance, the radiation resistance and the loss factors carry a real share, the far end is a second port, and the stub, cork and time-of-flight taps move too. All of them are interpolated per sample now (`-25..-33 dB` on every preset). A stronger "absorb the old note" at tongued changes, which looked like the remedy for the vessel's ringing partials, measured as no help and a slower attack: those partials are the note's own 3rd and 5th harmonics on lightly damped upper modes.
- **Porous walls, and what they did not fix:** the bore's wall loss had been corrected to the smooth-rigid value, which left the vessels' upper air modes `30–50%` more resonant than when the presets were voiced. Clay, ceramic and gourd now carry a wall-absorption factor that restores those Qs. The 3rd and 5th partials that were blamed on them did not move (`VESSEL` `-8.9 dB` re the fundamental, before `-8.8 dB`): they are forced by the source, and a mode's damping sets how long it rings, not how hard a harmonic next to it is driven.
- **Lessons:** (1) When an artifact sits on a clock of the engine, change the clock before theorising: one build settled what five hypotheses had not. (2) Test what a parameter lets the player do, not its default: a slow fade is a quasi-static sweep through every regime below the playing point, and no harness had gone below it. (3) Prefer the remedy defined in the variable that separates the cases ($f\tau$ separates hydrodynamic modes; frequency does not).

### Clicks in the USB Recording That the Speaker Did Not Have

- **Symptom:** a recording over USB audio crackled while the jack was clean. A capture from the device showed about `60` runs a second of `12–15` identical frames while notes sounded, and none in silence.
- **Cause:** the platform rendered a whole `256`-frame half and only then copied it to the USB ring, while the host kept draining `44` frames every millisecond of the render. The ring's fill band (`80..128` frames, measured when the render starts) holds for a render under about `1.5 ms`; two aerophone voices take several, so the ring ran dry at the end of nearly every other render, the last frame was repeated, and packets one frame long paid the delay back. A timing model of the ring reproduces the measured rate and run lengths for a render of `3.5–4.5 ms`. A light synth never gets there, which is why the platform code had not shown it.
- **Fix:** the ring is fed when the audio interrupt is entered, before the render, from the half that starts playing at that moment (`fm1_alnk0_irq` in `platform.c`). The feed now runs on the I2S clock and no longer depends on what the render costs. The band is the one documented for `256`-frame halves (`96..160`).
- **Lesson:** a buffer between two clocks must be fed at a time that does not depend on the load. The headroom measured with one firmware's render time does not carry over to a heavier one.

### Flutes Without a Second Harmonic

- **Finding (a review, not a complaint):** open pipes had almost no 2nd harmonic (`-22 dB`), and the 3rd harmonic of `FLUTE` jumped from `-16 dB` at C3 to `0 dB` at C4. The resonances were within a few cents of the harmonics, so the bore was not at fault.
- **Causes:** the presets blew an almost perfectly centred jet, which can only drive odd harmonics; and the far end's time-of-flight line was too short below about F#3, which altered the interference between the two ends.
- **Fix:** a realistic voicing offset on the open pipes, and a `256`-sample line. Both were tried in a scratch copy first.
- **Lesson:** pitch, level and stability had all been checked per note. Neither fault shows there; it takes each harmonic plotted across the keyboard.

---

[← Build Pipeline, Simulator, Testing & Profiling](05-build-testing-and-profiling.md) · [Back to Documentation Index](README.md)
