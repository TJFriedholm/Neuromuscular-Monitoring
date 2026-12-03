# NO-STIM touchscreen Verification prototype

**Version scope:** the current source has moved to the two-tab
[PC-supervised prototype](PC_SUPERVISED_PROTOTYPE.md). Its metadata forms are
replaced by host configuration and a live logger handshake; the existing
recorder/CSV data semantics below remain. This document retains the earlier
three-page workflow and its historical `6d0d04a347...` startup/deployment record.
New real/demo builds have separate identities and no hardware validation from
that record. See [current results](../validation/pc-prototype/RESULTS.md).

Reference: corrected **Verification Plan Rev. 3, 11/20/2026**, Downloads-folder
PDF SHA-256 `1832b7dd9e71b3b9bda519cdb1ed60547a6fee1dc6069923d04ccfebff1b0d1d`.
Test 14 is on p.20 and its statistical limits on pp.12–13. Corrected Tests 15/16
are assessed in [VERIFICATION_READINESS.md](VERIFICATION_READINESS.md). Document
procedures are requirements, not hardware actions performed during this task.

## Boundary and build

`verification/`, project `nmt_verification`, is a **separate NO-STIM application**.
It preserves the existing simulation, display diagnostics and bench applications.
It links acquisition, a pure Test 14 recorder and LVGL/BSP, excluding stimulation,
clinical correction/calibration and the simulated patient. It has Setup,
Live Signal and Test 14 pages; it does not implement all of Tests 12–32.

`ui_presentation` shares Tyler's palette, IBM Plex fonts, cards, buttons and
numeric keypad with the existing UI. It requires only LVGL. The clinical `ui`
component consumes these same assets, but Verification does not link that
component or its models/controllers. Fonts stay in their existing source folder;
their build ownership moves to the shared presentation component.

The manifest, dependency lockfile, defaults and partition CSV are byte-identical
copies of the display project's pinned versions. BSP owns I2C1 GPIO7/8; the
shield retains I2C0 GPIO28/29. Shared LOW/VO4 initialization runs first; failure
prevents further operation. Display/touch and ADC handle creation must succeed
before recording becomes available. **No acquisition starts at boot.** Output
disabled is not HV off. No pot or stimulation commands are exposed.

Build only, without flashing or monitoring:

```text
python -B tools/validate_builds.py verification --jobs 12
```

Artifacts are in `verification/build-verification`. This application has its
own identity: prior `eb080004...` bench and `d97043088...` hardware logs do not
verify it. The prior stale/clipping/startup/ownership fixes were not repeated.

The copied display partition table reserves an **8 MB factory app**. Historical
bench captures show a **1 MB resident factory app**. Each deployment must
verify image size and actual resident layout and use an explicitly reviewed
partition/deployment plan; do not assume the prior bench app-only procedure
applies to this application. The restyle exceeds that historical 1 MiB app
partition; its initial [restyle results](../validation/verification-restyle/RESULTS.md)
were build-only. It was subsequently deployed under explicit authorization with
the generated **8 MiB factory table**, preserving the resident bootloader.
A second full backup outside the workspace, preimage checks, and exact 32 MiB
post-write readback passed before startup. Matching ELF `6d0d04a347...`, NO-STIM,
shared GPIO/VO4 and display/touch initialization were confirmed; COM5 released.
See [deployment/startup record](../validation/hardware/verification-deploy-com5-20261127T034127Z/SUMMARY.md).
No preview, recording, metadata entry or stimulation was requested. Physical
screen/touch operation and acquisition remain unverified; GPIO26 warning retained.
The previously deployed `7509841b4...` identity and its hardware logs describe
the earlier interface, not this build. Its exact binary/ELF/configuration are
archived in `validation/verification-deployed-7509841b4/`.

## Intended later workflow

1. Prepare the plan's calibrated differential low-level source, required bias,
   verified attenuator/reference and uncertainty record externally. This was
   **not done on hardware** during development.
2. On **Setup**, enter **actual measured reference mV peak-to-peak**, **absolute uncertainty
   mV peak-to-peak**, and run/operator/PCB/fixture/source/meter calibration IDs.
   Fields start blank; nominal 1 mV is never filled in as measured calibration.
   Numeric fields use Tyler's shared 789/Delete, 456/decimal, 1230 keypad.
   Equipment IDs use a paged alphanumeric keyboard; **Next** cycles its pages;
   **Delete**, **Space** and **Done** edit/save. Navigation cancels an unsaved edit.
   Missing fields remain marked; only finite positive reference, finite
   nonnegative uncertainty and nonblank IDs enable confirmation-based recording.
   Keys are 116-pixel targets with 58-pixel gaps; intended setup/button targets
   follow the same spacing. This is not a physical Test 32 geometry result.
3. **Live Signal** shows real input-referred ADC samples, measured SPS and driver
   counters during recording or an explicitly requested **Start preview**.
   Preview uses the existing ADC startup/cleanup path and creates no recording
   dataset. STOP preview before recording, then return to Setup and confirm the
   reference, bias, nominal 1 mVpp / **100 Hz input** and settled signal. Editing
   any metadata or starting preview clears confirmation. Confirmation is an
   operator attestation, not an automatic calibration check.
4. On **Test 14**, press **Record 30 x 1s**. Metadata is frozen. A background worker verifies ADC
   reset/identity and starts the existing 400 kHz, gain **97.5** EMG configuration
   with fresh-conversion validation. No added digital filter or gain adjustment.
   LVGL performs neither ADC transactions nor synchronous console exports.
   Setup confirmation and all metadata remain mandatory at the UI and backend
   recording boundaries. An active preview, export or failed cleanup blocks recording.
5. Thirty disjoint one-second windows are recorded. Progress and the latest
   window's input-referred peak-to-peak amplitude are shown. **STOP** cancels at
   worker checkpoints, preserving partial data. Invalid samples, stale data,
   overwrite, gaps or capacity errors stop the recording early.
6. Acquisition is stopped after completion, cancellation or failure. Cleanup
   failure invalidates the run and blocks restart; STOP retries cleanup. No board
   reset or automatic trial replacement is used to recover.
7. **Export CSV** on Test 14 sends metadata, raw samples, all completed window results,
   failure/cleanup status and preview analysis over the console. Capture the full
   `NMT_TEST14_BEGIN` through `NMT_TEST14_END` block externally. Export completion
   means console output flushed, **not a host file saved**.
   Raw output is typically a few megabytes; at 115200 baud, export can take
   several minutes. Recording is already stopped and the UI remains responsive;
   do not truncate the capture before the ending marker.
   The global red **STOP** stays visible and enabled on all pages and editors,
   including during export. During acquisition it requests worker cancellation;
   during export acquisition is already stopped, and STOP acknowledges that
   fact while preserving the CSV transfer. Export requires successful cleanup.
8. **Discard / new** requires a second confirmation press before deleting the RAM
   dataset. Reset or power loss also loses it: export before either action.

Storage is bounded at **120000 raw PSRAM samples** (about 1.92 MB with current
16-byte samples). Allocation failure prevents operation. No SD card/driver is
used, preserving VO4 ownership. Source traceability and the completeness of
operator-entered instrument IDs remain the operator's responsibility.
SDK SD support is still a transitive BSP dependency; the application does not
initialize it or call SD/file-storage APIs.

The waveform converts real input mV to integer µV for display only, with a
labelled symmetric autoscale (minimum ±250 µV); it never changes gain or filters.
Invalid samples are LVGL gaps, with an explicit INVALID message. Missing,
starting, stopped and stale/fault states are labelled; stopped or unavailable
data clear both trace and rate, including immediately upon a STOP request.
Counters after stopping are labelled history. No TOF, current or impedance
results are displayed or inferred.
The view refreshes every 33 ms; the worker normally checks cancellation between
5 ms delays and stream drains. These are scheduling choices, not measured STOP
latency guarantees. Hardware response, rendering load and timing remain unverified.

## Data semantics and timing

One continuous configured ADC stream is divided into
`[start+n seconds, start+(n+1) seconds)` intervals. The ADC/filter is not restarted
between windows. Non-overlap alone does not prove statistical independence.
If the approved protocol requires a separate ADC START per trial, that is an
additional owner decision, not a claim this implementation makes.

An additive `ShieldEmg::copy_since` recording API supplies stream index, retained
invalidity and monotonic **RDATA read-time** timestamps. It rejects stale/faulted
data and overwritten cursors. A drained watermark is captured under the ring
lock so windows close only after all already-published data through that instant
are processed. These timestamps are **not independent DRDY measurements** and
cannot replace Test 20's external timing measurement.

Clipped/missed NaNs, stale acquisition, gaps, storage exhaustion or fewer than
two samples in a full window invalidate recording. Partial failed/cancelled data
remain exportable; failures are not silently replaced to manufacture 30 trials.
The existing **20 ms freshness** and **100 ms exit acknowledgment** policies are
unchanged and still require hardware timing verification.

The recorder exports count/rate per one-second window and input-referred
peak-to-peak amplitude. Preview error is explicitly
`100*(measured_pp-reference_pp)/reference_pp`; preview analysis uses the five
errors' sample standard deviation and `mean_error ±10.220*s_error` (n = 5, reduced from
the plan's 30 for lack of time: [VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md)). The plan still
references an equation not explicit in its extracted §6.3.2 text. This conventional
signed-relative formula is **labelled for review**, not asserted to resolve the
document issue. Uncertainty is recorded, not applied as a correction or relaxed
acceptance allowance. **No formal PASS/FAIL is generated**; every export says
`formal_verification=NOT_ASSESSED`. The ±5% individual/interval criteria remain
unchanged and require reviewed formal analysis and justified assumptions.

Metadata include full ELF/SDK identity, plan hash, reference/uncertainty and IDs,
gain, nominal analog filter information, timestamp basis, termination state and
cleanup success. Actual calibration, input bias/settling and filter response
remain external characterization requirements.

## Save an existing captured export offline

```text
python -B tools/extract_test14.py captured-console.log new-output-folder
```

This tool **never opens a serial port**. It requires exactly one complete export
and refuses an existing output directory. It checks sequence continuity,
one-second boundaries, sample counts, finite completed-window data, consistency
of raw peak-to-peak/error values and cleanup status. It writes `samples.csv`,
`windows.csv` and `metadata.json`, including the capture SHA-256. Failed/cancelled
states remain evidence, not successful runs. Keep the original capture; saved
data are still development evidence pending protocol/reference/formal review.

## Validation and limits

Host tests cover incremental recording, five disjoint windows, boundary
assignment, invalid samples, gaps/overwrite, capacity, cancellation, metadata,
timestamps, CSV quoting and offline integrity checks. Build-policy tests reject
stimulating flags and retain existing mode boundaries.

The restyle adds host tests for metadata/action gates, invalid gaps, rate/trace
suppression and units, plus a headless actual-LVGL event/render check. Renders
were inspected offline; they are not physical touch or acquisition evidence.
No COM5 access,
flash, reset, signal injection, amplitude calibration, PSRAM/load timing,
touchscreen operation or formal Test 14 run occurred for this application.
The corrected Test 15/16 procedures do not create their missing calibrated
impedance/stimulation capabilities. Live clinical-display integration remains
outside this separate verification workflow.
