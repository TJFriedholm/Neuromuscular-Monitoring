# Bench verification readiness — December 1, 2026

> **Reduced sample size (2026-12-03).** Due to a lack of time, Tests 12–32 run
> with 5 samples per setting and 5 trials per attribute test, not the plan's
> 30 and 59, with factors recomputed for n = 5. See
> [VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md). Sample sizes
> quoted below are the plan's.

This packet is offline preparation, **not permission to connect, deploy or
stimulate**. No person may be connected. UI work is stopped. Neither original
project nor historical binaries/backups/logs are changed. Current bench software
has new identities; historical EMG/Preview evidence does not validate this build.
Actual build/test identities are in
[the new results](../validation/stimulation-readiness/RESULTS.md).

## Requirements and demonstrated behavior

Reference: **Verification Plan III, corrected Rev. 3, 11/20/2026**, Downloads PDF
SHA-256 `1832b7dd9e71b3b9bda519cdb1ed60547a6fee1dc6069923d04ccfebff1b0d1d`.
The document supplies requirements, not authorization to perform its operations.
The earlier assessment's superseded Test 15/16 findings are not used here.

Tyler's RMT driver is retained byte-for-byte: 1 MHz resolution, single hardware
pulse, 200–300 us only, idle/end LOW, 5 ms completion wait, timeout abort and
latched failure. `ShieldStimulator` retains verified AD5241 writes and
disable-GPIO-before-pot-zero sequencing. Shared GPIO46/47 LOW then VO4 3.3 V
startup aborts on initialization failure. Separate shield I2C0 GPIO28/29 remains;
the bench does not link the BSP, while display targets retain BSP bus ownership.
No clinical correction guard, gain 97.5, EMG configuration, priorities, polling
interval or validity checks are changed.

ADR-0012 records a **historical, user-reported zero-current** GPIO46 measurement:
five 250.0032 us gates and one four-pulse train, not delivered-current timing,
not this artifact and not any Rev. 3 sample-size pass. Integrated EMG trials are
also development evidence only. The December 1 open-lead run remains **timing-only,
quality-failed** (10,147 clipped / 58,745 fresh, one miss); trial 2 was withheld.
Its complete original logs are preserved. It cannot qualify an EMG reference
fixture, a clean baseline or Test 14.

## New executable software

- Existing explicit **`bench/build-stim`, `NMT_BENCH_STIM=ON`** target, using Tyler's
  physical drivers. Default and display NO-STIM dependencies are unchanged.
  There is no combined UI/stimulation application.
- `tools/bench_evidence.py`: measured current observation collection, reviewed
  import, plan validation, bounded serial capture, per-trial JSON and device-fact
  CSV, instrument-file hash sealing. Merely importing it or preparing a plan
  never imports pyserial or opens a port.
- `bench_identity <challenge>` reports a fresh echoed challenge, full embedded
  ELF SHA, base MAC, explicit STIM_BENCH mode, calibration-file digest, cap and
  idle/fault state. The host checks all of them before sending a run.
- `bench_run <id> <pulse|train|raw_imp> <load_id|raw> <ma|code> <value> <width_us>`
  consumes a monotonically increasing positive ID, even on failure. No retries.
  `pulse` emits at most one pulse; `train` at most four, with Tyler's 500 ms tick
  scheduling. Both disable/zero output afterward. Cleanup failure makes the
  result fail and latches the bench against subsequent stimulation. It cannot
  be cleared by `clear_fault`.
- Every new operation requires EMG stopped and successful acquisition cleanup;
  raw impedance also requires explicit prior `adc_reset`. It never auto-resumes
  EMG. No new command starts acquisition. Legacy `imp` is likewise restricted
  to an idle/clean ADC and checks clipping, disable and POWERDOWN.
- The old `pulse`/`train` commands now fail when cleanup fails, instead of
  reporting firing success despite a failed zero/readback.
- Core supramaximal calibration returns **TargetOutOfRange, zero operating
  current** when the full margin exceeds the permitted maximum. It does not
  clamp. Invalid/nonfinite configuration, samples and responses fail explicitly;
  NaN impedance cannot evade its gate. The simulation caller routes these
  failures to existing fault causes; no UI features were added.

**Preserved caps:** raw and calibrated bounded commands never exceed pot code
**21**, width **200–300 us**, or HAL current **30 mA**. Code 21's roughly 4.9 mA
is a *nominal circuit estimate*, not a measured safety bound or a substitute for
calibration. There is no cap override. A measured table does not increase it.
No calibration produces higher-current permission automatically.

## Current-setting calibration, distinct from independent verification

A current-setting table maps **measured current to code**, for the actual board,
one identified load/fixture and one width. Its purpose is controlling output.
It is not supramaximal biological calibration and not verification evidence.

`new-calibration` produces an intentionally incomplete JSON file. Fill board
base MAC, fixture/load identifiers, **actual measured resistance and uncertainty**,
meter/instrument identities and accuracy records. `observe` adds an actual
externally measured pulse voltage, uncertainty, code and raw instrument export;
it copies/hash-verifies the export, preserves prior JSON revisions and removes
approval after every observation. At least two finite, strictly increasing
measured current/code points are required. Review the data and set the reviewer
and `approved_for_current_setting: true` only after genuine review. No nominal
data are generated. Observation sorting/repair and nonmonotonic fits are not
performed silently.

The importer derives each measured point as `1000 * pulse_voltage_v / load_ohm`
in mA, retains original measurements/uncertainties, rejects missing evidence,
changed hashes, negative/nonfinite data, code >21, current >30 mA, absent metadata,
duplicates/nonmonotonicity and unapproved data. No extrapolation or clamping.
Structural review cannot prove that an operator's instrument export or entered
measurement is correct; the human review is still necessary.

The compiled table has a SHA-256 and is regenerated/validated by CMake, bound to
actual base MAC, calibration-reference load ID and pulse width. The host checks
fixture and load provenance. Except for the deliberate Test13 load challenge,
it requires the same measured load used for current-setting calibration. Interpolation is linear between measured points,
rounded to a code; **this is not proof of interpolation accuracy**. Independent
new measurements must verify the selected outputs. Calibration uncertainty is
retained, not invented or converted to an unsupported accuracy claim.

**Test13 deliberately varies the load:** use one fixed imported calibration
mapping, command and width across all three independently measured test loads.
The plan records both nominal and actual test resistance; firmware context
continues to identify the original calibration-reference load. No per-load
retuning or new table is permitted within that comparison. This does not assume
regulation already works: independent new measurements determine whether it
passes. Other workflows remain restricted to the calibration load. The preserved
code cap and missing measured current table still block30 mA. Higher-current
release requires separate reviewed measurements and authorization; this task
implements no such release.

Verification uses a **separate, newly acquired dataset** and measured actual
load values plus instrument accuracy/uncertainty records. Do not reuse calibration
observations as trials or as their reference measurements. `attach-instruments`
rejects exact file-hash reuse from the imported calibration observations; human
review must also reject subsets/re-encoded copies of the same observations.

## Rev. 3 gap assessment and bounded workflows

| Test; required dataset and acceptance | Prepared path | Current blocker / what is executable |
|---|---|---|
| **12**, pp.12,19–20: nominal 1 kohm, actual resistance measured; 250 us; separately initiate **30 pulses each at 10,20,30 mA**. Each current and mean ± **3.355s** within requested ±2 mA. | `pulse`, kind `ma`; separate plan/evidence directory per setting; independent differential scope voltage and I=V/R. | No measured table; preserved code cap prevents assuming these settings are available. Only raw-code current characterization can be prepared for later reviewed execution. No formal Test 12 today on current evidence. |
| **13**, pp.12,20: actual measured **500 ohm,1 kohm,2 kohm**, **30 pulses per load at 30 mA,250 us**; every result and mean ±**3.355s** in **28–32 mA** per load. | Same bounded single-pulse capture, new directory per load; fixed command/mapping. | Code cap, missing measured table and uncharacterized compliance/headroom. Do not compensate per load to manufacture regulation. |
| **15**, pp.13,20: actual **500 ohm,5 kohm,50 kohm**, **30 separately initiated readings each**; each error and mean ±**3.743s** within **±10%**. | `raw_imp`, raw code only, independent scope exports and known resistor metadata. Ohms explicitly **unavailable**. | No characterized excitation/current at high resistance, calibrated pulse-average transfer, compliance discriminator or physical IImpedance implementation. No formal Test 15 today. |
| **16A**, pp.13,21: 1 kohm; intended 5 V input; four pulses,2 Hz,**30 mA,250 us**, new train every15 s. **30 idle +30 fourth-pulse-midpoint readings per rail** for **+5,+3.3,+80,-15 V**, plus each train's min/max; waveforms saved. Every reading/min/max and mean ±**3.355s** within **±5% nominal**. | `train`, kind `ma`,30 cycles,15 s host cadence request; scope must independently capture the fourth pulse and rails. Host timestamps are not rail/edge measurements. | 30 mA unavailable; exact isolated rail nodes and load return not confirmed from source schematic. Idle rail characterization alone is partial development work, not a Test 16A pass. |
| **16B**, p.21: all power/USB/instruments disconnected, discharged, isolation inspection, verified DMM highest resistance range; wait30 s per polarity between HOST_GND and ISO_GND, **OL both**, no unintended connection. | Physical procedure only; no stimulation firmware required. | Can be performed only after the actual ground nodes and reviewed discharge method are confirmed. OL is preliminary screening, not medical isolation/leakage certification. |
| **17**, pp.13–14,21: release identity;1 kohm;**30 delivered pulses each at 200,250,300 us,30 mA** in TOF trains, measured at50% amplitude. Mean ±**1.699s** in190–210,240–260,290–310 us respectively; **every pulse200–300 us**. | `train`;8 trains yield32 pulses. Proposed selection for protocol-owner review: preselect first30 and preserve/flag the extra2, never discard failures. Separate plan/build calibration per width. No software timestamp replaces the scope. | Current cap, measured calibration, approved sampling selection and release-system integration. Lower-code gate/delivered-width characterization is possible later but is not this test. Never relax every-pulse bounds for endpoint jitter. |
| **18**, pp.14,21–22: **30 trains**, exactly4 pulses each; capture all3 gaps; first gap of each gives mean ±**2.045s** within495–505 ms; **any gap** outside495–505 ms is failure. | `train`,30 bounded cycles; independent trigger logic analyzer + differential delivered-output scope. | Raw-code train characterization can be performed after fixture/deployment approval. Formal default-setting/release identity and calibrated excitation remain unqualified. |
| **25**, pp.15–16,23: **59 disconnect/reconnect trials each** at250 ohm,400 ohm,60 kohm,open (warning) and600 ohm,5 kohm,40 kohm (none);413 outcomes total. | Pure impedance range helper and simulated warnings exist; real warning workflow remains disabled. | No physical ohms driver, validated high-load excitation/compliance handling or real TOF warning integration. Saturation at40 kohm cannot be called an impedance warning pass:40 kohm is in range in this test. |

The +80 V supply would require 1500 V to deliver30 mA into50 kohm, before
amplifier headroom. The impedance test does **not** demand30 mA; characterize a
separate valid excitation method. Do not silently change its resistor values or
label compliance saturation as measured resistance. The proposed ADC method is
not yet demonstrated to resolve the prescribed full range.

Test18 says "default settings" without giving numerical defaults in its
procedure. The prepared plan proposes250 us and requires an explicit measured
current; the protocol owner must confirm the actual default settings before
calling those captures formal Test18 evidence.

## Raw impedance evidence and limits

ADS122C04 AIN2-to-AVSS, PGA bypass, internal2.048 V reference, turbo nominal2000
SPS, single-shot, data counter off; a baseline conversion precedes a conversion
with one200–300 us pulse. Register configuration/readback is retained. The
divider is22.1k/(499k+499k+22.1k). A conversion spans longer than the pulse and the
divider has finite settling; **raw or baseline-subtracted conversion voltage is
not the pulse voltage**. No duty-cycle correction, V/I ohms estimate or made-up
table is applied. The result records raw codes, settings, clipping/failure,
cleanup and `ohms:null` with the explicit transfer-calibration blocker.

Whole-operation start/end times are firmware bookkeeping, not conversion-window
edges or independently measured waveform timing. The exact conversion weighting,
excitation alignment, settling, repeatability, load/current/width dependence,
startup freshness and compliance discrimination need measured characterization.
Failed raw captures report pulse-count uncertainty explicitly. Raw evidence is
retained on errors; no restart/retry, current claim or nominal ohms fallback.

## Connections and instruments — review gate, not pin-level wiring approval

**The actual EasyEDA schematic/connector drawing is still unavailable.** The
repository supplies schematic-derived notes, but they do not establish CN1's
stimulation-return pin, connector viewing orientation, complete ISO_GND test
point map or rail-capacitor/bleeder values. Exact connector-pin wiring and a
rated discharge resistor/time cannot responsibly be supplied from those notes.
Obtain the NME_Shield_Board V1.0 / Schematic2_1 source or exported schematic and
the as-built CN1 orientation before energizing this fixture. Historical CN1
4/5/6 EMG shorting notes are **not** stimulation connector instructions.

The exact **net-level** fixture to resolve onto that drawing is:

| Connection | Endpoint A | Endpoint B / constraint |
|---|---|---|
| Resistive dummy load | Verified stimulation output `STIM_OUT` | Verified **stimulation output return**. Do not infer its CN1 pin or assume this is HOST_GND or ISO_GND. No other loads/person/electrodes. |
| Delivered-output differential probe | Probe + to load A | Probe − to load B. Both inputs/common-mode/voltage ratings must cover actual rails and transients. No ordinary earth-ground clip on an isolated node. |
| Host trigger logic analyzer | Confirmed GPIO46 trigger, header35 per historical zero-current observation | Analyzer return only to verified **HOST_GND**. Confirm physical connector numbering; no return wire to the isolated domain. |
| Optional current-sense cross-check | Differential probe across verified R29 endpoints (historical TP11/TP10) | Independently establish actual sense resistance and polarity before I=V/R. A nominal20 ohm value is not calibration. Prefer external measured load voltage for Rev.3. |
| Rail probes | Each verified +5,+3.3,+80,−15 rail node | Its **own schematic-defined return**, with rated differential/isolated inputs. Do not presume the +5/+3.3 nodes are host rails. |
| Raw impedance | Same known resistor across stimulation output pair | No added connection to AIN2; existing divider is the sense path. Independent probe captures actual excitation and compliance. |

**TP1 is documented as HOST_GND, TP2 as HOST_3V3 on the actual board**, reversed
from schematic labels. Neither is evidence of an ISO_GND connection. Do not
bridge isolation with a scope, generator, USB instrument or analyzer return.

Required equipment: differential oscilloscope/probes with appropriate input,
common-mode, transient and bandwidth ratings; calibrated/characterized DMM;
logic analyzer suitable for3.3 V trigger levels; intended current-limited5 V
supply; insulated enclosure/fixture, emergency supply disconnect and a reviewed
rail-discharge tool; precision loads of required values with measured resistance,
uncertainty, voltage/pulse-energy and fault-power ratings. Record models, serial
IDs, accuracy settings, probe ratios, bandwidth/timebase, trigger and waveform
measurement definitions. For16A, sufficient isolated channels or a repeatable
documented per-rail acquisition plan must capture all required waveforms.

For sizing review, the **intended**30 mA peak load powers at500 ohm/1k/2k are
0.45/0.9/1.8 W, and250 us energies0.1125/0.225/0.45 mJ per pulse. These are
calculations, not measured calibration or safe fault ratings. Choose actual
parts against available-rail fault voltage/energy too; the unknown capacitor
inventory prevents approving a specific resistor wattage/discharge tool here.

Power-off/changeover procedure for later review:

1. End the bounded operation and confirm output-disable/cleanup. A failed or
   missing response means **unknown outcome**; do not retry or clear a fault to
   continue. Use the physical supply disconnect if required.
2. Remove PCB DC, USB/programmer and all other possible powering/backfeed paths.
   The HV converter is always energized while shield power exists; firmware
   output-disable and ADC POWERDOWN do **not** discharge stored rails.
3. Using the reviewed schematic and suitably rated meter/tool, establish the
   voltage of **each stored rail relative to its own return**. Follow the approved
   resistive-discharge method; do not short capacitors or connect ground domains.
   Verify discharge and check for rebound before handling. No elapsed-time-only
   assumption, guessed resistance, or arbitrary numerical safe-voltage threshold.
4. Only after verified de-energization change loads/probes, verify connector
   orientation/continuity and ratings, secure/insulate exposed conductors and
   inspect isolation. Reconnect only the reviewed measurement connections.
5. For16B, remove external instruments before resistance screening, then use
   only the verified meter as prescribed. Record both30 s readings and range.

These gates also apply to preparing the separately pending **zero-differential,
correctly biased EMG fixture**. It is not approved by the previous open-lead run.

## Exact offline commands

Run in `C:\esp\NMT\NMT-Integrated`, with ESP-IDF5.5.5 Python:

```powershell
$py = 'C:\Espressif\tools\python\v5.5.5\venv\Scripts\python.exe'
& $py -B tests/test_bench_evidence.py
& $py -B tools/build_stim_readiness.py --mode stim
& $py -B tools/build_stim_readiness.py --mode no-stim
& $py -B tools/bench_evidence.py new-calibration --output validation/my-current-observations.json
& $py -B tools/bench_evidence.py new-plan --purpose current_calibration_capture --output validation/my-calibration-capture-plan.json
& $py -B tools/bench_evidence.py new-plan --purpose impedance_characterization --output validation/my-impedance-plan.json
& $py -B tools/bench_evidence.py new-plan --purpose verification_trials --test 12 --output validation/my-test12-plan.json
```

Prepared **unconfigured** templates for all five requested tests are in
`validation/stimulation-readiness/preparation/`. Copy them to new working files;
fill real identities/settings/fixture details and set no-person confirmation
only after review. Set a new increasing first_run_id, never reuse a completed
or uncertain ID; reset/redeployment does not make repetition safe. Templates
intentionally fail `check-plan` until complete. No capture is launched here.

After real calibration observations exist, add each measured point (replace
uppercase tokens with actual records; these commands cannot parse placeholders):

```powershell
& $py -B tools/bench_evidence.py observe --input validation/my-current-observations.json --code MEASURED_CODE --voltage-v MEASURED_PULSE_VOLTS --voltage-uncertainty-v ACTUAL_UNCERTAINTY --evidence ACTUAL_SCOPE_EXPORT
# Review/approve the actual observation JSON, then import/build offline:
& $py -B tools/build_stim_readiness.py --mode stim --calibration validation/my-current-observations.json
& $py -B tools/bench_evidence.py check-plan --plan validation/my-test12-plan.json --calibration validation/my-current-observations.json
```

No current-setting calibration exists in this delivery. The archived STIM build
therefore identifies its calibration as **UNAVAILABLE**; all mA requests fail.
There is no nominal-current substitution. A valid import creates a **new** ELF
and binary and requires its own deployment authorization/checks.

## Later physical sequence — not executed or authorized by this packet

1. Resolve and review schematic/connector/discharge gates above; verify actual
   instruments and load ratings. Inspect source/correction/calibration boundaries.
2. Separately authorize deployment of the chosen archived application only after
   actual resident layout/backup review. **Do not use full `idf.py flash`** or
   write this build's bootloader/table by default. Existing recovery artifacts
   stay intact; no board layout is assumed from an offline build.
3. With the reviewed dummy load and instruments, confirm fresh identity/mode,
   startup-disabled output/VO4, shield scan exactly0x2C/0x40 without errors; reset
   ADC only when raw impedance is planned. Record failures and stop.
4. Start with **one** reviewed raw-code characterization pulse and independent
   scope evidence; inspect delivered current, overshoot/compliance and cleanup
   before authorizing any repetition. This is calibration development, not a
   Test12 trial. Do not infer current from the pot's displayed nominal estimate.
5. For a completed/reviewed plan, the later host commands are:

```powershell
# PHYSICAL OPERATION: only after separate authorization/fixture review.
& $py -B tools/bench_evidence.py capture --port COM5 --plan validation/my-calibration-capture-plan.json --output validation/hardware/NEW_UNIQUE_CALIBRATION_DIRECTORY
# For an actually supported calibrated verification plan:
& $py -B tools/bench_evidence.py capture --port COM5 --plan validation/my-test12-plan.json --calibration validation/my-current-observations.json --output validation/hardware/NEW_UNIQUE_VERIFICATION_DIRECTORY
& $py -B tools/bench_evidence.py attach-instruments --session validation/hardware/NEW_UNIQUE_VERIFICATION_DIRECTORY --calibration validation/my-current-observations.json ACTUAL_SCOPE_CSV ACTUAL_WAVEFORM_FILE ACTUAL_INSTRUMENT_ACCURACY_RECORD
```

Capture uses115200 baud, DTR/RTS deasserted before open, no reset or reconnect,
fresh identity challenge then only bounded `bench_run` commands. Every TX byte
must be written/flushed before its6 s response timeout starts. Requests/results
are fsynced before any next cycle. On identity, device, transport or disk failure
no further operation is sent. Port closes in `finally`; errors are nonzero.
Keep raw UART, commands, failed/partial trials and instrument exports. Device
completion, successful PC saving and formal electrical verification are separate.

There is **no host-controlled mid-train abort** in this synchronous bench: STOP
on the touchscreen is irrelevant because no UI is linked. At most one already
started four-pulse operation can finish after host interruption/disconnect;
RMT/output cleanup and the physical disconnect remain the relevant controls.
Do not portray UART cancellation as a verified emergency-stop path. No periodic
EMG/statistics commands, automatic ADC configuration or instrument SCPI commands
are hidden in capture. Instrument models/APIs are not yet specified, so waveform
exports must be obtained independently; UART CSV contains device facts only.

## Smallest remaining physical work

Provide the actual schematic/CN1 orientation and reviewed discharge method,
instrument models/ranges/accuracy records, measured load values, then one
separately authorized low-code current/cleanup characterization. Those facts
can support real current-setting observations; they cannot be fabricated offline.
Measured cap/current/compliance evidence must precede any separately reviewed
higher-current change. Impedance needs an independently supported measurement
model across the required resistance range before implementing calibrated ohms
and its real warning path. EMG Test14 continues independently once its biased
input fixture and genuine reference/uncertainty/setup records exist.
