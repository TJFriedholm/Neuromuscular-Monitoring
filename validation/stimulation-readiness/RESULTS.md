# Offline bench readiness results — December 1, 2026

**PASS: requested offline implementation, tests, both bench builds and artifact
audits. No hardware operations, COM5 access, reset, flashing, acquisition or
physical stimulation. No formal electrical verification pass.**

Use only the final [release manifest](release/MANIFEST.json) and its artifact
directories for review. Earlier timestamped build folders are preserved
intermediate development builds, not the selected release. Both original source
folders and all prior deployment/recovery artifacts remain untouched.

## Completed software

- Extended Tyler's existing explicit `bench/build-stim` target. Default and
  display NO-STIM boundaries remain; no UI feature work.
- Measured current observation workflow, provenance/uncertainty validation,
  reviewed compile-time import and board/width/calibration identity binding.
  No table supplied or invented: release calibration is **UNAVAILABLE**.
- Bounded one/four-pulse requests; code21, HAL30 mA and200–300 us caps retained.
  Increasing request IDs, fresh exact-identity challenge, no automatic retry,
  explicit cleanup failure and permanent per-boot cleanup lockout.
- Host bounded plans/capture, full writes/flush before timeout, per-trial JSON,
  device-fact CSV, raw UART/TX journal, failure/cancellation retention, disk-error
  handling and clean close. Independent instrument files can be copied/hash-sealed;
  calibration observations cannot be reused as verification exports.
- Fixed Test13 workflow: vary independently measured test loads while using one
  unchanged calibration mapping/current command/width. No per-load retuning.
- Raw impedance baseline/excitation capture, clipping/error/cleanup checks and
  ADC ownership exclusion. Explicit **ohms unavailable**, with transfer-calibration
  blocker. Averaged ADC values are never presented as pulse voltage or ohms.
- Fixed the existing supramaximal target clamp: explicit TargetOutOfRange and
  zero operating current; invalid inputs/NaN impedance fail explicitly. Existing
  simulation caller maps failures to fault states; no UI widgets/assets changed.

## Actual validation

| Check | Actual result / evidence |
|---|---|
| Native suite | **21/21 executables,229 Unity cases passed** in a fresh `validation/build-host-stim-readiness`; [complete log](offline/native-tests.log). Includes acquisition, timing instrumentation, Preview, recorder, PC-link and existing core tests. |
| Changed bounded-sequence test follow-up | Rebuilt and passed after adding write/enable-failure checks; [rebuild](offline/bounded-sequence-rebuild.log), [result](offline/bounded-sequence-final.log). Production sequence helper tested with injected pulse/enable/write/cleanup failures and rejected targets. |
| New host workflow regressions | **17/17 passed**, latest [log](offline/bench-evidence-release.log): measured import validation/provenance changes; absent/out-of-range calibration; table/load/width/board checks; fixed Test13 mapping; framing/partial writes; wrong identity; disconnect; failed cleanup; disk full; cancellation; evidence separation. All synthetic, no port imported/opened. |
| Existing build-policy regressions | **12/12 passed**, [log](offline/test_build_configuration.log). |
| Additional stimulation boundary regressions | **3/3 passed**, [log](offline/stim-build-policy.log): wrong build directory rejected, timing+stimulation rejected, physical component forbidden outside explicit opt-in. |
| Validation runner regressions | **4/4 passed**, [log](offline/test_validate_host.log). |
| Existing simulation caller | C++17 compile check with `-Werror=switch` passed, [final log](offline/sim-caller-final.log). Initial ad hoc command lacked the presentation include directory; corrected invocation passed. No SDL application built or UI changed. |
| ESP-IDF builds | **Both passed**, ESP-IDF **v5.5.5**, ESP32-P4 rev3 configuration. [Final STIM build](release/stim-final-build.log), [final NO-STIM build](release/no-stim-final-build.log). Final dependency rebuild ensures the archived artifacts use the last source edits. |
| Dependency/symbol audits | Compiled mode1 only in STIM bench, with PulseGenerator/ShieldStimulator symbols. Compiled mode0 NO-STIM excludes both implementations/components. Both exclude clinical correction/calibration, simulated device and UI implementations. [STIM symbols](release/stim-symbols.txt), [NO-STIM symbols](release/no-stim-symbols.txt). |
| Artifact/source/evidence sealing | All copied files SHA-256 checked; resolved sdkconfig, compile commands, component closure, flash arguments, generated calibration header, source snapshot and corrected Rev.3 PDF included. [Manifest](release/MANIFEST.json). |
| Preserved driver/data evidence | Tyler's pulse generator byte-identical to preserved original; gain97.5 and hardened acquisition unchanged. Previous frozen bundle differs only at four intentionally edited live files listed below. Existing immutable artifacts match. Open-lead timing raw UART retains SHA `002a9700c1e403b06954aa02e7ca6b88fd87ecc90e0eca107fabe6df0f0d1119`. |

## Final build identities

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| [STIM bench binary](release/stim/nmt_bench.bin) |383648|`cdbfe9c2edaced2263c636eca1207b9910f7579e01ec6000ac5145f892d743cd`|
| [Matching STIM ELF](release/stim/nmt_bench.elf) |See manifest|`b73ec6a2e606637fad75f9311d100d1aa5c2f20cc93ec91b6016138cf975a919`|
| [NO-STIM bench binary](release/no-stim/nmt_bench.bin) |342992|`7fd0b5c9e93337f84ae620095899e4bc79bb177ef90c4cfd215ca5fe2a65576d`|
| [Matching NO-STIM ELF](release/no-stim/nmt_bench.elf) |See manifest|`f1a97f847bdd6d6d7baacd33bcb5da77881ff2a219d643217ecb23be7f321c2d`|

These are **new, unflashed artifacts**. The last recorded resident diagnostic
bench ELF116f87b00d... is historical and was not queried or replaced. No existing
Test14/Preview deployment or hardware log is evidence for this new protocol.

Both images fit their generated1 MiB application partition at0x10000. This is an
**offline build-size check only**; no actual resident layout/bootloader
compatibility/deployment investigation was repeated. The archived bootloader and
partition binaries identify the build configuration; they are **not** a plan to
overwrite resident regions. Future deployment must preserve/review actual board
layout, backups and authorization separately.

The previous readiness bundle intentionally remains unchanged. Its old
all-files-match checker now reports the authorized live-source differences:
`bench/CMakeLists.txt`, `bench/main/CMakeLists.txt`, `bench/main/bench_main.cpp`,
`tests/CMakeLists.txt`. Do not alter old manifests to conceal these changes. Its
other67 files match; historical binaries/configurations remain recoverable. The
new packet contains a separate source snapshot and identities.

## Ready versus blocked

**Ready offline:** executable observation/import/plan/capture tooling, explicit
bench targets, tests, sealed artifacts, empty instrument CSV formats and bounded
procedures. See [commands, requirements matrix and net-level fixture](../../docs/STIMULATION_READINESS.md)
and [unconfigured preparation files](preparation/README.md).

**Later raw characterization, after fixture/deployment approval:** one raw-code
pulse/current observation, then bounded four-pulse timing or raw impedance capture
against independently measured resistors. Retain full waveforms and inspect
current/overshoot/compliance/cleanup before any repetition. These are development
measurements, not Tests12/13/15/16A/17/18 passes.

**Measurements/inputs needed:** actual source schematic/CN1 orientation and
verified stimulation return/ground/rail nodes; reviewed stored-rail discharge
method; actual load resistance/uncertainty and ratings; probe/scope/analyzer/DMM
models, setup/accuracy records; independently measured pulse voltages, delivered
timings and rail waveforms. No assumed HOST_GND-to-ISO_GND equivalence. The
schematic was not located; exact connector-pin wiring/discharge ratings remain
unapproved, rather than invented from ADR notes.

**Remaining blockers:** no measured current table and unchanged code21 cap for
required10/20/30 mA settings; uncharacterized compliance; no validated impedance
transfer/compliance model or physical IImpedance/warning integration (Tests15/25);
no hardware qualification of this new UART workflow; no mid-train serial STOP;
independent instrument exports still require actual instrument operation because
models/APIs are unspecified. Formal Tests17/18 also need release/default-setting
qualification, and Test17's30-pulse sampling from four-pulse trains needs the
documented protocol-owner decision. Test16B is conditional on confirmed nodes and
discharge. No electrical test in this requested group is presently claimed ready
for an unconditional formal pass.

EMG remains a parallel path: preserve the failed open-lead run as timing-only;
confirm the biased zero-input/source fixture before another comparison. Test14
still needs genuine reference amplitude, uncertainty and setup records before
real acquisition-to-CSV verification. No EMG setting or data-validity guard was
relaxed to compensate for uncontrolled inputs.
