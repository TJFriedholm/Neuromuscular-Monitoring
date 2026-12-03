# PCB diagnostics: AD5241 zero setting and final shutdown instruction

> Restored diagnostic profile documentation. The earlier observations and
> validation history below are historical, not new measurements from this merge.
> Current integration/build results are in `README_INTEGRATION.md` and
> `validation/RESULTS.md`. All board applications now share GPIO46/47 LOW
> initialization followed by VO4 at 3.3 V; startup stops on either GPIO or LDO
> failure. This merge has not run any board commands.

This cumulative patch keeps the original simulated UI and the preceding
no-stimulation diagnostics. The current milestone programs the AD5241 RDAC
register to zero, reads it back, and sends a software-shutdown instruction LAST.
It does not generate pulses, enable output permission, acquire EMG, measure
impedance, calibrate current, or provide a completed real-hardware UI backend.

## Hardware evidence already recorded

The user has built/flashed and exercised the earlier selections on ESP-IDF
5.5.5, Waveshare ESP32-P4 revision 3.2, COM5:

- Bare GPIO7/8 bus: complete 112-address scan; 0x18, 0x40, 0x5D responded.
- Separate GPIO28/29 PCB bus: zero responses while PCB main power was off;
  exactly 0x2C and 0x40 while PCB main power was on. The touch counter worked.
- ADS122C04 configuration reads: R0=00, R1=00, R2=00, R3=00; four valid transfers.
- ADC R0 write/readback/restoration: 00 -> 01 -> 00 observed, with PASS.

These observations establish these address/register transactions on this unit.
They do not establish a unique chip ID, analog accuracy, electrical GPIO states,
physical shutdown, or valid stimulation/EMG performance. The NEW digipot
milestone below still needs its own ESP-IDF build and powered test.

## Current checkpoint: apply and build

1. Unplug the PCB DC adapter. Exit the serial monitor with Ctrl+]. Waveshare
   USB may stay connected. Keep the six existing jumpers unchanged and the
   inter-board 5-V pins 1/3 disconnected.
2. Extract this cumulative patch into the project ROOT containing `firmware`,
   `components`, and `tests`. Merge folders and replace included files. Do not
   nest `firmware` inside another `firmware` directory.
3. Preserve `sdkconfig`, `sdkconfig 2`, `dependencies.lock`, SDK/component
   versions, and other project files. None of those configuration files is
   included or modified by the patch. No flash erase is required.
4. In the working ESP-IDF terminal FROM the `firmware` directory:

```powershell
idf.py -B build-diagnostics -D IDF_TARGET=esp32p4 -D NMT_FIRMWARE_MODE=REAL_DIAGNOSTICS_NO_STIM -D NMT_DIAGNOSTIC_BUS=PCB_JUMPERS -D NMT_ADC_REGISTER_CHECK=ON -D NMT_ADC_WRITE_RESTORE=OFF -D NMT_DIGIPOT_ZERO_CHECK=ON build
```

Stop at the build checkpoint and share the final output before flashing.
Do not change dependency versions or disable the correction-component guard
to bypass a build error. Building does not require either board to be powered.

## Exact digipot sequence and scope

The worker first completes the address census, then reads the ADC's four
baseline registers. A complete census with ONLY 0x2C/0x40 and four valid all-zero
baseline bytes are required for this diagnostic. Transport/setup/cleanup
errors or an unexpected baseline skip digipot commands. This prerequisite
belongs to the bench diagnostic, not to a claim that an ADC controls shutdown.
The ADC write/restore test must be OFF in this selection; no ADC configuration
write or conversion-start command is issued.

The driver adds a 7-bit device at 0x2C on the owned GPIO28/29 bus, at 100 kHz:

1. Write instruction 0x00 and data 0x00. AD5241 channel A/B=0, RS=0, SD=0,
   O1/O2=0, don't-care bits=0; data=zero. GPIO47 remains commanded LOW, so this
   does not deliberately release the PCB's hardware SHDN control.
2. After an acknowledged write, perform a direct one-byte RDAC read. The
   AD5241 read has NO register-pointer/instruction byte. A successful receive
   must return 0x00. Failed/dirtied receive bytes cannot validate zero.
3. ALWAYS attempt instruction 0x20 with data 0x00 last, even if the first
   write or read failed. This sets SD=1 while again writing only zero data.
   No nonzero code or midscale reset is sent, and no prior value is restored.
4. Do not send any later digipot read, write, or address probe. A later command
   can cancel software shutdown. Device-handle removal and owned-bus deletion
   are driver resource cleanup, not later register commands.

The result's PASS means: initial zero write acknowledged, valid RDAC readback
of 0x00, and final SD instruction acknowledged. The screen/log says ACK ONLY
for SD: it is NOT readback of an SD-state bit or verification of the physical
SHDN pin, wiper voltage, output current, HV power-off, or safe participant use.
The first I2C error is retained across the final instruction and cleanup.
Any failed/mismatched check is a stop condition; unplug PCB DC and share the
log instead of enabling output permission. Even a successful check does not
automatically proceed to acquisition or pulses.

RDAC zero is a digital setting, not proof of 0 V or 0 mA at a PCB output.
The RDAC is volatile and powers up at midscale; later firmware must explicitly
initialize it before considering output permission. This diagnostic never
raises GPIO47 or GPIO46 to test shutdown release.

Example successful path ONLY, not a measurement from this new revision:

```text
ADC write/restore: OFF
AD5241 zero check: ON (zero/read, SD last)
Scan complete; 112 attempts, 2 ACKs
ADC register reads COMPLETE; 4/4 valid; digipot untouched
AD5241 zero-only check at 0x2C; GPIO46/47 remain commanded LOW
AD5241 instruction 0x00, data 0x00 acknowledged
AD5241 RDAC read = 0x00
AD5241 instruction 0x20, data 0x00 acknowledged
AD5241 zero/readback: PASS; read valid=1 value=0x00; final SD instruction ACK=1
SD instruction ACK only; shutdown voltage/current NOT verified. No later digipot commands.
```

The "digipot untouched" message describes the preceding ADC-read portion;
the AD5241 lines after it describe the actual digipot transactions.

## Existing jumper and power arrangement

Keep the full 40-pin connectors separated. Numbers below are PHYSICAL header
positions, not GPIO numbers. Use the pin-1 markings to establish orientation.

| Waveshare header | PCB J1 | Purpose |
|---|---|---|
| Pin 16 / GPIO28 | Pin 4 / HOST_I2C_SDA | PCB SDA |
| Pin 20 / GPIO29 | Pin 6 / HOST_I2C_SCL | PCB SCL |
| Pin 2 / 3V3 | Pin 2 / HOST_3V3 | Host isolator supply and pull-ups |
| Pin 5 / GND | Pin 5 / HOST_GND | Host ground |
| Pin 35 / GPIO46 | Pin 35 / HOST_STIM_PULSE | Pulse commanded LOW |
| Pin 37 / GPIO47 | Pin 37 / HOST_STIM_OUTPUT_ENABLE | Permission commanded LOW |

Do not link Waveshare physical pins 4/6 (GPIO7/8) to the PCB. Do not connect
HOST_GND to ISO_GND. The PCB's external 3.3-kohm I2C pull-ups are used; weak
internal pull-ups are disabled on the new bus. No bus reset/reconfiguration
is performed on the BSP-owned GPIO7/8 display/touch bus.

For this bench arrangement, USB powers the Waveshare and the regulated 5-V
adapter powers the PCB. Inter-board 5-V pins 1/3 remain UNCONNECTED, keeping
the 5-V sources separate. Leave PCB DC off during flashing. Keep electrodes
and stimulation output connections disconnected. Change jumper wiring only
with both supplies disconnected.

The alternative one-adapter standalone arrangement discussed earlier is not
needed for this milestone. It would use suitable 5-V/ground links to supply
the Waveshare through header pins 1/3 from the PCB adapter, initially without
USB power. Combined load, startup behavior, voltage drop, and wiring/header
current capacity still need validation; a 3-A adapter rating does not validate
thin signal jumpers for carrying that current.

GPIO46/47 are commanded LOW first in both simulation and diagnostics. Code
has not verified their reset/bootloader electrical states. LOW is not an HV
power switch: the PCB converters operate whenever their DC supply is applied.
No external independent pulse timeout or HV-enable circuit is added here.

## Later flash and powered checkpoints

After the new build passes, keep PCB DC off and 5-V links absent, then FROM
`firmware` use:

```powershell
idf.py -B build-diagnostics -p COM5 flash
idf.py -B build-diagnostics -p COM5 monitor
```

For the later powered checkpoint, retain USB and the six jumpers, apply the
regulated 5-V adapter to the PCB, and press Waveshare RESET once. Observe the
new startup flag and the complete digipot result, not just the old ADC PASS.
Check touch response and share the actual log. An unpowered PCB produces a
skipped check, not a meaningful test of the powered digipot. Ctrl+] exits the
monitor. No physical output-enable/pulse test follows automatically.

## Other diagnostic selections

All options are cached per build directory. Set them explicitly when changing
milestones. The following table uses the full cache-variable names.

| Selection | NMT_DIAGNOSTIC_BUS | NMT_ADC_REGISTER_CHECK | NMT_ADC_WRITE_RESTORE | NMT_DIGIPOT_ZERO_CHECK |
|---|---|---|---|---|
| Bare board, PCB disconnected | BARE_BOARD | OFF | OFF | OFF |
| PCB census only | PCB_JUMPERS | OFF | OFF | OFF |
| ADC read-only | PCB_JUMPERS | ON | OFF | OFF |
| ADC write/readback/restoration | PCB_JUMPERS | ON | ON | OFF |
| Digipot zero/read/final SD | PCB_JUMPERS | ON | OFF | ON |

All rows require NMT_FIRMWARE_MODE=REAL_DIAGNOSTICS_NO_STIM. ADC checks on the
bare-board bus and simultaneous ADC-write/digipot-zero modes are rejected by
CMake/C++ guards. The ADC write test retains its zero-baseline prerequisite,
POWERDOWN and 100-ms settling wait, and unconditional R0 restoration attempt
following any test-write attempt. Only a verified 0x01 then restored 0x00 can
pass that test. A failed restoration read is never treated as a restored zero.

Simulation remains in `firmware/main/main.cpp`; use its original build folder
with NMT_FIRMWARE_MODE=SIMULATION and all three checks OFF. Keep the PCB
physically disconnected when using the simulated UI. Diagnostics excludes
the simulated controller, calibration/correction, and stimulation implementations.
Unsupported combinations fail instead of falling back to simulation or the
onboard bus. There is no real-stimulation build mode in this patch.

## Validation of this digipot revision

- Six new digipot tests, nine ADC-write/restoration tests, six ADC-read tests,
  and seven census tests compiled with GCC/G++ and passed: 28 host cases.
  New cases check exact zero-only instruction/data values, read-before-SD
  ordering, no read after SD, ambiguous write errors, dirty failed receive
  bytes, wrong readback values, final SD errors, and missing callbacks.
- Temporary host stubs compiled the actual bench_diagnostics.cpp in all FIVE
  supported selections with C++17 and -Wall -Wextra -Werror. Integration
  checks passed for LOW-only GPIO startup, unchanged prior selections, the
  exact 0x2C/100-kHz device and two write frames/direct read, census/baseline
  skips, setup/read/write/cleanup errors, first-error retention, and UI status.
- Stubs do not validate the ESP-IDF/BSP ABI, physical bus timing, actual SHDN
  voltage, wiper voltage, or output current. The preceding ADC write/restore
  revision passed the user's target build and powered test. THIS digipot
  revision has not yet been built/flashed or exercised on physical hardware
  in this workspace. ESP-IDF and CMake are absent here.
- SDK/component versions and the correction-component guard are retained.
  All selection flags are normalized/exported before project setup, and target
  compile definitions stay outside ESP-IDF early dependency expansion.

## Sources

- Analog Devices AD5241/AD5242 Rev. F: Table 3, Figures 4/5, Digital Interface,
  Readback RDAC Value, Shutdown Function, and AD5241 pin descriptions:
  https://www.analog.com/media/en/technical-documentation/data-sheets/ad5241_ad5242.pdf
- TI ADS122C04 Rev. B: sections 8.5.3.4, 8.5.3.6, 8.5.3.7 and 8.6.2.1:
  https://www.ti.com/lit/ds/symlink/ads122c04.pdf
- ESP-IDF 5.5.5 I2C master API, device/bus lifecycle and transfer semantics:
  https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32p4/api-reference/peripherals/i2c.html
- User-supplied PCB schematic and Neuromuscular_Firmware_Astra_Handoff(1).md.
- Waveshare physical header map and onboard I/O:
  https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-5
  https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-5/blob/main/docs/IO.md
