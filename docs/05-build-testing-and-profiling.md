# 05 — Build Pipeline, Simulator, Testing & Profiling

[← Isometric 3D UI & Hardware Ergonomics](04-ui-and-interaction-design.md) · [Back to Index](README.md) · [Next: Design Decisions, Bugs Solved & Lessons Learned →](06-design-decisions-and-lessons.md)

---

## 1. Cross-Compilation & `.fwsc` Firmware Packaging Pipeline

Aerofmone builds reproducibly on both **Linux (`x86_64`)** and **macOS (`arm64` / `x86_64` via Docker)** through `./build_fm1.sh` $\to$ `fm1/tools/build.py`:

```mermaid
flowchart LR
    subgraph COMP["1. Parallel pi32v2 Compilation"]
        ASM["crt0.S + fm1_vec.S + fm1_isr.S"]
        APP["aerofmone.c (Unity TU, -Os -mcpu=r3 -mfprev1)"]
        DSP["aero_dsp_solver.c + aerofmone_dsp.c (-Os -mcpu=r3 -mfprev1)"]
        LDR["loader.c + crt0_ldr.S (100% RAM @ 0x01C0A800)"]
    end

    subgraph LINK["2. Link & Static Safety Gate (build.py)"]
        ELF["aerofmone.elf + r3/libm.a + libcompiler-rt.a"]
        CHK["check() + mmio_check()\n• _start == 0x02000120\n• .ram_text == 0 calls\n• 0 ROM refs (0xFFC0..)\n• hal/-only MMIO\n• Size/SRAM budgets"]
    end

    subgraph PKG["3. LZ4 Bootloader & .fwsc Container"]
        BIN["aerofmone.bin (155,788 B)"]
        OTA["ota.bin (4 KiB LZ4 blocks + CRC16 JLFS headers)"]
        FWSC["aerofmone.fwsc (612,239 B, identity FM-1_960)"]
    end

    ASM --> ELF
    APP --> ELF
    DSP --> ELF
    ELF --> CHK --> BIN
    LDR --> OTA
    BIN --> FWSC
    OTA --> FWSC
```

### Static Build-Time Hardware Safety Gates (`fm1/tools/build.py:229-305`)

Before `build.py` emits a `.fwsc` package, it disassembles `aerofmone.elf` (`build/aerofmone.dis`) and scans every source file and instruction against five fatal `AC791N` hardware hazards:

1. **SPL Entry Stub Verification:** Confirms `_start` is linked at `0x02000120` and starts with machine word `04 81 80 00` (`goto +4; rts`), which the factory Second-Stage Program Loader (SPL) requires before jumping into XIP Flash.
2. **`.ram_text` Zero-Call Invariant:** Disassembles `.ram_text` (`916` instructions) and fails the build if *any* `call` mnemonic appears, guaranteeing SPI NOR Flash erase/program routines never branch into suspended XIP memory.
3. **Mask-ROM Constant Hazard Scanner (`0xFFC00000..0xFFCFFFFF`):** Scans every instruction in `aerofmone.dis` for immediate constants or targets landing in the chip's internal ROM window (even arithmetic constants like `-32767 << 7 = 0xFFC00080` can confuse debugger/fault tooling or unintended pointer loads).
4. **Strict `hal/` MMIO & Inline-Assembly Firewall (`mmio_check()`):** Strips comments from every file in `fm1/firmware/src/` and `fm1/firmware/loader/` and verifies zero raw SFR hex addresses (`0x10000..0x13FFF`, `0x40000..`, `0x50000..`, `0x1EE0000..`), zero `volatile` pointer casts, zero HAL register macros, and zero inline assembly (except the zero-instruction compiler barrier `__asm__ volatile("" ::: "memory")`).
5. **SDK & Flash Budget Verification:** SHA-256-verifies reference SDK blobs (`uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` from `AC79NN_SDK_V1.2.1`) and enforces app slot (`581,564 B` on FM-1; `619,520 B` on SMK-37) and SRAM (`98,304 B` `.data+.bss`; `344,064 B` `.pool`) limits.

### Multi-Board & CI Release Builds (`.github/workflows/release.yml`)

```sh
# Standard FM-1 build (-> fm1/build/aerofmone.fwsc, identity FM-1_960)
./build_fm1.sh

# SMK-37 Pro, Elite, and MKE-P37 builds
BOARD=smk37 ./build_fm1.sh
BOARD=smk37 MODEL=elite ./build_fm1.sh
BOARD=smk37 MODEL=mke ./build_fm1.sh

# Versioned release build (-> fm1/build/aerofmone-1.0.fwsc, identity FM-1_960 / FM-1_99Y)
./build_fm1.sh --release 1.0

# Flash over USB MIDI SysEx (auto-detects "Aerofmone", "Aerofmone OTA", or stock FM-1)
python3 fm1/tools/fm1_install.py fm1/build/aerofmone.fwsc
```

On every `v*` Git tag push, `.github/workflows/release.yml` fetches the JieLi toolchain and SDK inside Ubuntu CI, builds all four board variants (`FM-1`, `SMK-37 Pro`, `SMK-37 Elite`, `MKE-P37`), runs the full `run_tests.sh` suite, generates GitHub build provenance attestations, and publishes the `.fwsc` artifacts to GitHub Releases.

---

## 2. Bit-Accurate Desktop Host Simulator (`fm1/tests/host.c`)

One of the highest-leverage engineering tools in the repository is the **native desktop hardware simulator** (`sh fm1/tests/run_host.sh [script.txt]`).

When compiled with `-DDINGHY_HOST`, `platform.c` swaps out `fm1_*.h` hardware drivers for `fm1/tests/host.c` while compiling **100% of `aerofmone.c`, `aero_*.h`, `aero_dsp_solver.c`, and `aerofmone_dsp.c` unchanged** with the host C compiler (`cc -O2`):

- **Exact `44.1 kHz` `256`-Frame Audio Callback:** Steps `fm1_ms` deterministically alongside `app_audio()`, writing the exact 16-bit stereo USB Audio stream to `fm1/build/host/aerofmone.wav`.
- **Exact `240x240` RGB565 ST7789 Framebuffer:** Captures byte-swapped SPI LCD blits (`lcd_blit` / `lcd_fill`) into `fb[240 * 240]`, exporting crisp `480x480` nearest-neighbor `.png` screenshots at any timestamp via `T shot` (or `FPS`-locked `.ppm` video frames for `ffmpeg`).
- **RAM-Backed Flash Sectors:** Simulates `store.h`'s exact `4 KiB` sector limits (`settings`, `NBLOB` scenes, `NSLOT` slots) so migration and persistence logic run identically on desktop.
- **Declarative Event Script DSL:** Test scripts drive keys, buttons, rotary encoders, MIDI, wheels, and pads at millisecond resolution:

```text
# Example host simulation script
750  shot                 # Capture boot splash screen at 750 ms
1500 keys 0x4080          # Press C4 + G4 duophonic fifth on FM-1 keybed
2100 enc 1 18             # Turn ALGORITHM encoder +18 detents (increase breath/overblow)
2500 midi 0xB0 2 110      # Send USB-MIDI CC2 Breath Control = 110
3000 clock 128 96         # Stream 96 external MIDI Clock (0xF8) pulses at 128 BPM
3500 btn 11               # Tap BTN_SEQ -> open 2-Voice Sequencer
4000 shot                 # Capture PNG screenshot at 4,000 ms
4500 end                  # Finish render -> write aerofmone.wav
```

---

## 3. Automated Regression & Hardware-Safety Suite (`run_tests.sh`)

Every change must pass `AC79_SDK=$PWD/vendor/ac79 sh fm1/tests/run_tests.sh` (`ALL TESTS PASSED`), which executes **15 automated host, protocol, bootloader, and flash-layout verification suites** without requiring physical hardware attached:

| Test Target | Source File | What It Verifies |
| :--- | :--- | :--- |
| **FM-1 & SMK-37 Host Runs** | `tests/run_host.sh` + `scripts/{midi,smk37,basics}.txt` | End-to-end boot, duophonic keybed/MIDI play, TRS MIDI IN, pitch bend, sustain, `CC7` volume, SMK-37 velocity/pads/wheels, global click, and WAV/PNG output. |
| **5-Minute MIDI Clock PLL** | `tests/clock_sync_test.py` | Verifies `kit_clock.h` / groove external `24 PPQN` sync stays sample-locked to a master clock for 5 simulated minutes with **zero step drift**. |
| **USB SysEx Backup & Region Guard** | `tests/backup_test.c` | Tests `HELLO`, `READ`, `ERASE`, `WRITE`, `DONE` SysEx backup/restore commands (`kit_backup.h`) and proves out-of-bounds addresses cannot read or erase code/calibration Flash. |
| **SMK-37 Flash Calibration Guard** | `tests/smk_flash_test.c` | Proves wear-leveled settings, `AEROFM1` owner tags, and Scene blobs never touch factory `BTIF`/`USRTRIM`, `key_mac`, or bootloader sectors. |
| **SMK-37 Pitch Wheel Deadband** | `tests/smk_wheel_test.c` | Sweeps ADC wheel hysteresis at arbitrarily slow rates and verifies pitch bend always returns cleanly to exact `0` at center rest. |
| **OTA Entry & Staging (`FM-1` & `SMK-37`)** | `tests/ota_test.c` | Simulates `M-UPGRADE` SysEx handshake (`usb.c` + `ota.c`) across FM-1 and SMK-37 (`Pro`, `Elite`, `MKE-P37`), verifying staging writes and `ota-*` boot records. |
| **Bootloader UI Screens** | `tests/ldr_screen_test.c` | Renders and verifies the RAM loader's `UPDATE MODE`, `WRITING` progress bar, and `UPDATE FAILED` screens. |
| **Full Bootloader Flash Upgrade** | `tests/ldr_test.c` | Simulates a complete LZ4 firmware upgrade (`old.fwsc` $\to$ `aerofmone.fwsc`) on both FM-1 and SMK-37 flash maps, asserting all protected factory regions remain byte-for-byte untouched. |
| **SMK-37 `.fwsc` Container Layout** | `tests/smk_pkg_test.py` | Audits `PRCT` `0x9D000` offsets, stock region tables, model identities (`96N`), and loader markers. |
| **USB Installer Protocol Suite** | `tests/install_test.py` | Tests `fm1_install.py` port discovery (`Aerofmone`, `Aerofmone OTA`, `FM-1`, `SMK-37`), interrupted update-mode resume, and cross-model rejection guards. |

---

## 4. Acoustic, Click-Audit & CPU Profiling Methodology

Beyond functional tests, physical-modeling DSP requires quantitative signal and cycle verification:

### 4.1 Second-Difference (`max |d²y|`) Click & Discontinuity Auditing

Sub-millisecond parameter glitches (1-sample modulation jumps, shell bypass steps, or Flash mute edges) are often invisible in an RMS meter yet immediately audible on headphones. During development, custom host scripts swept all 5 LFO shapes, all 24 modulation destinations, `RIGID <-> GLASS` shell toggles, preset changes, octave jumps, and post-unlatch Flash saves while measuring the **discrete second derivative** of the rendered `44.1 kHz` waveform:

$$d_2[n] = \bigl|y[n] - 2\,y[n-1] + y[n-2]\bigr|$$

Verifying `overall_max_d2 == steady_state_d2` (`0.0585` across `462,848` frames, with zero transient spikes) mathematically proved the absence of 1-sample step discontinuities across every interactive transition.

### 4.2 Disassembly Inspection & Live Hardware Microsecond Telemetry

1. **Static/Dynamic Disassembly Profiling (`fm1/build/aerofmone.dis`):** Parsing `pi32v2-objdump` output counts exact `fprev1` hardware FPU ops, `[sp + offset]` stack spills, and `call` targets per loop iteration:
   - **`aero_voice_compute_targets()`:** Zero `fdlibm` calls; `~1,200` dynamic hardware-FPU instructions on note onset (`~7–15 µs` on real silicon, down from `~530,000` instructions when calling software `atan2f`/`sinf`/`expf`/`powf`).
   - **`aero_run_bore_sub()` + `aero_run_post_sub()`:** Zero function calls inside either loop; `~610` dynamic `pi32v2` instructions per `44.1 kHz` frame per voice (calibrated against real `AC791N` silicon throughput of `~166` instructions/µs inside `app_audio`).
2. **Live Hardware Cycle Counter (`PAGE_GLO` `ISR CPU`):** Inside `app_audio()` (`aero_synth.h:897, 1048`), `fm1_ticks()` (`TIMER4` `24 MHz` crystal) measures exact elapsed hardware microseconds for every `256`-frame (`5,805 µs`) DMA half-buffer and displays `last_audio_us` live on `K4` of `PAGE_GLO`:
   - **Both voices sleeping (`awake == 0`):** `< 100 µs` (`< 2%` of budget)
   - **1 active native `44.1 kHz` 4-section voice + 4-mode shell:** `~1,050 – 1,250 µs` (`~18–21%` of budget)
   - **Equal-section stepped bores** (tapered / vessel presets) add 6 first-order allpasses per frame (`~+50` instructions, `~+8%` per voice); cylinder presets skip them (`~+1%`). The jet-drive rework (derivative source, jet-formation term, 4-pole receptivity, per-sample parameter ramps) adds `~+50` static loop instructions (`~+4%`). The static estimate for two tapered voices at that stage was `~2,350` → `~2,640 µs`. The jet-wave saturation and the flow-continuous state update add `8` loop instructions (one multiply-accumulate per frame) plus `~100` per 16-sample sub-block; the per-sample delay ramp with its three-tap spread and the impedance ramps add `67` (two more interpolated reads of the jet line). Interpolating every port coefficient and the stub, cork and time-of-flight taps per sample adds another `68` to the bore loop and `28` to the post stage. Bore loop `1119 → 1262`, post stage `431 → 459`, stack spills `242 → 291`: about `+11%` per voice by static count (`+23%` against the original engine), which understated the cost on silicon (see the two-voice figure below).
   - **2 active native `44.1 kHz` duophonic voices + 4-mode shells + sequencer:** `~3,500 – 4,500 µs` read on the device after the jet-drive rework (`~60–78%` of budget; `~2,000 – 2,350 µs` before it). The static instruction count predicted about `2,640 µs`, so the per-sample ramps cost more on silicon than their instruction count suggests, most likely through the extra stack spills. Two independent readings agree: `K4` on `PAGE_GLO`, and the USB ring's underrun pattern before it was fed at interrupt entry (section 4.3), which a timing model reproduces only for renders of `3.5–4.5 ms`. That leaves `~950 – 1,950 µs` below the `5,450 µs` guard.

### 4.3 Auditing the USB Audio Stream From a Capture

The jack and the USB stream carry the same samples, but the USB stream passes through a ring between two unlocked clocks (`usb.c`), and its faults are not in the host render. They are measured on the device, plugged into a computer:

1. Record the class-compliant input (`Aerofmone`, 16-bit stereo, `44.1 kHz`) while a script plays held notes, two voices and fast passages over USB-MIDI.
2. Count runs of identical consecutive frames above a small level. A ring that runs dry repeats its last frame, so an underrun is a flat run of roughly a packet's shortfall; music does not produce these above the noise floor of a decaying tail.

Before the ring was fed at interrupt entry, a `28 s` capture held `1,336` such runs of ten or more frames above `|300|` (about `60` a second while notes sounded, `12–15` frames each). After, the same capture holds none. The remaining flat runs are quantised release tails below `|210|`.

---

## Forward Mode: Playing a Pipe of Given Dimensions

The instrument carves its bore from the note. `tools/pipe.c` goes the other way on the desktop: it takes real dimensions and reports resonances, sounding pitch, register changes and harmonics, using the engine's jet and window with its own model of the bore. The hooks in `aero_dsp_solver.c` are behind `AERO_BUILDER` and are not in the firmware.

```sh
mkdir -p build && cc -O2 -Isrc -o build/pipe tools/pipe.c -lm
build/pipe check      # window formula against the five recorders of Ernoult & Fabre 2017
build/pipe length=283 bore=22.568 window=4 breadth=20 flue=1 ears=9.5 offset=0.25 pressures=110,270 ramp=10,1100,60

# a tapered bore with three holes, position:diameter:height from the mouth, the first one closed
build/pipe profile=0:19,120:17,300:12 window=4 breadth=11 flue=1 holes=170:6:4:closed,200:6:4,230:6:4 pressures=150
```

`length` runs from the mouth to the foot. `profile` takes any number of straight or tapered pieces; `open=0` stops the foot. The window follows Ernoult & Fabre (2017); its vortex loss uses the published vena-contracta factor 0.6 rather than the instrument's voicing.

### Bore and finger holes

The bore is a chain of cylinders (2 mm steps in a taper) with exact viscothermal losses. Holes follow Dubos et al. (1999), with the matching volume, and the outer end correction of Dalmont, Nederveen & Joly (2001); `holeend` overrides the latter. The result is turned into the echo the mouth hears, which replaces the instrument's four bore sections.

- Against Openwind 0.12.4, on 24 random bores (straight and tapered, open and stopped, 0 to 7 holes, same end corrections), modes 1 to 5 agree within 1.6 cents.
- Resonances of the running engine agree with the calculation within 4 cents up to 2.7 kHz, but fall 8 to 14 cents flat above 5 kHz.
- **Not compared with a real pipe with holes.** Played notes with holes are untested against measurements.
- Not modelled: losses from the flow through small holes, undercutting, pads, and coupling between holes outside the pipe.

### Finding the holes for a scale

```sh
build/pipe tune=D5,E5,F#5,G5,A5,B5,C#6 bore=13 window=4.5 breadth=8 flue=0.9 ears=1 wall=1.5 breath=150,350
```

`tune` lists the note with all holes closed, then each note as one more hole opens from the foot up (names or Hz). The search solves the length (unless `length` is given; a `profile` is stretched), then positions, and changes a hole's diameter within `sizes` only where the spacing would leave `gap` (18 to 32 mm by default). It aims at the pitch the engine plays at the breath of each note, `breath=lowest,highest` in Pa. `holesize` fixes the diameters. It prints the dimensions, how much each note drops with a 10 percent smaller hole, how far the second resonance is from the octave, and a line to play the result. Exit status 1 and a message mean that some note or gap could not be met. It takes about 7 seconds for six holes.

For the example every note plays within 0.4 cents when the printed dimensions are entered again, and Openwind gives the same resonances within 1 cent. That checks the arithmetic, not the physics: Verge's real pipe sounds 14 to 23 cents sharper than the tool says. **Cut the pipe a few millimetres long, drill the holes small, and tune by ear.** Each hole is only checked with all holes below it open; no cross-fingerings, thumb hole or second register.

### Pitch: Verge's organ pipe, nothing fitted

Verge (1995, sections 2.4 and 3.5, doi 10.6100/IR445111) gives a square 20 x 20 mm pipe, 283 mm long, and 11 measured passive resonances. `bore=22.568` is the round bore of equal area.

| Mode | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|:---|:---|:---|:---|:---|:---|:---|:---|:---|:---|:---|:---|
| Measured, Hz | 514 | 1057 | 1597 | 2157 | 2741 | 3292 | 3913 | 4460 | 5063 | 5657 | 6240 |
| Formula, unflanged end, cents | -14 | -27 | -4 | +2 | -4 | +12 | -6 | +9 | +3 | +1 | +2 |
| Formula, flanged end (as measured), cents | -27 | -40 | -17 | -11 | -17 | -1 | -20 | -4 | -11 | -13 | -12 |

These rows are the lossless window-and-bore equation; the tool, which uses the unflanged end, gives f1 = 508 Hz (-19 cents). Ernoult's thesis quotes 300 mm for the same pipe, which puts every mode about 100 cents flat: quoted lengths need checking.

### Blowing: the jet

The forward mode does not use the instrument's jet voicing. Its values are published or derived from theory; none was fitted here:

- **Half-width 3/4 of the flue height** (instrument: 2/5). Matching momentum at the flue exit gives 2/5 for a parabolic profile and 3/4 for the flat profile of a short windway (Verge 1995, section 4.2.5).
- **Receptivity corner at f h / U = 0.20** (instrument: 0.06). The Rayleigh equation for a Bickley jet of that width gives peak growth 0.368 / h at f h / U = 0.053 and convection speeds of 0.37-0.47 U up to twice that frequency. A corner at 0.20 follows the growth curve within about 1.5 dB, while 0.06 loses 6 dB at the peak.

- **Direct feedback** (instrument: none). The jet's force on the labium also moves the air at the flue exit at once, without the pipe: dp / (2 j w rho W) (Verge 1994; Ernoult 2016, eq. 2.27 and 7.7). It has no free constant.
- **Jet wave speed 0.62 U** (instrument: 0.45). Ernoult's fit, on this organ pipe, for a jet with that feedback. It is above the 0.37-0.47 of the linear theory; without the feedback Ernoult needs 0.498. The two belong together: feedback alone at 0.45 raises the speaking pressure to about 97 Pa.
- **Pulsing jet speed**: the mouth pressure modulates the jet through the inertia of a 27 mm windway (Ernoult 2016, eq. 5.3; length from Verge). Its effect here is small, up to 2 dB on the harmonics.

`speed`, `feedback`, `windway` and `source` change these; `speed=0.45 feedback=0 windway=0` gives the previous jet. The first two result columns were measured with the instrument's four-section bore.

| | Measured | Instrument's jet | Previous jet | Forward mode |
|:---|:---|:---|:---|:---|
| Recorder overblows | 695 Pa | 727 Pa | 694 Pa | 681 Pa |
| Recorder drops back | 534 Pa | 563 Pa | 476 Pa | 413 Pa |
| Organ pipe overblows | about 590-710 Pa | 578 Pa | 556 Pa | 491 Pa |
| Organ pipe drops back | about 280-335 Pa | 519 Pa | 379 Pa | 352 Pa |
| Organ pipe starts to speak | 25-45 Pa | 103 Pa | 78 Pa | 55 Pa |
| Edge 0.5 mm off axis: starts to speak | 30 Pa | silent | 80 Pa | 58 Pa |
| Edge 0.5 mm off axis: overblows | about 550 Pa | silent | 481 Pa | 483 Pa |
| Edge 0.5 mm off axis: window / jet velocity at 108, 265, 412 Pa | 0.21, 0.15, 0.12 | silent | 0.14, 0.14, 0.10 | 0.19, 0.17, 0.13 |

The recorder is that of Auvray et al. (arXiv:1601.05545). They quote 265 mm, about 105 cents flat; `length=246.2` was fitted to their 564.5 Hz, and ears (5.6 mm), edge (15 degrees) and offset (0.1 mm) are assumed. Organ-pipe ranges combine Verge (1995) and Ernoult (2016, Fig. 5.10, read by eye), whose pressure scale is uncertain.

### Played pitch

The tool follows the measured bending of the pitch with pressure. In plain air (Verge, Fig. 2.5, `offset=0.5`) the pipe plays 505, 508, 510, 513, 517 and 520 Hz at 60, 80, 100, 150, 200 and 300 Pa; the tool is 14 to 23 cents flat, about 19 of which is its first resonance (508 against 514 Hz). Relative to the pitch at jet velocity / (window x frequency) = 7, Ernoult's Fig. 7.2 gives -22, -10, +9, +21 and +28 cents at 5, 6, 8, 10 and 12; the tool gives -20, -9, +9, +22 and +33. The wave speed was fitted by Ernoult to that figure, so only Verge's curve is a partly independent check, on the same pipe.

Do not use the pitches in Verge's photo captions (458 to 477 Hz) as air data. Carbon dioxide was mixed into the supply for those photographs, 30 to 36 percent by pressure, which lowers the 514 Hz resonance to 464-472 Hz. With the sound speed and density of a one-third mixture the tool (then with the four-section bore) plays 456, 460, 467 and 470 Hz against 458, 466, 477 and 476 Hz. The harmonics in the table below change by about 1 dB with the gas.

### Known failures

- **Soft blowing** needs 58 Pa where the real pipe speaks from about 30.
- **Register changes**: the recorder drops back to its first register about 120 Pa too low, and the organ pipe overblows somewhat early.
- **Third harmonic** of the organ pipe is 5 to 28 dB too weak, worst when blown softly; the second is now close. Verge's captions (Figs. 2.9-2.12) give the harmonics as pressures. The table converts them to the tool's scale, for `offset=0.5`; the captions put the microphone 5.05 mm from the open end, but only the 50.25 mm given elsewhere in the thesis yields plausible levels, so that is used:

| Blowing pressure | 2nd harmonic, measured / tool | 3rd harmonic, measured / tool |
|:---|:---|:---|
| 59 Pa | -21 / -25 dB | -33 / -54 dB |
| 108 Pa | -16 / -15 dB | -25 / -53 dB |
| 265 Pa | 0 / -5 dB | -20 / -27 dB |
| 412 Pa | +2 / +2 dB | -14 / -19 dB |

- **Recorder tone** depends strongly on an unknown. Only the first resonance (about 565 Hz) is published. Reaching it by shortening the bore (`length=246.2`) or by shortening the window correction (`length=265 correction=31.4`) moves the 3rd harmonic at 400 Pa from -38 to -14 dB with the same jet, so the recorder cannot calibrate the jet's harmonics until its higher resonances are known.
- Tried on the 3rd harmonic and not adopted: stronger jet growth, a sharper split at the edge, and a weaker or stronger window loss.
- A source 1.5 times stronger (`source=1.5`) lets the pipe speak at about 50 Pa and brings the level up to Ernoult's 0.25-0.29, but the recorder then no longer overblows below 1000 Pa, so it is not the default.

### Why the instrument keeps its own jet

With the first two values (the feedback, wave speed and pulsing were not tried on it), all 128 preset notes keep their register and attacks are about 6 ms faster (45 to 39 ms), but the flutes' 3rd harmonic falls about 8 dB, every preset gets louder, OCARINA goes from 8 to 14 cents mean error, and slow fades that leave the fundamental rise from 9 to 18 of 128. Adopting it would mean revoicing the presets.

The instrument's own bore model agrees with Openwind within 6 cents at f1 (straight, tapered and stopped); the 4th mode of a tapered bore is up to 44 cents off, because the engine has four bore sections.

---

[← Isometric 3D UI & Hardware Ergonomics](04-ui-and-interaction-design.md) · [Back to Index](README.md) · [Next: Design Decisions, Bugs Solved & Lessons Learned →](06-design-decisions-and-lessons.md)
