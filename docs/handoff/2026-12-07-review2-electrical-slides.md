# Handoff: fill the Electrical testing slides in "Review 2.pptx"

For: the agent that edits the deck. Companion to
`2026-12-07-review2-software-slides.md` (same layout rules). Source data:
`docs/LAB_SESSION_2026-12-04.md`, `docs/LAB_SESSION_2026-12-03.md`,
`docs/SESSION_SUMMARY_2026-12-03.md`, `docs/VERIFICATION_SAMPLE_SIZE.md`.
Prepared 2026-12-07. Every number below is from those files. Do not invent results.

## Scope

These are Vinh's slides (Element 3: Electrical, Tests 12–16). Edit only the two
empty ones:

| PDF page | Title | Current state | Action |
|---|---|---|---|
| 37 | Testing and Plans Results - Electrical | Empty | Fill |
| 38 | Testing and Plans Analysis - Electrical | Empty | Fill |

Pages 35 (Overview) and 36 (Demonstration) are already filled. Do not change them,
but see "Mismatches" at the end.

## Layout rules

As in the software handoff: copy the Mechanical slides (pages 32–33): navy table
header, green **PASS**, red **FAIL**, light-blue rounded panels. Keep the navy
"Vinh" presenter box at bottom centre and keep content clear of it. ≤ 9 table
rows per slide. Footnote on both slides: "n = 5 per setting (plan: 30), reduced for
lack of time; limits unchanged."

## Tests not run

Every electrical test has a recorded result, so there are no blank rows. Two FAILs
were not run to the full procedure. Label them honestly in the result cell, as below:

- **15**: "Not performed: impedance out of scope for this build". Status FAIL.
- **16A**: "+80 V rail 73.4 V at idle, below the 76 V limit; full procedure not run".
  Status FAIL. The rail fails before any stimulation, so the team reported FAIL
  without running the 5 idle + 5 stimulation readings per rail.

---

## Slide 37: Results - Electrical

| Test | Verification item | Recorded result | Status |
|---|---|---|---|
| 12 | Stimulation current | 9.98 / 20.23 / 29.85 mA for 10 / 20 / 30 mA into 973 Ω (limit ±2 mA) | **PASS** |
| 13 | Current vs load (30 mA) | 973 Ω: 29.86 mA; 514 Ω: 24.23 mA; 2.000 kΩ: 32.44 mA (limit 28–32) | **FAIL** |
| 14 | EMG amplitude accuracy | 1 mVpp, 100 Hz input: +12.4 % mean error (limit ±5 %) | **FAIL** |
| 15 | Impedance accuracy | Not performed: impedance out of scope for this build | **FAIL** |
| 16A | Supply rails | +80 V rail 73.4 V at idle (limit 76–84); 5.03 V, 3.23 V, −15.02 V in range | **FAIL** |
| 16B | Ground separation | OL (open) in both probe directions, unpowered | **PASS** |

Tally line: **2 pass / 4 fail.**

## Slide 38: Analysis - Electrical

**Table:**

| Parameter | n | Mean | Interval (mean ± k·s) | Limit |
|---|---|---|---|---|
| Current, 10 mA | 5 | 9.98 mA | 9.83–10.13 | 8–12 |
| Current, 20 mA | 5 | 20.23 mA | 19.53–20.92 | 18–22 |
| Current, 30 mA | 5 | 29.85 mA | 29.70–30.00 | 28–32 |
| 30 mA into 514 Ω | 5 | 24.23 mA | 23.41–25.05 | 28–32 |
| 30 mA into 2.000 kΩ | 5 | 32.44 mA | 31.47–33.41 | 28–32 |
| EMG amplitude error | 5 | +12.36 % | +4.20 to +20.53 % | −5 to +5 % |

Note under the table: "k = 6.598 for current (95 % confidence, 99 % coverage) and
10.220 for EMG (99 %, 99 %), n = 5. Current = pulse voltage ÷ measured load.
EMG reference 1.007 mVpp from a measured divider."

**Left panel: "What the failures mean"**
- **13:** the current changes with the load: 24 mA into 514 Ω, 32 mA into 2 kΩ.
  The current source does not hold its current as a true constant-current source
  would. The current table is valid near 1 kΩ only.
- **14:** the gain is correct (a sine fit to the same data gives +0.5 %). The
  plan's raw peak-to-peak method also counts about 36 µV rms of noise, which adds
  about 0.12 mV at a 1 mV test signal.
- **16A:** the +80 V converter's output is set too low (73.4 V on the 5 V adapter,
  74.5 V on USB).
- **15:** impedance measurement was taken out of this build.

**Right panel: "Corrective actions (Rev 2)"**
- Current source: match the resistors to raise its output impedance; repeat Test 13.
- EMG: find the noise source; revise Test 14's amplitude method or test amplitude.
- Adjust the +80 V converter's setpoint; repeat Test 16A.
- Add impedance measurement (Tests 15, 25).

Optional, if there is room (a safety finding; ask Vinh first): "With output
disabled, 0.43 mA DC flows through the load. Harmless into a resistor, not
acceptable on a person: the device is used on dummy loads only. Rev 2: DC
blocking at the output."

---

## Mismatches on Vinh's filled slides (do NOT change; tell Tyler/Vinh)

1. **Pages 35/36, Test 16A:** page 35 says rails are checked "at idle and during
   stimulation", page 36 says idle only. Only idle was measured; the results slide
   above says so.
2. **Page 35, Test 14** says "compare EMG amplitudes"; the test input was 1 mVpp at
   100 Hz through a 9.92 kΩ / 97.6 Ω divider. Add it if Vinh wants the detail.
