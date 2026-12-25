#!/usr/bin/env bash
# Repeat the three AWGN sweeps of Phase 2 and compare the result files byte by byte with the files
# of decision point DP2, which are stored in the tag v0.2-core.
#
#   scripts/phase3/check_awgn_unchanged.sh            build with preset "release", simulate, compare
#
# Exit code: 0 = identical, 1 = different, 2 = could not run. Needs the Git tag v0.2-core.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2
stop() { echo "ERROR: $*" >&2; exit 2; }

OUT="results/dp2"
mkdir -p "$OUT" results/check_awgn || stop "cannot create the result folders"
{ cmake --preset release && cmake --build --preset release --target ofdm_sim; } \
    > results/check_awgn/build_log.txt 2>&1 || { tail -n 20 results/check_awgn/build_log.txt; stop "the build failed"; }

bad=0
for m in qpsk 16qam 64qam; do
    old="results/check_awgn/awgn_$m.csv"
    git show "v0.2-core:docs/reports/dp2/awgn_$m.csv" > "$old" || stop "the tag v0.2-core is missing"
    build/release/ofdm_sim --config "configs/awgn_$m.json" > /dev/null 2> results/check_awgn/stderr.txt \
        || { tail -n 5 results/check_awgn/stderr.txt; stop "the simulation failed"; }
    if cmp -s "$old" "$OUT/awgn_$m.csv"; then echo "awgn_$m.csv: identical"; else echo "awgn_$m.csv: DIFFERENT"; bad=1; fi
done
if [ "$bad" -eq 0 ]; then echo "AWGN RESULTS OF PHASE 2 UNCHANGED"; exit 0; fi
echo "AWGN RESULTS HAVE CHANGED"
exit 1
