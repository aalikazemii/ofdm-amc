#!/usr/bin/env bash
# All simulations of the project with one command (AC-10).
#
#   scripts/run_all.sh               simulate what is missing, evaluate, compare with data/campaign/
#   scripts/run_all.sh --quick       every simulation with very few frames: tests the procedure, not the results
#   scripts/run_all.sh --store       as without option, but writes data/campaign/ new instead of comparing
#   JOBS=8 scripts/run_all.sh        number of simulations at the same time (default: half of the processors)
#
# More than 13 million frames: about 30 minutes with 8 simulations at the same time (estimate).
# After an interruption, finished simulations are kept. A simulation is repeated if its configuration or the source
# code has changed.
# The source code must be committed. Results: results/. Exit code: 0 = correct, 1 = a check failed, 2 = could not run.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }
case "${1:-}" in ""|--quick|--store) ;; *) stop "unknown option $1" ;; esac

JOBS="${JOBS:-$(( ($(nproc) + 1) / 2 ))}"
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
CAMPAIGN=(python3 -m ofdmlab.phase4.campaign)
mkdir -p results/run_all || stop "cannot create results/"

echo "[1/4] Build"
{ cmake --preset release && cmake --build --preset release --target ofdm_sim estimation_mse adaptation_study; } \
    > results/run_all/build_log.txt 2>&1 || { tail -n 20 results/run_all/build_log.txt; stop "the build failed"; }

echo "[2/4] Simulations"
if [ "${1:-}" = "--quick" ]; then
    "${CAMPAIGN[@]}" run --quick --jobs "$JOBS" || stop "a simulation failed"
    echo "QUICK TEST PASSED (no results were checked)"
    exit 0
fi
"${CAMPAIGN[@]}" run --jobs "$JOBS" || stop "a simulation failed"

echo "[3/4] Evaluation"
bad=0
check() {   # name of the log, command
    local log="results/run_all/$1.txt"; shift
    if "$@" > "$log" 2>&1; then echo "  passed: $log"; else bad=1; echo "  FAILED: $log"; fi
}
PLOT=python3
[ -x .venv/bin/python ] && PLOT=.venv/bin/python
AWGN=(configs/awgn_qpsk.json configs/awgn_16qam.json configs/awgn_64qam.json)
check c1_awgn python3 -m ofdmlab.phase2.awgn_gate results/dp2 "${AWGN[@]}"
if "$PLOT" -c "import matplotlib" 2> /dev/null; then
    check c1_figure "$PLOT" -m ofdmlab.phase2.plot_awgn results/dp2 results/dp2/awgn_ber_per "${AWGN[@]}"
fi
check c2_dp3 scripts/phase3/run_dp3.sh check
check c3_calibration scripts/phase3/run_calibration.sh check
check c4_dp4 scripts/phase3/run_dp4.sh check
check c5_c6_extra "${CAMPAIGN[@]}" report

if [ "${1:-}" = "--store" ]; then
    echo "[4/4] Store the results"
    [ "$bad" -eq 0 ] || stop "a check failed, nothing was stored"
    "${CAMPAIGN[@]}" store || stop "the results could not be stored"
else
    echo "[4/4] Comparison with data/campaign/"
    "${CAMPAIGN[@]}" verify
    code=$?
    [ "$code" -ne 2 ] || exit 2
    [ "$code" -eq 0 ] || bad=1
fi
echo
if [ "$bad" -eq 0 ]; then echo "RUN ALL: PASSED"; else echo "RUN ALL: FAILED"; fi
exit "$bad"
