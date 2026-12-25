#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 3.1 (perfect CSI).
#
#   scripts/phase3/compare_3_1.sh              build with preset "release", then compare
#   scripts/phase3/compare_3_1.sh asan         use another preset (slower)
#   DUMP=path/to/dump_3_1 scripts/phase3/compare_3_1.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_3_1/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/perfect_csi.json"
OUT="results/compare_3_1"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"
bad=0

echo "[1/3] Python reference"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
python3 -m ofdmlab.phase3.golden_3_1 --check "$GOLDEN" --text "$OUT/python.txt" || stop "the Python reference failed"

echo "[2/3] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_3_1; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_3_1"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" values "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_3_1 values ended with an error"

echo "[3/3] Comparison of the values"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "perfect:4:2:Perfect CSI estimate" || bad=1

echo
if [ "$bad" -eq 0 ]; then echo "ACTIVITY 3.1: ALL CHECKS PASSED"; exit 0; fi
echo "ACTIVITY 3.1: CHECKS FAILED"
exit 1
