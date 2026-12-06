# Stimulation bench wiring (dummy loads only)

From [the shield schematic](NME_Shield_Board_V1.0_schematic.pdf)
(Schematic2_1, V1.0, pages 2, 4 and 5), read 2026-12-03. **Resistive dummy
loads only. Never a person, never electrodes.**

## Connections, from the schematic

| Node | Where | Notes |
|---|---|---|
| STIM_OUT (current source output) | **CN1 pin 1**; TP10 | p. 5, p. 4 |
| Stimulation return = ISO_GND | **CN1 pin 2**; TP4 | The improved Howland source returns through ISO_GND |
| CN1 pin 3 | not connected | |
| EMG_AFE_P / EMG_AFE_N / EMG_REF | CN1 pins 4 / 5 / 6 | Leave open during stimulation tests |
| PA_OUT (amplifier output, R29 high side) | TP11 | I = (TP11 − TP10) / 20 Ω, optional cross-check |
| +80 V (HV_POS) | TP9 | to ISO_GND (TP4) |
| −15 V (HV_NEG) | TP7 | to ISO_GND (TP4) |
| ISO_5V / ISO_3V3 | TP5 / TP6 | to ISO_GND (TP4) |
| HOST_5V | TP3 | host side |
| HOST_3V3 / HOST_GND | **as built: TP2 / TP1** | Labels are reversed on the board (bench, 2026-11-24). Check the other TPs with a meter before probing |

All isolated-side rails share ISO_GND (TP4). Test 16A's "+5 V and +3.3 V":
the stimulator's supplies are ISO_5V and ISO_3V3 (TP5, TP6); confirm with the
plan owner whether the host-side rails are meant.

## Values that follow from the schematic

- Improved Howland source: I = STIM_CMD × (36.5 k / 100 k) / 20 Ω = **18.25 mA
  per volt**. The pot (AD5241, 10 kΩ) spans 0 to ISO_3V3, so code 255 would
  command about **60 mA**; the firmware's limits (code cap 21 on the bench, 30 mA
  in the HAL) are what keep it lower. Nominal codes: 10 mA ≈ 43, 20 mA ≈ 86,
  30 mA ≈ 129 (to be replaced by the measured table).
- R33 = 20 Ω between the PA441's CL pin and its output sets the amplifier's
  current limit. With the usual Apex rule (R_CL ≈ 0.7 V / I_LIM) that is
  roughly 35 mA. **To confirm in the PA441 datasheet**; not a substitute for the
  firmware limits.
- Load voltage at 30 mA: 15 V (500 Ω), 30 V (1 kΩ), 60 V (2 kΩ). The +80 V rail
  leaves headroom for 2 kΩ if the PA441 swings within about 19 V of it.
- STIM_OUT also sees the impedance divider (R37 + R38 + R40 ≈ 1.02 MΩ to
  ISO_GND), about 0.1 % of a 1 kΩ load.
- **Discharge after power-off:** +80 V bleeds through R25 (470 kΩ) and
  R27 + R30 (≈ 1.02 MΩ), about 320 kΩ, into C34 + C37 (≈ 32 µF): time constant
  about 10 s. **Wait at least 1 minute after removing power, then check TP9 to
  TP4 reads under 5 V before touching or rewiring.** −15 V bleeds through R20
  (100 kΩ).

## Instrument hookup

The isolated side (ISO_GND) and the host side (HOST_GND, which is earthed
through USB and the scope) must not be joined by instrument grounds.

| Channel | Probe | + | − / ground |
|---|---|---|---|
| Ch1: load voltage | **Differential probe** (or, as used 2026-12-03, a 1:1 lead with its ground on CN1 pin 2 only; see below) | CN1 pin 1 side of the load | CN1 pin 2 side of the load |
| Ch2: trigger (STIM_PULSE) | Ordinary 10:1 probe | Waveshare header pin 35 (silkscreen "46", GPIO46) | A Waveshare GND pin |
| Rails (16A) | Differential probe | TP9, TP7, TP5, TP6 | TP4 (ISO_GND) |

No ordinary probe ground clip on anything on the isolated side (CN1, TP4–TP12).
Disconnect the EMG signal generator and divider from CN1 before stimulation
work, **except** for the DEVICE_STIM smoke test and verification runs, where
the generator stays connected and is triggered from STIM_PULSE (decided
2026-12-04; wiring in `../DEVICE_STIM.md`, Setup B). Its trigger ground
(HOST_GND) and output ground (CN1 pin 2, ISO_GND) are then joined through the
generator, as with the 2026-12-03 scope lead: accepted for dummy loads only.

**As used 2026-12-03 (no differential probe available):** Ch1 was a 1:1 BNC
to Pomona minigrabber lead, red on CN1 pin 1, **black (scope earth) on CN1
pin 2 = ISO_GND**. This earths ISO_GND at one point, and with Ch2's ground on
HOST_GND it joins the two grounds through the scope, bypassing the isolation.
Accepted for dummy-load bench work only (no person connected; same as the
Test 14 generator ground on CN1 pin 2). The black clip goes **only** on CN1
pin 2 or TP4, never on any other isolated node: on TP9 it would short +80 V
to earth.
