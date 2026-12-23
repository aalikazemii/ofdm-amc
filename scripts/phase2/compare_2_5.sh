#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 2.5 (AWGN channel, SNR convention, overhead),
# and compare the simulated BER with theory.
#
#   scripts/phase2/compare_2_5.sh              build with preset "release", then compare
#   scripts/phase2/compare_2_5.sh asan         use another preset (slower)
#   DUMP=path/to/dump_2_5 scripts/phase2/compare_2_5.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_2_5/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/awgn.json"
OUT="results/compare_2_5"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"
: > "$OUT/cpp_ber.txt"

echo "[1/4] Python reference"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
python3 -m ofdmlab.phase2.golden_2_5 --check "$GOLDEN" --text "$OUT/python.txt" || stop "the Python reference failed"

echo "[2/4] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_2_5; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_2_5"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" values "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_2_5 values ended with an error"
"$DUMP" ber "$GOLDEN" > "$OUT/cpp_ber.txt" || stop "dump_2_5 ber ended with an error"

echo "[3/4] Comparison of the values"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "variance:1:1:Noise variance from SNR" \
    --block "noise:2:2:Noise samples" \
    --block "efficiency:1:1:Efficiency eta" \
    --block "goodput:2:1:Goodput without errors" \
    --block "spectral:2:1:Spectral efficiency" \
    --block "received:2:2:Received symbols" \
    --block "count:8:0:Errors in noisy frames"
values=$?
[ "$values" -eq 0 ] || echo "Full files: $OUT/python.txt and $OUT/cpp.txt"

echo
echo "[4/4] BER in AWGN"
python3 -m ofdmlab.phase2.golden_2_5 --ber "$OUT/cpp_ber.txt"
ber=$?

echo
if [ "$values" -eq 0 ] && [ "$ber" -eq 0 ]; then
    echo "ACTIVITY 2.5: ALL CHECKS PASSED"
    exit 0
fi
echo "ACTIVITY 2.5: CHECKS FAILED"
exit 1
