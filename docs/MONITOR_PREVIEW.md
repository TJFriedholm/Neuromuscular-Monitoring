# Local EMG Preview in REAL_NO_STIM

**Deployment update:** existing ELF `23b3eb3fad...` was deployed application-only
after authorized backup/current-board checks. Readback/preservation and passive
REAL_NO_STIM/VO4/display startup passed; COM5 released. No check-link or Preview
was run afterward. See [actual deployment evidence](../validation/hardware/preview-deploy-com5-20261130T043611Z/SUMMARY.md).
Preview acquisition/STOP/restart behavior remains hardware-unverified.

Monitor now has **Start Preview**. It requires an explicit touchscreen action;
startup only creates the idle worker and never starts acquisition. Preview
needs no Test 14 reference, uncertainty, equipment/calibration IDs, setup
confirmation or PC logger. It uses actual ADS122C04/ShieldEmg input with the
existing measured gain **97.5**, and makes no accuracy or verification claim.

1. On Monitor, select **Start Preview**. The shared background worker checks
   ADC reset/identity, sets the existing 400 kHz bus rate and calls the hardened
   driver's selected-configuration/fresh-conversion startup.
2. Monitor shows actual input-referred voltage, measured SPS, clipping/missed/
   bus-error counters and starting/live/invalid/stale/fault status. SPS/time
   remain unavailable until measured; no nominal rate or simulated samples are
   substituted. Clipped/missed samples remain gaps. TOF/current/impedance remain
   unavailable. The time span is the existing rate-based display estimate,
   not independent sampling-timing verification.
3. Use the persistent **STOP** on either tab. The next UI refresh hides trace
   and rate while the worker performs the existing stop/ownership cleanup.
   Failed cleanup retains ownership, disables new Preview/record/export and
   requires another STOP cleanup attempt. Start Preview re-enables only after
   cleanup succeeds; fault history remains visible until a new explicit start.

Start failures show the failed stage (ADC reset/identity, bus speed or EMG
startup/freshness validation). Runtime stale/acquisition faults stop the job
and clean up. There is no automatic restart or simulated fallback. Clipping
may be observed as invalid gaps and counters during Preview; these samples
are not turned into a verification dataset.

## Separation from Test 14 and PC sessions

The footer's primary action depends on the tab: **Start Preview** on Monitor,
**Run** on Verification. Only Verification Run or the existing configured host
RUN request can start Test 14. All formal recording metadata/logger requirements
remain mandatory. The active Preview button and Verification Run are disabled
while the worker is occupied; STOP remains available.

The Preview branch never begins/appends/fails/resets/exports a Test 14 recorder,
never produces a run ID, CSV, verification window or accuracy result, and never
automatically exports on stop/fault. Existing retained Test 14 data, metadata
and host-save state remain unchanged. Preview's ring belongs to the acquisition
driver, separately from Test 14 storage. An empty recorder allocation at startup
is not a Preview dataset.

Starting Preview invalidates the current **ordinary** logger session/readiness,
so old-client heartbeat/disconnect/STOP traffic cannot take over this local job.
Its lease is not required to keep Preview running. After Preview, recording or
recovery requires the normal fresh session/metadata handshake. If an ordinary
host save acknowledgement was still pending, that exchange ends; raw RAM is
retained for a later complete recovery rather than marked saved or discarded.

**Check-only restrictions are preserved.** Preview cannot start while the
existing CHECK1 latch is set, including after CHECKEND, expiry or disconnect.
The Preview action cannot clear that latch. As before, leaving check-only mode
requires a new normal HELLO session or a subsequent startup. No new unlock,
reset command or recording/calibration bypass was added.

## Ownership and implementation

One queue and worker serialize Preview, Test 14, export and idle STOP cleanup.
Admission checks and busy reservation occur under the application mutex before
queueing. Failed queue insertion rolls back the reservation without touching
the driver or retained dataset. STOP before dispatch cancels the queued Preview
without starting ADC acquisition. Cleanup requests also reserve busy until the
worker finishes, preventing a new start from overlapping queued cleanup.

`verification::run_preview` is the tested worker lifecycle, adapted to the same
ADC/ShieldEmg instance as Test 14. Its interface exposes startup, health,
cancellation, pause and stop only; it has no recorder/export interface. The
recording branch and incremental raw-data/CSV implementations remain intact.
READY is additionally rejected while busy/exporting or cleanup is incomplete.

Worker polling remains nominally 5 ms, UI refresh 33 ms; the hardened driver's
existing freshness and worker-exit timeout assumptions are unchanged. ADC/I2C
startup and driver stop can block within their existing bounds. These values
are software design assumptions, not measured Preview STOP latency. Physical
timing/load/stop-restart and disconnected-PC behavior need later hardware testing.

The SDK/components, partition CSV, configuration defaults/lockfile, shared
GPIO46/47 LOW/VO4 setup and BSP/shield bus ownership are unchanged. Only the
real application was built; no stimulation implementation or simulated backend
is linked. No UART transport change was made in this task.

See [actual tests, new unflashed artifact identity and limitations](../validation/monitor-preview/RESULTS.md).

Optional development timing builds now add bounded RAM diagnostics and a
chart-disabled comparison while retaining the GUI. Reports are emitted only
after complete acquisition cleanup. Normal builds default to diagnostics OFF.
See [capture definitions, output gates and later comparison procedure](EMG_TIMING_DIAGNOSTICS.md)
and [separate offline diagnostic build results](../validation/preview-timing/RESULTS.md).
