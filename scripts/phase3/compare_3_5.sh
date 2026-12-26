#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 3.5 (adaptive modulation).
#
#   scripts/phase3/compare_3_5.sh              build with preset "release", then compare
#   scripts/phase3/compare_3_5.sh asan         use another preset (slower)
#   DUMP=path/to/dump_3_5 SIM=path/to/ofdm_sim scripts/phase3/compare_3_5.sh     compare existing programs, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_3_5/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/adaptation.json"
OUT="results/compare_3_5"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"
bad=0
CONFIGS=()
for n in awgn_d0 default_epa demo_d0 demo_d1 demo_d10 demo_d2 perfect_unbiased small_packets; do
    CONFIGS+=("tests/golden/run/run_adaptive_$n.json")
done

echo "[1/4] Python reference (about half a minute)"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
python3 -m ofdmlab.phase3.golden_3_5 --check "$GOLDEN" --text "$OUT/python.txt" "${CONFIGS[@]}" \
    || stop "the Python reference failed"

echo "[2/4] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_3_5 ofdm_sim; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_3_5"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" values "$GOLDEN" "${CONFIGS[@]}" > "$OUT/cpp.txt" || stop "dump_3_5 ended with an error"
SIM="${SIM:-build/$PRESET/ofdm_sim}"
[ -x "$SIM" ] || stop "$SIM was not found"

echo "[3/4] Comparison of the values"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "ber:2:1:log10 of f_M" \
    --block "inverse:2:1:Inverse of f_M" \
    --block "threshold:1:3:Thresholds" \
    --block "effective:1:3:Effective SNR" \
    --block "policy:3:0:Decision rule" \
    --block "frame:4:0:Modulation of every frame" \
    --block "quality:3:3:Effective SNR, frames" || bad=1

echo
echo "[4/4] Complete simulations with adaptive modulation"
for c in "${CONFIGS[@]}"; do
    : > "$OUT/$(basename "$c" .json).csv"
    "$SIM" --config "$c" > "$OUT/stdout.txt" 2> "$OUT/stderr.txt" \
        || { echo "ofdm_sim failed for $c:"; tail -n 5 "$OUT/stderr.txt"; bad=1; }
done
python3 -m ofdmlab.phase2.golden_2_7 --golden tests/golden/run_adaptive.json --compare "$OUT" "${CONFIGS[@]}" || bad=1

echo
if [ "$bad" -eq 0 ]; then echo "ACTIVITY 3.5: ALL CHECKS PASSED"; exit 0; fi
echo "ACTIVITY 3.5: CHECKS FAILED"
exit 1
