#!/usr/bin/env bash
# Activity 2.8: run the three AWGN sweeps, compare them with theory and draw the figure.
#
#   scripts/phase2/run_awgn.sh                 build with preset "release", simulate, check, draw
#   SIM=path/to/ofdm_sim scripts/phase2/run_awgn.sh       use an existing program, no build
#
# The figure needs matplotlib. It is drawn with .venv/bin/python if this exists:
#   python3 -m venv .venv && .venv/bin/pip install -r python/requirements.txt
#
# Exit code: 0 = gate passed, 1 = gate failed, 2 = could not run. Results: results/dp2/
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

OUT="results/dp2"
SIM="${SIM:-}"
CONFIGS=(configs/awgn_qpsk.json configs/awgn_16qam.json configs/awgn_64qam.json)
export PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
if [ -z "$SIM" ]; then
    { cmake --preset release && cmake --build --preset release --target ofdm_sim; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    SIM="build/release/ofdm_sim"
fi
[ -x "$SIM" ] || stop "$SIM was not found"

for c in "${CONFIGS[@]}"; do
    [ -f "$c" ] || stop "$c is missing"
    echo "== $c"
    "$SIM" --config "$c" || stop "the simulation failed"
done

python3 -m ofdmlab.phase2.awgn_gate "$OUT" "${CONFIGS[@]}" 2>&1 | tee "$OUT/awgn_gate.txt"
gate=${PIPESTATUS[0]}

PY=python3
[ -x .venv/bin/python ] && PY=.venv/bin/python
echo
"$PY" -m ofdmlab.phase2.plot_awgn "$OUT" "$OUT/awgn_ber_per" "${CONFIGS[@]}" 2> "$OUT/plot_log.txt" \
    || echo "NOTE: no figure (see $OUT/plot_log.txt). The gate result does not depend on it."
[ "$gate" -eq 0 ] || exit 1
