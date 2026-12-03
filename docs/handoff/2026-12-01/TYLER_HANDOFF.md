# NMT-Integrated handoff for Tyler and Claude

This is the source snapshot through December 1, 2026. The comparison baseline is the preserved `Tyler-latest/Neuromuscular-Monitoring-main` copy, not a Git commit. Start with `CLAUDE.md` and `README_INTEGRATION.md`. The historical sections of `CLAUDE.md` describe the Tyler base. Use the integrated documents and current CMake files for the active modes.

## What changed and where to review it

| Area | Change | Start here |
| --- | --- | --- |
| Integration and board startup | Used Tyler's drivers and coordinated HAL as the base. Restored older display/touch diagnostic profiles, prerequisite gates and shutdown-last cleanup. Split shield definitions, acquisition and stimulation into separate link targets. Shared startup drives GPIO46/47 LOW before setting VO4 to 3.3 V and fails closed. Display uses the BSP-owned bus and the shield stays on I²C0 GPIO28/29. | `firmware/main/bench_diagnostics.cpp`, `components/nmt_board/`, `components/nmt_bench_diag/`, `components/shield*/CMakeLists.txt`, ADR-0016 |
| EMG reliability | Kept measured gain 97.5. Preserved clipping status, required a fresh startup conversion, invalidated stale samples and rates, and handled worker timeout, POWERDOWN failures and restart ownership. | `components/shield/`, `tests/test_shield_emg.cpp`, `docs/EMG_ACQUISITION.md` |
| Verification applications | Added separate DEMO and REAL_NO_STIM targets and a two-tab Monitor/Verification UI using Tyler's presentation assets. DEMO uses simulated scenarios. REAL_NO_STIM uses actual EMG and exposes unavailable values when applicable. Start Preview is operator-driven, uses the existing acquisition worker and creates no formal recording. Test 14 remains gated by valid setup metadata and a PC logger handshake. | `verification/`, `components/ui_presentation/`, `components/verification/`, `docs/MONITOR_PREVIEW.md`, ADR-0017 |
| Test 14 host logger | Added identity/CRC/sequence checks, check-only handshake without arming, post-cleanup data transfer, failure retention and durable CSV save acknowledgment. Corrected the host to flush before opening the response timeout. No speculative firmware UART change was made for that investigation. | `tools/pc_logger.py`, `tests/test_pc_logger.py`, `components/verification/src/pc_link.cpp`, `components/verification/src/test14.cpp`, `docs/PC_LOGGER_PROTOCOL.md` |
| Preview timing diagnostics | Added optional bounded RAM counters and timing capture with post-stop reporting and a chart-disabled comparison mode. Gain, ADC settings, 400 µs polling and priorities were preserved. Preview showed some missed conversions. Their cause remains open. | `docs/EMG_TIMING_DIAGNOSTICS.md`, `tests/test_shield_emg.cpp`, `bench/`, `verification/` |
| Offline bench readiness | Extended the explicit stimulation bench only. Added measured calibration import/provenance validation, bounded requests, cleanup lockout and host evidence handling. Raw impedance capture reports ohms unavailable. Over-limit supramaximal targets now fail rather than clamp. Existing code, current and duration limits and the correction-default guard remain. No measured current calibration is included. | `bench/main/bench_main.cpp`, `tools/bench_evidence.py`, `components/calib/`, `tests/test_bench_evidence.py`, `tests/test_stim_bench.cpp`, `docs/STIMULATION_READINESS.md`, ADR-0018 |
| Host validation | Fixed suite selection so the integrated suite result is independent of an unselected SDL build. Added regression coverage. | `tools/validate_host.py`, `tests/test_validate_host.py` |

## Evidence and status

- The recorded integration baseline passed Tyler's 125, older project's 130 and integrated 158 host cases. Simulation, no-stimulation display diagnostics and the default no-stimulation bench built and passed their dependency audits.
- The later offline bench checkpoint recorded 21 native executables with 229 Unity cases and 17 bench evidence regressions passing. Both ESP-IDF 5.5.5 bench targets built and passed audits. The new bench builds (ELFs `b73ec6a2e6…` STIM and `f1a97f847b…` NO-STIM) were unflashed at that checkpoint.
- The production logger completed one identity-only session with three challenges and acknowledged closure on earlier real firmware `db8ff3a636…`. Preview startup and lab observations came from earlier artifacts. These results do not qualify the newer firmware or demonstrate a formal Test 14 PC recording.
- Test 14 lab bench snapshots are development data. Independent input reference and uncertainty remain outstanding. This project's stimulation bench has no measured current table, and the existing cap remains. Tests 12 and 13 have no formal data. The lab approved a separate idle-only DMM check for Test 16A and recorded Test 16B's ground separation screen. The corrected Rev. 3 loaded rail requirement remains open.
- Checkpoint results are historical. See `validation/RESULTS.md` and `validation/stimulation-readiness/RESULTS.md`. Their raw evidence links refer to the full lab workspace.

## Review and build

- Preserve ESP-IDF 5.5.5, pinned component dependencies, board configuration, gain and guards. Keep the standalone bench default and both display application families within their documented NO-STIM boundaries. Never infer a device's installed build from a source snapshot.
- On a host with a native compiler, use `cmake -S tests -B build-host-review`, `cmake --build build-host-review` and `ctest --test-dir build-host-review --output-on-failure`. For Windows, `python tools/validate_host.py --suite integrated` accepts tool path overrides. For board build-only instructions refer to `README_INTEGRATION.md` and `docs/PC_SUPERVISED_PROTOTYPE.md`.
- `FILES_VS_TYLER.csv` inventories the changed, added and removed source paths by exact file hashes. The ZIP is a complete review copy of the selected source, even if your checkout has diverged. The companion patch applies to the exact preserved Tyler snapshot.
- The handoff includes source, tests, dependency locks, defaults and preserved configuration files. Build caches, generated firmware images, flash dumps, raw hardware logs, lab records and controlled PDFs are held separately. Obtain the corrected Rev. 3 plan and design specifications through the team's usual channel before making requirements decisions.

## Paste into Claude

> Read TYLER_HANDOFF.md, CLAUDE.md and README_INTEGRATION.md first. Use FILES_VS_TYLER.csv to orient the review. Check the current build boundaries, EMG error/cleanup handling and Test 14 recorder/logger path before suggesting changes. Keep the correction guard, current caps, gain and NO-STIM separation. Treat offline builds and historical bench observations as development evidence. No hardware actions are requested.
