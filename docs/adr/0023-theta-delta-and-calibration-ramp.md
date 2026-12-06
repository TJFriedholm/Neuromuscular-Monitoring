# θ, Δ and the calibration ramp for the combined firmware

**Status:** accepted, 2026-12-04 (team decision; values chosen from bench noise,
not from patient data).
**Fills:** the open "θ and Δ need bench values" item (CLAUDE.md); `calib::Config`
defaults `theta_mv = 0`, `delta_mv = 0`, which `calib::run` rejects.
**Relates to:** ADR-0003 (plateau gated on θ), ADR-0004 (θ in mV), ADR-0010
(0–30 mA), ADR-0014 (noise), ADR-0019 (TargetOutOfRange), ADR-0020 (gain 47.5),
ADR-0022 (code 89 = 29.86 mA).

## Context

The device has never been connected to a person, and will not be in this
build, so there is no measured CMAP to set the thresholds against. What has
been measured is the noise at the electrodes, referred to the input (gain 47.5):

- about 24 µV rms with the inputs shorted to EMG_REF;
- about **36 µV rms** in the Test 14 setup (signal generator through the divider), the worse case.

Both thresholds are compared with **peak-to-peak amplitudes in a response window**
(`tof::compute`, `calib::run`), not with rms values. For Gaussian noise, the
peak-to-peak of the 30–40 samples in a 15–20 ms window at about 1950 SPS is
typically 4.5–5 σ, and rarely above 6 σ: about **0.16–0.22 mV at 36 µV rms**.

Facial (periorbital) CMAPs are expected in the low-millivolt range. The
calibration ramp must find a plateau at a current low enough that ×1.3 is
still ≤ 30 mA (ADR-0010, ADR-0019): plateau at ≤ 23.07 mA.

## Decision

All values are input-referred, at the electrodes (ADC volts ÷ 47.5), peak to peak.

| Parameter | Value | Reason |
|---|---|---|
| **θ**, detection threshold | **0.30 mV** | ≈ 8 σ rms of the worst measured noise, so noise alone does not count as a twitch (noise p-p ≈ 0.16–0.22 mV), while a low-millivolt CMAP clears it. Clinician-adjustable as now (Measurement page); 0.30 is the default. |
| **Δ**, plateau threshold | **0.20 mV** | Two single-pulse p-p readings of the same response differ by noise alone by about 0.07 mV (1 σ). Δ ≈ 3 σ of that, so a true plateau is not missed because of noise, yet it is small next to the step-to-step growth on the rising part of a recruitment curve. Fixed (not user-settable), as in `sim_device`. |
| Ramp start `i_start_ma` | **8 mA** | Below the usual facial-nerve threshold, but not wasting pulses far below it. |
| Ramp step `i_step_ma` | **3 mA** | Points 8, 11, 14, 17, 20, 23, 26, 29 mA. 23 mA is the highest plateau whose ×1.3 (29.9 mA) is in range; a plateau at 26 or 29 mA returns `TargetOutOfRange` (fault), never a clamped current. |
| `i_max_ma` | **30 mA** | hal::kCurrentMaxMa (ADR-0010); table code 89 = 29.86 mA (ADR-0022). |
| `margin` | **1.3** | §5.1.2, unchanged. |
| Pulses per ramp level | **1** | ADR-0003 (startup time). Revisit if bench runs show false plateaus. |
| Pulse width | **250 µs** | Middle of the 200–300 µs range; Tests 12, 13, 17 and 18 used it. |

The ramp's plateau test is unchanged (ADR-0003): a plateau needs two
consecutive responses above θ that differ by less than Δ. The `sim_device`
keeps its own simulated values (θ 0.10, Δ 0.05 mV), because its synthetic
signal has no noise; it is not evidence for these values.

## Consequences

- θ = 0.30 mV loses sensitivity at deep block: a T4 below 0.30 mV counts as
  absent, so the TOF count can read one lower than with a quieter front end.
  The noise (ADR-0014, EMG_REF pickup) is a Rev 2 item; lower θ once it is
  fixed and re-measured.
- These values are **provisional**. They come from bench noise and the 30 mA
  ceiling, not from human CMAPs. Any clinical use needs them re-derived from
  measured facial CMAPs (θ, Δ) and recruitment curves (ramp).
- A 3 mA step makes an absolute Δ less likely to stop the ramp too early than a
  2 mA step would; a 5 mA step would leave only 10, 15 and 20 mA as usable
  plateau points.
- With the measured non-linear table (ADR-0022), the ramp currents map to
  codes by interpolation in the measured points; none is extrapolated.
