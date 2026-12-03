#!/bin/sh
# Verification Plan Rev 3, Block A: Tests 19, 21 and 22 (host unit tests).
#
# Builds the host tests from a clean build directory, checks that the Test 21
# vectors still match their generator, runs the tests labelled "verification",
# and saves the evidence to verification-results/block-a-<date>-<commit>/:
#   report.txt  commit, dirty flag, toolchain, vector checksum, full ctest output
#   junit.xml   machine-readable results
# Run from anywhere; exits non-zero if anything fails. A run on a dirty tree is
# marked DIRTY and is not verification evidence: commit first.
#
# Extra arguments are passed to the CMake configure step, e.g. the SDK
# workaround in CLAUDE.md:
#   tests/run_verification_block_a.sh -DCMAKE_OSX_SYSROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

commit=$(git rev-parse --short=12 HEAD)
dirty=""
[ -z "$(git status --porcelain)" ] || dirty="-DIRTY"
stamp=$(date +%Y-%m-%dT%H%M%S)
out="verification-results/block-a-$stamp-$commit$dirty"
build="tests/build-verification"
mkdir -p "$out"

{
    echo "Verification Plan Rev 3, Block A: Tests 19, 21, 22"
    echo "date:     $(date)"
    echo "commit:   $(git rev-parse HEAD)${dirty:+ (uncommitted changes present: NOT evidence)}"
    echo "host:     $(uname -srm)"
    echo "compiler: $(c++ --version | head -1)"
    echo "cmake:    $(cmake --version | head -1)"
    echo
} > "$out/report.txt"

# Test 21: the committed vectors must be exactly what the reference generates.
venv=tests/reference/.venv
if [ ! -x "$venv/bin/python" ]; then
    python3 -m venv "$venv"
    "$venv/bin/pip" install -q -r tests/reference/requirements.txt
fi
csv=tests/reference/tof_reference_vectors.csv
before=$(shasum -a 256 "$csv" | cut -d' ' -f1)
"$venv/bin/python" -I tests/reference/tof_reference.py >> "$out/report.txt"
after=$(shasum -a 256 "$csv" | cut -d' ' -f1)
echo "vectors sha256: $after" >> "$out/report.txt"
if [ "$before" != "$after" ]; then
    echo "FAIL: regenerating the Test 21 vectors changed the file; commit the new vectors" \
        | tee -a "$out/report.txt"
    exit 1
fi
echo >> "$out/report.txt"

rm -rf "$build"
cmake -S tests -B "$build" "$@" > "$out/build.log" 2>&1
cmake --build "$build" >> "$out/build.log" 2>&1

status=0
ctest --test-dir "$build" -L verification -V --output-junit "$root/$out/junit.xml" \
    >> "$out/report.txt" 2>&1 || status=$?

grep -E "^[0-9]+: Test (19|21|22):|tests passed|tests failed" "$out/report.txt" || true
echo "evidence: $out"
exit $status
