# Two-tab PC-supervised NO-STIM prototype

**Latest Preview deployment:** real ELF `23b3eb3fad...` is deployed after verified
backup, application-only write and readback/preservation checks. One passive
boot confirmed REAL_NO_STIM, VO4 and display/touch initialization. COM5 released;
no check-link, Preview or recording was requested. See [actual evidence](../validation/hardware/preview-deploy-com5-20261130T043611Z/SUMMARY.md).

**Local Preview source update:** real Monitor now has explicit **Start Preview**
and persistent STOP, independent of Test 14 metadata and the PC logger. It uses
actual EMG with measured rate/quality; no recording or accuracy claim. Recording
still needs its full configuration/handshake. Check-only restrictions remain.
This new real build is unflashed, with no COM5/hardware access in this task.
See [Preview usage/ownership](MONITOR_PREVIEW.md) and [actual validation](../validation/monitor-preview/RESULTS.md).

**Latest production transport check PASS:** one updated normal CLI attempt
against real ELF `db8ff3a636...` confirmed matching identity, 3/3 challenges,
acknowledged closure and exit 0, with no reset/retry. COM5 released; no
measurement configuration/acquisition. Total process 3.329 s, probes 141 ms
each. See [actual saved evidence](../validation/hardware/production-link-check-20261130T030027Z/SUMMARY.md).
Earlier notes below describe their own historical sessions.

**Transport investigation update, 2026-11-29:** the unchanged deployed real
firmware passed an identity-only diagnostic (3/3 challenges and clean close),
using a two-second settle and explicit flushing. No reset was needed; COM5
released. A host-only flush/HELLO-timeout correction passed 22 offline logger
tests. The historical failure's precise cause remains uncertain, and the
updated CLI has not been hardware-retested. No firmware change/rebuild/flash.
See [demonstrated transport evidence and limitations](../validation/link-transport-fix/RESULTS.md).

**Earlier deployment result, 2026-11-29:** real ELF `db8ff3a636...` was deployed
within the explicitly authorized application range, with backup and preservation
checks passed. Startup confirmed REAL_NO_STIM, GPIO/VO4 and display/touch init.
The subsequent separate identity-only check timed out before WELCOME (0/3
challenges, exit 1). COM5 released; no acquisition/configuration. See
[actual deployment and failed link-check evidence](../validation/hardware/link-check-real-deploy-com5-20261129T225744Z/SUMMARY.md).
Earlier implementation/deployment notes below retain their historical scope.

**Offline link-check update, 2026-11-29:** the logger now supports
`--check-link --expected-mode ... --expected-elf ...` without a measurement
configuration. Its separate firmware session shows **PC connected — test not
configured** and keeps Run disabled. See [usage, new unflashed artifact identities
and actual validation](../validation/link-check/RESULTS.md). Earlier deployed
artifacts do not implement this new session; their startup evidence remains
historical. This update used no COM5 or hardware access.

**Deployment update, 2026-11-29:** the existing DEMO ELF `332f74c926...` was
subsequently deployed application-only and its passive startup confirmed
DEMO / NO STIMULATION, GPIO/VO4 and display/touch initialization. COM5 released;
no test/console/touch commands. Real-build hardware validation remains pending.
See the [separate deployment/backup/readback record](../validation/hardware/prototype-demo-com5-20261129T205442Z/SUMMARY.md).
The implementation-stage statements below describe the original offline work.

This supersedes the touchscreen metadata-entry workflow for the new prototype
builds. The prior `6d0d04a347...` deployment/startup record remains historical:
the new firmware has new identities, was not flashed, and has no hardware
validation from that record. No COM5, reset or hardware operation was used in
this implementation task. No physical stimulation implementation is linked.

## Stage 1: explicit build boundaries and Monitor

```text
python -B tools/validate_builds.py prototype-real --jobs 8
python -B tools/validate_builds.py prototype-demo --jobs 8
```

Both use `verification/` and project name `nmt_verification`, in separate
`build-prototype-real` and `build-prototype-demo` directories. Mode is frozen
per directory, validated before IDF setup and passed into dependency discovery
and compilation. Do not infer mode from the shared project name; use its exact
ELF identity, compiled mode and explicit banner. SDK 5.5.5, pinned component
manifest/lockfile, defaults and partition CSV are preserved.

| Build | Sources and behavior |
| --- | --- |
| `REAL_NO_STIM` | Actual `ShieldEmg`/ADS122C04; no simulated device, mock measurements, TOF/calibration/correction/safety algorithms or stimulation implementations. Monitor shows actual EMG during explicit local Preview or configured Test 14. TOF count/ratio/T1–T4/current/impedance remain unavailable. Hardware failure never selects simulation. |
| `DEMO` | Persistent **DEMO / NO STIMULATION** header; Tyler's unchanged `SimDevice`, mocked calibration and response scenarios only. No physical acquisition or stimulation implementations, no shield I2C bus creation, no verification recording. Scenario cycles the existing seven response cases; STOP stops the simulated device. Design review without a person. |

`ui_presentation::MonitorPanel` extracts Tyler's ratio/count/T1–T4 card/bar
design and waveform using existing fonts, palette and widgets. Real mode uses
only this presentation layer. Demo displays the simulated raw T4/T1 ratio,
count and bars; it does not present illustrative correction as a real result.
The existing clinical monitor and firmware simulation/diagnostic modes remain.
(Merge note, 2026-12-03: the correction and its guard were removed by ADR-0016.)
The correction-default guard was unchanged; its demo-only exemption was
used only for the prototype's explicit simulated build.

Waveform units are input µV against seconds. Real x-axis span is explicitly a
rate-based estimate from retained point count and live measured SPS, not DRDY
timing evidence; exact RDATA read timestamps remain in the recorded CSV. Before
a measured rate exists, time is unavailable. NaN samples remain chart gaps;
stale/fault/stopped states clear trace and rate. Quality reports clipped/missed/
bus-error history; unavailable TOF values are dashes, never plausible zeros.
Demo's waveform spans Tyler's existing three simulated seconds.

Shared GPIO46/47 LOW then VO4 initialization remains first and fail-fast.
BSP exclusively owns I2C1 GPIO7/8. Only real mode creates the separate shield
I2C0 GPIO28/29, with the existing acquisition configuration and gain **97.5**.
No acquisition starts at boot.

## Stage 2: Verification tab

Only two main tabs exist: **Monitor** and **Verification**. The primary action
is **Start Preview** on real Monitor and **Run** on Verification; red **STOP**
remains visible on both, including during transfer. The selector covers
Tests **12–32**; grouped 16 and 31 refer to their subtests in the readiness
assessment. Only **Test 14** has an implemented workflow in real mode.
Unimplemented entries give concise fixture/calibration/instrumentation or
implementation prerequisites and disable Run. Selecting a test is not evidence
that it has been implemented or formally passed.

There are no touchscreen reference/equipment forms. Real Monitor can observe
the Test 14 stream or explicitly start local Preview without recording. Preview
is worker-serialized and needs no measurement metadata/PC logger; see
[its separate lifecycle and check-only rules](MONITOR_PREVIEW.md). Run on
Verification requires current PC configuration, setup
confirmation, valid logger handshake/lease, idle acquisition and successful
cleanup. Previous unsaved data block replacement. Failed cleanup retains driver
ownership and blocks restart/export; STOP retries cleanup.
Queued-start rejection preserves the previous raw dataset and its metadata;
the worker commits the new setup and rechecks logger/cleanup/cancellation
prerequisites before attempting ADC startup. RTOS scheduling and those timing
paths still require hardware characterization.

The existing Test 14 recorder and hardened acquisition driver source are
unchanged. The worker still uses reset/identity checks, the 400 kHz selected EMG
configuration, fresh startup conversion, timed `copy_since` drains and five
disjoint one-second windows (thirty before 2026-12-03; [reduced sample size](VERIFICATION_SAMPLE_SIZE.md)). Clipping/invalidity, stale data, overwritten data,
sequence gaps and capacity limits fail the run; raw failed/cancelled data remain.
No current/impedance calibration, stimulus activation, clinical DSP or physical
TOF algorithm was added.

## Stage 3: reusable host configuration and automatic CSV saving

Copy `verification/host-config.example.json` to a user-controlled configuration.
The example is deliberately **not runnable**: reference and uncertainty are
null, equipment IDs and expected ELF are blank, and confirmation is false.
Fill it with actual independent measurements, absolute uncertainty, run/operator/
PCB/fixture/source/meter calibration IDs, exact real-build ELF SHA-256, a unique
run ID, and actual 100 Hz / bias / settling setup confirmation. Keep nominal
1 mVpp distinct from the independently measured reference. Configuration is
reusable; update it whenever the setup/reference changes and use a new run ID
for each new dataset. Confirmation is an operator attestation, not automatic
verification of the physical fixture. No defaults or calibration data are invented.

For a later separately authorized hardware session, using the IDF Python
environment with its existing PySerial installation:

```text
python -B tools/pc_logger.py --port <authorized-port> --config <measured-setup.json> --output <new-run-directory>
```

This performs disk preflight and the actual handshake, then waits for Run on
the screen. Codex can launch an automatically started configured run with
`--start`. The logger does not enumerate ports, toggle reset lines, flash,
start a bootloader, or issue arbitrary bench commands. It opens with DTR/RTS
deasserted at the existing 115200 baud. This behavior still needs hardware
characterization; no serial port was opened in this task.

New output directories must not already exist. Existing evidence is never
silently replaced. The configuration and initial journal/raw files are written,
flushed and `fsync`-checked before UART opening/READY. A nonce, exact real-mode
ELF response, validated metadata echo/proof and bidirectional READY/READYACK
exchange are required before the screen can say **PC logger ready**. A one-second
host heartbeat maintains a five-second device lease; a late heartbeat cannot
revive an expired lease without a fresh ready handshake. See
[the protocol](PC_LOGGER_PROTOCOL.md).

The existing bounded 120000-sample PSRAM recorder acquires first, without UART
raw-data output competing with acquisition. On completion/failure/cancellation,
cleanup runs, then the existing CSV serializer is automatically sent through
a checked framing adapter. The host automatically writes:

- `configuration.json` and `result.json`: measured setup and separate device /
  transfer / host-save / acknowledgement states.
- `protocol-capture.bin`: incoming wire evidence, including malformed or partial
  input and unrelated SDK log lines.
- `test14-export.csv.partial`: raw received CSV retained on incomplete/error
  paths; committed to `test14-export.csv` only after complete validation.
- `samples.csv`, `windows.csv`, `metadata.json`: existing schema/semantics and
  input-referred raw values, including invalid samples in failed runs.
- `HOST_SAVED.json`: commit marker containing file hashes, written only after
  complete validated CSV files are flushed, synced, closed and committed.

Framing sequence/CRC and complete-transfer length/CRC are checked, then the
existing offline extractor validates raw sequence/timestamps, window counts,
math and cleanup status. Firmware, plan, gain and reference/IDs must match the
handshake/configuration. Only after saving does the host send SAVED; the device
requires the matching transfer proof before showing **HOST SAVED**. A flushed
device export alone never means a host file exists. A missing save acknowledgement
leaves host-saved and device-acknowledged as distinct states. Logger success is
also separate from a complete/failed/cancelled device dataset. All outputs keep
`formal_verification=NOT_ASSESSED`; there is no invented acceptance decision.

On normal successful save/ack, the host exits and closes its port. Exit 0 means
the device completed and the logger saved/acknowledged; exit 2 includes a saved
failed/cancelled dataset. Exceptions/disk/integrity/transport failures are nonzero,
preserve available files and attempt FAIL/STOP. Read `result.json`, not exit code
alone, to distinguish outcomes. fsync requests OS persistence; this is not a
claim of power-fail-safe storage hardware or a transactional filesystem.

## Interruption, STOP and recovery

- A missing PC lease stops **Test 14** acquisition at worker checkpoints, using the existing
  cleanup path. Metadata/raw samples stay in RAM. No simulation fallback.
  Local Preview is independent of that lease and creates no Test 14 dataset.
- STOP during acquisition cancels the dataset; successful cleanup still allows
  automatic saving of that cancelled dataset. STOP during transfer aborts the
  transfer, leaving the dataset in RAM and partial host files preserved.
- Disconnect, framing gaps/CRC, incomplete transfer, missing acquisition data,
  overlong recording, wrong mode/configuration, disk-write/flush failure and
  lost save acknowledgement are reported separately. Background heartbeats
  continue during bounded saving work; a ten-second host progress stall stops
  the lease rather than keeping an unusable logger ready indefinitely.
- While the device remains powered and cleanup can complete, reconnect with
  the **same configuration/run ID** and `--recover --output <another-new-folder>`
  to export the retained dataset. This does not start acquisition. Recovery is
  a complete retransfer, never a silent splice of incomplete CSVs.
- A new run can replace terminal RAM data only after its host-save proof was
  acknowledged, with a fresh handshake and a different run ID. No automatic
  trial replacement or touchscreen discard of unsaved raw samples.

**Limitation:** this is automatic post-run saving, not live disk streaming at
the ADC sample rate. Pending raw RAM data can be lost on reset/power loss,
including an unplug that removes the board's only supply. Host files already
received are retained, but missing raw samples are never fabricated. Hardware
verification of nonblocking console RX, UART framing/load, reconnect, disk fault
response and timing remains necessary before relying on this workflow.

Existing 20 ms acquisition freshness and 100 ms worker-exit acknowledgement
assumptions remain. UI refresh is 33 ms, acquisition worker delay is 5 ms, PC RX
polling is nominally 10 ms. Lease/cancellation/cleanup deadlines are software
design choices, not measured physical STOP latency or formal Tests 20/26/27.

## Validation evidence

See [actual staged results and new artifact identities](../validation/pc-prototype/RESULTS.md).
Host tests use fake transports/filesystem fault injection and actual production
acquisition/recorder code with existing host substitutes. Headless LVGL tests
render the two-tab UI and Tyler's real simulated-scenario implementation without
hardware. This is development evidence; none of Tests 12–32 has been formally
passed by this task. Test 14 still needs its calibrated source/bias/reference,
uncertainty record and hardware timing/accuracy characterization. Other tests
remain disabled for the prerequisites listed in the selector and
[VERIFICATION_READINESS.md](VERIFICATION_READINESS.md).
