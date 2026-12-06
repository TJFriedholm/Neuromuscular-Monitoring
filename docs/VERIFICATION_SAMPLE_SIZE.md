# Reduced verification sample size: 5 per setting, 5 per attribute test

**Decided:** 2026-12-03, by the team.
**Deviates from:** Verification Plan Rev 3, Table 2 (sample sizes and
statistical factors) and the matching Table 3 entries.

## Decision

**Due to a lack of time, verification Tests 12–32 are run with 5 samples per
setting and 5 trials per attribute test**, instead of the plan's 30 per
setting and 59 per attribute test. Acceptance limits are unchanged. Each
statistical factor is recomputed for n = 5 so that the plan's confidence and
coverage levels still hold; the intervals are wider as a result.

The full plan would take about 20–30 hours of lab time (7–8 sessions). At 5 per
setting it is about 10–16 hours (4 sessions), most of it calibration and setup.

## What changes, test by test

Variable tests keep the plan's form, x̄ ± factor·s, with the factor for n = 5
(4 degrees of freedom). Attribute tests still allow zero failures; 5 of 5 shows
much less reliability than 59 of 59.

| Test | Plan (Rev 3) | This verification |
|---|---|---|
| 12 Stimulation current | 30 per setting, k = 3.355 | **5 per setting** (10, 20, 30 mA), k = **6.598** (95 % confidence, 99 % coverage) |
| 13 Current vs load | 30 per load, k = 3.355 | **5 per load**, k = **6.598** |
| 14 EMG amplitude | 30 one-second windows, k = 3.743 | **5 windows**, k = **10.220** (99 %, 99 %) |
| 15 Impedance | 30 per resistor, k = 3.743 | **Not performed: FAIL, out of scope** (ADR-0021) |
| 16A Rails | 30 per rail per condition, k = 3.355 | **5 per rail per condition**, k = **6.598** |
| 17 Pulse width | 30 per setting, t = 1.699 | **5 per setting**, t = **2.132** (α = 0.10, two-sided) |
| 18 Train timing | 30 trains, t = 2.045; 30/30 trains with 4 pulses | **5 trains**, t = **2.776** (α = 0.05, two-sided); 5/5 |
| 20 Sampling rate | 30 ten-second windows, t = 1.699 | **5 windows**, t = **2.132** (α = 0.05, one-sided); 0 dropped in 5/5 |
| 23 End-to-end ratio | 30 per level, t = 1.699 | **5 per level** (5 levels), t = **2.132** |
| 24 Display latency | 30 cycles, t = 1.699; video on 5 | **5 cycles**, t = **2.132**; video on all 5 |
| 25 Impedance warning | 59 per load | **Not performed: FAIL, out of scope** (ADR-0021) |
| 26 Fault response | 59 per fault type | **5 per fault type** |
| 27 Timing under load | 30 pulses, 30 trains, t = 2.045 | **5 pulses, 5 trains**, t = **2.776** |
| 28 Watchdog / start-up | 59 power cycles + 59 hangs | **5 + 5** |
| 29 Endurance | 3 eight-hour runs, 3/3 must pass | **1 eight-hour run**, reported as pass or fail |
| 31 Touchscreen | 59 per condition | **5 per condition** |

**Unchanged:**
- 16B: one check, both probe polarities.
- 19, 21, 22: deterministic unit tests, already automated (Block A).
- 30, 32: inspections of every item.

## Where the factors come from

- **k (Tests 12–16A):** the exact two-sided normal tolerance factor for
  n = 5, computed numerically. The same method reproduces the plan's n = 30
  values (3.355 and 3.743), which is the check that it matches the plan's
  definition.
- **t:** Student's t with 4 degrees of freedom at the plan's α for each test:
  2.132 one-sided at 0.05 or two-sided at 0.10, and 2.776 two-sided at 0.05.
- **Attribute tests, zero failures:** n trials with no failure show reliability
  R at confidence C when R ≥ (1 − C)^(1/n). For 5 of 5 that is **≥ 54.9 % at
  95 % confidence** (Tests 18, 25, 28, 31) and **≥ 63.1 % at 90 %** (Test 26),
  against the plan's ≥ 95 % from 59 of 59.
- **Test 29:** one run is a single observation. A pass shows the device
  completed one 8 h run under the plan's conditions; it supports no
  statistical claim about repeat runs. The run length (8 h), cadence (TOF
  every 15 s) and acceptance criteria are unchanged, and a short run is
  still not a substitute.

## Consequences

- With factors of 6.6 and 10.2, a variable test can fail on scatter that would
  pass at n = 30. Example: at ±5 % (Test 14), the standard deviation must be
  below about 0.5 % even with zero mean error.
- Test 29 saves about 16 hours of running time but gives one result, not
  three. A FAIL is reported as a FAIL; there is no rerun to replace it.
- 5 of 5 attribute trials show a fault or warning works, not that it is
  reliable. Reports must give the reliability actually shown (55 % or 63 %),
  not the plan's 95 %.
- Every report states the reduced sample size and this reason, and points to
  this document.
- The plan revision for the class should change Table 2 and Table 3 to match,
  or record this as a deviation in each report.

## In the code

- `verification::Test14::kWindows` is 5 and `kToleranceK` is 10.220.
  Exports carry `meta,windows,5`.
- `tools/extract_test14.py` expects 5 windows and rejects an export recorded
  with a different count.
- `tools/analyze_test14.py` applies Test 14 at n = 5, k = 10.220, and prints
  the reduced sample size on every report.
