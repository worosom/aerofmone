# 03 — Duophonic Synthesis, Modulation & Sequencer

[← Physical Modeling & DSP](02-physical-modeling-dsp.md) · [Back to Index](README.md) · [Next: Isometric 3D UI & Hardware Ergonomics →](04-ui-and-interaction-design.md)

---

## 1. True 2-Voice Duophony (`DUO`, `LAYER`, `MONO`)

After reclaiming ~50% of the `ALNK0` ISR budget (see [Chapter 06](06-design-decisions-and-lessons.md#4-reclaiming-50-cpu-to-unlock-true-2-voice-duophony)), Aerofmone runs **two completely independent `88.2 kHz` physical-modeling aerophone instances** (`voices[0]` = `Pipe 1`, `voices[1]` = `Pipe 2` in `fm1/firmware/src/aero_types.h:27-32`), each with its own carved cavity, WDF ports, 4-mode material shell, envelopes, LFO, modulation routing, and decorrelated turbulence PRNG seed (`0x5A17C391` vs. `0xC3A5697D`).

### Voice Modes & Interactive Pipe Focus (`[1+2]`, `[>1]`, `[>2]`)

Tapping `BTN_SEL` on multi-pipe pages (or holding `HOME + SEL`) cycles `set.edit_target` across three live editing targets:
- **`[1+2]` (`EDIT_BOTH`):** Encoders and preset changes sculpt both pipes together (ideal for matched double-flutes or layered octave pipes).
- **`[>1]` (`EDIT_PIPE1`):** Controls target **Pipe 1** exclusively; single-note audition on the keyboard always blows Pipe 1 so you hear the exact pipe you are voicing.
- **`[>2]` (`EDIT_PIPE2`):** Controls target **Pipe 2** exclusively; single-note audition blows Pipe 2.

| Voice Mode (`BODY 3/3`) | Allocation & Performance Behavior (`aero_synth.h:101-250`) |
| :--- | :--- |
| **`DUO` (Default)** | True 2-voice polyphonic/duophonic allocator with a 16-note priority stack (`note_stack[16]`). Protects a latched drone (`hold`) or held left-hand anchor (`note_stack[0]`) so you can hold a bass drone with one finger while playing fast legato/tongued melodies with the other hand. |
| **`LAYER`** | Unison stack: every note triggers both `Pipe 1` and `Pipe 2` simultaneously (e.g., a breathy bamboo `SHAKU` layered an octave above a warm gourd `VESSEL`, with automatic `0.12` LFO phase offset when rates match). |
| **`MONO`** | Solo single-pipe performance on the currently focused pipe (`Pipe 1` or `Pipe 2`), silencing the opposite pipe immediately for maximum single-voice expression. |

### Articulation (`TONGUE` vs. `SLUR`), Cold-Start Snap & Waveguide Sleep

- **Waveguide Sleep (`awake`):** When a voice's envelope reaches `ENV_IDLE`, `breath_pa <= 0.001 Pa`, and resonator output decays below `-100 dBFS` (`rms < 1e-5`) for `16` consecutive 32-frame blocks (`~11.6 ms`), `vslot[v].awake` clears to `0`, reducing idle voice DSP cost to **zero cycles** (`aero_synth.h:880-903`).
- **Silent Bore Pre-Snap (`snap_silent`):** Triggering a note from silence sets `snap_silent = 1` (`aero_synth.h:65-68, 843-850`), resetting residual filter states and snapping smoothed geometry (`aero_voice_snap_smoothed`) *before* breath pressure rises so the attack never sweeps from a stale note's bore length.
- **Tongued vs. Slurred Legato:** In `TONGUE` mode (`legato = 0`), changing notes while active sets `voices[v].tongue_pulse = 1` and briefly dips `env_lvl *= 0.25` ("tu" articulation), engaging a crisp `~1.4 ms` bore damping pulse (`aerofmone_dsp.c:87, 128-134`). In `SLUR` mode (`legato = 1`) or sequencer `TIE` steps, breath continues uninterrupted across the Hermite-crossfaded bore transition.

---

## 2. Strouhal Auto-Breath Tracking & `ALGORITHM` Overblow Control

On a real flute or ocarina, higher notes require faster jet velocity ($v_j \propto f_{\text{res}} W / \text{St}$) and therefore quadratically higher blowing pressure ($\Delta P = \frac{1}{2} \rho v_j^2$). If a keyboard synthesizer applied a constant pressure across all keys, `C2` would wildly overblow while `C6` would barely hiss.

Aerofmone supports three breath modes (`PAGE_GLO`, `aero_synth.h:745-784`):

1. **`AUTO` (`BREATH_AUTO`, Default):** Automatically computes the nominal Strouhal sweet-spot jet velocity ($\text{St} = 0.245$) for each note's carved geometry and scales by the **`ALGORITHM` encoder (`drive_scale` $\in [0.00\times, 24.00\times]$)**:
   $$v_{j,\text{nom}} = \frac{f_{\text{note}} \cdot r_{\text{finger}}(\alpha_{\text{op}}) \cdot W_{\text{ref}}}{0.245}, \qquad \Delta P_{\text{base}} = \operatorname{clamp}\!\bigl(0.602 \, v_{j,\text{nom}}^2 \cdot \text{drive\_scale},\; 0,\; 1800\text{ Pa}\bigr)$$
   - Turning `ALGORITHM` **down toward `0.00x`** drops pressure smoothly below oscillation threshold into pure breathy wind rush.
   - Turning `ALGORITHM` **up (`2.5x .. 24.0x`)** drives cylindrical pipes cleanly across hydrodynamic regime boundaries into **natural 2nd, 3rd, and 4th harmonic overblowing**—and pushes globular vessels into wild upper cavity modes.
   - **Fingering-Ratio Coupling (`aero_fingering_ratio`):** Notice $r_{\text{finger}}(\alpha_{\text{op}}) = f_1(\alpha_{\text{op}}) / f_1(\alpha_{\text{ref}})$ (`aero_dsp_solver.c:560-586`) tracks passive tonehole fingering shifts while intentionally *excluding* live `WINDOW` or `VOICING` tweaks—so widening the cut-up $W$ without increasing `drive_scale` thins or stalls the jet just like a real over-cut fipple!
2. **`CC2` (`BREATH_CC2`):** Disables auto-envelope pressure so an external MIDI Breath Controller (`CC2`) or Expression Pedal (`CC11`) directly controls $\Delta P \in [0, 1600\text{ Pa}]$ via a quadratic low-pressure taper (`0.08 u + 0.92 u^2`).
3. **`FIX` (`BREATH_FIXED`):** Raw uncompensated physical pressure (`drive_scale * 100 Pa`) across the entire keyboard, letting you experience raw acoustic register breaks across keys.

---

## 3. The 18 Calibrated Aerophone Presets & Gain Normalization

Aerofmone ships with **17 physically modeled world & orchestral aerophones** plus an independent per-pipe **`USER`** slot (`fm1/firmware/src/aero_types.h:132-151`):

| # | Preset | Short | Opening $\alpha_{\text{op}}$ | Window $W$ | Bore Scale | Wall $h$ | Shell Material (`Mix`) | Drive | Acoustic Family |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: | :--- | :---: | :--- |
| `0` | **`OCARINA`** | `OCA` | `0.008` | `5.5 mm` | `2.05x` | `5.5 mm` | `CLAY` (`65%`) | `1.12x` | Multi-hole globular vessel flute |
| `1` | **`FLUTE`** | `FLT` | `0.850` | `7.5 mm` | `0.95x` | `2.5 mm` | `SILVER` (`50%`) | `1.08x` | Boehm concert transverse flute |
| `2` | **`SHAKU`** | `SHA` | `0.900` | `9.0 mm` | `1.08x` | `6.5 mm` | `BAMBOO` (`75%`) | `1.15x` | End-blown Japanese shakuhachi |
| `3` | **`WHISTLE`** | `WHI` | `0.780` | `4.8 mm` | `0.80x` | `2.0 mm` | `BRASS` (`55%`) | `1.12x` | Narrow-bore Irish tin whistle |
| `4` | **`PANPIPE`** | `PAN` | `0.000` | `7.0 mm` | `0.85x` | `3.5 mm` | `BAMBOO` (`65%`) | `1.05x` | Stopped $\lambda/4$ bamboo syrinx |
| `5` | **`VESSEL`** | `VES` | `0.000` | `6.5 mm` | `2.25x` | `7.5 mm` | `GOURD` (`80%`) | `1.05x` | Closed Helmholtz gourd resonator |
| `6` | **`OVERBLOW`** | `OVB` | `0.920` | `6.0 mm` | `0.82x` | `3.0 mm` | `SILVER` (`45%`) | `4.20x` | Harmonic overtone flute (`fujara`/`tilinka`) |
| `7` | **`RECORDER`** | `REC` | `0.760` | `4.8 mm` | `0.88x` | `4.2 mm` | `BOXWOOD` (`65%`) | `1.08x` | Baroque boxwood fipple recorder |
| `8` | **`BANSURI`** | `BAN` | `0.880` | `8.4 mm` | `1.24x` | `2.4 mm` | `BAMBOO` (`72%`) | `1.06x` | Wide thin-walled Indian bamboo flute |
| `9` | **`QUENA`** | `QUE` | `0.860` | `6.2 mm` | `0.90x` | `3.2 mm` | `BOXWOOD` (`65%`) | `1.12x` | Notched Andean end-blown flute |
| `10` | **`XIAO`** | `XIA` | `0.640` | `6.8 mm` | `0.92x` | `5.2 mm` | `BAMBOO` (`70%`) | `1.12x` | End-blown Chinese vertical bamboo flute |
| `11` | **`NEY`** | `NEY` | `0.820` | `8.0 mm` | `0.88x` | `3.4 mm` | `BAMBOO` (`62%`) | `1.16x` | Breathy reed-rim Middle Eastern ney |
| `12` | **`XUN`** | `XUN` | `0.002` | `7.8 mm` | `2.35x` | `7.8 mm` | `CERAMIC` (`72%`) | `1.08x` | Ancient Chinese egg-shaped ceramic vessel |
| `13` | **`GEMSHORN`** | `GEM` | `0.028` | `5.6 mm` | `1.58x` | `5.0 mm` | `BOXWOOD` (`70%`) | `1.14x` | Conical/semi-closed medieval horn flute |
| `14` | **`GEDACKT`** | `GED` | `0.000` | `7.4 mm` | `1.05x` | `8.0 mm` | `BOXWOOD` (`52%`) | `1.08x` | Stopped wooden pipe-organ rank |
| `15` | **`DIAPASON`** | `DIA` | `0.940` | `6.4 mm` | `0.98x` | `2.8 mm` | `SILVER` (`60%`) | `1.18x` | Open metal principal organ pipe |
| `16` | **`BOTTLE`** | `BOT` | `0.000` | `9.4 mm` | `2.18x` | `4.2 mm` | `GLASS` (`70%`) | `1.06x` | Blown glass bottle with high-$Q$ ring |
| `17` | **`USER`** | `USR` | *Saved* | *Saved* | *Saved* | *Saved* | *Saved* | *Saved* | Independent per-pipe custom user patch |

### Solving Acoustic Volume Disparity Without Crushing Dynamics

In raw physical Pascals at a fixed 1-meter microphone, a high-register open silver `DIAPASON` radiates orders of magnitude more acoustic power ($\propto \rho \omega^2 u^2 / 4\pi c$) than a low-register closed `VESSEL`. Early builds clipped violently on bright presets at `O+0` while leaving deep vessels quiet.

Aerofmone preserves natural dynamic expression while taming extreme geometry disparities across three stages:
1. **Mouth/Register-Scaled Virtual Microphone Distance (`r_mic` in `aero_dsp_solver.c:442-446`):** Models an engineer placing a close-up mic nearer to small/low-frequency cavities (`size_mic`, `(f_note / 440)^1.48`), with asymmetric `2.5 ms` attack / `18 ms` release slew on `sm_rad_scale` (`aerofmone_dsp.c:170-173`) so octave jumps never step-click.
2. **Per-Voice Linear-Below-`0.62` Soft Ceiling (`aerofmone_dsp.c:505-506`):** Zero harmonic distortion on pure flute tones, soft Padé $\tanh$ knee up to `±0.95`.
3. **Stereo-Linked Bus Peak Limiter (`app_audio` in `aero_synth.h:910-928`):** Mixes `Pipe 1` (`1.02 L / 0.84 R`) and `Pipe 2` (`0.84 L / 1.02 R`) into a natural stereo stage, applying `0%` THD below `0.82` peak and fast stereo-linked gain reduction above `0.82` so duophonic chords and `OVERBLOW` (`4.20x`) never hard-clip the 24-bit DAC.

---

## 4. Dual Envelopes & 21-Destination Modulation Matrix

<p align="center">
  <img src="images/page-env.png" width="250" alt="Breath ADSR" />
  <img src="images/page-lfo.png" width="250" alt="LFO Wave & Delay" />
  <img src="images/page-mod-matrix.png" width="250" alt="Dual Mod Matrix" />
</p>

Every pipe runs **two independent envelopes** and **two simultaneous modulation buses** at the `1,378 Hz` (`32`-frame) control rate (`aero_synth.h:465-735`):

1. **Breath Pressure ADSR (`PAGE_ENV`):** Exponential RC-curved Attack, Decay, Sustain (`%`), and Release (`0..2,500 ms` with fine `1 ms` stepping below `6 ms`) shaping primary blowing pressure $\Delta P$.
2. **Dedicated LFO Delay + ADSR (`PAGE_LFO 2/3`):** Pre-modulation Delay (`0..2,000 ms`) followed by its own exponential Attack, Decay, Sustain, and Release (`0..2,500 ms`).
3. **Morphable LFO Oscillator (`PAGE_LFO 1/3`):** `0.1..28.0 Hz` across `SINE`, `TRI`, `SAW`, `SQR`, and slewed sample-and-hold `RND`, with continuous fractional waveform crossfading (`eval_lfo_wave_morph()`).

### Dual Modulation Routing (`PAGE_LFO 3/3`)

- **Bus 1 (`LFO * ADSR -> LFO DEST`):** Scales the LFO waveform by the LFO ADSR envelope (plus MIDI Mod Wheel `CC1`) into any of **21 destinations**.
- **Bus 2 (`ADSR ENV -> ENV DEST`):** Routes the unipolar LFO ADSR envelope directly with bipolar depth (`ENV AMT` $\in [-100\%, +100\%]$) into any of the **same 21 destinations**—including **cross-modulating the LFO itself**!

| Category | Available Destinations (`MOD_DEST_NAMES`) | Acoustic / Synthesis Effect |
| :--- | :--- | :--- |
| **Excitation & Pitch** | `PRESSURE`, `VOICING`, `PITCH`, `JET CONV` | Natural diaphragm vibrato/tremolo, *meri/kari* labium pitch/timbre bends, pitch sweeps, convective jet-phase shifts |
| **Bore Geometry** | `OPENING`, `WINDOW`, `BORE D`, `WALL THK` | Dynamic tonehole wah/trills, cut-up morphing, cylindrical-to-globular chamber sweeps |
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
  - Per-step **Note**, **Velocity** (`0..127`), **Gate** (`6%..100%`), **Probability** (`12%..100%`), **Tie/Glide** (`T`), and **16 Acoustic Parameter Locks** across 12 physical targets (`OPENING`, `WINDOW`, `DAMPING`, `VOICING`, `DRIVE`, `WALL THK`, `MIC POS`, `TURBUL`, `VORTEX`, `BORE D`, `FORMANT`, `BODY MIX`) targetable to `1+2`, `PIPE 1`, or `PIPE 2`.
  - **Live Sound Preservation:** Fine-tuning `Pipe 1` or `Pipe 2` while the sequencer plays persists directly inside `AeroSettings.pipe[0..1]` (and `Scene A` / `Scene B` snapshots) across reboots; explicit `BTN_SAVE` also updates `user_pipe[v]` (`PRESET_USER`).

### Lossless Forward-Compatible Flash Migration (`aero_migrate.h`)

As Aerofmone evolved from a monophonic prototype (`ver = 4`) through 64-step groove (`v5`), SI physics (`v6`), shell formants (`v8`), true 2-voice duophony (`v10`), 18 presets (`v14`), LFO ADSR (`v16`), to the full dual mod matrix (`ver = 17`, `Scene ver = 4`), `fm1/firmware/src/aero_migrate.h` (`744` lines) preserves every historical binary struct layout and upgrades user settings and Scene A/B blobs in-place at boot without ever wiping user patches or sequences.

---

[← Physical Modeling & DSP](02-physical-modeling-dsp.md) · [Back to Index](README.md) · [Next: Isometric 3D UI & Hardware Ergonomics →](04-ui-and-interaction-design.md)
