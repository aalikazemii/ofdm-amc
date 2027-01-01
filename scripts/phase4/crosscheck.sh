#!/usr/bin/env bash
# Activity 4.1: comparison of the C++ program with an independent NumPy simulation (AC-9).
#
#   scripts/phase4/crosscheck.sh              build, 6 AWGN simulations in C++, comparison E1 to E3
#   scripts/phase4/crosscheck.sh --errors     three wrong versions of the NumPy simulation; each must be found
#   JOBS=8 scripts/phase4/crosscheck.sh       number of processes (default: half of the processors, at most 8)
#
# Uses the results of run_dp3.sh and run_dp4.sh (other folders: DP3=..., DP4=...). About 20 minutes of computing
# time, divided by JOBS; about 0.5 GB of memory for each process. Needs NumPy and SciPy in .venv (see README.md).
# Results: results/crosscheck/. Exit code: 0 = passed, 1 = failed, 2 = could not run.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }

OUT="results/crosscheck"
DP3="${DP3:-results/dp3}"
DP4="${DP4:-results/dp4}"
half=$(( ($(nproc) + 1) / 2 ))
JOBS="${JOBS:-$(( half > 8 ? 8 : half ))}"
export PYTHONDONTWRITEBYTECODE=1
unset PYTHONPATH      # the independent program must not find the package ofdmlab
PY=python3
[ -x .venv/bin/python ] && PY=.venv/bin/python
"$PY" -c "import numpy, scipy" 2> /dev/null || stop "NumPy or SciPy is not installed: .venv/bin/pip install -r python/requirements.txt"
mkdir -p "$OUT" || stop "cannot create $OUT"

{ cmake --preset release && cmake --build --preset release --target ofdm_sim; } \
    > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
for c in configs/phase4/crosscheck_*.json; do
    n="$(basename "$c" .json)"
    build/release/ofdm_sim --config "$c" > /dev/null 2> "$OUT/$n.log" || stop "the simulation $n failed, see $OUT/$n.log"
done

if [ "${1:-}" = "--errors" ]; then
    "$PY" python/crosscheck/compare.py "$OUT" "$DP3" "$DP4" --jobs "$JOBS" --errors | tee "$OUT/errors_report.txt"
else
    "$PY" python/crosscheck/compare.py "$OUT" "$DP3" "$DP4" --jobs "$JOBS" | tee "$OUT/crosscheck_report.txt"
fi
exit "${PIPESTATUS[0]}"
