#!/usr/bin/env bash
# Activity 3.5: choice of the safety margin. Simulates margins of 1, 2, 3 and 4 dB on EPA (70 Hz, LS, ZF, d = 1)
# from 25 to 36 dB and selects the smallest margin with a PER of at most 9.5 % at every point.
#
#   scripts/phase3/run_calibration.sh               build with preset "release", simulate, select
#   JOBS=4 scripts/phase3/run_calibration.sh        number of simulations at the same time (default: half of the processors)
#   scripts/phase3/run_calibration.sh check         only the selection, with the existing result files
#
# 800,000 frames. The final test (DP4) uses another seed. Results: results/calibration/.
# Exit code: 0 = a margin was selected, 1 = no margin meets the limit, 2 = could not run.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }

OUT="results/calibration"
JOBS="${JOBS:-$(( ($(nproc) + 1) / 2 ))}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
mkdir -p "$OUT" || stop "cannot create $OUT"
if [ "${1:-}" != "check" ]; then
    { cmake --preset release && cmake --build --preset release --target ofdm_sim; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    echo "Simulations, $JOBS at the same time. Please wait."
    ls configs/phase3/calibration_margin*.json | xargs -P "$JOBS" -I{} sh -c \
        'n=$(basename {} .json); build/release/ofdm_sim --config {} > /dev/null 2> '"$OUT"'/$n.log && echo "  finished: $n" || { echo "  FAILED: $n"; exit 1; }' \
        || stop "a simulation failed, see $OUT/*.log"
fi
python3 -m ofdmlab.phase3.calibration "$OUT" configs/phase3 | tee "$OUT/calibration_report.txt"
exit "${PIPESTATUS[0]}"
