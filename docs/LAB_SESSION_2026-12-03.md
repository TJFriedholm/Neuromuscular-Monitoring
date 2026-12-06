# Lab session 2026-12-03: Test 16B, rails, Test 14, gain check, Test 14 rerun

Operator TJF. Shield NME_Shield V1.0, board ESP32-P4 (v3.2), host macOS.
Raw evidence (gitignored): `verification-results/2026-12-03-test14/`.
Sample sizes per `docs/VERIFICATION_SAMPLE_SIZE.md` (5 windows, k = 10.220).

## Results

| Item | Result |
|---|---|
| Test 16B, ground separation | OL in both polarities (user-reported). PASS |
| Rails after C42 rework | Checked, good (user-reported) |
| Test 14, EMG amplitude accuracy (gain 97.5) | **FAIL**, −44.8 %: run `T14-20261203-09` (folder `run-14`), complete, 5/5 windows, saved and acknowledged |
| Gain measurement (not a plan test) | **47.5 ± 1.5**, set in firmware (ADR-0020) |
| Test 14 rerun (gain 47.5) | **FAIL**, +12.4 %: run `T14-20261203-10` (folder `run-15`), complete, 5/5 windows. A sine fit to the same data gives +0.5 %: the excess is noise in the raw peak-to-peak |

### Test 14 (run-14)

- Source: Keysight 33500B, sine 100 Hz, 103.0 mVpp, HiZ, into a 9.92 kΩ / 97.6 Ω
  divider (measured with IDEAL 61-337); CN1 pin 4 = divider middle, CN1 2/5/6
  = divider bottom.
- Reference: 101.88 mVpp at the divider top (R&S RTB24, 1:1, Average 64,
  50 mV/div) × 0.009743 = **0.9926 mVpp**, uncertainty ±0.032 mVpp (3.2 %; uses
  an assumed meter spec of ±(1.5 % + 5 digits), to confirm from the manual).
- Device, raw peak-to-peak with gain 97.5: 0.5505, 0.5441, 0.5441, 0.5501,
  0.5523 mVpp. Mean error −44.77 %, s = 0.388 %, interval [−48.74 %, −40.81 %]
  against ±5 %. FAIL.
- Report: `run-14/analysis/report.txt`, `results.json`.

### Gain check (gain-01)

- Same wiring, CN1 pin 4 moved to the divider top: generator 10.00 mVpp straight
  into pin 4. Scope at the same node, Ext trigger from the generator's Sync
  (without it the averaged Vpp wandered 7–10 mV because the trigger did not lock).
- Scope: 10.9–11.2 mVpp. Device: 4.957, 4.943, 4.950, 4.953, 4.954 mVpp.
- Device ÷ actual = 0.442–0.454, so actual gain = 97.5 × that = **43–44**.
- Test 14 implies about 54 (97.5 × 0.555); its 1 mVpp peak-to-peak is
  inflated by noise. Taken together: the gain is about 43–50, near the
  schematic's 50.2, and the 2026-11-24 value of 97.5 (ADR-0014) is likely about
  2× too high.

### Gain measurement (gain-02, gain-03) and decision

- Same direct injection and Sync trigger, at 20 and 30 mVpp (scope 20.832 and
  30.383 mVpp). Device with gain 97.5: 9.847 mVpp (median; window 3 disturbed
  at 11.62, excluded) and 14.735 mVpp, so actual gain 46.1 and 47.3.
- Linear through zero against the generator setting (fits 49.0–49.9).
- Decision (TJF): **47.5 ± 1.5**. `shield::kFrontEndGain`, the export's
  `meta,gain` and the logger's check changed; ADR-0020. Host tests 23/23 and
  Python 37/37 pass. New ELF `f0e78037…52d7`.

### Test 14 rerun (run-15)

- Wiring as run-14. Generator 103 mVpp; scope at the divider top 103.38 mVpp
  (1:1, Average 128, Ext trigger from Sync, 20 mV/div) × 0.009743 =
  **1.0072 mVpp**, ±0.032 mVpp.
- Device, raw peak-to-peak with gain 47.5: 1.1342, 1.1415, 1.1192, 1.1319,
  1.1318 mVpp. Mean error **+12.36 %**, s = 0.799 %, interval
  [+4.20 %, +20.53 %] against ±5 %. **FAIL** (plan method).
- Diagnostic only, not the plan method: a least-squares 100 Hz sine fit per
  window gives 1.0115–1.0126 mVpp, **+0.42 to +0.54 %**, with about 36 µV rms
  left over. That noise widens each window's max − min by about 0.12 mV. The
  gain is right; at 1 mVpp the plan's raw peak-to-peak measures noise as well
  as signal.
- Report: `run-15/analysis/report.txt`.

## Defects found and fixed (all uncommitted at time of writing)

The Test 14 PC path had never completed on hardware. Each fix below was needed
to get one complete, saved recording:

| Symptom | Cause | Fix |
|---|---|---|
| Logger: no WELCOME | Opening the port on macOS restarts the board; HELLO lost during boot. Host-to-board bytes not forwarded until DTR asserted; first line after boot lost | `tools/pc_logger.py`: wait for boot output to settle, assert DTR (RTS stays off), send an empty line before HELLO |
| CONFIG lost | No UART driver: 128-byte RX FIFO overflowed by a full-speed frame | Logger sends 32-byte pieces with 5 ms pauses; firmware now installs the UART driver |
| Board rebooted at CSVBEGIN | Stack overflow in the `test14` worker (8 KB) during export | Worker stack 16 KB |
| Recording failed on sample 1 | Sampling task's first poll after start can be late: one missed sample | Recording window starts 50 ms after acquisition start |
| Transfer aborted, "RAM retained" | Exporter spun on the UART TX FIFO at priority 5; receiver at 4 starved, PINGs missed, lease expired | Receiver priority 6 |
| Task-watchdog text inside a DATA frame | Same spinning starved IDLE0 | Console UART driver installed (`uart_driver_install` + `uart_vfs_dev_use_driver`); writes now block and yield |

Still open: occasional missed samples during acquisition (run 08 failed at
sample 1289, a 1 ms gap). Known before this session.

## Next session

1. Decide on Test 14's method (Rev 2 / ADR): raw peak-to-peak at 1 mVpp
   cannot pass with about 36 µV rms noise. Options: filtered or fitted
   amplitude, or a larger test amplitude. Also find the noise source (it is
   larger than the 24 µV expected from ADR-0014).
2. Gain: done (ADR-0020).
3. Confirm the IDEAL 61-337 resistance accuracy for the reference uncertainty.
4. Commit the defect fixes above with host tests for the logger changes.

## Stimulation bring-up (evening, supervised)

First stimulation on the shield. Resistive dummy load only, no person.
Wiring and safety notes: [hardware/STIM_BENCH_WIRING.md](hardware/STIM_BENCH_WIRING.md);
schematic now in `docs/hardware/`. Raw log and points (gitignored):
`verification-results/2026-12-03-stim/` (`session.log`, `table-points.csv`).

- Firmware: stimulating bench (`bench/build-stim`), ELF `97db82bd…5c22`, code cap 21.
- Load: 974 Ω (nominal 1 kΩ, 1 W), CN1 pin 1 (STIM_OUT) to CN1 pin 2 (ISO_GND).
  Meter IDEAL 61-337.
- Scope: R&S RTB24, Ch1 1:1 Pomona minigrabber lead, red CN1 1, black CN1 2
  (no differential probe; ISO_GND earthed through the scope, accepted for
  dummy-load work). Ch2 on Waveshare pin "46" was used as the trigger; its trace
  could not be displayed (scope setting not found). Later pulses triggered on Ch1.
- Rails (meter, to ISO_GND, USB power): TP9 **74.5 V**, TP7 −15.02 V,
  TP5 5.00 V, TP6 3.226 V.

### Findings

1. **Idle DC current: 0.418 V across 974 Ω = 0.43 mA** with output disabled
   and pot code 0 (meter; scope Vp+ 490 mV with 150 mV p-p noise agrees).
   Likely the PA441's input offset through the Howland network (about 6 mV
   would give it); not confirmed. Harmless into a resistor; **on a person it is
   a continuous DC current between the stimulating electrodes, far above what
   medical-device standards allow. The device must not be connected to a
   person.** Rev 2 input: DC blocking or an output disconnect.
2. **+80 V rail at 74.5 V** (−6.9 % of 80 V). Test 16A's ±5 % would fail.
   Cause not known (USB supply, feedback resistors, meter). To investigate
   before Test 16A, including with the intended 5 V supply.
3. **Pulse edges are slow:** rise 20.0 µs, fall 21.4 µs (10–90 %), flat top.
   Width at 50 % 248.0 µs for a 250 µs command (code 5).
4. **The fire signal reaches the shield** (GPIO46/47 → J1 35/37 → ISO7720 →
   switch and pot): current pulses delivered at every non-zero code.

### Current table (250 µs, 974 Ω, Amplitude = top − base on the scope)

| Code | Amplitude (V) | Current (mA) |
|---|---|---|
| 5 | 1.362 | 1.398 |
| 10 | 2.6166 | 2.686 |
| 15 | 3.949 | 4.054 |
| 21 | 5.6154 | 5.765 |

Least-squares line: **0.2733 mA per code**, intercept −0.008 mA, R² = 0.9995;
largest residual +2.9 % (code 5). Design estimate was 0.230 mA per code
(+19 % measured). Code 21 is 5.8 mA, not the nominal 4.9 mA.
Projected (not measured) codes: 10 mA ≈ 37, 20 mA ≈ 73, 30 mA ≈ 110.

These points are development data entered by hand from the scope's
measurements; no scope export files were saved, so they are not yet a
`tools/bench_evidence.py` calibration record. Before raising the cap, repeat
with saved scope exports through `bench_evidence.py observe`.

### Next

1. Team decision and ADR on raising `kBenchMaxPulseCode` in steps (summary §3.2).
2. Investigate the 0.43 mA idle current and the 74.5 V rail.
3. Get the Ch2 trace displaying (needed for Tests 17 and 18).
4. Test 13 needs a 2 kΩ load rated ≥ 2 W (stuck-on fault at 30 mA = 1.8 W).
