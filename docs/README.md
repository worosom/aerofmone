# Aerofmone Technical Documentation

<p align="center">
  <img src="images/splash.png" width="260" alt="Aerofmone Boot Splash" />
  <img src="images/page-bore.png" width="260" alt="Aerofmone Isometric Bore Page (Closed Vessel)" />
  <img src="images/page-bore-open.png" width="260" alt="Aerofmone Isometric Bore Page (Open Shakuhachi)" />
</p>

**Aerofmone** (`AeroFM-1`) is a bare-metal, true 2-voice duophonic physical-modeling aerophone synthesizer firmware for the **M-VAVE FM-1** (and **M-VAVE SMK-37 Pro / Elite / MKE-P37**). Built on the open-source [Dinghy](https://github.com/zvenson/dinghy) / [Felucca](https://github.com/hugelton/Felucca) / [SLOOP](https://github.com/isod89/sloop-fm1) hardware abstraction layer (`GPL-3.0-only`), it replaces the stock FM synthesizer with a real-time **SI (International System of Units) aero-acoustic simulation** running on the JieLi `AC791N` (`pi32v2` `r3` + single-precision hardware FPU `fprev1`).

Unlike lookup-table waveguides or pitch-locked oscillators, Aerofmone does **not** force oscillation at a target frequency. Sound emerges organically from the closed-loop physical interaction between:

1. A **Bernoulli / Strouhal air-jet shear layer** with unsteady windway dynamics and exit-slit viscosity convecting across a physical voicing window (`Port 1`), amplified by 2-pole Bickley Kelvin-Helmholtz wavenumber selectivity ($C^3$-continuous Bickley + turbulent-skirt splitter) with $\propto \sqrt{h/W}$ Verge dipole scaling, closed-cavity zero-DC jet self-centering, and Curle $\rho v_j^3/c$ dipole turbulence.
2. A **native `44.1 / 48 kHz` (`1x`, `-48 dB/oct` naturally band-limited) 4-section Kelly–Lochbaum tapered waveguide** terminated by passive **2-branch Foster WDF radiation networks** ($\propto \omega^2$ Rayleigh loss + high-$ka$ shortening), an upstream transverse headjoint cork cavity, a 3-port WDF shunt tonehole + downstream open-hole lattice stub (Benade tonehole cutoff $f_c$), 2-pole diffusive Kirchhoff viscothermal dispersion ($\sqrt{\omega}$), inter-port time-of-flight (TOF) stereo radiation, and Coltman breath temperature/humidity drift.
3. A **4-mode Topology-Preserving Transform (TPT) State-Variable Filter (SVF) vibro-acoustic shell bank** (`44.1 kHz`) modeling 9 physical wall materials (`RIGID`, `CLAY`, `CERAMIC`, `BAMBOO`, `BOXWOOD`, `GOURD`, `BRASS`, `SILVER`, `GLASS`), including both outer-wall acoustic radiation and SI area/mass-scaled inner bore-wall admittance.

Because the bore length $L$ is physically "carved" once for a note's reference geometry and never secretly re-tuned when live controls move, opening a hole (`OPENING`), changing bore conicity (`TAPER`), adjusting tonehole lattice geometry (`TONEHOLE`) or headjoint cork/lip embouchure (`EMBOUCH`), enlarging the cut-up (`WINDOW`), raising/lowering the labium (`VOICING`), warming the column (`WARMTH` / `AIR TEMP`), or overblowing (`PRESSURE`) shifts pitch, timbre, and harmonic registers **exactly as a physical instrument does**.

---

## Documentation Guide

This documentation is organized into six technical chapters covering how Aerofmone was architected, modeled, built, tested, and hardened on real hardware:

| Chapter | Scope & Key Topics |
| :--- | :--- |
| **[01 — System Architecture & Bare-Metal Platform](01-architecture-and-hardware.md)** | `AC791N` (`pi32v2` + `fprev1`) CPU/FPU architecture, SRAM/XIP memory map, `5,805 µs` `ALNK0` DMA audio budget, modular unity-TU layout, lock-free ISR concurrency, and SPI NOR Flash XIP safety. |
| **[02 — Physical Modeling & Acoustic DSP Engine](02-physical-modeling-dsp.md)** | Full mathematical derivation of the 4-section Kelly–Lochbaum waveguide & zero-`libm` unwrapped Secant root solver, passive 2-branch Foster WDF radiation, 3-port tonehole lattice ($f_c$), headjoint cork cavity, 2-pole Bickley K-H jet ($C^3$ Bickley splitter, Verge dipole, Curle $v_j^3$ noise), 2-pole Kirchhoff dispersion, stereo TOF, and 4-mode TPT SVF shell formants. |
| **[03 — Duophonic Synthesis, Modulation & Sequencer](03-synthesis-modulation-and-groove.md)** | True 2-voice allocation (`DUO`, `LAYER`, `MONO`), Strouhal auto-breath tracking & fingering-ratio physics, 18 calibrated presets (with conical/lattice/cork topologies), dual modulation matrix (24 destinations + LFO ADSR + LFO self-mod), 2-voice 128-step sequencer (15 P-lock targets), and Flash persistence. |
| **[04 — Isometric 3D UI & Hardware Ergonomics](04-ui-and-interaction-design.md)** | `240x240` RGB565 scanline rasterizer, dirty-signature partial SPI blitting, live 3D cutaway bore projection, longitudinal bore topology & room radiation scopes, modal/physics/ADSR/LFO scopes, non-linear encoder laws, panel gestures, and LED matrix feedback. |
| **[05 — Build Pipeline, Simulator, Testing & Profiling](05-build-testing-and-profiling.md)** | Cross-compilation (`pi32v2` Clang/Docker), static binary & MMIO boundary checks, `.fwsc` LZ4 packaging, bit-accurate desktop host simulator (`run_host.sh`), automated regression suite (`run_tests.sh`), second-difference (`d2`) click auditing, and real-hardware cycle profiling. |
| **[06 — Design Decisions, Bugs Solved & Lessons Learned](06-design-decisions-and-lessons.md)** | Engineering post-mortems and trade-offs: unlocking the `fprev1` hardware FPU, fixing silent low registers & overblowing, eliminating `fdlibm` solver spikes, bridging the `1.7x` emulator-to-silicon gap with native `44.1 kHz` $C^3$-smooth physics, curing octave-jump ringing, and eliminating NOR Flash XIP audio clicks. |

---

## High-Level Signal & Control Architecture

```mermaid
flowchart TB
    subgraph HW["Hardware & Host Inputs (Core 0 Main Loop)"]
        KEYS["27 Capacitive Keys / SMK-37 Keybed"]
        ENC["7 Endless Encoders + 14 Panel Buttons"]
        MIDI["USB-MIDI + 31.25 kbaud TRS UART MIDI"]
    end

    subgraph CTRL["64-Frame Control Scheduler (689 Hz inside ALNK0 ISR)"]
        GRV["Arpeggiator + 2-Voice 128-Step Sequencer + 16 P-Locks"]
        ALLOC["Duophonic Voice Allocator (DUO / LAYER / MONO)"]
        MOD["Breath ADSR + LFO Delay/ADSR + 24-Dest Dual Mod Matrix"]
        SOLVE["Zero-libm Hardware-FPU 4-Section + Tonehole/Cork Secant Solver"]
    end

    subgraph DSP["Dual-Pipe Native 44.1 kHz SI Physical Model (src/)"]
        BORE1X["Bore Loop (44.1 kHz): Windway + C3 Bickley Jet + 4-Sec Bore + Foster/Stub/Cork WDF"]
        SHELL["Post-Stage (44.1 kHz): Sub-Sample Pitch Det + Stereo TOF + 4-Mode Shell SVF"]
    end

    subgraph OUT["Outputs & Persistence"]
        DAC["Stereo Limiter -> 24-bit ALNK0 I2S Codec + 16-bit USB Audio (UAC)"]
        LCD["240x240 ST7789 SPI LCD + 100 us TIMER5 LED Matrix + FM-1 Mirror"]
        FLASH["Silent-Only Wear-Leveled SPI NOR Flash + Scene A/B + SysEx Backup"]
    end

    KEYS --> ALLOC
    ENC --> MOD
    MIDI --> GRV
    GRV --> ALLOC
    ALLOC --> MOD
    MOD --> SOLVE
    SOLVE --> BORE1X
    BORE1X --> SHELL
    SHELL --> DAC
    SHELL -. "Lock-Free Telemetry" .-> LCD
    ENC -. "Idle >1.5s Silence" .-> FLASH
```

---

## Visual Tour of Firmware Pages

<p align="center">
  <img src="images/page-body.png" width="260" alt="EDIT 2/3: 4-Mode Shell Formants" />
  <img src="images/page-env.png" width="260" alt="ENV: Dual-Playhead Pressure ADSR" />
  <img src="images/page-lfo.png" width="260" alt="LFO: Envelope-Shaped Vibrato Scope" />
</p>
<p align="center">
  <img src="images/page-mod-matrix.png" width="260" alt="LFO 3/3: Dual Modulation Matrix" />
  <img src="images/page-phys.png" width="260" alt="FX 1/3: Bickley Jet Dipole & SI Telemetry" />
  <img src="images/page-phys-bore.png" width="260" alt="EDIT 1/3: Bore Topology, Cork & Tonehole Cutoff" />
</p>
<p align="center">
  <img src="images/page-fx-room.png" width="260" alt="FX 3/3: Room Radiation, Stereo TOF & Breath Warmth" />
  <img src="images/page-seq.png" width="260" alt="SEQ: 2-Voice 128-Step Sequencer" />
</p>

---

## Quick Reference: Key Build & Verification Metrics

| Metric | Measured Value | Budget / Limit |
| :--- | :--- | :--- |
| **Audio Sample Rate (`AERO_OS = 1`)** | `44.1 kHz` (`48 kHz` UAC) native `1x` | Stereo `256`-frame DMA half-buffer (`5,805 µs`) |
| **Active 2-Voice Duophonic ISR Load** | `~3,500 – 4,500 µs` (`5,450 / 5,550 µs` DMA guard) | `< 5,805 µs` (`100%` hard deadline) |
| **Single-Voice Active ISR Load** | `~1,050 – 1,250 µs` (`~610` `pi32v2` insns/frame) | `< 5,805 µs` |
| **Control-Rate `compute_targets` Solve** | `~7 – 15 µs` (`~1,200` dynamic FPU insns, `0` `libm`) | Throttled to note/knob edges or `344.5 Hz` |
| **XIP Firmware Binary (`aerofmone.bin`)** | `155,788 B` (`26.8%`) | `581,564 B` (`0x8DFBC` FM-1 slot) |
| **Core SRAM (`.data + .bss`)** | `38,880 B` (`39.6%`) | `98,304 B` (`96 KiB`) |
| **DSP Voice Pool SRAM (`.pool`)** | `80,704 B` (`23.5%`, `2 × AeroVoice = 22.6 KiB`) | `344,064 B` (`336 KiB`) |
| **Flash-Safe RAM Code (`.ram_text`)** | `916` instructions (`0` calls) | Zero XIP calls allowed |
| **Installable Package (`aerofmone.fwsc`)** | `612,239 B` (`FM-1_960`) | USB SysEx OTA & WebMIDI compatible |
