# Front-end gain is 47.5, not 97.5

**Status:** accepted, 2026-12-03.
**Supersedes:** the 97.5 gain in ADR-0014 ("Scaling" and "Gain, measured 2026-11-24").
**Relates to:** ADR-0014, Verification Plan Rev 3 Test 14, `docs/LAB_SESSION_2026-12-03.md`.

## Context

ADR-0014 set the EMG scaling to ADC volts ÷ 97.5, from one scope reading on
2026-11-24. That is about twice the schematic's 50.2, and ADR-0014 put the
difference down to a gain resistor. On 2026-12-03 Test 14 read a 0.99 mVpp
reference as 0.55 mVpp (−44.8 %, FAIL), which is what a true gain near 50 gives
when the firmware divides by 97.5.

## Measurement (2026-12-03)

- Keysight 33500B, 100 Hz sine, HiZ, straight into CN1 pin 4; CN1 2/5/6 to the
  generator's ground. No divider.
- R&S RTB24 on the same node, 1:1, Average 64, **triggered externally from the
  generator's Sync**. Without the Sync trigger the averaged Vpp wandered 7–10 mV
  at a 10 mV input, because the trace did not lock; this is a likely cause of
  the 2026-11-24 error.
- The device's own ADC through the Test 14 recorder (5 windows, raw
  peak-to-peak with gain 97.5); actual gain = 97.5 × device ÷ scope.

| Input (scope, mVpp) | Device with 97.5 (mVpp) | Actual gain |
|---|---|---|
| 10.9–11.2 (generator 10.0) | 4.953 | 43–44 (48.3 against the generator setting) |
| 20.83 | 9.847 (median; one disturbed window at 11.62 excluded) | 46.1 |
| 30.38 | 14.735 | 47.3 |

The response is linear: device reading against generator setting is a straight
line through zero (fits 49.0–49.9). The scope reading at 10 mV is the least
certain (noise inflates an averaged peak-to-peak most at small signals); the
20 and 30 mV points agree within 3 %. The schematic's 50.2, less the filters'
roughly 3 % loss at 100 Hz, is about 48.7.

## Decision

`shield::kFrontEndGain` = **47.5**, uncertainty about **±1.5 (3 %)**. The Test 14
export writes `meta,gain,47.5` and the PC logger rejects any other value.

## Consequences

- Input range at the electrodes is about ±43 mV (was ±21 mV).
- The shorted-input noise in ADR-0014 (about 12 µV rms) was referred to the
  electrodes with 97.5; with 47.5 it is about 24 µV rms. To remeasure.
- ADR-0014's "one gain resistor is likely off (R8, R10, R11)" no longer follows:
  the gain matches the schematic. The resistor check is dropped.
- Test 14 is rerun with this gain. The 3 % gain uncertainty uses most of the
  ±5 % Test 14 limit; a better gain value needs a calibrated meter or a
  higher-amplitude point.
- Rev 2: specify the gain measurement method (Sync trigger, at least three
  amplitudes) in the verification plan.
