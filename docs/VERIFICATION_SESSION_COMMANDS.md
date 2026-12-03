# Frozen December 1 session commands

**Preparation is offline. Hardware blocks below are instructions for a later
authorized session, not actions performed during this task.** No rebuilds,
feature changes or calibration-default substitutions are needed. Start with
[the checklist](TOMORROW_CHECKLIST.md). Commands assume PowerShell:

```powershell
Set-Location C:\esp\NMT\NMT-Integrated
$py = 'C:\Espressif\tools\python\v5.5.5\venv\Scripts\python.exe'
$review = 'validation/readiness-20261201/review_evidence.py'
$elf = '23b3eb3fad7f434109333522a7e9b80aa300fb0bd675b9203d5c500bd465e113'
$sessionRoot = 'validation/hardware/verification-20261201'
```

## Offline now / before leaving

```powershell
& $py -B $review bundle
& $py -B validation/readiness-20261201/test_review_evidence.py
& $py -B tests/test_pc_logger.py
```

`bundle` reads/hashes frozen files; it does not interrogate the board. Native
unit tests can also run with the existing built executables (no firmware build):

```powershell
$env:PATH = 'C:\esp\NMT\NMT-Integrated\.cache\toolchains\w64devkit\bin;' + $env:PATH
& 'C:\Espressif\tools\cmake\3.30.2\bin\ctest.exe' --test-dir validation/build-host-integrated --output-on-failure
```

For the existing Test 21/22 development checks only, add
`-R '^test_(tof_compute|tof_state_machine)$'`; these are not the missing formal
reference-corpus/exhaustive-matrix protocols.

Keep the deliberate `test14-setup.UNCONFIGURED.json` template unchanged. Create
a working copy after actual measurements are available:

```powershell
$config = 'validation/readiness-20261201/test14-measured-01.json'
if (Test-Path -LiteralPath $config) { throw 'Use a new config filename; preserve evidence.' }
Copy-Item -LiteralPath validation/readiness-20261201/test14-setup.UNCONFIGURED.json -Destination $config
```

Edit **only the working copy**: actual `reference_mv_pp`, absolute
`uncertainty_mv_pp` and its separately recorded basis, actual run/operator/PCB/
source/attenuator/fixture/meter calibration IDs in `equipment_ids` (ASCII, up to
150 characters). Confirm actual 100 Hz input, required bias and settling before
setting `setup_confirmed=true`. Use a new `run_id` for every new dataset. Do not
put nominal 1 mVpp, an invented calibration ID or zero uncertainty in place of
unavailable measurements. If firmware changes during a later approved swap,
update the expected full ELF explicitly; do not relabel old evidence.

```powershell
& $py -B $review config $config --expected-elf $elf
```

This intentionally fails on the untouched template. Success means only that
the configuration passes existing software checks, **not** that the fixture is
verified, a PC handshake occurred or recording is armed.

## HARDWARE: shortest Test 14 attempt on existing normal Preview

Check current identity/NO-STIM/shared GPIO/VO4/display startup through the
authorized startup procedure; no automatic reset is included here. Supply the
reviewed input/reference setup, then stop any Preview and confirm cleanup.
Connect the PCB's analog/DC supply at the approved bench setting and record it;
USB/VO4 success alone did not power the shield in earlier disconnected-DC scans.
Close every terminal/capture connection before opening the logger. Skip
`--check-link`: it is not a measurement configuration and would latch Preview off.

```powershell
$sessionRoot = 'validation/hardware/verification-20261201'
New-Item -ItemType Directory -Force $sessionRoot | Out-Null
$out = "$sessionRoot/test14-01"
if (Test-Path -LiteralPath $out) { throw 'Use a new output folder.' }
& $py -B tools/pc_logger.py --port COM5 --config $config --output $out
$loggerExit = $LASTEXITCODE
if (Test-Path -LiteralPath $out) { $loggerExit | Set-Content -LiteralPath "$out/logger-exit.txt" }
```

The logger verifies the **actual full ELF/mode**, configuration proof and
READY/READYACK before displaying PC logger ready. Then select Test 14 and press
Run on the device; it does not start by opening the port. STOP remains available.
An explicitly authorized automated attempt may add `--start`; do not use that
option for setup or an identity-only check. Keep the board powered and the logger
connected through the complete post-run transfer and save acknowledgment.

For exit **0**, run these **offline**, with COM5 already closed by the logger:

```powershell
Get-Content -LiteralPath "$out/result.json"
& $py -B $review saved $out --expected-elf $elf
if ($LASTEXITCODE -ne 0) { throw 'Complete acquisition/save evidence did not validate.' }
Get-Content -LiteralPath "$out/HOST_SAVED.json"
```

The reviewer checks all six saved-file hashes, exact configuration/ELF, complete
raw-data/sequence/math/cleanup (it was written for 30 windows and is not in this
repository: confirm it accepts 5 before relying on it; `tools/extract_test14.py`
and `tools/analyze_test14.py` below already check a 5-window export), split CSV rows/units and acknowledged
host saving. It is read-only and never opens serial. Require `$loggerExit -eq 0`
as well; its offline checker cannot reconstruct a missing process exit code.
Neither command evaluates formal amplitude acceptance or proves reference quality.

**Plan analysis (added 2026-12-03).** After the checks pass, apply Table 2's
Test 14 rule to the saved export: raw window peak-to-peak, error against the
reference, every window and ē ± k·s within ±5 %. Due to a lack of time the
recording has **5 windows, not 30**, so k = 10.220 instead of 3.743
([VERIFICATION_SAMPLE_SIZE.md](VERIFICATION_SAMPLE_SIZE.md)). The team accepted the
plan's method as written, including a likely FAIL at 1 mVpp (the ≈12 µV rms
noise floor alone predicts about +6 % mean error):

```sh
python3 -I tools/analyze_test14.py <logger output>/test14-export.csv --out <logger output>/analysis
```

Exit 0 is PASS, 1 FAIL, 2 not analysable (failed, cancelled or rejected export).
`analysis/report.txt` and `results.json` are the Test 14 result record.

For exit **2**, keep the saved failed/cancelled dataset and inspect `result.json`;
it is not a completed Test 14. For exceptions/nonzero/incomplete transfer, keep
all raw/partial files. If RAM is retained, cleanup can finish, and the firmware
has not reset/reflashed, recover using **the same configuration/run ID**:

```powershell
$recovery = "$sessionRoot/test14-01-recovery-01"
if (Test-Path -LiteralPath $recovery) { throw 'Use a new recovery output folder.' }
& $py -B tools/pc_logger.py --port COM5 --config $config --output $recovery --recover
$recoveryExit = $LASTEXITCODE
if (Test-Path -LiteralPath $recovery) { $recoveryExit | Set-Content -LiteralPath "$recovery/logger-exit.txt" }
```

Recovery re-exports retained data; it does not acquire new samples. Once recovered,
apply the same completion/hash/acknowledgment checks. Reset/power loss destroys
unsaved RAM; no backup contains a dataset that was never downloaded. A new
dataset requires a fresh run ID/configuration and new output directory after
the previous host-save proof is acknowledged.

## HARDWARE: bounded comparison after deployment gates

Use [the existing diagnostic artifacts](../validation/preview-timing/artifacts.json).
Do not rebuild. For each separately approved application-only deployment,
recheck the actual P4/MAC/security/flash/table/bootloader and fresh sector
preimages, back up the full planned sector range, hash/read-verify the backup,
then verify write readback and every outside region before boot. Preserve the
resident table/bootloader; do not pass generated `flasher_args.json` or rerun
historical `--execute` scripts. The new extra-sector impacts are not covered by
the old Preview authorization. No new flash command is authorized by this document.

After matching-ELF startup/VO4 initialization is confirmed, the existing local
PySerial terminal can capture ASCII timing reports with DTR/RTS deasserted before
open. Its local source/options were checked offline; this specific terminal
workflow still needs on-board validation. No reset/HELLO is requested. No second
serial consumer may run. Do not use menu shortcuts that toggle control lines.

```powershell
$log = "$sessionRoot/timing-bench.txt"  # later: timing-chart-off.txt / timing-chart-on.txt
New-Item -ItemType Directory -Force $sessionRoot | Out-Null
if (Test-Path -LiteralPath $log) { throw 'Preserve previous capture; choose a new file.' }
& $py -u -m serial.tools.miniterm COM5 115200 --dtr 0 --rts 0 --raw --eol CR --exit-char 29 | Tee-Object -FilePath $log
```

**Bench only**, after known NO-STIM identity, manually enter the following
console commands in that terminal; no commands are sent during offline prep:

```text
scan shield
```

Require exactly 0x2C and 0x40, no transport error; then:

```text
adc_reset
emg_start
```

Require reset/start success. Start a stopwatch; at 30 s (STOP by 45 s) enter:

```text
emg_stop
```

Require complete cleanup and one full timing report; inspect clip/bus/error
status before trial 2. Repeat only `emg_start`, 30 s wait, `emg_stop`. Do not send
pot, pulse/train/impedance or periodic stats/dump commands. Stop on any failure.

**Verification chart OFF / ON:** send **no terminal characters**. Manually press
Start Preview, time 30 s, STOP by 45 s, save the report; inspect before repeating
once. STOP immediately on clipping, transport/stale/acquisition/cleanup failure.
Misses alone remain the comparison variable. At the 180 s session limit, STOP
on the screen first if needed, then exit. Two complete reports are required;
missing/truncated reports remain failures, not silently omitted trials.

Exit the terminal with **Ctrl+]** only after STOP/report completion; confirm it
closes COM5. Its exit key is handled locally. A closed terminal does not cancel
independent local Preview. Analyze the three captures **offline**:

```powershell
& $py -B $review timing "$sessionRoot/timing-bench.txt" --expected-elf 116f87b00d17dab3a8e8734ac9f50a0fc26f9e33d66579784fe714fa4f2f0c1f --tag bench_no_stim --reports 2 > "$sessionRoot/timing-bench-review.json"
& $py -B $review timing "$sessionRoot/timing-chart-off.txt" --expected-elf 5857bdcae4cdea7e3396027611886ef23392b37109224612b5b05ba2dd0695bf --tag preview_chart_off --reports 2 > "$sessionRoot/timing-chart-off-review.json"
& $py -B $review timing "$sessionRoot/timing-chart-on.txt" --expected-elf 53810b6219172ff2b1e8f15a7723f7dc65196d457969d984223b2437ef9730fa --tag preview_chart_on --reports 2 > "$sessionRoot/timing-chart-on-review.json"
```

Check each `$LASTEXITCODE` immediately: 0 validates capture structure/identity,
**not lossless acquisition**. Inspect `clipping_or_bus_error`, all final counts,
core/memory metadata and aligned interval rates/maxima. Reports lack a wire CRC;
the checker detects structure/count inconsistencies, not arbitrary corruption.
GUI callback time excludes later drawing/flush; startup and cleanup intervals
are labelled separately. No timing change or formal Test 20/27 pass follows
automatically from these comparisons. Keep all failed capture/review files.

## Recovery assets — preserve; no restore executed

- Current normal Preview's archived matching binary/ELF/config:
  `validation/monitor-preview/artifacts/real/`; ELF `23b3eb3fad...`, binary SHA
  `ffa8f61859b20aa3080d87b2cc6c8bd204e0de75dc8f6609133639e26b9bb490`.
- Last Preview sector **preimage** backup:
  `validation/hardware/preview-deploy-com5-20261130T043611Z/application-sectors-before.bin`,
  SHA `6ba3de21b8e6a36b2d62ff70201be8eab25085f3fd9d75a9ca53c8ffbb34bc18`.
  This is the state **before** that Preview deployment, not a new backup of the
  current Preview or of the new extra sectors.
- Historical full 32 MiB backup:
  `validation/hardware/verification-deployment-prep-20261127T031857Z/full-flash.bin`;
  second verified copy outside the workspace:
  `C:\esp\NMT-Backups\verification-predeploy-20261127T034127Z\full-flash.bin`.
  Both SHA `7a9072cf4456db6ed0b8c7fd90738681f7e226f4ae98d40bb72352112ac52b6c`.
  They contain the older layout/state and are not a current dataset backup.
- Before a new write, make the fresh affected-sector backup the exact rollback
  preimage. Retain table/bootloader/outside-region checks and the matching ELF.
  A separately authorized rollback must restore that exact range and verify
  readback/preservation; do not restore an old full-flash image casually or
  erase/repartition to recover an application. Keep all original logs immutable.
