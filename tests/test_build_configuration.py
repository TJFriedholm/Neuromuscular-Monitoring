"""Build policy tests that need CMake, but no C/C++ compiler or hardware."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CMAKE = os.environ.get("NMT_TEST_CMAKE", r"C:\Espressif\tools\cmake\3.30.2\bin\cmake.exe")
NINJA = os.environ.get("NMT_TEST_NINJA", r"C:\Espressif\tools\ninja\1.12.1\ninja.exe")
GENERATOR = ["-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={Path(NINJA).as_posix()}"]


class BuildPolicy(unittest.TestCase):
    def test_prototype_rejects_unknown_or_switched_mode(self):
        for flags,expected in [(["-DNMT_PROTOTYPE_MODE=UNKNOWN"],"Unsupported NMT_PROTOTYPE_MODE"),
                               (["-DNMT_PROTOTYPE_MODE=DEMO","-DNMT_CONFIGURED_PROTOTYPE_MODE=REAL_NO_STIM"],"Use separate fresh build directories")]:
            with tempfile.TemporaryDirectory(dir=ROOT/"validation") as folder:
                p=subprocess.run([CMAKE,"-S",str(ROOT/"verification"),"-B",folder,*GENERATOR,*flags],capture_output=True,text=True,timeout=30)
                self.assertNotEqual(0,p.returncode);self.assertIn(expected,p.stdout+p.stderr)

    def test_prototype_early_discovery_uses_validated_mode(self):
        for mode,yes,no in [("DEMO","sim_device","shield_acquisition"),("REAL_NO_STIM","shield_acquisition","sim_device")]:
            with self.subTest(mode=mode),tempfile.TemporaryDirectory(dir=ROOT/"validation") as folder:
                f=Path(folder);script=f/"probe.cmake";output=f/"requirements.txt"
                script.write_text(f'''cmake_minimum_required(VERSION 3.16)
set(CMAKE_BUILD_EARLY_EXPANSION TRUE)
set(ENV{{NMT_CMAKE_PROTOTYPE_MODE}} "{mode}")
function(idf_component_register)
  cmake_parse_arguments(C "" "" "SRCS;REQUIRES" ${{ARGV}})
  file(WRITE "{output.as_posix()}" "${{C_REQUIRES}}")
endfunction()
include("{(ROOT/'verification/main/CMakeLists.txt').as_posix()}")
''',encoding="utf8")
                p=subprocess.run([CMAKE,"-P",str(script)],capture_output=True,text=True,timeout=30)
                self.assertEqual(0,p.returncode,p.stdout+p.stderr);requirements=output.read_text().split(';');self.assertIn(yes,requirements);self.assertNotIn(no,requirements)

    def test_verification_application_rejects_stimulation(self):
        for flag in ("NMT_BENCH_STIM", "NMT_VERIFICATION_STIM"):
            with self.subTest(flag=flag), tempfile.TemporaryDirectory(dir=ROOT / "validation") as build:
                result = subprocess.run([CMAKE,"-S",str(ROOT/"verification"),"-B",build,
                                         *GENERATOR,f"-D{flag}=ON"],
                                        stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=30)
                self.assertNotEqual(0,result.returncode)
                self.assertIn("NO-STIM only",result.stdout+result.stderr)

    def reject_display_config(self, flags, expected):
        with tempfile.TemporaryDirectory(dir=ROOT / "validation") as build:
            result = subprocess.run([CMAKE, "-S", str(ROOT / "firmware"), "-B", build,
                                     *GENERATOR, *[f"-D{key}={value}" for key, value in flags.items()]],
                                    stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)
            self.assertNotEqual(0, result.returncode)
            self.assertIn(expected, result.stdout + result.stderr)

    def test_invalid_mode(self):
        self.reject_display_config({"NMT_FIRMWARE_MODE": "UNKNOWN"}, "Unsupported NMT_FIRMWARE_MODE")

    def test_device_stim_is_refused_outside_its_build_directory(self):
        # ADR-0024: the stimulating mode only in firmware/build-device.
        self.reject_display_config({"NMT_FIRMWARE_MODE": "DEVICE_STIM"},
                                   "must be built in firmware/build-device")

    def test_invalid_bus(self):
        self.reject_display_config({"NMT_DIAGNOSTIC_BUS": "SHARED"}, "Unsupported NMT_DIAGNOSTIC_BUS")

    def test_adc_commands_require_diagnostics_on_shield_bus(self):
        for mode, bus in (("SIMULATION", "PCB_JUMPERS"), ("REAL_DIAGNOSTICS_NO_STIM", "BARE_BOARD")):
            with self.subTest(mode=mode, bus=bus):
                self.reject_display_config(dict(NMT_FIRMWARE_MODE=mode, NMT_DIAGNOSTIC_BUS=bus,
                                                NMT_ADC_REGISTER_CHECK="ON"),
                                           "ADC register check requires")

    def test_restore_requires_register_check(self):
        self.reject_display_config({"NMT_ADC_WRITE_RESTORE": "ON"}, "ADC write/restore requires")

    def test_zero_requires_registers_and_excludes_restore(self):
        self.reject_display_config({"NMT_DIGIPOT_ZERO_CHECK": "ON"}, "Digipot zero check requires")
        self.reject_display_config(dict(NMT_FIRMWARE_MODE="REAL_DIAGNOSTICS_NO_STIM",
                                        NMT_DIAGNOSTIC_BUS="PCB_JUMPERS", NMT_ADC_REGISTER_CHECK="ON",
                                        NMT_ADC_WRITE_RESTORE="ON", NMT_DIGIPOT_ZERO_CHECK="ON"),
                                   "Digipot zero check requires")

    def test_build_directory_cannot_change_mode(self):
        self.reject_display_config(dict(NMT_FIRMWARE_MODE="SIMULATION",
                                        NMT_CONFIGURED_FIRMWARE_MODE="REAL_DIAGNOSTICS_NO_STIM"),
                                   "Use separate fresh build directories")

    def check_dependency_closure(self, component, source, expected):
        with tempfile.TemporaryDirectory(dir=ROOT / "validation") as folder:
            fixture = Path(folder)
            (fixture / source).write_text("// fixture\n", encoding="utf-8")
            (fixture / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.16)
project(policy_fixture NONE)
add_library(mock_library INTERFACE)
set_property(TARGET mock_library PROPERTY SOURCES "${{CMAKE_CURRENT_LIST_DIR}}/{source}")
function(idf_build_get_property variable property)
    set(${{variable}} "{component}" PARENT_SCOPE)
endfunction()
function(idf_component_get_property variable component property)
    set(${{variable}} mock_library PARENT_SCOPE)
endfunction()
include("{(ROOT / 'cmake/nmt_build_guards.cmake').as_posix()}")
nmt_assert_no_stimulation()
''', encoding="utf-8")
            result = subprocess.run([CMAKE, "-S", folder, "-B", str(fixture / "build"), *GENERATOR],
                                    stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)
            output = result.stdout + result.stderr
            if expected:
                self.assertNotEqual(0, result.returncode)
                self.assertIn(expected, output)
            else:
                self.assertEqual(0, result.returncode, output)

    def test_acquisition_only_closure_is_allowed(self):
        self.check_dependency_closure("shield_acquisition", "shield_emg.cpp", None)

    def test_stimulation_component_is_rejected(self):
        self.check_dependency_closure("shield_stimulation", "other.cpp", "includes shield_stimulation")

    def test_pulse_sources_cannot_hide_in_another_component(self):
        for source in ("pulse_generator.cpp", "shield_stimulator.cpp"):
            with self.subTest(source=source):
                self.check_dependency_closure("unexpected_component", source, "No-stimulation build includes")


if __name__ == "__main__":
    unittest.main(verbosity=2)
