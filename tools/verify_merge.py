"""Audit untouched originals and preserved driver/configuration bytes."""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
snapshots = json.loads((ROOT / "validation/source-manifest.json").read_text(encoding="utf-8"))
origins = {"tyler": ROOT.parent / "Tyler-latest/Neuromuscular-Monitoring-main",
           "older": ROOT.parent / "Neuromuscular-Monitoring-main"}
errors = []
for name, files in snapshots.items():
    for relative, expected in files.items():
        path = origins[name] / relative
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            errors.append(f"Original changed: {name}/{relative}")
intentional_changes = {".gitignore", "CLAUDE.md", "components/shield/CMakeLists.txt",
                       "firmware/CMakeLists.txt", "firmware/main/CMakeLists.txt",
                       "firmware/main/main.cpp", "bench/CMakeLists.txt",
                       "bench/main/CMakeLists.txt", "bench/main/bench_main.cpp",
                       "tests/CMakeLists.txt",
                       # Authorized prototype hardening after initial merge.
                       "components/shield/src/shield_emg.cpp",
                       "components/shield/include/shield/shield_emg.hpp",
                       # Authorized shared presentation extraction/restyle.
                       "components/ui/CMakeLists.txt",
                       "components/ui/include/ui/monitor_model.hpp",
                       "components/ui/include/ui/fonts.hpp",
                       "components/ui/src/widgets.hpp",
                       "components/ui/src/widgets.cpp",
                       "components/ui/src/page_entry.cpp"}
# Apart from authorized EMG changes above, this includes the drivers,
# HAL/mock/safety updates, the correction guard,
# measured gain, pulse fixes, existing tests, simulator and configuration files.
preserved = sorted(set(snapshots["tyler"]) - intentional_changes)
for relative in preserved:
    if hashlib.sha256((ROOT / relative).read_bytes()).hexdigest() != snapshots["tyler"][relative]:
        errors.append(f"Tyler source/config changed: {relative}")
if hashlib.sha256((ROOT / "firmware/sdkconfig").read_bytes()).hexdigest() != snapshots["older"]["firmware/sdkconfig"]:
    errors.append("Older working sdkconfig changed")
for relative in snapshots["older"]:
    if relative.startswith("components/nmt_bench_diag/") or relative in (
            "tests/test_bench_diag.cpp", "tests/test_adc_registers.cpp", "tests/test_adc_write_restore.cpp",
            "tests/test_digipot_zero.cpp"):
        if hashlib.sha256((ROOT / relative).read_bytes()).hexdigest() != snapshots["older"][relative]:
            errors.append(f"Diagnostic policy/test changed: {relative}")
report = {"original_files_checked": sum(map(len, snapshots.values())),
          "preserved_tyler_files": len(preserved), "errors": errors, "success": not errors}
(ROOT / "validation/merge-audit.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
print(json.dumps(report))
raise SystemExit(1 if errors else 0)
