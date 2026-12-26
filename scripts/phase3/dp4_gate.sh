#!/usr/bin/env bash
# Decision point DP4 (Algorithm Lock): runs every check and prints the checklist G1 to G9.
#
#   scripts/phase3/dp4_gate.sh
#
# The working tree must be clean, so that the result belongs to one commit.
# The simulations of run_dp4.sh are repeated only if results/dp4/ belongs to another commit.
# Exit code: 0 = all items pass, 1 = an item failed, 2 = could not run. Logs and results: results/dp4/
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

OUT="results/dp4"
mkdir -p "$OUT" || exit 2
if [ -n "$(git status --porcelain)" ]; then
    echo "ERROR: the working tree is not clean. Commit everything first:" >&2
    git status --short >&2
    exit 2
fi
version="$(git describe --always --dirty --tags)"

ITEMS=()
bad=0
item() {   # number, text, exit code, evidence
    local word=PASS
    [ "$3" -eq 0 ] || { word=FAIL; bad=1; }
    ITEMS+=("$(printf '%-5s%-62s%-6s%s' "$1" "$2" "$word" "$4")")
    echo "$1: $word"
}
reported() {  # pattern, number of lines in the summary of the report; all of them must be PASS
    [ "$(grep -cE "^  PASS  $1" "$OUT/dp4_report.txt")" -eq "$2" ] && ! grep -qE "^  FAIL  $1" "$OUT/dp4_report.txt"
}
value() { grep -E "^  (PASS|FAIL)  $1" "$OUT/dp4_report.txt" | sed -E 's/^.{72}//' | paste -sd, | sed 's/,/, /g'; }

echo "Running all checks. Please wait."

scripts/check_all.sh > "$OUT/g8_check_all.txt" 2>&1
g8=$?
grep -q "ALL GREEN" "$OUT/g8_check_all.txt" || g8=1
[ "$(grep -c 'warning:' "$OUT/g8_check_all.txt")" -eq 0 ] || g8=1
grep -q "SKIPPED" "$OUT/g8_check_all.txt" && { g8=1; echo "a preset was skipped, see g8_check_all.txt"; }

if [ "$(cat "$OUT/version.txt" 2> /dev/null)" = "$version" ]; then
    scripts/phase3/run_dp4.sh check > "$OUT/run_log.txt" 2>&1
else
    rm -f "$OUT/dp4_report.txt"
    scripts/phase3/run_dp4.sh > "$OUT/run_log.txt" 2>&1
fi
simulations=$?
[ -s "$OUT/dp4_report.txt" ] || { tail -n 5 "$OUT/run_log.txt" >&2; echo "ERROR: run_dp4.sh failed" >&2; exit 2; }

g7=0
for i in 2/compare_2_{1..7} 3/compare_3_{1..3} 3/compare_3_5; do   # scripts/phase2/..., scripts/phase3/...
    scripts/phase$i.sh > "$OUT/g7_$(basename "$i").txt" 2>&1 || { g7=1; echo "failed: $(basename "$i")"; }
done

g9=0
for i in 1 2; do   # the same adaptive simulation twice
    build/release/ofdm_sim --config tests/golden/run/run_adaptive_default_epa.json > /dev/null 2>&1 || g9=1
    cp results/compare_3_5/run_adaptive_default_epa.csv "$OUT/g9_run$i.csv" || g9=1
done
cmp -s "$OUT/g9_run1.csv" "$OUT/g9_run2.csv" || g9=1
scripts/phase3/check_awgn_unchanged.sh > "$OUT/g9_awgn.txt" 2>&1 || g9=1

reported "AC-8: PER at most" 1 && reported "AC-8: upper" 1
item G1 "PER at most 10 % (interval 12 %), EPA 70 Hz, 25 to 36 dB" $? "$(value 'AC-8: PER at most'), interval $(value 'AC-8: upper')"
reported "AC-8: goodput" 1
item G2 "Goodput at least 95 % of the best fixed modulation" $? "$(value 'AC-8: goodput')"
reported "AC-8: hysteresis" 1
item G3 "Hysteresis: at least 30 % fewer changes, EPA 10 Hz" $? "$(value 'AC-8: hysteresis')"
reported "Genie" 1
item G4 "Genie without delay not worse than a delay of 1 frame" $? "$(value 'Genie')"
reported "Behaviour below" 1
item G5 "Below 25 dB: PER, goodput and outage reported" $? dp4_report.txt
reported "Program for the quality" 1
item G6 "EVA and the comparison of quality measures reported" $? dp4_report.txt
item G7 "Comparisons with Python agree (2.1 to 2.7, 3.1 to 3.5)" "$g7" "g7_compare_*.txt"
item G8 "Five presets, no warning, no sanitizer finding" "$g8" g8_check_all.txt
item G9 "Same seed, same file; AWGN results of Phase 2 unchanged" "$g9" "g9_*"
[ "$simulations" -eq 0 ] || { bad=1; echo "run_dp4.sh reported a missed limit, see dp4_report.txt"; }

{
    echo
    echo "DP4 - Algorithm Lock"
    echo "Commit $version, $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo
    printf '%-5s%-62s%-6s%s\n' "" "Criterion" "" "Evidence"
    printf '%s\n' "${ITEMS[@]}"
    echo
    if [ "$bad" -eq 0 ]; then echo "DP4: PASSED"; else echo "DP4: FAILED"; fi
} | tee "$OUT/dp4_checklist.txt"
exit "$bad"
