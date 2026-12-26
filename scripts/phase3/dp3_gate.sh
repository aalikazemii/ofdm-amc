#!/usr/bin/env bash
# Decision point DP3 (Estimator Lock): runs every check and prints the checklist G1 to G10.
#
#   scripts/phase3/dp3_gate.sh
#
# The working tree must be clean, so that the result belongs to one commit.
# The simulations of run_dp3.sh are repeated only if results/dp3/ belongs to another commit.
# Exit code: 0 = all items pass, 1 = an item failed, 2 = could not run. Logs and results: results/dp3/
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

OUT="results/dp3"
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
tests() {  # name of the log, pattern, number of tests
    ctest --preset release -R "$2" > "$OUT/$1.txt" 2>&1 || return 1
    grep -q "100% tests passed" "$OUT/$1.txt" || return 1
    [ "$(grep -c ' Passed ' "$OUT/$1.txt")" -eq "$3" ]
}
reported() {  # pattern, number of lines in the summary of the report; all of them must be PASS
    [ "$(grep -cE "^  PASS  $1" "$OUT/dp3_report.txt")" -eq "$2" ] && ! grep -qE "^  FAIL  $1" "$OUT/dp3_report.txt"
}

echo "Running all checks. Please wait."

scripts/check_all.sh > "$OUT/g9_check_all.txt" 2>&1
g9=$?
grep -q "ALL GREEN" "$OUT/g9_check_all.txt" || g9=1
[ "$(grep -c 'warning:' "$OUT/g9_check_all.txt")" -eq 0 ] || g9=1
grep -q "SKIPPED" "$OUT/g9_check_all.txt" && { g9=1; echo "a preset was skipped, see g9_check_all.txt"; }

if [ "$(cat "$OUT/version.txt" 2> /dev/null)" = "$version" ]; then
    scripts/phase3/run_dp3.sh check > "$OUT/run_log.txt" 2>&1
else
    scripts/phase3/run_dp3.sh > "$OUT/run_log.txt" 2>&1
fi
simulations=$?
[ -s "$OUT/dp3_report.txt" ] || { tail -n 5 "$OUT/run_log.txt" >&2; echo "ERROR: run_dp3.sh failed" >&2; exit 2; }

g8=0
for i in 2/compare_2_{1..7} 3/compare_3_{1..3}; do   # scripts/phase2/..., scripts/phase3/...
    scripts/phase$i.sh > "$OUT/g8_$(basename "$i").txt" 2>&1 || { g8=1; echo "failed: $(basename "$i")"; }
done

value() { grep -E "^  (PASS|FAIL)  $1" "$OUT/dp3_report.txt" | sed -E 's/^.{72}//' | paste -sd, | sed 's/,/, /g'; }

reported "AC-5: BER" 2
item G1 "QPSK BER with perfect CSI within +-10 % of theory (AC-5)" $? "$(value 'AC-5: BER')"
tests g2_channel '^TdlChannel\.(AverageGain|PathPowers|Correlation)$' 3
item G2 "Average channel gain and correlation between frames (AC-5)" $? g2_channel.txt
reported "AC-6: LS error" 1
item G3 "LS error on EPA: -10 +-1 dB for each 10 dB of SNR (AC-6)" $? "$(value 'AC-6: LS error')"
reported "AC-6: loss" 1
item G4 "Loss of LS at BER 1e-3 at most 3.5 dB (AC-6)" $? "$(value 'AC-6: loss')"
tests g5_equalizers '^Equalizers\.(ZfAndUnbiasedMmseGiveIdenticalBits|PlainMmseChangesTheDecisionsOf16QamAnd64Qam)$' 2 \
    && reported "AC-7: ZF" 1
item G5 "ZF and unbiased MMSE give identical bits (AC-7)" $? g5_equalizers.txt
tests g6_small_values '^Equalizers\.SmallChannelValuesStayFinite$' 1
item G6 "Finite results for very small channel values (AC-7)" $? g6_small_values.txt
reported "AC-7: loss" 1
item G7 "Loss of plain MMSE documented (AC-7)" $? "$(value 'AC-7: loss')"
item G8 "Comparisons with Python agree (2.1 to 2.7, 3.1 to 3.3)" "$g8" "g8_compare_*.txt"
item G9 "Five presets, no warning, no sanitizer finding" "$g9" g9_check_all.txt
scripts/phase3/check_awgn_unchanged.sh > "$OUT/g10_awgn.txt" 2>&1
item G10 "AWGN results of Phase 2 unchanged" $? g10_awgn.txt
[ "$simulations" -eq 0 ] || { bad=1; echo "run_dp3.sh reported a missed limit, see dp3_report.txt"; }

{
    echo
    echo "DP3 - Estimator Lock"
    echo "Commit $version, $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo
    printf '%-5s%-62s%-6s%s\n' "" "Criterion" "" "Evidence"
    printf '%s\n' "${ITEMS[@]}"
    echo
    if [ "$bad" -eq 0 ]; then echo "DP3: PASSED"; else echo "DP3: FAILED - activity 3.5 must not start"; fi
} | tee "$OUT/dp3_checklist.txt"
exit "$bad"
