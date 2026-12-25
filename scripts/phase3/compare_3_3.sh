#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 3.3 (noise variance, equalisers, simulations with fading).
#
#   scripts/phase3/compare_3_3.sh              build with preset "release", then compare
#   scripts/phase3/compare_3_3.sh asan         use another preset (slower)
#   DUMP=path/to/dump_3_3 scripts/phase3/compare_3_3.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_3_3/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/equalizers.json"
OUT="results/compare_3_3"
DUMP="${DUMP:-}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"
bad=0

echo "[1/6] Python reference"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
python3 -m ofdmlab.phase3.golden_3_3 --check "$GOLDEN" --text "$OUT/python.txt" || stop "the Python reference failed"

echo "[2/6] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_3_3 ofdm_sim; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_3_3"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" values "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_3_3 values ended with an error"
"$DUMP" stats > "$OUT/cpp_stats.txt" || stop "dump_3_3 stats ended with an error"
SIM="${SIM:-build/$PRESET/ofdm_sim}"
[ -x "$SIM" ] || stop "$SIM was not found"

echo "[3/6] Comparison of the values"
python3 -m ofdmlab.compare "$OUT/python.txt" "$OUT/cpp.txt" \
    --block "single:2:2:Single values" \
    --block "singlesnr:1:1:Single values, SNR" \
    --block "special:2:2:Special cases" \
    --block "specialsnr:1:1:Special cases, SNR" \
    --block "variance:2:1:Noise variance" \
    --block "zf:2:2:ZF" \
    --block "mmse:2:2:MMSE" \
    --block "mmse_unbiased:2:2:Unbiased MMSE" \
    --block "snr:2:1:SNR of every data symbol" || bad=1

echo
echo "[4/6] Noise estimate, C++ against theory"
python3 -m ofdmlab.phase3.golden_3_3 --stats "$OUT/cpp_stats.txt" || bad=1

echo
echo "[5/6] Complete simulations with fading"
RUNS="tests/golden/run"
CONFIGS=()
for n in perfect_zf_qpsk ls_zf_16qam ls_mmse_16qam ls_unbiased_64qam default_epa default_eva; do
    CONFIGS+=("$RUNS/run_fading_$n.json")
done
for c in "${CONFIGS[@]}" "$RUNS/theory_eva_perfect.json" "$RUNS/theory_eva_ls.json"; do
    : > "$OUT/$(basename "$c" .json).csv"
    "$SIM" --config "$c" > "$OUT/stdout.txt" 2> "$OUT/stderr.txt" \
        || { echo "ofdm_sim failed for $c:"; tail -n 5 "$OUT/stderr.txt"; bad=1; }
done
python3 -m ofdmlab.phase2.golden_2_7 --golden tests/golden/run_fading.json --compare "$OUT" "${CONFIGS[@]}" || bad=1

echo
echo "[6/6] BER of QPSK in Rayleigh fading, C++ against theory"
python3 -m ofdmlab.phase3.golden_3_3 --theory "$OUT/theory_eva_perfect.csv" "$RUNS/theory_eva_perfect.json" \
    "$OUT/theory_eva_ls.csv" "$RUNS/theory_eva_ls.json" || bad=1

echo
if [ "$bad" -eq 0 ]; then echo "ACTIVITY 3.3: ALL CHECKS PASSED"; exit 0; fi
echo "ACTIVITY 3.3: CHECKS FAILED"
exit 1
