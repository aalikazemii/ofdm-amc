#!/usr/bin/env bash
# Decision point DP2 (Core PHY Verification Gate): runs every check and prints the checklist G1 to G9.
#
#   scripts/phase2/dp2_gate.sh
#
# The working tree must be clean, so that the result belongs to one commit. Takes several minutes.
# Exit code: 0 = all items pass, 1 = an item failed, 2 = could not run. Logs and results: results/dp2/
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

OUT="results/dp2"
mkdir -p "$OUT" || exit 2
if [ -n "$(git status --porcelain)" ]; then
    echo "ERROR: the working tree is not clean. Commit everything first:" >&2
    git status --short >&2
    exit 2
fi

ITEMS=()
bad=0
item() {   # number, text, exit code, evidence
    local word=PASS
    [ "$3" -eq 0 ] || { word=FAIL; bad=1; }
    ITEMS+=("$(printf '%-4s%-60s%-6s%s' "$1" "$2" "$word" "$4")")
    echo "$1: $word"
}
tests() {  # name of the log, pattern, smallest number of tests
    ctest --preset release -R "$2" > "$OUT/$1.txt" 2>&1 || return 1
    grep -q "100% tests passed" "$OUT/$1.txt" || return 1
    [ "$(grep -c ' Passed ' "$OUT/$1.txt")" -ge "$3" ]
}

echo "Running all checks. Please wait."

scripts/check_all.sh > "$OUT/g6_check_all.txt" 2>&1
code=$?
grep -q "ALL GREEN" "$OUT/g6_check_all.txt" || code=1
[ "$(grep -c 'warning:' "$OUT/g6_check_all.txt")" -eq 0 ] || code=1
g6=$code

code=0
for i in 1 2 3 4 5 6 7; do
    scripts/phase2/compare_2_$i.sh > "$OUT/g5_compare_2_$i.txt" 2>&1 || code=1
done
g5=$code

tests g1_modulation '^QamModulator' 10 && scripts/phase2/compare_2_2.sh > /dev/null 2>&1
item G1 "Modulation correct (AC-2)" $? g1_modulation.txt
tests g2_loopback '^(Loopback|FadingLoopback)' 8
item G2 "No errors without noise; errors with a short prefix (AC-3)" $? g2_loopback.txt

scripts/phase2/run_awgn.sh > "$OUT/g3_awgn.txt" 2>&1
item G3 "AWGN within +-0.2 dB of theory (AC-4)" $? awgn_gate.txt
tests g4_channel 'TdlChannel\.(AverageGain|PathPowers)' 2 && grep -q "ALL CHECKS PASSED" "$OUT/g5_compare_2_6.txt"
item G4 "Average channel gain 1 +-2 %, EPA and EVA" $? g5_compare_2_6.txt
item G5 "All comparisons with Python agree (2.1 to 2.7)" "$g5" "g5_compare_2_*.txt"
item G6 "Five presets, no warning, no sanitizer finding" "$g6" g6_check_all.txt

cp "$OUT/awgn_16qam.csv" "$OUT/g7_first_run.txt" \
    && build/release/ofdm_sim --config configs/awgn_16qam.json > /dev/null 2>&1 \
    && cmp -s "$OUT/g7_first_run.txt" "$OUT/awgn_16qam.csv"
item G7 "Same seed gives a byte-identical file" $? awgn_16qam.csv

changed="$(git diff --name-status v0.1-plan -- include/ofdm | grep -v '^A')"
[ -z "$changed" ]
item G8 "The 20 frozen headers are unchanged" $? "git diff v0.1-plan"

version="$(git describe --always --dirty --tags)"
rate="$(python3 - "$OUT" "$version" 2> "$OUT/g9_log.txt" <<'PY'
import json, sys
runs = [json.load(open(f"{sys.argv[1]}/awgn_{m}_run.json")) for m in ("qpsk", "16qam", "64qam")]
for r in runs:
    if r["program_version"] != sys.argv[2]:
        sys.exit(f"program_version is {r['program_version']}, but the commit is {sys.argv[2]}")
print(f"{sum(r['frames'] for r in runs) / sum(r['duration_s'] for r in runs):.0f} frames/s")
PY
)"
item G9 "Runtime measured; version of the program recorded" $? "${rate:-see g9_log.txt}"

{
    echo
    echo "DP2 - Core PHY Verification Gate"
    echo "Commit $version, $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo
    printf '%-4s%-60s%-6s%s\n' "" "Criterion" "" "Evidence"
    printf '%s\n' "${ITEMS[@]}"
    echo
    if [ "$bad" -eq 0 ]; then echo "DP2: PASSED"; else echo "DP2: FAILED - Phase 3 must not start"; fi
} | tee "$OUT/dp2_checklist.txt"
exit "$bad"
