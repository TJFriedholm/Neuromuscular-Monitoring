# Optional EMG timing diagnostics

Development instrumentation for the Preview missed-conversion investigation.
It is not calibration, accuracy evidence, a Test 14 dataset, or formal
verification. No timing settings are changed. Defaults remain diagnostics OFF
and chart updates ON. REAL_NO_STIM and the standalone NO-STIM bench share the
same instrumentation; DEMO and stimulating diagnostic combinations are rejected.

## Build and identity

Use ESP-IDF 5.5.5 and separate build directories. Preserve the resolved SDK
configuration of each baseline (copy its `sdkconfig` into the new directory
before configuring). Do not reuse an original project's cache. Build-only helper:

```powershell
python -B tools/validate_builds.py bench-no-stim --emg-timing --build-dir bench/build-timing-no-stim
python -B tools/validate_builds.py prototype-real --emg-timing --no-preview-chart --build-dir verification/build-preview-timing-chart-off
python -B tools/validate_builds.py prototype-real --emg-timing --build-dir verification/build-preview-timing
```

The flags are `NMT_EMG_TIMING=ON` and, for the comparison only,
`NMT_PREVIEW_CHART=OFF`. The helper explicitly restores default flags when omitted
and requires a separate explicit directory for diagnostic builds. The normal
NO-STIM compile/dependency/ELF audit still runs. Actual identities and test/build
results are recorded separately in `validation/preview-timing/RESULTS.md`.
These are new artifacts, separate from deployed Preview ELF `23b3eb3fad...` and
its historical hardware logs. This task does not deploy them.
Chart selection is fixed per build. Different binaries can also differ in code
layout/cache behavior; the comparison is evidence for follow-up, not isolated
proof that chart drawing caused a particular conversion gap.

## RAM capture and output gates

With instrumentation OFF, the ISR, polling worker and snapshot methods contain
no timing instrumentation and no diagnostic allocation. With it ON, a single
fixed-size `timing::Data` allocation is made when the driver is constructed;
allocation failure prevents acquisition. There is no per-sample allocation,
UART output or unbounded event list. The structure has a compile-time size cap
below 16 KiB. Its actual byte size, address and internal/external placement are
reported. The allocation is reused, reset in place only on a new permitted
start, and released with the driver. Existing sample/timestamp rings are unchanged.

The recorder retains at most **120 checkpoints**, starting with the validated
selected-configuration startup sample, then at each existing completed SPS
window (approximately one second). Once full it counts omitted checkpoints
without overwriting the first ones. A separate final checkpoint is always kept.
All final cumulative histograms continue accumulating. A next start resets this
diagnostic history; capture/save the post-stop report before starting another run.
No waveform samples, references or equipment values are fabricated or stored
in this diagnostic recorder. The existing Test 14 backend remains separate.

Preview emits a bounded tagged CSV report automatically **after** its existing
cleanup has stopped/deleted the timer, acknowledged/deleted the acquisition
worker, and successfully POWERDOWNed the ADC. Failed cleanup emits no timing
report; successful explicit STOP retry can then emit it. Busy remains asserted
during output. The report holds the start/stop ownership lock, but releases the
EMG snapshot mutex before serial output so the GUI/STOP remain serviceable.
The bench emits the same report after successful `emg_stop`. No additional
incoming console/protocol commands or session gates are added. There is no
automatic diagnostic dump on boot or during formal recording/export. A Preview
cancelled before reaching the driver creates no new report.

Save the passive UART transcript. A report starts with
`NMT_TIMING_BEGIN,1,<full-ELF-hash>,<comparison>` and ends with
`NMT_TIMING_END,1`. Missing footer, firmware identity mismatch, truncated rows or
an output-error message means the capture is incomplete. The driver checks
write/flush errors; it cannot prove that a PC saved bytes durably. This diagnostic
stream has no CRC or host acknowledgment and must not be confused with the
CRC-protected formal recording transport. A write failure retains RAM for a
later STOP retry, until the next start/reset. No firmware change makes recording
ready, clears a check-only latch, or starts acquisition automatically.

## Recorded fields and interpretation

- Each `checkpoint` / `final` row has one timestamp and a mutex-consistent set
  of cumulative fresh, missed, duplicate, poll, bus-error and clip counts, plus
  notification/coalescing and counter-jump totals. Subtract adjacent counts over
  their timestamp difference for aligned rates. Startup fresh=1 is explicit.
  The final timestamp follows cleanup; use ordinary acquisition checkpoints for
  steady-state rates, since the final interval includes shutdown time.
- `counter_advance` has 256 fixed bins for successful RDATA counter advances:
  0=duplicate, 1=normal, N>1 adds N-1 unavailable results. `jumps` counts events
  with N>1, not the number of unavailable results. Long stale intervals fail
  before accepting a counter; terminal missing conversions are not reconstructed.
- Notifications are the actual values returned by `ulTaskNotifyTake(pdTRUE,...)`.
  `coalesced` sums max(N-1,0); zero-return timeouts are counted separately. STOP's
  wakeup is excluded after the stop request is seen. Coalescing measures pending
  task notifications, not missed hardware timer alarms or ADC conversions.
- Fixed histograms contain count, sum, maximum and **disjoint** bucket counts:
  0–31, 32–63, 64–127, 128–255, 256–511, 512–1023, 1024–4095, >4095 us. Header
  `le*` labels name each upper bound, not cumulative buckets. Each checkpoint
  also includes interval maxima. Maxima are approximate boundary attribution:
  the current lock's hold duration is observed on scope exit after checkpointing.
- `wake_gap`: time between acquisition worker wake observations.
- `latest_alarm_to_wake_observation`: time from the most recently observed
  GPTimer ISR timestamp to the immediate post-notification observation. ISR
  timestamp/core use lock-free 32-bit atomics, with no ISR mutex or allocation.
  Timestamp subtraction is modular microseconds. A newer ISR can arrive before
  observation; this measures the **latest** ISR, not the oldest pending alarm or
  a worst-case wake deadline. Timer interrupt-entry lateness itself is unmeasured.
- `wake_to_read`: wake observation through the first EMG lock to RDATA entry.
  `read`: synchronous ADC `read_data` duration, including its own mutex/I2C wait.
  `lock_before` / `lock_after`: EMG-mutex waits before/after RDATA; `hold_before` /
  `hold_after`: those critical-section durations, including diagnostic work.
- `snapshot_wait` / `snapshot_hold`: `copy_recent` lock wait/copy-section time;
  other short health/stats locks are not individually instrumented.
- `gui_refresh`: application refresh callback through snapshot, presentation and
  LVGL setters. It excludes subsequent asynchronous rasterization, draw-worker,
  display-flush and DMA durations. It therefore cannot alone measure total GUI
  load. Its final `record_refresh` lock is outside the measured callback span.
- Startup timestamps distinguish validated fresh publication, timer-start
  completion, first worker wake and first RDATA entry. Timer/task startup is
  deliberately unchanged. First wake/read may precede timer-start completion.
- Actual start/worker/ISR/GUI core IDs are reported; worker/GUI masks show observed
  migration. Ring, timestamps, diagnostic allocation and sampled worker-stack
  addresses and external-RAM classification are reported. Task/ISR virtual code
  addresses can be resolved with the matching ELF. Saved SDK configuration
  describes PSRAM instruction/rodata policy; code addresses are not proof of
  cache residency. I2C ISR and LVGL draw-worker placement are not instrumented.

Diagnostic 32-bit counters saturate rather than wrap; microsecond histogram sums
are 64-bit. Existing `EmgStats` counters retain their original behavior. Very long
runs can exhaust diagnostic counters; prefer short equal-duration comparisons.
Instrumentation adds clock reads, atomic operations, histogram updates and brief
GUI/driver mutex work. Its cost is not calibrated, and could itself affect
misses. Compare identically instrumented builds first; never call this evidence
an uninstrumented latency guarantee.

## Later controlled comparison — separate hardware authorization required

1. Establish identical PCB power, input signal/fixture and cabling conditions.
   Record actual conditions and ELF/configuration identities; do not supply
   invented reference or calibration values. Do not change gain or ADC settings.
2. Use the diagnostic standalone NO-STIM bench with its normal ADC-reset/
   identity prerequisite, explicit `emg_start`, and `emg_stop`. Do not poll
   `emg_stats` during the comparison; that adds different snapshot/UART load.
3. Use the chart-disabled real build. Explicitly press Start Preview, leave the
   Monitor visible, then STOP. Snapshots, signal validity/presentation, status,
   cards, touch, LVGL and display remain running. The initially empty waveform
   gets no point setters, range updates or explicit chart-refresh requests.
   The display clearly says CHART OFF; live quality/rate still updates.
4. Repeat with the full-chart diagnostic real build, otherwise identical setup.
   Use equal acquisition durations (e.g. 30 s), more than one STOP/restart per
   condition, and save each complete post-stop report before restarting. Keep
   runs below the checkpoint cap. Passive capture must not reset the board or
   send a check-only session that would intentionally disable Preview.
5. Compare aligned delta fresh/missed/duplicates and jump distributions with
   notification coalescing, wake/read/lock tails, snapshot and refresh maxima,
   startup gaps and memory/core placement. Separate startup/final intervals
   from steady state. Check clipping, bus errors and stale/fault termination;
   preserve NaNs and failed runs. GUI refresh excludes later rendering, so an
   unchanged refresh metric does not rule out draw/cache/interrupt contention.

This design preserves measured gain 97.5, the selected ADC configuration,
400 us poll interval, priorities/affinities, 20 ms freshness checks, clipping/
missing NaNs, cleanup ownership, correction guards, BSP/shield bus separation,
and NO-STIM dependencies. No calibration, stimulation, TOF/current/impedance or
simulated real-mode fallback is added. Do not tune timing until the comparison
provides evidence for a limiting path.
