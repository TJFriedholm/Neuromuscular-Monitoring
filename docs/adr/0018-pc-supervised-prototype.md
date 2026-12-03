# Separate demo and PC-supervised real acquisition

> **Renumbered and amended on merge (2026-12-03).** Delivered as ADR-0017. ADR-0016 (no peripheral-equivalent ratio) was accepted in parallel and takes precedence: the correction component, its default/citation guard and the `NMT_DEMO_BUILD` exemption no longer exist, so statements below about preserving them are historical. ADR numbers in this file that referred to the integration ADRs mean 0017 (was 0016), 0018 (was 0017), 0019 (was 0018).

Status: accepted for the authorized prototype implementation, not clinical release.

`verification/` now has explicit REAL_NO_STIM and DEMO build modes in separate
build directories. DEMO reuses Tyler's SimDevice and its existing demo-only
correction-guard exemption, with persistent DEMO / NO STIMULATION identification.
It excludes physical acquisition/stimulation. Real mode links acquisition and
presentation only, with unavailable physical TOF/current/impedance results and
no simulated fallback. Existing firmware simulation/diagnostic modes and bench
remain separate. No correction default/citation or calibration table is supplied.

Two main tabs reuse Tyler's presentation design. Touchscreen metadata forms are
replaced by an independently saved host configuration and real bidirectional
session handshake. Only the existing Test 14 recorder is runnable; other Tests
12–32 remain selectors with explicit missing prerequisites.

Keep the tested acquisition and recorder sources unchanged. Frame the existing
FILE-based CSV export through a newlib adapter after cleanup. Capture stays in
bounded RAM during acquisition, avoiding UART work on its high-rate worker.
The host saves automatically, verifies integrity/metadata, fsyncs output and
acknowledges saving separately from device completion. A lease detects a lost
logger; unsaved and failed/cancelled datasets remain recoverable in RAM while
power remains. The system cannot promise raw-data survival across power loss.

This introduces no physical stimulation activation or formal verification claim.
Shared inactive GPIO/VO4 initialization and BSP/shield bus ownership remain.
Protocol, timing assumptions and limits: ../PC_SUPERVISED_PROTOTYPE.md and
../PC_LOGGER_PROTOCOL.md. Actual host/build results have their own artifacts;
older hardware startup logs do not validate these new builds. Hardware access
is outside this implementation task.
