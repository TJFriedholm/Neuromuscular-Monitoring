"""Exercise runner selection, subprocess failures and retained history offline."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location('validate_host', Path(__file__).resolve().parents[1]/'tools/validate_host.py')
runner = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(runner)


class RunnerSelection(unittest.TestCase):
    def run_case(self, selected, codes, history):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root/'validation').mkdir()
            path = root/'validation/host-results.json'
            path.write_text(json.dumps(history))
            arguments = ['validate_host.py']
            for name in selected:
                arguments.extend(['--suite', name])
            results = [subprocess.CompletedProcess([], code) for code in codes]
            with patch.object(runner, 'ROOT', root), patch.object(sys, 'argv', arguments), \
                    patch.object(runner.subprocess, 'run', side_effect=results) as execute:
                status = runner.main()
            return status, json.loads(path.read_text()), execute.call_count

    def test_selected_pass_ignores_but_retains_failed_simulator_history(self):
        status, reports, calls = self.run_case(['integrated'], [0,0,0],
            [{'suite':'desktop-simulator','success':False}])
        self.assertEqual(0,status)
        self.assertEqual(3,calls)
        self.assertFalse(reports[0]['success'])
        self.assertTrue(reports[1]['success'])

    def test_each_selected_stage_failure_fails_and_stops(self):
        for stage in range(3):
            with self.subTest(stage=stage):
                status, reports, calls = self.run_case(['integrated'], [0]*stage+[7],
                    [{'suite':'integrated','success':True}])
                self.assertEqual(1,status)
                self.assertEqual(stage+1,calls)
                self.assertEqual([0]*stage+[7],reports[0]['stages'])
                self.assertFalse(reports[0]['success'])

    def test_explicit_simulator_failure_is_not_ignored(self):
        status, _, calls = self.run_case(['integrated','desktop-simulator'], [0,0,0,1], [])
        self.assertEqual(1,status)
        self.assertEqual(4,calls)

    def test_default_run_includes_simulator_failure(self):
        status, _, calls = self.run_case([], [0]*9+[1], [])
        self.assertEqual(1,status)
        self.assertEqual(10,calls)


if __name__ == '__main__':
    unittest.main(verbosity=2)
