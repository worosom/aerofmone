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

- **Refactoring Without Breaking `-Os` USB Timing:** Before adding LFO self-modulation and final click hardening, the monolithic `aerofmone.c` (>4,500 lines) was split into 13 single-responsibility `aero_*.h` headers (`types`, `migrate`, `storage`, `groove*`, `synth`, `ui_*`, `input_*`) included into `aerofmone.c`. This gave clean modular boundaries (<750 lines per file) while preserving exact `-Os` unity-TU code generation so `usb.c` never suffers `-O2` SIE IN-endpoint babble.
- **USB Device Rename & Host Cache Busting (`usb.c`):** Renaming `STR1`/`STR2` from upstream `"Felucca"` to `"Aerofmone"` (`"Aerofmone OTA"` in loader mode) alone does not update macOS Audio MIDI Setup or Windows Device Manager if `(idVendor, idProduct, bcdDevice)` stay identical, because host OSes cache USB string descriptors in registry/plist stores by `bcdDevice`. Bumping `bcdDevice` (`0x03 -> 0x04`) alongside compile-time `_Static_assert` descriptor length checks forced immediate host re-indexing while keeping `fm1_install.py` (`PORT_RE`) compatible with both `"Aerofmone"` and `"Aerofmone OTA"`.

---

[← Build Pipeline, Simulator, Testing & Profiling](05-build-testing-and-profiling.md) · [Back to Documentation Index](README.md)
