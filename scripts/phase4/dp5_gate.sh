#!/usr/bin/env bash
# Decision point DP5 (Feature Freeze): runs every check and prints the checklist G1 to G7.
#
#   scripts/phase4/dp5_gate.sh
#   BASELINE=folder scripts/phase4/dp5_gate.sh     copy of results/dp3, results/calibration and results/dp4 of Phase 3
#                                                  (default: ~/fara/ofdm-amc-work/baseline/phase3)
#
# The working tree must be clean, so that the result belongs to one commit. Run scripts/run_all.sh before:
# simulations that are already present are not repeated.
# Exit code: 0 = all items pass, 1 = an item failed, 2 = could not run. Logs and results: results/dp5/
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

OUT="results/dp5"
BASELINE="${BASELINE:-$HOME/fara/ofdm-amc-work/baseline/phase3}"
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
    ITEMS+=("$(printf '%-5s%-64s%-6s%s' "$1" "$2" "$word" "$4")")
    echo "$1: $word"
}

echo "Running all checks. Please wait."
scripts/check_all.sh > "$OUT/g7_check_all.txt" 2>&1
g7=$?
grep -q "ALL GREEN" "$OUT/g7_check_all.txt" || g7=1
[ "$(grep -c 'warning:' "$OUT/g7_check_all.txt")" -eq 0 ] || g7=1
grep -q "SKIPPED" "$OUT/g7_check_all.txt" && { g7=1; echo "a preset was skipped, see g7_check_all.txt"; }
for i in 2/compare_2_{1..7} 3/compare_3_{1..3} 3/compare_3_5; do   # scripts/phase2/..., scripts/phase3/...
    scripts/phase$i.sh > "$OUT/g7_$(basename "$i").txt" 2>&1 || { g7=1; echo "failed: $(basename "$i")"; }
done

scripts/run_all.sh > "$OUT/g5_run_all.txt" 2>&1
g5=$?
grep -q "^CAMPAIGN: REPRODUCED$" "$OUT/g5_run_all.txt" || g5=1
: > "$OUT/g5_baseline.txt"
same=0
for m in qpsk 16qam 64qam; do
    git show "v0.2-core:docs/reports/dp2/awgn_$m.csv" 2> /dev/null | cmp -s - "data/campaign/dp2/awgn_$m.csv" \
        && same=$((same + 1)) || { g5=1; echo "different from Phase 2: awgn_$m.csv" >> "$OUT/g5_baseline.txt"; }
done
for group in dp3 calibration dp4; do
    for f in data/campaign/"$group"/*.csv; do
        cmp -s "$f" "$BASELINE/$group/$(basename "$f")" \
            && same=$((same + 1)) || { g5=1; echo "different from Phase 3 or missing: $group/$(basename "$f")" >> "$OUT/g5_baseline.txt"; }
    done
done
echo "$same files identical to Phases 2 and 3" >> "$OUT/g5_baseline.txt"
[ "$same" -eq 84 ] || g5=1

scripts/run_all.sh --quick > "$OUT/g4_quick.txt" 2>&1
g4=$?
scripts/phase4/crosscheck.sh > "$OUT/g1_crosscheck.txt" 2>&1
part() { [ "$(grep -cE "^  PASS +$1" "$OUT/g1_crosscheck.txt")" -eq "$2" ]; }
value() { grep -E "^  (PASS|FAIL) +$1" "$OUT/g1_crosscheck.txt" | sed -E 's/^.{65}//' | paste -sd/ | sed 's,/, / ,g'; }

part "E1" 3
item G1 "AWGN: independent simulation agrees (AC-9)" $? "outside / |z| / chi-square: $(value E1)"
part "E2" 1 && part "E3" 1
item G2 "Fading and adaptive link: independent simulation agrees (AC-9)" $? "largest |z|: $(value 'E[23]')"
scripts/phase4/crosscheck.sh --errors > "$OUT/g3_errors.txt" 2>&1
item G3 "The comparison finds three deliberate errors" $? g3_errors.txt
item G4 "Every configuration C1 to C6 can be simulated" "$g4" g4_quick.txt
item G5 "All results reproduced, C1 to C4 identical to Phases 2 and 3" "$g5" "$same of 84 files"
python3 - <<'PY'
import json
c = json.load(open("configs/demo.json", encoding="utf-8"))
ok = (c["channel"]["exp_taps"], c["channel"]["exp_decay_samples"], c["link_adaptation"]["margin_db"]) == (2, 0.5, 3.0)
text = open("docs/assumptions.md", encoding="utf-8").read()
raise SystemExit(0 if ok and "Rev. 1.4" in text else 1)
PY
item G6 "Demo configuration and specification corrected" $? "Change Log"
item G7 "Five presets, no warning; comparisons 2.1 to 2.7, 3.1 to 3.5" "$g7" "g7_*.txt"

{
    echo
    echo "DP5 - Feature Freeze"
    echo "Commit $version, $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo
    printf '%-5s%-64s%-6s%s\n' "" "Criterion" "" "Evidence"
    printf '%s\n' "${ITEMS[@]}"
    echo
    if [ "$bad" -eq 0 ]; then echo "DP5: PASSED"; else echo "DP5: FAILED"; fi
} | tee "$OUT/dp5_checklist.txt"
exit "$bad"
