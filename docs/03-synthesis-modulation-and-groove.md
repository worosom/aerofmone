# 03 — Duophonic Synthesis, Modulation & Sequencer

[← Physical Modeling & DSP](02-physical-modeling-dsp.md) · [Back to Index](README.md) · [Next: Isometric 3D UI & Hardware Ergonomics →](04-ui-and-interaction-design.md)

---

## 1. True 2-Voice Duophony (`DUO`, `LAYER`, `MONO`)

After optimizing both the control-rate solver and per-sample waveguide for the `AC791N` hardware FPU (see [Chapter 06](06-design-decisions-and-lessons.md#4-reclaiming-50-cpu-to-unlock-true-2-voice-duophony) and [Section 9](06-design-decisions-and-lessons.md#9-bridging-the-17x-emulator-to-silicon-gap-native-441-khz-c3-engine--zero-libm-solver)), Aerofmone runs **two completely independent native `44.1 kHz` 4-section physical-modeling aerophone instances** (`voices[0]` = `Pipe 1`, `voices[1]` = `Pipe 2` in `fm1/firmware/src/aero_types.h`), each with its own carved cavity, Foster WDF ports, cork/tonehole topology, 4-mode material shell, envelopes, LFO, modulation routing, and decorrelated turbulence PRNG seed (`0x5A17C391` vs. `0xC3A5697D`).

### Voice Modes & Interactive Pipe Focus (`[1+2]`, `[>1]`, `[>2]`)

Tapping `BTN_SEL` on multi-pipe pages (or holding `HOME + SEL`) cycles `set.edit_target` across three live editing targets:
- **`[1+2]` (`EDIT_BOTH`):** Encoders and preset changes sculpt both pipes together (ideal for matched double-flutes or layered octave pipes).
- **`[>1]` (`EDIT_PIPE1`):** Controls target **Pipe 1** exclusively; single-note audition on the keyboard always blows Pipe 1 so you hear the exact pipe you are voicing.
- **`[>2]` (`EDIT_PIPE2`):** Controls target **Pipe 2** exclusively; single-note audition blows Pipe 2.

| Voice Mode (`EDIT 3/3`) | Allocation & Performance Behavior (`aero_synth.h:101-250`) |
| :--- | :--- |
| **`DUO` (Default)** | True 2-voice polyphonic/duophonic allocator with a 16-note priority stack (`note_stack[16]`). Protects a latched drone (`hold`) or held left-hand anchor (`note_stack[0]`) so you can hold a bass drone with one finger while playing fast legato/tongued melodies with the other hand. |
| **`LAYER`** | Unison stack: every note triggers both `Pipe 1` and `Pipe 2` simultaneously (e.g., a breathy bamboo `SHAKU` layered an octave above a warm gourd `VESSEL`, with automatic `0.12` LFO phase offset when rates match). |
| **`MONO`** | Solo single-pipe performance on the currently focused pipe (`Pipe 1` or `Pipe 2`), silencing the opposite pipe immediately for maximum single-voice expression. |

### Articulation (`TONGUE` vs. `SLUR`), Cold-Start Snap & Waveguide Sleep

- **Waveguide Sleep (`awake`):** When a voice's envelope reaches `ENV_IDLE`, `breath_pa <= 0.001 Pa`, and resonator output decays below `-100 dBFS` (`rms < 1e-5`) for `8` consecutive 64-frame chunks (`~11.6 ms`), `vslot[v].awake` clears to `0`, reducing idle voice DSP cost to **zero cycles** (`aero_synth.h:937-958`).
- **Silent Bore Pre-Snap (`snap_silent`):** Triggering a note from silence sets `snap_silent = 1` (`aero_synth.h:65-68, 843-850`), resetting residual filter states and snapping smoothed geometry (`aero_voice_snap_smoothed`) *before* breath pressure rises so the attack never sweeps from a stale note's bore length.
- **Tongued vs. Slurred Legato:** In `TONGUE` mode (`legato = 0`), changing notes while active sets `voices[v].tongue_pulse = 1` and briefly dips `env_lvl *= 0.25` ("tu" articulation), engaging a crisp `~1.4 ms` bore damping pulse (`aerofmone_dsp.c:87, 128-134`). In `SLUR` mode (`legato = 1`) or sequencer `TIE` steps, breath continues uninterrupted across the Hermite-crossfaded bore transition.

---

## 2. Strouhal Auto-Breath Tracking & `ALGORITHM` Overblow Control

On a real flute or ocarina, higher notes require faster jet velocity ($v_j \propto f_{\text{res}} W / \text{St}$) and therefore quadratically higher blowing pressure ($\Delta P = \frac{1}{2} \rho v_j^2$). If a keyboard synthesizer applied a constant pressure across all keys, `C2` would wildly overblow while `C6` would barely hiss.

Aerofmone supports three breath modes (`PAGE_GLO`, `aero_synth.h:745-784`):

1. **`AUTO` (`BREATH_AUTO`, Default):** Automatically computes the jet-drive operating-point jet velocity ($\text{St} = $ `AERO_ST_NOM` $= 0.11$, i.e. $\theta \approx 9$, a quarter-period jet delay) for each note's carved geometry and scales by the **`ALGORITHM` encoder (`drive_scale` $\in [0.00\times, 24.00\times]$)**:
   $$v_{j,\text{nom}} = \frac{f_{\text{note}} \cdot r_{\text{finger}}(\alpha_{\text{op}}) \cdot W_{\text{ref}}}{0.11}, \qquad \Delta P_{\text{base}} = \operatorname{clamp}\!\bigl(0.602 \, v_{j,\text{nom}}^2 \cdot \text{drive\_scale},\; 0,\; 18\,000\text{ Pa}\bigr)$$
   - Turning `ALGORITHM` **down toward `0.00x`** drops pressure smoothly below oscillation threshold into pure breathy wind rush.
   - Turning `ALGORITHM` **up (`2.5x .. 24.0x`)** drives cylindrical pipes cleanly across hydrodynamic regime boundaries into **natural 2nd, 3rd, and 4th harmonic overblowing**—and pushes globular vessels into wild upper cavity modes.
   - **Fingering-Ratio Coupling (`aero_fingering_ratio`):** Notice $r_{\text{finger}}(\alpha_{\text{op}}) = f_1(\alpha_{\text{op}}) / f_1(\alpha_{\text{ref}})$ (`aero_dsp_solver.c:560-586`) tracks passive tonehole fingering shifts while intentionally *excluding* live `WINDOW` or `VOICING` tweaks—so widening the cut-up $W$ without increasing `drive_scale` thins or stalls the jet just like a real over-cut fipple!
   - **`WINDOW` is a factor (`x0.50..x2.00`):** `x1.00` is the maker's voicing on every key (the DSP scales the window with pitch like the bore, `aero_window_scale`); the breath map follows the voiced window, so turning `WINDOW` changes the cut-up against the voicing just as on a real instrument. LFO / envelope modulation is multiplicative (`x0.5..x2` at full depth) and sequencer locks span `x0.50..x2.00`.
2. **`CC2` (`BREATH_CC2`):** Disables auto-envelope pressure so an external MIDI Breath Controller (`CC2`) or Expression Pedal (`CC11`) directly controls $\Delta P \in [0, 8000\text{ Pa}]$ via a quadratic low-pressure taper (`0.08 u + 0.92 u^2`).
3. **`FIX` (`BREATH_FIXED`):** Raw uncompensated physical pressure (`drive_scale * 500 Pa`) across the entire keyboard, letting you experience raw acoustic register breaks across keys.

---

## 3. The 18 Calibrated Aerophone Presets & Gain Normalization

Aerofmone ships with **17 physically modeled world & orchestral aerophones** plus an independent per-pipe **`USER`** slot (`fm1/firmware/src/aero_types.h`):

| # | Preset | Short | Opening $\alpha_{\text{op}}$ | Taper $\tau$ | Lattice / Embouch | Shell Material (`Mix`) | Drive | Acoustic Family |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| `0` | **`OCARINA`** | `OCA` | `0.008` | `0.48x` | `0%` / `0%` | `CLAY` (`65%`) | `1.12x` | Tapered sweet-potato clay vessel flute |
| `1` | **`FLUTE`** | `FLT` | `0.850` | `1.00x` | `80%` / `100%` | `SILVER` (`50%`) | `1.08x` | Boehm concert transverse flute (cork + lattice) |
| `2` | **`SHAKU`** | `SHA` | `0.900` | `1.24x` | `68%` / `60%` | `BAMBOO` (`75%`) | `1.15x` | Flared-bell Japanese shakuhachi |
| `3` | **`WHISTLE`** | `WHI` | `0.780` | `1.00x` | `60%` / `0%` | `BRASS` (`55%`) | `1.12x` | Narrow-bore fipple Irish tin whistle |
| `4` | **`PANPIPE`** | `PAN` | `0.000` | `1.00x` | `0%` / `50%` | `BAMBOO` (`65%`) | `1.05x` | Stopped $\lambda/4$ lip-blown bamboo syrinx |
| `5` | **`VESSEL`** | `VES` | `0.000` | `0.60x` | `0%` / `0%` | `GOURD` (`80%`) | `1.05x` | Closed calabash gourd Helmholtz resonator |
| `6` | **`OVERBLOW`** | `OVB` | `0.920` | `1.00x` | `70%` / `85%` | `SILVER` (`45%`) | `4.20x` | Harmonic overtone flute (`fujara`/`tilinka`) |
| `7` | **`RECORDER`** | `REC` | `0.760` | `0.74x` | `72%` / `0%` | `BOXWOOD` (`65%`) | `1.08x` | Inverse-conical Baroque boxwood fipple recorder |
| `8` | **`BANSURI`** | `BAN` | `0.880` | `1.00x` | `78%` / `95%` | `BAMBOO` (`72%`) | `1.06x` | Cork-headjoint wide Indian bamboo flute |
| `9` | **`QUENA`** | `QUE` | `0.860` | `1.08x` | `70%` / `55%` | `BOXWOOD` (`65%`) | `1.12x` | Notched Andean end-blown flute |
| `10` | **`XIAO`** | `XIA` | `0.640` | `0.88x` | `65%` / `55%` | `BAMBOO` (`70%`) | `1.12x` | End-blown Chinese vertical bamboo flute |
| `11` | **`NEY`** | `NEY` | `0.820` | `1.02x` | `65%` / `50%` | `BAMBOO` (`62%`) | `1.16x` | Rim-blown Middle Eastern reed ney |
| `12` | **`XUN`** | `XUN` | `0.002` | `0.54x` | `0%` / `45%` | `CERAMIC` (`72%`) | `1.08x` | Lip-blown egg-shaped Chinese ceramic vessel |
| `13` | **`GEMSHORN`** | `GEM` | `0.000` | `0.28x` | `0%` / `0%` | `BOXWOOD` (`70%`) | `1.14x` | Closed-tip conical medieval horn (overblows near the octave, `~2.2x`) |
| `14` | **`GEDACKT`** | `GED` | `0.000` | `1.00x` | `0%` / `0%` | `BOXWOOD` (`52%`) | `1.08x` | Stopped wooden organ pipe (`3x` twelfth overblow + chiff) |
| `15` | **`DIAPASON`** | `DIA` | `0.940` | `1.00x` | `0%` / `0%` | `SILVER` (`60%`) | `1.18x` | Open metal principal organ pipe |
| `16` | **`BOTTLE`** | `BOT` | `0.000` | `0.45x` | `0%` / `92%` | `GLASS` (`70%`) | `1.06x` | Narrow-necked (`0.34x`) blown glass bottle |
| `17` | **`USER`** | `USR` | *Saved* | *Saved* | *Saved* | *Saved* | *Saved* | Independent per-pipe custom user patch |

The shell material also sets how absorbent the bore wall is: `CLAY`, `CERAMIC` and `GOURD` bodies damp the air column's upper modes more than the smooth materials do (factors in [Chapter 02](02-physical-modeling-dsp.md)), independently of `DAMPING`.

### Solving Acoustic Volume Disparity Without Crushing Dynamics

In raw physical Pascals at a fixed 1-meter microphone, a high-register open silver `DIAPASON` radiates orders of magnitude more acoustic power ($\propto \rho \omega^2 u^2 / 4\pi c$) than a low-register closed `VESSEL`. Early builds clipped violently on bright presets at `O+0` while leaving deep vessels quiet.

Aerofmone preserves natural dynamic expression while taming extreme geometry disparities across three stages:
1. **Mouth/Register-Scaled Virtual Microphone Distance (`r_mic` in `aero_dsp_solver.c:442-446`):** Models an engineer placing a close-up mic nearer to small/low-frequency cavities (`size_mic`, `(f_note / 440)^1.48`), with asymmetric `2.5 ms` attack / `18 ms` release slew on `sm_rad_scale` (`aerofmone_dsp.c:170-173`) so octave jumps never step-click.
2. **Per-Voice Linear-Below-`0.62` Soft Ceiling (`aerofmone_dsp.c:505-506`):** Zero harmonic distortion on pure flute tones, soft Padé $\tanh$ knee up to `±0.95`.
3. **Stereo-Linked Bus Peak Limiter (`app_audio` in `aero_synth.h:910-928`):** Mixes `Pipe 1` (`1.02 L / 0.84 R`) and `Pipe 2` (`0.84 L / 1.02 R`) into a natural stereo stage, applying `0%` THD below `0.82` peak and fast stereo-linked gain reduction above `0.82` so duophonic chords and `OVERBLOW` (`4.20x`) never hard-clip the 24-bit DAC.

---

## 4. Dual Envelopes & 24-Destination Modulation Matrix

<p align="center">
  <img src="images/page-env.png" width="250" alt="Breath ADSR" />
  <img src="images/page-lfo.png" width="250" alt="LFO Wave & Delay" />
  <img src="images/page-mod-matrix.png" width="250" alt="Dual Mod Matrix" />
</p>

Every pipe runs **two independent envelopes** and **two simultaneous modulation buses** at the `689 Hz` (`64`-frame) control rate (`aero_synth.h`):

1. **Breath Pressure ADSR (`PAGE_ENV`):** Exponential RC-curved Attack, Decay, Sustain (`%`), and Release (`0..2,500 ms` with fine `1 ms` stepping below `6 ms`) shaping primary blowing pressure $\Delta P$.
2. **Dedicated LFO Delay + ADSR (`PAGE_LFO 2/3`):** Pre-modulation Delay (`0..2,000 ms`) followed by its own exponential Attack, Decay, Sustain, and Release (`0..2,500 ms`).
3. **Morphable LFO Oscillator (`PAGE_LFO 1/3`):** `0.1..28.0 Hz` across `SINE`, `TRI`, `SAW`, `SQR`, and slewed sample-and-hold `RND`, with continuous fractional waveform crossfading (`eval_lfo_wave_morph()`).

### Dual Modulation Routing (`PAGE_LFO 3/3`)

- **Bus 1 (`LFO * ADSR -> LFO DEST`):** Scales the LFO waveform by the LFO ADSR envelope (plus MIDI Mod Wheel `CC1`) into any of **24 destinations**.
- **Bus 2 (`ADSR ENV -> ENV DEST`):** Routes the unipolar LFO ADSR envelope directly with bipolar depth (`ENV AMT` $\in [-100\%, +100\%]$) into any of the **same 24 destinations**—including **cross-modulating the LFO itself**!

| Category | Available Destinations (`MOD_DEST_NAMES`) | Acoustic / Synthesis Effect |
| :--- | :--- | :--- |
| **Excitation & Pitch** | `PRESSURE`, `VOICING`, `PITCH`, `JET CONV`, `EMBOUCH` | Natural diaphragm vibrato/tremolo, *meri/kari* labium pitch/timbre bends, lip-aperture tightening on swells |
| **Bore & Topology** | `OPENING`, `WINDOW`, `BORE D`, `WALL THK`, `TAPER`, `TONEHOLE` | Dynamic tonehole wah/trills, cylinder-to-cone morphing, Benade tonehole cutoff sweeps |
| **Shell Formants** | `FORMANT`, `RING / Q`, `BODY MIX` | Vocal-like shell resonance sweeps, metallic ring swells, rigid-to-resonant body transitions |
| **Aero-Losses & Mic** | `MIC POS`, `TURBUL`, `FLUE SLT`, `VORTEX`, `KH GAIN`, `DAMPING` | Chiff/breath bursts on attack (`ENV -> TURBUL`), internal-to-external mic sweeps, vortex overdrive |
| **LFO Self / Cross-Mod** | `LFO FREQ`, `LFO DPTH`, `LFO WAVE` | Accelerating/decelerating vibrato (`ENV -> LFO FREQ`), chaotic self-FM (`LFO -> LFO FREQ`), dynamic wave-morphing (`ENV -> LFO WAVE`) |

> [!TIP]
> **Click-Free Live Destination Switching:** Scrolling `LFO DEST` or `ENV DEST` across `PITCH`, `FORMANT`, or `SQR` waves while holding a note triggers a per-bus envelope zero-reset + exponential ramp (`dest_ramp_lfo`, `sm_sig_lfo` in `aero_synth.h:655-672`), eliminating 1-sample parameter steps.

---

## 5. Arpeggiator, 2-Voice 128-Step Sequencer & Flash Migration

Adapted and expanded from `m-vave/fm1_open` (`GPL-3.0-only`) into a true duophonic groove engine (`fm1/firmware/src/aero_groove*.h`):

- **Crystal-Locked Audio-Sample Timing (`grv_step_audio`):** Sequencer and arpeggiator clocks advance inside `audio_step_control(chunk)` by counting exact `44.1 kHz` audio frames (`GRV_PERIOD = 60 * 44100 / 4`), completely immune to SPI LCD redraw jitter on real hardware, or lock to external USB/TRS `0xF8` MIDI Clock (`24 PPQN`) with automatic tempo measurement and lost-clock fallback.
- **Dual-Track 128-Step Sequencer (`PAGE_SEQ`):**
  - **Track 0 (`Pipe 1` Lead)** + **Track 1 (`Pipe 2` Bass)**, pre-loaded out of the box with a 2-voice arrangement of *L'Amour Toujours* (`OCARINA` clay lead over a tongued octave-jumping `VESSEL` gourd bassline down to `D#2`).
  - Per-step **Note**, **Velocity** (`0..127`), **Gate** (`6%..100%`), **Probability** (`12%..100%`), **Tie/Glide** (`T`), and **16 Acoustic Parameter Locks** across 15 physical targets (`OPENING`, `WINDOW`, `DAMPING`, `VOICING`, `DRIVE`, `WALL THK`, `MIC POS`, `TURBUL`, `VORTEX`, `BORE D`, `FORMANT`, `BODY MIX`, `TAPER`, `TONEHOLE`, `EMBOUCH`) targetable to `1+2`, `PIPE 1`, or `PIPE 2`.
  - **Live Sound Preservation:** Fine-tuning `Pipe 1` or `Pipe 2` while the sequencer plays persists directly inside `AeroSettings.pipe[0..1]` (and `Scene A` / `Scene B` snapshots) across reboots; explicit `BTN_SAVE` also updates `user_pipe[v]` (`PRESET_USER`).

### Schema-Versioned Flash Persistence (`aero_storage.h`)

Settings (`AeroSettings`, `AERO_SETTINGS_VER = 20`) and Scene A/B snapshots (`AeroSceneBlob`, `AERO_SCENE_VER = 6`) are stored in wear-leveled `4 KiB` SPI NOR Flash sectors via `aero_storage.h`. Whenever the binary persistence version increments during active development, `settings_init_from_flash()` initializes cleanly from `set_defaults()` rather than carrying legacy migration shims.

---

[← Physical Modeling & DSP](02-physical-modeling-dsp.md) · [Back to Index](README.md) · [Next: Isometric 3D UI & Hardware Ergonomics →](04-ui-and-interaction-design.md)
