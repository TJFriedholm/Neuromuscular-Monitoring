# Separate simulated display, display diagnostics and shield bench capabilities

> **Renumbered and amended on merge (2026-12-03).** Delivered as ADR-0016. ADR-0016 (no peripheral-equivalent ratio) was accepted in parallel and takes precedence: the correction component, its default/citation guard and the `NMT_DEMO_BUILD` exemption no longer exist, so statements below about preserving them are historical. ADR numbers in this file that referred to the integration ADRs mean 0017 (was 0016), 0018 (was 0017), 0019 (was 0018).

**Status:** accepted for this integration
**Relates to:** ADR-0002, ADR-0006, ADR-0007, ADR-0010 through ADR-0015

Use Tyler's shield implementation and coordinated HAL changes as the base, and
restore the earlier display firmware's `SIMULATION` and
`REAL_DIAGNOSTICS_NO_STIM` build modes. Preserve the original projects.

The `shield` component contains only pure definitions/math. Acquisition and
stimulation implementations have separate ESP-IDF components. Both display modes
exclude both hardware components for this milestone. The default standalone
bench includes acquisition and excludes stimulation. Guard the resolved build
closure and source list, and inspect built compile databases and ELF symbols.

All three board applications first call one shared GPIO46/47 LOW/VO4 initializer.
An initialization error prevents bus, display, driver and console startup.
Retain the LDO handle for the lifetime of the application; never lower VO4 to
1.8 V through SD-card setup. This is output-disable initialization, not HV removal.

Preserve the exact diagnostic policy helpers, census/baseline prerequisites,
ADC restoration attempts and zero-only pot shutdown-last ordering. Preserve
display/touch settings and BSP ownership of GPIO7/8/port 1. The separate shield
bus remains GPIO28/29/port 0. ADR-0013 remains superseded by ADR-0015.

The correction-default guard, driver behavior, clinical algorithms, measured
gain and pulse fixes are unchanged. Live EMG display integration is deferred
until clipping, staleness, startup freshness and stop/restart are addressed.
This decision does not authorize stimulation or change clinical behavior.

See `README_INTEGRATION.md` and `validation/RESULTS.md` for the mode matrix,
configuration provenance and actual validation outcomes.
