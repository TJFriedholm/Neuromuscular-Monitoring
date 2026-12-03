# Verification readiness: electrical Tests 12–16 and firmware Tests 17–32

> **Reduced sample size (2026-12-03).** Due to a lack of time, Tests 12–32 run
> with 5 samples per setting and 5 trials per attribute test, not the plan's
> 30 and 59, with factors recomputed for n = 5. See
> [VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md). Sample sizes
> quoted below are the plan's.

Prepared 2026-11-26. This is a source-based readiness assessment, **not a formal
verification report, test authorization, or change to acceptance criteria**.
No hardware, COM5, flashing, reset, or stimulation was used for this task.
Document procedures are requirements to assess, not instructions executed here.

**Operational review: 2026-11-30.** Feature development is frozen for December 1.
Use [the tomorrow checklist](TOMORROW_CHECKLIST.md) and
[exact commands/recovery index](VERIFICATION_SESSION_COMMANDS.md). Test 14 capture/
PC save and real Monitor acquisition now exist; the corresponding gaps below
are updated. Equipment is reported available, but actual reference amplitude,
uncertainty and calibration records have not been supplied. Acceptance criteria
are unchanged; no full protocol is newly declared passed.

## Source and interpretation

Read the supplied, locally available corrected 44-page PDF:
`C:\Users\u1432119\Downloads\Verification Plan III.docx - Google Docs.pdf`.
SHA-256: `1832b7dd9e71b3b9bda519cdb1ed60547a6fee1dc6069923d04ccfebff1b0d1d`.
The corrected document identifies itself as **Revision #3, 11/20/2026**.
It supersedes the earlier Documents-folder PDF as the requirements reference.
The older extraction and assessment remain archived as historical evidence;
the previous Test 15/16 procedure contradictions are **resolved in Rev. 3**.

Evidence retained: [source identity](../validation/verification-readiness/rev3/source.json),
[page text](../validation/verification-readiness/rev3/pages.json), and
[previous assessment](../validation/verification-readiness/rev3/readiness-before-rev3.md) (superseded, not current requirements).
Text was extracted locally with pypdf 6.1.3 in an isolated cache; no firmware
SDK/component dependencies were changed. Exact criteria below refer to Rev. 3 Table 1 (pp. 8–10), Table 2
(§6.3.2, pp. 10–18), procedures (§6.4.1, pp. 18–25), justifications
(pp. 25–28), and appendices (pp. 38–44). Rev. 3 repagination is reflected below.
Numerical factors and interval names are retained **as written**, not replaced
with a different statistical method or asserted to be independently validated.
`mean`, `s`, `mean_error`, and `s_error` denote the plan's mean and sample standard
deviation quantities. Unless a row says otherwise, its statistical table uses
one prototype; variable datasets of 30 have 29 degrees of freedom. This is not
evidence about multiple production units or clinical performance.

Statuses assess the **complete stated test**, not merely whether some source
code exists:

- **Software-ready**: required software behavior and protocol harness/dataset
  are available to execute that software test; this would still not mean passed
  formal verification.
- **Requires hardware characterization (H)**: physical measurements, fixtures,
  calibration, or procedure clarification are needed; individual missing tools
  are called out in the row.
- **Remains unimplemented (U)**: a required end-to-end firmware path or protocol
  harness is missing. Existing components may already be software-testable.

No complete Test 12–32 is declared formally passed or fully software-ready by
the development evidence reviewed here. In particular, Tests 21 and 22 have
testable pure implementations but incomplete plan-specific evidence harnesses.

## Build boundaries, commands, and evidence identities

The default standalone bench is **NO-STIM**. It contains acquisition but excludes
`shield_stimulation`, `pulse_generator.cpp`, and `shield_stimulator.cpp`.
Its existing command inventory includes `scan shield`, `adc_reset`, `adc_regs`,
`adc_inputs`, `emg_start`, `emg_stats`, `emg_dump [samples]`, `emg_stop`, and
`status`. These are inspected command names, **not commands sent in this task**.
`emg_start` selects the existing EMG configuration and gain **97.5**. The bench
has no clinical display or automatic clinical TOF measurement application.

Separate opt-in stimulating **source** has `pulse <code> <width_us>`,
`train <code> <width_us>`, and `imp <code> <width_us>` handlers. They are absent
from the default artifact and are listed only to explain implementation gaps.
The code limit is 21 (about 4.9 mA **nominal**, not calibrated), so those handlers
do not provide the required 10/20/30 mA test settings. No measured amplitude
table exists; `AmplitudeTable{}` is invalid for calibrated mA commands. No cap,
guard, gain, calibration value, or stimulation implementation was changed here.

The display applications remain `SIMULATION` (synthetic patient) and
`REAL_DIAGNOSTICS_NO_STIM` (existing diagnostic profiles). Both exclude physical
acquisition and stimulation implementations. Simulation actions/keyboard keys
are not electrical measurements. The BSP owns GPIO7/8, port 1; the shield stays
on GPIO28/29, port 0. No bus wiring or ownership changes are proposed here.

| Evidence identity | Actual scope |
| --- | --- |
| **New EMG hardening build**, `bench/build-emg-no-stim/nmt_bench.bin`, 342688 bytes, binary SHA-256 `f2beffc71539982fe2edb38bab29eb679e4cc9cb6aca3c611693a2a43be4f398`; matching ELF `eb08000428cdae23408f90f55fef9cb91fe0a81215b1bcac65888e5499ec4503` | ESP-IDF 5.5.5, `NMT_BENCH_STIM=OFF`, compiled `NMT_BENCH_STIM=0`; built and audited, **not flashed or hardware-tested**. See [hardening validation](../validation/emg-hardening/SUMMARY.md). |
| **Historical integrated hardware build**, ELF `d9704308893993267f89ce749e9bb26ed20aea5f39f6fd4ca73071b4f9f73910` | Prior NO-STIM scan/ADC/short EMG development logs only. These do not exercise the new freshness, startup, or cleanup code. |
| **Tyler baseline**, ELF `68e5471a65fae8aed1e265dc300b7a70cb0b600788c6521bdfac6e7908e54353` | Separate untouched-source build and historical scan comparison; not the integrated implementation or new EMG build. |

Historical [ADC check](../validation/hardware/shield-inputs-com5-20261126T065547Z/SUMMARY.md)
and [short EMG check](../validation/hardware/emg-check-com5-20261126T070552Z/SUMMARY.md)
are development evidence: approximately 1952 SPS, zero reported missed/clipped/
bus-error counts in two snapshots, and DC input readings. Neither supplies a
known 1 mV reference, 30 independent datasets, independent DRDY timing, or a
formal pass. Earlier missing-device scans were with PCB DC disconnected, as
clarified in [RESULTS.md](../validation/RESULTS.md); they do not establish an
integration regression under powered conditions. Original logs are preserved.

Software-only development commands available now:

```text
python -B tools/validate_host.py --suite integrated
python -B tests/test_validate_host.py
python -B tests/test_build_configuration.py
ctest --test-dir validation/build-host-integrated --output-on-failure
```

The runner now bases exit status on suites actually selected in this invocation,
while retaining historical results separately in the aggregate JSON. A failed
selected stage, an explicitly selected failed simulator, and a failed simulator
in the default all-suite run still fail the invocation. The new runner regression
test is a separate Python unittest command above, not one of the 170 C/C++ cases.

## Electrical Tests 12–16

| Test and source | Exact required behavior and dataset | Existing implementation / commands | Missing firmware, instrumentation, fixtures, calibration | Readiness |
| --- | --- | --- | --- | --- |
| **12 — Stimulation current**; pp. 8, 12, 19–20, 25–26, 29 | Output range 0–30 mA; measure **10, 20, 30 mA**, fixed **250 µs**, nominal **1 kΩ** precision load with independently recorded actual resistance. **30 separately initiated cycles per setting**, one pulse-voltage amplitude per cycle (90 values total); `I=V/R`. Each current and `mean ± 3.355s` must be within **±2 mA** of command, separately per setting (α .05, two-sided). Record equipment models/accuracy and resistor/reference uncertainty. | `ShieldStimulator::set_amplitude_ma`, `AmplitudeTable`, RMT pulse source and opt-in `pulse`/`train` code exist; no calibrated current-setting command in the default NO-STIM artifact. | Measured code-to-mA table, calibrated current-control/test application at required settings, precision rated 1 kΩ load and actual R, differential scope/probe, measurement uncertainty, cycle-tagged pulse dataset and analysis. The nominal ~5 mA bench cap cannot satisfy this test and must not be silently bypassed. | **H**, with calibrated test application missing. |
| **13 — Current versus load**; pp. 8, 12, 20, 26, 29 | At **30 mA, 250 µs**, actual measured nominal **500 Ω, 1 kΩ, 2 kΩ** loads; **30 separately initiated cycles per load** (90 values). Calculate `I=V/R`; every value and `mean ± 3.355s` must be **28–32 mA**, separately at each load (α .05, two-sided). Disable output before changing loads. Record ratings/equipment accuracy. Table 1 limits the claim to supported voltage range. | Same uncalibrated stimulation primitives as Test 12; no compliance/current readback measurement path. | Test 12 calibration/application plus rated load set, differential scope/probe, recorded voltage compliance and independent current measurements, per-load analysis. Firmware command acceptance cannot demonstrate physical constant-current regulation. | **H**. |
| **14 — EMG amplitude accuracy**; pp. 8, 12–13, 20, 26, 29 | Stimulation disabled; record firmware, gain, filters, and rate. Apply **100 Hz, nominal 1 mV peak-to-peak** differential input with required bias; independently verify actual input amplitude and uncertainty. After settling, **30 separate non-overlapping 1 s acquisitions**, unchanged settings. Record input-referred **peak-to-peak** amplitude, percentage error for each, and `mean_error ± 3.743s_error`; **every error and interval within −5% to +5%**, statistical assumptions justified (α .01, two-sided). | `Ads122c04`, hardened `ShieldEmg`, `sample_math.hpp`; bench `adc_reset`, `emg_start`, `emg_stats`, `emg_dump`, `emg_stop`. Gain 97.5 preserved. `emg_stats` is rolling mean/AC RMS, **not peak-to-peak accuracy**. The real two-tab Verification application now has a 30-window Test 14 recorder, normal configured PC handshake, post-cleanup transfer, CRC/sequence validation and durable-save acknowledgment; Preview is separate and creates no verification dataset. | Calibrated low-level generator or verified attenuator, input bias/injection fixture, independently measured reference/uncertainty, recorded filter response, hardware validation of the new exact-duration Test 14 recorder and independent analysis/review. `emg_dump 2000` requests sample count, not precisely 1 s at measured ~1952 SPS. New artifact requires hardware characterization. Error-equation reference needs clarification below. | **H**; capture/PC-save tooling exists, but actual references, clean acquisition, hardware evidence and formal analysis remain outstanding. |
| **15 — Impedance accuracy**; pp. 8, 13, 20, 26, 29–30 | Actual independently measured nominal **500 Ω, 5 kΩ, 50 kΩ** resistors; **30 measurements per reference** (90 total). Each percentage resistance error and `mean_error ± 3.743s_error` within **−10% to +10%**, separately per resistor (α .01, two-sided). Record actual reference resistances and meter accuracy. | `hal::IImpedance` interface/window predicate; opt-in `imp` reads baseline/pulsed AIN2 codes, not calibrated ohms. Default bench has `adc_inputs`/`stim_out_dc` DC readings only. | Actual `IImpedance` implementation, measured excitation/sense-to-ohms calibration and approved acquisition timing/method; independent resistor/meter dataset and analysis. No high-range compliance characterization. **Rev. 3 now supplies the procedure:** select impedance mode and record settings/firmware; acquire 30 separately initiated cycles at each resistor; disable output before changing resistors; evaluate each resistor separately. The old misplaced-procedure finding is closed. Driver, calibration and hardware evidence are still missing. | **U**; also needs hardware characterization. |
| **16A — Rails; 16B — ground separation**; pp. 8, 13, 21, 26–27, 30, 39 | **Rev. 3:** intended 5 V input, independently identified PCB/firmware/test points and equipment accuracy; **1 kΩ precision dummy load**. Configure four pulses at **2 Hz, 30 mA, 250 µs**, one train every **15 s**. Record idle immediately before each train, midpoint of fourth pulse, and waveform min/max. Collect **30 idle + 30 stimulation measurements for each +5 V, +3.3 V, +80 V, −15 V rail**, saving waveforms; analyze each rail/condition separately. Every voltage including extrema and `mean ± 3.355s` must stay **within ±5%** (Table 2 states 99% coverage at 95% confidence). **16B:** disconnect power/USB/programmer/instruments and discharge stored rails; inspect boundary, verify meter open/short, record highest resistance range; read after **30 s in each probe polarity**. No unintended connection and **OL in both polarities**; investigate finite readings. | Shared LOW/VO4 initialization and `adc_inputs` AVDD estimate exist; neither verifies all isolated rails. VO4 powers the MCU bank, not the isolated 3.3 V rail; MCU cannot turn HV off. | DMM and rated differential probes/scope, rail test points/reference grounds, calibrated 30 mA test capability, input/rail waveform dataset and uncertainty, discharge/ground-screening fixture. **Rev. 3 resolves the previous five-versus-30 conflict and restores the 5 V rail to the explicit procedure.** Ground OL screening is not leakage/dielectric-strength verification. | **H**; documentation mismatch resolved, physical evidence still absent. |

## Firmware Tests 17–22

| Test and source | Exact required behavior and dataset | Existing implementation / commands | Missing firmware, instrumentation, fixtures, calibration | Readiness |
| --- | --- | --- | --- | --- |
| **17 — Pulse width**; pp. 8, 13–14, 21, 30 | Release identity on startup screen; **30 pulses at each of 200/250/300 µs** into **1 kΩ**, **30 mA**, differential scope measurement at **50% amplitude**. Table 2 intervals: **190–210 / 240–260 / 290–310 µs**, with `mean ± 1.699s` inside each setting's limits (α .10, two-sided); **also every pulse 200–300 µs** and Table 1 each setting within ±10 µs. Preserve both constraints, including endpoint settings. | `pulse_generator.cpp` uses 1 MHz RMT one-shot, 200–300 µs range, persistent payload, timeout/force-low fixes. Opt-in `pulse`/`train` only; default bench excludes them. | Calibrated 30 mA release/test path and visible firmware identity, scope/probe/load, per-setting pulse waveforms and analysis. Software timing constants do not prove actual output widths. Predefine pulse selection when collecting 30 from four-pulse trains. | **H**, release test path missing. |
| **18 — TOF train timing**; pp. 8, 14, 21–22, 30 | **30 trains**, exactly four pulses **30/30**; all interpulse intervals **500 ±5 ms**. Analyze **first interval of each train** with `mean ± 2.045s` within **495–505 ms** (α .05, two-sided); any interval outside is a failure. Table 2 states ≥90.5% reliability at 95% confidence for pulse-count result. | Opt-in bench `train` loops four one-shot pulses with `vTaskDelayUntil` 500 ms; pure safety state machine counts four events. Neither is a physical timing dataset; default NO-STIM cannot generate trains. | Calibrated stimulating release application, logic analyzer on real trigger test point, 30 train edge logs/all intervals and count records, interval analysis. | **H**. |
| **19 — Current range**; pp. 8, 14, 22, 30, 40 | Deterministic **8/8**: accept **0, 0.1, 20, 29.9, 30 mA**; reject **−1, 30.1, 100 mA**, output unchanged. Procedure also requires entering **30.1 and 100 mA on device touchscreen**, refusal and measured output unchanged. All in-range commands accepted/all out-of-range commands safely rejected. | HAL limits, `ShieldStimulator::set_amplitude_ma`, mock stimulator and UI settings validators exist. `test_hal_mock` includes 30.1 rejection; `test_shield` checks table interpolation. Uncalibrated table can reject otherwise in-range commands; UI demo is simulated. | Exact eight-value protocol test with unchanged-output assertions for actual implementation; measured amplitude table and real current-control UI/device application; instrumented output check for device-entry trials. No fake table may be called measured calibration. | **U** as full protocol; unit-testable core exists. |
| **20 — Sampling**; pp. 8, 14–15, 22, 27, 30, 40 | Independent ADC **data-ready logic-analyzer edges**, display running normally, **30 windows ×10 s**; rate=edges/10 s, **≥1000 Hz**, `mean − 1.699s ≥1000 Hz` (α .05, one-sided); **zero dropped samples 30/30 windows**, downloaded sample sequence logs with no gaps. | Hardened acquisition, fresh/duplicate/missed/clipped/bus counters, measured rate; `emg_stats`/`emg_dump`. Existing 8192-slot ring is about 4 s, not a complete 10 s window logger; dump index is firmware's logical stream index, not independent DRDY edges. | **DRDY not wired/exposed on frozen shield**; independent measurement fixture or owner-approved protocol change required, not a software-counter substitution. Missing prescribed synchronized 30?10 s independent-edge/raw-sequence capture and analysis; real NO-STIM Monitor Preview now integrates acquisition/display and a PC Test 14 logger exists, but neither supplies this independent 30?10 s DRDY/sequence dataset. Historical snapshots do not meet this dataset. | **H**; independent DRDY and the prescribed synchronized 30?10 s dataset remain unavailable. |
| **21 — TOF algorithm**; pp. 9, 15, 22, 27, 30, 40 | **≥200** reference T1–T4 amplitude sets from independent **Python NumPy/SciPy reference**, ratios **0–1.1**, counts **0–4**, threshold-boundary and invalid inputs. Check in expected ratios/counts and compare firmware C implementation (this repo C++) for **every vector**: absolute ratio difference **≤0.001** and **identical count**, 100% pass; record passed count. | Pure `tof::compute`, `tests/test_tof_compute.cpp` (12 hand-authored cases); `test_hal_mock` synthetic amplitudes. Host target `test_tof_compute`; integrated runner executes it. | No checked-in ≥200-vector independent Python corpus/generator/comparison harness found. Must specify expected invalid-result/NaN validity handling without silently defining new algorithm semantics; obtain reference review. No electrical fixture/calibration needed for this deterministic test. | **U** protocol harness/dataset; core implementation is software-testable now. |
| **22 — State machine**; pp. 9, 15, 22, 30, 40–41 | **Every legal transition** in Design Specifications §5.7 reaches specified state/outputs; from **every state every disallowed event** leaves state unchanged; fault from **every state** enters FAULT with stimulation disabled. Deterministic **100%**, all transitions, not a sample of event paths. | Pure `safety::TofStateMachine` and `FaultLatch`; `tests/test_tof_state_machine.cpp` has 20 cases covering happy paths, faults from all states, stop and output invariants. `test_fault` also exists. | Exhaustive reviewed state×event expectation matrix tied to controlled §5.7/ADRs, outputs assertions and a coverage report; current tests are not a complete per-state/per-event oracle. Resolve controlled-spec revision and approved ADR differences. No hardware fixture needed for the pure-model part; a physical device reaction is separate evidence. | **U** full protocol coverage; pure model already software-testable. |

## Firmware Tests 23–28

| Test and source | Exact required behavior and dataset | Existing implementation / commands | Missing firmware, instrumentation, fixtures, calibration | Readiness |
| --- | --- | --- | --- | --- |
| **23 — End-to-end ratio**; pp. 9, 15, 22–23, 27, 30, 41 | Replace eye patch with injection fixture; stimulator-triggered generator supplies four known synthetic responses. **30 TOF trains at each true ratio 1.00, .90, .70, .50, .25** (150 displayed results). Table 1 each displayed ratio within **±.05**; `mean ±1.699s` inside **.95–1.05, .85–.95, .65–.75, .45–.55, .20–.30**, respectively (α .10, two-sided). | Pure ratio algorithm, synthetic CMAP generation, simulation display and separate physical acquisition exist. No raw-signal-to-clinical-result hardware/display pipeline. | Triggered injection fixture, known-response amplitude dataset and reference uncertainty; response-window/blanking/filtering/amplitude extraction; acquisition→TOF→real display integration, calibrated stimulation and controlled clinical parameters. Clarify facial versus corrected displayed ratio in view of ADR-0006/0009; no exponent invented. | **U**. |
| **24 — Result latency**; pp. 9, 15–16, 23, 30, 41 | **30 cycles**; latency from **end of fourth pulse** to display-update test signal; result **<1.0 s** and `mean +1.699s <1000 ms` (α .05, one-sided). Confirm **5/30** by slow-motion screen video plus trigger-driven LED. | UI update/render infrastructure and simulated measurement state exist; standalone bench has no display. | Real result pipeline; defined visible-update/flush completion marker and exported test signal, analyzer on stim trigger/update signal, LED, video and aligned latency log/analysis. A presenter call or screen redraw request is not measured visible completion. | **U** instrumentation and real pipeline. |
| **25 — Impedance warning**; pp. 9, 16, 23, 27–28, 30, 41 | **59 disconnect/reconnect trials per load ×7** (413): warning for **250 Ω, 400 Ω, 60 kΩ, open**; no warning for **600 Ω, 5 kΩ, 40 kΩ**. Start TOF each trial; **59/59 per load**, zero failures (plan states ≥95% reliability, 95% confidence). Limits **500 Ω–50 kΩ**. | `hal::impedance_in_range`, simulated electrode/fault state and warning UI; no real impedance driver. Simulation `I` toggles synthetic in/out-of-range state only. | Test 15 calibrated impedance implementation and range/compliance characterization, real warning path, measured load fixture, reconnection/trial logging with observed alarm evidence. | **U**. |
| **26 — Fault response**; pp. 9, 16, 23, 28, 30, 41 | Mid-TOF inject separately **HV fault, stimulator fault, ADC data missing >100 ms, stimulator-control bus error**; **59 trials per type** (236). Measure injection→enable-off **≤10 ms**, alarm shown every time, latched/no restart until user clears. Table 2 α .10 zero-failure; its 45/59-trial reliability explanation retained in source. **Appendix C p.41 additionally requires alarm displayed within 10 ms.** | Pure fault latch/state transitions and UI fault page; stimulator trip disables enable GPIO; new EMG stale guard faults at **20 ms without fresh data**. No unified physical fault dispatch/alarm timing path or HV fault input. | Four-type injection fixture, independently marked injection instant, real fault→output disable→alarm integration and timestamped analyzer/screen evidence. ADC missing-data criterion/detection origin must align with 20 ms stale policy and the plan's >100 ms injection; do not claim a 20 ms timeout meets a 10 ms response bound. Resolve alarm-timing interpretation. HV cannot be turned off by MCU; disabling output is distinct. | **U**. |
| **27 — Timing under UI load**; pp. 9, 16–17, 23, 27, 30, 42 | Continuous **full-screen redraw plus 20 simulated touches/s**. **30 pulses at 250 µs and 30 four-pulse trains**. Meet Tests 17/18 individual criteria; Table 2/procedure specify `mean ±2.045s` within **240–260 µs** and **495–505 ms** for both datasets (α .05, two-sided). | RMT pulse primitive, four-pulse bench source, separate BSP/LVGL application. Display deliberately excludes stimulation; no combined stress routine. | Authorized combined test application, specified stress/touch injector and proof of achieved load; calibrated output and same scope/analyzer datasets as Tests 17/18. No enabling stimulation in the current simulation/diagnostic modes. | **U**. |
| **28 — Watchdog/safe start**; pp. 9, 17, 23–24, 28, 30, 42 | Monitor physical output throughout **59 power cycles +59 forced software hangs during TOF**; each powers/restarts idle with **0 output pulses**, no stimulation without a new user action. 59/59 each, zero failures (≥95% reliability at 95% confidence per plan). | Shared LOW-before-VO4 startup with error abort, host GPIO fault-injection tests, boot defaults, pure IDLE state. Existing historical boot banners are not measured physical output. | Controlled forced-hang test hook and verified watchdog registration/recovery, complete TOF release path, instrumented power-cycling/hang fixture and continuous scope output log for 118 trials. Generic SDK watchdog configuration is not evidence that this whole recovery path works. | **U** full recovery protocol; startup primitives exist. |

## Firmware / display / human-factors Tests 29–32

| Test and source | Exact required behavior and dataset | Existing implementation / commands | Missing firmware, instrumentation, fixtures, calibration | Readiness |
| --- | --- | --- | --- | --- |
| **29 — Endurance**; pp. 9, 17, 24, 28, 30, 42–43 | **One 8 h run** (plan: three; reduced for lack of time, docs/VERIFICATION_SAMPLE_SIZE.md), automatic TOF **every 15 s** (plan says about 1920 cycles/run), **zero resets**, a result every cycle, free memory at 8 h **≥95% of free memory at 1 h**; **reported as pass or fail** (plan: 3/3 runs). Log every result and memory; no replacement by a short run or extrapolation. | Simulation has repeat measurements; bench can acquire until stopped. No physical automatic TOF/result/memory endurance logger. | Complete testable device path, 15 s scheduler, persistent result/heap/reset-reason/cycle completeness log, stable injection/load fixture and power setup, predefined memory measurement method and analysis of the full run. | **U**. |
| **30 — Display contents**; pp. 9, 17, 24, 28, 31, 43 | Run TOF on dummy load and inject one fault; checklist **6/6** with labels/units: **TOF ratio, TOF count, T1–T4, stimulus current, electrode status, active alarms**. | `ui::App`, monitor/signal/electrode/fault pages and presenters render synthetic snapshots; UI-model tests exercise text/validity. Bench has no display. Simulation is a development preview, not a real measurement. | Real snapshots populated from measured acquisition/current/electrode status, controlled release mode and required fault path, reviewed six-item checklist/screenshots correlated to actual test state and units. Corrected/peripheral versus facial ratio must be identified consistently. | **U** as real protocol; display components already exist. |
| **31a–c — Gloves, saline, incidental contact**; pp. 9–10, 17–18, 24–25, 28, 31, 43 | Release firmware with **touch-event log**, upright mounted device, **1 kΩ output load**, trigger analyzer, sensitivity setting recorded. **59 trials per condition**; summary p.31 specifies **10 conditions**. Gloves: single nitrile, repeat double nitrile then latex as written; rotate START/current up-down/ack/settings; every press **once on intended button**. Fluids: **0.5 mL 0.9% saline droplet**, no contact **5 s**, dry/repeat 59; thin saline film, lift away/no contact **5 s**, repeat 59; **59 deliberate gloved presses with fluid** register. Incidental: READY START tap **<.5 s** ×59, palm including START **2 s** ×59, sleeve ×59: **0 stimulation starts**; palm/sleeve **no setting changes**. Control: hold START **≥1 s** ×59, starts every time. 59/59 or zero unwanted events per condition, plan α .05 binomial zero-failure. Latex glove layering needs confirmation rather than invention. | GT911/BSP touch, UI click handlers and large targets. START currently uses `on_click`/`LV_EVENT_CLICKED`, **not a verified ≥1 s hold gate**. No fluid/palm-rejection test path or complete touch-event logger identified. Current display cannot stimulate, so lack of pulses alone cannot pass the intentional-start control. | Press-and-hold risk control, required event logging with button ID/timestamps and physical controller sensitivity, fluid/palm behavior characterization; gloves/saline dosing/drying/upright fixture, actual release stimulation path and analyzer evidence. Formal human-factors protocol not satisfied by synthetic clicks or one bare-finger check. | **U**, plus hardware characterization. |
| **32 — Touch geometry**; pp. 10, 18, 25, 28, 31, 44 | **Every touchable element on every screen**: startup, READY, measurement, alarm, settings. Debug-export actual pixel positions/sizes; convert using panel pitch; **width and height ≥10 mm, edge-to-edge separation ≥5 mm from every neighbor**. Caliper-check **five elements per screen**, pixel-to-mm conversion **within .5 mm**; **100% elements pass**. Size and spacing are two rows with the same Test 32 number in Table 1. | `ui/src/widgets.hpp` defines **116 px** minimum and **58 px** gap, based on ~11.6 px/mm; keypad/menu reuse them. BSP rotation/LVGL layout exist. Constants alone do not enumerate actual hit boxes, flex layout, clipping or overlapping neighbors. | Actual post-layout touchable-element export/debug command, full screen/state inventory and geometry analyzer, recorded panel pitch/rotation, physical calipers and five-per-screen records. No such export command found; no geometry dataset currently qualifies the whole UI. | **U** instrumentation, then **H** physical cross-check. |

## Protocol issues to resolve without changing criteria here

1. **Current document identity:** corrected Downloads-folder PDF is Rev. 3,
   11/20/2026. Its Test 15 impedance procedure and Test 16 rail dataset are now
   coherent; earlier contradictory findings are historical, not active blockers.
   Controlled specification/ADR traceability still needs owner review.
2. **Test 15 resolved procedure:** no impedance method must be reconstructed.
   Remaining blockers are the actual impedance driver, calibrated measurement
   settings and hardware characterization, not missing procedure text.
3. **Test 16 resolved dataset:** use 30 idle and 30 stimulation measurements per
   rail and the explicit four-rail list from Rev. 3. The former five-reading
   procedure is superseded. OL screening remains separate from medical isolation.
4. **Test 14 equation:** step 5 refers to an error equation in §6.3.2; no explicit
   equation was located in the extracted §6.3.2 text. Confirm it against the
   controlled original/owner instead of silently inventing one. Keep the stated
   individual and interval limits, peak-to-peak metric and dataset unchanged.
5. **Timing/statistics:** preserve the plan's factors, sidedness, interval names
   and required individual limits. In particular Test 17 retains both setting
   tolerances and every-pulse 200–300 µs bounds; Test 27 uses its specified 2.045
   factor. No statistical corrections or relaxed acceptance rules are made here.
6. **Fault timing:** Appendix C p.41 puts the alarm itself within 10 ms, whereas
   the procedure explicitly times enable-off. Define the fault injection/time
   origin and alarm observation without treating a software timeout constant as
   a physical response-time measurement.
7. **Physical feasibility:** no independent DRDY connection is exposed on the
   frozen shield. No measured current or impedance table is available, and the
   +80 V / −15 V rails cannot be assumed to support arbitrary combinations of
   30 mA and high resistance. An approved excitation/compliance method is needed;
   no lower resistance, guessed gain, current table, or firmware timestamp is
   substituted for the prescribed reference fixture or independent measurement.

These are open readiness findings, not changes to the source PDF, acceptance
criteria, hardware, or firmware behavior. The document's statements about
external standards are not independently certified by this assessment.

## Development evidence versus formal verification

Host tests demonstrate software behavior for their fixtures; build audits
demonstrate dependency boundaries and artifact identity. They do not establish
electrical accuracy, independent timing, user interaction reliability, release
system operation, or compliance with cited standards. A future formal report
needs the controlled protocol/spec revision, exact tested binary/configuration,
board/fixture identity, measured references and instrument uncertainty, complete
raw per-trial data, failures as well as successes, prescribed per-condition
analysis, justified statistical assumptions, deviations approved by the document
owner, and reviewed conclusions. The plan's §§7–7.2 request test reports and
FMEA follow-up; this readiness document does not execute those activities.

No dataset is fabricated from hand-authored unit cases, a nominal transfer
function, simulation, short historical snapshots, or an old firmware identity.
The 20 ms freshness and 100 ms worker-exit policies are software design timing
assumptions requiring later characterization, not replacements for Tests 20/26.
Current/impedance calibration gaps remain release blockers (merge note,
2026-12-03: the correction guard was removed by ADR-0016, and the
calibration-over-limit failure is implemented, ADR-0019); this task does not
implement the clinical application or resolve those outstanding decisions.

## Recommended subsequent algorithm-verification task

> **Done (merge note, 2026-12-03):** Tests 19, 21 and 22 are implemented as
> host verification tests on `main` (Block A: `tests/test_v19_*`, `test_v21_*`,
> `test_v22_*`, `tests/reference/`, run by `tests/run_verification_block_a.sh`).

The Test 21 reference-vector harness remains a small independent follow-up after
the currently requested touchscreen/Test 14 work:
an independently reviewed Python NumPy/SciPy reference, a versioned checked-in
corpus of at least 200 T1–T4 vectors covering the exact ranges/counts/threshold
and invalid-input cases above, and a host test comparing `tof::compute` with
the recorded reference at ≤0.001 ratio error and identical count for every
vector. Include explicit validity/NaN expectations, reproducible generation
metadata and a per-vector/pass-count report. Review ambiguous invalid-input
expectations rather than silently changing `tof::compute` to make a corpus pass.

This directly unlocks a plan-defined deterministic test without hardware,
calibration data, stimulation, display integration, or correction-guard changes.
It produces a reviewable formal-test candidate, not a formal pass until the
reference and protocol evidence are approved. It also provides a small building
block for Test 23, whose physical end-to-end requirements remain separate.
The harness is recommended here, **not implemented in this task**.

## Touchscreen/Test 14 implementation checkpoint

A separate `verification/` NO-STIM touchscreen application now implements the
Test 14 recording workflow; it does not change the SIMULATION or
REAL_DIAGNOSTICS_NO_STIM applications. See [VERIFICATION_INTERFACE.md](VERIFICATION_INTERFACE.md)
for setup, bounded raw RAM storage, actual reference/uncertainty entry, fixed
one-second window selection, cleanup, CSV export and remaining limitations.
This supplies development tooling, not calibrated references or formal results.
The prior `eb080004...` build and all older hardware logs remain historical;
this new application has its own build identity. It was subsequently deployed
for a **passive startup check only**, with ELF `7509841b4...`, NO-STIM/shared
GPIO/VO4 and display/touch initialization confirmed; see
[the deployment record](../validation/hardware/verification-startup-com5-20261126T210514Z/SUMMARY.md).
No acquisition, reference entry or recording was requested. Visual screen
appearance remains unverified (a GPIO26 LEDC warning was recorded), and no
formal Test 14 dataset or calibrated amplitude result exists for this build.

The subsequent build-only restyle adds Setup, real Live Signal preview and
Test 14 pages using Tyler's extracted presentation-only assets. Mandatory
metadata/confirmation, fixed gain 97.5, recorder/CSV semantics and NO-STIM
boundaries remain. Offline view renders and regression tests are development
evidence; they do not establish Tests 14, 20, 26 or 32 on hardware. The restyled
artifact has a separate identity and exceeds the historical 1 MiB resident app
partition; it was not flashed during that initial development checkpoint.
See [restyle validation](../validation/verification-restyle/RESULTS.md).

The existing restyled ELF `6d0d04a347...` was later deployed with the generated
8 MiB factory table under explicit authorization, including the backed-up
residual-byte replacement. The resident bootloader and all other flash regions
were preserved by a full 32 MiB byte comparison before boot. NO-STIM/shared
GPIO/VO4/display/touch startup passed and COM5 was released; see
[the deployment record](../validation/hardware/verification-deploy-com5-20261127T034127Z/SUMMARY.md).
No preview, recording, reference entry or stimulation was requested. This adds
startup evidence only; physical screen/touch operation, acquisition timing,
calibration and formal verification criteria remain unverified.

## Historical PC-supervised prototype implementation checkpoint

The latest source replaces touchscreen metadata forms with host configuration,
handshake/lease checks and automatic post-run CSV saving, using separate real
NO-STIM and explicitly labelled demo builds. Only Test 14 has an enabled
workflow; the Tests 12–32 selector does not implement the other tests. The
existing recorder/acquisition source, gain 97.5 and acceptance criteria remain
unchanged. New host-only protocol/disk-fault tests and offline LVGL renders are
development evidence, not calibration data or formal verification results.
Neither new build was flashed or hardware-tested in this implementation task.
The older `6d0d04a347...` startup evidence does not validate the new PC protocol,
UI or scheduler behavior. See [workflow and limits](PC_SUPERVISED_PROTOTYPE.md)
and [actual staged results](../validation/pc-prototype/RESULTS.md).


## Current frozen verification subject and readiness ? 2026-11-30

Last recorded deployed real Preview ELF is `23b3eb3fad7f434109333522a7e9b80aa300fb0bd675b9203d5c500bd465e113`; its current identity must still be checked at hardware execution. It already supports configured Test 14 recording. Operator-reported ongoing missed conversions mean a clean 30-second dataset is not established. Correctly saving a failed run is useful development evidence, not a completed accuracy test.

Optional bounded timing builds (bench `116f87b00d...`, chart OFF `5857bdcae4...`, chart ON `53810b6219...`) are separately archived and unflashed. They preserve acquisition settings and NO-STIM/recording gates. The diagnostic comparison does not replace formal Tests 20/27. See [actual offline results](../validation/preview-timing/RESULTS.md).

For tomorrow, prioritize the existing normal real application and actual 100 Hz reference/bias/uncertainty setup before any diagnostic deployments. Preserve failed datasets and confirm host file hashes plus save acknowledgment before resetting or replacing an application. The previous Test 15/16 findings remain resolved by Rev. 3; no criteria or calibration values are changed.
