# Integration validation — 2026-11-25

All build/test outputs are inside `NMT-Integrated`. No original build directory
was copied or reused. No flash, monitor, serial-port, reset or stimulation action
was executed. Physical display/touch, GPIO levels, VO4 and shield behavior were
not exercised by this validation.

## Host results

| Source suite | CTest executables | Unity cases | Actual result |
|---|---:|---:|---|
| Tyler original | 9 | 125 | PASS |
| Older original | 12 | 130 | PASS |
| Integrated | 14 | 158 | PASS |

The integrated suite includes the unchanged shield tests, all four earlier
diagnostic suites, and five new tests of the actual shared GPIO/VO4 initializer
against SDK substitutes. These cover GPIO failures, LDO failure with a dirtied
output handle, success without a valid handle, correct LOW-before-power ordering,
and retention of the LDO handle on repeated initialization.

Compiler: portable w64devkit 2.11.0, GCC 16.2.0, C++17. Its published archive
SHA-256 was checked before extraction; see `host-compiler.json` for provenance.
The compiler lives only in the ignored `.cache/toolchains` directory. No system
compiler or ESP-IDF toolchain was replaced. The initial attempts without this
compiler could not configure; the recorded host logs/results are the completed
runs with the portable compiler.

Details: `host-tyler.log`, `host-older.log`, `host-integrated.log` and
`host-results.json` contain commands and complete CTest/Unity output.

The desktop SDL simulator was attempted with the native compiler. Configuration
stopped at the missing `sdl2` development package; no desktop simulator binary
was produced. See `host-desktop-simulator.log`.

## Board application builds

Toolchain: ESP-IDF 5.5.5; riscv32-esp-elf GCC 14.2.0
(`esp-14.2.0_20260121`); CMake 3.30.2; Ninja 1.12.1.
The pinned manifest, lockfile, defaults and preserved configurations were not
updated. Each application starts from a newly generated integrated build.

| Application | Actual result |
|---|---|
| Display `SIMULATION` | PASS; 1624 compile-database sources checked; no shield acquisition or stimulation implementations |
| Display `REAL_DIAGNOSTICS_NO_STIM`, zero-only digipot profile | PASS; 1600 compile-database sources checked; no shield acquisition or stimulation implementations |
| Standalone bench, `NMT_BENCH_STIM=OFF` | PASS; 578 compile-database sources checked; no pulse/stimulator implementations or symbols |

CMake's actual dependency-closure checks passed in the display and bench
configurations. All three final audits passed. Validation inspected `compile_commands.json`,
`project_description.json` and demangled ELF symbols for the absence of
`PulseGenerator` and `ShieldStimulator` implementations. Display modes also
reject shield acquisition sources/components. Per-application JSON/log files
record the exact commands, results and final audit.

Builds use CMake directly because this Windows managed execution environment
denied the asyncio pipes used by `idf.py`. Broader build execution permission
was needed for Windows compiler subprocesses and test fixture ACLs. These are
offline build/test operations; no board interface was opened.

## Preservation and remaining scope

`source-manifest.json` records 230 files across both originals before the merge.
All 230 original files match their recorded hashes. The 112 Tyler files outside
the explicitly changed integration entry points/build files are also unchanged
in this copy. `merge-audit.json` reports the byte comparisons, including unchanged Tyler
drivers, HAL/mock/safety changes, measured gain, pulse fixes, correction guard,
existing tests and configuration files. The older pure diagnostic helpers and
their tests are also compared byte for byte.

The compiler-free CMake policy tests cover invalid profile combinations,
cross-mode build-directory reuse, and stimulation implementations appearing
under another component name: **9 tests passed**. See `build-policy.log` and
`build-policy.json`.

The display diagnostic target built here selects the zero-only digipot profile;
the other restored diagnostic profiles share its source and retain their
original policy helpers/tests. They were not separately linked in this run.

Live EMG display integration remains absent. Clipping, stale data, startup
freshness and stop/restart handling are deferred prerequisites. The existing
current/impedance tables, correction-default requirement and calibration-limit
issue remain open; this merge does not bypass or claim to resolve them.

## Subsequent board checkpoint

The later user-authorized COM5 application-only flash and startup/status check
passed. This is separate from the original offline merge validation above.
Startup confirmed the NO-STIM banner and expected ELF; only `status` was sent.
COM5 was released. No pot, ADC, EMG, pulse, train or impedance command was sent.
See [the hardware checkpoint](hardware/bench-no-stim-com5-20261126T053946Z/SUMMARY.md)
and its raw/readable logs for the complete record.

## Gated shield/ADC checkpoint

The later existing-firmware COM5 check confirmed NO-STIM and VO4 initialization,
but `scan shield` returned zero addresses without a reported transport error.
The required 0x2C/0x40 pair was absent, so ADC reset/inputs were withheld and
COM5 was released. No rebuild or flash was performed. See
[the stopped checkpoint](hardware/shield-inputs-com5-20261126T055045Z/SUMMARY.md).

## Investigation clarification: PCB DC power

The user subsequently clarified that the earlier missing-device shield scans
occurred with **PCB DC power disconnected**. This applies to the earlier
integrated missing-device observations and the unsuccessful Tyler baseline
comparison. These observations must not be treated as evidence of an integration
regression under powered PCB conditions. The original transcripts and checkpoint
summaries are preserved unchanged; this is an additional interpretation note.

The later unchanged Tyler NO-STIM baseline scan at `20261126T064754Z` returned
exactly `0x2C` and `0x40`, with no transport errors reported. See its
[complete transcript](../../NMT-Tyler-Baseline/validation/shield-scan-com5-20261126T064754Z/transcript.log).
Only `scan shield` was sent; address acknowledgment does not verify ADC identity.
The integrated existing NO-STIM artifact was subsequently restored from its
unchanged binary and matching ELF (`d97043088...`), without rebuilding or editing
source. Application readback and startup identity checks passed, the NO-STIM
banner and VO4 `ESP_OK` were confirmed, zero console commands were sent, and
COM5 was released. See the
[restoration checkpoint](hardware/integrated-restore-com5-20261126T065042Z/SUMMARY.md).
Work stopped for the user to reconnect PCB power. No powered integrated
comparison is claimed by this note.

## Subsequent integrated shield/ADC check

The existing integrated firmware (`d97043088...`) subsequently passed the gated
check at `20261126T065547Z`: NO-STIM identity and VO4 success were confirmed,
`scan shield` returned exactly `0x2C` and `0x40` without reported transport
errors, `adc_reset` verified power-on register values, and `adc_inputs` completed.
Only those three console commands were sent, with each prerequisite checked
before continuing. No rebuild or flash occurred; COM5 was released. See
[the successful checkpoint](hardware/shield-inputs-com5-20261126T065547Z/SUMMARY.md)
for measured values and the complete transcript. Earlier logs remain unchanged.

## Prototype acquisition hardening — 2026-11-26

The integrated EMG driver now preserves clipped samples as invalid, rejects
stale live data/rates, confirms fresh selected-configuration startup data, and
retains timer/worker/ADC ownership across failed stop/POWERDOWN operations.
Bench ADC pause/reset paths abort when cleanup fails. Gain remains 97.5;
the HAL signatures, stimulation implementations, configuration versions and
both originals are preserved. Live-display integration remains deferred.

Actual validation: **170 host cases** across 15 executables passed, including
**12 acquisition regression cases**; **9 build-policy tests** passed; the
ESP-IDF **5.5.5** default NO-STIM bench build and stimulation-exclusion audit
passed in `bench/build-emg-no-stim`. New ELF SHA-256 begins `eb0800042...`.
The prior validated binary/ELF remain unchanged. No COM5 access, flash, reset,
or hardware operation occurred, so earlier hardware logs do not verify this build.

See [the validation record](emg-hardening/SUMMARY.md) for exact artifacts,
actual commands/results, the host runner's historical SDL aggregate status,
timing assumptions, and remaining hardware/RTOS verification limits.

## Verification-plan readiness and runner selection — 2026-11-26

The host runner now derives exit status from the suites selected for the current
invocation, before merging historical reports. Four runner regression tests
passed, including failures of each selected stage and explicit/default simulator
selection. The real `validate_host.py --suite integrated` run passed all 170 host
cases and now exits **0**, independently of the retained optional SDL result.
No firmware or hardware behavior was changed in this follow-up.

The supplied 43-page Verification Plan PDF was located and read. See
[`docs/VERIFICATION_READINESS.md`](../docs/VERIFICATION_READINESS.md) for exact
Tests 12–32 criteria/datasets, implementation gaps, procedure contradictions,
development-versus-formal evidence boundaries, and the recommended Test 21
reference-vector harness. [Preparation results](verification-readiness/RESULTS.md)
record the actual validation and PDF identity. No hardware access occurred;
historical hardware logs and the new EMG build identity remain separate.

## Corrected Rev. 3 and touchscreen Test 14 prototype

The corrected Downloads-folder PDF identifies **Rev. 3, 11/20/2026**. It resolves
the previously reported Test 15 procedure-placement and Test 16 five-versus-30
reading contradictions. The readiness assessment now uses that source; older
assessments and hardware logs are preserved as history.

A separate `verification/` NO-STIM touchscreen app now supplies Test 14 setup,
30 non-overlapping one-second windows, raw/peak-to-peak recording, cancellation,
cleanup and CSV export, without changing the existing simulation/diagnostic
boundaries or reimplementing completed EMG fixes. Actual validation passed:
**178 host cases**, **6 offline export tests**, **10 build-policy tests**, and
ESP-IDF **5.5.5** compilation/linking with a **1604-source** NO-STIM audit.
Final new ELF SHA-256 begins `7509841b4...`; it has **not** been flashed or tested
on hardware. [Full results and artifact identity](verification-interface/RESULTS.md)
describe remaining physical/UI/calibration limits. No COM5, reset or hardware
operation occurred. Recording completeness is not a formal verification pass.

## Verification application-only deployment and passive startup

The existing `nmt_verification` binary/ELF (`7509841b4...`) was subsequently
deployed after rechecking hashes, 1604-source NO-STIM audit, resolved settings,
actual resident bootloader identity/checksum and partition table. The image and
its sector-rounded write fit the actual single 1 MiB factory app at 0x10000.
Only that app was flashed; resident bootloader/table and the protected region
below the app compared unchanged after writing. No erase-all/repartition.

Startup confirmed matching ELF, NO-STIM, shared GPIO/VO4 success, display and
GT911 initialization and return from UI startup. COM5 was released; zero console
commands or input values were sent and acquisition was not requested. PCB DC
was disconnected. A nonfatal LEDC GPIO26 warning remains recorded; physical
screen appearance/touch operation were not verified. See
[the complete checkpoint](hardware/verification-startup-com5-20261126T210514Z/SUMMARY.md).
This adds startup evidence only, not formal Test 14 or acquisition validation.

## Verification presentation restyle (build-only)

Verification now uses Tyler's shared presentation assets with Setup, real
Live Signal preview and Test 14 pages. Mandatory metadata/confirmation,
gain 97.5, recorder/CSV semantics, cleanup ownership and NO-STIM boundaries
remain; global STOP stays visible during acquisition and export. No clinical
or simulated measurement components were imported.

Validation passed: **183 host cases / 17 executables**, **1 actual-LVGL headless
view test**, **6 CSV**, **4 runner** and **10 build-policy** tests, plus ESP-IDF
**5.5.5** Verification and SIMULATION builds. The final Verification audit checked
**1615 sources** and excluded simulation, clinical algorithms and stimulation
implementations. All **230 original hashes** remain unchanged.

New ELF SHA-256 starts `6d0d04a347...`; binary SHA-256 starts `90c0d322e9...`,
**1062624 bytes**. It fits its compiled 8 MiB factory partition but exceeds the
previously observed 1 MiB resident app partition. **Not flashed**; no COM5,
reset or hardware operation. Earlier `7509841b4...` deployed artifacts are
archived separately and their hardware evidence does not transfer to this build.
See [full restyle results, identities and offline renders](verification-restyle/RESULTS.md).

## Restyled Verification deployment preparation - read-only

Rechecked the `6d0d04a347...` artifacts and NO-STIM audit without rebuilding.
Read COM5 chip/security/flash identity and actual table, then saved a complete
32 MiB backup with matching chunk/whole-device digests and SHA-256
`7a9072cf4456db6ed0b8c7fd90738681f7e226f4ae98d40bb72352112ac52b6c`.
COM5 was released; the board remains in its RAM download-stub session.
No flash erase/write, eFuse write, firmware-console command or application boot.

The resident 1 MiB factory does not fit the new image. A proposed table/app-only
deployment with the build's 8 MiB layout preserves the compatible resident
bootloader and every byte outside two specified sector ranges. However, the
extra 16 KiB app-write range contains **16336 non-FF residual bytes**; expansion
also reclassifies most of a verified retained Brookesia demo image, which the
proposed writes would preserve physically. These are identified data effects,
not empty-space assumptions or authorization to replace them.
See [the preparation summary and exact recovery/deployment plan](hardware/verification-deployment-prep-20261127T031857Z/SUMMARY.md).

## Authorized restyled Verification deployment and passive startup

Deployed the existing binary/ELF `6d0d04a347...` after explicit user authorization
covering the documented table/app ranges and identified residual-byte replacement.
First saved/hash-verified a second complete 32 MiB backup outside both project
and workspace at `C:\esp\NMT-Backups\verification-predeploy-20261127T034127Z`.
Both backup copies match SHA-256
`7a9072cf4456db6ed0b8c7fd90738681f7e226f4ae98d40bb72352112ac52b6c`.

Board identity/security/flash and current preimages matched; whole-device
prewrite MD5 matched the backup. Wrote only table sector `[0x8000,0x9000)`
and app sectors `[0x10000,0x114000)`. No bootloader/eFuse write, whole-chip or
factory-partition erase, application edit or rebuild. Both payload digests passed.

Independent 32 MiB readback and the approved offline checker matched every
planned byte, SHA-256
`5bb699bc228b89de253a7e57d4c52e466c5d920171bee7937f78c8793d30a90f`.
Every byte outside the two authorized ranges, including the bootloader, NVS/raw
PHY, retained demo image and remaining residual regions, compared unchanged.

Only after that gate passed, normal boot/capture confirmed full ELF identity,
NO-STIM, shared GPIO46/47 LOW/VO4 success, display/GT911/LVGL initialization and
return from app_main without observed panic/reset loop during 30 seconds.
GPIO26/backlight and other existing warnings remain recorded. COM5 released;
zero firmware-console/touch commands, preview, recording, metadata entry or
stimulation requests. PCB DC disconnected. Physical screen/touch operation
and acquisition/formal verification were not established.
See [complete actual deployment/startup evidence](hardware/verification-deploy-com5-20261127T034127Z/SUMMARY.md).

## PC-supervised two-tab prototype — 2026-11-29, offline only

Implemented Monitor/Verification, separate explicit DEMO and REAL_NO_STIM
builds, Tests 12–32 readiness selection (only existing Test 14 enabled), and
host-configured automatic post-run CSV saving with a real handshake,
heartbeat, integrity/semantic validation and separate device/host-save states.
Acquisition/recorder implementations, gain 97.5, SDK/component pins,
correction guard and originals are preserved.

Actual results: **189 native cases / 18 executables**, **13 logger**, **6 CSV**,
**4 runner**, **12 build-policy** Python methods, headless LVGL/SimDevice checks
and both ESP-IDF 5.5.5 builds passed. Dependency/source/symbol audits confirm
NO-STIM boundaries, no simulation in real mode and no acquisition in DEMO.
Original preservation audit: 230 original hashes / 104 Tyler files unchanged.

New, **unflashed** real ELF `4714a10f1...` (binary 1,075,808 bytes) and DEMO ELF
`332f74c92...` (binary 1,049,632 bytes) have separately saved matching artifacts.
No COM5/serial, flash, reset or hardware access occurred. Historical
`6d0d04a347...` deployment evidence does not transfer to these builds.
Physical timing/UART/touch/acquisition still require characterization; pending
RAM can be lost on power failure. No formal verification pass is claimed.
See [complete staged results, hashes and limitations](pc-prototype/RESULTS.md)
and [operator/developer workflow](../docs/PC_SUPERVISED_PROTOTYPE.md).

## Existing DEMO application-only deployment — 2026-11-29

Deployed the existing `332f74c926...` DEMO artifact without application edits
or rebuilding. Rechecked hashes, matching ELF, compiled DEMO/NO-STIM mode and
physical acquisition/stimulation exclusion. Actual board identity/security,
32 MiB flash, known resident bootloader and installed 8 MiB factory table
matched the expected records. No unexpected layout or data impact.

Backed up and hash-verified `[0x10000,0x111000)` (1,052,672 bytes), SHA-256
`bf75cf8accf8e48109e91e53ddba66e442ab3679aaf0663e76556e76987b60e1`.
Wrote only the 1,049,632-byte application at 0x10000. Full affected-sector
readback matched exactly; the entire prefix compared unchanged and both
complete outside-region device digests matched. Bootloader, table, NVS and
all other flash regions preserved; no whole-chip/factory erase.

Passive 30-second startup confirmed full matching ELF, DEMO / NO STIMULATION,
GPIO46/47 LOW, VO4 success and display/GT911/LVGL initialization. Existing
startup warnings remain. COM5 released; PCB DC disconnected, zero firmware
console/touch/test commands and no acquisition/recording/stimulation request.
This does not establish physical screen/touch interaction or formal testing.
The real prototype build remains unflashed. An initial helper representation
comparison error stopped before writes, was corrected, and both attempt logs
are preserved. See [complete deployment evidence](hardware/prototype-demo-com5-20261129T205442Z/SUMMARY.md).

## Identity-only link check — 2026-11-29, offline implementation

Added `pc_logger.py --check-link` with mandatory expected mode/full ELF and no
measurement configuration. New firmware CHECK1 sessions reject configuring,
arming, acquisition and export dispatch; the UI shows PC connected — test not
configured with Run disabled. Three challenge echoes, acknowledged close,
saved evidence and port close are required for success. Existing recording
metadata requirements remain mandatory.

Actual validation: **19 Python logger methods**, **191 native cases / 18
executables**, headless LVGL UI checks and both ESP-IDF 5.5.5 builds passed.
NO-STIM dependency/source/symbol audits and 230-original/104-Tyler-file
preservation checks passed. SDK/component/configuration versions, gain 97.5,
acquisition and Test 14 implementations remain preserved.

New **unflashed** real ELF `db8ff3a636...`, DEMO ELF `1e88a06b1a...`.
No COM5/serial access, reset, flash or hardware operation occurred during this
task; no deployment/backup investigation was repeated. Older hardware logs
are historical, and earlier images do not support CHECK1. See
[exact command, complete hashes, evidence and limitations](link-check/RESULTS.md).

## Real link-check firmware deployment — 2026-11-29

Existing real ELF `db8ff3a636...` deployed without rebuild/source edits after
explicit authorization for DEMO/residual replacement in `[0x10000,0x118000)`.
Artifact/NO-STIM audit, actual board/security, 8 MiB resident table and known
bootloader checks passed. Full 1,081,344-byte affected-sector backup verified,
SHA-256 `4f8f91dd27d330962cbd8092b236d5e9cc61aaf45e4a27c07ab112645c99a3fe`.
Additional sector `[0x117000,0x118000)` contained 4,089 non-FF bytes; 4,085
bytes changed. No broader write or partition/bootloader write/erase.

Application-sector exact readback and all outside-range preservation digests
passed. Startup with matching ELF confirmed REAL_NO_STIM, GPIO46/47 LOW, VO4
and display/GT911/LVGL initialization. Capture closed before a new logger
connection. The documented identity-only check then **failed** waiting for
WELCOME: zero received bytes, **0/3 challenges**, no close acknowledgement,
**exit 1**. Failure evidence saved, COM5 released; no retry or further hardware
action, measurement configuration, acquisition/recording/export or stimulation.
Deployment success is separate from this failed link check; no formal pass.
See [complete actual session evidence](hardware/link-check-real-deploy-com5-20261129T225744Z/SUMMARY.md).

## Transport investigation and host timing correction — 2026-11-29

The unchanged deployed real ELF `db8ff3a636...` passed a bounded identity-only
diagnostic: matching full identity, **3/3 challenges**, acknowledged close,
saved actual TX/RX and COM5 released. **Zero resets**, no configuration,
acquisition/export or stimulation. A logging-only helper abort before traffic
was preserved; the corrected continuation completed the exchange.

The exact earlier failure remains unisolated: the successful diagnostic used
two-second settling, explicit flushing and fresh response deadlines. Firmware
UART0/115200/GPIO38 RX/GPIO37 TX, sole receiver, VFS routing and framing were
inspected. Actual responses prove the existing direct-FIFO RX/parser path works
in that condition, so no speculative UART firmware change was made.

Offline regressions reproduced a host timeout anchored before serial open and
missing explicit flush. Added flush and anchored HELLO's RX clock after drain,
preserving missing-heartbeat detection and all identity/recording gates.
**22 logger methods passed**. No firmware source/build/artifact changed or was
flashed; the updated host CLI was not re-run on hardware. See
[demonstrated facts, source references, logs and limitations](link-transport-fix/RESULTS.md).

## Updated normal production CLI check PASS — 2026-11-29 Mountain time

Ran the updated `pc_logger.py --check-link` once against deployed real ELF
`db8ff3a636...`, with full expected hash and a new evidence directory. No
diagnostic helper, reset, retries, rebuild or flash. Actual matching identity,
**3/3 challenges**, acknowledged closure, saved evidence and **exit 0**.
COM5 released. Total process **3.3291905 seconds**, host-observed round trips
**141 ms each**. Incoming CRC/session/sequence/payloads independently verified
offline afterward. No measurement configuration, preview, acquisition,
recording/export or stimulation. This one pass does not isolate the earlier
failure or establish measurement/formal verification. See
[complete actual production CLI evidence](hardware/production-link-check-20261130T030027Z/SUMMARY.md).

## Local Monitor Preview — offline implementation

Added explicit Start Preview in real Monitor through the existing shared
worker/ADC/ShieldEmg path, with measured rate/quality, persistent STOP and cleanup
ownership handling. It needs no PC logger or recording metadata, creates no
Test 14 dataset/CSV/accuracy result, invalidates ordinary logger readiness and
preserves check-only latch restrictions. Formal recording remains gated by
its full metadata/logger handshake; retained datasets are preserved.

Actual results: **199 native cases / 19 executables**, **22 logger methods**,
headless LVGL controls/rendering and the **real-only ESP-IDF 5.5.5 build** passed.
NO-STIM audit and 230-original/104-Tyler-file preservation checks passed.
Acquisition/recorder implementations, gain 97.5, host logger and frozen configs
are unchanged. DEMO application was not rebuilt.

New **unflashed** real ELF `23b3eb3fad...`, binary 1,081,536 bytes. New offline
sector footprint ends at 0x119000, beyond the prior application's authorized
0x118000 range; no deployment/current-board assessment was performed here.
No COM5/serial, flash, reset or hardware access. Physical Preview timing and
ownership/restart still require characterization. See
[complete results, artifacts and limitations](monitor-preview/RESULTS.md).

## Existing Preview application deployment PASS — 2026-11-29 Mountain time

Deployed existing real ELF `23b3eb3fad...` without rebuild/application source
changes, within the explicitly authorized `[0x10000,0x119000)` range. Current
board/security/bootloader/8 MiB layout and application/residual preimages matched.
Full 1,085,440-byte affected-sector backup hash verified, SHA-256
`6ba3de21b8e6a36b2d62ff70201be8eab25085f3fd9d75a9ca53c8ffbb34bc18`.
Only the application was programmed. Exact sector readback and complete
outside-region preservation checks passed; bootloader/table/NVS and all other
regions preserved. Additional sector contained 4,087 non-FF bytes; 4,085 changed.

One passive 30-second boot capture with matching ELF confirmed REAL_NO_STIM,
GPIO46/47 LOW, VO4 success, display/GT911/LVGL initialization and app_main return.
COM5 released, PCB DC disconnected. **No check-link afterward**, no Preview,
recording, firmware-console/touch or stimulation requests. Physical Preview
operation/STOP/restart remains unverified. See
[complete actual deployment/startup evidence](hardware/preview-deploy-com5-20261130T043611Z/SUMMARY.md).

## Preview missed-sample offline investigation — 2026-11-29 Mountain time

Operator reports missed increasing slowly after restart. Source comparison finds
the same core-1 priority-23/400-us acquisition path in bench and Preview; the
5-ms Preview worker supervises acquisition. Chart rendering runs after EMG
snapshot locks are released, but periodic snapshot copies, rendering and memory/
interrupt contention remain unmeasured latency candidates. Missed is cumulative
conversion-counter loss; SPS is the latest approximately one-second fresh-read
rate. Zero bus errors does not establish lossless acquisition.

Added three deterministic acquisition regression cases; integrated host suite
passed **202 cases / 19 executables, exit 0**. No production source/configuration,
timing, gain or firmware artifact change; no rebuild or hardware access. Existing
Preview source/artifact hashes rechecked. Root cause requires timing evidence
before tuning. See [findings, source comparison and limitations](preview-missed/RESULTS.md).

## Optional Preview timing diagnostics — completed 2026-11-30 Mountain time

Added opt-in bounded RAM timing/counter diagnostics, post-cleanup-only export,
and a chart-disabled real comparison build that preserves GUI/status/STOP.
Gain, ADC settings, 400-us polling, priorities, freshness/invalid-data handling,
cleanup ownership, NO-STIM and recording/session gates remain unchanged.

**PASS:** 221 native case executions / 20 executables; 2 headless GUI executables;
target lock-free atomic compile probe; ESP-IDF 5.5.5 diagnostic bench and both
real Preview variants, with compiled-mode/dependency/ELF/image/hash audits.
New unflashed ELF prefixes: bench `116f87b00d...`, chart ON `53810b6219...`,
chart OFF `5857bdcae4...`. SDK configurations match their prior respective
baselines byte-for-byte. Historical Preview artifacts/logs are preserved.

No COM5/hardware access, reset or flash. Runtime timings and the cause of missed
conversions remain unverified. See [actual results, artifact hashes and limits](preview-timing/RESULTS.md)
and [later controlled comparison](../docs/EMG_TIMING_DIAGNOSTICS.md).

## December 1 readiness freeze — prepared 2026-11-30

Feature development frozen; no firmware/UI/logger source change or rebuild.
Prepared [tomorrow checklist](../docs/TOMORROW_CHECKLIST.md), exact command/recovery
index and read-only offline config/timing/CSV evidence checks. Updated the matrix's
outdated Test 14/20 implementation gaps without changing acceptance criteria.
Equipment is reported available; actual Test 14 reference, uncertainty and
calibration records remain outstanding. Existing normal Preview can perform the
recording workflow without a new deployment if clean acquisition is achieved.

PASS: frozen source/artifact/PDF/backup hashes; 20 native test executables;
22 existing fake-transport logger methods; 6 offline evidence-helper methods.
No COM5/hardware access, reset or flash. Formal tests remain unpassed. New timing
deployments need fresh checks/backups and authorization for the added sectors.
See [actual preparation results and remaining hardware gates](readiness-20261201/RESULTS.md).

## Authorized timing-comparison read-only preflight PASS — 2026-11-30 Mountain

Actual ESP32-P4 v3.2/MAC/security/32 MiB flash, known v5.5.5 bootloader and resident
8 MiB factory table match. Resident normal Preview `23b3eb3fad...` is exact.
Fresh `[0x10000,0x11B000)` backup, 1,093,632 bytes, fsync/disk-reread/device-digest
verified; SHA `41fc47a854d47dcc5c00afa9c724ba5084b223b94be80b85b60beed01b2b0bd7`.
Full-flash before/after MD5 identical; no flash content changed.

Two extra sectors contain 4,077 + 4,071 non-FF bytes and match historical retained
contents. Prospective impacts for all three apps are recorded; no new overwrite
authorization is inferred. One explicit MCU reset total; initial tuple/list
security-comparison harness stop preserved, then no-reset continuation succeeded.
No flash write, application boot, firmware command or acquisition. COM5 released;
board remains in RAM/download mode. See
[actual backup, impact, identity and stopping-point record](hardware/timing-preflight-com5-20261201T025115Z-continued/SUMMARY.md).

## Authorized diagnostic NO-STIM bench deployment PASS — 2026-11-30 Mountain

Deployed existing ELF `116f87b00d...` application-only within the explicitly
approved `[0x10000,0x66000)` sector range, no rebuild. Fresh board/layout/security/
preimage and affected-sector backup checks passed. Complete sector readback
matched, SHA `3617161604b3e0d33067898f863be8c80109daa1a3991eb688246a5096a598e4`;
all outside flash digests and byte-exact prefix matched before boot.

One normal boot/passive 30-second capture confirmed matching `nmt_bench`/ELF
prefix/IDF, NO-STIM, GPIO46/47 LOW and VO4 success, then bench prompt. COM5 released.
Firmware built-in scans ran with PCB DC disconnected; no powered shield/ADC
claim. No host application commands or acquisition. Original pre-write flash-ID
stop retained; session-local 24-bit JEDEC decoding fixed the SDK register-width
handling without changing firmware or omitting identity checks.
See [complete deployment/startup evidence](hardware/timing-bench-deploy-com5-20261201T040204Z-continued/SUMMARY.md).

## Powered diagnostic bench comparison — stopped on clipping, 2026-12-01 Mountain

User accepted post-stop clipping detection without periodic statistics. Fresh
NO-STIM status, exact shield scan 0x2C/0x40 and ADC reset passed. Captured one
30-second trial and its complete full-ELF-matched timing report; STOP confirmed
worker release/ADC POWERDOWN. Report: fresh 58,745, **clipped 10,147 (17.27%)**,
missed 1, duplicates 16,480, bus 0, coalesced 0. Missed stayed at 1 after the
first checkpoint; later 29.004 s had no additional misses (~1952.317 fresh SPS).

Stopped the comparison at that failure; no trial 2. User then reported open
external EMG leads with loose copper wires and no connected source. This is
not a clean controlled baseline or evidence for changing gain/timing. Complete
raw UART/timing evidence retained, COM5 released, no MCU reset/flash/pot/stimulation.
Test 14 remains blocked by clipping/setup/reference prerequisites. See
[actual trial, measurements, limitations and stopping point](hardware/timing-bench-comparison-com5-20261201T071434Z/SUMMARY.md).


## 2026-12-01 ? Offline stimulation/current/impedance readiness

Implemented measured current-calibration observation/import validation, bounded
one/four-pulse bench and host capture workflows, raw impedance capture with ohms
explicitly unavailable, cleanup lockout and rejection of supramaximal over-limit
targets. Explicit stimulation bench only; NO-STIM boundaries, code21/current30 mA
caps, gain97.5 and hardened EMG preserved. No UI feature work or hardware access.

Actual results:21/21 native executables (229 cases),17 host workflow regressions,
12 existing +3 additional build-policy regressions and4 validation-runner tests
passed. Both ESP-IDF5.5.5 bench targets built and were independently audited;
final STIM ELF b73ec6a2e606637fad75f9311d100d1aa5c2f20cc93ec91b6016138cf975a919;
final NO-STIM ELF f1a97f847bdd6d6d7baacd33bcb5da77881ff2a219d643217ecb23be7f321c2d.
Neither flashed; no measured table exists, mA requests remain blocked. Existing
recovery binaries/hardware logs preserved. The earlier open-lead run stays
timing-only/quality-failed, not a clean baseline or formal verification.

See [actual results and remaining blockers](stimulation-readiness/RESULTS.md),
[sealed artifact manifest](stimulation-readiness/release/MANIFEST.json), and
[requirements/commands/fixture review packet](../docs/STIMULATION_READINESS.md).


## 2026-12-01 ? Existing local Preview restored for setup-check preparation

Fresh status identified the diagnostic NO-STIM bench; user confirmed PCB DC off
and approved restoring only[0x10000,0x66000). Actual board/layout/security/loader,
fresh bench preimage and preserved Preview tail passed. Restored existing
23b3eb3fad7f434109333522a7e9b80aa300fb0bd675b9203d5c500bd465e113 Preview
with no rebuild; full app readback and every outside-region digest passed.
One passive REAL_NO_STIM/GPIO/VO4/display/touch startup passed; COM5 released.
No check-link, acquisition, recording or stimulation. First prewrite attempt
stopped on a host tuple/list comparison; all actual fields matched offline.
Preserved that attempt, tested exact serialized comparison and resumed ROM
without a second entry reset or any weakened identity/security gate.

[Complete restore/setup-stage evidence](hardware/preview-prefix-restore-com5-20261201T221550Z-continued/SUMMARY.md).
Generator remains off per setup; divider return/bias and no-person confirmation
are pending before the next guided Preview step. No formal Test14 pass/data.


## 2026-12-01 ? Repeat timing comparison bench deployed, no acquisition

User-approved existing diagnostic NO-STIM ELF116f87b00d... deployed only to
[0x10000,0x66000), with fresh board/layout/security/Preview preimages and verified
affected-sector backup. Exact readback and all outside-range checks passed; one
passive matching NO-STIM/GPIO/VO4 startup passed; COM5 released. PCB DC/generator
OFF per user. No rebuild or host application/ADC/EMG/pot/stimulation commands.
[Complete record and recovery](hardware/timing-repeat-bench-deploy-com5-20261201T224104Z/SUMMARY.md).
One controlled-input30-second trial script is prepared but NOT EXECUTED; powered
preflight/acquisition authorization and post-stop detection admission remain.
No clean baseline or formal verification pass is claimed by this deployment.
