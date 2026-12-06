# Handoff: build the combined device firmware

Written 2026-12-04 for a Claude Code instance working in this repo. Read
`CLAUDE.md` first; it wins over anything here except the spec and the ADRs.

## Goal

One ESP-IDF firmware that runs the **real** device: touchscreen UI, real
stimulation (`shield_stimulation`) and real EMG (`shield_acquisition`), driving
the existing pure core (`tof`, `calib`, `safety`). It replaces `sim_device` with
a hardware-backed controller. It is what Verification Tests 23, 24, 26, 27, 28,
29 and 30 run on. Those tests come **after** this work and verify it; they are
not prerequisites.

## Hard constraints (do not relax)

- **Never connected to a person.** Resistive dummy loads on CN1 pins 1–2, and
  a signal generator on the EMG inputs. Say so in the build's README and
  startup log line.
- Shield hardware is frozen (V1.0). Every deviation is an ADR.
- Pulse width is bounded in hardware (`fire_pulse(width_us)`, a one-shot).
  Never add a settable gate (ADR-0001, ADR-0012).
- Output enabled only in `safety::output_allowed` states, never between trains
  (ADR-0011). Faults latch and are cleared only by acknowledgement (ADR-0005).
- 0–30 mA (ADR-0010). **Pot code never above 89** (ADR-0022): enforce it in the
  device path as well as by the 30 mA limit, with a host test.
- Core logic and UI stay free of ESP-IDF headers. New logic goes in pure,
  host-tested components; the ESP-IDF glue only wires them.
- Do not change the existing `firmware/` modes (SIMULATION,
  REAL_DIAGNOSTICS_NO_STIM), `verification/`, or `bench/` behaviour
  (ADR-0017, ADR-0018). Keep their dependency boundaries: they must still not
  link `shield_stimulation`.
- Pin exact versions; do not touch the frozen SDK, component or config versions.
- The user commits and pushes; **do not commit or push unless asked**.
- No impedance (ADR-0021): no measurement, no alarm, no ohms on screen.

## Decided values (ADR-0023)

- θ = **0.30 mV** and Δ = **0.20 mV**, both input-referred (ADC V ÷ 47.5), peak to peak.
- Ramp: 8 → 29 mA in 3 mA steps, margin 1.3, i_max 30 mA, 1 pulse per level.
- Pulse width 250 µs.

## Measured current table (973 Ω, 250 µs; LAB_SESSION_2026-12-04.md)

| Code | 0 | 21 | 30 | 37 | 55 | 63 | 75 | 85 | 89 |
|---|---|---|---|---|---|---|---|---|---|
| mA | 0 | 5.69 | 8.46 | 10.68 | 16.92 | 19.79 | 24.37 | 28.20 | 29.86 |

These points are also from 2026-12-03 (974 Ω): code 5 = 1.40 mA, 10 = 2.69,
15 = 4.05. The curve is non-linear. Use `shield::AmplitudeTable` with these
measured points, interpolate only between them, and never extrapolate. Code 0
→ 0 mA is the pot's zero, not a measured point; mark it as such.

Known limit (Test 13): into 514 Ω, code 89 gives about 24.2 mA, not 30. The
table is valid for about 1 kΩ only. Do not compensate per load. Record it in the
build's README.

## What exists

| Piece | Where | Notes |
|---|---|---|
| TOF count/ratio | `components/tof` | `tof::compute(amps_mv[4], theta_mv)` |
| Calibration ramp | `components/calib` | `calib::run(cfg, impedance_ohm, baseline, n, measure, ctx)`; the measure callback fires one pulse and returns p-p mV |
| State machine, faults | `components/safety` | `State` Idle → CheckElectrodes → Calibrate → Ready → … → Fault; `FaultCause` |
| UI | `components/ui` | Talks to a `ui::Controller` (start, stop, recalibrate, acknowledge_fault, set, set_volume); shows a `Snapshot` |
| Simulated controller | `components/sim_device` | **The model to copy**: same Controller, same snapshot discipline, fake patient |
| Stimulator driver | `components/shield_stimulation` (`ShieldStimulator`, RMT one-shot) | Tested on the bench, 2026-12-03/04 |
| EMG driver | `components/shield_acquisition` (`ShieldEmg`) | about 1950 SPS polled; `docs/EMG_ACQUISITION.md` covers ownership, staleness and freshness |
| Pulse ↔ EMG sample index | `nmt_bench_diag` (`sequence`, `calibrated_code`); the bench prints "at EMG sample N" | Reuse the alignment approach |
| Board init | `components/nmt_board` | GPIO46/47 low, then VO4 at 3.3 V; any failure stops startup |
| Firmware mode gate | `firmware/CMakeLists.txt` (`NMT_FIRMWARE_MODE`) | Pattern for a new mode; `bench/` shows the refuse-unless-build-dir gate for stimulation |

## Work, in order

Each step: host unit tests first where the code is pure (the `tdd` skill
fits), then the ESP-IDF glue. Run the host suite after each step
(`cmake --build tests/build && ctest --test-dir tests/build`).

1. **ADR-0024: combined device build.** Record:
   - the new mode (suggested `NMT_FIRMWARE_MODE=DEVICE_STIM`, allowed only in
     `firmware/build-device`, refused elsewhere, like `bench/build-stim`);
   - that the existing modes are unchanged;
   - the measured-table source and the code-89 cap;
   - impedance per ADR-0021;
   - the dummy-load-only rule.
2. **Pure response measurement** (new component, e.g. `cmap`):
   - **inputs:** the EMG samples around one pulse, the pulse's sample index,
     the sample rate and the gain;
   - **output:** the p-p amplitude in mV at the electrodes, plus a validity
     flag;
   - **baseline:** the mean of the 20 ms before the pulse;
   - **blanking:** ignore 0–3 ms after the pulse (stimulus artifact);
   - **response window:** 3–20 ms;
   - **invalid** when there are missing or stale samples, clipping in the
     window, or not enough samples. An invalid result must never read as a
     zero response;
   - **no filtering in v1.** The project rule is that any filter (notch,
     bandpass) goes through MATLAB with golden vectors first, so leave it as an
     open item.

   Make the window limits named constants and note that they're provisional.
   Host tests use synthetic pulses: CMAP shape, artifact, noise, clipping, gaps.
3. **Hardware-backed controller** (e.g. `components/device`, pure core plus a
   thin ESP-IDF part). It implements `ui::Controller` and publishes `Snapshot`s
   the way `sim_device` does:
   - **Start** goes to CheckElectrodes, which waits for the on-screen
     "Electrodes placed and checked" confirmation (ADR-0021 decision 3), then
     raises ElectrodesOk. `ElectrodesBad` is never raised.
   - **Calibrate** runs `calib::run` with the ADR-0023 config. The `measure`
     callback:
     1. sets the amplitude (table → code ≤ 89);
     2. enables output;
     3. fires one 250 µs pulse;
     4. gets the amplitude from step 2's response measurement;
     5. disables output.

     `calib::run` needs an impedance value and rejects NaN. ADR-0021 says
     there is no measurement, so do **not** pass a fabricated "good" number
     silently. Add an explicit, host-tested way to skip the impedance gate in
     `calib` (for example a `Config` flag `impedance_checked_by_operator`),
     documented in ADR-0024, with a test showing that the default still
     enforces the window.
   - **Monitoring:**
     - a 4-pulse train at 2 Hz on the `esp_timer` cadence;
     - amplitude set **once per train, before** it;
     - output enabled only for the train;
     - four amplitudes → `tof::compute` with θ → the state machine → snapshot;
     - TOF repeat interval as in `sim_device` / the settings.
   - **Faults** (latched):
     - stimulator errors or `faulted()` → `Stimulator`;
     - EMG start failure, stale or missing data during a train window →
       `EmgHardware`;
     - calibration results → `CalibrationNoResponse` / `CalibrationNoPlateau`
       (TargetOutOfRange also goes to NoPlateau, ADR-0019);
     - `InvalidInput` or an invariant failure → `Internal`.

     Every fault path: output disabled, pot to 0, PULSE low. Test this with
     `hal_mock`.
4. **I²C bus sharing.** The pot (0x2C) and the ADC (0x40) share the shield bus
   on GPIO28/29. Use one owner: the driver's bus lock is not a timing guarantee.
   - Write the pot only between trains or before a calibration pulse, never
     inside a response window.
   - Count missed/stale samples around each train with the existing
     `shield::timing` counters, and expose them on the serial log.
5. **UI changes (presentation only):**
   - the electrode status reads "Electrodes: not measured" (neutral tone);
   - the CheckElectrodes step shows the operator confirmation button (sizes
     per ADR-0008);
   - a "DUMMY LOAD ONLY – NOT FOR USE ON A PERSON" banner or startup screen.

   No impedance values anywhere.
6. **Watchdog** (for Test 28): the task watchdog on the stimulation and EMG
   tasks. A hang must leave the output disabled, so check what the one-shot and
   ENABLE do on reset; the ISO7720F outputs default low. Startup always comes
   up with output disabled and in Idle.
7. **Firmware app:** the new mode in `firmware/` (or a separate app directory
   if cleaner; say which in ADR-0024). It links `shield_stimulation` and
   `shield_acquisition`, uses the BSP's display and touch, and has a serial log
   line per train (time, code, four amplitudes, count, ratio, missed samples)
   for Tests 23, 24 and 27.
8. **Docs:**
   - a README section for the new build: how to build, flash and wire, and the
     dummy-load warning;
   - CLAUDE.md status and layout lines;
   - CONTEXT.md if new terms are introduced.

## Done means

- The host suite passes, including new tests for the response measurement, the
  device controller against `hal_mock` (start → confirm → calibrate → monitor,
  every fault cause, output only in allowed states, code ≤ 89), and the calib
  impedance-skip flag.
- The existing builds still build: `firmware` (both modes), `verification`,
  `bench`, `bench/build-stim`, and `sim`.
- `idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build`
  succeeds, and the same command is refused in any other build directory.
- A short bench smoke test plan is written for the user to run:
  1. boot;
  2. confirm electrodes;
  3. calibration into the 973 Ω with no EMG signal → `CalibrationNoResponse`
     fault (expected with no response);
  4. with a triggered generator response → calibration Ok and a TOF count on
     screen.

## Bench setup the verification tests will need (tell the user early)

The EMG input needs a CMAP-like burst after each pulse:
- a signal generator in **burst mode, externally triggered** from STIM_PULSE
  (Waveshare header pin 35 / GPIO46, HOST_GND);
- its output goes through the Test 14 divider into CN1 pins 4/5/6;
- its ground goes to CN1 pin 2 only, as in Test 14.

Ask the user to confirm the generator has an external trigger and burst mode.
Also confirm with the user (who has no electrical background, so give simple
steps) before anything is wired.

## Open items to leave visible, not to solve silently

- 60 Hz notch and bandpass (MATLAB first).
- θ/Δ re-derivation from real CMAPs (ADR-0023).
- Signal quality indicator (§5.3.2).
- PTC/DBS.
- Alarm sound hardware.
- Current regulation vs load (Test 13).
- +80 V rail at 73.4 V (Test 16A).
- 0.43 mA idle DC current.
