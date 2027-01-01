#!/usr/bin/env bash
# Activity 4.3: measures where the time goes, with the four cases configs/phase4/profile_*.json.
#
#   scripts/phase4/profile.sh before            measure (about 7 minutes), evaluate; results: results/profile/before/
#   scripts/phase4/profile.sh before --store    as above, then copy the values to data/benchmark/before*
#   scripts/phase4/profile.sh before check      evaluate again without measuring
#
# "before" is a free name for the measurement. No other program may run: times depend on the load of the computer.
# The working tree must be clean. Needs valgrind. Exit code: 0 = passed, 1 = a check failed, 2 = could not run.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }
NAME="${1:-}"; MODE="${2:-}"
[[ "$NAME" =~ ^[a-z0-9_]+$ ]] || stop "usage: scripts/phase4/profile.sh NAME [--store|check]"
case "$MODE" in ""|--store|check) ;; *) stop "unknown option $MODE" ;; esac
OUT="results/profile/$NAME"
CASES=(profile_adaptive_epa profile_adaptive_eva profile_fixed_epa profile_awgn)
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1 LC_ALL=C
PY=python3
[ -x .venv/bin/python ] && PY=.venv/bin/python

if [ "$MODE" != "check" ]; then
    command -v callgrind_annotate > /dev/null || stop "valgrind is not installed: sudo apt install -y valgrind"
    [ -z "$(git status --porcelain)" ] || stop "the working tree is not clean; commit everything first"
    rm -rf "$OUT"
    mkdir -p "$OUT"/{bench,program,callgrind} || stop "cannot create $OUT"

    echo "[1/4] Build"
    { cmake --preset release && cmake --build --preset release --target ofdm_sim bench_stages; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }

    echo "[2/4] Count the instructions (callgrind)"
    "$PY" -m ofdmlab.phase4.profiling configs "$OUT" || stop "no configurations"
    for c in "${CASES[@]}"; do
        valgrind --tool=callgrind --callgrind-out-file="$OUT/callgrind/$c.out" \
            build/release/ofdm_sim --config "$OUT/callgrind/$c.json" > "$OUT/callgrind/$c.log" 2>&1 \
            || stop "callgrind failed, see $OUT/callgrind/$c.log"
        callgrind_annotate --inclusive=yes --threshold=100 --auto=no "$OUT/callgrind/$c.out" \
            > "$OUT/callgrind/$c.txt" 2>> "$OUT/callgrind/$c.log" || stop "callgrind_annotate failed for $c"
    done

    # The build above puts load on the processor. Wait until it is idle, at most 3 minutes.
    for _ in {1..18}; do
        awk '{ exit !($1 < 0.8) }' /proc/loadavg && break
        sleep 10
    done
    awk '{ exit !($1 < 0.8) }' /proc/loadavg || echo "WARNING: another program uses the processor (load $(cut -d' ' -f1 /proc/loadavg))"

    echo "[3/4] Measure the time, 5 rounds"
    for round in 1 2 3 4 5; do       # the cases alternate, so a slow moment does not hit only one of them
        for c in "${CASES[@]}"; do
            build/release/bench_stages "configs/phase4/$c.json" 2 > "$OUT/bench/${c}_$round.csv" \
                2> "$OUT/bench/$c.log" || stop "bench_stages failed: $(cat "$OUT/bench/$c.log")"
            for i in 1 2; do
                build/release/ofdm_sim --config "configs/phase4/$c.json" > /dev/null 2> "$OUT/program/$c.log" \
                    || stop "ofdm_sim failed, see $OUT/program/$c.log"
                mv "results/profile/${c}_run.json" "$OUT/program/${c}_$round$i.json" || stop "no run file for $c"
            done
        done
        echo "  round $round of 5 finished"
    done
    "$PY" -m ofdmlab.phase4.profiling collect "$OUT" || stop "the results could not be collected"
fi

echo "[4/4] Evaluation"
"$PY" -m ofdmlab.phase4.profiling report "$OUT" | tee "$OUT/profile_report.txt"
code="${PIPESTATUS[0]}"
[ "$code" -eq 0 ] || exit "$code"
if [ "$MODE" = "--store" ]; then
    mkdir -p data/benchmark
    cp "$OUT/benchmark.csv" "data/benchmark/$NAME.csv" || exit 2
    cp "$OUT/environment.json" "data/benchmark/${NAME}_environment.json" || exit 2
    echo "Stored: data/benchmark/$NAME.csv and data/benchmark/${NAME}_environment.json"
fi
