"""Build-only validation. Never invokes a serial, flash, reset or monitor action."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
PROFILES = {
    "simulation": ("firmware", "SIMULATION", "BARE_BOARD", False, False, False),
    "bare-board": ("firmware", "REAL_DIAGNOSTICS_NO_STIM", "BARE_BOARD", False, False, False),
    "pcb-census": ("firmware", "REAL_DIAGNOSTICS_NO_STIM", "PCB_JUMPERS", False, False, False),
    "adc-read": ("firmware", "REAL_DIAGNOSTICS_NO_STIM", "PCB_JUMPERS", True, False, False),
    "adc-restore": ("firmware", "REAL_DIAGNOSTICS_NO_STIM", "PCB_JUMPERS", True, True, False),
    "digipot-zero": ("firmware", "REAL_DIAGNOSTICS_NO_STIM", "PCB_JUMPERS", True, False, True),
    "bench-no-stim": ("bench", None, None, False, False, False),
    "verification": ("verification", None, None, False, False, False),
    "prototype-real": ("verification", None, None, False, False, False),
    "prototype-demo": ("verification", None, None, False, False, False),
}


def tool_environment(idf, tools):
    env = os.environ.copy()
    python_env = tools / "python/v5.5.5/venv"
    bins = [python_env / "Scripts", tools / "cmake/3.30.2/bin",
            tools / "ninja/1.12.1",
            tools / "riscv32-esp-elf/esp-14.2.0_20260121/riscv32-esp-elf/bin"]
    env["PATH"] = os.pathsep.join(map(str, bins)) + os.pathsep + env.get("PATH", "")
    env.update(IDF_PATH=str(idf), IDF_TOOLS_PATH=str(tools),
               IDF_PYTHON_ENV_PATH=str(python_env), IDF_CCACHE_ENABLE="0",
               ESP_IDF_VERSION="5.5", IDF_VERSION="5.5.5",
               ESP_ROM_ELF_DIR=str(tools / "esp-rom-elfs/20241011"),
               PYTHONUTF8="1", PYTHONIOENCODING="utf-8")
    # Component downloads/cache stay inside this new workspace. The installer
    # mirror is read-only input; no caches from either original project are used.
    env["IDF_COMPONENT_CACHE_PATH"] = str(ROOT / ".cache/components")
    env["IDF_COMPONENT_LOCAL_STORAGE_URL"] = tools.as_uri()
    return env


def verify_binary(build, app, env):
    commands = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    sources = [item["file"].replace("\\", "/") for item in commands]
    forbidden = {"pulse_generator.cpp", "shield_stimulator.cpp"}
    if app == "firmware":
        forbidden |= {"ads122c04.cpp", "ad5241.cpp", "shield_emg.cpp"}
    unexpected = [source for source in sources if Path(source).name in forbidden]
    if unexpected:
        raise RuntimeError(f"Forbidden source files in compile database: {unexpected}")
    description = json.loads((build / "project_description.json").read_text(encoding="utf-8"))
    components = description["build_components"]
    if "shield_stimulation" in components:
        raise RuntimeError("Stimulation component is in the build closure")
    if app == "firmware" and "shield_acquisition" in components:
        raise RuntimeError("Display mode unexpectedly includes acquisition")
    demo = app == "verification" and "NMT_PROTOTYPE_MODE:STRING=DEMO" in (build / "CMakeCache.txt").read_text()
    if demo and "shield_acquisition" in components:
        raise RuntimeError("DEMO unexpectedly includes physical acquisition")
    if demo and any(Path(s).name in ("ads122c04.cpp","ad5241.cpp","shield_emg.cpp") for s in sources):
        raise RuntimeError("DEMO compiled physical acquisition implementation")
    if app == "verification" and not demo and any(c in components for c in ("sim_device", "hal_mock", "correction", "calib", "shield_stimulation", "ui", "tof", "safety")):
        raise RuntimeError("Verification app unexpectedly includes simulated/clinical/stimulation components")
    elf = build / {"firmware":"nmt_firmware.elf", "bench":"nmt_bench.elf",
                   "verification":"nmt_verification.elf"}[app]
    nm = Path(env["IDF_TOOLS_PATH"]) / "riscv32-esp-elf/esp-14.2.0_20260121/riscv32-esp-elf/bin/riscv32-esp-elf-nm.exe"
    symbols = subprocess.run([str(nm), "-C", str(elf)], env=env,
                             stdin=subprocess.DEVNULL, capture_output=True, text=True, check=True)
    if any(name in symbols.stdout for name in ("shield::PulseGenerator::", "shield::ShieldStimulator::")):
        raise RuntimeError("Stimulation implementation symbol found in ELF")
    if demo and ("sim::SimDevice::" not in symbols.stdout or "shield::ShieldEmg::" in symbols.stdout):
        raise RuntimeError("DEMO simulation/physical symbol boundary failed")
    if app == "verification" and not demo and "sim::SimDevice::" in symbols.stdout:
        raise RuntimeError("Real prototype unexpectedly links simulated responses")
    return {"sources_checked": len(sources), "components": components,
            "elf": str(elf.relative_to(ROOT)), "stimulation_implementations_absent": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=PROFILES)
    parser.add_argument("--idf", type=Path, default=Path(os.environ.get(
        "IDF_PATH", r"C:\Users\u1432119\.espressif\v5.5.5\esp-idf")))
    parser.add_argument("--tools", type=Path, default=Path(os.environ.get(
        "IDF_TOOLS_PATH", r"C:\Espressif\tools")))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--emg-timing", action="store_true", help="Optional RAM timing instrumentation")
    parser.add_argument("--no-preview-chart", action="store_true", help="Timing comparison: keep GUI, skip waveform updates")
    parser.add_argument("--build-dir", type=Path,
                        help="Optional existing integrated build directory; modes must remain separate")
    args = parser.parse_args()
    app, mode, bus, registers, restore, zero = PROFILES[args.profile]
    if args.emg_timing and args.profile not in ("prototype-real", "bench-no-stim"):
        parser.error("Timing builds require prototype-real or bench-no-stim")
    if args.no_preview_chart and (not args.emg_timing or args.profile != "prototype-real"):
        parser.error("--no-preview-chart requires prototype-real --emg-timing")
    if args.emg_timing and not args.build_dir:
        parser.error("Timing builds require an explicit separate --build-dir")
    build = (ROOT / args.build_dir).resolve() if args.build_dir else ROOT / app / ("build-" + args.profile)
    if build.parent != ROOT / app or not build.name.startswith("build-"):
        parser.error("Build directory must be a build-* directory directly inside this integrated application")
    build.mkdir(exist_ok=True)
    sdkconfig = build / "sdkconfig"
    if app in ("firmware", "verification") and not sdkconfig.exists():
        shutil.copy2(ROOT / "firmware/sdkconfig", sdkconfig)
    env = tool_environment(args.idf, args.tools)
    python = args.tools / "python/v5.5.5/venv/Scripts/python.exe"
    # Direct CMake is the ESP-IDF build backend. It also avoids idf.py's
    # Windows asyncio named pipes, which this managed execution host denies.
    configure = [str(args.tools / "cmake/3.30.2/bin/cmake.exe"), "-G", "Ninja",
                 "-S", str(ROOT / app), "-B", str(build),
                 "-D", f"PYTHON={python.as_posix()}", "-D", "ESP_PLATFORM=1",
                 "-D", "CCACHE_ENABLE=0", "-D", "IDF_TARGET=esp32p4",
                 "-D", f"SDKCONFIG={sdkconfig.as_posix()}"]
    if mode:
        flags = dict(NMT_FIRMWARE_MODE=mode, NMT_DIAGNOSTIC_BUS=bus,
                     NMT_ADC_REGISTER_CHECK="ON" if registers else "OFF",
                     NMT_ADC_WRITE_RESTORE="ON" if restore else "OFF",
                     NMT_DIGIPOT_ZERO_CHECK="ON" if zero else "OFF")
    else:
        flags = {"NMT_BENCH_STIM": "OFF"}
        if app == "verification":
            flags["NMT_PROTOTYPE_MODE"] = "DEMO" if args.profile == "prototype-demo" else "REAL_NO_STIM"
            flags["NMT_PREVIEW_CHART"] = "OFF" if args.no_preview_chart else "ON"
    flags["NMT_EMG_TIMING"] = "ON" if args.emg_timing else "OFF"
    for key, value in flags.items():
        configure += ["-D", f"{key}={value}"]
    compile_command = [str(args.tools / "cmake/3.30.2/bin/cmake.exe"), "--build",
                       str(build), "--parallel", str(args.jobs)]
    suffix = ("-timing-chart-off" if args.no_preview_chart else "-timing") if args.emg_timing else ""
    log_path = ROOT / "validation" / (args.profile + suffix + ".log")
    report_path = log_path.with_suffix(".json")
    report = {"profile": args.profile, "flags": flags, "success": False,
              "commands": [configure, compile_command]}
    start = time.monotonic()
    try:
        with log_path.open("w", encoding="utf-8") as log:
            for command in (configure, compile_command):
                log.write(json.dumps(command) + "\n")
                log.flush()
                print(f"{args.profile}: {'configure' if command is configure else 'compile'}; log {log_path}", flush=True)
                process = subprocess.Popen(command, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                                           stdout=log, stderr=subprocess.STDOUT)
                try:
                    returncode = process.wait(timeout=3600)
                except subprocess.TimeoutExpired:
                    subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"],
                                   stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
                    raise RuntimeError(f"Build command timed out; see {log_path}")
                if returncode:
                    raise RuntimeError(f"Command exited {returncode}; see {log_path}")
        report["verification"] = verify_binary(build, app, env)
        report["success"] = True
    except Exception as error:
        report["error"] = str(error)
    report["elapsed_seconds"] = round(time.monotonic() - start, 2)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "commands"}), flush=True)
    return 0 if report["success"] else 1


if __name__ == "__main__":
    sys.exit(main())
