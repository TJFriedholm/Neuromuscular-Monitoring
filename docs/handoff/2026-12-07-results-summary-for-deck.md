# Verification results, 2026-12-07: summary for the deck agent

For: the Claude agent updating "Review 2.pptx". Use this file for **what the
results are**, and `docs/handoff/2026-12-07-review2-software-slides.md` for
**which slides to edit and how they should look** (layout rules, photo list,
slide-by-slide tables). Where the two differ, this file is newer.

Sources: `docs/LAB_SESSION_2026-12-07.md` (Tyler, bench), the teammate's home
test handoff (`NMT-Handoff-HomeTests-20261207.zip`, summarised below; the zip
itself is not in this repo), and `verification-results/2026-12-07-*`.
Do not invent numbers. Where a cell says "not run", leave it that way.

## Ground rules that apply to every result

- n = 5 per setting / 5 trials per attribute test (plan: 30 / 59), reduced for
  lack of time; limits unchanged (`docs/VERIFICATION_SAMPLE_SIZE.md`).
- Tyler's bench tests ran on the **combined device build** (DEVICE_STIM: real
  stimulation and real EMG) into a **972 Ω resistive dummy load** and a
  triggered signal generator. **No person was ever connected.** No photo or
  caption may suggest otherwise.
- The teammate's tests ran at home on the **simulation build** (real screens
  and touch, simulated patient, no shield).
- Where both ran the same test, the **team result** column below is the one to
  put on the slides.

## Results by test (Tests 17–33 touched today)

| Test | Owner / slide | Tyler, device build (12-07) | Teammate, simulation build (12-07) | **Team result** |
|---|---|---|---|---|
| 20 EMG sampling rate | Software | Rate 1951.5 Hz mean, lower bound 1949.2 Hz (limit ≥ 1000), scope count of the conversion marker (1.2 s captures, deviation from 10 s). Drops: 1 missed sample in 3 of 5 windows, then 2 of 5 (plan: 0 in 5/5) | — | **FAIL** (rate passes; fails on dropped samples) |
| 23 End-to-end ratio | Software | True ratio 1.00: 44 trains, mean 0.989, s 0.071, min–max 0.756–1.131, 11/44 outside ±0.05. Ratios 0.90/0.70/0.50/0.25 not performed (the generator cannot vary the four responses) | — | **FAIL** |
| 24 Result latency | Software | T4 → result on screen: 75.6, 76.8, 55.4, 59.6, 67.8 ms; mean 67.0, upper bound 87.3 ms (limit 1 s). Measured with a new screen-update marker (frame handed to the panel; the panel adds up to 33 ms) | — | **PASS** (deviation: no photodiode) |
| 26 Fault response | Software | 15/15 (3 fault types × 5): output off 2–3 ms after the fault in the log, about 1.6 ms on the scope (limit 10 ms); latched until acknowledge/reboot. HV fault type not performable (no HV fault signal; the +80 V rail cannot be switched) | — | **PASS** (with deviation: HV type not performed) |
| 27 Timing under UI load | Software | Width 247.88 µs mean (interval 247.64–248.13, limit 240–260); T1→T2 500.022 ms in all 5 trains (limit 495–505); count 4 every train, no fault. Load achieved about 14 full redraws/s and 3 touches/s (nominal 30 and 20) | — | **PASS** (deviation: lighter load than nominal) |
| 28 Safe start: forced hang | Software | 5/5: watchdog restart 3.9 s after the hang, every time; restarts in Idle, no pulses; scope shows the output-enable line dropping (photo) | FAIL: the simulation build's watchdog only warns, never restarts. Fix built, not tested. The device build already has the restart setting | **PASS** (device build) |
| 28 Safe start: power loss | Software | 5/5: output-enable dropped to 0 V at power loss and stayed low through power-up; no pulses until a new START | 5/5 PASS | **PASS** |
| 29 8-hour endurance | Software | — | PASS (8 h, TOF every 15 s) | **PASS** (simulation build) |
| 30 Display contents | Software | 6/6 on the real device: ratio, count, T1–T4, current, electrode status, alarm (operator checklist, 5 photos) | 6/6 PASS (skipped TOF on the dummy load) | **PASS** (device-build result replaces the simulation one) |
| 31a/b Gloves and saline | Human factors (AJ) | — | PASS (31a: single nitrile gloves; double nitrile and latex not tested) | **PASS** |
| 31c Incidental contact | Human factors (AJ) | — | FAIL as found: START starts on a single tap. A 1 s START hold fixed taps; a palm still started it 1/5. Not finished | **FAIL** (team decision) |
| 32 Touch target size | Human factors (AJ) | PASS: every target ≥ 10 mm and every gap ≥ 5 mm, checked on the board with a caliper set to 5 mm (current layout, fixed 12-06); 155 targets exported | FAIL on the Dec 3 source (before the layout fix) | **PASS** (current layout) |

Unchanged from earlier sessions (already in the slide handoff; listed so the
tally is complete): 17 PASS*, 18 PASS*, 19 PASS, 21 PASS, 22 PASS, 25 FAIL
(impedance out of scope, ADR-0021). Electrical, from 12-03/12-04: 14 FAIL
(noise), 15 FAIL (not performed, impedance), 16A FAIL, 13 FAIL, 12 PASS.

**Software tally (Tests 17–30): 11 pass / 3 fail / 0 not run** (fails: 20,
23, 25). This replaces the slide handoff's 9 / 2 / 3.

## New today: the EMG lost-sample problem is fixed

Use on the Analysis slide. Delete the slide handoff's "not yet run"
footnote: every software test has now run.

| When | Build | EMG samples lost | Effect |
|---|---|---|---|
| 12-04 | first device build | about 19 % | calibration faulted every time |
| 12-07 morning | screen-trace fix (12-06) | about 0.15 % at idle; hundreds per second with the Signal page open | a fault every few trains |
| 12-07 evening | final fix | 5 of 375,533 (0.001 %), **Signal page open throughout** | 13 trains in a row, no fault |
| 12-07, Test 20 | final fix, normal build | about 1 per 20,000 (0.005 %) | no faults; but Test 20 needs zero, so it fails |

Cause, in one line for a slide: the display driver pauses interrupts for about
2 ms on every redraw, longer than the ADC's 0.5 ms between samples. Fix: the
display now runs on one processor core and the EMG on the other.

## Photos

Unchanged: use the table in the slide handoff (all in
`verification-results/2026-12-07-test30/photos/`, plus the Test 28 and 26
scope captures in `verification-results/2026-12-07-test28-26/`). None shows a
person.

## For other presenters' slides (tell Tyler; do not edit them yourself)

- AJ (Human Factors): 31a/b PASS, 31c FAIL, 32 PASS (board check on the
  current layout; the earlier FAIL was on old source).
- Two team decisions are recorded only in the teammate's result files:
  "31c: palm/swipe contact counts" and "Test 30: TOF skipped on the dummy
  load (simulation build)". They should go into the verification plan.

## Analysis-slide additions (Tests 20 and 27)

| Parameter | n | Mean | Interval (mean ± t·s) | Limit |
|---|---|---|---|---|
| Pulse width under UI load (Test 27) | 5 | 247.88 µs | 247.64–248.13 | 240–260 |
| T1→T2 under UI load (Test 27) | 5 | 500.022 ms | s = 0 at scope resolution | 495–505 |
| EMG sampling rate (Test 20) | 5 | 1951.5 Hz | lower bound 1949.2 | ≥ 1000 |
| T4 → result on screen (Test 24) | 5 | 67.0 ms | upper bound 87.3 | ≤ 1000 |

Left-panel bullet: "Test 20 fails on drops only: about 1 lost sample per
20,000 (zero required); the rate is nearly twice the minimum."
Right-panel (corrective actions): "EMG: remove the remaining lost samples
(the ADC has no buffer and is read over I²C every 0.5 ms); then repeat
Test 20. Add a watchdog for the touchscreen task: a frozen screen was seen
once while wires were being moved, and the watchdog did not reset it."
