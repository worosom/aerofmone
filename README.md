# Aerofmone

<p align="center">
  <img src="docs/images/splash.png" width="240" alt="Aerofmone Boot Splash" />
  <img src="docs/images/page-bore.png" width="240" alt="Aerofmone Isometric Bore Page" />
  <img src="docs/images/page-body.png" width="240" alt="Aerofmone Shell Formants Page" />
</p>

**Aerofmone** (`AeroFM-1`) is a true 2-voice duophonic physical-modeling aerophone synthesizer firmware for the **M-VAVE FM-1** (and **M-VAVE SMK-37 Pro / Elite / MKE-P37**), built on the [Dinghy](https://github.com/zvenson/dinghy) / [Felucca](https://github.com/hugelton/Felucca) / [SLOOP](https://github.com/isod89/sloop-fm1) bare-metal hardware platform (`GPL-3.0-only`).

## Features

- **SI 2-Port Physical Modeling Engine (`src/`):**
  - Uncheated Strouhal / Bickley shear-layer air-jet excitation with Kelvin-Helmholtz receptivity and edge-coupled turbulence.
  - `2x`-oversampled (`88.2 kHz`) Wave Digital Filter (WDF) 2-port bore waveguide (`Port 1` voicing window + `Port 2` tonehole/body opening) with Kirchhoff viscothermal boundary-layer losses and exact Newton-solved passive acoustic calibration (`aero_dsp_solver.c`, `aerofmone_dsp.c`).
  - Continuously spans closed globular Helmholtz vessels (ocarinas, gourd vessels), stopped quarter-wave pipes (panpipes, gemshorns), and open half-wave flutes (recorders, concert flutes, shakuhachis, tin whistles) with natural overblowing into higher registers.
  - **4-Mode TPT SVF Vibro-Acoustic Shell Formants:** 9 physical body materials (`RIGID`, `CLAY`, `CERAMIC`, `BAMBOO`, `BOXWOOD`, `GOURD`, `BRASS`, `SILVER`, `GLASS`) with thin-wall compliance and passive bore-wall yielding.
- **True 2-Voice Duophony (`DUO`, `LAYER`, `MONO`):**
  - Independent `Pipe 1` and `Pipe 2` patches, 18 presets (17 acoustic aerophone models + per-pipe `USER` slot), and live `[1+2]` / `[>1]` / `[>2]` editing.
- **Dual Modulation & Envelopes:**
  - Per-pipe Breath Pressure ADSR, LFO with Delay + dedicated LFO ADSR, waveform morphing (`SINE`, `TRI`, `SAW`, `SQR`, `RND`), and dual modulation routing across 21 physical, formant, pitch, and LFO self/cross-modulation destinations.
- **Arpeggiator & 2-Voice 128-Step Sequencer:**
  - Independent Lead (`Pipe 1`) and Bass (`Pipe 2`) tracks, per-step velocity/gate/probability/tie, 16 parameter locks, MIDI clock sync, USB Audio + USB/TRS MIDI, and `Scene A` / `Scene B` snapshot slots in SPI NOR Flash.
- **Real-Time Isometric 3D UI (`240x240`):**
  - Live 3D cutaway bore/windway/voicing visualizer, real-time sub-sample pitch detector (`Hz`), modal formant bars, ADSR/LFO scopes, and FM-1 Mirror support.

## Documentation

Detailed multi-page technical documentation covering the acoustic math, bare-metal platform, UI architecture, build/test infrastructure, and hardware engineering decisions lives in [`docs/`](docs/README.md):

- **[Documentation Overview & Index](docs/README.md)**
- **[01 — System Architecture & Bare-Metal Platform](docs/01-architecture-and-hardware.md)**
- **[02 — Physical Modeling & Acoustic DSP Engine](docs/02-physical-modeling-dsp.md)**
- **[03 — Duophonic Synthesis, Modulation & Sequencer](docs/03-synthesis-modulation-and-groove.md)**
- **[04 — Isometric 3D UI & Hardware Ergonomics](docs/04-ui-and-interaction-design.md)**
- **[05 — Build Pipeline, Simulator, Testing & Profiling](docs/05-build-testing-and-profiling.md)**
- **[06 — Design Decisions, Bugs Solved & Lessons Learned](docs/06-design-decisions-and-lessons.md)**

## Repository Layout

- `docs/` — Multi-page technical documentation and live `240x240` simulator UI screenshots.
- `src/` — Portable freestanding single-precision C physical-modeling DSP library (`aerofmone_dsp.h`, `aero_dsp_solver.c`, `aerofmone_dsp.c`).
- `fm1/firmware/` — Bare-metal `AC791N` (`pi32v2`) HAL, loader, USB/MIDI/LCD platform, and modular UI/synth/groove firmware (`fm1/firmware/src/aero_*.h`, `aerofmone.c`).
- `fm1/tools/` — Firmware builder (`build.py`), `.fwsc` packager (`fm1pkg_make.py`), and USB SysEx installer (`fm1_install.py`).
- `fm1/tests/` — Host simulator (`run_host.sh` — renders `.wav` audio and `.png` LCD screenshots on macOS/Linux) and automated OTA/loader/package tests (`run_tests.sh`).

## Building

1. Place or fetch the JieLi Linux `pi32v2` toolchain (`sh fm1/tools/get_toolchain.sh` or set `JIELI_TOOLCHAIN`, runs via Docker on macOS) and an `AC79NN_SDK_V1.2.1` checkout (`AC79_SDK`, default `./vendor/ac79`).
2. Build the installable `.fwsc` firmware package:
   ```sh
   ./build_fm1.sh
   ```
   Output package: `fm1/build/aerofmone.fwsc`.
3. Run the desktop host simulator (outputs `fm1/build/host/aerofmone.wav` and LCD screenshots):
   ```sh
   sh fm1/tests/run_host.sh
   ```

## License

Free software under the **GNU General Public License v3.0 only** (`GPL-3.0-only`). See [LICENSE](LICENSE) and [fm1/LICENSING.md](fm1/LICENSING.md) for full copyright and upstream platform credits.
