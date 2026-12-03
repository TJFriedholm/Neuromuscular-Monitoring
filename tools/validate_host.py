"""Run both source projects' host suites and the merged suite in new build dirs."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cmake", default=r"C:\Espressif\tools\cmake\3.30.2\bin\cmake.exe")
    parser.add_argument("--ninja", default=r"C:\Espressif\tools\ninja\1.12.1\ninja.exe")
    parser.add_argument("--cc")
    parser.add_argument("--cxx")
    parser.add_argument("--suite", action="append", choices=("tyler", "older", "integrated", "desktop-simulator"))
    args = parser.parse_args()
    portable = ROOT / ".cache/toolchains/w64devkit/bin"
    if not args.cc and not args.cxx and (portable / "gcc.exe").is_file() and (portable / "g++.exe").is_file():
        args.cc = str(portable / "gcc.exe")
        args.cxx = str(portable / "g++.exe")
    sources = {
        "tyler": ROOT.parent / "Tyler-latest/Neuromuscular-Monitoring-main/tests",
        "older": ROOT.parent / "Neuromuscular-Monitoring-main/tests",
        "integrated": ROOT / "tests",
        "desktop-simulator": ROOT / "sim",
    }
    reports = []
    env = os.environ.copy()
    tool_dirs = [str(Path(tool).resolve().parent) for tool in (args.cc, args.cxx, args.cmake, args.ninja) if tool]
    env["PATH"] = os.pathsep.join(tool_dirs) + os.pathsep + env.get("PATH", "")
    for name, source in sources.items():
        if args.suite and name not in args.suite:
            continue
        build = ROOT / "validation" / ("build-host-" + name)
        configure = [args.cmake, "-S", str(source), "-B", str(build), "-G", "Ninja",
                     f"-DCMAKE_MAKE_PROGRAM={Path(args.ninja).as_posix()}"]
        if args.cc:
            configure += [f"-DCMAKE_C_COMPILER={args.cc}"]
        if args.cxx:
            configure += [f"-DCMAKE_CXX_COMPILER={args.cxx}"]
        commands = [configure, [args.cmake, "--build", str(build)],
                    [str(Path(args.cmake).with_name("ctest.exe" if os.name == "nt" else "ctest")),
                     "--test-dir", str(build), "--output-on-failure", "--verbose"]]
        if name == "desktop-simulator":
            commands = commands[:2]
        report = {"suite": name, "commands": commands, "success": False, "stages": []}
        log_path = ROOT / "validation" / ("host-" + name + ".log")
        with log_path.open("w", encoding="utf-8") as log:
            for command in commands:
                log.write(json.dumps(command) + "\n")
                log.flush()
                result = subprocess.run(command, env=env, stdin=subprocess.DEVNULL, stdout=log,
                                        stderr=subprocess.STDOUT, timeout=180)
                report["stages"].append(result.returncode)
                if result.returncode:
                    break
            else:
                report["success"] = True
        report["log"] = str(log_path.relative_to(ROOT))
        reports.append(report)
        print(f"{name}: {'PASS' if report['success'] else 'UNVERIFIED; see ' + str(log_path)}", flush=True)
    report_path = ROOT / "validation/host-results.json"
    # Historical reports are retained for reference, not part of this run's
    # result. An explicitly selected simulator still participates normally.
    selected_success = all(report["success"] for report in reports)
    if args.suite and report_path.exists():
        previous = json.loads(report_path.read_text(encoding="utf-8"))
        reports = [report for report in previous if report["suite"] not in args.suite] + reports
    report_path.write_text(json.dumps(reports, indent=2) + "\n", encoding="utf-8")
    return 0 if selected_success else 1


if __name__ == "__main__":
    sys.exit(main())
