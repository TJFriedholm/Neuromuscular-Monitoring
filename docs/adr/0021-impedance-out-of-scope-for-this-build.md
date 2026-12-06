# Electrode impedance is out of scope for this build

**Status:** accepted, 2026-12-04 (team decision, lack of time).
**Deviates from:** Design Specifications Rev 1, §5.1.2 (Impedance Detection:
"must continuously measure skin-electrode impedance") and the impedance alarm
(CONTEXT.md, "Alarm"); Verification Plan Rev 3, Tests 15 and 25.
**Defers:** the impedance method proposed in ADR-0014 ("Impedance"). ADR-0014's
EMG decisions are unaffected.
**Relates to:** ADR-0005 (faults latch), ADR-0014, ADR-0017, ADR-0018.

## Context

The spec requires the device to measure skin-electrode impedance and to alarm
outside 500 Ω – 50 kΩ. Shield V1.0 has no lead-off detection. ADR-0014 proposed
estimating the stimulating pair's impedance from STIM_OUT during each pulse,
but nothing beyond the interface exists:

- no measured transfer from the IMP_SENSE reading to ohms;
- no driver behind `hal::IImpedance`;
- no method for the top of the range: 30 mA into 50 kΩ needs 1,500 V, so a
  separate, smaller excitation would have to be designed and characterised;
- the stimulator's 0.43 mA idle DC current (lab session 2026-12-03) would also
  have to be accounted for.

That work would take several lab sessions the team does not have.

## Decision

1. **This build has no electrode impedance measurement and no impedance
   alarm.** No `IImpedance` driver is written for the V1.0 shield.
2. **Verification Tests 15 (impedance accuracy) and 25 (impedance warning)
   are not performed.** Each is reported as **FAIL: requirement not
   implemented in this build (out of scope, ADR-0021)**, not as a pass, and
   not as "not applicable".
3. **The combined device firmware** (stimulation, acquisition and display
   together) is built without the impedance alarm. In it:
   - the UI must **not** say "Electrodes OK" or show an ohms value, because
     nothing was measured. The electrode status reads **"Electrodes: not
     measured"**, in a neutral tone;
   - the TOF state machine is unchanged (Test 22 stays valid). Its
     `CheckElectrodes` step is passed by an **operator confirmation** on screen
     ("Electrodes placed and checked"), not by a measurement. `ElectrodesBad`
     is never raised by the device;
   - `FaultCause::Impedance` and its fault text stay in the code, unused, for
     the future driver.
4. **Future versions will implement impedance measurement and the alarm.**
   That needs Rev 2 hardware or a characterised excitation and transfer
   method on the V1.0 shield (ADR-0014), then Tests 15 and 25 as written.

## Consequences

- The device cannot detect a detached, dry or badly placed electrode. A bad
  contact can make the EMG response small or absent, which reads as **deeper
  blockade** (lower TOF count or ratio). This is a clinical risk. It is
  acceptable here only because the device is a prototype that is **never
  connected to a person** (see also the 0.43 mA idle DC current). Any report
  of results must state that impedance is not monitored.
- **Test 30** (display contents) lists "electrode status" among its six items.
  The display shows it as "not measured", so that item is reported as shown
  but with no measurement behind it; the reviewer decides pass or fail and the
  report cites this ADR.
- The simulator and demo firmware keep their simulated impedance (key `I`),
  since they model the full design; they are not evidence for Tests 15 or 25.
- Rev 2 input: a lead-off or impedance path for both the stimulating and
  recording electrodes (ADR-0014, issue #1), and a stimulator with no DC
  output when idle.
