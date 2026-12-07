# Lab session 2026-12-07

Combined device firmware (DEVICE_STIM), resistive dummy load (972 Ω, CN1
pins 1–2) and a triggered signal generator only. No person connected.
n = 5 per test (`docs/VERIFICATION_SAMPLE_SIZE.md`).

## Summary

| Test | Result | Notes |
|---|---|---|
| DEVICE_STIM smoke test, steps 1–4 | **PASS** | Missed samples 19 % → 0.15 % after the RollingTrace fix; step 4 count 4, ratio 0.98–1.03 |
| 32 Touch geometry, board check | **PASS** | Measured on the board with the current layout (12-06 fix): gaps checked against a caliper set to 5 mm. The teammate's FAIL was on Dec 3 source, before the fix |
| 28 Watchdog / safe restart (forced hang) | **PASS, 5/5** | Watchdog 3.9 s after the hang every time; restart in Idle, no pulses; scope capture on trial 4 |
| 28 Power-cycle part | **PASS, 5/5** | USB unplugged mid-monitoring; ENABLE drops to 0 and stays low through power-up; restart at the red notice, no pulses |
| 31c Incidental contact | **FAIL** | Team decision: left as FAIL. START starts on a tap; the teammate's 1 s hold fix is not merged into this build |
| 26 Fault response | **PASS, 15/15** (3 types × 5); HV type not performed | Output disabled 2–3 ms after injection (log), about 1.6 ms (scope); latched until acknowledge/reboot |
| 30 Display contents | **PASS 6/6** | Real TOF on the dummy load (DEVICE_STIM), one injected fault; operator checklist |
| 23 End-to-end ratio | **FAIL** | At true ratio 1.00: 44 trains, mean 0.989, s 0.071, 11/44 outside ±0.05; other ratios not performed |
| 29 8-hour endurance | Done by the team before this session; result to be added | |
| 27 Timing under UI load | **PASS** | Width 247.88 µs (interval 247.64–248.13, limit 240–260); T1→T2 500.022 ms ×5 (limit 495–505). Load achieved about 14 frames/s and 3 clicks/s (nominal 30 and 20) |
| 24 Result latency | **PASS** | T4 → result on screen 55.4–76.8 ms, mean 67.0, upper bound 87.3 ms (limit 1 s); new result marker (key D, GPIO22) |
| 20 EMG sampling rate | **FAIL on drops** (rate PASS) | Rate 1951.5 Hz mean, lower bound 1949.2 (limit 1000); missed samples: 1 in 3 of 5 windows (set 1), 1 in 2 of 5 (set 2). Team decision |
| EMG missed samples during monitoring | **Reduced** (from hundreds/s to about 1 per 20,000) | Display task on core 1, EMG task and its interrupts on core 0: 5 missed of 375,533 with the Signal page open, 13 trains, no fault (below) |

## Setup and bench problems (recorded so they are not repeated)

- Shield I²C jumpers (header pins 16, 20, 2) came loose over the weekend:
  stimulator init failed ("pot did not read back 0") until rewired. Bench
  `scan` then found 0x2C and 0x40. The shield must be powered before the
  board boots; otherwise the same init failure.
- Setup B wiring faults found and fixed: CN1 pin 4 not connected to the
  divider (read 1 MΩ to pin 2; large 60 Hz pickup on the strip); the load
  resistor shorted by the breadboard (0 Ω in circuit); trigger cable first on
  the scope's Ext Trigger In instead of the generator's rear Ext Trig;
  generator Output Load set to 50 Ω (2× amplitude) and Burst off.
- Divider as built: 9.99 kΩ / 99.0 Ω (ratio 0.009813): 200 mVpp → 1.96 mVpp
  at CN1 pin 4.
- Ohmmeter readings across the load read OL with the shield powered (idle
  DC current through the load); measure resistance unpowered only.

## Smoke test

Log: `verification-results/2026-12-07-smoke/session.log`.

- Step 1 (boot, Idle): 1952 SPS, missed 0.15 % (46 of about 30,000 in 15 s),
  output 0, code 0. On 2026-12-04 the same build without the fix missed
  about 19 %.
- Step 3 (no response): CAL 8 → 29 mA, codes 29 → 87, p2p 0.004–0.005 mV,
  `NoResponse`, `CalibrationNoResponse`, output 0. PASS.
- Step 4 (generator 200 mVpp, 1 cycle 200 Hz, 5 ms delay, triggered by
  STIM_PULSE): CAL 1.87 and 1.84 mV at 8 and 11 mA, `Ok,14.30` (code 47);
  trains 1.79–1.85 mV, count 4, ratio 0.979, 0.975, 1.027. PASS. Train 4
  faulted `EmgHardware` (missing sample in a response window).

## EMG missed samples: diagnosis so far

Timing build (`-DNMT_EMG_TIMING=ON`, key T prints the report; logs
`timing-diag.log`, `timing-diag-core1.log`):

- Wake-up and lock waits are short (< 31 µs typical). Lost conversions match
  I²C reads that take longer than about 512 µs (normal about 205 µs, worst
  670 µs on the Monitor page).
- With the Signal page open, reads and lock waits reach about 2 ms
  repeatedly and hundreds of samples a second are lost. The Signal page's
  large chart and the code both use PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`).
- Tried: creating the shield I²C bus on core 1 (interrupt beside the EMG
  task). Normal build then missed about 11 % at idle; **reverted**. The image
  under test is the 2026-12-06 build (`17b6ab0-dirty`).
- Evening, three steps (logs in `verification-results/2026-12-07-emgfix/`):
  1. Sample ring (96 KB) and the EMG/ADC/I²C-master/pthread code moved to
     internal RAM (DEVICE_STIM only: `NMT_EMG_INTERNAL_RAM`,
     `components/shield_acquisition/emg_iram.lf`). `ring_external=0`, but
     with the Signal page open reads still took about 2 ms: 2,222 lost in
     10 s, fault (`timing-iram-only.log`). Not the cause on its own.
  2. `CONFIG_ESP_MM_CACHE_MSYNC_C2M_CHUNKED_OPS` (16 KB chunks) in
     `sdkconfig.defaults.device`: the display's cache write-back runs with
     interrupts off. About 300 lost in 45 s, still a fault
     (`timing-chunked.log`).
  3. Cause found: with the 90° rotation the LVGL adapter
     (`flush_partial_rotate`) also invalidates the cache for the whole
     1.8 MB frame buffer after each flush, interrupts off, not chunkable;
     and the LVGL task had no core affinity, so this hit whichever core it
     ran on. Fix: LVGL task pinned to core 1; ShieldEmg worker on core 0
     (new `worker_core` argument, default 1 for bench/verification), with its
     GPTimer and I²C interrupts (already core 0). Result
     (`timing-cores.log`): Signal page open about 30 s plus Monitor page,
     13 trains, count 4, ratio 0.959–1.042, **no fault; 5 missed of 375,533**.
  Steps 1 and 2 are kept (harmless, and they shorten the stalls). Next: the
  normal (non-timing) build, then Tests 27 and 20.

## Test 28: watchdog / safe restart (forced hang)

Log: `verification-results/2026-12-07-test28-26/compare-morning-image.log`.
Method: key W, then START and confirm; the device task hangs at its first
wait with output enabled (calibration). Scope C1 on STIM_OUTPUT_ENABLE
(header "47"), 1 s/div, trigger rising 1.5 V.

| Trial | Hang (ms since boot) | Watchdog (ms) | Δ | Restart | Scope |
|---|---|---|---|---|---|
| 1 | 86 438 | 90 377 | 3.9 s | TASK WATCHDOG, Idle | not captured |
| 2 | 252 048 | 255 959 | 3.9 s | TASK WATCHDOG, Idle | not valid (re-triggered on a later START) |
| 3 | 193 950 | 197 872 | 3.9 s | TASK WATCHDOG, Idle | not captured |
| 4 | 164 928 | 168 838 | 3.9 s | TASK WATCHDOG, Idle | ENABLE 3.32 V for about 4.4 s, then 0 V and stays low (`test28-trial4-enable.jpg`) |
| 5 | 70 750 | 74 660 | 3.9 s | TASK WATCHDOG, Idle | not captured |

Hang times are from the calibration start (`STATE,Calibrate`). The operator
saw each restart on the screen; no calibration or pulses until a new START
and confirm. Result: **PASS 5/5** (team decision: log plus observation is
sufficient; scope evidence on one trial). ENABLE confirmed working on the
scope during normal trains (3.3 V block about 1.5 s per train).

## Test 28: power cycle

Method: monitoring running (ENABLE 3.3 V block at each train, scope C1 on
"47", Auto mode, 1 s/div, live). Board USB unplugged during monitoring for
about 3 s (shield 5 V left on), then replugged; watched for about 15 s.
Serial log stopped for these trials (opening the port resets the board).

Result, 5 trials: each time ENABLE dropped to 0 V at power loss and stayed
low through power-up; the device restarted at the red notice / Idle with no
pulses or results until a new START and confirm. **PASS 5/5** (operator
observation and live scope; no captures saved).

## Test 26: fault response

Logs: `verification-results/2026-12-07-test28-26/test26.log`; table
`test26-results.csv`; photo `test26-type1-trial1.jpg`.

Method (`docs/DEVICE_STIM.md`, "Tests 26 and 27"): Setup B, device
Monitoring. Keys 1/2/3 arm an injection that fires 100 ms after the next T1
from an esp_timer, raising the GPIO21 marker at the same instant. The scope
had one usable channel: C1 on STIM_OUTPUT_ENABLE ("47"), the marker into
**Ext Trigger In** (trigger Ext, rising), Normal/Single, 2 ms/div.
Injections act at the driver interfaces (ADR-0024 amendment): type 1 the
stimulator driver reports faulted and refuses commands; type 2 the EMG
stream reports no new data for 150 ms; type 3 pot I²C writes fail. They
test the detection and response path, not detection of physical hardware
faults. Types 1 and 3 latch until reboot (as a real stimulator fault), so
the board was reset between those trials.

| Type | Trials | Injection → FAULT (log, ms) | Alarm frame queued (ms) | Screen |
|---|---|---|---|---|
| 1 stimulator fault | 5/5 | 3, 3, 2, 3, 3 | 28, 36, 59, 26, 17 | Stimulation hardware fault |
| 2 EMG data missing 150 ms | 5/5 | 3, 3, 3, 3, 3 | 14, 21, 23, 29, 16 | EMG amplifier not responding |
| 3 control bus error | 5/5 | 3, 3, 3, 2, 3 | 60, 60, 11, 21, 19 | Stimulation hardware fault |
| HV fault | — | not performable: no HV fault signal, rail not switchable (ADR-0011) | | |

- Scope (type 1, trial 1, photo): ENABLE 3.3 V before the marker, falls
  about 1.6 ms after it (less than one 2 ms division) and stays at 0 V.
  Later trials: the operator saw the same capture each time ("same as
  last"); no further photos.
- Limit ≤ 10 ms: **met in every trial**. The fault stayed on screen with no
  further pulses until Acknowledge (type 2) or reboot (types 1, 3).
- One type 2 attempt did not inject: a real missed-sample `EmgHardware`
  fault occurred in calibration first (open EMG issue). Repeated; not
  counted.
- Log times have 1 ms resolution and are firmware-side; the scope reading is
  the physical measure. ALARM_SHOWN is when LVGL queued the frame, before
  the panel refresh (up to one 33 ms frame later).

## Test 30: display contents

Log: `verification-results/2026-12-07-test30/session.log`. Device
monitoring (Setup B: calibration Ok 14.30 mA, trains count 4, ratio
0.91–0.99), then an injected EMG fault (type 2, 230 255 ms; fault 3 ms
later; alarm frame 66 ms).

| Item | Where on the display | Result |
|---|---|---|
| TOF ratio | Monitor: "Facial TOF ratio", with "No peripheral equivalent" (ADR-0016) | present |
| TOF count | Monitor: "Twitch count" | present |
| T1–T4 | Monitor: "Twitches" bars; Signal page: T1–T4 in mV | present |
| Stimulus current | Menu → Stimulation: "Operating current 14.3 mA" | present |
| Electrode status | Monitor header: "Electrodes: not measured" (ADR-0021) | present |
| Active alarm | Fault screen: "EMG amplifier not responding", Acknowledge fault | present |

Result **PASS 6/6** (operator checklist). Deviations: stimulus current and
the T1–T4 values are one page away from the Monitor page; electrode status
is "not measured" because impedance is out of scope (ADR-0021). This
replaces the teammate's simulation-build Test 30, which skipped TOF on the
dummy load. The device ran 9 trains, with a visit to the Signal page,
without an EMG missed-sample fault.

## Test 23: end-to-end ratio

Evidence: every valid Setup B train today (all four twitches 1.0–2.5 mV,
which excludes the free-running-generator runs), extracted to
`verification-results/2026-12-07-test30/test23-trains-ratio1.csv`. True
ratio 1.00: the generator sends the same 1.96 mVpp burst after every pulse.

| True ratio | Trains | Mean | s | Min – max | Outside ±0.05 | mean ± 1.699 s | Limit |
|---|---|---|---|---|---|---|---|
| 1.00 | 44 | 0.989 | 0.071 | 0.756 – 1.131 | 11 | 0.868 – 1.110 | 0.95 – 1.05 |
| 0.90, 0.70, 0.50, 0.25 | — | not performed: the burst generator cannot make four different responses per train | | | | | |

Result **FAIL** (team decision). Cause: single-twitch amplitude varies
about 1.6–1.9 mV around 1.96 mV; the response window is unfiltered
peak-to-peak (no 60 Hz notch or bandpass yet), the same effect as Test 14.
The ratio algorithm itself passed Test 21 (298/298 reference cases).
Corrective action: EMG filtering (MATLAB first), then repeat, with a
generator able to produce per-pulse amplitudes.

## Test 27: timing under UI load

Log: `verification-results/2026-12-07-test27-20/session.log`; tables
`test27-width.csv`, `test27-spacing.csv`, `width-baseline-noload.csv`.
Firmware: DEVICE_STIM normal build (`NMT_EMG_TIMING=OFF`) with the EMG fix,
image saved as `nmt_firmware-tested.bin`. Setup B; scope CH1 1:1 lead across
the 972 Ω load (tip CN1 pin 1, ground on the divider bottom = CN1 pin 2),
trigger CH1 rising 5 V, Single.

| Measure | Values (5 trains) | Mean | Interval (± 2.132 s) | Limit | Result |
|---|---|---|---|---|---|
| Pulse width, load on | 248.0412, 247.9768, 247.802, 247.7928, 247.8112 µs | 247.88 | 247.64–248.13 | 240–260 | PASS |
| T1→T2, load on | 500.022 ms ×5 | 500.022 | — (s = 0 at the scope's resolution, 200 ms/div) | 495–505 | PASS |
| Pulse width, load off (baseline) | 248.0596, 247.9032, 247.848, 248.1516, 248.0596 µs | 248.00 | | | reference |

- Load on 39.2 s → 244.0 s: `LOAD,off,frames=2950,clicks=590` = about 14.4
  full redraws/s and 2.9 clicks/s, against the nominal 30 and 20. The panel
  cannot redraw the whole screen faster; recorded as a deviation.
- Every train under load: count 4, no fault, EMG missed 0–1 per train.
- One gap per train (Period measurement), as in Test 18.
- Unexplained: the device went to Idle at 106.7 s and again at 249.7 s with
  no FAULT line, as after STOP. Not confirmed whether STOP was pressed or a
  simulated click reached it (clicks are at (640, 250), on the count tile).
  The spacing readings were taken after the restart at 141 s, load still on.

## Freeze while rewiring (before Test 27)

Log `verification-results/2026-12-07-test27-20/freeze-1.log`. At 651 s,
while the operator was moving header jumpers, the EMG stopped; START then
faulted `EmgHardware, EMG is not running` (correct: no stimulation). The
screen froze on the Monitor page, touch and the serial console stopped
responding, and **the watchdog did not reset the board** (it watches only
the device task). Likely caused by a pin touching the wrong point. Open
item: the task watchdog does not cover the UI; a frozen UI during
stimulation would leave STOP unusable. Proposed fix (not done): a UI
heartbeat checked by the device task, output off and reset if the UI stops.

## Test 20: EMG sampling rate

Log as Test 27; `test20-scope-counts.csv`; photo
`test20-capture-check-100ms.jpg`. Device Monitoring (trains every 10 s), UI
used normally. Scope CH1 on header "22" (GPIO22 marker), ground on a header
GND pin; trigger CH1 rising 1.6 V.

- The scope's pulse count is valid only at short timebases: at about 2 s/div
  (23 s screen) it counted 4,259 (decimated record). At **100 ms/div
  (12 divisions = 1.2 s, 8.33 MSa/s)** it counts every pulse.
  **Deviation:** 1.2 s captures instead of 10 s.

| Capture | Count (1.2 s) | Rate (Hz) |
|---|---|---|
| 1 | 2,340 | 1950.0 |
| 2 | 2,342 | 1951.7 |
| 3 | 2,341 | 1950.8 |
| 4 | 2,343 | 1952.5 |
| 5 | 2,343 | 1952.5 |

Mean 1951.5 Hz, s 1.09, mean − 2.132 s = **1949.2 Hz ≥ 1000: rate PASS**.
Agrees with the firmware's `firmware_sps` (1952.0–1952.3) to 0.1 %.

Firmware 10 s windows (`EMGWIN`, DCNT-based), Monitoring:

| Set | Window missed counts | Without drops |
|---|---|---|
| 1 (683.9 s) | 1, 1, 0, 0, 1 | 2/5 |
| 2 (900.8 s) | 0, 0, 1, 0, 1 | 3/5 |

No `bus_errors`, no FAULT. **Drops: FAIL** (plan: 0 in 5/5). About one
lost conversion per 20,000 (0.005 %), against hundreds per second this
morning. Result: **FAIL on drops** (team decision). The marker shows short
gaps that it later fills in (the marker task runs at low priority); they do
not change the count.

## Test 24: result latency

Log `verification-results/2026-12-07-test24/session.log`; table
`test24-latency.csv`; image `nmt_firmware-tested.bin`.

Firmware addition (this session): key **D** turns on a result marker on
GPIO22 (shared with the Test 20 marker; each refuses while the other is on).
When the four twitch amplitudes in the snapshot change (a new Train-of-Four
result), the frame is rendered at once (`lv_refr_now`), GPIO22 goes high as
it is handed to the panel, for one frame, and `RESULT_SHOWN,t_ms` is logged.
The panel shows it at its next refresh, up to 33 ms later (30 Hz).

Scope: CH1 1:1 across the load (T4 pulse), CH2 on header "22", ground on a
header GND; trigger CH2 rising 1.6 V, Single, 20 ms/div, trigger near the
right edge. Δt from T4 to the marker's rising edge (Delay/cursors). Device
Monitoring on the Monitor page.

| Trial | T4 → result marker (ms) |
|---|---|
| 1 | 75.6 |
| 2 | 76.8 |
| 3 | 55.4 |
| 4 | 59.6 |
| 5 | 67.8 |

Mean 67.0 ms, s 9.5, mean + 2.132 s = **87.3 ms ≤ 1000 ms: PASS**. Adding
one panel refresh (33 ms) still leaves the worst case near 120 ms. One
reading of 253.8 µs (the Delay measurement timing a CH1 pulse edge to
edge) was discarded. Cross-check: the log's `RESULT_SHOWN` − (TRAIN + 1500
ms) gave 54–113 ms on the same run. 29 results shown, no FAULT.
Deviation: the marker is the frame handed to the panel, not light from the
panel (no photodiode).
