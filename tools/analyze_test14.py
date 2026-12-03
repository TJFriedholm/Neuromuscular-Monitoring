"""Verification Plan Rev 3, Test 14 (EMG amplitude accuracy): the plan's analysis.

Offline only: reads a captured Test 14 export (the logger's saved capture, or any
text file holding exactly one NMT_TEST14_BEGIN..END export). The export is first
checked by tools/extract_test14.py (contiguous samples, windows recomputed from
raw data, clean cleanup); anything it rejects is not analysed.

Method, as written in the plan (Section 6 step list and Table 2), except for
the sample size:
  - REDUCED SAMPLE SIZE: 5 non-overlapping one-second acquisitions instead of
    the plan's 30, because of a lack of time (docs/VERIFICATION_SAMPLE_SIZE.md);
  - for each, the device's input-referred peak-to-peak amplitude, max - min of
    the window's samples;
  - percentage error e_i = 100 * (p2p_i - reference) / reference;
  - mean e, sample standard deviation s_e (n - 1), interval e +/- k s_e, with
    k = 10.220: the exact two-sided tolerance factor for n = 5, 99 % coverage,
    99 % confidence (the plan's 3.743 is the same factor for n = 30);
  - PASS only if every e_i AND the whole interval lie within -5 % .. +5 %.

No noise correction, filtering or curve fit is applied: raw peak-to-peak is the
plan's method. At low input amplitude the noise floor adds to peak-to-peak and
biases e upward; that is a property of the method and is reported, not removed.

The plan's caveat "provided the statistical assumptions are justified" is not
tested here (no normality test); the report says so.

Exit status: 0 PASS, 1 FAIL, 2 not analysable (invalid or incomplete export).
"""
import argparse
import hashlib
import importlib.util
import json
import math
import statistics
import sys
from pathlib import Path

# Reduced sample size (docs/VERIFICATION_SAMPLE_SIZE.md). The plan's Table 2
# gives n = 30 and k = 3.743; k below is the same tolerance factor (99 % coverage,
# 99 % confidence, two-sided) recomputed for n = 5.
WINDOWS = 5
K = 10.220
LIMIT_PCT = 5.0     # Table 1, Test 14: within +/-5 % of the known input

_spec = importlib.util.spec_from_file_location(
    "extract_test14", Path(__file__).resolve().with_name("extract_test14.py"))
_extract = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_extract)


class NotAnalysable(Exception):
    pass


def analyse(text):
    """Returns a dict with every value the report needs. Raises NotAnalysable."""
    try:
        meta, _samples, windows, _preview = _extract.extract(text)
    except ValueError as e:
        raise NotAnalysable(f"export rejected by the integrity check: {e}") from e
    if meta["state"] != "2":
        names = {"3": "Failed", "4": "Cancelled"}
        raise NotAnalysable(
            f"recording state is {names.get(meta['state'], meta['state'])}, not Complete"
            f" (reason: {meta.get('reason', 'not recorded')}); rerun the acquisition")
    if len(windows) != WINDOWS:
        raise NotAnalysable(f"{len(windows)} windows, the reduced sample size is {WINDOWS}")

    reference = float(meta["reference_mv_pp"])
    uncertainty = float(meta["uncertainty_mv_pp"])
    # extract() has already checked that each window's p2p equals max - min of
    # its raw samples; recompute the error here from p2p so the analysis does
    # not depend on the firmware's preview arithmetic.
    p2p = [float(w[5]) for w in windows]
    errors = [100.0 * (v - reference) / reference for v in p2p]
    rates = [float(w[4]) for w in windows]

    mean = statistics.fmean(errors)
    sd = statistics.stdev(errors)
    lower, upper = mean - K * sd, mean + K * sd
    individual_ok = all(-LIMIT_PCT <= e <= LIMIT_PCT for e in errors)
    interval_ok = -LIMIT_PCT <= lower and upper <= LIMIT_PCT
    outside = [i + 1 for i, e in enumerate(errors) if not -LIMIT_PCT <= e <= LIMIT_PCT]

    return {
        "test": "Verification Plan Rev 3, Test 14: EMG amplitude accuracy",
        "method": "plan method: raw window peak-to-peak (max - min), no correction",
        "sample_size": f"reduced: {WINDOWS} windows instead of the plan's 30 (lack of time)",
        "firmware": meta.get("firmware"),
        "setup_ids": meta.get("setup_ids"),
        "plan_sha256": meta.get("plan_sha256"),
        "gain": meta.get("gain"),
        "source_hz": meta.get("source_hz"),
        "reference_mv_pp": reference,
        "reference_uncertainty_mv_pp": uncertainty,
        "reference_uncertainty_pct": 100.0 * uncertainty / reference,
        "windows": WINDOWS,
        "window_p2p_mv": p2p,
        "window_error_pct": errors,
        "window_rate_sps_min": min(rates),
        "window_rate_sps_max": max(rates),
        "mean_error_pct": mean,
        "sd_error_pct": sd,
        "k": K,
        "interval_lower_pct": lower,
        "interval_upper_pct": upper,
        "limit_pct": LIMIT_PCT,
        "every_window_within_limit": individual_ok,
        "windows_outside_limit": outside,
        "interval_within_limit": interval_ok,
        "result": "PASS" if individual_ok and interval_ok else "FAIL",
        "assumptions_checked": False,
    }


def report(r, source, sha):
    lines = [
        r["test"],
        f"capture:     {source}",
        f"sha256:      {sha}",
        f"firmware:    {r['firmware']}",
        f"setup IDs:   {r['setup_ids']}",
        f"plan sha256: {r['plan_sha256']}",
        f"method:      {r['method']}",
        f"sample size: {r['sample_size']}",
        f"gain {r['gain']}, source {r['source_hz']} Hz, "
        f"{r['window_rate_sps_min']:.0f}-{r['window_rate_sps_max']:.0f} samples per window",
        f"reference:   {r['reference_mv_pp']:.6g} mVpp +/- {r['reference_uncertainty_mv_pp']:.3g} mVpp "
        f"({r['reference_uncertainty_pct']:.2f} % of reference)",
        "",
        " window   p2p (mVpp)   error (%)",
    ]
    for i, (v, e) in enumerate(zip(r["window_p2p_mv"], r["window_error_pct"]), start=1):
        flag = "" if -r["limit_pct"] <= e <= r["limit_pct"] else "   outside limit"
        lines.append(f"  {i:4d}   {v:10.6f}   {e:+9.3f}{flag}")
    lines += [
        "",
        f"mean error  e  = {r['mean_error_pct']:+.3f} %",
        f"std dev     s  = {r['sd_error_pct']:.3f} %",
        f"interval e +/- {r['k']}*s = [{r['interval_lower_pct']:+.3f} %, {r['interval_upper_pct']:+.3f} %]",
        f"limits         = [-{r['limit_pct']:.0f} %, +{r['limit_pct']:.0f} %]",
        f"every window within limits:  {'yes' if r['every_window_within_limit'] else 'no, windows ' + ', '.join(map(str, r['windows_outside_limit']))}",
        f"interval within limits:      {'yes' if r['interval_within_limit'] else 'no'}",
        "statistical assumptions (normality) not tested",
        "",
        f"RESULT: {r['result']}",
    ]
    return "\n".join(lines) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("capture", type=Path, help="captured text holding one Test 14 export")
    p.add_argument("--out", type=Path, help="new directory for report.txt and results.json")
    args = p.parse_args()

    data = args.capture.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    try:
        r = analyse(data.decode("utf-8-sig"))
    except NotAnalysable as e:
        print(f"Test 14: NOT ANALYSABLE: {e}", file=sys.stderr)
        return 2
    text = report(r, args.capture, sha)
    sys.stdout.write(text)
    if args.out:
        args.out.mkdir(parents=True, exist_ok=False)
        (args.out / "report.txt").write_text(text, encoding="utf-8")
        r["capture"] = str(args.capture)
        r["capture_sha256"] = sha
        (args.out / "results.json").write_text(json.dumps(r, indent=2) + "\n", encoding="utf-8")
    return 0 if r["result"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
