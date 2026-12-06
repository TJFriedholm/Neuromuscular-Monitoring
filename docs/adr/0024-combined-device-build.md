# Combined device build: DEVICE_STIM

**Status:** accepted, 2026-12-04.
**Relates to:** ADR-0001, ADR-0005, ADR-0010, ADR-0011, ADR-0012, ADR-0014,
ADR-0017, ADR-0018, ADR-0019, ADR-0020, ADR-0021, ADR-0022, ADR-0023;
`docs/COMBINED_FIRMWARE_HANDOFF.md`.

## Context

Until now no build ran the touchscreen UI, the real stimulator and the real
EMG together. `firmware/` had SIMULATION and REAL_DIAGNOSTICS_NO_STIM (both
exclude the shield drivers, ADR-0017), `verification/` records EMG without
stimulating (ADR-0018), and only `bench/build-stim` could pulse, from a serial
console. Verification Tests 23, 24, 26, 27, 28, 29 and 30 need the whole
device.

## Decision

1. **A third mode of `firmware/`: `NMT_FIRMWARE_MODE=DEVICE_STIM`.** CMake
   accepts it only in `firmware/build-device` and refuses it in any other build
   directory, the same gate as `bench/build-stim`:

   ```
   idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build
   ```

   Only this mode sets `NMT_CMAKE_ALLOW_STIMULATION=ON` and links
   `shield_stimulation` and `shield_acquisition`. Its `sdkconfig` lives in the
   build directory (not `firmware/sdkconfig`) and adds
   `firmware/sdkconfig.defaults.device` (task-watchdog panic), so the other
   modes' configuration is not touched. The entry point is
   `firmware/main/device_main.cpp`.
2. **The existing modes are unchanged.** SIMULATION and
   REAL_DIAGNOSTICS_NO_STIM keep their sources, dependency closure and
   `nmt_assert_no_stimulation()` check. `verification/` and `bench/` are not
   modified.
3. **New pure components, host-tested:**
   - `cmap`: the peak-to-peak response to one pulse (baseline 20 ms before the
     pulse, 0–3 ms blanked, response window 3–20 ms, all provisional named
     constants). Any missing, clipped or too-few sample in the baseline or
     response window makes the result **invalid**, and an invalid result's
     amplitude is NaN, never 0. **No filtering**: a notch or bandpass goes
     through MATLAB and golden vectors first.
   - `nmt_device`: the hardware-backed `ui::Controller`. It runs the same
     `safety::TofStateMachine`, `calib::run` and `tof::compute` as
     `sim_device`, against `hal::IStimulator` and a sample-indexed EMG stream.
     The ESP-IDF part is only `firmware/main/device_main.cpp`.
4. **Amplitude: the measured table, capped at code 89.** `nmt_device`'s table
   holds the points measured into 973–974 Ω at 250 µs
   (`LAB_SESSION_2026-12-03.md`: codes 5, 10, 15;
   `LAB_SESSION_2026-12-04.md`: codes 21 to 89) plus code 0 = 0 mA, which is
   the pot's zero and **not** a measured point. mA → code interpolates between
   points and never extrapolates. The cap is enforced twice: the table's top
   point is code 89 (29.86 mA), and `device::CappedStimulator`, the only path
   from mA to the pot, refuses any code above `device::kMaxPulseCode` (89,
   equal to `shield::kBenchMaxPulseCode`, ADR-0022). `ShieldStimulator` is given
   an empty table, so its own mA path refuses everything.
5. **Impedance per ADR-0021.** No measurement and no alarm. The CheckElectrodes
   step waits for the on-screen **"Electrodes placed and checked"**
   confirmation and then raises `ElectrodesOk`; `ElectrodesBad` is never
   raised. The header reads "Electrodes: not measured" in a neutral tone.
   `calib::run` would reject the missing impedance value, so `calib::Config`
   gains `impedance_checked_by_operator` (default **false**: the
   500 Ω – 50 kΩ window is still enforced). The device sets it to true, and it
   is the only caller that does. No fabricated impedance value is passed.
6. **Values from ADR-0023.** θ 0.30 mV (default, adjustable), Δ 0.20 mV
   (fixed), ramp 8 → 29 mA in 3 mA steps, margin 1.3, i_max 30 mA, one pulse
   per level, 250 µs default width.
7. **Sequencing on the shared shield bus.** The pot (0x2C) and the ADC (0x40)
   share GPIO28/29. The device task is the only writer of the pot, the EMG task
   the only reader of the ADC. The pot is written only before a pulse's
   baseline window (amplitude set, then at least 25 ms before the first pulse)
   and after the last response window has closed (output disabled, pot to 0).
   Missed samples are counted per train from `EmgStats::missed` and logged.
8. **Output only in output-allowed states.** Output is enabled for one
   calibration pulse at a time, and for a train from StimT1 to the end of T4's
   response window; it is disabled before the state machine leaves StimT4.
   Every fault disables output (OUTPUT_ENABLE low, then pot 0).
9. **Fault mapping.** Stimulator refusal or `faulted()` → `Stimulator`; EMG not
   live, stale, missing or clipped samples in a window, or no measured sample
   rate → `EmgHardware`; calibration NoResponse → `CalibrationNoResponse`;
   NoPlateau and TargetOutOfRange → `CalibrationNoPlateau` (ADR-0019);
   InvalidInput, a code above the cap or any other invariant →
   `Internal`. Acknowledging a fault does not clear `ShieldStimulator`'s own
   latch: a stimulator trip needs a reboot.
   **Amended 2026-12-04 (Test 26):** calibration and trains wait with the
   output enabled, so the device now checks `faulted()` and EMG `live()` at
   least every `Config::health_poll_ms` = 2 ms inside every wait, not only
   between steps or at the next pulse (up to 500 ms later). A fault between
   pulses therefore disables the output within the 10 ms of Test 26
   (host-tested). The firmware glue gained test-only injection keys (1, 2,
   3, marker GPIO21) and a UI load mode (L) for Tests 26 and 27; they act at
   the driver interfaces and cannot enable the output.
10. **Dummy loads only.** The startup screen, the serial log and the README
    state that this build is for resistive dummy loads on CN1 and a signal
    generator on the EMG inputs, never a person. The startup screen must be
    dismissed before the UI can be used.

## Consequences

- The table is valid for about 1 kΩ only. Into 514 Ω, code 89 gave about
  24.2 mA (Test 13). The device does not compensate per load; the delivered
  current depends on the load.
- calib's `i_max_ma` is the table's top, **29.86 mA**, not 30. ADR-0023
  expected a plateau at 23 mA to be usable (×1.3 = 29.9 mA), but 29.9 mA is
  above the highest measured point, and the table never extrapolates. So a
  plateau at 23 mA or above fails with TargetOutOfRange
  (`CalibrationNoPlateau`), and the highest usable plateau is 20 mA (26 mA).
- The table was measured at 250 µs. Pulse widths of 200 and 300 µs use the
  same table (the source is a current source; Test 17 ran code 89 at all three
  widths), but no amplitude was measured at those widths.
- Pulse ↔ sample alignment uses the EMG sample counter at the moment of the
  pulse, as the bench does. The ADC's conversion in progress and its digital
  filter put the true pulse time within about ±1–2 samples of that index; the
  3 ms blanking covers it.
- The response window, blanking and baseline lengths are provisional. With no
  filtering, 60 Hz pickup adds to the measured peak-to-peak.
- A hung device task trips the task watchdog (panic, reset). On reset
  GPIO46/47 return to inputs and the ISO7720F outputs default low; Test 28
  must confirm this on the scope. A hung EMG task either starves the idle task
  on core 1 (watchdog) or stops fresh samples, which the next train reports as
  `EmgHardware`.
- Still open, not solved here: 60 Hz notch and bandpass (MATLAB first); θ and
  Δ from real CMAPs; signal quality indicator (§5.3.2); PTC and DBS; alarm
  sound hardware; current regulation against load (Test 13); the +80 V rail at
  73.4 V (Test 16A); the 0.43 mA idle DC current.
