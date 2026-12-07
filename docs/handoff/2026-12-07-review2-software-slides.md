# Handoff: fill the Software testing slides in "Review 2.pptx"

For: the agent that edits the deck. Source data: `docs/LAB_SESSION_2026-12-07.md`
(updated 2026-12-07 evening, after the bench session), `docs/LAB_SESSION_2026-12-04.md`,
`docs/LAB_SESSION_2026-12-03.md`, `docs/VERIFICATION_SAMPLE_SIZE.md`,
`docs/TEST20_SAMPLING_RATE.md`, `verification-results/block-a-2026-12-03T090515-b352fbe4e9ee/`.
Prepared 2026-12-07. Every number below is from those files. Do not invent results.

## Scope

Edit only these four slides (Tyler's section, "Element 4: Software / Testing"):

| PDF page | Title | Current state | Action |
|---|---|---|---|
| 40 | Testing and Plans Overview - Software | Holds a **copy of the Mechanical tests (1–11)** and the text "Outputs = inputs" | Replace the whole body |
| 41 | Testing and Plans Demonstration - Software | Empty; its subtitle says "Software" where the others give the presenter's name | Fill; change the subtitle to "Tyler" |
| 42 | Testing and Plans Results - Software | Empty | Fill |
| 43 | Testing and Plans Analysis - Software | Empty | Fill |

Do not touch the other presenters' slides (AJ, Hasan, Vinh). Tests 12–16 are Vinh's
(Electrical) and Tests 31–33 are AJ's (Human Factors). **Software = Tests 17–30.**

## Layout rules (match the deck)

- Copy the layout of the Mechanical slides (pages 30–33): grey breadcrumb "Testing"
  top left, bold title, presenter name under it, light-blue rounded panels, navy
  table header, green **PASS** and red **FAIL** in the status column.
- **The navy rounded box labelled "Tyler" at bottom centre is a presenter tag.**
  Keep it, and keep content clear of it. On the Mechanical slides it covers part of
  the text; avoid that here.
- Use ≤ 9 table rows per slide. Short phrases, no paragraphs.
- On every slide with results, add a footnote: "n = 5 per setting / 5 trials per
  attribute test (plan: 30 / 59), reduced for lack of time; limits unchanged."

## How to handle tests that have not run

Every software test has now run (2026-12-07); no "not yet run" rows or
footnote are needed.

Do not write "PASS expected", and do not fill in projected values.

---

## Slide 40: Overview - Software

Replace the mechanical text with three panels plus an analysis bar, as on page 35:

**Pulse & timing | Tests 17, 18, 27**
- 17: Pulse width at 200, 250, 300 µs
- 18: Four pulses, 500 ms apart
- 27: Same timing with the screen and touch busy

**Logic & signal | Tests 19–23**
- 19: Accept 0–30 mA, reject anything outside
- 20: EMG sampled at ≥ 1000 per second, none dropped
- 21: TOF ratio and count against an independent Python reference
- 22: Every state × every event of the state machine
- 23: End-to-end ratio from known injected signals

**Safety & display | Tests 24–26, 28–30**
- 24: Result on screen < 1 s after the 4th pulse
- 25: Electrode impedance warning
- 26: Fault turns the output off ≤ 10 ms, latches
- 28: Safe start after power loss or a hang
- 29: 8-hour run, TOF every 15 s
- 30: Required items on the display

Analysis bar: "Analysis: deterministic tests (19, 21, 22) must pass 100 %; timing
tests use mean ± t·s inside the limits (n = 5); safety tests are pass/fail with
zero failures."

## Slide 41: Demonstration - Software

Three panels, as on page 36:

**Host tests (Tests 19, 21, 22)**
Run automatically on a laptop with one script, which saves a report with the code
version. Test 21 compares the firmware with 298 cases from a separate Python (NumPy)
program.

**Bench: pulse & timing (Tests 17, 18)**
Board drives a 973 Ω dummy load at 30 mA. Oscilloscope reads pulse width at half
amplitude, and the time between pulses.

**Combined device (Tests 20, 23–30)**
Touchscreen device with real stimulation and EMG, into dummy loads and a signal
generator only. A scope counts the ADC's conversions for Test 20.

Photos: page 17/36 already has the stimulation bench photo (scope with a pulse).
Use that one, or leave a placeholder labelled "photo: Tyler to add". **No person
may appear connected to the device:** it is dummy-load only.

## Photos to place (from Tyler, 2026-12-07)

All in `verification-results/2026-12-07-test30/photos/`. Use only these files.
None shows a person connected to the device.

| File | Shows | Use on |
|---|---|---|
| `monitor-page-result.jpg` | Monitor page, Monitoring: Facial TOF ratio 1.09 "Suspect", No peripheral equivalent, Twitch count 4, T1–T4 bars, EMG strip, Electrodes: not measured | Slide 41 "Combined device" panel (main photo) |
| `bench-setup-enable-drop-stim-fault.jpg` | Bench: scope with ENABLE dropping after an injected fault, breadboard dummy load, device showing "Stimulator hardware fault" | Slide 41 or 42 (Test 26 evidence) |
| `fault-screen-emg.jpg` | Fault screen: "Stimulation stopped / EMG amplifier not responding", Acknowledge fault | Slide 42, Test 30 (alarm item) or Test 26 |
| `stimulation-page-current.jpg` | Stimulation page: Pulse width 250 µs, Operating current 14.3 mA | Slide 42, Test 30 (current item) |
| `signal-page-t1-t4.jpg` | Signal page: EMG trace, T1–T4 1.73 / 1.78 / 1.78 / 1.81 mV | Slide 42, Test 30 (T1–T4 item) |

Also available: the Test 28 capture
`verification-results/2026-12-07-test28-26/test28-trial4-enable.jpg` (ENABLE high
during the forced hang, then low after the restart) and the close-up Test 26
capture `test26-type1-trial1.jpg`. Captions short, e.g. "Injected fault:
output off in about 1.6 ms (limit 10 ms)".

Note for the caption of `monitor-page-result.jpg`: 1.09 with "Suspect" is
expected on this bench: the true ratio is 1.00 and noise moves single
twitches (Test 23); a ratio above 1 is flagged, not clamped (ADR-0004).

Pages 5, 9, 18, 39 are other filled slides: do not change them; tell Tyler
`monitor-page-result.jpg` can replace the outdated "Peripheral-equivalent ratio"
screenshot (item 1 below).

## Slide 42: Results - Software

| Test | Verification item | Recorded result | Status |
|---|---|---|---|
| 17 | Pulse width | 196.8 / 246.8 / 296.8 µs for 200 / 250 / 300 µs (all within ±10 µs) | **PASS*** |
| 18 | TOF train timing | Every gap 499.6–500.0 ms (limit 495–505); 4 pulses per train | **PASS*** |
| 19 | Current range | 8/8: 0, 0.1, 20, 29.9, 30 mA accepted; −1, 30.1, 100 mA rejected, output unchanged | **PASS** |
| 20 | EMG sampling rate | Rate 1951.5 Hz (lower bound 1949.2, limit ≥ 1000); 1 missed sample in 3 of 5 windows (zero required) | **FAIL** |
| 21 | TOF algorithm | 298/298 reference cases: ratio within 0.001, same count | **PASS** |
| 22 | State machine | All 144 state × event pairs (12 × 12) correct; fault from every state latches | **PASS** |
| 23 | End-to-end ratio | True ratio 1.00: 44 trains, mean 0.989, 11/44 outside ±0.05; other ratios not performed | **FAIL** |
| 24 | Result latency | 4th pulse → result on screen 55–77 ms, mean 67 ms (limit 1 s) | **PASS*** |
| 25 | Impedance warning | Not performed: impedance is out of scope for this build | **FAIL** |

Second table, or the same table continued on a split slide if 9 rows is the limit:

| Test | Verification item | Recorded result | Status |
|---|---|---|---|
| 26 | Fault response | 15/15 (3 fault types × 5): output off 2–3 ms after the fault (limit 10 ms), stays latched | **PASS*** |
| 27 | Timing under UI load | Width 247.9 µs, T1→T2 500.0 ms, count 4 every train, with the screen fully loaded | **PASS*** |
| 28 | Watchdog / safe start | Forced hang 5/5: restart after 3.9 s, output off; power loss 5/5: output stays off | **PASS** |
| 29 | 8-hour endurance | 8 h run completed (team, simulation build) | **PASS*** |
| 30 | Display contents | 6/6 on screen: ratio, count, T1–T4, current, electrode status, alarm | **PASS*** |

Footnote for the asterisks: "* Passed with a recorded deviation; see Analysis."
Tally: **11 pass / 3 fail / 0 not run** (Tests 17–30; 25 counted as FAIL; see `2026-12-07-results-summary-for-deck.md`).

If there is room, add one line: "Test 32 (AJ): 155 touch targets exported, every one
≥ 10 mm and every gap ≥ 5 mm; checked on the board: PASS." Only if AJ's slide does
not already cover it.

## Slide 43: Analysis - Software

**Table** (as on page 33):

| Parameter | n | Mean | Interval (mean ± t·s) | Limit |
|---|---|---|---|---|
| Pulse width 200 µs | 5 | 196.82 µs | 196.66–196.99 | 190–210 |
| Pulse width 250 µs | 5 | 246.81 µs | 246.71–246.90 | 240–260 |
| Pulse width 300 µs | 5 | 296.81 µs | 296.75–296.87 | 290–310 |
| Pulse interval (1st gap) | 5 | 499.65 ms | 499.49–499.82 | 495–505 |
| TOF reference cases | 298 | — | max error ≤ 0.001 | ≤ 0.001, 100 % |
| Fault → output off (Test 26) | 15 | 2.9 ms | max 3 ms (log); about 1.6 ms on the scope | ≤ 10 ms |
| Ratio at true 1.00 (Test 23) | 44 | 0.989 | 0.868–1.110 (±1.699 s) | 0.95–1.05 |

Note under the table: "t = 2.132 (pulse width, α = 0.10) and 2.776 (interval,
α = 0.05), 4 degrees of freedom."

**Left panel: "11 pass / 3 fail"**
- Logic tests (19, 21, 22) pass 100 %, as required.
- Every pulse is about 3 µs short: the switch is exact, but the output edges take
  20 µs. At 200 µs this is below the plan's 200 µs floor; the team accepted it on
  the ±10 µs tolerance and recorded the deviation.
- Test 18 measured one gap per train (15 trains) because the scope's cursors were
  unavailable.
- Test 23 fails on noise, not the algorithm: single responses vary 1.6–1.9 mV
  (no 60 Hz filter yet). The ratio maths passed Test 21.
- Test 26: the HV fault type cannot be injected (the +80 V rail has no fault
  signal and cannot be switched). Test 29 ran on the simulation build. Test 30:
  current and T1–T4 values are one page from the main screen.
- Test 25 fails: impedance measurement was taken out of this build.

**Right panel: "Corrective actions"**
- EMG: add 60 Hz notch and bandpass filtering, then repeat Test 23 with a
  generator that can make four different responses.
- Done 12/07: display and EMG on separate cores; lost EMG samples from
  hundreds per second to about 1 per 20,000. Still not zero (Test 20): remove
  the rest, then repeat Test 20.
- Rev 2: add impedance measurement (Tests 15, 25); faster output edges or a
  wider pulse-width limit.

---

## Things noticed on Tyler's other slides (do NOT change; tell Tyler)

These slides are not empty, so they are outside this task. Report them back:

1. **Pages 5, 9, 18, 39 (and the photo on 13):** the UI screenshot shows a
   "Peripheral-equivalent ratio 0.76" and "Facial 0.87 n 2.0". The firmware no
   longer does this (ADR-0016): it shows "Facial TOF ratio" with "No peripheral
   equivalent" under it. Page 3 also lists "raw + corrected TOF ratios" as a
   requirement. A current screenshot can be made with
   `./sim/build/nmt_sim --snapshot out.bmp`.
2. **Page 19:** says "C on ESP-IDF v5.5"; the firmware is **C++17**. "Hardware
   Abstraction mock-up" undersells it: the HAL has both a mock and real shield
   drivers now.
3. **Page 18:** the page number shows "28" on a slide that is not slide 28.
