#!/usr/bin/env bash
# Activity 3.6: all simulations for decision point DP4, evaluation, and the figures.
#
#   scripts/phase3/run_dp4.sh                 build with preset "release", simulate, check
#   JOBS=8 scripts/phase3/run_dp4.sh          number of simulations at the same time (default: half of the processors)
#   scripts/phase3/run_dp4.sh check           only the check and the figures, with the existing result files
#
# About 7.5 million frames: roughly 2 hours of computing time, divided by JOBS. An interrupted run starts again from the beginning.
# The runs are listed in python/ofdmlab/phase3/dp4_runs.py. Results: results/dp4/.
# Exit code: 0 = all limits met, 1 = a limit missed, 2 = could not run.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }

OUT="results/dp4"
DEFAULT="configs/default.json"
export OUT PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
JOBS="${JOBS:-$(( ($(nproc) + 1) / 2 ))}"
mkdir -p "$OUT" || stop "cannot create $OUT"

one() {   # one simulation; study_* additionally with both quality measures
    build/release/ofdm_sim --config "$OUT/configs/$1.json" > /dev/null 2> "$OUT/$1.log" || { echo "  FAILED: $1"; return 1; }
    case "$1" in
        study_*) build/release/adaptation_study "$OUT/configs/$1.json" > "$OUT/$1_quality.csv" 2>> "$OUT/$1.log" \
            || { echo "  FAILED: adaptation_study $1"; return 1; } ;;
    esac
    echo "  finished: $1"
}
export -f one

if [ "${1:-}" != "check" ]; then
    echo "[1/3] Build"
    { cmake --preset release && cmake --build --preset release --target ofdm_sim adaptation_study; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    rm -f "$OUT/version.txt"
    python3 -m ofdmlab.phase3.dp4_runs "$DEFAULT" "$OUT" > "$OUT/runs.txt" || stop "the configurations could not be written"
    echo "[2/3] $(wc -l < "$OUT/runs.txt") simulations, $JOBS at the same time. Please wait."
    # The longest simulations first.
    { grep -E '^(study|curve|hyst)' "$OUT/runs.txt"; grep -vE '^(study|curve|hyst)' "$OUT/runs.txt"; } \
        | xargs -P "$JOBS" -I{} bash -c 'one {}' || stop "a simulation failed, see $OUT/*.log"
    git describe --always --dirty --tags > "$OUT/version.txt"
fi

echo "[3/3] Evaluation"
python3 -m ofdmlab.phase3.dp4_check "$DEFAULT" "$OUT" | tee "$OUT/dp4_report.txt"
code=${PIPESTATUS[0]}
PLOT_PYTHON=python3
[ -x .venv/bin/python ] && PLOT_PYTHON=.venv/bin/python
if "$PLOT_PYTHON" -c "import matplotlib" 2> /dev/null; then
    "$PLOT_PYTHON" -m ofdmlab.phase3.plot_dp4 "$DEFAULT" "$OUT" || code=1
else
    echo "Figures skipped: matplotlib is not installed (see README.md)"
fi
exit "$code"
