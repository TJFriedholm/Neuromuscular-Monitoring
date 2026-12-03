# Verification readiness — Tuesday, December 1, 2026

Prepared November 30 (America/Denver). **Feature freeze: no firmware, UI, driver,
logger, calibration or timing changes. No hardware accessed during preparation.**
Use corrected Rev. 3 PDF, SHA `1832b7dd9e71...`; acceptance criteria are unchanged.
Equipment is reported available; actual Test 14 reference/uncertainty, equipment
IDs and calibration records have not been supplied. No complete formal Test
12–32 pass is established. See the [matrix](VERIFICATION_READINESS.md).

## First priority: complete Test 14 + verified PC save

- [ ] Run the [offline commands](VERIFICATION_SESSION_COMMANDS.md); verify frozen artifacts and backup hashes.
- [ ] **Hardware:** confirm the existing REAL_NO_STIM Preview full ELF `23b3eb3fad...`, VO4/display startup. No deployment is needed for this shortest path. Stop any Preview before recording; skip `--check-link` and its Preview-disabling latch.
- [ ] **Hardware/metrology:** 100 Hz, nominal 1 mVpp, reviewed differential EMG input/bias fixture. Independently measure actual input amplitude and absolute uncertainty in mVpp; record their basis, equipment/calibration/PCB/operator IDs, gain **97.5**, filters and rate. Rev. 3 p.20 step 3 requires both reference and uncertainty. Nominal settings/placeholder zeros cannot establish ?5% accuracy.
- [ ] Copy/fill the **UNCONFIGURED** template with actual values, confirm setup, validate offline. Persistent misses, clipping, staleness or cleanup failure remain a go/no-go blocker for a clean dataset. Do not fabricate metadata to test transport.
- [ ] **Hardware:** normal configured logger ? actual READY handshake ? touchscreen Test 14 / Run. Keep STOP available. Collect **5 non-overlapping one-second windows** (reduced from 30 for lack of time: [VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md)); allow additional minutes for export/save. Do not unplug/reset while RAM data is unsaved.
- [ ] Require logger **exit 0**, complete/transfer/host-save/save-ack flags, `HOST_SAVED.json`, six matching file hashes and the offline saved-evidence check. Device completion alone is insufficient.
- [ ] Preserve failed/cancelled runs (**exit 2**) and partial files. Recover retained RAM using the **same** config/run ID and a **new** folder; no reset/reflash first. This exercises failure handling, not a complete Test 14 pass.
- [ ] **Formal review:** every error and `mean_error ± 10.220 × sample_SD` (k for n = 5; the plan's 3.743 is for n = 30) within ?5%?+5%, justified assumptions, owner-confirmed error equation. CSV error columns are previews; verified saving is not accuracy PASS.

Without an actual reference/uncertainty record, execute Preview/timing only.

## Bounded missed-sample comparison ? prepared, not executed

- [ ] Three frozen diagnostic builds: bench ? chart OFF ? chart ON. Same input/setup/settings/Monitor tab; **two 30 s trials each**, one STOP/restart. Operator STOP by **45 s**; terminal-session cap **180 s** per condition. Development bounds, not changed acceptance criteria.
- [ ] **Hardware gate per deployment:** fresh identity/security/layout/bootloader/preimage checks, verified full affected-sector backup, reviewed impact and separately authorized application-only write/readback/outside-region preservation. No table/bootloader/NVS changes; do not run historical deployment scripts.
- [ ] Use [exact terminal commands](VERIFICATION_SESSION_COMMANDS.md). No periodic bench stats/dumps; inspect each post-stop report before trial 2. STOP on clipping, bus/stale/cleanup error; retain failed evidence. Misses themselves are the comparison variable.
- [ ] Save/analyze two complete full-ELF/tag-matched reports per condition: aligned counter deltas, jumps, wake/read/lock/coalescing tails and observed core/RAM placement. Separate startup/cleanup. **STOP before closing the terminal**; closing passive capture does not stop Preview. Release COM5.
- [ ] Record remaining misses as a blocker; do not tune timing tomorrow. Diagnostic success is not formal Test 20/27 or permission to silently change the Test 14 subject.

Staged ranges (planning only, not write authorization):

| App / full ELF prefix | Binary bytes | Application sectors at 0x10000 |
| --- | ---: | --- |
| Existing normal Preview `23b3eb3fad...` | 1,081,536 | `[0x10000,0x119000)` |
| Diagnostic bench `116f87b00d...` | 348,768 | `[0x10000,0x66000)` |
| Chart OFF `5857bdcae4...` | 1,088,448 | `[0x10000,0x11A000)` |
| Chart ON `53810b6219...` | 1,089,632 | `[0x10000,0x11B000)` |

The last Preview write approval/backup ended at **0x119000**. Chart OFF adds one
sector, chart ON two: **their current preimages are not backed up/approved by
that historical session**. All images fit the last-recorded 8 MiB factory span,
but current-board compatibility is not checked offline. The bench's generated
table differs from the display table; do not install it. Full hashes, immutable
artifacts and recovery locations are in the [session commands](VERIFICATION_SESSION_COMMANDS.md).

## Executable versus blocked tests

| Tests | Tomorrow disposition / concrete reason | Equipment or missing work |
| --- | --- | --- |
| **14** | Conditional executable workflow; complete clean 30 s acquisition/save and metrology still unverified. Ongoing misses can fail it early. | 100 Hz low-level source/verified attenuator, bias fixture, independent amplitude instrument, actual reference/uncertainty and calibration records, approved PCB DC supply, PC/USB. |
| **16B** | Executable passive ground-separation screen under the plan, separate from any firmware run. OL is not dielectric/leakage certification. | DMM highest resistance range/open-short check; all power/USB/programmer/instruments removed and stored rails discharged; 30 s reading in each polarity, boundary inspection. |
| **12, 13, 16A, 17, 18** | Blocked active protocols: no calibrated 10/20/30 mA application/table; NO-STIM images cannot deliver prescribed pulses/trains. Idle rail readings alone do not pass 16A. | Rated precision loads, actual measured R, differential scope/probes and DMM; calibrated stimulating test path. Preserve bench cap/guards. |
| **15, 25** | Blocked: no calibrated impedance implementation/real warning path. | Measured resistor set, excitation/sense calibration, impedance driver and compliance characterization. |
| **19** | Unit checks executable; full eight-value/current-entry/output-unchanged protocol blocked. | Calibrated real current-control/UI path and output instrumentation. |
| **20** | Real display acquisition now exists; formal test still blocked by unexposed independent DRDY and missing 30×10 s synchronized raw sequence harness. Timing counters or Test 14 windows cannot replace it. | DRDY fixture/owner-approved protocol resolution, analyzer, synchronized logger. |
| **21, 22** | Existing pure unit tests executable as development checks; full formal protocols blocked. | Independently reviewed ≥200-vector corpus; exhaustive reviewed state×event/output oracle. No new feature work tonight. |
| **23, 24, 30** | Blocked: no real EMG→TOF/current/electrode-result pipeline; no visible-completion marker. DEMO cannot substitute. | Triggered known-response fixture, release pipeline, update marker/analyzer/video and real-state screenshots. |
| **26, 28** | Safety primitives testable; full fault/watchdog protocols blocked by unified physical dispatch, fault/hang injection and release TOF path. | Fault injector, physical enable/output/visible-alarm measurement; 59-trial sets, safe power-cycle/hang fixture. |
| **27, 29** | Blocked: no combined stimulation/UI stress harness or result/memory endurance logger. | 20 touches/s stress and output timing rig; one actual 8 h run (reduced from three, docs/VERIFICATION_SAMPLE_SIZE.md) with TOF every 15 s and full logs, reported pass or fail. No shortened substitute. |
| **31, 32** | Prototype visual/touch/caliper prechecks possible; formal protocols blocked. | Release event/hold gating and all-state touch geometry export missing; gloves/saline/upright fixture/analyzer, calipers/panel pitch. No false pass from NO-STIM preventing all starts. |

Keep failed evidence and original recovery backups. Stop feature development;
record any unresolved blocker as a verification deviation, not a software fix
or an invented PASS. Detailed requirements remain in the readiness matrix/PDF.
