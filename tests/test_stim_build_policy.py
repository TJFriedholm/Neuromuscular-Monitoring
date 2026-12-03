"""Fail-before-SDK checks for the existing explicit stimulation boundary."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CMAKE=os.environ.get('NMT_TEST_CMAKE', r'C:\Espressif\tools\cmake\3.30.2\bin\cmake.exe')


class StimBoundary(unittest.TestCase):
    def rejected(self,flags,text):
        with tempfile.TemporaryDirectory(dir=ROOT/'validation') as folder:
            p=subprocess.run([CMAKE,'-S',str(ROOT/'bench'),'-B',folder,'-G','Ninja',*flags],
                             capture_output=True,text=True,stdin=subprocess.DEVNULL,timeout=30)
            self.assertNotEqual(0,p.returncode);self.assertIn(text,p.stdout+p.stderr)

    def test_opt_in_cannot_contaminate_another_build_directory(self):
        self.rejected(['-DNMT_BENCH_STIM=ON'],'must be built in bench/build-stim')

    def test_timing_comparison_cannot_become_stimulating(self):
        self.rejected(['-DNMT_BENCH_STIM=ON','-DNMT_EMG_TIMING=ON'],'Timing comparison is NO-STIM only')

    def test_physical_component_refuses_nonstim_application(self):
        with tempfile.TemporaryDirectory(dir=ROOT/'validation') as folder:
            script=Path(folder)/'reject.cmake'
            script.write_text('set(CMAKE_BUILD_EARLY_EXPANSION FALSE)\n'
                              'set(ENV{NMT_CMAKE_ALLOW_STIMULATION} "OFF")\n'
                              f'include("{(ROOT/"components/shield_stimulation/CMakeLists.txt").as_posix()}")\n')
            p=subprocess.run([CMAKE,'-P',str(script)],capture_output=True,text=True,
                             stdin=subprocess.DEVNULL,timeout=30)
            self.assertNotEqual(0,p.returncode)
            self.assertIn('shield_stimulation is forbidden',p.stdout+p.stderr)


if __name__=='__main__':unittest.main()
