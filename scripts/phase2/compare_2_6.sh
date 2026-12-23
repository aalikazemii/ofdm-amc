#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 2.6 (fading channel),
# and compare the statistics of the channel with theory.
#
#   scripts/phase2/compare_2_6.sh              build with preset "release", then compare
#   scripts/phase2/compare_2_6.sh asan         use another preset (slower)
#   DUMP=path/to/dump_2_6 scripts/phase2/compare_2_6.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_2_6/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/channel.json"
OUT="results/compare_2_6"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"
: > "$OUT/cpp_stats.txt"

echo "[1/4] Python reference"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
python3 -m ofdmlab.phase2.golden_2_6 --check "$GOLDEN" --text "$OUT/python.txt" || stop "the Python reference failed"

echo "[2/4] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_2_6; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_2_6"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" values "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_2_6 values ended with an error"
"$DUMP" stats "$GOLDEN" > "$OUT/cpp_stats.txt" || stop "dump_2_6 stats ended with an error"

echo "[3/4] Comparison of the values"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "profile:2:1:Delay profiles" \
    --block "rho:1:1:Correlation from Doppler" \
    --block "gain:3:2:Path gains, 5 frames" \
    --block "response:2:2:Frequency response H" \
    --block "output:2:2:Channel output" \
    --block "count:7:0:Error counting"
values=$?
[ "$values" -eq 0 ] || echo "Full files: $OUT/python.txt and $OUT/cpp.txt"

echo
echo "[4/4] Statistics of the channel"
python3 -m ofdmlab.phase2.golden_2_6 --stats "$OUT/cpp_stats.txt"
stats=$?

echo
if [ "$values" -eq 0 ] && [ "$stats" -eq 0 ]; then
    echo "ACTIVITY 2.6: ALL CHECKS PASSED"
    exit 0
fi
echo "ACTIVITY 2.6: CHECKS FAILED"
exit 1
