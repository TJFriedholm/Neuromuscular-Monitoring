# No peripheral-equivalent ratio: the device reports the facial TOF ratio

**Status:** accepted (team decision, 2026-12-01)
**Supersedes:** ADR-0006. **Amends:** ADR-0009 (the Monitor page's ratio card).
**Deviates from:** Design Specifications Rev 1 §5.1.1 ("validated correction
algorithm") and §5.1.2 (a displayed peripheral-equivalent TOF ratio)

The device reports the **Facial TOF Ratio as measured**: T4/T1 from tof::compute,
unclamped (ADR-0004). It applies no correction and offers no correction setting.
The Monitor page says so: the ratio card is headed "Facial TOF ratio" and reads
"No peripheral equivalent" under the value.

## Why

ADR-0006 chose the form of a correction (facial ratio raised to an exponent n)
but left n undefined until a value and its citation were supplied. Neither
exists: the research summary the spec cites is not available, and the team
knows of no source for a facial-to-adductor-pollicis conversion it could stand
behind. A number entered without one would look exactly like a validated
value, on the reading a clinician uses to decide on extubation.

So the device does not claim to approximate the peripheral ratio at all. It
shows what it measures, at the site where it measures it, and states plainly
that no peripheral equivalent is available.

## What changed

- `components/correction` is removed: the power law, its [1.0, 4.0] bounds,
  `facial_needed_for`, and the build guard that refused a device build without a
  sourced exponent (`NMT_REQUIRE_CORRECTION_DEFAULT`). With nothing to source,
  the guard has nothing to protect, and the demo build's exemption from it
  (`NMT_DEMO_BUILD`) goes too.
- Settings: the "Correction exponent" field and its Menu → Measurement tile are
  gone.
- Monitor page: the large number is the Facial TOF Ratio. The small "Facial"
  figure that sat under the corrected value is gone, because it would repeat
  the same number. The note line under the value reads "No peripheral
  equivalent" whenever a ratio is shown.
- The ratio alarm limit (default 0.90 in the simulator) now compares against
  the facial ratio.
- A ratio above 1.0 (T4 > T1) is shown unclamped, in the caution colour with a
  "Suspect" chip, and never as "reached". Before, the correction withheld it.

## Clinical consequence (the risk this accepts)

Facial muscles recover from neuromuscular blockade **sooner** than the adductor
pollicis, so a facial ratio is optimistic. The 0.90 threshold in the extubation
guidance refers to the adductor pollicis. **A facial ratio of 0.90 does not show
that the peripheral ratio has reached 0.90.** The "0.90 reached" chip describes
the number on the screen, nothing more.

Mitigations in this build: the heading names the site ("Facial"), and the note
line says no peripheral equivalent is available. Neither has been tested with
clinicians. Rev 2 and the IFU should state the limitation, and usability
testing should check whether clinicians read "0.90 reached" as peripheral
recovery.

## Considered and rejected

**Keep ADR-0006 with a placeholder exponent.** Rejected for the reason ADR-0006
gave: a placeholder is indistinguishable from a sourced value.

**Keep the exponent as a setting, defaulting to 1.0 (no correction).** Rejected:
it keeps the appearance of a correction feature with nothing behind it, and a
user could set a value with no basis.

**Raise the alarm limit for the facial site (for example 0.95).** Not done here.
It needs the same evidence the exponent needed. If a sourced facial threshold is
found, it is a settings change and an ADR.

## Verification plan

Tests 21 and 23 check the TOF ratio against known inputs. They are unaffected,
because they test the measured ratio. Test 30 lists "TOF ratio" among the
required display items. The display shows the facial TOF ratio and labels it as
facial.

## Rev 2

Restate §5.1.1 and §5.1.2: the device reports the facial TOF ratio, and no
peripheral equivalent is provided unless a validated conversion is found and
cited.
