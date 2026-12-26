#!/usr/bin/env bash
# Activity 3.4: all simulations for decision point DP3, comparison with theory, and the figures.
#
#   scripts/phase3/run_dp3.sh                 build with preset "release", simulate, check
#   JOBS=8 scripts/phase3/run_dp3.sh          number of simulations at the same time (default: half of the processors)
#   scripts/phase3/run_dp3.sh check           only the check and the figures, with the existing result files
#
# About 4 million frames: roughly 25 minutes of computing time, divided by JOBS.
# Results: results/dp3/. Exit code: 0 = all limits met, 1 = a limit missed, 2 = could not run.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }

OUT="results/dp3"
JOBS="${JOBS:-$(( ($(nproc) + 1) / 2 ))}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
mkdir -p "$OUT" || stop "cannot create $OUT"

if [ "${1:-}" != "check" ]; then
    echo "[1/3] Build"
    { cmake --preset release && cmake --build --preset release --target ofdm_sim estimation_mse; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    rm -f "$OUT/version.txt"
    echo "[2/3] Simulations, $JOBS at the same time. Please wait."
    build/release/estimation_mse > "$OUT/estimation_mse.csv" || stop "estimation_mse ended with an error"
    # The largest simulations first, so that they do not wait for the end.
    ls configs/phase3/dp3_*_high.json $(ls configs/phase3/dp3_*.json | grep -v _high) \
        | xargs -P "$JOBS" -I{} sh -c \
            'n=$(basename {} .json); build/release/ofdm_sim --config {} > /dev/null 2> '"$OUT"'/$n.log && echo "  finished: $n" || { echo "  FAILED: $n"; exit 1; }' \
        || stop "a simulation failed, see $OUT/*.log"
    git describe --always --dirty --tags > "$OUT/version.txt"
fi

echo "[3/3] Comparison with theory"
python3 -m ofdmlab.phase3.dp3_check "$OUT" configs/phase3 | tee "$OUT/dp3_report.txt"
code=${PIPESTATUS[0]}
PLOT_PYTHON=python3
[ -x .venv/bin/python ] && PLOT_PYTHON=.venv/bin/python
if "$PLOT_PYTHON" -c "import matplotlib" 2> /dev/null; then
    "$PLOT_PYTHON" -m ofdmlab.phase3.plot_dp3 "$OUT" || code=1
else
    echo "Figures skipped: matplotlib is not installed (see README.md)"
fi
exit "$code"
