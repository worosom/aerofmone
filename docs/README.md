# Aerofmone Technical Documentation

<p align="center">
  <img src="images/splash.png" width="260" alt="Aerofmone Boot Splash" />
  <img src="images/page-bore.png" width="260" alt="Aerofmone Isometric Bore Page (Closed Vessel)" />
  <img src="images/page-bore-open.png" width="260" alt="Aerofmone Isometric Bore Page (Open Shakuhachi)" />
</p>

**Aerofmone** (`AeroFM-1`) is a bare-metal, true 2-voice duophonic physical-modeling aerophone synthesizer firmware for the **M-VAVE FM-1** (and **M-VAVE SMK-37 Pro / Elite / MKE-P37**). Built on the open-source [Dinghy](https://github.com/zvenson/dinghy) / [Felucca](https://github.com/hugelton/Felucca) / [SLOOP](https://github.com/isod89/sloop-fm1) hardware abstraction layer (`GPL-3.0-only`), it replaces the stock FM synthesizer with a real-time **SI (International System of Units) aero-acoustic simulation** running on the JieLi `AC791N` (`pi32v2` `r3` + single-precision hardware FPU `fprev1`).

Unlike lookup-table waveguides or pitch-locked oscillators, Aerofmone does **not** force oscillation at a target frequency. Sound emerges organically from the closed-loop physical interaction between:

1. A **Bernoulli / Strouhal air-jet shear layer** convecting across a physical voicing window (`Port 1`), amplified by Kelvin-Helmholtz instability and split across an asymmetric labium edge with Reynolds-scaled turbulence.
2. A **`2x`-oversampled (`88.2 kHz`) 2-port bore waveguide** terminated by pre-warped nonlinear Wave Digital Filter (WDF) ports at both the voicing window (`Port 1`, $x = 0$) and the body/tonehole opening (`Port 2`, $x = L$), with symmetric Kirchhoff viscothermal boundary-layer losses.
3. A **4-mode Topology-Preserving Transform (TPT) State-Variable Filter (SVF) vibro-acoustic shell bank** (`44.1 kHz`) modeling 9 physical wall materials (`RIGID`, `CLAY`, `CERAMIC`, `BAMBOO`, `BOXWOOD`, `GOURD`, `BRASS`, `SILVER`, `GLASS`), including both outer-wall acoustic radiation and passive inner bore-wall yielding.

Because the bore length $L$ is physically "carved" once for a note's reference geometry and never secretly re-tuned when live controls move, opening a hole (`OPENING`), enlarging the cut-up (`WINDOW`), raising/lowering the labium (`VOICING`), warming the gas (`AIR TEMP`), or overblowing (`PRESSURE`) shifts pitch, timbre, and harmonic registers **exactly as a physical instrument does**.

---

## Documentation Guide

This documentation is organized into six technical chapters covering how Aerofmone was architected, modeled, built, tested, and hardened on real hardware:

| Chapter | Scope & Key Topics |
| :--- | :--- |
| **[01 — System Architecture & Bare-Metal Platform](01-architecture-and-hardware.md)** | `AC791N` (`pi32v2` + `fprev1`) CPU/FPU architecture, SRAM/XIP memory map, `5,805 µs` `ALNK0` DMA audio budget, modular unity-TU layout, lock-free ISR concurrency, and SPI NOR Flash XIP safety. |
| **[02 — Physical Modeling & Acoustic DSP Engine](02-physical-modeling-dsp.md)** | Full mathematical derivation of the 2-port continuity equation, Newton-Raphson passive calibration, `88.2 kHz` nonlinear WDF port solvers, Bickley jet dipole, octave-jump Hermite tap crossfader, sub-sample pitch detector, and 4-mode TPT SVF shell formants. |
| **[03 — Duophonic Synthesis, Modulation & Sequencer](03-synthesis-modulation-and-groove.md)** | True 2-voice allocation (`DUO`, `LAYER`, `MONO`), Strouhal auto-breath tracking & fingering-ratio physics, 18 calibrated presets, dual modulation matrix (21 destinations + LFO ADSR + LFO self-mod), 2-voice 128-step sequencer, and versioned Flash migration (`v4` $\to$ `v17`). |
| **[04 — Isometric 3D UI & Hardware Ergonomics](04-ui-and-interaction-design.md)** | `240x240` RGB565 scanline rasterizer, dirty-signature partial SPI blitting, live 3D cutaway bore projection, modal/physics/ADSR/LFO scopes, non-linear encoder laws, panel gestures, and LED matrix feedback. |
| **[05 — Build Pipeline, Simulator, Testing & Profiling](05-build-testing-and-profiling.md)** | Cross-compilation (`pi32v2` Clang/Docker), static binary & MMIO boundary checks, `.fwsc` LZ4 packaging, bit-accurate desktop host simulator (`run_host.sh`), automated regression suite (`run_tests.sh`), second-difference (`d2`) click auditing, and cycle profiling. |
| **[06 — Design Decisions, Bugs Solved & Lessons Learned](06-design-decisions-and-lessons.md)** | Engineering post-mortems and trade-offs: unlocking the `fprev1` hardware FPU, fixing silent low registers & overblowing, reclaiming 50% ISR CPU to enable duophony, curing octave-jump ringing, eliminating NOR Flash XIP audio clicks, and `-Os` USB-MIDI stability. |

---

## High-Level Signal & Control Architecture

```mermaid
flowchart TB
    subgraph HW["Hardware & Host Inputs (Core 0 Main Loop)"]
        KEYS["27 Capacitive Keys / SMK-37 Keybed"]
        ENC["7 Endless Encoders + 14 Panel Buttons"]
        MIDI["USB-MIDI + 31.25 kbaud TRS UART MIDI"]
    end

    subgraph CTRL["32-Frame Control Scheduler (1,378 Hz inside ALNK0 ISR)"]
        GRV["Arpeggiator + 2-Voice 128-Step Sequencer + 16 P-Locks"]
        ALLOC["Duophonic Voice Allocator (DUO / LAYER / MONO)"]
        MOD["Breath ADSR + LFO Delay/ADSR + 21-Dest Dual Mod Matrix"]
        SOLVE["Exact 2-Port Newton-Raphson Acoustic Target Solver"]
    end

    subgraph DSP["Dual-Pipe SI Physical Model (src/)"]
        OS2X["2x Oversampled Loop (88.2 kHz): Jet + Kirchhoff + Port 1/2 WDF"]
        SHELL["1x Post-Stage (44.1 kHz): 11-Tap Kaiser FIR + Pitch Det + 4-Mode Shell SVF"]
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
    SOLVE --> OS2X
    OS2X --> SHELL
    SHELL --> DAC
    SHELL -. "Lock-Free Telemetry" .-> LCD
    ENC -. "Idle >1.5s Silence" .-> FLASH
```

---

## Visual Tour of Firmware Pages

<p align="center">
  <img src="images/page-body.png" width="260" alt="BODY: 4-Mode Shell Formants" />
  <img src="images/page-env.png" width="260" alt="ENV: Dual-Playhead Pressure ADSR" />
  <img src="images/page-lfo.png" width="260" alt="LFO: Envelope-Shaped Vibrato Scope" />
</p>
<p align="center">
  <img src="images/page-mod-matrix.png" width="260" alt="LFO 3/3: Dual Modulation Matrix" />
  <img src="images/page-phys.png" width="260" alt="PHYS: Bickley Jet Dipole & SI Telemetry" />
  <img src="images/page-seq.png" width="260" alt="SEQ: 2-Voice 128-Step Sequencer" />
</p>

---

## Quick Reference: Key Build & Verification Metrics

| Metric | Measured Value | Budget / Limit |
| :--- | :--- | :--- |
| **Audio Sample Rate (`1x` / `2x` WDF)** | `44.1 kHz` / `88.2 kHz` | Stereo `256`-frame DMA half-buffer (`5,805 µs`) |
| **Active 2-Voice Duophonic ISR Load** | `~2,600 – 2,900 µs` (`~45–50%`) | `< 5,805 µs` (`100%` hard deadline) |
| **Single-Voice Active ISR Load** | `~1,350 – 1,500 µs` (`~25%`) | `< 5,805 µs` |
| **Control-Rate `compute_targets` Solve** | `~65 – 100 µs` (`~10.5k` insns) | Throttled to note/knob edges or `344.5 Hz` |
| **XIP Firmware Binary (`aerofmone.bin`)** | `146,368 B` (`25.2%`) | `581,564 B` (`0x8DFBC` FM-1 slot) |
| **Core SRAM (`.data + .bss`)** | `38,944 B` (`39.6%`) | `98,304 B` (`96 KiB`) |
| **DSP Voice Pool SRAM (`.pool`)** | `91,944 B` (`26.7%`) | `344,064 B` (`336 KiB`) |
| **Flash-Safe RAM Code (`.ram_text`)** | `916` instructions (`0` calls) | Zero XIP calls allowed |
| **Installable Package (`aerofmone.fwsc`)** | `612,239 B` (`FM-1_960`) | USB SysEx OTA & WebMIDI compatible |
