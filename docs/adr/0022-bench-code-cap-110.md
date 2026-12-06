# Bench stimulation code cap raised from 21 (to 110, then set at 89)

**Status:** accepted, 2026-12-04 (team decision).
**Supersedes:** the code-21 cap described in `docs/STIMULATION_READINESS.md`
("Preserved caps") and CLAUDE.md.
**Relates to:** ADR-0010 (0–30 mA), ADR-0011, ADR-0012, ADR-0019, ADR-0021;
`docs/LAB_SESSION_2026-12-03.md` (current table).

## Context

The stimulating bench refused pot codes above 21 until a measured table
existed. On 2026-12-03 the table was measured into a 974 Ω load at 250 µs:
codes 5, 10, 15, 21 gave 1.40, 2.69, 4.05, 5.77 mA, a straight line of
0.2733 mA per code through zero (R² 0.9995). Code 21 is 5.8 mA, not the
nominal 4.9 mA. Verification Tests 12, 13, 16A and 17 need 10, 20 and 30 mA.

## Decision

- `shield::kBenchMaxPulseCode` = **110**, about **30 mA** by the measured line
  (projected, not yet measured). `tools/bench_evidence.py` `CODE_CAP` matches.
- **One step, by team decision**, rather than the stepped raise proposed in
  `SESSION_SUMMARY_2026-12-03.md` §3.2. Pulses are still sent in increasing
  order (for example codes 30, 37, 55, 73, 90, 110), each measured before the
  next; stop if a point leaves the line by more than about 5 % or the pulse
  shape changes.
- Unchanged: the HAL's 30 mA limit, the 200–300 µs width limit, one or four
  pulses per command, output enabled only during a sequence, the stimulating
  bench only in `bench/build-stim`, **resistive dummy loads only**.

## Consequences

- The cap no longer protects against a typed code between 22 and 110: any of
  them can be sent. 110 is the ceiling.
- At 30 mA a stuck-on output puts 0.9 W into 1 kΩ and 1.8 W into 2 kΩ. Loads
  must be rated for that (Test 13: 2 kΩ ≥ 2 W).
- The pot can command about 70 mA at code 255; the cap is what keeps the bench
  at or under 30 mA. The PA441's current-limit resistor (R33, 20 Ω) is a
  backstop of roughly 35 mA, not yet confirmed in its datasheet.
- If code 110 measures above 30.5 mA, the cap is lowered to the code that
  gives 30 mA, and this ADR is amended.
- The device must still never be connected to a person (0.43 mA idle DC
  current, ADR-0021).

## Amendment, 2026-12-04: cap set at 89

Measured to 30 mA (LAB_SESSION_2026-12-04.md): the current rises faster than
linear, code 89 = 29.86 mA, and code 110 would be about 40 mA. As this ADR
required, `kBenchMaxPulseCode` is now **89** and `CODE_CAP` 89; the host test
checks the measured current at the cap is at most 30 mA
(`kBenchMaxPulseMeasuredMa`).
