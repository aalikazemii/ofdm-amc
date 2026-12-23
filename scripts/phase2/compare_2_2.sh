#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 2.2 (mapper and demapper).
#
#   scripts/phase2/compare_2_2.sh              build with preset "release", then compare
#   scripts/phase2/compare_2_2.sh asan         use another preset
#   DUMP=path/to/dump_2_2 scripts/phase2/compare_2_2.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_2_2/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/qam.json"
OUT="results/compare_2_2"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"

echo "[1/3] Python reference"
python3 -m ofdmlab.phase2.golden_2_2 --json "$OUT/qam.json" --text "$OUT/python.txt" || stop "the Python reference failed"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
cmp -s "$OUT/qam.json" "$GOLDEN" || stop "$GOLDEN does not match the Python code; one of them was changed"

echo "[2/3] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_2_2; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_2_2"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_2_2 ended with an error"

echo "[3/3] Comparison"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "point:2:2:Constellation points" \
    --block "energy:1:1:Average energy" \
    --block "symbol:2:2:Symbols of whole frames" \
    --block "decision:3:0:Bit decisions with noise"
result=$?
[ "$result" -eq 0 ] || echo "Full files: $OUT/python.txt and $OUT/cpp.txt"
exit "$result"
