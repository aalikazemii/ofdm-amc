#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 3.2 (LS estimation).
#
#   scripts/phase3/compare_3_2.sh              build with preset "release", then compare
#   scripts/phase3/compare_3_2.sh asan         use another preset (slower)
#   DUMP=path/to/dump_3_2 scripts/phase3/compare_3_2.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_3_2/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/ls_estimation.json"
OUT="results/compare_3_2"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"
bad=0

echo "[1/4] Python reference"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
python3 -m ofdmlab.phase3.golden_3_2 --check "$GOLDEN" --text "$OUT/python.txt" || stop "the Python reference failed"

echo "[2/4] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_3_2; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_3_2"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" values "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_3_2 values ended with an error"
"$DUMP" stats > "$OUT/cpp_stats.txt" || stop "dump_3_2 stats ended with an error"

echo "[3/4] Comparison of the values"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "ls:4:2:LS estimate" || bad=1

echo
echo "[4/4] Error of the estimate, C++ against theory"
python3 -m ofdmlab.phase3.golden_3_2 --stats "$OUT/cpp_stats.txt" || bad=1

echo
if [ "$bad" -eq 0 ]; then echo "ACTIVITY 3.2: ALL CHECKS PASSED"; exit 0; fi
echo "ACTIVITY 3.2: CHECKS FAILED"
exit 1
