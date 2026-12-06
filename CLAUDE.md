# NMT Device Firmware

## Integrated workspace (2026-11-25)

This is the integrated copy. Read `README_INTEGRATION.md` and ADR-0017 for the
current build boundaries; `validation/RESULTS.md` records actual merge validation.
Historical status and build examples below describe Tyler's base revision.
`firmware/` now has separate SIMULATION and REAL_DIAGNOSTICS_NO_STIM modes.
Neither links acquisition or stimulation implementations. A third mode,
**DEVICE_STIM** (ADR-0024, `docs/DEVICE_STIM.md`), is the combined device:
UI, real stimulation and real EMG through `nmt_device`; only in
`firmware/build-device`; dummy loads and a signal generator only. The default standalone
bench links acquisition only. `shield` is pure definitions/math;
`shield_acquisition` and `shield_stimulation` are separate components.
`nmt_board` shares GPIO46/47 LOW then VO4-at-3.3-V initialization across all
three board applications; any initialization failure stops startup.
Keep the existing diagnostic profiles and shutdown-last sequencing. Do not add
clinical live EMG display integration in the existing firmware modes. Acquisition hardening is documented
in `docs/EMG_ACQUISITION.md`; its timing/ownership behavior still needs later
hardware verification. A separately authorized `verification/` NO-STIM app
adds touchscreen Test 14 recording; see `docs/VERIFICATION_INTERFACE.md`.
Its earlier separately authorized restyle added real Live Signal preview using
the same acquisition path and presentation-only assets.
The latest authorized source is the two-tab PC-supervised prototype, with
separate REAL_NO_STIM and DEMO builds and host-side Test 14 setup/logging;
see `docs/PC_SUPERVISED_PROTOTYPE.md` and ADR-0018. The tested acquisition and
recorder implementations remain unchanged. Demo uses Tyler's simulated device
only; real mode never falls back to simulation. Both exclude physical stimulation.
Existing firmware simulation/diagnostic dependency boundaries remain unchanged.
The separately authorized real Verification Monitor now has local Start Preview
without Test 14 metadata/logger requirements; see `docs/MONITOR_PREVIEW.md`.
Preview remains separate from recording and cannot clear a check-only latch.
Preserve the frozen SDK/component/configuration versions. Merged into `main`
2026-12-03 with ADR-0016 (no peripheral-equivalent correction) taking
precedence: the correction component, its guard and `NMT_DEMO_BUILD` are gone;
the integration ADRs are renumbered 0017–0019. The handoff package itself is
kept in `docs/handoff/2026-12-01/`.

Firmware for a neuromuscular monitoring (NMT) device that measures neuromuscular
blockade using Train-of-Four (TOF) stimulation and surface EMG (CMAP) recording
via periorbital electrodes. Medical device software developed with IEC 62304 in
mind: favor clarity, testability, and traceability over cleverness.

The developer is newer to embedded systems (background in Python, C#, MATLAB).
Explain embedded-specific concepts briefly when introducing them.

## Source of truth

`Design Specifications (3).pdf` (Rev 1, 04/17/2026) is the controlled document and
wins over this file. Where the firmware deviates from it, an ADR in `docs/adr/`
records the deviation and the reasoning; those ADRs are the input to Rev 2.
`CONTEXT.md` holds the domain glossary.

Do not change clinical behavior without either matching the spec or writing an ADR.

## Hardware

- Board: Waveshare ESP32-P4-WIFI6-Touch-LCD-5 (in hand since 2026-10-23)
  - ESP32-P4 dual-core, silicon **v3.2** (400 MHz); 32 MB flash, 32 MB PSRAM
  - Flash/serial over the **UART** USB-C port (WCH CH343, appears as
    `/dev/cu.usbmodem…` on macOS; no driver needed)
  - Display: 5", 720x1280 portrait-native, MIPI-DSI 2-lane, HX8394 controller,
    30 Hz, RGB565, ~294 ppi (11.6 px/mm). Run landscape via 90° rotation (ADR-0007)
  - Touch: GT911, 5-point. I²C address is 0x5D **or** 0x14 depending on reset pin
    levels, which the BSP doesn't drive — probe both (the BSP does); no touch means
    no STOP, so no stimulation (ADR-0007). This unit came up at 0x5D.
  - ESP32-C6 Wi-Fi co-processor: never started; `esp_hosted` is not linked (ADR-0007)
- Shield: **NME_Shield_Board V1.0** (EasyEDA). **The hardware is frozen for this
  build**: it differs from the spec's parts, and every difference is an ADR
  (0010–0015), never a hardware change. Hardware fixes go under "Rev 2".
- Host connection: Waveshare 40-pin header (J1). **The shield's I²C is on its own
  bus**: its SDA/SCL are wired to header pins 16/20 = **GPIO28/29**, I²C port 0,
  not to pins 4/6 (ADR-0015). Pins 4/6 = GPIO7/8 are the BSP's bus (port 1):
  GT911 touch (0x5D/0x14), ES8311 (0x18) and the **ES7210 microphone ADC at
  0x40, the ADS122C04's address**. Use `bsp_i2c_get_handle()` for that bus, never
  a second master on GPIO7/8. STIM_PULSE and STIM_OUTPUT_ENABLE on pins 35/37 =
  GPIO46/47 (to verify). Nothing comes back
  from the patient side except I²C: no DRDY, no fault line, no current readback.
- EMG: AD8226 + OPA2197 front end (gain **47.5 measured** 2026-12-03, ADR-0020; 50.2 on the
  schematic; 10.6 Hz HP, 408 Hz LP, confirmed) into a TI
  **ADS122C04** — 24-bit, **I²C** (0x40), ≤ 2000 SPS. Inputs: AIN0 = ADC_SIGNAL,
  AIN1 = ISO_VCM, AIN2 = IMP_ADC_IN, AIN3 unconnected. EMG is AIN0 − AIN1 against
  the internal 2.048 V reference. DRDY not wired, so it is polled (ADR-0014).
  An ACK at 0x40 is not identity: `Ads122c04::reset()` checks the registers
- Stimulator: **AD5241** digital pot over I²C (0x2C, to verify) sets the amplitude
  command; **TS5A3159** switch gated by STIM_PULSE; **PA441** improved-Howland
  current source on +80 V (LT8365) and −15 V (MC34063). **0–30 mA** (spec says 60;
  ADR-0010), 200–300 µs pulses. mA → pot setting comes from a bench table.
  **Two independent control lines: STIM_PULSE and STIM_OUTPUT_ENABLE** (drives the
  pot's SHDN, forcing the command to 0 V).
- **The +80 V rail is always on**; firmware cannot switch it. "Output disabled"
  (PULSE low, ENABLE low, pot at 0) replaces "HV off" (ADR-0011)
- **GPIO46/47 need the P4's on-chip LDO VO4 on** (it powers the GPIO39–48
  bank; the BSP only enables it for the SD card). Without it they cannot drive
  high. Acquire VO4 at 3.3 V after setting both low (`board.hpp`). Never let an
  SD driver drop it to 1.8 V
- **No hardware pulse-width limit on the shield.** The bound is the ESP32's one-shot
  peripheral, backed by enabling output only during a sequence and by
  watchdogs (ADR-0012)
- Isolation: ISO1640 (I²C) + ISO7720**F** (PULSE, ENABLE; default-low outputs);
  REC5A-0505SW/H2 makes ISO_5V, 2 kVDC functional isolation only
- Impedance: **out of scope for this build (ADR-0021)**: no measurement, no
  alarm; Tests 15 and 25 reported FAIL (not performed); the combined firmware
  shows "Electrodes: not measured". Future versions will add it. Original
  proposal, deferred: no lead-off detection. Estimated from STIM_OUT (divider into ADC
  AIN2) and the commanded current, once per train, **stimulating electrodes only**
  (ADR-0014, proposed). Window 500 Ω – 50 kΩ; the source saturates above ≈ 2.6 kΩ
  at 30 mA
- WiFi/BLE are disabled during stimulation and recording (§5.6.5)

## Framework and language

- ESP-IDF **v5.5.3+** (the BSP needs 5.4, but rev v3.x silicon needs 5.5.3 with
  `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=n`; ADR-0007), not Arduino/PlatformIO
- **C++17** throughout (§5.7.5). Waveshare's BSP and examples are C; their headers
  are callable from C++.
- Display stack (ADR-0007), from the Espressif component registry:
  - `waveshare/esp32_p4_wifi6_touch_lcd_5` 1.0.4 (BSP: panel, backlight, touch, audio)
  - `waveshare/esp_lcd_hx8394`, `espressif/esp_lcd_touch_gt911`
  - `espressif/esp_lvgl_adapter` 0.6.x, **not** `esp_lvgl_port`; the BSP registers
    the display through it
  - `lvgl/lvgl` **9.5.0**, the version the BSP pins
  - `espressif/esp_codec_dev` (speaker, for audible alarms)
- Pin exact dependency versions (no ^ ranges); commit dependencies.lock (SOUP record).
  Waveshare writes ranges; resolve and pin them.
- Waveshare reference: github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-5
  (`examples/esp-idf/08_lvgl_demo_v9` is the LVGL starting point)

## Architecture rules

- Layering: drivers -> hal interfaces -> core logic (tof, calib,
  safety) -> ui. Maps onto the spec's four layers in §5.7.2.
- Core logic and UI must NOT include ESP-IDF headers, so they build and test on
  the host.
- All hardware access goes through interfaces in `components/nmt_hal/` (headers
  still `hal/*.hpp`); `hal_mock/` provides a fake stimulator and synthetic CMAP
  data for host development. The directory is not `hal/` because ESP-IDF names
  components after their directory and has a core component called `hal`; ours
  would replace it. Never name a component after an ESP-IDF one.
- **Pulse width is bounded in hardware, never in software** (ADR-0001). The HAL
  exposes `fire_pulse(width_us)` — a one-shot with a width. Do not add a settable
  gate; that would let a CPU hang drive sustained DC into the patient.
- Cadence (500 ms between stimuli) is a software `esp_timer`. Width is a hardware
  one-shot.
- **Core algorithms are pure** (ADR-0002): arguments in, result out, no globals.
  Device state is one owned struct; the UI reads it by snapshot copy under a brief
  lock, never by direct reference.
- Stimulator output (`IStimulator::enable_output`) is on only in the stimulating
  states (`safety::output_allowed`), never between trains (ADR-0011).
- Any state can transition to FAULT: output disabled, stimulation disabled, alarm raised.
  **Faults latch** and are cleared only by clinician acknowledgement (ADR-0005).

## UI

- Mockup: Claude Design canvas "NMT Monitor UI Mockup"
  (https://claude.ai/artifact/SgNGFp2Lt87PK6oBho7Nu6), 1280x720 landscape. It
  predates ADR-0006 and ADR-0008: its Main and Settings screens still show a "× 0.80"
  multiplier, and its sizes are desktop pixels. Treat it as a layout sketch, not a spec.
- **Sizes come from millimetres and viewing distance, not pixels** (ADR-0008).
  Minimum font sizes: 77 px for TOF Count / facial TOF ratio / fault title, 46 px for
  secondary values, 32 px for labels and button text. Touch targets ≥ 116 px
  (10 mm), ≥ 58 px (5 mm) apart (§5.2.3).
- Fonts: IBM Plex Sans/Mono converted with `lv_font_conv` at fixed sizes by
  `components/ui/fonts/gen_fonts.sh`; must include Ω θ Δ × — · µ ≤ ≥ (Montserrat
  lacks Ω θ Δ). Plex Mono has no Greek at all, so the Mono fonts take Ω θ Δ from
  Plex Sans. A new size or weight means a new line in the script and a rerun.
- What a page shows is decided by pure, host-tested presenters (`monitor_model`,
  `menu_model`, `settings`); `ui::App` and the page classes only lay it out with
  LVGL. The UI asks for changes through `ui::Controller`; the device re-checks
  every value before applying it.
- LVGL 9.5 limits: no dashed box outlines (straight dashed lines are fine), letter
  spacing in whole px, icons from the symbol font or converted images.
- The simulator renders at 1280x720 in RGB565 and opens at the panel's physical
  size (it reads the Mac display's size from CoreGraphics); judge it that way.

## Repo layout

```
components/   tof, calib, safety, nmt_hal, hal_mock, ui,
              sim_device (simulated patient for sim/ and the demo firmware),
              shield (pure board/register definitions and math; the driver
              sources live here too), shield_acquisition (ADS122C04, AD5241,
              ShieldEmg), shield_stimulation (RMT pulse one-shot,
              ShieldStimulator; only the opt-in stim bench may link it),
              nmt_board (GPIO46/47 low, then VO4), nmt_bench_diag,
              ui_presentation (shared styling, fonts, widgets), verification
              (Test 14 recorder, PC link, preview), cmap (response
              peak-to-peak around one pulse), nmt_device (hardware-backed
              ui::Controller, measured mA -> code table capped at 89)
firmware/     ESP-IDF display firmware: SIMULATION (default),
              REAL_DIAGNOSTICS_NO_STIM (ADR-0017) or DEVICE_STIM (ADR-0024,
              firmware/build-device only; main/device_main.cpp)
verification/ ESP-IDF two-tab Monitor/Verification app: REAL_NO_STIM or DEMO
              (ADR-0018); Test 14 with the PC logger
tools/        PC logger, bench evidence and build-validation scripts (Python)
bench/        ESP-IDF bench firmware: serial commands that exercise each shield
              driver on its own. No UI, no clinical logic. Dummy loads only.
sim/          desktop LVGL simulator using SDL2
tests/        host unit tests (Unity 2.6.0, vendored in tests/vendor/unity);
              test_v19/21/22 are verification tests; reference/ holds the
              Test 21 Python reference (NumPy, own .venv) and its vectors
docs/adr/     architecture decision records
```

Each component's CMakeLists.txt supports both builds:
`if(ESP_PLATFORM)` -> idf_component_register, `else()` -> add_library.

## Build and test (host, macOS)

```
cmake -S tests -B tests/build
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
```

If configuring fails with `tapi error: malformed file ... unknown architecture
arm64e.x1`, the installed linker (ld-1267) is older than the macOS 27 SDK. Until
Xcode and the Command Line Tools are updated, build against the 26.5 SDK by
adding `-DCMAKE_OSX_SYSROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk`
to the first `cmake` line (same for `sim/`).

Simulator (needs `brew install sdl2 pkgconf`; downloads LVGL 9.5.0, pinned by SHA-256):

```
cmake -S sim -B sim/build
cmake --build sim/build
./sim/build/nmt_sim            # opens at the panel's physical size; --zoom 1 = full pixels
./sim/build/nmt_sim --page menu --snapshot out.bmp   # save a page as an image
```

Keys in the simulator: B blockade level, I impedance, F fault, A acknowledge.

## Build and flash (board)

ESP-IDF v5.5.5 is installed at `~/esp/esp-idf`; it builds fine with CMake 4.x.
Its Python environment was made for Python 3.12, and Homebrew's `python3` is
now 3.14, so the export script needs to be pointed at it:

```
export IDF_PYTHON_ENV_PATH=~/.espressif/python_env/idf5.5_py3.12_env
. ~/esp/esp-idf/export.sh
idf.py -C firmware build
idf.py -C firmware -p /dev/cu.usbmodem5C931595651 flash monitor   # Ctrl+] quits
```

`firmware/` defaults to `NMT_FIRMWARE_MODE=SIMULATION`: the real UI and core
logic driven by `sim_device`, as the simulator is. Both its modes exclude
`shield_acquisition` and `shield_stimulation`; use a separate build directory
per mode (README_INTEGRATION.md has the diagnostic profiles). The bench keys (B, I, F, A) are typed into the
serial monitor.

The combined device (stimulates; dummy loads only; `docs/DEVICE_STIM.md`):

```
idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build
idf.py -C firmware -B firmware/build-device -p /dev/cu.usbmodem5C931595651 flash monitor
```

CMake refuses DEVICE_STIM in any other build directory. Its sdkconfig is in
`firmware/build-device/` and adds `firmware/sdkconfig.defaults.device`
(task watchdog panic); the other modes are untouched.

`bench/` is where the shield drivers run. Type `help` at the `bench>` prompt;
the bring-up order is in the header of `bench/main/bench_main.cpp`. It has two
builds:

- **Default: no stimulation.** STIM_PULSE and STIM_OUTPUT_ENABLE are plain GPIOs
  held low, and the pulse generator is not linked. Scans, ADC and pot register
  tests, EMG sampling.
- **Stimulating, opt-in**: `-DNMT_BENCH_STIM=ON`, and CMake refuses it in any
  build directory but `bench/build-stim`. Adds `pulse`, `train`, `imp`, with pot
  codes capped at `kBenchMaxPulseCode` (≈ 5 mA nominal) until a measured table
  exists. **Resistive dummy loads on CN1 only, never a person.**

```
idf.py -C bench build                                   # no-stim
idf.py -C bench -p /dev/cu.usbmodem5C931595651 flash monitor
idf.py -C bench -B bench/build-stim -DNMT_BENCH_STIM=ON build   # stimulating
```

It creates both I²C buses itself because it does not link the BSP: the board
bus on GPIO7/8 (for scanning only) and the shield bus on GPIO28/29. It sends
nothing to the ADC until `adc_reset` passes. Bring-up runs at 100 kHz;
`emg_start` moves the ADC to 400 kHz, which 2000 SPS needs.

Settings live in `firmware/sdkconfig.defaults` (LVGL's equivalent of
`sim/lv_conf.h`; keep the two in step). `sdkconfig` is generated and ignored:
delete it after editing the defaults. The factory firmware is backed up in
`~/esp/backups/`.

## Signal processing workflow

Algorithms (filtering, artifact blanking, CMAP detection) are developed and
validated in MATLAB first, then ported to C++. MATLAB exports golden test vectors
(CSV); host unit tests must reproduce them within tolerance. The pure-core rule
(ADR-0002) is what makes this possible.

## Clinical logic

- **TOF count** = number of twitches above the detection threshold θ, counted
  position-independently, 0–4 (§5.7.11 Algorithm 1).
- **TOF ratio** = T4/T1, reported when T1 and T4 are both detectable. Carries a
  separate `ratio_valid` flag and is **not** clamped to [0,1] (ADR-0004).
- **θ is in millivolts.** The §5.7.8 variable table says mA; that is wrong.
- TOF timing: 4 pulses at 2 Hz (500 ms apart).
- Supramaximal calibration is mandatory before monitoring: ramp current until the
  response plateaus, then ×1.3 (§5.1.2, §5.7.11 Algorithm 2, corrected by ADR-0003).
- **No peripheral-equivalent ratio** (ADR-0016, supersedes ADR-0006). The device
  reports the facial TOF ratio as measured, headed "Facial TOF ratio", with "No
  peripheral equivalent" under it. No correction, no exponent setting. A facial
  0.90 does not show peripheral recovery; the alarm limit compares against the
  facial value. Do not add a correction without a cited source and an ADR.

## Status

- Done: `tof`, `calib`, `safety` (fault latch + TOF state machine),
  `nmt_hal` interfaces, `hal_mock`, `ui` (Monitor, Signal, Menu and settings
  pages, keypad entry, Fault), SDL simulator. 300 host unit test cases (27 programs) passing after the 2026-12-04 combined-firmware, Test 20 and Test 26 work, including Verification Plan Rev 3 Block A (Tests 19, 21, 22; label `verification`, evidence via `tests/run_verification_block_a.sh`).
  Demo firmware runs on the board (2026-10-26). Shield drivers and bench
  firmware written and built (2026-11-18), not yet run on the shield.
  Combined device firmware (DEVICE_STIM, ADR-0024) written and built
  2026-12-04: `cmap`, `nmt_device`, the calib operator-check flag, UI
  "Electrodes: not measured" and electrode confirmation; host-tested.
  **First smoke test on the board (2026-12-04): stopped at step 3**: boot and
  the fault path worked, but the EMG missed about 19 % of conversions, so
  calibration faulted `EmgHardware` (`docs/LAB_SESSION_2026-12-04.md`). Fix
  written, not yet run on the board: `RollingTrace` (the screen's EMG strip
  copies only new samples, so the acquisition lock is held briefly). Also
  added: health checked every 2 ms inside calibration and train waits
  (`Config::health_poll_ms`, Test 26's 10 ms), Test 26 injection keys
  1/2/3 (marker GPIO21) and Test 27 UI load key L (`docs/DEVICE_STIM.md`).
- Open:
  - θ 0.30 mV and Δ 0.20 mV set from bench noise (ADR-0023), provisional:
    re-derive from real CMAPs
  - Response window 3–20 ms, blanking 0–3 ms, 20 ms baseline (`cmap`):
    provisional
  - Signal quality indicator: required by §5.3.2/§5.3.3, undefined
  - PTC and DBS modes: required by §5.1.2, no algorithms specified
  - EMG DSP: 60 Hz notch + bandpass, MATLAB first
  - EMG noise floor is about 12 µV rms (at the old 97.5 gain; about 24 µV at 47.5) with inputs
    shorted to EMG_REF, about 2 µV with them on ISO_GND: likely pickup through
    EMG_REF's 1 MΩ. Accepted for now (ADR-0014)
  - Front-end gain **remeasured 2026-12-03: 47.5 ± 1.5** (ADR-0020), set in
    firmware; the 97.5 was 2× too high. First Test 14 run (at 97.5): FAIL,
    −44.8 %. Rerun at 47.5: FAIL, +12.4 % by the plan's raw peak-to-peak,
    but +0.5 % by sine fit: about 36 µV rms noise inflates max − min at
    1 mVpp. Test 14's method needs a decision (`docs/LAB_SESSION_2026-12-03.md`)
  - UI: calibration progress page; alarm sound; volume reaches no hardware yet
    (brightness is wired in the demo, not yet confirmed on the panel)
  - On the board: touch orientation under rotation, tearing, GT911 address
    across power cycles (ADR-0007 "To verify")
  - Rev 2 inputs: 30 Hz vs 60 fps (§5.7.10), memory table (§5.7.9), greyscale
    (§5.2.1), whether IEC 60601-1-8 applies (ADR-0008)
  - **Verification sample size reduced** (2026-12-03, lack of time): 5 per
    setting and 5 per attribute test instead of the plan's 30 and 59, factors
    recomputed for n = 5 (`docs/VERIFICATION_SAMPLE_SIZE.md`). Test 14 records
    5 windows (`Test14::kWindows`).
  - ~~Calibration clamps a ×1.3 target above 30 mA~~: now fails with
    `TargetOutOfRange` and faults as CalibrationNoPlateau (ADR-0019). A
    dedicated FaultCause and UI text are still open.
  - Shield bring-up with `bench/`. **Done 2026-11-24 (no-stim):** GPIO28/29
    wiring, both addresses and the ADC's identity, ADC input mapping (AIN2 =
    IMP_SENSE), pot write/readback, EMG sampling (**1952 SPS measured**, 0 missed,
    0 bus errors). Still open: J1 35/37 → GPIO46/47, EMG noise with inputs
    shorted, front-end gain, missed-sample rate, mA → pot table,
    impedance table (ADR-0010–0015 "To verify")
  - Shield hardware: **C42** (PA441 compensation, CC1–CC2) was under-rated and
    was **replaced 2026-11-24 with 68 pF, 200 V** (user-reported, visually
    checked). Its dielectric is not confirmed: a compensation capacitor should
    be C0G/NP0. Confirm the rails (TP9 ≈ +78 V, TP7 ≈ −15 V) and idle current
    after the rework before stimulating.
  - Shield test points as built: **TP1 = HOST_GND, TP2 = HOST_3V3**, the reverse
    of the schematic's labels (bench, 2026-11-24).
  - Not written, by decision (ADR-0021): impedance driver (`IImpedance`);
    wiring the drivers into a device build waits on ADR-0006
- Next: shield bring-up on the bench, remaining UI screens, CI
