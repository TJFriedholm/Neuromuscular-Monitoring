# DEVICE_STIM: the combined device firmware

> **Resistive dummy loads on CN1 and a signal generator on the EMG inputs
> only. Never connect this build to a person.** It stimulates (up to
> 29.86 mA, 200–300 µs), the +80 V rail is always on, electrode impedance is
> not measured (ADR-0021), and the stimulator has a 0.43 mA idle DC current.

The touchscreen UI, real stimulation (`shield_stimulation`) and real EMG
(`shield_acquisition`), driving the pure core (`calib`, `tof`, `safety`)
through `nmt_device`. Decision record: [ADR-0024](adr/0024-combined-device-build.md).
This is the build Verification Tests 23, 24, 26, 27, 28, 29 and 30 run on.

## Build and flash

Only in `firmware/build-device`; CMake refuses `DEVICE_STIM` in any other
build directory, so `firmware/build` can never be left stimulating.

```
export IDF_PYTHON_ENV_PATH=~/.espressif/python_env/idf5.5_py3.12_env
. ~/esp/esp-idf/export.sh
idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build
idf.py -C firmware -B firmware/build-device -p /dev/cu.usbmodem5C931595651 flash monitor
```

Its `sdkconfig` is `firmware/build-device/sdkconfig`, generated from
`firmware/sdkconfig.defaults` plus `firmware/sdkconfig.defaults.device`
(task watchdog, 3 s, panic). The SIMULATION and REAL_DIAGNOSTICS_NO_STIM
modes are unchanged and still exclude both shield driver components.

## What it does

1. **Boot.** GPIO46/47 low, VO4 on, pulse generator idle low, pot written to
   0 and read back. EMG starts (AIN0 − AIN1, gain 47.5). Startup stops, with
   output disabled, if any of the stimulator steps fails. The serial log and
   a full-screen notice say "DUMMY LOAD ONLY – NOT FOR USE ON A PERSON"; press
   **Dummy load connected** to reach the UI. The device starts in Idle with
   output disabled.
2. **START** → CheckElectrodes. The screen shows **Electrodes placed and
   checked**. Nothing is measured; nothing happens until you press it.
3. **Calibration.** One 250 µs pulse at each of 8, 11, 14 … 29 mA until two
   consecutive responses above θ (0.30 mV) differ by less than Δ (0.20 mV);
   operating current = 1.3 × that current (ADR-0023). The ×1.3 target must be
   at or below 29.86 mA (the highest measured point), so a plateau at 23 mA
   or above fails as `CalibrationNoPlateau` (TargetOutOfRange, ADR-0019). The
   highest usable plateau is 20 mA (26 mA operating).
4. **Monitoring.** Every 10 s (Menu → Measurement), a Train-of-Four: amplitude
   set once, output enabled, four pulses 500 ms apart, output disabled after
   T4's response window. Each response is the peak-to-peak 3–20 ms after its
   pulse (`cmap`). TOF count and facial ratio on screen.
5. **Faults** latch until **Acknowledge fault**. Output is disabled first.
   A stimulator fault (pot readback, pulse timeout) also latches inside the
   stimulator driver: reboot to clear it.

## Serial log

One line per event, CSV after the tag. Headers are printed at boot.

| Tag | Fields |
|---|---|
| `TRAIN` | `t_ms,train,ma,code,width_us,t1_mv,t2_mv,t3_mv,t4_mv,count,ratio,missed,sps` (`t_ms` = T1 time since boot; `ratio` `NA` when not valid; `missed` = EMG conversions missed during the train) |
| `CAL` | `t_ms,ma,code,p2p_mv`, one per ramp pulse |
| `CAL_RESULT` | `t_ms,status,i_cal_ma,code` |
| `FAULT` | `t_ms,cause,detail` |
| `STATE`, `SET`, `EVENT` | state changes, settings, notices |
| `EMGWIN` | `window,start_ms,end_ms,fresh,missed,bus_errors,clipped,firmware_sps,no_drops,state`, one per 10 s window after **R** (Test 20; `docs/TEST20_SAMPLING_RATE.md`) |

Keys typed into the monitor:

- **S**: status (state, stimulator fault/output/code, EMG rate and counters).
- **R**: five back-to-back 10 s EMG windows for Test 20, logged as `EMGWIN`
  lines (`docs/TEST20_SAMPLING_RATE.md`).
- **M**: Test 20 conversion marker on GPIO22 on/off: one 10 µs pulse per ADC
  conversion, for the scope to count. Low at boot and when off.
- **W**: arms the watchdog test (Test 28). The next time the device task
  waits with output enabled (in calibration or a train), it spins forever.
  Expect a `TASK WATCHDOG` reset about 3 s later; the reset reason is printed
  at the next boot. Scope STIM_PULSE (header pin 35) and STIM_OUTPUT_ENABLE
  (pin 37) through it: both must end low.
- **1 / 2 / 3**: arm one Test 26 fault injection: **1** stimulator fault,
  **2** EMG data missing for 150 ms, **3** stimulator-control (pot I²C) bus
  error. It fires **100 ms after the next T1**, so mid-train with the output
  enabled. At that instant **GPIO21** goes high (scope marker) and an
  `INJECT,t_ms,type` line is printed; `ALARM_SHOWN,t_ms,…` follows when the
  fault first reaches the screen. 1 and 3 latch the stimulator: reboot
  between trials. GPIO21 goes low again once the device is back in Idle
  after an acknowledged EMG fault. Injections act at the driver interfaces
  the device reads (`faulted()`, EMG `live()`/`copy()`), not inside the core
  logic; the device's detection and shutdown are what is measured.
- **L**: Test 27 UI load on/off: the whole screen is redrawn every frame
  (30 Hz) and a second, simulated pointer clicks **20 times a second** at
  (640, 250), on the Monitor page's result tiles, where there is no control.
  `LOAD,off,…,frames=N,clicks=N` reports the load achieved. It switches
  itself off on any fault, so a simulated click can never acknowledge one.
  Stay on the Monitor page while it runs.

## Tests 26 and 27 (dummy load plus Setup B; operator steps)

Both need the device **Monitoring**, so calibration must succeed: Setup B
(generator triggered by STIM_PULSE) is required. Scope: CH1 STIM_OUTPUT_ENABLE
(header pin 37), CH2 the marker (GPIO21 for Test 26) or STIM_PULSE (pin 35)
for Test 27, grounds on a header GND pin (host side, not isolated).

**Test 26** (5 trials per type; the HV fault type is not performable: no HV
fault signal and the rail cannot be switched, ADR-0011):
1. Reboot, Dummy load connected, START, confirm; wait for the first `TRAIN`.
2. Scope: single trigger on CH2 (marker) rising, 2 ms/div.
3. Type the key (1, 2 or 3). Within about 10 s a train starts and the
   injection fires 100 ms after T1.
4. Record: marker rise → ENABLE fall (cursor or Δt measurement), must be
   **≤ 10 ms**; the screen shows the fault; it stays latched (no further
   pulses, no restart) until **Acknowledge fault**. Copy the `INJECT`,
   `FAULT` and `ALARM_SHOWN` lines.

**Test 27** (5 pulses at 250 µs, 5 trains):
1. Reboot, Dummy load connected, START, confirm; wait for the first `TRAIN`.
2. Type **L**. Check the `LOAD,on` line; stay on the Monitor page.
3. Measure as in Tests 17 and 18: pulse width on the load (10:1 probe),
   and T1→T2, T2→T3, T3→T4 spacing.
4. Type **L** again; record `frames` and `clicks` (about 30 and 20 per
   second of load).

## Known limits (record these with any result)

- **Impedance is not measured** (ADR-0021). The screen says "Electrodes: not
  measured".
- **The current table is valid for about 1 kΩ only.** It was measured into
  973–974 Ω at 250 µs. Into 514 Ω, code 89 gave about 24.2 mA instead of
  29.86 (Test 13). The device does not compensate per load. Widths of 200
  and 300 µs use the same table, which was not measured at those widths.
- Response window 3–20 ms, blanking 0–3 ms, baseline 20 ms: provisional.
  **No filtering**: 60 Hz pickup adds to the peak-to-peak.
- θ and Δ come from bench noise, not from CMAPs (ADR-0023).
- Pulse ↔ sample alignment is the EMG sample counter at the moment of the
  pulse, good to about ±1–2 samples (±1 ms).
- +80 V rail measured at 73.4 V (Test 16A); 0.43 mA idle DC current.

## Bench smoke test (for the operator)

Do these in order. Stop at the first step that does not behave as described
and save the serial log.

**Setup A, dummy load only (no generator):**

- Shield powered from its 5 V adapter, board on USB (UART port).
- 973 Ω (1 kΩ, ≥ 1 W) resistor between CN1 pin 1 and CN1 pin 2.
- A wire joining CN1 pins 4, 5 and 6 to CN1 pin 2, so the EMG inputs are
  quiet rather than floating (the "inputs on ISO_GND" noise setup, about
  2 µV rms). Left open, the inputs may drift to full scale and the device
  would report `EmgHardware` instead of step 3's result.
- No probe ground anywhere on the isolated side except as in
  `hardware/STIM_BENCH_WIRING.md`.

1. **Boot.** Flash and open the monitor. Expect the banner, `amplitude
   table: measured … max 29.86 mA at code 89`, `EMG running`, and the red
   notice on screen. Press **Dummy load connected**. Expect the Monitor page,
   state Idle, "Electrodes: not measured". Type `S`: `output=0`, `code=0`,
   `emg_live=1`, `sps` near 1950.
2. **Confirm electrodes.** Press START. Expect "Calibrating" and the
   **Electrodes placed and checked** panel; nothing is pulsed while it waits
   (no `CAL` lines). Press the button.
3. **No response → fault.** With no signal on the EMG inputs, expect eight
   `CAL` lines at 8, 11 … 29 mA (codes 29 to 87), each with a small
   `p2p_mv` (noise, under 0.30), then `CAL_RESULT,…,NoResponse` and
   `FAULT,…,CalibrationNoResponse`. The screen shows the fault. Type `S`:
   `output=0`, `code=0`. Press **Acknowledge fault**: Idle.

**Setup B, dummy load plus a triggered generator** (needs your confirmation
of the wiring first; see below):

4. **Response → calibration and a TOF count.** Generator in burst mode,
   externally triggered by STIM_PULSE: one cycle of a 200 Hz sine, about
   5 ms trigger delay, so the "response" lands 5–10 ms after each pulse.
   Amplitude about 200 mVpp into the Test 14 divider (≈ 2 mVpp at CN1 pin 4).
   Remove Setup A's wire from CN1 pins 4/5/6 first; wire them as in Test 14.
   START, confirm. Expect `CAL` lines with `p2p_mv` near 2, a plateau at
   11 mA (the generator's amplitude does not grow with current), so
   `CAL_RESULT,…,Ok,14.30,…`, state Monitoring, and about 1 s later a
   `TRAIN` line with four amplitudes near 2 mV, count 4, ratio near 1.00. The
   screen shows twitch count 4 and the facial TOF ratio.

### Generator wiring for Setup B (confirm before wiring)

The plan (from `COMBINED_FIRMWARE_HANDOFF.md`):

- generator **trigger input** ← Waveshare header pin 35 (GPIO46, STIM_PULSE),
  trigger ground to a Waveshare GND pin (HOST_GND);
- generator **output** → the Test 14 divider → CN1 pins 4/5/6 as in Test 14;
- generator output **ground** → CN1 pin 2 only.

**Accepted by the team, 2026-12-04**, with the ground joining below (now
noted in `hardware/STIM_BENCH_WIRING.md`). Background:

- `hardware/STIM_BENCH_WIRING.md` currently says to **disconnect the EMG
  generator and divider before stimulation work**. Setup B goes against that
  rule on purpose; the team should agree to it, and that file should be
  updated to say when it applies.
- On most generators the trigger and output grounds are both the chassis
  (earth). Setup B then joins HOST_GND and ISO_GND through the generator,
  bypassing the isolation, as the 2026-12-03 scope lead did. That was
  accepted for dummy-load work only.

Also confirm the generator has an **external trigger input** and **burst
mode with a trigger delay** (the Keysight 33500B used for Test 14 does: rear
"Ext Trig", Burst, Trigger Delay).

## Open items, not solved in this build

60 Hz notch and bandpass (MATLAB first); θ/Δ from real CMAPs; signal quality
indicator (§5.3.2); PTC and DBS; alarm sound hardware; current regulation
against load (Test 13); +80 V rail at 73.4 V (Test 16A); the 0.43 mA idle DC
current; GPIO46/47 and ISO7720F state through a watchdog reset (Test 28).
