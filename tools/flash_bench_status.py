"""Task-specific COM5 app-only flash, startup capture, and one status command.

Default is offline identity verification. --execute additionally requires the
exact previously verified application SHA-256. No other REPL command is sent.
"""
import argparse
from contextlib import redirect_stderr, redirect_stdout
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import time
import traceback

import esptool
from esptool.bin_image import LoadFirmwareImage
from esptool.targets.esp32p4 import ESP32P4ROM
import serial

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "bench/build-bench-no-stim"
IDF = Path(r"C:\Users\u1432119\.espressif\v5.5.5\esp-idf")
TOOLS = Path(r"C:\Espressif\tools")
APP = BUILD / "nmt_bench.bin"
PORT = "COM5"
OFFSET = 0x10000
BANNER = b"NMT shield bench firmware: NO-STIM BUILD (output disabled)"
ANSI = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def offline_identity():
    version = (IDF / "tools/cmake/version.cmake").read_text()
    for part, expected in (("MAJOR", 5), ("MINOR", 5), ("PATCH", 5)):
        require(re.search(rf"set\(IDF_VERSION_{part}\s+{expected}\)", version), "Wrong ESP-IDF version")
    require(esptool.__version__ == "4.14.0", "Unexpected IDF esptool version")
    cache = (BUILD / "CMakeCache.txt").read_text()
    require("NMT_BENCH_STIM:BOOL=OFF" in cache, "NO-STIM cache identity missing")
    require(f"CMAKE_HOME_DIRECTORY:INTERNAL={ (ROOT / 'bench').as_posix()}" in cache,
            "Build comes from another project")
    desc = json.loads((BUILD / "project_description.json").read_text())
    require(desc["project_name"] == "nmt_bench", "Wrong project")
    require(Path(desc["idf_path"]) == IDF, "Wrong SDK source path")
    require(Path(desc["build_dir"]) == BUILD, "Wrong build directory")
    require(Path(desc["config_file"]) == BUILD / "sdkconfig", "Wrong SDK configuration")
    require("shield_stimulation" not in desc["build_components"], "Stimulating component included")
    commands = json.loads((BUILD / "compile_commands.json").read_text())
    require(not any(Path(c["file"]).name in ("pulse_generator.cpp", "shield_stimulator.cpp")
                    for c in commands), "Stimulating source compiled")
    main = [c for c in commands if Path(c["file"]) == ROOT / "bench/main/bench_main.cpp"]
    require(len(main) == 1 and "-DNMT_BENCH_STIM=0" in main[0]["command"]
            and "-DNMT_BENCH_STIM=1" not in main[0]["command"], "Main compiled mode is uncertain")
    nm = TOOLS / "riscv32-esp-elf/esp-14.2.0_20260121/riscv32-esp-elf/bin/riscv32-esp-elf-nm.exe"
    symbols = subprocess.run([str(nm), "-C", str(BUILD / "nmt_bench.elf")],
                             capture_output=True, text=True, check=True, stdin=subprocess.DEVNULL).stdout
    require(not any(s in symbols for s in ("shield::PulseGenerator::", "shield::ShieldStimulator::",
                                           "cmd_pulse(", "cmd_train(", "cmd_imp(")),
            "Stimulating implementation or command linked")
    require("cmd_status(" in symbols, "Expected status command not linked")
    data = APP.read_bytes()
    elf_sha = hashlib.sha256((BUILD / "nmt_bench.elf").read_bytes()).hexdigest()
    require(struct.unpack_from("<I", data, 32)[0] == 0xABCD5432, "Missing app descriptor")
    require(data[80:112].split(b"\0")[0] == b"nmt_bench", "Binary project mismatch")
    require(data[144:176].split(b"\0")[0] == b"v5.5.5", "Binary SDK mismatch")
    require(data[176:208].hex() == elf_sha, "Binary does not match the audited ELF")
    require(BANNER in data and b"NMT shield bench firmware: STIMULATING BUILD" not in data,
            "Binary NO-STIM banner missing or conflicting")
    image = LoadFirmwareImage("esp32p4", str(APP))
    image.verify()
    require(image.chip_id == ESP32P4ROM.IMAGE_CHIP_ID and image.min_rev_full == 300,
            "Image chip/revision configuration mismatch")
    flash = json.loads((BUILD / "flasher_args.json").read_text())
    require(flash["app"]["offset"] == "0x10000" and flash["app"]["file"] == "nmt_bench.bin",
            "App-only flash mapping uncertain")
    require(len(data) % 4 == 0, "Unexpected image alignment")
    return {"project": "nmt_bench", "build": str(BUILD), "application": str(APP),
            "idf": "v5.5.5", "esptool": esptool.__version__, "NMT_BENCH_STIM": "OFF",
            "compiled_define": "NMT_BENCH_STIM=0", "app_offset": hex(OFFSET),
            "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
            "elf_sha256": elf_sha, "stimulation_implementations_absent": True}


class Tee:
    def __init__(self, file, console):
        self.file, self.console = file, console

    def write(self, value):
        self.file.write(value)
        self.console.write(value)
        self.flush()

    def flush(self):
        self.file.flush()
        self.console.flush()


def capture_until(link, raw, deadline, complete):
    received = bytearray()
    while time.monotonic() < deadline:
        chunk = link.read(max(1, min(link.in_waiting, 4096)))
        if chunk:
            received.extend(chunk)
            raw.write(chunk)
            raw.flush()
            if any(bad in received for bad in (b"STIMULATING BUILD", b"bench stopped",
                                               b"Guru Meditation", b"Rebooting...")):
                raise RuntimeError("Unexpected runtime mode or startup failure; no further command sent")
            if complete(bytes(received)):
                return bytes(received)
    raise RuntimeError("Timed out waiting for unambiguous startup/status; no further command sent")


def execute(identity, folder):
    link = serial.Serial(port=None, baudrate=115200, timeout=0.1, write_timeout=5)
    link.dtr = False
    link.rts = False
    link.port = PORT
    report = {"identity": identity, "port": PORT, "firmware_commands_sent": [],
              "flash_written": False, "success": False, "port_released": False}
    startup, response = b"", b""
    with (folder / "transcript.log").open("w", encoding="utf-8") as log, \
            (folder / "serial.raw").open("wb") as raw, \
            redirect_stdout(Tee(log, sys.stdout)), redirect_stderr(Tee(log, sys.stderr)):
        try:
            print(json.dumps(identity, indent=2), flush=True)
            print("Opening only COM5; PCB DC disconnected per user. Application-only write authorized.")
            link.open()
            esp = esptool.detect_chip(port=link, baud=115200, connect_attempts=3)
            require(esp.CHIP_NAME == "ESP32-P4", "Unexpected chip on COM5")
            require(esp.get_major_chip_version() >= 3, "Unexpected P4 revision")
            report["chip"] = esp.get_chip_description()
            print("Detected:", report["chip"])
            esp = esp.run_stub()
            # Match the installed esptool CLI's SPI-flash startup sequence.
            # These reset the flash interface, not its stored contents.
            esp.run_spiflash_command(0x66)
            esp.run_spiflash_command(0x99)
            time.sleep(0.001)
            report["detected_flash_size"] = esptool.detect_flash_size(esp, args=None)
            report["flash_id"] = hex(esp.flash_id())
            print("Flash identification:", report["flash_id"], report["detected_flash_size"], flush=True)
            require(report["detected_flash_size"] == "32MB", "Unexpected board flash size")
            esp.flash_set_parameters(32 * 1024 * 1024)
            # Read the resident bootloader/table region; never write it.
            prefix = esp.read_flash(0x2000, 0x7000)
            spec = importlib.util.spec_from_file_location("nmt_partition_parser", IDF / "components/partition_table/gen_esp32part.py")
            parser = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(parser)
            parser.offset_part_table = 0x8000
            table = parser.PartitionTable.from_binary(prefix[0x6000:0x7000])
            table.verify()
            apps = [p for p in table if p.type == 0]
            require(len(apps) == 1 and apps[0].subtype == 0 and apps[0].offset == OFFSET,
                    "Resident app partition identity/boot selection uncertain; stopping before write")
            require(apps[0].size >= ((identity["bytes"] + 4095) // 4096) * 4096,
                    "Resident application partition too small")
            require(not apps[0].encrypted, "Unexpected encrypted application partition")
            (folder / "resident-partitions.csv").write_text(table.to_csv(), encoding="utf-8")
            report["resident_partitions"] = table.to_csv()
            report["bootloader_partition_sha256_before"] = hashlib.sha256(prefix).hexdigest()
            require(hashlib.sha256(APP.read_bytes()).hexdigest() == identity["sha256"],
                    "Image changed after verification; stopping")
            # Use the installed esptool write_flash operation on this already
            # connected stub; keep COM5 open for startup capture after reset.
            # Security and image compatibility checks remain enabled.
            report["esptool_write"] = {"address": "0x10000", "file": str(APP),
                                        "erase_all": False, "force": False,
                                        "flash_mode": "keep", "flash_size": "keep", "flash_freq": "keep"}
            print("Application-only esptool write:", json.dumps(report["esptool_write"]), flush=True)
            with APP.open("rb") as app_file:
                options = argparse.Namespace(addr_filename=[(OFFSET, app_file)], compress=True,
                    no_compress=False, no_stub=False, encrypt=False, encrypt_files=None,
                    erase_all=False, force=False, ignore_flash_encryption_efuse_setting=False,
                    flash_size="keep", flash_mode="keep", flash_freq="keep", spi_connection=None)
                esptool.write_flash(esp, options)
            report["flash_written"] = True
            require(esp.flash_md5sum(OFFSET, identity["bytes"]).lower() == hashlib.md5(APP.read_bytes()).hexdigest(),
                    "Application readback digest mismatch")
            after = esp.read_flash(0x2000, 0x7000)
            require(after == prefix, "Bootloader/table region changed unexpectedly")
            report["bootloader_partition_unchanged"] = True
            print("Application verified; resident bootloader and partition bytes unchanged.")
            link.baudrate = 115200
            link.timeout = 0.1
            link.reset_input_buffer()
            link.dtr = False
            esp.hard_reset()
            startup = capture_until(link, raw, time.monotonic() + 30,
                                    lambda data: BANNER in data and b"bench>" in data)
            text = ANSI.sub("", startup.decode("utf-8", errors="replace"))
            print("STARTUP:\n" + text, flush=True)
            hashes = re.findall(r"ELF file SHA256:\s*([0-9a-fA-F]{8,64})", text)
            require(hashes and all(identity["elf_sha256"].startswith(h.lower()) for h in hashes),
                    "Runtime ELF identity not confirmed; status withheld")
            require(re.search(r"Project name:\s+nmt_bench", text) and
                    re.search(r"ESP-IDF:\s+v5\.5\.5", text), "Runtime project/SDK uncertain; status withheld")
            report["no_stim_banner_confirmed"] = True
            print("TX only firmware command: status\\r", flush=True)
            link.write(b"status\r")
            link.flush()
            report["firmware_commands_sent"].append("status")
            response = capture_until(link, raw, time.monotonic() + 15,
                lambda data: b"mode: NO-STIM bench build." in data and b"EMG: stopped" in data
                and b"ADC: not reset yet" in data and b"bench>" in data)
            require(b"no pulse generator linked." in response, "Status mode confirmation missing")
            report["status_confirmed"] = True
            report["success"] = True
            print("STATUS RESPONSE:\n" + ANSI.sub("", response.decode("utf-8", errors="replace")), flush=True)
        except BaseException as error:
            report["error"] = str(error)
            traceback.print_exc()
        finally:
            link.close()
            report["port_released"] = not link.is_open
            print("COM5 closed:", report["port_released"], flush=True)
    raw_text = (folder / "serial.raw").read_bytes().decode("utf-8", errors="replace")
    (folder / "startup-status.log").write_text(ANSI.sub("", raw_text), encoding="utf-8")
    (folder / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("Saved capture:", folder, flush=True)
    return 0 if report["success"] and report["port_released"] else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--execute", action="store_true")
    ap.add_argument("--expected-sha256")
    args = ap.parse_args()
    identity = offline_identity()  # Does not open any serial port.
    print(json.dumps(identity, indent=2), flush=True)
    if not args.execute:
        print("Offline verification complete; no serial port opened.")
        return 0
    require(args.expected_sha256 == identity["sha256"], "Explicit verified SHA-256 required")
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    folder = ROOT / "validation/hardware" / ("bench-no-stim-com5-" + stamp)
    folder.mkdir(parents=True, exist_ok=False)
    return execute(identity, folder)


if __name__ == "__main__":
    raise SystemExit(main())
