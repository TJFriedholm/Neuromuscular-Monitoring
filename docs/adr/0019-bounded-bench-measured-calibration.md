# Measured calibration and bounded stimulation bench evidence

> **Renumbered and amended on merge (2026-12-03).** Delivered as ADR-0018. ADR-0016 (no peripheral-equivalent ratio) was accepted in parallel and takes precedence: the correction component, its default/citation guard and the `NMT_DEMO_BUILD` exemption no longer exist, so statements below about preserving them are historical. ADR numbers in this file that referred to the integration ADRs mean 0017 (was 0016), 0018 (was 0017), 0019 (was 0018).

**Status:** implemented offline; physical method/calibration/release unverified.
**Date:** 2026-12-01.
**Relates to:** ADR-0003, 0006, 0010–0012, 0014, 0017; corrected Verification Plan
III Rev.3 Tests12,13,15–18,25; explicit user authorization for offline bench work.

Only the pre-existing opt-in `bench/build-stim` target links stimulation. Current
code21 / HAL30 mA / width200–300 us caps remain. Default NO-STIM and display
applications cannot acquire this implementation through presentation dependencies.
No correction/calibration exemption is added to a clinical application.

Current-setting calibration imports actual reviewed external load-voltage and
resistance observations, with uncertainty, instrument/evidence provenance, board,
load, fixture and width scope. The compiled source-file SHA is queried alongside
full ELF identity before host-driven operations. Empty calibration means current
unavailable. Linear interpolation within measured points does not establish its
accuracy; independent verification data are still necessary. The table records its calibration-reference load. Test13 deliberately varies
the independently measured test load while retaining that SAME mapping; only
independent new measurements can establish regulation. Other workflows require
the calibration load.

The host sends only an identified bounded one/four-pulse or raw impedance
operation, waits for acknowledged cleanup, saves evidence and stops on failure.
It never retries an ambiguous operation or automatically resets/reconnects. Raw
characterization and independent verification have distinct evidence purposes.
Device completion and PC save are separate reported results. Scope measurement
and formal acceptance analysis are not inferred from UART timing or success.

ADC pulse-window readings remain raw. A calibrated-ohms implementation is
deliberately unavailable until the measured conversion/excitation transfer,
settling, compliance, range and repeatability support it. The input is AIN2,
not the recording-electrode inputs. No fake continuous impedance is published.

The pre-existing silent clamp in `calib::run` contradicted ADR-0010. It now
returns `TargetOutOfRange` with zero operating current; its caller faults through
the existing CalibrationNoPlateau cause. `InvalidInput` faults through Internal.
There is no new UI feature. Nonfinite/negative amplitude-table points, invalid
ramp configuration/baselines/responses and NaN impedance fail explicitly.

Cleanup failure now prevents a bench success report and latches new bench
operations off. Raw impedance cannot commandeer/restart EMG; a stopped worker
must release ownership and ADC POWERDOWN must succeed. No changes to Tyler's
RMT driver, EMG gain/configuration/timing/freshness or invalid-data handling.

The shield still has always-on stored HV while powered and no shield-side
pulse-width limiter. The synchronous console does not provide a mid-train host
STOP; bounded sequences and a reviewed physical disconnect remain necessary.
This is dummy-load development tooling, not a clinical release or a safety
certification. See [fixture gates, protocols and commands](../STIMULATION_READINESS.md).
