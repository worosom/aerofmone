# 04 — Isometric 3D UI & Hardware Ergonomics

[← Duophonic Synthesis, Modulation & Sequencer](03-synthesis-modulation-and-groove.md) · [Back to Index](README.md) · [Next: Build Pipeline, Simulator, Testing & Profiling →](05-build-testing-and-profiling.md)

---

## 1. Visual Design Goals on a `240x240` Bare-Metal Display

Physical-modeling parameters can easily feel opaque if presented as raw abstract numbers. Early prototypes suffered from three usability issues:
1. A flat 2D box diagram did not communicate how an aerophone's **windway**, **voicing window/labium**, **bore volume**, and **far-end opening** relate physically.
2. An oversized note readout consumed half the screen, crowding out acoustic telemetry and forcing cryptic 2-letter parameter abbreviations.
3. With two independent pipes (`Pipe 1` and `Pipe 2`), players needed continuous visibility into **both** voices' notes, target pitches (`Hz`), real measured oscillation frequencies (`Hz`), blowing pressures (`Pa`), and Strouhal drive multipliers—regardless of which page was open.

Aerofmone partitions the `240x240` ST7789 IPS screen into **four vertically stacked, independently hashed bands** (`fm1/firmware/src/aerofmone.c:243-385`):

| Screen Band (`y` px) | Height | Function | Dirty-Hash Signature |
| :--- | :---: | :--- | :--- |
| **1. Top Status Bar** (`0..13`) | `14 px` | Active pipe focus & presets (`1:OCA 2:VES`), page/transport badge, octave/bank, MIDI ch / BPM, unsaved dot | `app->hdr_sig` |
| **2. Interactive Canvas** (`14..127`) | `114 px` | Live 3D isometric cutaway bore, 4-mode shell spectrum, ADSR/LFO scopes, Bickley jet curve, or 16-step grid | `20 fps` live scope or `app->seq_cv_sig` |
| **3. Stacked Telemetry Strip** (`128..148`) | `21 px` | Always-stacked `Pipe 1` & `Pipe 2` note, `meas / target Hz`, live `Pa`, `drive x` (or step/lock inspector + toast notices) | `app->note_sig` |
| **4. 4-Knob Cell Bar** (`149..239`) | `91 px` | `2x2` high-contrast parameter cards (`K1`–`K4`) color-coded by subpage (`CYAN`, `AMBER`, `GREEN`) | `app->knob_sig` |

### Strip-Buffered Software Rasterizer & `LCD_IDLE` Cooperative MIDI

A full `240x240` RGB565 frame is **`115,200 B`** (`57.6 KiB` per half-screen). Allocating a full framebuffer in `.bss` would waste precious SRAM, and redrawing unchanged bands every frame over SPI would starve the main loop.

Instead, `gfx.c` + `aero_ui_bore.h` render into a shared **`240x120` (`57,600 B`) scanline canvas** (`CV_MAX` in `.pool`):
- Unchanged bands (`hdr_sig`, `note_sig`, `knob_sig`, `seq_cv_sig` via 32-bit Golden-Ratio/Murmur mixing primes) skip rendering and SPI transfers completely (`0 B` sent).
- During DMA strip transfers to the ST7789 controller, `lcd.c` invokes `LCD_IDLE` (`app_idle()` in `aero_synth.h:975-980`), continuously polling USB/TRS MIDI IN and draining the SPSC MIDI-out ring so UI redraws never add MIDI jitter.
- With `LCD_MIRROR = 1`, dirty strips also stream out over USB for real-time desktop screen mirroring (`fm1/firmware/src/screen_mirror/`).

---

## 2. Live Isometric 3D Cutaway Bore Visualizer (`PAGE_BORE`)

<p align="center">
  <img src="images/page-bore.png" width="320" alt="Closed Globular Vessel Cutaway" />
  <img src="images/page-bore-open.png" width="320" alt="Open Cylindrical Shakuhachi Cutaway" />
</p>

Implemented in `fm1/firmware/src/aero_ui_bore.h`, `draw_bore_canvas()` projects a true 3D cutaway model through the isometric projection:

$$x_{\text{px}} = 34 + \lfloor 0.92\,x - 0.44\,y \rfloor, \qquad y_{\text{px}} = 70 + \lfloor -0.14\,x - 0.28\,y - z \rfloor$$

using a custom integer scanline triangle/quad rasterizer (`cv_fill_tri`, `cv_fill_quad`). Every dimension on screen responds in real time to the solved SI geometry (`AeroTelemetry` + `AeroParams`):

- **Windway Block & Flue Exit (`WINDWAY`):** Scales flue channel thickness with `flue_scale` and animates an incoming cyan breath arrow when blowing pressure rises.
- **Voicing Window & Beveled Labium Wedge (`VOICING`):** Window cut-up gap widens physically with `window_mm` (`3..12 mm`), while the beveled labium wedge shifts vertically with `labium_offset` (`[-2.50, +2.50]`).
- **Live Jet Deflection & Split Trajectory:** Draws the green/amber air-jet sheet shooting across the window and deflecting above/into the bore according to live `tel->eta_disp`, with orange turbulence vectors at the labium edge.
- **Bore Chamber (`VOLUME`), Taper, Cork & Tonehole:** Length scales with carved `cav_len_mm`, cross-section scales with `bore_diam_mm` and `bore_taper` (visibly tapering closed conical `GEMSHORN` horns, inverse-conical `RECORDER` bores, flared `SHAKU` bells, and narrow-necked `BOTTLE` chambers), transverse flutes slide in an internal brown **headjoint cork plug** (`embouchure > 0.60`), and open-hole woodwinds smoothly widen a **roof tonehole** upstream of the foot (`hole_lattice > 0.04`).
- **Far-End Port 2 (`CLOSED` vs. `OPENING`):** Renders a solid end-wall when `aperture_ratio == 0`, progressively opening the right-hand bore aperture with radiating acoustic wave arcs as `K1 OPENING` turns up toward `1.00`.
- **Both Pipes at Once:** With `[1+2]` selected (and not in `MONO`), the other pipe's vessel is drawn first, faded halfway to the background and set back up and to the right, and the focused pipe's cutaway over it with the callouts (`bore_draw_vessel`, `bore_fade_canvas`). Readouts and knobs stay those of the focused pipe.
- **Plain-English Acoustic Readouts:** Below the 3D model, three clear readouts replace earlier cryptic labels: **`BORE L*D`** (`mm`), **`STROUHAL`** (`0.11 SWEET` in green around the jet-drive operating point, bands scaled with `AERO_ST_NOM`, shifting to amber `UNDER`/`OVER` when underblown or overblowing), and **`JET SPEED`** (`m/s`).

---

## 3. Real-Time Scopes Across Synthesis, Physics & Groove Pages

<p align="center">
  <img src="images/page-phys-bore.png" width="230" alt="Bore Topology Cross-Section Scope (EDIT 1/3)" />
  <img src="images/page-body.png" width="230" alt="Shell Formants Scope (EDIT 2/3)" />
  <img src="images/page-phys.png" width="230" alt="Jet Dipole Physics Scope (FX 1/3)" />
  <img src="images/page-fx-room.png" width="230" alt="Room Radiation & Thermal Scope (FX 3/3)" />
</p>

Pressing any mode button (`EDIT`, `ENV`, `LFO`, `FX`, `ARP`, `SEQ`, `GLO`) jumps to that mode; **pressing the active mode button again cycles its subpages** (color-coded `CYAN` $\to$ `AMBER` $\to$ `GREEN` in the knob bar so you always know which layer `K1`–`K4` control):

| Panel Button | Page (`PG`) | Subpages & Live Scope Visualization | `K1` / `K2` / `K3` / `K4` Controls |
| :--- | :--- | :--- | :--- |
| **`HOME`** | **`BORE`** | 3D isometric cutaway aerophone + Strouhal/Jet telemetry | `OPENING` · `WINDOW` · `BORE DIAM` · `VOICING` |
| **`EDIT`** | **`EDIT`** (`1/3`) | Anchored double-walled longitudinal `BORE TOPOLOGY` cross-section (continuous fipple $\to$ rim $\to$ cork + embouchure chimney, Hermite bottle neck, 4-section taper, 3-hole lattice & standing-wave glow) + `CUTOFF`, `CORK L`, `BORE L`, `HEAD D`, `FOOT D` | `TAPER` · `TONEHOLE` · `EMBOUCH` · `WALL THK` |
| **`EDIT`** | **`EDIT`** (`2/3`) | 6-octave (`125 Hz..8 kHz`) 4-mode `SHELL FORMANTS` curve + live `F1..F4` excitation bars + dual voice `Hz` cursors + SI material table | `MATERIAL` · `FORMANT` · `RING / Q` · `BODY MIX` |
| **`EDIT`** | **`EDIT`** (`3/3`) | Same live 4-mode shell spectrum & dual voice pitch cursors (green accent) | `MODE` (`DUO/LAYER/MONO`) · `ARTICUL` · `TUNE SEMI` · `FINE TUNE` |
| **`ENV`** | **`ENV`** | Exponential ADSR pressure curve (`PK Pa`, `SUS Pa`) with live dual-voice (`Pipe 1` green, `Pipe 2` cyan) playheads | `ATTACK` · `DECAY` · `SUSTAIN` · `RELEASE` |
| **`LFO`** | **`LFO`** (`1/3`) | Envelope-shaped LFO waveform preview (including smooth sub-`5 ms` delay/attack curves without jumping to zero) + live playhead | `RATE` · `DEPTH` · `SHAPE` · `DELAY` |
| **`LFO`** | **`LFO`** (`2/3`) | LFO Delay + ADSR envelope curve & live stage playhead | `LFO ATK` · `LFO DEC` · `LFO SUS` · `LFO REL` |
| **`LFO`** | **`LFO`** (`3/3`) | Dual Modulation Matrix (`LFO*ADSR` & `ADSR ENV`) with live bipolar/unipolar deflection bars | `LFO DEST` · `LFO DEPTH` · `ENV DEST` · `ENV AMT` |
| **`FX`** | **`FX`** (`1/3`) | $C^3$ Bickley jet dipole S-curve with live operating-point dot (`eta_disp`) + `JET LAG`, `FLUE H`, `IMP Z0`, `SOUND C`, `JET RE` | `TURBULENCE` · `FLUE SLIT` · `VORTEX` · `KH GAIN` |
| **`FX`** | **`FX`** (`2/3`) | Same live jet dipole & SI acoustics panel (amber accent) | `DAMPING` · `JET CONV` · `GAS DENS` · `AIR TEMP` |
| **`FX`** | **`FX`** (`3/3`) | Top-down `ROOM RADIATION` stage scope (mouth & foot port wavefronts, continuous near/room mic position, `0..150%` stereo spread) + `MIC POS`, `TOF LAG`, `CAV DC`, `BORE T`, `SOUND C` | `MIC POS` · `STEREO` · `WARMTH` · `RESET FX` |
| **`ARP`** | **`ARP`** (`1/2..2/2`) | Live held-chord note pillars, step order, gate bar & clock lock | `1/2`: `RATE` · `DIRECTION` · `RANGE` · `GATE`<br>`2/2`: `SWING` · `HOLD` · `BPM` · `CLOCK` |
| **`SEQ`** | **`SEQ`** (`1/5..5/5`) | `4x4` 16-step bank view (`B1..B8`) showing stacked `Pipe 1` (green) & `Pipe 2` (cyan) notes, ties `T`, P-lock badges, and playhead | `1/5`: `STEP/PLAY` · `NOTE` · `LENGTH` · `BPM`<br>`2/5`: `VEL` · `GATE` · `PROB` · `TIE`<br>`3/5`: `SWING` · `CLICK` · `COUNT IN` · `LEN`<br>`4/5`: Acoustic P-Lock editor · `5/5`: Sync / MIDI Out |
| **`GLO`** | **`GLO 1` / `2`** | Bore cutaway + live **`ISR CPU` (`us`)** hardware profiling readout | `1/2`: `MIDI CH` · `BREATH` · `VIBRATO` · `ISR CPU`<br>`2/2`: `VEL SENS` · `EDIT PIPE` · `COPY PIPE` · `ISR CPU` |

---

## 4. Non-Linear Encoder Laws & Tactile Panel Ergonomics

Endless 24-detent rotary encoders feel sluggish on wide ranges (`0..2,500 ms` or `0.00..24.00x`) yet too coarse near critical acoustic sweet spots (`OPENING` `0.000..0.030` on an ocarina, or `0..6 ms` percussive envelope attacks). Aerofmone uses **symmetric, reversible piecewise-linear encoder laws** (`fm1/firmware/src/aero_types.h:384-526`) guaranteed to hit identical values turning clockwise and counter-clockwise:

- **`step_aperture` (`OPENING`):** `0.002` steps in `[0.000, 0.030]` (fine vessel tuning), `0.005` in `(0.030, 0.150]`, and `0.020` in `(0.150, 1.000]` (open flutes).
- **`step_voicing` (`VOICING`):** `0.02` steps inside `[-0.40, +0.40]` (sweet-spot labium centering), `0.05` up to `±1.20`, and `0.10` out to `±2.50` (extreme wind-skim effects).
- **`step_drive_scale` (`ALGORITHM`):** `0.01x` whisper steps below `0.20x`, `0.05x` through normal `0.60..2.00x` playing, and `0.25x` / `1.00x` above `2.00x` for rapid harmonic overblowing sweeps up to `24.00x`.
- **`step_zero_env_ms` (`ADSR` & `DELAY`):** `1 ms` single-millisecond precision in `0..6 ms`, scaling smoothly through `2`, `5`, `15`, and `50 ms` steps up to `2,500 ms`—paired with continuous fractional pixel mapping in `aero_ui_mod.h` so turning `DELAY` or `ATTACK` below `5 ms` never causes the envelope drawing to jump abruptly to zero.

### Top-Panel Encoders, Shortcuts & Dual-Layer Key LEDs

- **`PRESETS` Encoder:** Selects presets (`OCARINA..USER`) on synth pages; in `SEQ` step-edit mode, steps the selected step's note pitch chromatically without leaving the grid.
- **`SELECT` Encoder:** Moves step cursor (`SEQ`) or cycles focus/pages smoothly.
- **`ALGORITHM` Encoder:** Always-accessible physical breath drive (`drive_scale`) on synth pages; on `SEQ`, jumps directly across 16-step banks (`B1..B8`).
- **Multi-Button Combos (`aero_input_btns.h`):**
  - `SEL` tap: Toggle drone latch (`HOLD`) on `BORE`, or cycle `[1+2] -> [>1] -> [>2]` pipe target on multi-pipe/SEQ pages.
  - `HOME + PLAY`: Immediate panic + stop + rewind to `BORE`.
  - `HOME + SEQ`: Live Tap Tempo (`TAP AGAIN: HOME+SEQ` $\to$ `TAP TEMPO APPLIED`).
  - `SAVE` + `A/B` scene gestures: Save current patch to `USER` + Flash, or store/recall full 2-pipe + 128-step snapshots in `Scene A` / `Scene B`.
- **Dual-Brightness Keybed LEDs (`aerofmone.c:133-187, 405-410`):** A `1/24`-duty dim glow highlights octave/fourth landmarks (`F3`, `C4`, `F4`, `C5`, `F5`), while full brightness tracks active `Pipe 1` + `Pipe 2` sounding pitches—or transforms the 16 white keys into a live TR-style 16-step sequencer toggle bar when `PAGE_SEQ` is open!

---

[← Duophonic Synthesis, Modulation & Sequencer](03-synthesis-modulation-and-groove.md) · [Back to Index](README.md) · [Next: Build Pipeline, Simulator, Testing & Profiling →](05-build-testing-and-profiling.md)
