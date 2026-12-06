# Test 20, EMG sampling rate: setup and procedure

**Dummy loads and a signal generator only. Never connect to a person.**
Firmware: DEVICE_STIM (`docs/DEVICE_STIM.md`, ADR-0024). Sample size: 5
windows of 10 s, t = 2.132 (`VERIFICATION_SAMPLE_SIZE.md`).

## What the plan asks and how this setup meets it

| Plan | This setup |
|---|---|
| Rate = ADC data-ready (DRDY) edges ÷ 10 s, counted by an external instrument | **Deviation.** DRDY# (U7 pin 14) has no connection, and no probe small enough for its 0.65 mm pitch was available (2026-12-04). Instead the firmware outputs a **conversion marker on GPIO22**: one pulse per conversion counted by the ADC's own conversion counter (DCNT). The **R&S RTB2000** counts the pulses over 10 s on its own timebase. The ADC sets the count and the scope sets the time, but the firmware relays the count, so this is not fully independent of the firmware. |
| Display running normally | DEVICE_STIM in **Monitoring**, trains every 10 s into the dummy load, UI in use. The pot writes share the ADC's I²C bus, so this is the normal worst case (team decision, 2026-12-04). |
| Every window ≥ 1000 Hz and mean − 2.132·s ≥ 1000 Hz | From the 5 scope pulse counts. |
| Zero dropped samples in 5/5 windows, from downloaded sample-sequence logs | `EMGWIN` lines: `missed` comes from DCNT, so a skipped conversion is counted whatever the firmware does. **Deviation:** the raw sample sequence is not downloaded (about 20 kB/s, more than the serial console carries); the per-window DCNT count replaces it. |

Record both deviations with the result.

DCNT is 8 bits, so a gap of 256 conversions (about 130 ms) or more would wrap
and not be counted. The acquisition's stale-data guard faults after 20 ms with
no fresh conversion (`EmgHardware`), long before that, so a `FAULT` line in the
run also fails the window.

## The marker

- **GPIO22**, on the Waveshare 40-pin header. Find the pin labelled **22** on
  the board's silkscreen and record its header pin number. Ground: any GND
  pin on the same header (HOST_GND). Host side only: nothing touches ISO_GND.
- Low at boot. Type **M** in the monitor to turn it on (`MARKER,on,…`), **M**
  again to turn it off (it ends low).
- While on: one 10 µs high pulse per ADC conversion, with skipped conversions
  included. The firmware checks the counter every 1 ms, so pulses come in short
  bursts (usually 1–2, 10 µs apart), not evenly spaced. **Count the pulses;
  a frequency reading is meaningless.** About 1950 pulses per second are
  expected.

## Scope setup (R&S RTB2000)

- One channel on the marker, ground lead on a header GND pin, 1 V/div,
  trigger on a rising edge at about 1.6 V (3.3 V logic).
- Horizontal **1 s/div**, so the screen holds 10.0 s. Maximum record length,
  so the sample rate stays at or above about 1 MSa/s: each 10 µs pulse is then
  about 10 samples wide. Check the sample rate on the screen; below 500 kSa/s
  a pulse can be missed.
- Acquisition mode **Single**.
- Measurement: **Pulse count** (positive pulses) or **Rising edge count** on
  the marker channel, over the whole record (no gate). The RTB2000's
  automatic measurements include both; use whichever the menu shows.
- First check (step 4 below): zoom into any 5 ms and confirm separate, clean
  10 µs pulses, with no runts or ringing that could be double-counted.

## Procedure

0. The DEVICE_STIM smoke test (Setups A and B) has passed.
1. Setup B wired (973 Ω on CN1 1–2; the 33500B triggered by STIM_PULSE through
   the Test 14 divider into CN1 4/5/6). Scope on GPIO22 as above.
2. Power on, open the monitor. Save the whole serial log.
3. Press **Dummy load connected**, then START, then **Electrodes placed and
   checked**. Wait for `CAL_RESULT,…,Ok` and the first `TRAIN` line: the
   device is in Monitoring.
4. Type **M** (`MARKER,on`). Take one acquisition and do the first check
   above.
5. Type **R**. Expect `EMGWIN_START`, one `EMGWIN` line every 10 s, then
   `EMGWIN_END,windows=5,without_drops=5`. Meanwhile take **five Single
   acquisitions** of 10 s and write down each pulse count (and save a
   screenshot of each). They need not line up with the `EMGWIN` windows; if
   the run ends before the fifth, type **R** again for another five windows.
   Use the UI normally throughout (change pages, open Menu); do not press
   STOP.
6. Type **M** (`MARKER,off`). Save the serial log and the screenshots.

## Analysis

- Rate_i = pulse count_i ÷ 10.000 s (the scope's record length).
- Pass on rate: every rate_i ≥ 1000 Hz **and** mean − 2.132 · s ≥ 1000 Hz.
- Pass on drops: every `EMGWIN` line during the scope captures has `missed`
  0 and `bus_errors` 0 (`no_drops` 1), and the log has no `FAULT` line.
- Cross-check: each `EMGWIN` `firmware_sps` (the firmware's own count and
  clock) should agree with the scope's rate to well under 1 %. A larger
  difference means the marker or the scope count is wrong: stop and keep the
  data.

## Serial lines

```
EMGWIN_HEADER,window,start_ms,end_ms,fresh,missed,bus_errors,clipped,firmware_sps,no_drops,state
MARKER,on,t_ms=…,gpio=22
EMGWIN_START,t_ms=…,windows=5,length_ms=10000,state=…,emg_live=1
EMGWIN,1,…
EMGWIN_END,windows=5,without_drops=…
MARKER,off,t_ms=…,gpio=22
```

Windows are checked once per display frame, so each closes up to 33 ms after
its nominal 10 s; `start_ms` and `end_ms` are the real bounds, and the next
window starts where the last ended. `state` is the device state number.

## Status

Marker and window log written 2026-12-04. **The marker change is not yet
built or run**: the board was in use for the smoke test.
