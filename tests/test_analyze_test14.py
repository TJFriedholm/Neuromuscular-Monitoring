"""Tests for tools/analyze_test14.py, the plan's Test 14 analysis.

Synthetic exports in the firmware's format: 5 s (5 windows) of a 100 Hz sine at the
measured 1952 SPS, optionally with seeded Gaussian noise at the measured
12 uV rms (CLAUDE.md, ADR-0014). Deterministic: fixed seeds.
"""
import importlib.util
import json
import math
import random
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "analyze_test14.py"
spec = importlib.util.spec_from_file_location("analyze_test14", TOOL)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

SPS = 1952.0
SOURCE_HZ = 100.0
NOISE_MV_RMS = 0.012


def export(amplitude_mv_pp, reference_mv_pp=1.0, noise_mv_rms=0.0, seed=14, state=2):
    """One Test 14 export as the firmware writes it, 5 complete windows."""
    rng = random.Random(seed)
    samples = []
    n = 0
    while True:
        us = round(n * 1e6 / SPS)
        if us >= 5_000_000:
            break
        mv = 0.5 * amplitude_mv_pp * math.sin(2 * math.pi * SOURCE_HZ * us / 1e6 + 0.3)
        mv += rng.gauss(0.0, noise_mv_rms) if noise_mv_rms else 0.0
        samples.append((n, us, float(f"{mv:.9g}")))
        n += 1
    lines = ["NMT_TEST14_BEGIN", "meta,schema,1", 'meta,firmware,"REAL_NO_STIM|test"',
             'meta,setup_ids,"GEN-1,SCOPE-1"', "meta,plan_sha256,plan", "meta,gain,47.5",
             f"meta,reference_mv_pp,{reference_mv_pp}", "meta,uncertainty_mv_pp,0.01",
             "meta,session_start_us,0", f"meta,raw_sample_count,{len(samples)}", "meta,windows,5",
             "meta,source_hz,100", f"meta,state,{state}", "meta,cleanup_ok,1",
             'meta,reason,"5 windows recorded"', "meta,formal_verification,NOT_ASSESSED",
             "sample_header,index,read_time_us,input_mv"]
    lines += [f"sample,{i},{us},{mv:.9g}" for i, us, mv in samples]
    lines.append("window_header,number,start_us,end_us,samples,rate_sps,p2p_mv,"
                 "signed_relative_error_pct_preview")
    for w in range(5):
        start, end = w * 1_000_000, (w + 1) * 1_000_000
        values = [mv for _, us, mv in samples if start <= us < end]
        p2p = max(values) - min(values)
        err = 100 * (p2p - reference_mv_pp) / reference_mv_pp
        lines.append(f"window,{w + 1},{start},{end},{len(values)},{len(values)},{p2p:.9g},{err:.9g}")
    lines.append("NMT_TEST14_END")
    return "\n".join(lines) + "\n"


class PlanAnalysis(unittest.TestCase):
    def test_noise_free_input_at_the_reference_passes(self):
        r = module.analyse(export(1.0))
        self.assertEqual("PASS", r["result"])
        self.assertEqual(5, len(r["window_error_pct"]))
        self.assertIn("reduced", r["sample_size"])
        # Sampling a 100 Hz sine at 1952 SPS can miss the true peak slightly,
        # always low, by well under 1 %.
        self.assertLess(abs(r["mean_error_pct"]), 1.0)

    def test_measured_noise_floor_fails_at_1_mvpp(self):
        # The expected outcome of the plan's raw peak-to-peak method at its
        # nominal 1 mVpp: noise adds to max - min and biases the error high.
        r = module.analyse(export(1.0, noise_mv_rms=NOISE_MV_RMS))
        self.assertEqual("FAIL", r["result"])
        self.assertGreater(r["mean_error_pct"], LIMIT_PCT := module.LIMIT_PCT)
        self.assertFalse(r["every_window_within_limit"])

    def test_same_noise_at_10_mvpp_passes(self):
        r = module.analyse(export(10.0, reference_mv_pp=10.0, noise_mv_rms=NOISE_MV_RMS))
        self.assertEqual("PASS", r["result"])
        self.assertLess(r["mean_error_pct"], 2.0)

    def test_gain_error_of_six_percent_fails(self):
        r = module.analyse(export(1.06))
        self.assertEqual("FAIL", r["result"])
        self.assertEqual(list(range(1, 6)), r["windows_outside_limit"])

    def test_interval_uses_k_10220_for_five_windows_and_sample_sd(self):
        r = module.analyse(export(1.0, noise_mv_rms=0.002, seed=3))
        e = r["window_error_pct"]
        mean = sum(e) / 5
        sd = math.sqrt(sum((x - mean) ** 2 for x in e) / 4)
        self.assertAlmostEqual(mean - 10.220 * sd, r["interval_lower_pct"], places=9)
        self.assertAlmostEqual(mean + 10.220 * sd, r["interval_upper_pct"], places=9)

    def test_failed_or_cancelled_recording_is_not_analysable(self):
        for state in (3, 4):
            with self.subTest(state=state), self.assertRaises(module.NotAnalysable):
                module.analyse(export(1.0, state=state))

    def test_integrity_failure_is_not_analysable(self):
        text = export(1.0).replace("sample,5,", "sample,6,", 1)
        with self.assertRaises(module.NotAnalysable):
            module.analyse(text)


class CommandLine(unittest.TestCase):
    def run_tool(self, text, *extra):
        with tempfile.TemporaryDirectory() as d:
            capture = Path(d) / "capture.txt"
            capture.write_text(text)
            out = Path(d) / "result"
            p = subprocess.run([sys.executable, "-I", str(TOOL), str(capture), "--out", str(out), *extra],
                               capture_output=True, text=True)
            files = {f.name: f.read_text() for f in out.iterdir()} if out.exists() else {}
            return p, files

    def test_exit_status_and_saved_results(self):
        p, files = self.run_tool(export(1.0))
        self.assertEqual(0, p.returncode, p.stderr)
        self.assertIn("RESULT: PASS", p.stdout)
        self.assertEqual("PASS", json.loads(files["results.json"])["result"])
        self.assertEqual(p.stdout, files["report.txt"])

        p, files = self.run_tool(export(1.0, noise_mv_rms=NOISE_MV_RMS))
        self.assertEqual(1, p.returncode)
        self.assertIn("RESULT: FAIL", p.stdout)

        p, files = self.run_tool(export(1.0, state=3))
        self.assertEqual(2, p.returncode)
        self.assertIn("NOT ANALYSABLE", p.stderr)
        self.assertEqual({}, files)


if __name__ == "__main__":
    unittest.main(verbosity=2)
