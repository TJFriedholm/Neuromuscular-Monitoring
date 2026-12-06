# Integrated firmware

This folder starts from `Tyler-latest/Neuromuscular-Monitoring-main` and restores
the older project's display diagnostics. Both original source folders are
preserved. No original build directories or managed components were copied.
`validation/source-manifest.json` records the originals before the merge.

## Application boundaries

| Application | Backend | Stimulation implementation |
|---|---|---|
| `sim/` | Desktop UI and `SimDevice` | Absent |
| `firmware/`, `SIMULATION` | Board UI and `SimDevice` | Excluded |
| `firmware/`, `REAL_DIAGNOSTICS_NO_STIM` | Existing display/touch diagnostic profiles | Excluded |
| `bench/`, default `NMT_BENCH_STIM=OFF` | Standalone acquisition/driver console | Excluded |
| `verification/`, `REAL_NO_STIM` | Two-tab Monitor/Verification; actual EMG/Test 14 with PC setup and automatic saving | Excluded |
| `verification/`, `DEMO` | Explicit DEMO / NO STIMULATION; Tyler synthetic response scenarios; verification recording disabled | Excluded |
| `firmware/`, `DEVICE_STIM` (`firmware/build-device` only) | Board UI and `nmt_device`: real stimulation and EMG, dummy loads only ([DEVICE_STIM.md](docs/DEVICE_STIM.md), ADR-0024) | **Linked** |

Tyler's separate opt-in stimulating bench source is retained. It is not part
of this validation, and neither display mode can enable it. The
correction component, its guard and `NMT_DEMO_BUILD` were removed by ADR-0016
when this integration was merged into `main` (2026-12-03). Diagnostics and the standalone bench do not link
clinical correction/calibration logic.

The shield components are now:

- `shield`: pure board/register definitions and amplitude-table math; host-testable.
- `shield_acquisition`: the unchanged ADS122C04, AD5241 and `ShieldEmg` implementations.
- `shield_stimulation`: the unchanged RMT pulse and `ShieldStimulator` implementations.
- `nmt_board`: shared inactive GPIO46/47 setup followed by VO4 acquisition at
  3.3 V. Every GPIO/LDO error stops application startup before bus, display,
  driver or console work. The LDO handle is retained for the application lifetime.

Firmware builds use `main`'s dependency closure and explicitly exclude both
hardware acquisition and stimulation components. CMake also rejects pulse or
stimulator source files hidden in another component. The build validation tool
checks the compile database, resolved component list and final ELF symbols.

`ui_presentation` shares Tyler's styling, fonts, cards, buttons and numeric
keypad without clinical model dependencies. Real Verification links this component
and real acquisition, excluding `ui`, `sim_device`, `hal_mock`, TOF, clinical
correction/calibration and safety algorithms. The existing application modes
retain their previous boundaries. See [restyle results](validation/verification-restyle/RESULTS.md).

The latest two-tab prototype extracts shared monitor cards/waveform into that
presentation layer. Real mode excludes simulated/clinical algorithms; the
explicit demo mode reuses Tyler's unchanged `SimDevice` with no physical
acquisition. Host setup/handshake, bounded recording, automatic framed CSV
transfer and durable-save acknowledgement are documented in
[PC_SUPERVISED_PROTOTYPE.md](docs/PC_SUPERVISED_PROTOTYPE.md).
Build-only profiles are `prototype-real` and `prototype-demo`; actual results
and separate new identities are in [prototype validation](validation/pc-prototype/RESULTS.md).

## Display diagnostic profiles

All rows select `NMT_FIRMWARE_MODE=REAL_DIAGNOSTICS_NO_STIM`:

| Profile | Bus | Register check | ADC restore | Digipot zero |
|---|---|---|---|---|
| `bare-board` | `BARE_BOARD` | OFF | OFF | OFF |
| `pcb-census` | `PCB_JUMPERS` | OFF | OFF | OFF |
| `adc-read` | `PCB_JUMPERS` | ON | OFF | OFF |
| `adc-restore` | `PCB_JUMPERS` | ON | ON | OFF |
| `digipot-zero` | `PCB_JUMPERS` | ON | OFF | ON |

The restored screen retains its touch counter, landscape mapping, background
worker and result queue. The policy helpers and their tests are unchanged:
complete exact PCB census before register commands; all-zero ADC baseline
before ADC-write or pot checks; POWERDOWN and bounded settling before the ADC
write test; restoration attempted even after an ambiguous write error; zero-only
pot write/read followed by a final shutdown instruction, with no later pot
probe/read/write. No diagnostic profile starts ADC conversions or acquires EMG.

The BSP exclusively owns GPIO7/8, I2C port 1. Display diagnostics borrow its
handle for the bare-board census and never reset, reconfigure or delete it.
The shield uses GPIO28/29, port 0. The standalone bench creates both buses
because it does not link the BSP. The two devices at address 0x40 remain on
separate buses. Diagnostic shield pull-ups remain external only, as before;
the standalone bench retains Tyler's different wiring-check/pull-up behavior.

## Configuration and validation

The pinned component manifest, dependency lockfile, defaults, partition table,
`sdkconfig 2` and all shield driver source/header bytes are preserved from Tyler.
The older working `firmware/sdkconfig` is also preserved. Validation uses a
separate copy of that configuration in each new build directory. It does not
rewrite the preserved configuration or reuse either original's build cache.

On this Windows ESP-IDF installation, build-only validation is available through:

```powershell
python tools/validate_builds.py simulation
python tools/validate_builds.py bare-board
python tools/validate_builds.py pcb-census
python tools/validate_builds.py adc-read
python tools/validate_builds.py adc-restore
python tools/validate_builds.py digipot-zero
python tools/validate_builds.py bench-no-stim
python tools/validate_host.py
python tests/test_build_configuration.py
python tools/verify_merge.py
```

The scripts accept tool-path overrides; use the installed IDF Python environment.
The host runner configures both original suites and the merged suite into new
directories here, and also attempts the desktop simulator. Native host tests
require a native C/C++ compiler. On Windows, `tools/bootstrap_host_compiler.py`
can extract checksum-pinned w64devkit 2.11.0 into this folder's ignored cache;
the host runner detects it automatically. The checksum and release URL are
recorded in `validation/host-compiler.json`. No system installation is changed. Board
builds use ESP-IDF 5.5.5's CMake backend and the matching installed cross compiler.
All results and build-only commands are recorded under `validation/`.
See `validation/RESULTS.md` for actual outcomes, including any unavailable checks.

For repeated diagnostic profiles, `--build-dir firmware/build-digipot-zero`
reuses only this newly generated integrated diagnostic build. Every profile
sets all diagnostic flags explicitly. Simulation always uses its separate
build directory; switching its mode in place is rejected.

## Deferred work

The separate verification-only touchscreen application is documented in
[`docs/VERIFICATION_INTERFACE.md`](docs/VERIFICATION_INTERFACE.md). It adds a
bounded Test 14 recording workflow under corrected Verification Plan Rev. 3;
it does not alter the existing simulation/diagnostic modes or constitute live
clinical-display integration. No hardware validation is claimed for it.

Live EMG display integration is deliberately absent. Prototype acquisition now
preserves clipping validity, detects stale data, confirms fresh startup samples,
and retains stop/restart ownership across cleanup failures. See
[`docs/EMG_ACQUISITION.md`](docs/EMG_ACQUISITION.md) for interface semantics,
timing assumptions, regression coverage, and remaining hardware verification.
The measured gain remains **97.5**;
Tyler's pulse payload lifetime and timeout/force-low fixes are unchanged.

Real stimulation/device integration still requires its existing prerequisites,
including measured current/impedance tables. (The correction default and
citation are no longer a prerequisite: ADR-0016. The calibration-over-limit
failure is implemented: ADR-0019.) This merge does
not bypass those requirements or claim that commanded LOW proves physical
shutdown. HV cannot be switched off by firmware on this shield.
