# Session summary 2026-12-03 and plan for the stimulation tests

Today's lab results and raw numbers are in
[LAB_SESSION_2026-12-03.md](LAB_SESSION_2026-12-03.md). This document
summarises the whole day and lists, test by test, what must be in place to run
the remaining tests **as written in Verification Plan Rev 3** (with the
reduced sample sizes of [VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md)).

## 1. What was done today

### Decisions

| Decision | Record |
|---|---|
| Tests 12–32 run with 5 samples per setting and 5 trials per attribute test (lack of time); factors recomputed for n = 5 | [VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md) |
| Test 29 (endurance): one 8 h run, reported pass or fail | same |
| Front-end gain is **47.5 ± 1.5**, not 97.5 | [ADR-0020](adr/0020-front-end-gain-47-5.md) |
| Stimulation tests are run at the plan's currents (10, 20, 30 mA), not at reduced current | this document, section 3 |

### Lab work (all with no stimulation)

| Item | Result |
|---|---|
| Test 16B, ground separation | **PASS**: OL in both polarities |
| Rails after the C42 rework | Checked, good (user-reported) |
| Test 14, first run (gain 97.5) | **FAIL**, −44.8 % (run `T14-20261203-09`) |
| Gain measurement (10, 20, 30 mVpp, scope triggered from the generator's Sync) | 43–44, 46.1, 47.3 → **47.5** chosen |
| Test 14 rerun (gain 47.5) | **FAIL**, +12.4 % by the plan's raw peak-to-peak (run `T14-20261203-10`) |

The rerun's failure is noise, not gain: a 100 Hz sine fit to the same samples
reads +0.4 to +0.5 % in every window. About 36 µV rms of noise widens each
window's max − min by about 0.12 mV at a 1 mVpp input.

### Software changes

- **Test 14 PC path made to work on hardware.** It had never completed before
  today. Fixes in `tools/pc_logger.py` (wait for boot, assert DTR, blank line
  before HELLO, paced sends) and `verification/main/main.cpp` (console UART
  driver, 16 KB worker stack, 50 ms settle before the recording window,
  receiver priority 6). Details in the lab-session defect table.
- **Reduced sample size in code.** `Test14::kWindows` = 5, `kToleranceK` =
  10.220; extract/analyse tools and their tests follow.
- **Test 14 analysis tool** (`tools/analyze_test14.py`) applies the plan's
  method to a saved export.
- **Gain 47.5** in `shield::kFrontEndGain`, the export's `meta,gain`, the
  logger's check and the host tests.
- Host tests: 23/23 programs pass; Python tests 37/37 pass. The verification
  app flashed on the board is ELF `f0e78037…52d7`.

Raw evidence (gitignored, kept on this computer):
`verification-results/2026-12-03-test14/` (runs 01–15, gain-01 to gain-03,
configs, logger logs).

## 2. Open items from today

1. **Test 14 cannot pass with raw peak-to-peak at 1 mVpp** while the noise is
   about 36 µV rms. As written, the test stays FAIL. Changing the method
   (filtered or fitted amplitude) or the amplitude would be a plan deviation
   and needs a team decision and an ADR. Finding the noise source (setup vs
   device) would inform that decision: one recording with the generator
   output off and all wiring unchanged.
2. **Occasional missed samples** (run 08: one 1 ms gap). Affects Tests 14 and 20.
3. **Meter accuracy for the divider** (IDEAL 61-337): the ±(1.5 % + 5 digits)
   used in the uncertainty is assumed. Confirm from the manual.
4. **Nothing proves GPIO46/47 reach the shield** (J1 pins 35/37). Needed before
   any stimulation test.

## 3. Running the stimulation tests as written

Tests 12, 13, 16A, 17 and 18 all deliver current into a resistive dummy load at
the plan's settings. **Never a person, never electrodes.** None of them can run
yet. The blockers below must be cleared **in this order**.

### 3.1 Prerequisites

| # | What | Why | Who / how |
|---|---|---|---|
| P1 | **A person with electrical experience present** for all stimulation work | The +80 V rail is on whenever the shield is powered (ADR-0011), whatever current is set. Probe and wiring mistakes can hurt the operator or damage the scope and shield | Instructor, TA or experienced teammate. They check the wiring before power-up |
| P2 | **The shield schematic** (NME_Shield_Board V1.0, EasyEDA export as PDF) in the repo | The CN1 pins for stimulation output and its return, the test points for +5 V, +3.3 V, +80 V and −15 V, and each rail's return are not recorded anywhere. They must not be guessed | Export from EasyEDA; save under `docs/hardware/` |
| P3 | **Measurement equipment rated for the isolated side** | The output floats on ISO_GND at up to about 80 V. An ordinary scope probe's ground clip ties it to earth and would bridge the isolation | Differential probe (≥ 100 V differential and common-mode) for the load voltage and for each rail. Logic analyser or a second scope channel on host-side GPIO46, ground to HOST_GND only |
| P4 | **Precision dummy loads, measured** | Tests 12, 16A, 17, 18: 1 kΩ. Test 13: 500 Ω, 1 kΩ, 2 kΩ. Actual resistance measured and recorded with the meter's accuracy | Resistors rated for the pulse (30 mA × 2 kΩ = 60 V; peak power 1.8 W for 300 µs, so ordinary 0.25 W parts are fine at this duty cycle; confirm their voltage rating) |
| P5 | **Rails and idle current confirmed after the C42 rework** (TP9 ≈ +78 V, TP7 ≈ −15 V) | C42 was replaced 2026-11-24; its dielectric is not confirmed | Already checked today (user-reported). Record values in the report |
| P6 | **GPIO46/47 reach J1 35/37 and the shield** | Unverified hardware path (CLAUDE.md "to verify") | Stim bench, code 0, scope on the host-side STIM_PULSE line while sending `pulse 0 250` |
| P7 | **A measured mA → pot-code table, then a decision to raise the code cap** | The bench refuses pot codes above **21** (about 4.9 mA *nominal*) until a measured table exists. The plan's 10/20/30 mA need about codes 43/86/129 *nominal*. Raising the cap changes a safety limit | See 3.2 |

### 3.2 Building the current table and raising the cap (P7)

1. Build and flash the stimulating bench (CMake only allows it in `bench/build-stim`):
   ```
   idf.py -C bench -B bench/build-stim -DNMT_BENCH_STIM=ON build
   idf.py -C bench -B bench/build-stim -p /dev/cu.usbmodem5C931595651 flash monitor
   ```
2. With the 1 kΩ load on the stimulation output (pins from P2), fire single
   250 µs pulses at codes 5, 10, 15 and 21. For each, measure the pulse voltage
   across the load with the differential probe; I = V / R.
3. Enter each point with `tools/bench_evidence.py`:
   `new-calibration` → `observe` (code, measured volts, uncertainty, scope
   export) → review → `compile-calibration`.
4. Check that current vs code is a straight line through these points. If it
   is not, stop and investigate before going higher.
5. **Raising the cap is a separate, explicit decision by the team**, recorded
   in a new ADR: `shield::kBenchMaxPulseCode` (`components/shield/include/shield/board.hpp`)
   goes up in steps (for example to about 10 mA, measure, then 20, then 30),
   with each step measured into the 1 kΩ load before the next. The
   HAL's 30 mA limit and the 200–300 µs width limit stay.
6. The finished table covers at least 10, 20 and 30 mA with measured points.
   Calibration measurements are **not** reused as verification data: each
   test below takes new measurements.

### 3.3 The tests, as written (n per VERIFICATION_SAMPLE_SIZE.md)

All use the stimulating bench (`bench_run` with kind `ma`), the 1 kΩ load
unless stated, and the differential probe across the load. Record for each:
firmware ELF hash, board, load IDs and measured resistance, instrument models
and accuracy, scope settings, every raw value and scope export.

| Test | Settings | Data | Pass criteria |
|---|---|---|---|
| **12** Stimulation current | 10, 20, 30 mA; 250 µs; 1 kΩ | 5 separately started single pulses per setting (15 total); I = V/R from the pulse amplitude | Every current within ±2 mA of the setting, and x̄ ± **6.598**·s within ±2 mA, each setting separately |
| **13** Current vs load | 30 mA; 250 µs; 500 Ω, 1 kΩ, 2 kΩ | 5 pulses per load (15 total). Disable output before changing loads. Same table and command for all three loads, no re-tuning | Every current 28–32 mA, and x̄ ± **6.598**·s within 28–32 mA, each load separately |
| **16A** Rails | 1 kΩ; trains of 4 pulses at 2 Hz, 30 mA, 250 µs; one train every 15 s | For each of +5, +3.3, +80, −15 V: 5 idle readings (just before a train) and 5 readings at the midpoint of the 4th pulse, plus each train's min/max. Save waveforms | Every reading, min, max, and x̄ ± **6.598**·s within ±5 % of nominal, each rail and condition separately |
| **17** Pulse width | 200, 250, 300 µs; 30 mA; 1 kΩ; in TOF trains | 5 pulses per setting, width at 50 % amplitude | x̄ ± **2.132**·s within 190–210 / 240–260 / 290–310 µs; each pulse within ±10 µs of its setting; every pulse 200–300 µs |
| **18** Train timing | Default settings (250 µs and the current are to be confirmed by the plan owner; the plan gives no numbers) | 5 trains; all 3 gaps of each; logic analyser on the trigger and scope on the delivered output | 5/5 trains have exactly 4 pulses; every gap 495–505 ms; x̄ ± **2.776**·s of the first gaps within 495–505 ms |

Test 16A also needs the rail test points and their returns from the schematic
(P2); four rails × two conditions need several isolated channels or repeated
runs.

### 3.4 Remaining tests and what each still needs

| Test | Blocked by |
|---|---|
| 14 | Section 2, item 1 (method vs noise) |
| 15 Impedance accuracy, 25 Impedance warning | Impedance driver (`IImpedance`) not written; needs the raw impedance characterisation on the stim bench first |
| 20 Sampling rate | The plan counts DRDY edges; DRDY is not wired out on the frozen shield. Needs a fixture or an approved deviation |
| 23 End-to-end ratio, 24 Latency, 30 Display contents | No device build yet joins real acquisition, stimulation and the display (the stimulate → measure → show path) |
| 26 Fault response, 28 Watchdog/safe start | Fault and hang injection hooks; the same joined device build |
| 27 Timing under UI load, 29 Endurance | The same joined device build plus a stress/endurance logger |
| 31 Touchscreen (gloves, saline) | Touch-event log in firmware; gloves, saline, mounting fixture |
| 32 Touch geometry | Export of every button's position and size on every screen; calipers |

## 4. Suggested order for the next sessions

1. **Before the lab:** export the schematic (P2); book a supervisor (P1);
   get a differential probe and the 500 Ω / 1 kΩ / 2 kΩ loads (P3, P4).
2. **Software, no lab needed:** Test 32 geometry export; touch-event log for
   Test 31.
3. **Lab, supervised:** P6 (GPIO path), then the table at codes ≤ 21 (3.2
   steps 1–4).
4. **Team decision + ADR:** raise the code cap in steps (3.2 step 5).
5. **Lab, supervised:** Tests 12, 17, 18, 13, then 16A.
6. Decide Test 14's method (section 2, item 1).
