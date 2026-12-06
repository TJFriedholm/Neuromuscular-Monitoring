# Lab session 2026-12-04: current table to 30 mA; Tests 12, 13, 14, 16A, 17, 18, 31, 32

Continues [LAB_SESSION_2026-12-03.md](LAB_SESSION_2026-12-03.md). Resistive
dummy load only, no person. Wiring: [hardware/STIM_BENCH_WIRING.md](hardware/STIM_BENCH_WIRING.md).
Raw data (gitignored): `verification-results/2026-12-03-stim/` (`session.log`,
`table-points.csv`) and `verification-results/2026-12-04-test12/test12.csv`.

## Summary of the day

**Verification results**

| Test | Result | Notes |
|---|---|---|
| 12 Stimulation current | **PASS** | 10, 20, 30 mA into 973 Ω; every interval inside ±2 mA |
| 13 Current vs load | **FAIL** | 973 Ω: 29.86 mA (pass). **514 Ω: 24.2 mA** (below 28). **2.000 kΩ: 32.4 mA** (above 32) |
| 14 EMG amplitude | **FAIL** | Team decision: +12.4 % by the plan's peak-to-peak method, caused by noise |
| 15, 25 Impedance | **FAIL, not performed** | Out of scope, ADR-0021 |
| 16A Rails | **FAIL** | +80 V rail at 73.4 V idle (limit 76–84 V) |
| 16B Isolation | **PASS** | Done 2026-12-03 |
| 17 Pulse width | **PASS** (deviation) | ±10 µs met at 200/250/300 µs; the 200 µs setting reads 196.8 µs, below the plan's 200 µs floor, accepted by the team |
| 18 Train timing | **PASS** (deviation) | All gaps 499.6–500.03 ms; one gap per train over 15 trains (the scope's cursors could not be used) |
| 19, 21, 22 Software logic | **PASS** | Host tests, Block A |
| 31a Gloves | **PASS, partial** | Single Ansell Microflex nitrile; double nitrile and latex not performed |
| 31b Saline, 31c incidental contact | To do | |
| 32 Touch geometry | **Export PASS; caliper check to do** | Rerun 2026-12-06 after the layout fix: 155 targets (incl. electrode confirmation), all ≥ 10 mm, 0 pairs < 5 mm; caliper check on the board still open |
| 20 Sampling rate | **Set up, not run** | Conversion marker on GPIO22 counted by the scope (U7 pin 14 superseded); device Monitoring; `TEST20_SAMPLING_RATE.md` (below) |
| DEVICE_STIM smoke test | **Stopped at step 3** | Boot and fault path OK; EMG misses about 19 % of samples, so calibration faults `EmgHardware` (below) |
| 23, 24, 26–30 | Not yet run | Blocked on the missed-sample fix; 26 and 27 also need test hooks in `device_main.cpp` |

**Other work**

- Bench cap lowered from 110 to **89** after measuring (code 89 = 29.86 mA;
  ADR-0022 amended). Host tests pass with it: 23/23 programs, 17/17 Python.
- **ADR-0021**: impedance out of scope for this build.
- **ADR-0023**: θ = 0.30 mV, Δ = 0.20 mV, calibration ramp 8 → 29 mA in
  3 mA steps, × 1.3, 250 µs. Provisional, set from the measured noise and
  the 30 mA ceiling, not from real CMAPs.
- **Combined device firmware (DEVICE_STIM, ADR-0024)** written from
  `docs/COMBINED_FIRMWARE_HANDOFF.md` in a second Claude Code session: built
  and host-tested (280 cases), not yet run on the board (next section).
- The board froze once, after the shield's 5 V was replugged, and needed a
  restart. Restart the board after every shield power cycle before sending
  pulses.

## Combined firmware: written and built, not yet run on the board

A second Claude Code session built the combined device firmware from
`docs/COMBINED_FIRMWARE_HANDOFF.md`. Decision record:
[ADR-0024](adr/0024-combined-device-build.md); build, log format and smoke
test: [DEVICE_STIM.md](DEVICE_STIM.md). **Uncommitted. Not yet flashed or run
on the board.**

**Build**

- `NMT_FIRMWARE_MODE=DEVICE_STIM`, the third `firmware/` mode and the only
  one that links the stimulator and EMG drivers:
  `idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build`
  **builds** (entry point `firmware/main/device_main.cpp`).
- CMake **refuses** the same mode in any other build directory (checked with
  `idf.py` and by a new host build-policy test).
- Its `sdkconfig` lives in `firmware/build-device/` and adds
  `firmware/sdkconfig.defaults.device`: task-watchdog panic, 3 s, both
  cores' idle tasks checked (Test 28). `firmware/sdkconfig` is untouched.
- SIMULATION, REAL_DIAGNOSTICS_NO_STIM, `verification/` and `bench/` keep
  their sources and dependency boundaries.

**New pure, host-tested code**

- **`cmap`**: the peak-to-peak response to one pulse. Baseline 20 ms before
  the pulse; 0–3 ms blanked (artifact); response window 3–20 ms. A missing or
  clipped sample makes the result invalid (NaN), never 0. All three timings
  are provisional, and there is **no filtering** (MATLAB first).
- **`nmt_device`**: the hardware-backed controller, replacing `sim_device`.
  It runs the same state machine, `calib::run` and `tof::compute`.
  - **Current table**: the measured points of 2026-12-03 (codes 5, 10, 15)
    and today (codes 21–89). Code 0 = 0 mA is the pot's zero, marked as not
    measured. Interpolation only, never extrapolation. It reproduces Test 12's
    codes: 10 mA → 35, 20 mA → 64, 29.86 mA → 89.
  - **Code 89 cap, enforced twice**: the table ends at 89, and
    `CappedStimulator` (the only mA → pot path) refuses anything above 89
    even from a table that goes higher.
  - **Sequence**: START → CheckElectrodes, waiting for the operator's
    **"Electrodes placed and checked"**. Then calibration, one 250 µs pulse
    per level with output enabled per pulse. Then a Train-of-Four every 10 s
    at 2 Hz, with the amplitude set once before the train and output enabled
    only for the train.
  - **Shared I²C bus**: the pot is written only before a pulse's baseline
    window (25 ms lead) and after the last response window.
  - **Faults**: every fault disables output first, then latches until
    acknowledged:
    - stimulator refusal or fault → `Stimulator`;
    - EMG not live, stale, or a gap or clipping in a window → `EmgHardware`;
    - calibration → `CalibrationNoResponse` or `CalibrationNoPlateau`;
    - anything else → `Internal`.
  - **Serial log**: `TRAIN` (time, train, mA, code, width, T1–T4 mV, count,
    ratio, missed samples, SPS), `CAL`, `CAL_RESULT`, `FAULT`, `STATE`.
    Keys: **S** status, **W** arms the watchdog test.
- **`calib`**: `Config::impedance_checked_by_operator`. The default (false)
  still enforces 500 Ω – 50 kΩ; only the device sets it. No fake impedance
  value is passed.
- **`hal_mock`**: disabling output now zeroes the mock's amplitude, as the
  real stimulator does.

**UI (presentation only)**

- The header reads **"Electrodes: not measured"** in a neutral grey.
- A **Check the electrodes** panel with a 640 × 116 px confirmation button
  replaces the Monitor page in CheckElectrodes.
- The Electrodes page shows "Not measured" with no value and no kΩ.
- A full-screen **"DUMMY LOAD ONLY – NOT FOR USE ON A PERSON"** notice must
  be dismissed ("Dummy load connected") before the UI can be used.
- These screens were rendered off-board and checked by eye.
- They coexist with this session's Test 32 layout edits (`kTileH` 171, the
  keypad's 231 px Cancel/Enter, the 116 px EMG strip). Both sets of changes
  are present in `app.cpp`, `widgets.hpp` and `page_monitor.cpp`.

**Tests**

- Host: **25/25 programs, 280 cases** (55 new):
  - `test_cmap` 17;
  - `test_device` 32 (start → confirm → calibrate → monitor, every fault
    cause, output only in allowed states, code ≤ 89 over a full run, stop
    mid-train);
  - 3 calib, 2 UI model, 1 hal_mock.
- Builds after the change: `sim`, `firmware` SIMULATION and DEVICE_STIM pass.
  REAL_DIAGNOSTICS_NO_STIM, `verification` (both modes), `bench` and
  `bench/build-stim`: see below.

**Decisions and findings**

- **Highest usable plateau is 20 mA, not 23.** Calibration's maximum is the
  table's top point, 29.86 mA, and the table never extrapolates. A plateau at
  23 mA asks for 1.3 × 23 = 29.9 mA, so it fails (TargetOutOfRange →
  `CalibrationNoPlateau`). ADR-0023 expected 23 mA to pass; ADR-0024 records
  the change.
- **The generator stays connected during stimulation** for the smoke test and
  Tests 23/24/27 (team decision, dummy loads only). Its trigger ground
  (HOST_GND) and output ground (CN1 pin 2, ISO_GND) are joined through the
  generator, as with the 2026-12-03 scope lead. Noted in
  `hardware/STIM_BENCH_WIRING.md`.
- **Signal generator: Keysight 33500B.** External trigger (rear Ext Trig),
  burst mode and trigger delay **still to be confirmed on the instrument**.
- With no generator, **tie CN1 pins 4, 5 and 6 to pin 2**, so the EMG inputs
  are not floating; otherwise the no-response smoke test may fault as
  `EmgHardware`.
- Known limits carried into the results:
  - the table is valid for about 1 kΩ only (Test 13: 24.2 mA into 514 Ω);
  - 200 and 300 µs use the 250 µs table;
  - no impedance measurement (ADR-0021).

### What follows from it

1. Finish checking that every existing build still builds.
2. Bench smoke test on dummy loads (`DEVICE_STIM.md`):
   1. boot;
   2. confirm the electrodes;
   3. calibrate with no EMG signal: expect a `CalibrationNoResponse` fault;
   4. with the 33500B triggered from STIM_PULSE (1 cycle, 200 Hz, 5 ms
      delay, about 200 mVpp into the Test 14 divider): calibration OK at
      14.3 mA and a TOF count of 4.
3. Rerun the Test 32 geometry export with the new confirmation page and
   notice.
4. Then Test 20 (set up, below), then 23, 24, 26, 27, 28, 29 and 30.

## Test 20, sampling rate: set up, not run

The plan counts the ADC's data-ready (DRDY) edges with an external
instrument; DRDY# (U7 pin 14, ADS122C04) has no connection on the frozen
shield. **Team decisions, 2026-12-04:**

- ~~Probe U7 pin 14 directly~~ **Superseded the same day:** no probe fine
  enough for the 0.65 mm pitch. The firmware outputs a **conversion marker on
  GPIO22** (key **M**), one pulse per conversion counted by the ADC's own
  counter (DCNT), and the RTB2000 counts the pulses over 10 s on its own
  timebase. Host side only, nothing on ISO_GND. A deviation: the firmware
  relays the count (`TEST20_SAMPLING_RATE.md`).
- Run with the device in **Monitoring**, trains every 10 s into the dummy
  load, the 33500B as in smoke-test Setup B: the pot shares the ADC's I²C bus,
  so this is normal operation and the worst case.

Firmware: DEVICE_STIM's new **R** key runs five back-to-back 10 s windows and
prints one `EMGWIN` line each (fresh conversions, `missed` from the ADC's own
conversion counter, bus errors, clipped). Pure bookkeeping in
`nmt_device/emg_window`, 8 host test cases (`test_emg_window`). Procedure,
analysis and pass criteria: [TEST20_SAMPLING_RATE.md](TEST20_SAMPLING_RATE.md).

To record with the result:

- **Deviation:** the raw sample sequence is not downloaded (about 20 kB/s,
  more than the serial console carries); the per-window DCNT missed count
  replaces it.
- **Deviation:** pulses relayed by the firmware from DCNT, not DRDY# edges
  (above).
- The 19 % missed conversions found in the smoke test (below) must be fixed
  first: Test 20 needs zero dropped samples in 5/5 windows.

## Setup

- Shield power: the team's 5 V adapter in the DC jack; board on USB (UART).
- Meter: **Amprobe AM-520** (CAT III 600 V), replacing the IDEAL 61-337.
- Load: 1 kΩ, 1 W, measured **973 Ω** (974 Ω on 2026-12-03 with the IDEAL).
- Rails to ISO_GND: TP5 5.03 V, **TP9 73.4 V** (74.5 V on USB yesterday: the
  low +80 V rail is not caused by USB power).
- Scope: R&S RTB24, Ch1 1:1 Pomona lead, red CN1 1, black CN1 2 (ISO_GND),
  5 V/div, trigger Ch1 rising 3 V, Normal; measurement Amplitude (top − base)
  and PW+. Clear Screen before each pulse from Test 12 pulse 4 on (an identical
  repeated reading was confirmed as a real, quantised value).

## Current table, extended to 30 mA (250 µs, 973 Ω)

| Code | mA | PW+ (µs) |
|---|---|---|
| 21 (repeat) | 5.69 | 249.78 |
| 30 | 8.46 | 248.76 |
| 37 | 10.68 | 248.07 |
| 55 | 16.92 | 248.04 |
| 63 | 19.79 | 247.49 |
| 75 | 24.37 | 246.97 |
| 85 | 28.20 | 246.92 |
| 89 | 29.86 | 246.77 |

**Not linear:** mA per code rises from 0.27 (codes 5–21) to 0.38 (85–89). A
quadratic fits all points within 1 %. The 2026-12-03 straight line
underestimated: code 110 would be about 40 mA, not 30. Cause not known.
Pulse width drifts slightly shorter with current (249.8 → 246.8 µs).

**Cap lowered from 110 to 89** (ADR-0022, as it required): code 89 = 29.86 mA;
code 90 would exceed 30 mA. Firmware reflashed and confirmed ("capped at 89").

## Test 12, stimulation current: PASS (n = 5, k = 6.598)

Commanded by pot code chosen from the table above (10 mA = 35, 20 mA = 64,
30 mA = 89), 250 µs, 973 Ω. Each pulse separately initiated (`pulse <code>
250`). I = Amplitude / 973 Ω.

| Setting | Pulses (mA) | Mean | x̄ ± 6.598 s | Limits | Result |
|---|---|---|---|---|---|
| 10 mA | 9.97, 9.97, 9.97, 9.97, 10.02 | 9.981 | 9.83 – 10.13 | 8 – 12 | **PASS** |
| 20 mA | 20.24, 20.09, 20.30, 20.35, 20.14 | 20.225 | 19.53 – 20.92 | 18 – 22 | **PASS** |
| 30 mA | 29.81, 29.86, 29.86, 29.86, 29.86 | 29.853 | 29.70 – 30.00 | 28 – 32 | **PASS** |

### Deviations from the plan as written (for the report)

1. **Reduced sample size:** 5 per setting (VERIFICATION_SAMPLE_SIZE.md).
2. **Single-ended measurement:** a 1:1 coax lead with its ground on ISO_GND,
   not a differential probe. Valid because the load's low side is ISO_GND.
3. **Current set by pot code** from a hand-recorded table, not through an
   approved `bench_evidence.py` calibration and `bench_run ... ma`; the table
   points and the test pulses are separate measurements.
4. **No scope export files** were saved; values were read from the scope's
   Amplitude measurement by the operator.
5. **Measurement uncertainty not yet stated:** scope DC gain accuracy
   (RTB24 datasheet) and the AM-520's resistance accuracy are still to be
   added. The 30 mA interval's upper end (30.00 mA) sits 2 mA inside its limit,
   so the result does not depend on them.
6. Current is measured from the pre-pulse level (Amplitude), so the
   0.43 mA idle DC current (2026-12-03) is excluded.

## Open

- +80 V rail at 73.4 V: Test 16A (±5 %) would fail. Investigate.
- Idle DC current 0.43 mA (ADR-0021 consequences).
- Current-vs-code curvature: cause unknown; the table must be measured, not
  extrapolated.
- Bench `ma` commands (`AmplitudeTable`) need these points entered via
  `bench_evidence.py` with saved evidence before use.

## Test 17, pulse width: PASS on ±10 µs and interval; 200 µs setting below 200 µs (team deviation)

30 mA (code 89), 973 Ω, 4-pulse trains at 2 Hz (`train 89 <width>`). One
pulse per train measured: the 4th, which the scope (Normal mode) holds after
the train. PW+ = width at 50 % amplitude. n = 5 per setting, t = 2.132.

| Setting | Pulses (µs) | Mean | x̄ ± 2.132 s | ±10 µs | Interval | Every pulse 200–300 µs |
|---|---|---|---|---|---|---|
| 200 µs | 196.73, 196.83, 196.77, 196.93, 196.85 | 196.82 | 196.66 – 196.99 | PASS | PASS | **not met** |
| 250 µs | 246.88, 246.81, 246.78, 246.81, 246.77 | 246.81 | 246.71 – 246.90 | PASS | PASS | PASS |
| 300 µs | 296.81, 296.84, 296.83, 296.77, 296.79 | 296.81 | 296.75 – 296.87 | PASS | PASS | PASS |

Every pulse is about 3.2 µs shorter than commanded at every setting: the
gate is exact, and the 50 % points of the 20 µs rise and fall edges sit
inside it.

**Team decision (2026-12-04):** the 200 µs setting is accepted on the ±10 µs
tolerance; the plan's separate "every pulse 200–300 µs" bound is not met there
(196.7–196.9 µs) and is **recorded as a deviation**, not as a pass. A reviewer
can apply it as written, in which case the 200 µs setting fails.

Further deviations: reduced n (5); one pulse per train (the 4th) rather than
all pulses; single-ended measurement; values read by the operator, no scope
exports.

## Test 18, train timing: PASS (with a method deviation)

30 mA (code 89), 250 µs, 973 Ω, `train 89 250` (4 pulses, 500 ms cadence).
"Default settings" are not given numerically in the plan; 30 mA / 250 µs is
the proposed default, **to be confirmed by the plan owner**. Scope C1 only
(C2 does not display), 200 ms/div, Peak Detect (417 kSa/s, 2.4 µs per
sample), Normal trigger on C1 rising 3 V, measurement **Period** (first full
period in the record). Evidence: `verification-results/2026-12-04-test18/test18.csv`.

| Gap | Trains | Readings (ms) | Mean | x̄ ± 2.776 s | Every gap 495–505 ms |
|---|---|---|---|---|---|
| 1 (pulse 1→2) | 1–5 | 499.624, 499.757, 499.643, 499.605, 499.643 | 499.654 | 499.489 – 499.820 | PASS |
| 2 (pulse 2→3) | 6–10 | 500.023 ×5 | 500.023 | 500.023 (s = 0) | PASS |
| 3 (pulse 3→4) | 11–15 | 500.023, 500.004, 500.004, 500.004, 500.023 | 500.012 | 499.983 – 500.040 | PASS |

Pulse count: trains 1, 3, 4, 5 showed **4 pulses** with the full train on
screen (train 2's count was not reported). The bench reported "4 of 4 pulses
fired" for every train sent. Acceptance on the first gap (x̄ ± 2.776 s within
495–505 ms) passes, and every gap read is within 495–505 ms.

Gap 1 is about 0.37 ms shorter than gaps 2 and 3. Well inside the limits;
likely the delay between starting the cadence timer and the first pulse.

**Deviations:**
- **One gap per train, 15 trains**, not all three gaps of each of 5 trains.
  The scope's cursors could not be turned on, and Period on a stopped
  record always reads the first period. Instead the time window was placed
  so the record started after pulse 1 (gap 2, window +250 ms … 2.25 s) or
  after pulse 2 (gap 3, window +750 ms … 2.75 s). Each gap position has
  5 readings; no train had all three gaps measured.
- "Exactly 4 pulses per train" was observed on screen only for gap-1 trains
  (4 of 5 reported); the gap-2/3 windows show 3 and 2 pulses by design.
- Identical repeated readings (500.023, 500.004) are the scope's sample
  quantisation; the screen was cleared before each train.
- Three trains were delivered but not captured (operator did not see a
  capture) and one setup capture was taken with the trigger centred
  (gap 1 = 499.624 ms); all four are listed in the CSV and not counted.
- n = 5, single-ended lead (as for Test 17), values read off the scope, no
  saved scope files, no independent logic analyser on STIM_PULSE.

## Test 16A, rail stability: FAIL (not run)

Team decision: reported as **FAIL** without the full procedure. The +80 V
rail (TP9 to ISO_GND) idles at **73.4 V** today (74.5 V on 2026-12-03),
below the ±5 % lower limit of 76.0 V before any stimulation, so every +80 V
reading would fail. The other rails at idle were in range on 2026-12-03:
−15.02 V (TP7), 5.00 V (TP5, ISO_5V), 3.226 V (TP6, ISO_3V3); 5.03 V on TP5
today. Rev 2 input: the LT8365 +80 V setpoint (or the spec's ±5 % on it).

## Test 14, EMG amplitude: FAIL (team decision)

Reported as **FAIL** on the 2026-12-03 rerun at gain 47.5: +12.4 % error by
the plan's raw peak-to-peak method. About 36 µV rms noise inflates max − min
at the 1 mVpp test amplitude; a sine fit gives +0.5 %, but the plan's method
is applied as written. Rev 2 input: front-end noise (EMG_REF pickup,
ADR-0014) and the test's amplitude method.

## Test 31, touchscreen

| Part | Status |
|---|---|
| 31a, single nitrile glove (**Ansell Microflex**) | **PASS** (team-reported, 2026-12-04) |
| 31a, double nitrile | **Not performed** |
| 31a, latex | **Not performed** (no latex gloves) |
| 31b, saline (droplet, film, gloved presses with fluid) | **To do** |
| 31c, incidental contact (tap < 0.5 s, palm, sleeve; hold-to-start control) | To do |

31a: one Ansell Microflex nitrile glove only; double nitrile and latex were
not tested, so 31a is a partial result. Details to add: firmware and build,
trials per glove (n = 5 per condition, VERIFICATION_SAMPLE_SIZE.md), buttons
pressed, and how presses were recorded (the plan asks for a touch-event log).

## Test 13, current vs load: FAIL (500 Ω low, 2 kΩ high)

30 mA (code 89), 250 µs, single pulses (`pulse 89 250`). Loads measured with
the Amprobe AM-520. I = Amplitude / R. n = 5 per load, k = 6.598, limits
28–32 mA. Evidence: `verification-results/2026-12-04-test13/test13.csv`.

| Load | Pulses (mA) | Mean | x̄ ± 6.598 s | Result |
|---|---|---|---|---|
| 973 Ω | 29.86 ×5 | 29.86 | 29.86 (s = 0) | **PASS** |
| 514 Ω | 24.41, 24.21, 24.31, 24.12, 24.12 | 24.23 | 23.41 – 25.05 | **FAIL** |
| 2.000 kΩ | 32.59, 32.39, 32.24, 32.59, 32.39 | 32.44 | 31.47 – 33.41 | **FAIL** |

- **The current depends on the load.** The same setting gives 29.9 mA into
  973 Ω but 24.2 mA into 514 Ω. The improved Howland source does not hold its
  current as the load changes (probably resistor mismatch, giving a finite
  output impedance). Rev 2 input. The table is valid near 1 kΩ only.
- **The error goes both ways:** 24.2 mA into 514 Ω, 29.9 mA into 973 Ω and
  32.4 mA into 2.000 kΩ. Every 2 kΩ pulse is above 32 mA (load about 65 V,
  inside the 73.4 V rail, so this is not compliance clipping).
- **2 kΩ measurement:** the 1:1 lead clipped (it shows at most 40 V), so a
  10:1 passive probe was used, tip on the CN1 pin 1 end and ground on the
  CN1 pin 2 end. Its first pulse read 87.8 V decaying to about 66 V: the probe
  was over-compensated (the Probe Comp square wave showed about 50 %
  overshoot). After the probe was compensated on the scope's Probe Comp
  output, the tops were flat. The trial pulses and one missed capture are in
  the CSV, not counted.
- **Excluded:** the first 514 Ω reading (12.397 V). The board stopped
  answering at that command after the shield's 5 V was replugged, so the
  pulse was not confirmed. The board was restarted; the reading is kept in
  the CSV but not counted.
- Deviations: single-ended 1:1 lead; values read off the scope; n = 5.

## Test 32, touch-target geometry: export PASS (2026-12-06), caliper check open

A geometry export was added to the simulator. `nmt_sim --geometry <csv>`
lists every touch target on every page (idle, measuring and fault, plus the
keypad), with size in mm at 11.56 px/mm. It checks ≥ 10 mm and ≥ 5 mm edge
to edge.

The first run gave 107 targets, **all ≥ 10 mm**, and **17 pairs closer than
5 mm**, all of them a body target directly above a footer button:

| Page | Too close | Gap |
|---|---|---|
| Monitor | EMG strip above START/Running, STOP and Menu | 3.1 mm |
| Menu | bottom tile row above Monitor and STOP | 3.5 mm |
| Stimulation | Recalibrate above Menu | 3.5 mm |
| Keypad | keys 2, 3 and 0 above Enter | 2.3–4.7 mm |

Fix started, in presentation only. The Monitor page still needs its top
padding reduced by 14 px.
- Menu tiles shortened from 189 to 171 px.
- The keypad's Cancel and Enter moved under the value panel: three rows of
  keys cannot fit a 5 mm gap above a footer button.
- The EMG strip is 116 px tall.

The fix was paused because the combined-firmware session is editing the same
files. After it lands: rerun the export, check the screens by eye, then
caliper-check five elements per screen on the board, which must agree within
0.5 mm. Evidence: `verification-results/2026-12-04-test32/geometry.csv`.

**Rerun, 2026-12-06** (not at the bench; simulator export only):

- Monitor page top padding 20 → 6 px (`page_monitor.cpp`), so the 116 px
  EMG strip ends 58 px (5.02 mm) above the footer buttons.
- The export now also covers DEVICE_STIM's operator confirmation state
  (CheckElectrodes with "Electrodes placed and checked", ADR-0021).
- Result: **155 targets, 0 under 10 mm, 0 pairs under 5 mm**. Closest pairs
  are exactly 58 px (5.02 mm): EMG strip and footer, Menu tile rows and
  footer. The confirmation button is 70 px (6.05 mm) above the footer.
- Checked by eye (Monitor, Menu, keypad, Stimulation at full pixels):
  nothing clipped or overlapping.
- Still open: **caliper check on the board** (5 elements per screen,
  within 0.5 mm of the export), with the DEVICE_STIM image that includes
  this fix.
- Noticed: the θ keypad still says "Provisional until bench values exist";
  since ADR-0023 the default comes from bench noise. Wording only, not
  changed.

## DEVICE_STIM smoke test: stopped at step 3 (EMG missed samples)

Image: `firmware/build-device/nmt_firmware.bin` built 14:00 (`17b6ab0-dirty`),
written with esptool (`idf.py flash` stalled on iCloud-evicted build files).
Setup A: 973 Ω on CN1 1–2, CN1 4/5/6 jumpered to CN1 2, 10:1 probe across the
load, no generator. Log: `verification-results/2026-12-04-smoke/session.log`.

| Step | Expected | Observed | |
|---|---|---|---|
| 1 Boot | Banner, table max 29.86 mA at code 89, EMG running, notice; Idle, "Electrodes: not measured"; `sps` near 1950 | All as expected except EMG: **fresh about 1570/s, missed about 19 %** | **Partial** |
| 1, first boot, about 2 min in Idle | EMG keeps running | **EMG stopped** (`emg_live=0`) after 2 I²C bus errors; **no fault raised in Idle** | **Finding** |
| 2 Confirm electrodes | Calibrating, confirmation panel, no pulses until pressed | As expected (`STATE CheckElectrodes`, then `Calibrate` after the press) | PASS |
| 3 No response | Eight `CAL` lines, `CalibrationNoResponse` | First pulse 8 mA, code 29, p2p 0.0043 mV; then `FAULT,EmgHardware,EMG window: missing or clipped sample`; `output=0`, `code=0` | **Not as expected**; fault path itself correct |

- The missed rate is the same on the static notice screen (19.7 % between
  13 and 33 s after boot, confirmed by the operator), so it is not screen
  rendering. Lead suspect (other session's code reading): the I²C and
  gptimer ISRs are allocated on core 0, with the display and device task,
  while the EMG worker runs on core 1, so each 400 µs poll stretches to about
  640 µs. The bench (no display) had 0 missed.
- The fault behaved correctly: latched, output disabled, pot at 0, an
  invalid window was not read as a zero response.
- Open decision: raise `EmgHardware` from any state, including Idle, when
  the EMG stops (behaviour change; ADR-0024).
