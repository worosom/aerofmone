# 01 — System Architecture & Bare-Metal Platform

[← Back to Documentation Index](README.md) · [Next: Physical Modeling & Acoustic DSP Engine →](02-physical-modeling-dsp.md)

---

## 1. Target Hardware: JieLi `AC791N` (`pi32v2`)

Aerofmone runs bare-metal—with no RTOS, heap allocator, or vendor OS runtime—on two hardware boards powered by the **JieLi `AC791N`** SoC:

1. **M-VAVE FM-1** (default build target `BOARD=fm1`): 27 capacitive touch keys (`F3`–`G5`) with per-key dual-brightness LED matrix, 14 tactile mode/transport buttons, 7 endless rotary encoders (`SELECT`, `ALGORITHM`, `PRESETS`, `K1`–`K4`), master volume ADC potentiometer, `240x240` ST7789 SPI IPS LCD, external 24-bit stereo I2S codec (`ALNK0`), 3.5 mm TRS UART MIDI IN (`31.25 kbaud`), and USB Full-Speed (USB Audio Class 1.0 + USB-MIDI + SysEx OTA).
2. **M-VAVE SMK-37 Pro / Elite / MKE-P37** (`BOARD=smk37`): 37 velocity-sensitive keys, 16 velocity-sensitive RGB pads, 8 endless encoders, 4 faders, pitch/modulation wheels, `240x240` LCD, and USB Audio + MIDI.

### CPU & Hardware FPU Capabilities (`r3` + `fprev1`)

The `AC791N` integrates JieLi's proprietary 32-bit **`pi32v2` (`r3`)** core clocked at **320 MHz** alongside the **`fprev1` IEEE-754 single-precision floating-point unit**:

| Operation | Hardware Support on `pi32v2` (`-mcpu=r3 -mfprev1`) | Execution Cost & Architectural Impact |
| :--- | :--- | :--- |
| **`float` `+`, `-`, `*`** | Native single-cycle pipelined FPU instructions | Fast; ideal for native `44.1 kHz` WDF scattering, IIR shelves, and TPT SVFs. |
| **`float` `/`** | Native hardware `fdiv` | Multi-cycle (~14–18 cycles); limited to `2` orifice denominators per `44.1 kHz` sample (`Port 1` & open `Port 2`), with precomputed reciprocals everywhere else. |
| **`float` `sqrtf()`** | **No hardware `fsqrt` instruction** | Calling `libm` `__ieee754_sqrtf` executes a ~190-cycle integer bit-restoring loop. Replaced by inline `aero_sqrtf_1nr()` / `aero_sqrtf_nr()` (`0x5F375A86` + 1 or 2 Newton-Raphson `fmul` steps, ~7–12 cycles). |
| **Transcendentals (`sinf`, `atan2f`, `expf`, `powf`)** | **No hardware trig/exp instructions** | `fdlibm` functions unpack `float` into software integer mantissas (~3,000–6,000 cycles/call). Replaced across the entire solver with pure IEEE-754 hardware-FPU minimax approximations (`aero_atan2f`, `aero_sincosf_halfpi`, `aero_tanf_pos`, `aero_exp2f`, `aero_log2f_pos`), saving `-7.6 KiB` XIP Flash and cutting target solves by `>10x`. |
| **`double` (64-bit FP)** | **Software emulation only** (`libcompiler-rt`) | Tens to hundreds of cycles per op; strictly forbidden (`f` suffix enforced on every literal). |
| **64-bit integer `/` or `%`** | **Missing `__udivdi3` in bare-metal link** | Causes link failure; all phase/clock arithmetic uses 32-bit shifts or 32-bit division. |
| **Divide-by-zero** | **Hardware trap disabled** | Returns garbage without faulting because Clang may hoist divisions above guards; every divisor is explicitly clamped away from zero. |

> [!IMPORTANT]
> Upstream Dinghy (`fm1/docs/RULES.md`) originally restricted apps to Q15 fixed-point integers because its default compile flags omitted `-mcpu=r3 -mfprev1` and `r3/libm.a`. Enabling `r3` + `fprev1` in `fm1/tools/build.py` unlocked true SI floating-point physical modeling across an dynamic range spanning sub-millipascal waveguide tails (`1e-18`) to `1,800 Pa` overblown cavities.

---

## 2. Memory Map & Section Budgets

All application code executes **in-place (XIP)** over a single quad-SPI NOR Flash bus mapped at `0x02000120`, while time-critical state, audio buffers, and Flash driver routines reside in internal on-chip SRAM (`0x01C00000` window):

```mermaid
flowchart LR
    subgraph NOR["External SPI NOR Flash (XIP Mapped at 0x02000120)"]
        SPL["SPL + Boot Headers"]
        XIP_TEXT[".text + .rodata: 155,788 B / 581,564 B"]
        STAGE["OTA Staging + Wear-Leveled Store + Scene A/B"]
    end

    subgraph SRAM["On-Chip Internal SRAM (0x01C00000 .. 0x01C7FFFF)"]
        DBG["0x01C07F00: Boot/Crash Status"]
        RAM_TEXT[".ram_text: 916 insns (Flash XIP-off driver)"]
        DATA_BSS[".data + .bss: 38,880 B / 98,304 B\n(App state, USB/MIDI rings, groove state)"]
        POOL[".pool: 80,704 B / 344,064 B\n(AeroVoice voices[2] = 22.6 KiB + 56.25 KiB LCD canvas)"]
        VEC["0x01C7FE00: Hardware IRQ Vector Table"]
    end

    XIP_TEXT -. "crt0.S word copy at boot" .-> RAM_TEXT
    XIP_TEXT -. "crt0.S word copy at boot" .-> DATA_BSS
```

### Why `voices[2]` Lives in `.pool`

Each `AeroVoice` instance (`src/aerofmone_dsp.h`, `10,628 B` per voice at native `1x` rate) embeds power-of-two circular delay lines in IEEE-754 `float32` so waveguide indexing compiles to a single bitwise mask (`& AERO_SEG_BUF_MASK` / `& AERO_JET_BUF_MASK`) with zero pointer indirection:

- `seg_fwd[4][128]` + `seg_rev[4][128]` (`4,096 B`) — 4-section forward & reverse Kelly–Lochbaum bore waves ($x = 0 \leftrightarrow L$)
- `stub_fwd[128]` + `stub_rev[128]` (`1,024 B`) — Downstream open-tonehole lattice stub ($x > L$)
- `cork_buf[32]` (`128 B`) + `tof_buf[256]` (`1,024 B`) — Upstream headjoint cork cavity & stereo time-of-flight delay
- `jet_buf[1024]` (`4,096 B`) — Convective Strouhal jet shear-layer velocity line

Two `AeroVoice` structs total **`23,104 B` (`22.6 KiB`)** alongside the shared `CV_MAX = 240 * 120 * 2 = 57,600 B` 16-bit RGB565 scanline canvas in `.pool` (`80,704 B` total = `23.5%` of `.pool`). Placing `voices[2]` in `.pool` (`__attribute__((section(".pool")))` in `fm1/firmware/src/aero_types.h`) keeps core `.data + .bss` at a lean `38,880 B` (`39.6%` of the `96 KiB` limit) while leaving over `265 KiB` of `.pool` headroom free—and halves `aero_voice_reset()` buffer-clear time (accelerated further by 32-bit 4x-unrolled word `memset`/`memcpy` in `fm1/firmware/src/libc.c`).

---

## 3. Modular Codebase Organization & Unity-TU Strategy

To preserve developer ergonomics without sacrificing bare-metal optimization or hardware timing, the repository splits cleanly into two compilation styles:

```text
aerofmone/
├── src/                              # Portable freestanding C99 SI DSP library (separate .o units, zero libm)
│   ├── aerofmone_dsp.h               # Public API: AeroParams, AeroTargets, AeroTelemetry, AeroVoice
│   ├── aero_dsp_internal.h           # SI constants, NaN bit-checks, hardware-FPU fast math (sqrt/atan2/sincos/exp2), PRNG
│   ├── aero_dsp_solver.c             # 4-section + cork + lattice impedances, unwrapped Secant solver, 9 shell materials
│   └── aerofmone_dsp.c               # Native 44.1 kHz 4-section WDF + C3 Bickley jet loop, Hermite xfade, TOF & shell SVF
│
├── fm1/firmware/
│   ├── crt0.S                        # SPL entry stub (`goto +4; rts`), stack setup, C runtime handoff
│   ├── app.ld                        # Linker script (.text XIP, .ram_text, .data/.bss, .pool)
│   ├── hal/                          # STRICT MMIO BOUNDARY: only files allowed to touch hardware SFRs
│   │   ├── fm1_audio.h               # ALNK0 I2S double-buffered DMA & external codec GPIO bring-up
│   │   ├── fm1_flash.h               # .ram_text SPI NOR erase/program/read with XIP suspended
│   │   ├── fm1_input.h / smk_input.h # Key/button matrix, rotary quadrature decoders, ADC, RGB pads
│   │   ├── fm1_isr.S / fm1_vec.S     # Assembly IRQ wrappers (`csync` before `rti`) & vector table
│   │   └── fm1_lcd_hw.h / fm1_usb.h  # SPI DMA LCD transport & Full-Speed USB SIE registers
│   ├── loader/                       # Standalone RAM-resident LZ4 USB SysEx OTA update bootloader
│   └── src/                          # Firmware application compiled as a single -Os Unity TU
│       ├── aerofmone.c               # Top-level entry, app_main() poll loop, dirty-hash UI scheduler
│       ├── platform.c                # Hardware init, USB UAC/MIDI, UART MIDI, crash screen, bootguard
│       ├── libc.c                    # Freestanding 32-bit 4x-unrolled word memcpy / memset / memcmp
│       ├── aero_types.h              # 18 presets, 24 mod destinations, patch/settings/slot structs
│       ├── aero_storage.h            # Schema-versioned Flash persistence, Scene A/B snapshots, 3-half-buffer DMA flash mute
│       ├── aero_groove*.h            # Pattern data, Arpeggiator, 2-Voice 128-step Sequencer & MIDI clock PLL
│       ├── aero_synth.h              # Duophonic allocator, MIDI hooks, 64-frame mod loop, app_audio() ISR
│       ├── aero_ui_*.h               # 3D isometric bore renderer, topology/radiation/mod scopes, 4-knob bar, splash
│       └── aero_input_*.h            # Button state machine, multi-button combos, non-linear encoder laws
```

### Why Separate DSP Objects + Unity Firmware TU at `-Os`?

1. **Strict Portability of `src/`:** `src/aero_dsp_solver.c` and `src/aerofmone_dsp.c` have **zero hardware dependencies**. The exact same C files link into standalone offline command-line acoustic test benches (`src/test_wav.c`), the macOS/Linux host simulator (`fm1/tests/run_host.sh`), and the `pi32v2` firmware ELF.
2. **Whole-Program Inlining Across `aero_*.h`:** During development, `aerofmone.c` grew past several thousand lines and was refactored into focused `aero_*.h` modules (`types`, `storage`, `groove_data`, `groove_arp`, `groove`, `synth`, `ui_bore`, `ui_mod`, `ui_pages`, `ui_knobs`, `ui_splash`, `input_btns`, `input_enc`). Including them into a single unity translation unit (`aerofmone.c`) lets `pi32v2-clang` inline `static` helpers across UI, groove, and synth layers and dead-strip unused functions via `-ffunction-sections --gc-sections`.
3. **Why `-Os` Instead of `-O2`:** On real FM-1 hardware, compiling the unity TU containing `usb.c` with `-O2` reorders SIE endpoint polling tight enough to trigger **USB-MIDI IN babble** on the Full-Speed controller (`fm1/tools/build.py:46`). Keeping `-Os` guarantees rock-solid USB Audio + USB-MIDI enumeration while reducing XIP instruction cache misses on the SPI NOR bus.

---

## 4. Real-Time Execution & Interrupt Hierarchy

The `AC791N` runs single-core (`Core 0`) with three execution contexts that must cooperate without priority inversion or audio underruns:

```mermaid
sequenceDiagram
    participant T5 as TIMER5 ISR (Every 100 us)
    participant ALNK as ALNK0 DMA ISR (Every 5,805 us)
    participant MAIN as Core 0 Main Loop (Continuous)

    loop Every 100 us
        T5->>T5: Multiplex 1 LED/key matrix column + quadrature encoder sample + ++fm1_ms
    end

    loop Every 256 Stereo Frames (44.1 kHz = 5,805 us)
        ALNK->>ALNK: Run 4 x 64-frame chunks: audio_step_control(64) + 2x AeroVoice DSP (16-frame sub-blocks)
        ALNK->>ALNK: Stereo bus limiter + metronome click + flash_fade_q15 -> DMA free half
        ALNK-->>MAIN: Publish telemetry, last_audio_us, SPSC MIDI-out ring
    end

    loop Cooperative Background Pass (~1-20 ms)
        MAIN->>MAIN: platform_poll() (USB SIE, UAC 1ms packets, watchdog)
        MAIN->>MAIN: Scan button/key edges, encoders, USB/TRS MIDI IN
        MAIN->>MAIN: Snapshot vslot/telemetry under brief fm1_irq_off()
        MAIN->>MAIN: Render dirty UI regions -> SPI LCD DMA (polling MIDI via LCD_IDLE)
        MAIN->>MAIN: If >1.5s continuous silence & >2.0s idle -> SPI NOR Flash auto-save
    end
```

### Lock-Free Single-Writer Concurrency Rules

- **Main Loop $\to$ Audio ISR:** Short critical sections (`fm1_irq_off()` / `fm1_irq_on()`, <5 µs) guard multi-field patch mutations (`select_preset_for_pipe`, `scene_load`, `MIDI_NOTE`, pipe copy), followed by setting bitmask flags (`ui_geom_dirty |= pmask`) behind a compiler barrier (`__asm__ volatile("" ::: "memory")`).
- **Audio ISR $\to$ USB/UART MIDI Out:** `app_audio()` **never** touches USB endpoints directly. Sequencer/arpeggiator MIDI output pushes packed 24-bit events into a 64-entry lock-free single-producer/single-consumer (SPSC) ring (`aero_mo_q[64]` in `aero_synth.h:372`), which the main loop drains via `drain_midi_out()`—including *inside* slow SPI LCD strip transfers via the `LCD_IDLE` callback (`app_idle()`).
- **Assembly ISR Wrappers (`fm1_isr.S`):** Because `pi32v2-clang`'s built-in interrupt attribute omits the mandatory `csync` pipeline barrier before `rti`, every hardware interrupt (`isr_timer5`, `isr_alnk0`) enters through a hand-written assembly stub (`fm1_isr.S`) that saves `{psr, rets, reti}` and `{r3-r0}`, invokes the C handler, restores registers, executes `csync`, and returns cleanly.

---

## 5. SPI NOR Flash XIP Constraints & Audio Click Prevention

Because the `AC791N` has **only one SPI NOR Flash chip** for both XIP code execution (`0x02xxxxxx`) and persistent patch/scene storage:

1. **Erasing a 4 KiB sector (`fl_erase4k_ram`) suspends XIP and disables all interrupts (`cli`) for ~35–50 ms** (~6 to 9 full `256`-frame audio DMA buffers).
2. Even programming a 256-byte page (`fl_prog_ram`) holds `cli` for **~1–2.4 ms**, stalling the `100 µs` `TIMER5` LED scan and risking `1 ms` USB Audio (`UAC`) packet drops.
3. Any function in `.ram_text` executing while XIP is off **must contain zero `call` instructions** (`build.py` enforces `rt_calls == []` at build time), because a `call` into `0x02xxxxxx` while the NOR chip is in status-poll mode reads `0xFF` garbage and immediately hard-faults the CPU.

### Two-Tier Click-Free Persistence Protocol

To guarantee zero audio glitches during editing and performance (`aerofmone.c:476-488`, `aero_storage.h:184-209`):

- **Automatic Background Saves (`app_main`):** Never run on a blind timer during playback. `app.t_active` continuously tracks all sound-producing activity (`grv_clk.playing`, `grv_arp_active()`, `drone_hold`, held keys/buttons, `gate`, `hold`, `env_stage != ENV_IDLE`, `awake`, `click_left`, `cc2_pa`). Dirty settings auto-commit **only** after `>= 2.0 s` since the last edit **and** `>= 1.5 s` of continuous complete silence.
- **Explicit Manual Saves (`BTN_SAVE`, Scene Save/Load):** When the user explicitly forces a Flash write while a note or sequence is sounding, `flash_quiet_audio()` executes a **3-half-buffer (`~14.5 ms`) lock-free DMA ramp-down handshake** before touching NOR Flash:
  1. **Half #1 (`5.8 ms`):** `app_audio()` ramps `flash_fade_q15` linearly from `32768` to `0` (`-128`/frame over `256` frames) while the previously rendered loud half finishes playing.
  2. **Half #2 (`5.8 ms`):** The DAC plays out the smooth `5.8 ms` ramp-down while `app_audio()` fills the opposite DMA half with exact `0`s (`flash_muted_halves == 1`).
  3. **Half #3 (`5.8 ms`):** Confirms the ramp-down has completely exited the I2S shift register and **both** DMA halves hold `0` (`flash_muted_halves >= 3`) before `fl_erase4k_ram` disables interrupts. Afterward, `flash_resume_audio()` clears `flash_mute_req`, ramping audio smoothly back from `0` to `32768` over `5.8 ms`.

---

## 6. Hardware Fault Guard & Boot Rescue Architecture

Developing bare-metal DSP firmware requires brick-proof recovery at every layer (`platform.c`, `bootguard.h`, `loader/loader.c`):

- **Hardware Exception Screen (`recovery.c`):** CPU faults stop `ALNK0` DMA immediately (preventing a stuck-buffer buzz) and paint a diagnostic crash screen showing the exception vector, faulting `PC`, and `RETS` return address—directly cross-referenced against `fm1/build/aerofmone.dis`—before rebooting.
- **Two-Strike Boot Guard (`bootguard.h`):** A `.noinit` SRAM counter tracks consecutive resets before `app_main()` reaches steady state. Two early boot crashes automatically divert into **USB Rescue Mode** (audio and synth bypassed; USB SysEx OTA active).
- **Manual Rescue (`OCT-` at Power-On):** Holding `OCT-` during power-up enters USB Rescue Mode unconditionally.
- **Standalone RAM Bootloader (`ota.bin`):** Firmware updates unpack `loader/ota.bin` into `0x01C0A800` SRAM (verified zero XIP references at build time) to erase/write the app slot safely with an on-screen progress bar (`AEROFM1 UPDATE MODE`).

---

[← Back to Documentation Index](README.md) · [Next: Physical Modeling & Acoustic DSP Engine →](02-physical-modeling-dsp.md)
