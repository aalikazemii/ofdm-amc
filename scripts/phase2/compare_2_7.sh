#!/usr/bin/env bash
# Compare complete simulations of ofdm_sim with the Python version (activity 2.7: main loop, metrics,
# result files), and check the behaviour of the command-line tool.
#
#   scripts/phase2/compare_2_7.sh              build with preset "release", then compare
#   scripts/phase2/compare_2_7.sh asan         use another preset
#   SIM=path/to/ofdm_sim scripts/phase2/compare_2_7.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_2_7/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
RUNS="tests/golden/run"
GOLDEN="tests/golden/run_results.json"
OUT="results/compare_2_7"
SIM="${SIM:-}"
NAMES=(run_demo_qpsk run_demo_16qam_clean run_default_qpsk run_default_64qam)
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
CONFIGS=()
for n in "${NAMES[@]}"; do
    [ -f "$RUNS/$n.json" ] || stop "$RUNS/$n.json is missing"
    CONFIGS+=("$RUNS/$n.json")
    : > "$OUT/$n.csv"
    : > "${OUT}/${n}_run.json"
done

echo "[1/4] C++ program"
if [ -z "$SIM" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target ofdm_sim; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    SIM="build/$PRESET/ofdm_sim"
fi
[ -x "$SIM" ] || stop "$SIM was not found"

echo "[2/4] Simulations with ofdm_sim"
bad=0
for c in "${CONFIGS[@]}"; do
    "$SIM" --config "$c" > "$OUT/stdout.txt" 2> "$OUT/stderr.txt" \
        || { echo "ofdm_sim failed for $c:"; tail -n 5 "$OUT/stderr.txt"; bad=1; }
done

echo "[3/4] Comparison with Python"
python3 -m ofdmlab.phase2.golden_2_7 --golden "$GOLDEN" --compare "$OUT" "${CONFIGS[@]}" || bad=1

echo
echo "[4/4] Behaviour of the program"
result() { if [ "$2" -eq 0 ]; then printf '%-58s OK\n' "$1"; else printf '%-58s WRONG\n' "$1"; bad=1; fi; }

cp "$OUT/run_demo_qpsk.csv" "$OUT/first_run.txt"
"$SIM" --config "$RUNS/run_demo_qpsk.json" > /dev/null 2>&1 && cmp -s "$OUT/first_run.txt" "$OUT/run_demo_qpsk.csv"
result "same seed: second CSV file is byte-identical" $?

"$SIM" --config "$RUNS/run_not_available.json" > "$OUT/stdout.txt" 2> "$OUT/stderr.txt"
[ $? -eq 1 ] && grep -q "receiver.estimator" "$OUT/stderr.txt"
result "missing block: exit code 1, message names the setting" $?

"$SIM" --config configs/default.json --describe > "$OUT/stdout.txt" 2>&1 && grep -q "0.8175" "$OUT/stdout.txt"
result "default.json --describe still works" $?

"$SIM" --config "$RUNS/run_bad_output.json" > "$OUT/stdout.txt" 2> "$OUT/stderr.txt"
[ $? -eq 1 ] && [ -s "$OUT/stderr.txt" ]
result "output folder cannot be created: exit code 1 and message" $?

echo
if [ "$bad" -eq 0 ]; then echo "ACTIVITY 2.7: ALL CHECKS PASSED"; exit 0; fi
echo "ACTIVITY 2.7: CHECKS FAILED"
exit 1
